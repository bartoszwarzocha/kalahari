// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file color_group.cpp
/// @brief The colours of an item drawn by a delegate, in the state it is in

#include "kalahari/gui/utils/color_group.h"

namespace kalahari::gui::utils {

QPalette::ColorGroup colorGroupOf(QStyle::State state) {
    if (!state.testFlag(QStyle::State_Enabled)) {
        return QPalette::Disabled;
    }
    return state.testFlag(QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
}

} // namespace kalahari::gui::utils
