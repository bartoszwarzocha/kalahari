// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view_internal.h
/// @brief ScheduleView: the sizes its sources share; used only by the sources of the chart

#ifndef KALAHARI_GUI_WIDGETS_DETAIL_SCHEDULE_VIEW_INTERNAL_H
#define KALAHARI_GUI_WIDGETS_DETAIL_SCHEDULE_VIEW_INTERNAL_H

namespace kalahari::gui::schedule_view {

/// @brief The space around the texts of a cell
constexpr int PADDING = 6;

/// @brief The days of a week
constexpr int WEEK_DAYS = 7;

/// @brief The middle: where a new scale keeps the day that was in the middle, and the radius
///        of a round chip against its height
constexpr double MIDDLE = 0.5;

}  // namespace kalahari::gui::schedule_view

#endif  // KALAHARI_GUI_WIDGETS_DETAIL_SCHEDULE_VIEW_INTERNAL_H
