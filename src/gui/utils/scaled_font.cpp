// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file scaled_font.cpp
/// @brief A font of another size, in its own unit

#include "kalahari/gui/utils/scaled_font.h"

#include <algorithm>
#include <cmath>

namespace kalahari::gui::utils {

QFont scaledFont(QFont font, qreal scale)
{
    if (font.pointSizeF() > 0) {
        font.setPointSizeF(font.pointSizeF() * scale);
    } else if (font.pixelSize() > 0) {
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(font.pixelSize() * scale))));
    }
    return font;
}

}  // namespace kalahari::gui::utils
