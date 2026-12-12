// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_kind_list.cpp
/// @brief New File: the list of the kinds, its tiles with the names of the parts of the book
///        between them

#include "kalahari/gui/dialogs/detail/new_file_kind_list.h"

#include "kalahari/gui/utils/text_flags.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QItemSelectionModel>
#include <QListView>
#include <QListWidget>
#include <QModelIndex>
#include <QPainter>
#include <QPalette>
#include <QRect>
#include <QScrollBar>
#include <QSize>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QWidget>
#include <Qt>

#include <algorithm>

namespace kalahari::gui::dialogs::new_file {

namespace {

constexpr int TILE_SPACING = 6;    ///< Between the tiles and their rows
constexpr int HEADING_TOP = 6;     ///< Above the name of a part of the book
constexpr int HEADING_BOTTOM = 3;  ///< Between the name of a part and its line

}  // namespace

// =============================================================================
// KindList
// =============================================================================

KindList::KindList(QWidget* parent)
    : QListWidget(parent)
{
    setViewMode(QListView::IconMode);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setWordWrap(true);  // Translated names may need two lines
    setSpacing(TILE_SPACING);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionRectVisible(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}

int KindList::headingWidth() const
{
    // The rows of an icon view leave room for the vertical scroll bar, also when it is hidden
    int width = maximumViewportSize().width();
    if (style()->pixelMetric(QStyle::PM_ScrollView_ScrollBarOverlap, nullptr,
                             verticalScrollBar()) == 0) {
        width -= style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, verticalScrollBar());
    }
    return std::max(1, width - (2 * spacing()) - (2 * frameWidth()));
}

void KindList::doItemsLayout()
{
    QListWidget::doItemsLayout();
    if (!m_startPending) {
        m_startPending = true;
        QTimer::singleShot(0, this, [this]() { showStart(); });
    }
}

QModelIndex KindList::moveCursor(CursorAction action, Qt::KeyboardModifiers modifiers)
{
    const QModelIndex current = currentIndex();
    if (action == MoveHome || action == MoveEnd) {
        const int count = model()->rowCount(rootIndex());
        for (int i = 0; i < count; ++i) {
            const int row = action == MoveHome ? i : count - 1 - i;
            const QModelIndex index = model()->index(row, 0, rootIndex());
            if (index.flags().testFlag(Qt::ItemIsEnabled)) {
                return index;
            }
        }
        return current;
    }
    const QModelIndex next = QListWidget::moveCursor(action, modifiers);
    return next.isValid() && next.flags().testFlag(Qt::ItemIsEnabled) ? next : current;
}

QItemSelectionModel::SelectionFlags KindList::selectionCommand(const QModelIndex& index,
                                                               const QEvent* event) const
{
    if (!index.isValid() || !index.flags().testFlag(Qt::ItemIsSelectable) ||
        (event != nullptr && event->type() == QEvent::MouseButtonRelease)) {
        return QItemSelectionModel::NoUpdate;
    }
    return QItemSelectionModel::ClearAndSelect;
}

void KindList::showStart()
{
    m_startPending = false;
    verticalScrollBar()->setValue(verticalScrollBar()->minimum());
    const QModelIndex current = currentIndex();
    if (!current.isValid() || viewport()->rect().contains(visualRect(current))) {
        return;
    }
    for (int row = current.row(); row >= 0; --row) {
        const QModelIndex index = model()->index(row, 0, rootIndex());
        if (index.data(HEADING_ROLE).toBool()) {
            scrollTo(index, PositionAtTop);
            break;
        }
    }
    scrollTo(current, EnsureVisible);
}

// =============================================================================
// KindDelegate
// =============================================================================

void KindDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                         const QModelIndex& index) const
{
    if (!index.data(HEADING_ROLE).toBool()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }
    painter->save();
    const QFont font = headingFont(option.font);
    painter->setFont(font);
    painter->setPen(option.palette.color(QPalette::Active, QPalette::Text));
    const QRect text = option.rect.adjusted(0, HEADING_TOP, 0, -(HEADING_BOTTOM + 1));
    painter->drawText(text, utils::textFlags(Qt::AlignLeft | Qt::AlignVCenter, {Qt::TextSingleLine}),
                      QFontMetrics(font).elidedText(index.data(Qt::DisplayRole).toString(),
                                                    Qt::ElideRight, text.width()));
    painter->setPen(option.palette.color(QPalette::Active, QPalette::Midlight));
    painter->drawLine(option.rect.left(), option.rect.bottom(), option.rect.right(),
                      option.rect.bottom());
    painter->restore();
}

QSize KindDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    if (!index.data(HEADING_ROLE).toBool()) {
        return QStyledItemDelegate::sizeHint(option, index);
    }
    const auto* list = dynamic_cast<const KindList*>(option.widget);
    return {list != nullptr ? list->headingWidth() : option.rect.width(),
            headingHeight(option.font)};
}

QFont KindDelegate::headingFont(QFont font)
{
    font.setWeight(QFont::DemiBold);
    return font;
}

int KindDelegate::headingHeight(const QFont& font)
{
    return HEADING_TOP + QFontMetrics(headingFont(font)).height() + HEADING_BOTTOM + 1;
}

}  // namespace kalahari::gui::dialogs::new_file
