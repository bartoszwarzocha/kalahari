// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images_internal.h
/// @brief The names and the turn of the images the text_images sources share (not part of the
///        editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_TEXT_IMAGES_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_TEXT_IMAGES_INTERNAL_H

#include <array>

namespace kalahari::editor::images {

/// @brief The names of the filters in KML, in the order of ImageFilter
inline constexpr std::array<const char*, 5> FILTER_NAMES{"", "grayscale", "sepia", "black-white",
                                                         "wash"};

/// @brief The names of the border lines in KML, in the order of ImageBorderLine
inline constexpr std::array<const char*, 5> BORDER_NAMES{"", "solid", "dashed", "dotted",
                                                         "double"};

/// @brief The names of the wraps in KML, in the order of ImageWrap
inline constexpr std::array<const char*, 4> WRAP_NAMES{"", "left", "right", "top-bottom"};

/// @brief The degrees of a quarter turn
inline constexpr int QUARTER_TURN = 90;

}  // namespace kalahari::editor::images

#endif  // KALAHARI_EDITOR_DETAIL_TEXT_IMAGES_INTERNAL_H
