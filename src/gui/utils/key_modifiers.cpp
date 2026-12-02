// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file key_modifiers.cpp
/// @brief The modifiers of a key, the keypad aside: Enter of the keypad is Enter

#include "kalahari/gui/utils/key_modifiers.h"

#include <QKeyEvent>

namespace kalahari::gui::utils {

Qt::KeyboardModifiers modifiersWithoutKeypad(const QKeyEvent& event) {
    Qt::KeyboardModifiers modifiers = event.modifiers();
    modifiers.setFlag(Qt::KeypadModifier, false);
    return modifiers;
}

} // namespace kalahari::gui::utils
