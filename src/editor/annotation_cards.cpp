// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation_cards.cpp
/// @brief The cards of the annotations under their paragraphs (the continuous views)

#include "kalahari/editor/annotation_cards.h"

#include "kalahari/editor/annotation.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/text_tables.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/utils/scaled_font.h"

#include <QDate>
#include <QDateTime>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QList>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace kalahari::editor {

using gui::utils::scaledFont;

namespace {

// Lengths in ems of the cards' font, as in the mockup approved on 26.10.2026 (the text of a
// card 14.4 pixels high under text of 16)
constexpr qreal INDENT = 1.4;        ///< The room on each side of the cards, unless set
constexpr qreal TOP_GAP = 0.3;       ///< Above the first card, below the paragraph's spacing
constexpr qreal CARD_GAP = 0.4;      ///< Between two cards
constexpr qreal BOTTOM_GAP = 0.75;   ///< Under the last card
constexpr qreal MIN_WIDTH = 8.0;     ///< The narrowest card
constexpr qreal LINE_HEIGHT = 1.42;  ///< A line of a card's text
constexpr qreal PAD_TOP = 0.5;       ///< Inside a card: above the header...
constexpr qreal PAD_BOTTOM = 0.55;   ///< ...below the text...
constexpr qreal PAD_RIGHT = 0.7;     ///< ...right of the text...
constexpr qreal PAD_LEFT = 0.97;     ///< ...and left of it, from the card's edge (the bar within)
constexpr qreal COMPACT_PAD = 0.42;  ///< Above and below the text of a compact card
constexpr qreal BAR = 0.28;          ///< The bar in the kind's color on the left
constexpr qreal RADIUS = 0.55;       ///< The rounded corners
constexpr qreal SMALL = 0.88;        ///< The header, the author and date of a compact card
constexpr qreal HEADER = 1.4;        ///< The header's height at least
constexpr qreal GAP = 0.5;           ///< Between the parts of a header or a line
constexpr qreal ICON = 1.05;         ///< The kind's icon
constexpr qreal CHECK = 0.97;        ///< The box of a to-do
constexpr qreal TEXT_GAP = 0.14;     ///< Between the header and the text, the text and "Show all"
constexpr qreal MENU_WIDTH = 1.55;   ///< The "..." button
constexpr qreal MENU_HEIGHT = 1.4;
constexpr qreal MENU_EDGE = 0.35;    ///< From the card's right edge
constexpr qreal MENU_RADIUS = 0.28;  ///< The rounded corners of the "..." button under the mouse
constexpr qreal LINE_FONT = 0.92;    ///< A collapsed one's line
constexpr qreal LINE_PAD = 0.21;     ///< Above and below the line
constexpr qreal ARROW = 0.32;        ///< Half the height of the arrow on the line...
constexpr qreal ARROW_LENGTH = 1.2;  ///< ...and its length, in such halves
constexpr qreal LINK_FONT = 0.86;    ///< "Show all"
constexpr qreal OUTLINE = 0.14;      ///< The outline of the card gone to...
constexpr qreal OUTLINE_GAP = 0.07;  ///< ...this far outside it
constexpr qreal SHADOW = 0.07;       ///< The shadow under a card

/// @brief How much of the kind's color fills the icons of the kinds
constexpr float ICON_FILL = 0.3F;

/// @brief A collapsed one's line has less of the kind's color than a card
constexpr double LINE_TINT = 0.6;

/// @brief The shadow under a card: the paper this much darker (QColor::darker())
constexpr int SHADOW_DARKER = 112;

/// @brief How much of the kind's color the "..." button under the mouse has
constexpr double MENU_HOVER = 0.2;

// The icons of the kinds, in shares of their width from their top left corner

/// @brief The lines of the icons of a comment and of a note
constexpr qreal ICON_PEN = 0.09;

/// @brief A comment: a speech bubble (its body with round corners and its tail, from the
/// bottom edge of the body to below its right corner and back) with three lines of text
constexpr QRectF BUBBLE_BODY{0.1, 0.12, 0.8, 0.62};
constexpr qreal BUBBLE_RADIUS = 0.1;
constexpr std::array<QPointF, 3> BUBBLE_TAIL{{{-0.28, -0.02}, {0, 0.2}, {-0.02, -0.02}}};
constexpr int BUBBLE_LINES = 3;
constexpr qreal BUBBLE_FIRST_LINE = 0.2;  ///< Below the top of the body
constexpr qreal BUBBLE_LINE_STEP = 0.17;
constexpr qreal BUBBLE_LINE_INSET = 0.15;  ///< From the sides of the body

/// @brief A note: a sheet with a folded corner and two lines of text
constexpr QRectF NOTE_SHEET{0.14, 0.14, 0.72, 0.72};
constexpr qreal NOTE_FOLD = 0.26;
constexpr int NOTE_LINES = 2;
constexpr qreal NOTE_FIRST_LINE = 0.22;  ///< Below the top of the sheet
constexpr qreal NOTE_LINE_STEP = 0.18;
constexpr qreal NOTE_LINE_INSET = 0.14;  ///< From the sides of the sheet

/// @brief A to-do: a box with round corners, its line this wide and this far inside the icon
constexpr qreal CHECK_PEN = 0.12;
constexpr qreal CHECK_INSET = 0.06;
constexpr qreal CHECK_RADIUS = 0.2;

/// @brief The part @p share of a square icon @p box, given in shares of its width
QRectF partOf(const QRectF& box, const QRectF& share) {
    const qreal s = box.width();
    return {box.left() + (share.left() * s), box.top() + (share.top() * s), share.width() * s,
            share.height() * s};
}

/// @brief The fonts and the em of the cards
struct Metrics {
    QFont text;      ///< A card's text
    QFont small;     ///< The header, the author and the date of a compact card
    QFont kindName;  ///< The kind's name: small and bold
    QFont line;      ///< A collapsed one's line
    QFont lineName;  ///< The kind's name on it: bold
    QFont link;      ///< "Show all"
    qreal em = 1.0;  ///< The text's size: every length is in ems of it

    [[nodiscard]] qreal lineHeight() const { return LINE_HEIGHT * em; }
    [[nodiscard]] qreal headerHeight() const {
        return std::max(HEADER * em, QFontMetricsF(small).height());
    }
    [[nodiscard]] qreal lineCardHeight() const {
        return ((2 * LINE_PAD) + (LINE_FONT * LINE_HEIGHT)) * em;
    }
    [[nodiscard]] qreal linkHeight() const { return LINK_FONT * LINE_HEIGHT * em; }
};

Metrics metricsOf(const QFont& cardFont) {
    Metrics m;
    m.text = cardFont;
    m.em = std::max<qreal>(1.0, QFontInfo(cardFont).pixelSize());
    m.small = scaledFont(cardFont, SMALL);
    m.kindName = m.small;
    m.kindName.setBold(true);
    m.line = scaledFont(cardFont, LINE_FONT);
    m.lineName = m.line;
    m.lineName.setBold(true);
    m.link = scaledFont(cardFont, LINK_FONT);
    m.link.setUnderline(true);
    return m;
}

/// @brief A card's text as a line layout breaks it: its own lines kept
QString layoutText(const QString& text) {
    QString result = text;
    result.replace(QLatin1Char('\n'), QChar::LineSeparator);
    return result;
}

/// @brief Break a text into lines of a width, one under another at the cards' line height
/// @return The number of lines
int breakLines(QTextLayout& layout, const QString& text, const QFont& font, qreal width,
               qreal lineHeight, const QList<QTextLayout::FormatRange>& formats = {}) {
    layout.setText(text);
    layout.setFont(font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.setFormats(formats);
    layout.beginLayout();
    int count = 0;
    while (true) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(std::max<qreal>(1.0, width));
        // In the middle of its line box
        line.setPosition(QPointF(0.0, (count * lineHeight) + ((lineHeight - line.height()) / 2)));
        ++count;
    }
    layout.endLayout();
    return count;
}

/// @brief The day an annotation was made, short ("24.10", with the year when it is not this
///        one), as on the cards of the panel
QString shortDate(const QDateTime& created) {
    if (!created.isValid()) {
        return {};
    }
    const QDate date = created.toLocalTime().date();
    const bool thisYear = date.year() == QDate::currentDate().year();
    return QLocale().toString(date, thisYear ? QStringLiteral("dd.MM")
                                             : QStringLiteral("dd.MM.yyyy"));
}

/// @brief When an annotation was made, with the time
QString longDate(const QDateTime& created) {
    return created.isValid() ? QLocale().toString(created.toLocalTime(), QLocale::ShortFormat)
                             : QString();
}

/// @brief A comment's icon: a speech bubble with lines of text
void paintCommentIcon(QPainter* painter, const QRectF& box, const QColor& color) {
    const qreal s = box.width();
    QPainterPath bubble;
    const QRectF body = partOf(box, BUBBLE_BODY);
    bubble.addRoundedRect(body, BUBBLE_RADIUS * s, BUBBLE_RADIUS * s);
    QPainterPath tail(body.bottomRight() + (BUBBLE_TAIL[0] * s));
    tail.lineTo(body.bottomRight() + (BUBBLE_TAIL[1] * s));
    tail.lineTo(body.bottomRight() + (BUBBLE_TAIL[2] * s));
    tail.closeSubpath();
    bubble = bubble.united(tail);
    QColor fill = color;
    fill.setAlphaF(ICON_FILL);
    painter->fillPath(bubble, fill);
    painter->setPen(QPen(color, ICON_PEN * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(bubble);
    for (int i = 0; i < BUBBLE_LINES; ++i) {
        const qreal y = body.top() + ((BUBBLE_FIRST_LINE + (BUBBLE_LINE_STEP * i)) * s);
        painter->drawLine(QPointF(body.left() + (BUBBLE_LINE_INSET * s), y),
                          QPointF(body.right() - (BUBBLE_LINE_INSET * s), y));
    }
}

/// @brief A note's icon: a sheet with a folded corner and lines of text
void paintNoteIcon(QPainter* painter, const QRectF& box, const QColor& color) {
    const qreal s = box.width();
    const QRectF sheet = partOf(box, NOTE_SHEET);
    const qreal fold = NOTE_FOLD * s;
    QPainterPath path;
    path.moveTo(sheet.topLeft());
    path.lineTo(sheet.topRight());
    path.lineTo(sheet.right(), sheet.bottom() - fold);
    path.lineTo(sheet.right() - fold, sheet.bottom());
    path.lineTo(sheet.bottomLeft());
    path.closeSubpath();
    QColor fill = color;
    fill.setAlphaF(ICON_FILL);
    painter->fillPath(path, fill);
    painter->setPen(QPen(color, ICON_PEN * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
    painter->drawLine(QPointF(sheet.right(), sheet.bottom() - fold),
                      QPointF(sheet.right() - fold, sheet.bottom() - fold));
    painter->drawLine(QPointF(sheet.right() - fold, sheet.bottom() - fold),
                      QPointF(sheet.right() - fold, sheet.bottom()));
    for (int i = 0; i < NOTE_LINES; ++i) {
        const qreal y = sheet.top() + ((NOTE_FIRST_LINE + (NOTE_LINE_STEP * i)) * s);
        painter->drawLine(QPointF(sheet.left() + (NOTE_LINE_INSET * s), y),
                          QPointF(sheet.right() - (NOTE_LINE_INSET * s), y));
    }
}

/// @brief A to-do's box, not checked (a to-do done has no card)
void paintCheckBox(QPainter* painter, const QRectF& box, const QColor& color) {
    const qreal s = box.width();
    const qreal inset = CHECK_INSET * s;
    painter->setPen(QPen(color, CHECK_PEN * s));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(box.adjusted(inset, inset, -inset, -inset), CHECK_RADIUS * s,
                             CHECK_RADIUS * s);
}

/// @brief The "..." of the menu button
void paintMoreDots(QPainter* painter, const QRectF& button, const QColor& color, qreal em) {
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    const qreal radius = 0.11 * em;
    const qreal step = 0.36 * em;
    const QPointF center = button.center();
    for (int i = -1; i <= 1; ++i) {
        painter->drawEllipse(QPointF(center.x() + (i * step), center.y()), radius, radius);
    }
}

/// @brief Where the parts a click finds are on a card
struct CardParts {
    QRectF icon;     ///< The kind's icon, or a to-do's box
    QRectF menu;     ///< The "..." button
    QRectF text;     ///< The text (its first line at the top)
    QRectF showAll;  ///< "Show all" (empty: the text is whole)
};

}  // namespace

// =============================================================================
// What is shown
// =============================================================================

void AnnotationCards::setSettings(const AnnotationCardSettings& settings) {
    m_settings = settings;
}

bool AnnotationCards::hasCard(AnnotationKind kind) const {
    if (!m_shown) {
        return false;
    }
    switch (kind) {
    case AnnotationKind::Comment:
        return m_settings.comments;
    case AnnotationKind::Todo:
        return m_settings.todos;
    case AnnotationKind::Note:
        return m_settings.notes;
    }
    return false;
}

void AnnotationCards::startText() {
    m_collapsedByDefault = m_settings.startCollapsed;
    m_toggled.clear();
    m_whole.clear();
    m_writing.reset();
    m_hovered.clear();
    m_hoveredPart.reset();
    m_selected.clear();
}

bool AnnotationCards::isCollapsed(const QString& id) const {
    return m_collapsedByDefault != m_toggled.contains(id);
}

void AnnotationCards::setCollapsed(const QString& id, bool collapsed) {
    if (collapsed == m_collapsedByDefault) {
        m_toggled.remove(id);
    } else {
        m_toggled.insert(id);
    }
}

void AnnotationCards::setAllCollapsed(bool collapsed) {
    m_collapsedByDefault = collapsed;
    m_toggled.clear();
}

void AnnotationCards::showWhole(const QString& id) {
    m_whole.insert(id);
}

int AnnotationCards::lineLimit(const QString& id) const {
    return m_settings.longLines > 0 && !m_whole.contains(id) ? m_settings.longLines : 0;
}

// =============================================================================
// Looks
// =============================================================================

QFont AnnotationCards::cardFont() const {
    // The family of the text, smaller: the cards look as the text they are under, and their
    // text is written on them as in the text (user's test of 16.11)
    QFont font = QGuiApplication::font();
    if (!m_textFont.family().isEmpty()) {
        font.setFamily(m_textFont.family());
    }
    const qreal share = std::clamp(m_settings.fontPercent, AnnotationCardSettings::MIN_FONT_PERCENT,
                                   AnnotationCardSettings::MAX_FONT_PERCENT) /
                        100.0;
    if (m_textFont.pointSizeF() > 0) {
        font.setPointSizeF(m_textFont.pointSizeF() * share);
    } else if (m_textFont.pixelSize() > 0) {
        font.setPixelSize(
            std::max(1, static_cast<int>(std::lround(m_textFont.pixelSize() * share))));
    }
    return font;
}

QFont AnnotationCards::cardFontAt(qreal scale) const {
    return scaledFont(cardFont(), scale);
}

qreal AnnotationCards::lineHeight() const {
    return metricsOf(cardFont()).lineHeight();
}

QColor AnnotationCards::kindColor(AnnotationKind kind) const {
    QColor color;
    switch (kind) {
    case AnnotationKind::Comment:
        color = m_colors.comment;
        break;
    case AnnotationKind::Todo:
        color = m_colors.todo;
        break;
    case AnnotationKind::Note:
        color = m_colors.note;
        break;
    }
    return color.isValid() ? color : m_colors.text;
}

QString AnnotationCards::kindTitle(AnnotationKind kind) {
    switch (kind) {
    case AnnotationKind::Comment:
        return tr("Comment");
    case AnnotationKind::Todo:
        return tr("To do");
    case AnnotationKind::Note:
        return tr("Note");
    }
    return tr("Comment");
}

void AnnotationCards::setHovered(const QString& id, std::optional<AnnotationCardPart> part) {
    m_hovered = id;
    m_hoveredPart = id.isEmpty() ? std::nullopt : part;
}

// =============================================================================
// Geometry
// =============================================================================

std::vector<AnnotationMark> AnnotationCards::cardMarks(const QTextBlock& block) const {
    std::vector<AnnotationMark> marks;
    // A paragraph in a cell of a table has none: a card as wide as the text would cover the
    // cells beside it, so its annotations keep their marks, as in the page view
    if (!m_shown || !block.isValid() || tableOf(block) != nullptr) {
        return marks;
    }
    for (const AnnotationMark& mark : annotationMarksIn(block)) {
        if (hasCard(mark.kind)) {
            marks.push_back(mark);
        }
    }

    // A new one written in the frame: its room among the cards, in the order of its place
    // (after the marks already there)
    if (m_writing && m_writing->id.isEmpty() && m_writing->block == block.blockNumber()) {
        AnnotationMark writing;
        writing.offset = m_writing->offset;
        writing.kind = m_writing->kind;
        writing.author = m_writing->author;
        writing.created = QDateTime::currentDateTime();
        const auto after =
            std::ranges::upper_bound(marks, writing.offset, {}, &AnnotationMark::offset);
        marks.insert(after, writing);
    }
    return marks;
}

namespace {

/// @brief Everything a card needs to be measured and drawn
struct CardContext {
    const Metrics* metrics = nullptr;  ///< Not null: the fonts and sizes of the cards
    bool compact = false;              ///< Whether the cards are compact
};

/// @brief The text of a card as it is broken into lines (a compact one with its author and
///        date at its end, in the smaller font)
int layOutCardText(QTextLayout& layout, const AnnotationMark& mark, const CardContext& context,
                   qreal width, const QColor& secondary) {
    const Metrics& m = *context.metrics;
    QString text = mark.text.trimmed().isEmpty() ? AnnotationCards::tr("(no text)") : mark.text;
    QList<QTextLayout::FormatRange> formats;
    if (context.compact) {
        QStringList made;
        if (!mark.author.trimmed().isEmpty()) {
            made << mark.author.trimmed();
        }
        if (const QString date = shortDate(mark.created); !date.isEmpty()) {
            made << date;
        }
        if (!made.isEmpty()) {
            // A no-break space keeps the dash with the author
            const QString meta = QString(QChar(0x00A0)) + QChar(0x2013) + QLatin1Char(' ') +
                                 made.join(QStringLiteral(", "));
            QTextLayout::FormatRange range;
            range.start = static_cast<int>(text.size());
            range.length = static_cast<int>(meta.size());
            range.format.setFont(m.small);
            if (secondary.isValid()) {
                range.format.setForeground(secondary);
            }
            formats << range;
            text += meta;
        }
    }
    return breakLines(layout, layoutText(text), m.text, width, m.lineHeight(), formats);
}

/// @brief The width of a card's text
qreal textWidthOf(const QRectF& card, const CardContext& context) {
    const Metrics& m = *context.metrics;
    if (context.compact) {
        return card.width() - ((PAD_LEFT + ICON + (2 * GAP) + MENU_WIDTH + MENU_EDGE) * m.em);
    }
    return card.width() - ((PAD_LEFT + PAD_RIGHT) * m.em);
}

/// @brief Where the parts of a card are, from its rectangle and the lines its text shows
CardParts partsOf(const QRectF& card, const CardContext& context, int shownLines, bool cut) {
    const Metrics& m = *context.metrics;
    CardParts parts;
    const qreal menuLeft = card.right() - ((MENU_EDGE + MENU_WIDTH) * m.em);
    if (context.compact) {
        const qreal top = card.top() + (COMPACT_PAD * m.em);
        parts.icon = QRectF(card.left() + (PAD_LEFT * m.em),
                            top + ((m.lineHeight() - (ICON * m.em)) / 2), ICON * m.em,
                            ICON * m.em);
        parts.menu = QRectF(menuLeft, top + ((m.lineHeight() - (MENU_HEIGHT * m.em)) / 2),
                            MENU_WIDTH * m.em, MENU_HEIGHT * m.em);
        parts.text = QRectF(parts.icon.right() + (GAP * m.em), top, textWidthOf(card, context),
                            shownLines * m.lineHeight());
    } else {
        const qreal top = card.top() + (PAD_TOP * m.em);
        const qreal header = m.headerHeight();
        parts.icon = QRectF(card.left() + (PAD_LEFT * m.em), top + ((header - (ICON * m.em)) / 2),
                            ICON * m.em, ICON * m.em);
        parts.menu = QRectF(menuLeft, top + ((header - (MENU_HEIGHT * m.em)) / 2),
                            MENU_WIDTH * m.em, MENU_HEIGHT * m.em);
        parts.text = QRectF(card.left() + (PAD_LEFT * m.em), top + header + (TEXT_GAP * m.em),
                            textWidthOf(card, context), shownLines * m.lineHeight());
    }
    if (cut) {
        const QString showAll = AnnotationCards::tr("Show all");
        parts.showAll = QRectF(parts.text.left(), parts.text.bottom() + (TEXT_GAP * m.em),
                               QFontMetricsF(m.link).horizontalAdvance(showAll), m.linkHeight());
    }
    return parts;
}

/// @brief The height of a card whose text (and "Show all") takes @p text
qreal cardHeightFor(qreal text, const CardContext& context) {
    const Metrics& m = *context.metrics;
    return context.compact ? (2 * COMPACT_PAD * m.em) + std::max(text, MENU_HEIGHT * m.em)
                           : ((PAD_TOP + TEXT_GAP + PAD_BOTTOM) * m.em) + m.headerHeight() + text;
}

/// @brief The height of a card, and the lines of its text it shows (AnnotationCardBox::
///        shownLines)
/// @param written The height of the text written on the card written on
/// @param limit The lines a long text shows; 0: it is shown whole
qreal measureCard(AnnotationCardBox& card, const CardContext& context, qreal cardWidth,
                  qreal written, int limit) {
    const Metrics& m = *context.metrics;
    if (card.writing) {
        // Its header as it is, its text as high as the text written
        return cardHeightFor(std::max(written, m.lineHeight()), context);
    }
    if (card.collapsed) {
        return m.lineCardHeight();
    }
    QTextLayout layout;
    const QRectF probe(0.0, 0.0, cardWidth, 0.0);
    const int lines = layOutCardText(layout, card.mark, context, textWidthOf(probe, context), {});
    const bool cut = limit > 0 && lines > limit;
    card.shownLines = cut ? limit : 0;
    const int shown = cut ? limit : lines;
    return cardHeightFor((shown * m.lineHeight()) + (cut ? (TEXT_GAP * m.em) + m.linkHeight() : 0.0),
                         context);
}

/// @brief Where a paragraph's cards are across it
struct CardColumn {
    qreal left = 0.0;
    qreal width = 0.0;
};

/// @brief As far from the text's right edge as from its left (test of 22.11); a card narrower
///        than the narrowest in the middle
/// @param sideMargin The room on each side; negative: the cards' indent of old
CardColumn cardColumn(qreal width, qreal sideMargin, const Metrics& m) {
    const qreal side = sideMargin >= 0.0 ? sideMargin : INDENT * m.em;
    const qreal cardWidth = std::max(MIN_WIDTH * m.em, width - (2.0 * side));
    const qreal left = width - (2.0 * side) >= cardWidth ? side
                                                       : std::max(0.0, (width - cardWidth) / 2.0);
    return {.left = left, .width = cardWidth};
}

/// @brief The part of a card at a point in it, and on its text the point in the text
void findPart(AnnotationCardHit& hit, const AnnotationCardBox& card, const CardContext& context,
              const QPointF& point) {
    if (card.collapsed) {
        hit.part = AnnotationCardPart::Line;
        return;
    }
    const Metrics& m = *context.metrics;
    const int shown = card.shownLines;
    const CardParts parts = partsOf(card.rect, context, shown, shown > 0);
    // The text: from its first line to the bottom padding, or to "Show all"
    QRectF text = parts.text;
    const qreal bottomPad = (context.compact ? COMPACT_PAD : PAD_BOTTOM) * m.em;
    text.setBottom(shown > 0 ? parts.text.top() + (shown * m.lineHeight())
                             : card.rect.bottom() - bottomPad);
    const QRectF doneBox = parts.icon.adjusted(-0.2 * m.em, -0.2 * m.em, 0.2 * m.em, 0.2 * m.em);
    if (parts.menu.contains(point)) {
        hit.part = AnnotationCardPart::Menu;
    } else if (card.mark.kind == AnnotationKind::Todo && doneBox.contains(point)) {
        hit.part = AnnotationCardPart::Done;
    } else if (!parts.showAll.isEmpty() && parts.showAll.contains(point)) {
        hit.part = AnnotationCardPart::ShowAll;
    } else if (text.contains(point)) {
        hit.part = AnnotationCardPart::Text;
        hit.inText = point - text.topLeft();
    }
}

}  // namespace

std::vector<AnnotationCardBox> AnnotationCards::cardsOf(const QTextBlock& block, qreal top,
                                                        qreal width) const {
    std::vector<AnnotationCardBox> cards;
    const std::vector<AnnotationMark> marks = cardMarks(block);
    if (marks.empty()) {
        return cards;
    }
    const Metrics m = metricsOf(cardFont());
    const CardContext context{.metrics = &m, .compact = m_settings.compact};
    const CardColumn column = cardColumn(width, m_sideMargin, m);
    const qreal written = m_writing ? m_writing->height : 0.0;

    qreal y = top + (TOP_GAP * m.em);
    for (const AnnotationMark& mark : marks) {
        AnnotationCardBox card;
        card.mark = mark;
        card.writing = m_writing && (mark.id.isEmpty() || mark.id == m_writing->id);
        card.collapsed = !card.writing && isCollapsed(mark.id);
        if (card.collapsed && !m_settings.collapsedLine) {
            continue;  // its mark alone
        }
        const qreal height = measureCard(card, context, column.width, written, lineLimit(mark.id));
        if (!cards.empty()) {
            y += CARD_GAP * m.em;
        }
        card.rect = QRectF(column.left, y, column.width, height);
        y += height;
        cards.push_back(card);
    }
    return cards;
}

qreal AnnotationCards::spaceBelow(const QTextBlock& block, qreal width) const {
    const std::vector<AnnotationCardBox> cards = cardsOf(block, 0.0, width);
    if (cards.empty()) {
        return 0.0;
    }
    const qreal em = metricsOf(cardFont()).em;
    return cards.back().rect.bottom() + (BOTTOM_GAP * em);
}

std::optional<AnnotationCardHit> AnnotationCards::hitTest(const QTextBlock& block, qreal top,
                                                          qreal width, const QPointF& point) const {
    if (point.y() < top) {
        return std::nullopt;
    }
    const Metrics m = metricsOf(cardFont());
    const CardContext context{.metrics = &m, .compact = m_settings.compact};
    for (const AnnotationCardBox& card : cardsOf(block, top, width)) {
        if (card.writing || !card.rect.contains(point)) {
            continue;
        }
        AnnotationCardHit hit;
        hit.id = card.mark.id;
        hit.rect = card.rect;
        findPart(hit, card, context, point);
        return hit;
    }
    return std::nullopt;
}

QRectF AnnotationCards::writingTextRect(const QTextBlock& block, qreal top, qreal width) const {
    if (!m_writing) {
        return {};
    }
    const Metrics m = metricsOf(cardFont());
    const CardContext context{.metrics = &m, .compact = m_settings.compact};
    for (const AnnotationCardBox& card : cardsOf(block, top, width)) {
        if (card.writing) {
            QRectF text = partsOf(card.rect, context, 0, false).text;
            text.setHeight(std::max(m_writing->height, m.lineHeight()));
            return text;
        }
    }
    return {};
}

// =============================================================================
// Drawing
// =============================================================================

namespace {

/// @brief Draw the first @p shown lines of a card's text, as @p layout breaks it (document
///        units), at @p box: in pixels of the view, in @p font (the text's at the view's
///        @p scale, as the frame written on a card has it), the last one with an ellipsis when
///        the text is @p cut short
void drawCardText(QPainter* painter, const QTextLayout& layout, int shown, bool cut,
                  const QRectF& box, qreal scale, const QFont& font) {
    QTextLayout view(layout.text(), font);
    view.setTextOption(layout.textOption());
    QList<QTextLayout::FormatRange> formats = layout.formats();
    for (QTextLayout::FormatRange& range : formats) {
        if (range.format.hasProperty(QTextFormat::FontPointSize) ||
            range.format.hasProperty(QTextFormat::FontPixelSize)) {
            range.format.setFont(scaledFont(range.format.font(), scale));
        }
    }
    view.setFormats(formats);
    // The same lines, each in the middle of its line box
    view.beginLayout();
    for (int i = 0; i < shown && i < layout.lineCount(); ++i) {
        const QTextLine source = layout.lineAt(i);
        QTextLine line = view.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setNumColumns(source.textLength());
        line.setPosition(
            QPointF(0.0, ((source.y() + (source.height() / 2)) * scale) - (line.height() / 2)));
    }
    view.endLayout();

    painter->save();
    painter->scale(1.0 / scale, 1.0 / scale);
    const QPointF origin = box.topLeft() * scale;
    for (int i = 0; i < view.lineCount(); ++i) {
        const QTextLine line = view.lineAt(i);
        if (cut && i == view.lineCount() - 1) {
            QString rest = view.text().mid(line.textStart());
            rest.replace(QChar::LineSeparator, QLatin1Char(' '));
            painter->setFont(font);
            painter->drawText(QPointF(origin.x(), origin.y() + line.y() + line.ascent()),
                              QFontMetricsF(font).elidedText(rest.simplified(), Qt::ElideRight,
                                                             box.width() * scale));
        } else {
            line.draw(painter, origin);
        }
    }
    painter->restore();
}

/// @brief Draws the cards of a paragraph, card by card
class CardPainter {
public:
    /// @param cards Their looks, and the cards gone to and under the mouse
    CardPainter(QPainter* painter, const AnnotationCards& cards, const CardContext& context)
        : m_painter(painter), m_cards(&cards), m_context(&context),
          m_tint(std::clamp(cards.settings().tintPercent, AnnotationCardSettings::MIN_TINT_PERCENT,
                            AnnotationCardSettings::MAX_TINT_PERCENT) /
                 static_cast<qreal>(AnnotationCardSettings::USUAL_TINT_PERCENT)) {
        // The texts in pixels of the view, in the font the frame written on a card has
        const qreal transformScale = painter->worldTransform().m11();
        m_viewScale = transformScale > 0.0 ? transformScale : 1.0;
        m_viewFont = cards.cardFontAt(m_viewScale);
    }

    void paint(const AnnotationCardBox& card) const {
        const qreal radius = RADIUS * m_context->metrics->em;
        QPainterPath shape;
        shape.addRoundedRect(card.rect, radius, radius);
        if (card.collapsed) {
            paintLine(card, shape);
        } else {
            paintCard(card, shape);
        }
    }

private:
    [[nodiscard]] gui::AnnotationCardColors colorsOf(AnnotationKind kind, qreal tint) const {
        const AnnotationCards::Colors& colors = m_cards->colors();
        return gui::annotationCardColors(m_cards->kindColor(kind), colors.paper, colors.text, tint);
    }

    /// The bar in the kind's color on the left of a card
    void paintBar(const QPainterPath& shape, const QRectF& rect, const QColor& color) const {
        m_painter->save();
        m_painter->setClipPath(shape);
        const qreal width = BAR * m_context->metrics->em;
        m_painter->fillRect(QRectF(rect.left(), rect.top(), width, rect.height()), color);
        m_painter->restore();
    }

    /// A collapsed one: a line with the start of its text, in less of the kind's color
    void paintLine(const AnnotationCardBox& card, const QPainterPath& shape) const {
        const Metrics& m = *m_context->metrics;
        const QRectF& rect = card.rect;
        const gui::AnnotationCardColors colors = colorsOf(card.mark.kind, m_tint * LINE_TINT);
        m_painter->fillPath(shape, colors.background);
        paintBar(shape, rect, colors.kind);

        const qreal middle = rect.center().y();
        qreal x = rect.left() + (PAD_LEFT * m.em);
        // The arrow of a collapsed one
        const qreal arrow = ARROW * m.em;
        QPainterPath triangle;
        triangle.moveTo(x, middle - arrow);
        triangle.lineTo(x + (arrow * ARROW_LENGTH), middle);
        triangle.lineTo(x, middle + arrow);
        triangle.closeSubpath();
        m_painter->fillPath(triangle, colors.kindName);
        x += (arrow * ARROW_LENGTH) + (GAP * m.em);
        const qreal icon = ICON * m.em * LINE_FONT;
        if (card.mark.kind != AnnotationKind::Todo) {
            paintIcon(card.mark.kind, QRectF(x, middle - (icon / 2), icon, icon), colors.kindName);
            x += icon + (GAP * m.em);
        }
        const QString name = AnnotationCards::kindTitle(card.mark.kind) + QLatin1Char(':');
        const QFontMetricsF nameMetrics(m.lineName);
        const qreal baseline = middle + ((nameMetrics.ascent() - nameMetrics.descent()) / 2.0);
        m_painter->setFont(m.lineName);
        m_painter->setPen(colors.kindName);
        m_painter->drawText(QPointF(x, baseline), name);
        x += nameMetrics.horizontalAdvance(name) + (GAP * m.em);
        const QString first = card.mark.text.trimmed().section(QLatin1Char('\n'), 0, 0);
        const qreal room = rect.right() - (PAD_RIGHT * m.em) - x;
        if (room > 0 && !first.isEmpty()) {
            m_painter->setFont(m.line);
            m_painter->setPen(colors.secondary);
            m_painter->drawText(QPointF(x, baseline),
                                QFontMetricsF(m.line).elidedText(first, Qt::ElideRight, room));
        }
    }

    void paintCard(const AnnotationCardBox& card, const QPainterPath& shape) const {
        const Metrics& m = *m_context->metrics;
        const gui::AnnotationCardColors colors = colorsOf(card.mark.kind, m_tint);
        // A rounded card with a light shadow, the bar in the kind's color on the left
        m_painter->fillPath(shape.translated(0.0, SHADOW * m.em),
                            m_cards->colors().paper.darker(SHADOW_DARKER));
        m_painter->fillPath(shape, colors.background);
        paintBar(shape, card.rect, colors.kind);
        paintOutline(card);

        const CardParts parts = partsOf(card.rect, *m_context, card.shownLines, card.shownLines > 0);
        // The kind's icon, or a to-do's box
        paintIcon(card.mark.kind, parts.icon, colors.kindName);
        paintMenu(card, parts.menu, colors);
        if (!m_context->compact) {
            paintHeader(card, parts, colors);
        }
        // The one written on has the frame over its text
        if (!card.writing) {
            paintText(card, parts, colors);
        }
    }

    /// The card of the annotation gone to has an outline
    void paintOutline(const AnnotationCardBox& card) const {
        const QString& selected = m_cards->selected();
        const QColor& outline = m_cards->colors().selection;
        if (selected.isEmpty() || card.mark.id != selected || !outline.isValid()) {
            return;
        }
        const Metrics& m = *m_context->metrics;
        const qreal radius = RADIUS * m.em;
        const qreal out = (OUTLINE_GAP * m.em) + (OUTLINE * m.em / 2.0);
        m_painter->setPen(QPen(outline, OUTLINE * m.em));
        m_painter->setBrush(Qt::NoBrush);
        m_painter->drawRoundedRect(card.rect.adjusted(-out, -out, out, out), radius + out,
                                   radius + out);
    }

    /// The kind's icon; a to-do's box
    void paintIcon(AnnotationKind kind, const QRectF& icon, const QColor& color) const {
        switch (kind) {
        case AnnotationKind::Comment:
            paintCommentIcon(m_painter, icon, color);
            break;
        case AnnotationKind::Note:
            paintNoteIcon(m_painter, icon, color);
            break;
        case AnnotationKind::Todo: {
            const qreal box = CHECK * m_context->metrics->em;
            QRectF check(0.0, 0.0, box, box);
            check.moveCenter(icon.center());
            paintCheckBox(m_painter, check, color);
            break;
        }
        }
    }

    /// The "..." button: shown on the card under the mouse and on the one gone to (not on the
    /// one written on)
    void paintMenu(const AnnotationCardBox& card, const QRectF& menu,
                   const gui::AnnotationCardColors& colors) const {
        const bool hovered = card.mark.id == m_cards->hovered();
        if (card.writing || (!hovered && card.mark.id != m_cards->selected())) {
            return;
        }
        const Metrics& m = *m_context->metrics;
        if (hovered && m_cards->hoveredPart() == AnnotationCardPart::Menu) {
            m_painter->setPen(Qt::NoPen);
            m_painter->setBrush(gui::mixedColor(colors.background, colors.kind, MENU_HOVER));
            m_painter->drawRoundedRect(menu, MENU_RADIUS * m.em, MENU_RADIUS * m.em);
        }
        paintMoreDots(m_painter, menu, colors.secondary, m.em);
    }

    /// The header: the kind, the author and on the right the date
    void paintHeader(const AnnotationCardBox& card, const CardParts& parts,
                     const gui::AnnotationCardColors& colors) const {
        const Metrics& m = *m_context->metrics;
        const qreal headerTop = card.rect.top() + (PAD_TOP * m.em);
        const qreal header = m.headerHeight();
        const QFontMetricsF small(m.small);
        const QFontMetricsF bold(m.kindName);
        const qreal baseline = headerTop + ((header + bold.ascent() - bold.descent()) / 2.0);
        qreal x = parts.icon.right() + (GAP * m.em);
        const QString name = AnnotationCards::kindTitle(card.mark.kind);
        m_painter->setFont(m.kindName);
        m_painter->setPen(colors.kindName);
        m_painter->drawText(QPointF(x, baseline), name);
        x += bold.horizontalAdvance(name) + (GAP * m.em);

        qreal right = parts.menu.left() - (GAP * m.em);
        m_painter->setFont(m.small);
        m_painter->setPen(colors.secondary);
        const QString date = longDate(card.mark.created);
        const qreal dateWidth = small.horizontalAdvance(date);
        if (!date.isEmpty() && right - dateWidth > x) {
            m_painter->drawText(QPointF(right - dateWidth, baseline), date);
            right -= dateWidth + (GAP * m.em);
        }
        const QString author = card.mark.author.trimmed();
        if (!author.isEmpty() && right > x) {
            m_painter->drawText(QPointF(x, baseline),
                                small.elidedText(author, Qt::ElideRight, right - x));
        }
    }

    /// The text, as it was written; a long one cut short, with "Show all" under it
    void paintText(const AnnotationCardBox& card, const CardParts& parts,
                   const gui::AnnotationCardColors& colors) const {
        const Metrics& m = *m_context->metrics;
        const bool cut = card.shownLines > 0;
        QTextLayout layout;
        const int lines =
            layOutCardText(layout, card.mark, *m_context, parts.text.width(), colors.secondary);
        m_painter->setPen(colors.text);
        drawCardText(m_painter, layout, cut ? std::min(card.shownLines, lines) : lines, cut,
                     parts.text, m_viewScale, m_viewFont);
        if (!cut) {
            return;
        }
        m_painter->setFont(m.link);
        m_painter->setPen(colors.kindName);
        const QFontMetricsF link(m.link);
        const QRectF& showAll = parts.showAll;
        m_painter->drawText(
            QPointF(showAll.left(),
                    showAll.top() + ((showAll.height() + link.ascent() - link.descent()) / 2)),
            AnnotationCards::tr("Show all"));
    }

    QPainter* m_painter;              ///< Not null: the painter of the view
    const AnnotationCards* m_cards;   ///< Not null: their looks, gone to and under the mouse
    const CardContext* m_context;     ///< Not null: the sizes of the cards
    qreal m_tint;                     ///< How much of the kinds' colors, 1: the usual
    qreal m_viewScale = 1.0;          ///< The pixels of the view in a unit of the painter
    QFont m_viewFont;                 ///< The font of the texts in pixels of the view
};

}  // namespace

void AnnotationCards::paint(QPainter* painter, const QTextBlock& block, qreal top,
                            qreal width) const {
    const std::vector<AnnotationCardBox> cards = cardsOf(block, top, width);
    if (cards.empty()) {
        return;
    }
    const Metrics m = metricsOf(cardFont());
    const CardContext context{.metrics = &m, .compact = m_settings.compact};
    const CardPainter cardPainter(painter, *this, context);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);
    for (const AnnotationCardBox& card : cards) {
        cardPainter.paint(card);
    }
    painter->restore();
}

}  // namespace kalahari::editor
