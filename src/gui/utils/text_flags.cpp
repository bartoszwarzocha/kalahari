// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_flags.cpp
/// @brief The flags of a text drawn in a rectangle: its alignment and how it is laid out

#include "kalahari/gui/utils/text_flags.h"

#include <initializer_list>

namespace kalahari::gui::utils {

int textFlags(Qt::Alignment alignment, std::initializer_list<Qt::TextFlag> flags) {
    auto bits = static_cast<unsigned int>(alignment.toInt());
    for (const Qt::TextFlag flag : flags) {
        bits |= static_cast<unsigned int>(flag);
    }
    return static_cast<int>(bits);
}

} // namespace kalahari::gui::utils
