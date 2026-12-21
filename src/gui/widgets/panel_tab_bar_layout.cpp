// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file panel_tab_bar_layout.cpp
/// @brief The tabs of panels docked one over another: their sizes and their places in rows

#include "kalahari/gui/widgets/panel_tab_bar.h"

#include "kalahari/gui/widgets/detail/panel_tab_bar_internal.h"

#include <QChar>
#include <QFontMetrics>
#include <QList>
#include <QRect>
#include <QResizeEvent>
#include <QSize>
#include <QString>
#include <QStyle>

#include <algorithm>
#include <numeric>
#include <utility>

namespace kalahari::gui {

using panel_tab_bar::BORDER;
using panel_tab_bar::ICON_GAP;
using panel_tab_bar::NARROW_PADDING;

namespace {

/// @brief Beside the name of a tab
constexpr int NAME_PADDING = 8;

/// @brief Beside an icon alone
constexpr int ICON_PADDING = 6;

/// @brief Above and below the name or the icon
constexpr int PADDING_Y = 4;

/// @brief The least of a name a tab shows: its first letters and the ellipsis
constexpr int LEAST_LETTERS = 2;

/// @brief A row of tabs: its first and its last
using Row = std::pair<int, int>;

/// @brief The least of a name a tab shows: two letters and the ellipsis, as the panels' titles
QString leastOf(const QString& name) {
    return name.size() <= LEAST_LETTERS + 1 ? name
                                            : name.left(LEAST_LETTERS) + QChar(u'\u2026');
}

/// @brief Widen the tabs from @p first to @p last by @p extra pixels together
void spread(QList<int>& widths, int first, int last, int extra) {
    const int tabs = last - first + 1;
    if (extra <= 0 || tabs <= 0) {
        return;
    }
    for (int i = first; i <= last; ++i) {
        widths[i] += (extra / tabs) + ((i - first) < extra % tabs ? 1 : 0);
    }
}

/// @brief Narrow the tabs of one row to @p room pixels together: the widest give way first,
///        none below its narrowest
void squeeze(QList<int>& widths, const QList<int>& narrowest, int room) {
    QList<int> sorted = widths;
    std::ranges::sort(sorted);
    // The widest width every tab can keep: the narrow tabs keep theirs, the rest share
    int left = static_cast<int>(sorted.size());
    int rest = room;
    int cap = 0;
    for (const int width : sorted) {
        if (width * left <= rest) {
            rest -= width;
            --left;
            continue;
        }
        cap = rest / left;
        break;
    }
    if (left == 0) {
        return;  // all fit
    }
    int extra = rest - (cap * left);  // the pixels the division left over
    for (int i = 0; i < widths.size(); ++i) {
        if (widths[i] > cap) {
            widths[i] = cap + (extra > 0 ? 1 : 0);
            extra = std::max(0, extra - 1);
        }
        widths[i] = std::max(widths[i], narrowest[i]);
    }
}

/// @brief The rows of the tabs @p widths wide in @p room pixels, @p spacing apart: a tab goes
///        to the next row when it does not fit; a tab wider than the bar alone shortens its name
QList<Row> wrapRows(QList<int>& widths, int room, int spacing) {
    QList<Row> rows;
    int first = 0;
    int used = 0;
    for (int i = 0; i < widths.size(); ++i) {
        widths[i] = std::min(widths[i], room);
        if (i > first && used + spacing + widths[i] > room) {
            rows.append({first, i - 1});
            first = i;
            used = 0;
        }
        used += (i > first ? spacing : 0) + widths[i];
    }
    rows.append({first, static_cast<int>(widths.size()) - 1});
    return rows;
}

/// @brief The tabs @p widths wide in one row of @p room pixels, @p spacing apart: too wide, they
///        narrow (squeeze()), none below @p narrowest
QList<Row> oneRow(QList<int>& widths, const QList<int>& narrowest, int room, int spacing) {
    const int gaps = spacing * static_cast<int>(widths.size() - 1);
    if (std::accumulate(widths.cbegin(), widths.cend(), 0) + gaps > room) {
        squeeze(widths, narrowest, room - gaps);
    }
    return {{0, static_cast<int>(widths.size()) - 1}};
}

/// @brief Widen the tabs of each of @p rows to fill @p room pixels, @p spacing apart
void fillRows(QList<int>& widths, const QList<Row>& rows, int room, int spacing) {
    for (const auto& [first, last] : rows) {
        const int used = std::accumulate(widths.cbegin() + first, widths.cbegin() + last + 1,
                                         spacing * (last - first));
        spread(widths, first, last, room - used);
    }
}

} // anonymous namespace

int PanelTabBar::naturalWidth(int index) const {
    const QString& name = m_tabs.at(index).name;
    if (m_drawing == Drawing::Style) {
        return styleTabSize(index, showsNames() ? name : QString()).width();
    }
    int width = 2 * BORDER;
    if (showsIcons()) {
        width += m_iconSize;
    }
    if (showsNames()) {
        width += (2 * NAME_PADDING) + fontMetrics().horizontalAdvance(name);
        if (showsIcons()) {
            width += ICON_GAP;
        }
    } else {
        width += 2 * ICON_PADDING;
    }
    return width;
}

int PanelTabBar::narrowestWidth(int index) const {
    if (m_drawing == Drawing::Style) {
        // Two letters of the name and the ellipsis, as Qt's tabs at their narrowest
        return styleTabSize(index, showsNames() ? leastOf(m_tabs.at(index).name) : QString())
            .width();
    }
    int width = (2 * BORDER) + (2 * NARROW_PADDING);
    if (showsIcons()) {
        width += m_iconSize;  // a name gives way to the icon
    } else {
        width += fontMetrics().horizontalAdvance(leastOf(m_tabs.at(index).name));
    }
    return width;
}

int PanelTabBar::tabHeight() const {
    if (m_drawing == Drawing::Style) {
        int height = 0;
        for (int i = 0; i < count(); ++i) {
            height = std::max(height, styleTabSize(i, m_tabs.at(i).name).height());
        }
        return height;
    }
    const int content = std::max(showsIcons() ? m_iconSize : 0,
                                 showsNames() ? fontMetrics().height() : 0);
    return (2 * BORDER) + (2 * PADDING_Y) + content;
}

QList<PanelTabBar::Placed> PanelTabBar::arrange(int width) const {
    const int tabs = count();
    QList<Placed> placed(tabs);
    if (tabs == 0) {
        return placed;
    }

    const int room = std::max(0, width - (2 * marginX()));
    QList<int> widths(tabs);
    QList<int> narrowest(tabs);
    for (int i = 0; i < tabs; ++i) {
        widths[i] = naturalWidth(i);
        narrowest[i] = narrowestWidth(i);
    }
    const QList<Row> rows = m_rows == Rows::Wrap ? wrapRows(widths, room, spacing())
                                                 : oneRow(widths, narrowest, room, spacing());
    // Names fill their rows; icons alone keep their size, and the style's tabs theirs, as in
    // Qt's tab bar
    if (showsNames() && m_drawing == Drawing::Own) {
        fillRows(widths, rows, room, spacing());
    }

    const int height = tabHeight();
    for (int row = 0; row < rows.size(); ++row) {
        const auto [first, last] = rows.at(row);
        int x = marginX();
        const int y = marginY() + (row * (height + spacing()));
        for (int i = first; i <= last; ++i) {
            const QRect rect(x, y, widths[i], height);
            placed[i] = {.rect = rect, .row = row, .shown = fittedName(i, rect)};
            x += widths[i] + spacing();
        }
    }
    return placed;
}

QString PanelTabBar::fittedName(int index, const QRect& rect) const {
    if (!showsNames()) {
        return {};
    }
    const QString& name = m_tabs.at(index).name;
    const QFontMetrics metrics = fontMetrics();
    if (m_drawing == Drawing::Style) {
        if (rect.width() >= naturalWidth(index)) {
            return name;
        }
        // The room the style leaves the name, as Qt's tab bar shortens it
        const QRect text = styleRect(QStyle::SE_TabBarTabText, index, rect);
        return metrics.elidedText(name, Qt::ElideRight, text.width(), Qt::TextShowMnemonic);
    }
    int nameRoom = rect.width() - (2 * BORDER) - (2 * NARROW_PADDING);
    if (showsIcons()) {
        nameRoom -= m_iconSize + ICON_GAP;
        // Next to an icon, a name without room for its least shows not at all
        if (nameRoom < metrics.horizontalAdvance(leastOf(name))) {
            return {};
        }
    }
    return metrics.elidedText(name, Qt::ElideRight, std::max(0, nameRoom));
}

int PanelTabBar::oneRowWidth() const {
    int width = 2 * marginX();
    for (int i = 0; i < count(); ++i) {
        width += naturalWidth(i) + (i > 0 ? spacing() : 0);
    }
    return width;
}

int PanelTabBar::placedWidth() const {
    if (testAttribute(Qt::WA_Resized)) {
        return width();
    }
    const QWidget* parent = parentWidget();
    if (parent != nullptr && parent->testAttribute(Qt::WA_Resized)) {
        return parent->width();
    }
    return oneRowWidth();
}

int PanelTabBar::heightForWidth(int width) const {
    if (m_tabs.isEmpty()) {
        return 0;
    }
    const QList<Placed> placed = arrange(width);
    const int rows = placed.constLast().row + 1;
    return (2 * marginY()) + (rows * tabHeight()) + ((rows - 1) * spacing());
}

QSize PanelTabBar::sizeHint() const {
    return minimumSizeHint();
}

QSize PanelTabBar::minimumSizeHint() const {
    int width = 0;
    for (int i = 0; i < count(); ++i) {
        if (m_rows == Rows::Single) {
            width += narrowestWidth(i) + (i > 0 ? spacing() : 0);
        } else {
            width = std::max(width, narrowestWidth(i));
        }
    }
    return {(2 * marginX()) + width, heightForWidth(placedWidth())};
}

void PanelTabBar::relayout() {
    m_placed = arrange(placedWidth());
    update();
}

void PanelTabBar::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    const int rows = rowCount();
    relayout();
    // Another number of rows: the panel's title bar gives the tabs another height
    if (rowCount() != rows || heightForWidth(width()) != height()) {
        updateGeometry();
    }
}

} // namespace kalahari::gui
