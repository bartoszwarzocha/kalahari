// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file fitting_scroll_area.cpp
/// @brief A scroll area as large as its content, which scrolls only on a small screen

#include "kalahari/gui/widgets/fitting_scroll_area.h"

#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QLayout>
#include <QLayoutItem>
#include <QList>
#include <QMargins>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <ranges>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief Whether @p layout is a column whose items have heights for their width
bool isColumnWithHeightForWidth(const QLayout& layout)
{
    const auto* column = qobject_cast<const QBoxLayout*>(&layout);
    return column != nullptr && column->hasHeightForWidth() &&
           (column->direction() == QBoxLayout::TopToBottom ||
            column->direction() == QBoxLayout::BottomToTop);
}

/// @brief The width of the items of @p layout that is @p width wide: without its margins and
/// the margins of the widget it lays out (as QLayout::totalHeightForWidth() counts it)
int widthOfItems(const QLayout& layout, int width)
{
    const QMargins margins = layout.contentsMargins();
    int items = width - margins.left() - margins.right();
    if (const QWidget* widget = layout.parentWidget();
        widget != nullptr && widget->layout() == &layout) {
        items -= widget->contentsMargins().left() + widget->contentsMargins().right();
    }
    return items;
}

/// @brief The layout that lays out the items inside @p item: its widget's, or the item itself
const QLayout* layoutIn(QLayoutItem& item)
{
    return item.widget() != nullptr ? item.widget()->layout() : item.layout();
}

/// @brief The least height of @p item at @p width at which it squeezes none of its own items,
/// with the least heights of the layouts inside the items already counted (@p inner)
int leastHeightOfItem(QLayoutItem& item, int width, const QHash<const QLayout*, int>& inner)
{
    if (item.isEmpty()) {
        return 0;
    }
    if (!item.hasHeightForWidth()) {
        return item.minimumSize().height();
    }
    const int full = item.heightForWidth(width);
    const QLayout* inside = layoutIn(item);
    if (inside == nullptr) {
        return full;
    }
    int least = inner.value(inside, full);
    if (const QWidget* widget = item.widget(); widget != nullptr) {
        least = std::clamp(least, widget->minimumHeight(), widget->maximumHeight());
    }
    return std::min(least, full);
}

/// @brief The least height of @p layout at @p width at which it squeezes none of its items,
/// with the least heights of the layouts inside its items already counted (@p inner)
///
/// A column (QBoxLayout::setGeometry()) holds the height for width of an item as the item's
/// least, and short of room it cuts the highest items down to one common height (qGeomCalc());
/// its minimumHeightForWidth() adds the least heights of its items instead, and at that height
/// a list in one group would leave the rows of another group cut. So a column needs the height
/// at which that common height is the greatest of the least heights of its items: an item
/// with room to spare (a list, which scrolls itself) gets lower, the others keep all they
/// need. Rows and grids give their items the least height that they count.
int leastHeightOfLayout(const QLayout& layout, int width, const QHash<const QLayout*, int>& inner)
{
    if (!isColumnWithHeightForWidth(layout)) {
        return layout.totalMinimumHeightForWidth(width);
    }
    const int items = widthOfItems(layout, width);
    int common = 0;
    for (int index = 0; index < layout.count(); ++index) {
        common = std::max(common, leastHeightOfItem(*layout.itemAt(index), items, inner));
    }
    // Every item at its hint, less what it gives up: down to the common height, or to its minimum
    int height = layout.totalHeightForWidth(width);
    for (int index = 0; index < layout.count(); ++index) {
        const QLayoutItem* item = layout.itemAt(index);
        if (item->hasHeightForWidth()) {
            height -= std::max(0, item->heightForWidth(items) - common);
        } else {
            height -= item->sizeHint().height() - item->minimumSize().height();
        }
    }
    return height;
}

/// @brief The least height of @p layout at @p width at which it squeezes none of its items,
/// nor the layouts inside them theirs (leastHeightOfLayout())
int leastHeightForWidth(const QLayout& layout, int width)
{
    // The layout and the layouts inside the items of its columns, each before those inside it
    QList<std::pair<const QLayout*, int>> layouts{{&layout, width}};
    for (qsizetype next = 0; next < layouts.size(); ++next) {
        const auto [outer, outerWidth] = layouts.at(next);
        if (!isColumnWithHeightForWidth(*outer)) {
            continue;
        }
        const int items = widthOfItems(*outer, outerWidth);
        for (int index = 0; index < outer->count(); ++index) {
            QLayoutItem* item = outer->itemAt(index);
            if (const QLayout* inside = layoutIn(*item);
                inside != nullptr && item->hasHeightForWidth()) {
                layouts.append({inside, items});
            }
        }
    }
    // Counted from the innermost out
    QHash<const QLayout*, int> least;
    for (const auto& [inner, innerWidth] : std::views::reverse(std::as_const(layouts))) {
        least.insert(inner, leastHeightOfLayout(*inner, innerWidth, least));
    }
    return least.value(&layout);
}

/// @brief The widget of the area, around the content
///
/// QScrollArea makes its widget as high as the widget's height for the width of the area:
/// here the content's least height at that width, with all the lines of wrapped texts, so
/// that the content gets lower before it scrolls. It asks the content itself: the frame's own
/// layout learns of a change of the content only from the event loop.
class ContentFrame : public QWidget {
public:
    explicit ContentFrame(QWidget* content)
        : m_content(content)
    {
    }

    [[nodiscard]] int heightForWidth(int width) const override
    {
        int height = -1;
        if (const QLayout* layout = m_content->layout()) {
            height = leastHeightForWidth(*layout, width);
        } else if (m_content->hasHeightForWidth()) {
            height = m_content->heightForWidth(width);
        }
        return std::max(height, m_content->minimumSizeHint().height());
    }

private:
    QWidget* m_content;
};

} // anonymous namespace

FittingScrollArea::FittingScrollArea(QWidget* content, QWidget* parent)
    : QScrollArea(parent)
    , m_content(content)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::NoFocus);

    auto* frame = new ContentFrame(content);
    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(content);
    setWidgetResizable(true);
    setWidget(frame);
    frame->installEventFilter(this);
    content->installEventFilter(this);

    // A widget kept in view stays there when the content or the area gets higher or lower:
    // the range changes before the content has its new place, so the area scrolls after it.
    // The area does not leave a widget of the content the writer works in.
    connect(
        verticalScrollBar(), &QScrollBar::rangeChanged, this,
        [this]() {
            const QWidget* focus = QApplication::focusWidget();
            if (focus && m_content->isAncestorOf(focus)) {
                stopKeeping();
            }
            scrollToKept();
        },
        Qt::QueuedConnection);
    // The writer's own scrolling ends it
    connect(verticalScrollBar(), &QScrollBar::actionTriggered, this,
            &FittingScrollArea::stopKeeping);
}

FittingScrollArea::~FittingScrollArea()
{
    // The widgets of the content are deleted after this part of the area, which must not
    // hear that they are gone
    stopKeeping();
}

QSize FittingScrollArea::sizeHint() const
{
    // The content's own hints: the frame's layout learns of a change only from the event loop
    return m_content->sizeHint() + borders();
}

QSize FittingScrollArea::minimumSizeHint() const
{
    // A content shorter than the lines: its height in the widest area the screen allows,
    // where wrapped texts take the fewest lines; the hint at its own, narrower width would
    // leave a gap under them in a wider window
    const int lines = (fontMetrics().lineSpacing() * m_minimumLines) + borders().height();
    const int widest = screen() != nullptr ? screen()->availableGeometry().width()
                                           : m_content->sizeHint().width() + borders().width();
    return {m_content->minimumSizeHint().width() + verticalScrollBar()->sizeHint().width() +
                borders().width(),
            qMin(contentHeightForWidth(widest), lines)};
}

void FittingScrollArea::setMinimumLines(int lines)
{
    m_minimumLines = qMax(1, lines);
    updateGeometry();
}

int FittingScrollArea::contentHeightForWidth(int width) const
{
    if (!m_content->hasHeightForWidth()) {
        return sizeHint().height();
    }
    return m_content->heightForWidth(width - borders().width()) + borders().height();
}

void FittingScrollArea::keepInView(QWidget* widget, QWidget* first)
{
    stopKeeping();
    if (widget == nullptr) {
        return;
    }
    m_kept = widget;
    m_keptFirst = first;
    // A widget deleted meanwhile is kept no longer
    m_keptGone = connect(widget, &QObject::destroyed, this, &FittingScrollArea::stopKeeping);
    if (first != nullptr) {
        m_keptFirstGone =
            connect(first, &QObject::destroyed, this, &FittingScrollArea::stopKeeping);
    }
    scrollToKept();
}

void FittingScrollArea::scrollToKept()
{
    if (m_kept == nullptr || !m_kept->isVisibleTo(this)) {
        return;
    }
    ensureWidgetVisible(m_kept, 0, 0);
    if (m_keptFirst != nullptr && m_keptFirst->isVisibleTo(this)) {
        ensureWidgetVisible(m_keptFirst, 0, 0);
    }
}

void FittingScrollArea::stopKeeping()
{
    disconnect(m_keptGone);
    disconnect(m_keptFirstGone);
    m_kept = nullptr;
    m_keptFirst = nullptr;
}

bool FittingScrollArea::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == widget() || watched == m_content) && event->type() == QEvent::LayoutRequest) {
        updateGeometry();
    }
    const bool handled = QScrollArea::eventFilter(watched, event);
    if (watched == widget() &&
        (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Resize)) {
        dropNeedlessScrollBar();
    }
    return handled;
}

void FittingScrollArea::resizeEvent(QResizeEvent* event)
{
    QScrollArea::resizeEvent(event);
    dropNeedlessScrollBar();
}

void FittingScrollArea::dropNeedlessScrollBar()
{
    if (m_droppingBar || widget() == nullptr || !verticalScrollBar()->isVisible() ||
        verticalScrollBarPolicy() != Qt::ScrollBarAsNeeded) {
        return;
    }
    const QSize room = maximumViewportSize();
    if (widget()->heightForWidth(room.width()) > room.height()) {
        return;  // it scrolls also without the bar beside it
    }
    // Without the bar the area measures the content at its whole width, and it fits
    m_droppingBar = true;
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_droppingBar = false;
}

QSize FittingScrollArea::borders() const
{
    return QSize(2 * frameWidth(), 2 * frameWidth());
}

} // namespace kalahari::gui
