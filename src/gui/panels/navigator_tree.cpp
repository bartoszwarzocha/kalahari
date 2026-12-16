// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_tree.cpp
/// @brief The tree of the Navigator: the drag and drop of its elements and materials, and the
///        marks at the right of its rows

#include "kalahari/gui/panels/detail/navigator_tree.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDropEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QLatin1Char>
#include <QLatin1String>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QRect>
#include <QRectF>
#include <QStringList>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QTimerEvent>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::gui::navigator {

namespace {

/// Room between the name of a node and its number, in multiples of the width of a space
constexpr int COUNT_GAP = 3;
/// Room between the number of a node and the right edge of the tree, in multiples of the width
/// of a space
constexpr int COUNT_MARGIN = 4;
/// Milliseconds before a collapsed group or section that a dragged element rests on opens
constexpr int AUTO_EXPAND_DELAY = 700;
/// The width of the rim of a card's dot and of the frame of a drop from outside the program
constexpr qreal RIM_WIDTH = 1.0;
constexpr int FRAME_WIDTH = 2;
/// The smallest dot of a card, in pixels
constexpr int MIN_DOT_SIZE = 4;

/// The colors of a row in state @p state: of a disabled, an active or an inactive one
QPalette::ColorGroup colorGroupOf(QStyle::State state) {
    if (!state.testFlag(QStyle::State_Enabled)) {
        return QPalette::Disabled;
    }
    return state.testFlag(QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
}

/// The room between the name and the number or the dot
int gapOf(const QFontMetrics& metrics) {
    return COUNT_GAP * metrics.horizontalAdvance(QLatin1Char(' '));
}

/// The room between the number or the dot and the right edge of the row
int marginOf(const QFontMetrics& metrics) {
    return COUNT_MARGIN * metrics.horizontalAdvance(QLatin1Char(' '));
}

/// The dot of a card: half the height of a letter
int dotSizeOf(const QFontMetrics& metrics) {
    return std::max(MIN_DOT_SIZE, metrics.height() / 2);
}

/// The room at the right of the name: for the number or the dot, the gap and the margin
int roomOf(const QFontMetrics& metrics, const QString& number, const QColor& color) {
    const int mark = color.isValid() ? dotSizeOf(metrics) : metrics.horizontalAdvance(number);
    return mark + gapOf(metrics) + marginOf(metrics);
}

/// What the row of @p index shows at its right: its number or its note, and the color of a
/// card; nothing when it has none of them
struct RowMark {
    QString number;
    QColor color;

    explicit RowMark(const QModelIndex& index)
        : color(index.data(COLOR_ROLE).value<QColor>()) {
        const QVariant count = index.data(COUNT_ROLE);
        number = count.isValid() ? QLocale().toString(count.toInt())
                                 : index.data(NOTE_ROLE).toString();
    }

    [[nodiscard]] bool isEmpty() const { return number.isEmpty() && !color.isValid(); }
};

}  // namespace

void CountDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                          const QModelIndex& index) const {
    const RowMark mark(index);
    if (mark.isEmpty()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    QStyleOptionViewItem item(option);
    initStyleOption(&item, index);
    const QWidget* widget = option.widget;
    const QStyle* style = widget != nullptr ? widget->style() : QApplication::style();
    const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &item, widget);
    item.text = item.fontMetrics.elidedText(
        item.text, item.textElideMode,
        std::max(0, textRect.width() - roomOf(item.fontMetrics, mark.number, mark.color)));
    style->drawControl(QStyle::CE_ItemViewItem, &item, painter, widget);

    painter->save();
    const QRect right = textRect.adjusted(0, 0, -marginOf(item.fontMetrics), 0);
    if (mark.color.isValid()) {
        // A dot of the color, with a rim that keeps a light or dark one on any row
        const int size = dotSizeOf(item.fontMetrics);
        const QRectF dot(right.right() - size + 1, right.center().y() - (size / 2.0) + 1, size,
                         size);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(option.palette.color(QPalette::Mid), RIM_WIDTH));
        painter->setBrush(mark.color);
        painter->drawEllipse(dot);
    } else {
        // On the selected row in the color of its text, elsewhere grey
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        painter->setFont(item.font);
        painter->setPen(option.palette.color(
            colorGroupOf(option.state),
            selected ? QPalette::HighlightedText : QPalette::PlaceholderText));
        painter->drawText(right, Qt::AlignRight | Qt::AlignVCenter, mark.number);
    }
    painter->restore();
}

QSize CountDelegate::sizeHint(const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    if (const RowMark mark(index); !mark.isEmpty()) {
        size.rwidth() += roomOf(option.fontMetrics, mark.number, mark.color);
    }
    return size;
}

NavigatorTree::NavigatorTree(const core::ProjectManager& book, Requests requests, QWidget* parent)
    : QTreeWidget(parent), m_book(book), m_requests(std::move(requests)) {}

bool NavigatorTree::canPasteHere() const {
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    return m_requests.takesMaterials() && mime != nullptr &&
           (mime->hasUrls() || mime->hasImage() || mime->hasText());
}

void NavigatorTree::pasteHere() {
    m_requests.addMaterials(IncomingMaterials::of(QGuiApplication::clipboard()->mimeData()),
                            materialLinkOf(currentItem()));
}

void NavigatorTree::dragEnterEvent(QDragEnterEvent* event) {
    if (takesFromOutside(event)) {
        showDrop(event);
        return;
    }
    QTreeWidget::dragEnterEvent(event);
}

void NavigatorTree::dragMoveEvent(QDragMoveEvent* event) {
    // The item under the dragged element opens when it rests there (timerEvent())
    m_openPos = event->position().toPoint();
    m_openTimer.start(AUTO_EXPAND_DELAY, this);

    if (takesFromOutside(event)) {
        showDrop(event);
        return;
    }
    QTreeWidget::dragMoveEvent(event);
    const QPoint pos = event->position().toPoint();
    if (event->isAccepted() && !dropPlace(pos) && !volumeDrop(pos)) {
        event->ignore();
    }
}

void NavigatorTree::dragLeaveEvent(QDragLeaveEvent* event) {
    m_openTimer.stop();
    hideDrop();
    QTreeWidget::dragLeaveEvent(event);
}

void NavigatorTree::paintEvent(QPaintEvent* event) {
    QTreeWidget::paintEvent(event);
    if (!m_outsideDrop) {
        return;
    }
    QPainter painter(viewport());
    painter.setPen(QPen(palette().color(QPalette::Highlight), FRAME_WIDTH, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    const QRect frame = m_dropIndex.isValid() ? visualRect(m_dropIndex) : viewport()->rect();
    painter.drawRect(frame.adjusted(1, 1, -2, -2));
}

QMimeData* NavigatorTree::mimeData(const QList<QTreeWidgetItem*>& items) const {
    QMimeData* mime = QTreeWidget::mimeData(items);
    QStringList links;
    for (const QTreeWidgetItem* item : items) {
        if (const QString link = NavigatorPanel::linkOf(m_book, item); !link.isEmpty()) {
            links << link;
        }
    }
    if (mime != nullptr && !links.isEmpty()) {
        mime->setData(QLatin1String(NavigatorPanel::LINKS_MIME_TYPE),
                      links.join(QLatin1Char('\n')).toUtf8());
    }
    return mime;
}

void NavigatorTree::timerEvent(QTimerEvent* event) {
    if (event->timerId() != m_openTimer.timerId()) {
        QTreeWidget::timerEvent(event);
        return;
    }
    m_openTimer.stop();
    QTreeWidgetItem* item = itemAt(m_openPos);
    if (state() == DraggingState && item != nullptr && item->childCount() > 0) {
        item->setExpanded(true);
    }
}

void NavigatorTree::dropEvent(QDropEvent* event) {
    m_openTimer.stop();
    if (takesFromOutside(event)) {
        dropMaterials(event);
        return;
    }
    const QPoint pos = event->position().toPoint();
    const std::optional<core::ElementPlace> place = dropPlace(pos);
    const std::optional<qsizetype> volumeIndex = volumeDrop(pos);
    const QTreeWidgetItem* dragged = selectedItems().value(0);
    const QString elementId = dragged != nullptr ? dragged->data(0, ID_ROLE).toString() : QString();

    // Ignored, so that the view neither moves nor removes the dragged item
    event->ignore();
    stopAutoScroll();
    setState(NoState);
    viewport()->update();

    // After the drag has ended: the move loads the tree again
    if (place && !elementId.isEmpty()) {
        const QString bookId = NavigatorPanel::bookIdOf(itemAt(pos));
        QTimer::singleShot(0, this, [this, elementId, to = *place, bookId]() {
            m_requests.move(elementId, to, bookId);
        });
    } else if (volumeIndex) {
        const QString bookId = NavigatorPanel::bookIdOf(dragged);
        QTimer::singleShot(0, this,
                           [this, bookId, to = *volumeIndex]() { m_requests.moveVolume(bookId, to); });
    }
}

bool NavigatorTree::takesFromOutside(const QDropEvent* event) const {
    return event->source() == nullptr && m_requests.takesMaterials() &&
           IncomingMaterials::of(event->mimeData()).hasMaterials();
}

void NavigatorTree::showDrop(QDragMoveEvent* event) {
    const QTreeWidgetItem* item = itemAt(event->position().toPoint());
    const QModelIndex index =
        !materialLinkOf(item).isEmpty() ? indexFromItem(item) : QModelIndex();
    if (!m_outsideDrop || index != m_dropIndex) {
        m_outsideDrop = true;
        m_dropIndex = index;
        viewport()->update();
    }
    event->setDropAction(Qt::CopyAction);
    event->accept();
}

void NavigatorTree::hideDrop() {
    if (m_outsideDrop) {
        m_outsideDrop = false;
        m_dropIndex = QPersistentModelIndex();
        viewport()->update();
    }
}

void NavigatorTree::dropMaterials(QDropEvent* event) {
    const IncomingMaterials incoming = IncomingMaterials::of(event->mimeData());
    const QString link = materialLinkOf(itemAt(event->position().toPoint()));
    event->setDropAction(Qt::CopyAction);
    event->accept();
    hideDrop();
    // After the drop has ended: the new materials load the tree again
    QTimer::singleShot(0, this,
                       [this, incoming, link]() { m_requests.addMaterials(incoming, link); });
}

QString NavigatorTree::materialLinkOf(const QTreeWidgetItem* item) const {
    return item != nullptr && m_requests.linksMaterials(item)
               ? NavigatorPanel::linkOf(m_book, item)
               : QString();
}

std::optional<NavigatorPanel::DropSpot> NavigatorTree::dropSpot() const {
    using Spot = NavigatorPanel::DropSpot;
    switch (dropIndicatorPosition()) {
    case AboveItem:
        return Spot::Above;
    case BelowItem:
        return Spot::Below;
    case OnItem:
        return Spot::On;
    case OnViewport:  // Beside the items
        break;
    }
    return std::nullopt;
}

std::optional<core::ElementPlace> NavigatorTree::dropPlace(const QPoint& pos) const {
    const core::BookProject* project = m_book.project();
    const std::optional<NavigatorPanel::DropSpot> spot = dropSpot();
    if (project == nullptr || !spot.has_value()) {
        return std::nullopt;
    }
    return NavigatorPanel::dropPlaceOf(*project, core::ProjectManager::installedBookTypes(),
                                       selectedItems().value(0), itemAt(pos), *spot);
}

std::optional<qsizetype> NavigatorTree::volumeDrop(const QPoint& pos) const {
    const core::BookProject* project = m_book.project();
    const std::optional<NavigatorPanel::DropSpot> spot = dropSpot();
    if (project == nullptr || !spot.has_value()) {
        return std::nullopt;
    }
    return NavigatorPanel::volumeDropIndexOf(*project, selectedItems().value(0), itemAt(pos),
                                             *spot);
}

}  // namespace kalahari::gui::navigator
