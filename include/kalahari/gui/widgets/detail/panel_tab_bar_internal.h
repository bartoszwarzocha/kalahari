// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file panel_tab_bar_internal.h
/// @brief PanelTabBar: the sizes its sources share; used only by the sources of the bar

#ifndef KALAHARI_GUI_WIDGETS_DETAIL_PANEL_TAB_BAR_INTERNAL_H
#define KALAHARI_GUI_WIDGETS_DETAIL_PANEL_TAB_BAR_INTERNAL_H

namespace kalahari::gui::panel_tab_bar {

/// @brief The frame of a tab
constexpr int BORDER = 1;

/// @brief Beside the name or the icon in a row too narrow for the usual room
constexpr int NARROW_PADDING = 3;

/// @brief Between the icon and the name
constexpr int ICON_GAP = 5;

/// @brief The line of the tab in front, on its side toward the panel, and the line where a
///        dragged tab goes
constexpr int MARK = 2;

}  // namespace kalahari::gui::panel_tab_bar

#endif  // KALAHARI_GUI_WIDGETS_DETAIL_PANEL_TAB_BAR_INTERNAL_H
