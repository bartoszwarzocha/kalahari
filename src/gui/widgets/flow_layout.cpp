// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file flow_layout.cpp
/// @brief A row of items that goes on in the next line where the panel is too narrow

#include "kalahari/gui/widgets/flow_layout.h"

#include <QGuiApplication>
#include <QLayoutItem>
#include <QRect>
#include <QStyle>
#include <QWidget>

#include <algorithm>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// @brief The height of @p item at @p width: as its height for that width, or as it likes
/// within its minimum and maximum
int heightOf(const QLayoutItem* item, int width) {
    if (item->hasHeightForWidth()) {
        return item->heightForWidth(width);
    }
    return item->sizeHint().expandedTo(item->minimumSize()).boundedTo(item->maximumSize()).height();
}

/// @brief An item in a line, at the width it gets there
struct Placed {
    QLayoutItem* item = nullptr;
    int width = 0;
};

/// @brief The items of a line, from its start
using Line = std::vector<Placed>;

/// @brief Whether @p item takes more room sideways when there is some
bool expandsSideways(const QLayoutItem* item) {
    return item->expandingDirections().testFlag(Qt::Horizontal);
}

/// @brief @p items in lines @p lineWidth wide, @p spacing between them: each as wide as it
///        likes, or as the line where that is less; one empty line without items
std::vector<Line> breakIntoLines(const QList<QLayoutItem*>& items, int lineWidth, int spacing) {
    std::vector<Line> lines(1);
    int used = 0;
    for (QLayoutItem* item : items) {
        if (item->isEmpty()) {
            continue;
        }
        const int width = std::max(std::min(item->sizeHint().width(), lineWidth),
                                   item->minimumSize().width());
        if (!lines.back().empty() && used + spacing + width > lineWidth) {
            lines.emplace_back();
            used = 0;
        }
        used += (lines.back().empty() ? 0 : spacing) + width;
        lines.back().push_back({.item = item, .width = width});
    }
    return lines;
}

/// @brief The room @p line leaves in @p lineWidth, @p spacing between its items, given to
///        the items that expand sideways, as far as their maximum widths allow; the rest stays
///        empty at the end of the line
void growLine(Line& line, int lineWidth, int spacing) {
    int lineUsed = 0;
    for (const Placed& placed : line) {
        lineUsed += placed.width;
    }
    lineUsed += spacing * static_cast<int>(line.size() - 1);
    int room = std::max(lineWidth - lineUsed, 0);
    auto expanding = static_cast<int>(std::ranges::count_if(
        line, [](const Placed& placed) { return expandsSideways(placed.item); }));
    for (Placed& placed : line) {
        if (expanding == 0) {
            break;
        }
        if (!expandsSideways(placed.item)) {
            continue;
        }
        const int share = room / expanding;
        const int grown = std::max(
            placed.width, std::min(placed.width + share, placed.item->maximumSize().width()));
        room -= grown - placed.width;
        placed.width = grown;
        --expanding;
    }
}

/// @brief The height of @p line: of its highest item
int lineHeight(const Line& line) {
    int height = 0;
    for (const Placed& placed : line) {
        height = std::max(height, heightOf(placed.item, placed.width));
    }
    return height;
}

/// @brief Place the items of @p line in @p band of @p area, @p spacing between them: each in
///        the middle of the line's height; from the right in a right-to-left layout
void placeLine(const Line& line, const QRect& area, const QRect& band,
               Qt::LayoutDirection direction, int spacing) {
    int x = band.left();
    for (const Placed& placed : line) {
        const int itemHeight = heightOf(placed.item, placed.width);
        const QRect itemRect(x, band.top() + ((band.height() - itemHeight) / 2), placed.width,
                             itemHeight);
        placed.item->setGeometry(QStyle::visualRect(direction, area, itemRect));
        x += placed.width + spacing;
    }
}

} // namespace

FlowLayout::FlowLayout(QWidget* parent, int spacing, int lineSpacing)
    : QLayout(parent), m_lineSpacing(lineSpacing) {
    setContentsMargins(0, 0, 0, 0);
    setSpacing(spacing);
}

FlowLayout::~FlowLayout() {
    // A layout among the items takes itself out of the list while it is deleted (QLayout's
    // destructor calls removeItem()), so the list is emptied before they go
    qDeleteAll(std::exchange(m_items, {}));
}

void FlowLayout::addItem(QLayoutItem* item) {
    m_items.append(item);
    invalidate();
}

void FlowLayout::addLayout(QLayout* layout) {
    addChildLayout(layout);
    addItem(layout);
}

int FlowLayout::count() const {
    return static_cast<int>(m_items.size());
}

QLayoutItem* FlowLayout::itemAt(int index) const {
    return index >= 0 && index < m_items.size() ? m_items.at(index) : nullptr;
}

QLayoutItem* FlowLayout::takeAt(int index) {
    if (index < 0 || index >= m_items.size()) {
        return nullptr;
    }
    invalidate();
    return m_items.takeAt(index);
}

Qt::Orientations FlowLayout::expandingDirections() const {
    return {};
}

bool FlowLayout::hasHeightForWidth() const {
    return true;
}

int FlowLayout::heightForWidth(int width) const {
    return arrange(QRect(0, 0, width, 0), false);
}

QSize FlowLayout::sizeHint() const {
    int width = 0;
    int height = 0;
    int shown = 0;
    for (const QLayoutItem* item : m_items) {
        if (item->isEmpty()) {
            continue;
        }
        const QSize hint = item->sizeHint();
        width += hint.width() + (shown > 0 ? spacing() : 0);
        height = std::max(height, hint.height());
        ++shown;
    }
    const QMargins margins = contentsMargins();
    return {width + margins.left() + margins.right(), height + margins.top() + margins.bottom()};
}

QSize FlowLayout::minimumSize() const {
    QSize least;
    for (const QLayoutItem* item : m_items) {
        if (!item->isEmpty()) {
            least = least.expandedTo(item->minimumSize());
        }
    }
    // The height of one line: the lines a width needs come from heightForWidth()
    const QMargins margins = contentsMargins();
    return least + QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
}

void FlowLayout::setGeometry(const QRect& rect) {
    QLayout::setGeometry(rect);
    static_cast<void>(arrange(rect, true));  // places the items; the height is not needed here
}

int FlowLayout::arrange(const QRect& rect, bool place) const {
    const QRect area = rect.marginsRemoved(contentsMargins());
    const int lineWidth = std::max(area.width(), 0);
    std::vector<Line> lines = breakIntoLines(m_items, lineWidth, spacing());

    const QWidget* widget = parentWidget();
    const Qt::LayoutDirection direction =
        widget != nullptr ? widget->layoutDirection() : QGuiApplication::layoutDirection();
    int y = area.top();
    bool first = true;
    for (Line& line : lines) {
        if (line.empty()) {
            continue;
        }
        growLine(line, lineWidth, spacing());
        const int height = lineHeight(line);
        if (!first) {
            y += m_lineSpacing;
        }
        first = false;
        if (place) {
            placeLine(line, area, QRect(area.left(), y, lineWidth, height), direction, spacing());
        }
        y += height;
    }
    const QMargins margins = contentsMargins();
    return y - area.top() + margins.top() + margins.bottom();
}

} // namespace kalahari::gui
