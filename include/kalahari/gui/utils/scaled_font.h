// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file scaled_font.h
/// @brief A font of another size, in its own unit

#ifndef KALAHARI_GUI_UTILS_SCALED_FONT_H
#define KALAHARI_GUI_UTILS_SCALED_FONT_H

#include <QFont>

namespace kalahari::gui::utils {

/// @brief @p font at @p scale times its size, in its own unit: points, else pixels (at least 1)
[[nodiscard]] QFont scaledFont(QFont font, qreal scale);

}  // namespace kalahari::gui::utils

#endif  // KALAHARI_GUI_UTILS_SCALED_FONT_H
