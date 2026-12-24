// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file color_group.h
/// @brief The colours of an item drawn by a delegate, in the state it is in

#ifndef KALAHARI_GUI_UTILS_COLOR_GROUP_H
#define KALAHARI_GUI_UTILS_COLOR_GROUP_H

#include <QPalette>
#include <QStyle>

namespace kalahari::gui::utils {

/// @brief The colour group of the palette for an item in @p state: the disabled colours of a
///        disabled item, else the active ones in an active window, else the inactive ones
[[nodiscard]] QPalette::ColorGroup colorGroupOf(QStyle::State state);

} // namespace kalahari::gui::utils

#endif // KALAHARI_GUI_UTILS_COLOR_GROUP_H
