// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spread_card_views.cpp
/// @brief The card of a spread: its two pages drawn (SpreadPagesView) and the small pages
///        of the spreads around it (SpreadStrip)

#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/editor/spread_look.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/utils/key_modifiers.h"

#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QSizePolicy>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace kalahari::gui {

namespace {

/// The pages in the view: the room around them, the narrowest they get to fit, the line of
/// their edge
constexpr int VIEW_MARGIN = 3;
constexpr int VIEW_MIN_WIDTH = 320;
constexpr int VIEW_HINT_WIDTH = 760;
constexpr int EDGE_ALPHA = 90;
constexpr int HINT_ALPHA = 170;

/// A small page: its width in lines of the text, the gap between the pairs, the lines of a
/// page with text
constexpr int MINI_WIDTH_LINES = 4;
constexpr int PAIR_GAP = 14;
constexpr int MINI_TEXT_LINES = 7;
constexpr int MINI_FAINT_ALPHA = 60;
constexpr int MINI_SPREAD_ALPHA = 40;
constexpr int MINI_MARK_WIDTH = 2;

/// The frame of the pages lies on their edge pixels: half a pixel outside them
constexpr double HALF_PIXEL = 0.5;

/// The pages without a picture: their first line larger than the font of the program, and the
/// second one this many lines below it
constexpr double BIG_TEXT = 1.3;
constexpr double LINE_STEP = 1.2;

/// The frame of the pages with the keys in the view: its width and its room around them
constexpr double FOCUS_LINE = 2.0;
constexpr double FOCUS_ROOM = 2.0;

/// The lines of the text of a small page, from its sides
constexpr int MINI_TEXT_INDENT = 5;

}  // namespace

// =============================================================================
// SpreadPagesView
// =============================================================================

SpreadPagesView::SpreadPagesView(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("spreadView"));
    setFocusPolicy(Qt::StrongFocus);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    updateHints();
}

void SpreadPagesView::setLook(const editor::SpreadLook& look, const editor::SpreadPage& page) {
    if (m_look == look && m_page == page) {
        return;
    }
    const bool resized = !(m_page == page);
    m_look = look;
    m_page = page;
    if (resized) {
        setActualSize(m_actual);
    }
    updateHints();
    update();
}

void SpreadPagesView::setPicture(const QImage& picture) {
    m_picture = picture;
    m_pictureSize = picture.size();
    updateHints();
    update();
}

void SpreadPagesView::setColors(const Colors& colors) {
    m_colors = colors;
    update();
}

void SpreadPagesView::setTextFont(const QFont& font) {
    m_font = font;
    update();
}

void SpreadPagesView::setFoldShown(bool shown) {
    m_fold = shown;
    update();
}

void SpreadPagesView::setGuidesShown(bool shown) {
    m_guides = shown;
    update();
}

void SpreadPagesView::setActualSize(bool actual) {
    m_actual = actual;
    QSizePolicy policy = actual ? QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed)
                                : QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    policy.setHeightForWidth(!actual);
    setSizePolicy(policy);
    if (actual) {
        setFixedSize(sizeHint());
    } else {
        setMinimumSize(minimumSizeHint());
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    }
    updateGeometry();
    update();
}

void SpreadPagesView::setFirstPage(int number) {
    if (m_firstPage == number) {
        return;
    }
    m_firstPage = number;
    updateHints();
    update();
}

bool SpreadPagesView::movable() const {
    return m_look.fills && !m_picture.isNull();
}

int SpreadPagesView::labelsHeight() const {
    return fontMetrics().height() + (2 * VIEW_MARGIN);
}

QSizeF SpreadPagesView::actualPagesSize() const {
    // At 100% the pages have their size on paper (as the editor's page view)
    const double scale = editor::BookEditor::paperScaleOf(screen());
    return {2 * m_page.size.width() / editor::MM_PER_INCH * logicalDpiX() * scale,
            m_page.size.height() / editor::MM_PER_INCH * logicalDpiY() * scale};
}

QRectF SpreadPagesView::pagesRect() const {
    if (m_page.size.isEmpty()) {
        return {};
    }
    const QRectF room = QRectF(rect()).adjusted(VIEW_MARGIN, VIEW_MARGIN, -VIEW_MARGIN,
                                                -VIEW_MARGIN - labelsHeight());
    const double ratio = m_page.size.height() / (2 * m_page.size.width());
    QSizeF size;
    if (m_actual) {
        size = actualPagesSize();
    } else {
        size = QSizeF(room.width(), room.width() * ratio);
        if (size.height() > room.height() && room.height() > 0.0) {
            size = QSizeF(room.height() / ratio, room.height());
        }
    }
    const double left = room.left() + std::max(0.0, (room.width() - size.width()) / 2);
    return {left, room.top(), size.width(), size.height()};
}

double SpreadPagesView::drawnDpi() const {
    const QRectF pages = pagesRect();
    if (pages.isEmpty() || m_page.size.isEmpty()) {
        return 0.0;
    }
    return pages.width() / (2 * m_page.size.width()) * editor::MM_PER_INCH;
}

QSize SpreadPagesView::sizeHint() const {
    if (m_actual) {
        const QSizeF pages = actualPagesSize();
        return {static_cast<int>(std::ceil(pages.width())) + (2 * VIEW_MARGIN),
                static_cast<int>(std::ceil(pages.height())) + (2 * VIEW_MARGIN) + labelsHeight()};
    }
    return {VIEW_HINT_WIDTH, heightForWidth(VIEW_HINT_WIDTH)};
}

QSize SpreadPagesView::minimumSizeHint() const {
    return {VIEW_MIN_WIDTH, heightForWidth(VIEW_MIN_WIDTH)};
}

bool SpreadPagesView::hasHeightForWidth() const {
    return !m_actual;
}

int SpreadPagesView::heightForWidth(int width) const {
    if (m_page.size.isEmpty()) {
        return width / 2;
    }
    const double ratio = m_page.size.height() / (2 * m_page.size.width());
    return static_cast<int>(std::ceil((width - (2 * VIEW_MARGIN)) * ratio)) + (2 * VIEW_MARGIN) +
           labelsHeight();
}

void SpreadPagesView::updateHints() {
    QString name =
        m_firstPage > 0
            //: The two pages of a spread on its card, for screen readers; %1 and %2: their
            //: numbers. In Polish: Strony rozkładówki %1 i %2
            ? tr("Pages of the spread %1 and %2").arg(m_firstPage).arg(m_firstPage + 1)
            //: In Polish: Strony rozkładówki
            : tr("Pages of the spread");
    if (movable()) {
        //: After the name of the pages of a spread, for screen readers. In Polish: ; strzałki
        //: przesuwają obraz w kadrze, Ctrl+] i Ctrl+[ go powiększają i pomniejszają, Home
        //: go wyśrodkowuje
        name += tr("; the arrows move the picture in its area, Ctrl+] and Ctrl+[ make it larger "
                   "and smaller, Home puts it in the middle");
    }
    setAccessibleName(name);
    if (movable()) {
        setCursor(m_dragging ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else {
        unsetCursor();
    }
}

void SpreadPagesView::moveBy(const QPointF& deltaMm, bool fromDragStart) {
    const editor::SpreadGeometry geometry = editor::spreadGeometry(m_look, m_page, m_pictureSize);
    const QPointF from = fromDragStart ? m_dragCrop : QPointF(m_look.cropX, m_look.cropY);
    const QPointF moved = editor::spreadCropMovedBy(geometry, from.x(), from.y(), deltaMm);
    if (moved == QPointF(m_look.cropX, m_look.cropY)) {
        return;
    }
    m_look.cropX = moved.x();
    m_look.cropY = moved.y();
    update();
}

bool SpreadPagesView::event(QEvent* event) {
    // The keys of the picture are its own, before the shortcuts of the window
    if (event->type() == QEvent::ShortcutOverride && movable()) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers modifiers = utils::modifiersWithoutKeypad(*key);
        const bool arrow = key->key() == Qt::Key_Left || key->key() == Qt::Key_Right ||
                           key->key() == Qt::Key_Up || key->key() == Qt::Key_Down;
        const bool zoom = (key->key() == Qt::Key_BracketRight ||
                           key->key() == Qt::Key_BracketLeft) &&
                          modifiers == Qt::ControlModifier;
        if ((arrow && (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier)) || zoom ||
            (key->key() == Qt::Key_Home && modifiers == Qt::NoModifier)) {
            event->accept();
            return true;
        }
    }
    return QWidget::event(event);
}

void SpreadPagesView::keyPressEvent(QKeyEvent* event) {
    if (!movable()) {
        QWidget::keyPressEvent(event);
        return;
    }
    const Qt::KeyboardModifiers modifiers = utils::modifiersWithoutKeypad(*event);
    if (modifiers == Qt::ControlModifier &&
        (event->key() == Qt::Key_BracketRight || event->key() == Qt::Key_BracketLeft)) {
        emit zoomStepped(event->key() == Qt::Key_BracketRight ? 1 : -1);
        return;
    }
    if (event->key() == Qt::Key_Home && modifiers == Qt::NoModifier) {
        emit centerAsked();
        return;
    }
    if (modifiers != Qt::NoModifier && modifiers != Qt::ShiftModifier) {
        QWidget::keyPressEvent(event);
        return;
    }
    const double step = modifiers == Qt::ShiftModifier ? FAST_STEP_MM : STEP_MM;
    QPointF delta;
    switch (event->key()) {
        case Qt::Key_Left:
            delta = QPointF(-step, 0.0);
            break;
        case Qt::Key_Right:
            delta = QPointF(step, 0.0);
            break;
        case Qt::Key_Up:
            delta = QPointF(0.0, -step);
            break;
        case Qt::Key_Down:
            delta = QPointF(0.0, step);
            break;
        default:
            QWidget::keyPressEvent(event);
            return;
    }
    const QPointF before(m_look.cropX, m_look.cropY);
    moveBy(delta, false);
    if (before != QPointF(m_look.cropX, m_look.cropY)) {
        emit cropMoved(m_look.cropX, m_look.cropY);
    }
}

void SpreadPagesView::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    if (event->button() == Qt::LeftButton && movable() &&
        pagesRect().contains(event->position())) {
        m_dragging = true;
        m_dragStart = event->position();
        m_dragCrop = QPointF(m_look.cropX, m_look.cropY);
        updateHints();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SpreadPagesView::mouseMoveEvent(QMouseEvent* event) {
    const double perMm = drawnDpi() / editor::MM_PER_INCH;
    if (!m_dragging || perMm <= 0.0) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    moveBy((event->position() - m_dragStart) / perMm, true);
    event->accept();
}

void SpreadPagesView::mouseReleaseEvent(QMouseEvent* event) {
    if (!m_dragging || event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_dragging = false;
    updateHints();
    if (m_dragCrop != QPointF(m_look.cropX, m_look.cropY)) {
        emit cropMoved(m_look.cropX, m_look.cropY);
    }
    event->accept();
}

void SpreadPagesView::paintEvent(QPaintEvent* /*event*/) {
    const QRectF pages = pagesRect();
    const double dpi = drawnDpi();
    if (pages.isEmpty() || dpi <= 0.0) {
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // The pages, each with its half of the picture; the text in the size it has on paper
    editor::SpreadPaint paint = spreadPaint(dpi);
    for (const bool right : {false, true}) {
        painter.save();
        painter.translate(pages.left() + (right ? pages.width() / 2 : 0.0), pages.top());
        paint.number = pageNumberOf(right);
        editor::paintSpreadPage(&painter, m_look, m_page, m_picture, right, paint);
        painter.restore();
    }
    QColor edge = m_colors.text;
    edge.setAlpha(EDGE_ALPHA);
    painter.setPen(QPen(edge, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(pages.adjusted(-HALF_PIXEL, -HALF_PIXEL, HALF_PIXEL, HALF_PIXEL));
    if (m_picture.isNull()) {
        paintNoPicture(painter, pages);
    }
    paintPageNames(painter, pages);

    // The keys are here
    if (hasFocus()) {
        const QPen focus(palette().color(QPalette::Highlight), FOCUS_LINE, Qt::DashLine);
        painter.setPen(focus);
        painter.drawRect(pages.adjusted(-FOCUS_ROOM, -FOCUS_ROOM, FOCUS_ROOM, FOCUS_ROOM));
    }
}

editor::SpreadPaint SpreadPagesView::spreadPaint(double dpi) const {
    editor::SpreadPaint paint;
    paint.dpi = dpi;
    paint.paper = m_colors.paper;
    paint.text = m_colors.text;
    QFont font = m_font;
    if (font.pointSizeF() > 0.0 && logicalDpiY() > 0) {
        font.setPointSizeF(font.pointSizeF() * dpi / logicalDpiY());
    }
    paint.font = font;
    paint.fold = m_fold ? m_colors.fold : QColor();
    paint.guide = m_guides ? m_colors.guide : QColor();
    paint.line = !m_fold;
    return paint;
}

int SpreadPagesView::pageNumberOf(bool right) const {
    if (!m_look.pageNumbers || m_firstPage <= 0) {
        return 0;
    }
    return right ? m_firstPage + 1 : m_firstPage;
}

void SpreadPagesView::paintNoPicture(QPainter& painter, const QRectF& pages) const {
    QColor hint = m_colors.text;
    hint.setAlpha(HINT_ALPHA);
    painter.setPen(hint);
    QFont big = this->font();
    big.setPointSizeF(big.pointSizeF() * BIG_TEXT);
    const QFontMetricsF metrics(big);
    const QRectF top(pages.left(), pages.center().y() - metrics.height(), pages.width(),
                     metrics.height());
    painter.setFont(big);
    //: Drawn over the empty pages of a spread on its card. In Polish: Rozkładówka bez
    //: obrazu
    painter.drawText(top, Qt::AlignCenter, tr("Spread without a picture"));
    painter.setFont(this->font());
    //: Under it. In Polish: Wybierz obraz na liście „Obraz:” albo „Obraz z dysku...”
    painter.drawText(top.translated(0.0, metrics.height() * LINE_STEP), Qt::AlignCenter,
                     tr("Choose a picture in the list \"Picture:\" or \"Picture from "
                        "disk...\""));
}

void SpreadPagesView::paintPageNames(QPainter& painter, const QRectF& pages) const {
    painter.setFont(this->font());
    painter.setPen(m_colors.text);
    const QRectF labels(pages.left(), pages.bottom() + VIEW_MARGIN, pages.width() / 2,
                        fontMetrics().height());
    if (m_firstPage > 0) {
        //: Under the left page of a spread; %1: its number. In Polish: strona %1 · lewa
        painter.drawText(labels, Qt::AlignCenter, tr("page %1 · left").arg(m_firstPage));
        //: Under the right page. In Polish: strona %1 · prawa
        painter.drawText(labels.translated(pages.width() / 2, 0.0), Qt::AlignCenter,
                         tr("page %1 · right").arg(m_firstPage + 1));
    } else {
        //: Under the left page of a spread while the pages are counted. In Polish: lewa strona
        painter.drawText(labels, Qt::AlignCenter, tr("left page"));
        //: In Polish: prawa strona
        painter.drawText(labels.translated(pages.width() / 2, 0.0), Qt::AlignCenter,
                         tr("right page"));
    }
}

// =============================================================================
// SpreadStrip
// =============================================================================

SpreadStrip::SpreadStrip(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("spreadStrip"));
    //: The small pages beside a spread on its card, for screen readers. In Polish: Strony obok
    //: rozkładówki
    setAccessibleName(tr("Pages beside the spread"));
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void SpreadStrip::setPages(const std::vector<Page>& pages) {
    m_pages = pages;
    // For screen readers: the pages in words
    QStringList words;
    for (const Page& page : m_pages) {
        if (page.own) {
            //: A page of the spread itself, for screen readers; %1: its number. In Polish: %1
            //: – ta rozkładówka
            words << tr("%1 – this spread").arg(page.number);
        } else if (page.title.isEmpty()) {
            //: An empty page; %1: its number. In Polish: %1 – pusta
            words << tr("%1 – empty").arg(page.number);
        } else {
            words << QStringLiteral("%1 – %2").arg(page.number).arg(page.title);
        }
    }
    setAccessibleDescription(words.join(QStringLiteral("; ")));
    updateGeometry();
    adjustSize();
    update();
}

void SpreadStrip::setPicture(const QImage& picture) {
    m_picture = picture;
    update();
}

void SpreadStrip::setColors(const QColor& paper, const QColor& text, const QColor& mark) {
    m_paper = paper;
    m_text = text;
    m_mark = mark;
    update();
}

void SpreadStrip::setPageRatio(double ratio) {
    if (ratio > 0.0 && !qFuzzyCompare(ratio, m_ratio)) {
        m_ratio = ratio;
        updateGeometry();
        adjustSize();
        update();
    }
}

QSize SpreadStrip::miniSize() const {
    const int width = fontMetrics().height() * MINI_WIDTH_LINES;
    return {width, static_cast<int>(std::lround(width * m_ratio))};
}

QSize SpreadStrip::sizeHint() const {
    // A pair for each left page, and page 1 alone
    int pairs = 0;
    for (size_t i = 0; i < m_pages.size(); ++i) {
        if (m_pages[i].number % 2 == 0 || i == 0) {
            ++pairs;
        }
    }
    const QSize mini = miniSize();
    return {std::max(1, pairs) * ((2 * mini.width()) + PAIR_GAP),
            mini.height() + (2 * fontMetrics().height()) + (2 * MINI_MARK_WIDTH)};
}

QSize SpreadStrip::minimumSizeHint() const {
    return sizeHint();
}

void SpreadStrip::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    const QSize mini = miniSize();
    int x = MINI_MARK_WIDTH;
    size_t i = 0;
    while (i < m_pages.size()) {
        const Page& first = m_pages[i];
        ++i;
        if (first.number % 2 == 1) {
            // A right page alone: page 1, or the first one shown
            paintMiniPage(painter, first, QRect(QPoint(x + mini.width(), MINI_MARK_WIDTH), mini));
        } else {
            paintMiniPage(painter, first, QRect(QPoint(x, MINI_MARK_WIDTH), mini));
            if (i < m_pages.size() && m_pages[i].number == first.number + 1) {
                paintMiniPage(painter, m_pages[i],
                              QRect(QPoint(x + mini.width(), MINI_MARK_WIDTH), mini));
                ++i;
            }
        }
        x += (2 * mini.width()) + PAIR_GAP;
    }
}

void SpreadStrip::paintMiniPage(QPainter& painter, const Page& page, const QRect& box) const {
    QColor faint = m_text;
    faint.setAlpha(MINI_FAINT_ALPHA);
    painter.fillRect(box, m_paper);
    paintMiniContent(painter, page, box, faint);
    painter.setPen(QPen(page.own && m_mark.isValid() ? m_mark : faint,
                        page.own ? MINI_MARK_WIDTH : 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(box.adjusted(0, 0, -1, -1));
    // Its number and what is on it
    const QFontMetrics metrics = fontMetrics();
    const QRect number(box.left() - (PAIR_GAP / 2), box.bottom() + MINI_MARK_WIDTH,
                       box.width() + PAIR_GAP, metrics.height());
    QFont bold = font();
    bold.setBold(true);
    painter.setFont(bold);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(number, Qt::AlignHCenter | Qt::AlignTop, QString::number(page.number));
    painter.setFont(font());
    painter.setPen(palette().color(QPalette::PlaceholderText));
    //: An empty page among the small pages beside a spread. In Polish: pusta
    const QString title = page.title.isEmpty() ? tr("empty") : page.title;
    painter.drawText(number.translated(0, metrics.height()), Qt::AlignHCenter | Qt::AlignTop,
                     metrics.elidedText(title, Qt::ElideRight, number.width()));
}

void SpreadStrip::paintMiniContent(QPainter& painter, const Page& page, const QRect& box,
                                   const QColor& faint) const {
    if (page.own && !m_picture.isNull()) {
        const int half = m_picture.width() / 2;
        painter.drawImage(QRectF(box), m_picture,
                          QRectF(page.right ? half : 0, 0, half, m_picture.height()));
    } else if (page.spread) {
        QColor otherSpread = m_text;
        otherSpread.setAlpha(MINI_SPREAD_ALPHA);
        painter.fillRect(box.adjusted(3, 3, -3, -3), otherSpread);
    } else if (!page.title.isEmpty()) {
        // A page of text: its lines
        painter.setPen(faint);
        const double step = static_cast<double>(box.height()) / (MINI_TEXT_LINES + 2);
        for (int line = 1; line <= MINI_TEXT_LINES; ++line) {
            const int y = box.top() + static_cast<int>(step * line);
            painter.drawLine(box.left() + MINI_TEXT_INDENT, y, box.right() - MINI_TEXT_INDENT, y);
        }
    }
}

}  // namespace kalahari::gui
