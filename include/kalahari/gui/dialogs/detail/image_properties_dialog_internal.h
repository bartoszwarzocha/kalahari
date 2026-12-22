// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file image_properties_dialog_internal.h
/// @brief What the source files of ImagePropertiesDialog share (not part of its API): the points
///        of a centimeter, the width of the fields of numbers

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_IMAGE_PROPERTIES_DIALOG_INTERNAL_H
#define KALAHARI_GUI_DIALOGS_DETAIL_IMAGE_PROPERTIES_DIALOG_INTERNAL_H

namespace kalahari::gui::dialogs::image_properties {

/// @brief The points of a centimeter: the sizes of an image are in centimeters
inline constexpr double POINTS_PER_CENTIMETER = 72.0 / 2.54;

/// @brief The width of the fields of numbers, in pixels
inline constexpr int NUMBER_FIELD_WIDTH = 90;

}  // namespace kalahari::gui::dialogs::image_properties

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_IMAGE_PROPERTIES_DIALOG_INTERNAL_H
