// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file key_modifiers.h
/// @brief The modifiers of a key, the keypad aside: Enter of the keypad is Enter

#ifndef KALAHARI_GUI_UTILS_KEY_MODIFIERS_H
#define KALAHARI_GUI_UTILS_KEY_MODIFIERS_H

#include <Qt>

class QKeyEvent;

namespace kalahari::gui::utils {

/// @brief The modifiers held with the key of @p event, without the keypad
///
/// Qt marks the keys of the keypad (Enter, the arrows, the digits) with Qt::KeypadModifier;
/// a list or a field takes them as the same keys of the main part of the keyboard.
/// @param event The key
[[nodiscard]] Qt::KeyboardModifiers modifiersWithoutKeypad(const QKeyEvent& event);

} // namespace kalahari::gui::utils

#endif // KALAHARI_GUI_UTILS_KEY_MODIFIERS_H
