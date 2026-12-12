// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file print_sheet_preview.cpp
/// @brief SheetPreview: a side of a sheet as it comes out of the printer, in File > Print

#include "kalahari/gui/dialogs/detail/print_sheet_preview.h"

#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/book_print.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/dialogs/print_book_dialog.h"

#include <QColor>
#include <QEvent>
#include <QImage>
#include <QKeyEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSize>
#include <QSizePolicy>
#include <QString>
#include <QStyle>
#include <QStyleOptionFocusRect>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The lowest the sheet of the preview gets, in lines of the window's text
constexpr int PREVIEW_LINES = 8;
/// The narrowest the preview gets, in average letters of the window's text
constexpr int MIN_WIDTH_LETTERS = 10;
/// The room around the sheet in the preview, in pixels
constexpr int PREVIEW_MARGIN = 10;
/// How far a turn of the wheel or an arrow scrolls a sheet as wide as the preview, in lines
constexpr int SCROLL_LINES = 3;
/// Below this lightness the window's theme is dark: the preview's desk is the dark one
constexpr int DARK_LIGHTNESS = 128;
/// The steps of a turn of the wheel of a mouse
constexpr int WHEEL_STEP = 120;

}  // namespace

SheetPreview::SheetPreview(QWidget* parent) : QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(fontMetrics().height() * PREVIEW_LINES);
    // The desk and the paper follow the theme and the colors of the editor
    auto& themes = core::ThemeManager::getInstance();
    connect(&themes, &core::ThemeManager::themeStyleChanged, this, [this]() { redraw(); });
    connect(&themes, &core::ThemeManager::editorColorsChanged, this, [this]() { redraw(); });
}

void SheetPreview::setKeyHandler(std::function<void(int key)> handler) {
    m_keyHandler = std::move(handler);
}

void SheetPreview::setScrollBar(QScrollBar* bar) {
    m_bar = bar;
    connect(bar, &QScrollBar::valueChanged, this, [this]() { update(); });
    updateScrollBar();
}

void SheetPreview::setZoom(PrintBookDialog::Zoom zoom) {
    m_zoom = zoom;
    if (m_bar != nullptr) {
        m_bar->setValue(0);
    }
    redraw();
    updateScrollBar();
}

void SheetPreview::setSheet(Sheet sheet) {
    const bool otherSide = sheet.side != m_sheet.side || m_sheet.pages == nullptr;
    m_sheet = std::move(sheet);
    m_message.clear();
    if (otherSide && m_bar != nullptr) {
        m_bar->setValue(0);
    }
    redraw();
    updateScrollBar();
}

void SheetPreview::setMessage(const QString& text) {
    m_sheet = Sheet();
    m_message = text;
    redraw();
    updateScrollBar();
}

QSize SheetPreview::sizeHint() const {
    return minimumSizeHint();
}

QSize SheetPreview::minimumSizeHint() const {
    return {fontMetrics().averageCharWidth() * MIN_WIDTH_LETTERS, minimumHeight()};
}

void SheetPreview::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.fillRect(rect(), deskColor());
    if (hasSheet()) {
        const QRect area = sheetRect();
        if (m_image.isNull() || m_image.size() != area.size() * devicePixelRatioF()) {
            m_image = sheetImage(area.size());
        }
        painter.drawImage(area, m_image);
        painter.setPen(palette().color(QPalette::Mid));
        painter.drawRect(area.adjusted(0, 0, -1, -1));
    } else if (!m_message.isEmpty()) {
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(rect().adjusted(PREVIEW_MARGIN, PREVIEW_MARGIN, -PREVIEW_MARGIN,
                                         -PREVIEW_MARGIN),
                         Qt::AlignCenter | Qt::TextWordWrap, m_message);
    }
    if (hasFocus()) {
        QStyleOptionFocusRect option;
        option.initFrom(this);
        option.rect = rect().adjusted(1, 1, -1, -1);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, this);
    }
}

void SheetPreview::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
        case Qt::Key_Home:
        case Qt::Key_End:
            if (m_keyHandler) {
                m_keyHandler(event->key());
            }
            event->accept();
            return;
        case Qt::Key_Up:
        case Qt::Key_Down:
            // A sheet as wide as the preview scrolls
            if (scrolls()) {
                m_bar->setValue(m_bar->value() + ((event->key() == Qt::Key_Down ? 1 : -1) *
                                                     m_bar->singleStep()));
                event->accept();
                return;
            }
            QWidget::keyPressEvent(event);
            return;
        default:
            QWidget::keyPressEvent(event);
    }
}

void SheetPreview::wheelEvent(QWheelEvent* event) {
    if (!scrolls()) {
        QWidget::wheelEvent(event);
        return;
    }
    m_bar->setValue(m_bar->value() -
                    (event->angleDelta().y() * m_bar->singleStep() / WHEEL_STEP));
    event->accept();
}

void SheetPreview::resizeEvent(QResizeEvent* event) {
    m_image = QImage();
    updateScrollBar();
    QWidget::resizeEvent(event);
}

void SheetPreview::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        m_image = QImage();
    }
    QWidget::changeEvent(event);
}

bool SheetPreview::hasSheet() const {
    return m_sheet.pages != nullptr && !m_sheet.paper.isEmpty();
}

bool SheetPreview::scrolls() const {
    return m_zoom == PrintBookDialog::Zoom::Width && m_bar != nullptr &&
           m_bar->maximum() > 0;
}

void SheetPreview::redraw() {
    m_image = QImage();
    update();
}

void SheetPreview::updateScrollBar() {
    if (m_bar == nullptr) {
        return;
    }
    const bool width = m_zoom == PrintBookDialog::Zoom::Width;
    int range = 0;
    if (width && hasSheet()) {
        const double room = std::max(0, this->width() - (2 * PREVIEW_MARGIN));
        const double high = room * m_sheet.paper.height() / m_sheet.paper.width();
        range = std::max(0, static_cast<int>(std::ceil(high)) + (2 * PREVIEW_MARGIN) -
                                height());
    }
    m_bar->setRange(0, range);
    m_bar->setPageStep(std::max(1, height()));
    m_bar->setSingleStep(fontMetrics().height() * SCROLL_LINES);
    // Shown all the while for a sheet as wide as the preview: the preview keeps its width
    m_bar->setVisible(width);
}

QColor SheetPreview::deskColor() const {
    const auto& themes = core::ThemeManager::getInstance();
    const editor::EditorColors defaults;
    const bool dark = palette().color(QPalette::Window).lightness() < DARK_LIGHTNESS;
    return dark ? themes.editorColor(editor::DARK_PAPER_COLOR_KEYS.desk,
                                     defaults.continuous.deskDark)
                : themes.editorColor(editor::LIGHT_PAPER_COLOR_KEYS.desk,
                                     defaults.continuous.deskLight);
}

QRect SheetPreview::sheetRect() const {
    const QRectF room = QRectF(rect()).adjusted(PREVIEW_MARGIN, PREVIEW_MARGIN,
                                                -PREVIEW_MARGIN, -PREVIEW_MARGIN);
    if (m_zoom == PrintBookDialog::Zoom::Width) {
        const double scale = std::max(0.0, room.width() / m_sheet.paper.width());
        const int scrolled = m_bar != nullptr ? m_bar->value() : 0;
        return QRectF(QPointF(room.left(), room.top() - scrolled), m_sheet.paper * scale)
            .toAlignedRect();
    }
    const double scale = std::max(0.0, std::min(room.width() / m_sheet.paper.width(),
                                                room.height() / m_sheet.paper.height()));
    QRectF sheet(QPointF(0, 0), m_sheet.paper * scale);
    sheet.moveCenter(room.center());
    return sheet.toAlignedRect();
}

QImage SheetPreview::sheetImage(const QSize& size) const {
    const qreal ratio = devicePixelRatioF();
    QImage image(size * ratio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    // The paper: the light paper of the editor, whose colors the pages have
    const auto& themes = core::ThemeManager::getInstance();
    const editor::EditorColors defaults;
    image.fill(themes.editorColor(editor::LIGHT_PAPER_COLOR_KEYS.paper,
                                  defaults.continuous.backgroundLight));
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.scale(size.width() / m_sheet.paper.width(),
                      size.height() / m_sheet.paper.height());
        editor::paintSheetSide(&painter, *m_sheet.pages, m_sheet.side, m_sheet.paper,
                               m_sheet.printable, m_sheet.options);
    }
    if (m_sheet.gray) {
        image = image.convertToFormat(QImage::Format_Grayscale8);
        image.setDevicePixelRatio(ratio);
    }
    return image;
}

}  // namespace kalahari::gui::dialogs
