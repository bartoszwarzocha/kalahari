// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_key_modifiers.cpp
/// @brief The modifiers of a key, the keypad aside: Enter of the keypad is Enter

#include "kalahari/gui/utils/key_modifiers.h"

#include <catch2/catch_test_macros.hpp>

#include <QEvent>
#include <QKeyEvent>

using kalahari::gui::utils::modifiersWithoutKeypad;

TEST_CASE("Enter of the keypad has the modifiers of Enter", "[gui][keys]") {
    const QKeyEvent keypadEnter(QEvent::KeyPress, Qt::Key_Enter, Qt::KeypadModifier);
    CHECK(modifiersWithoutKeypad(keypadEnter) == Qt::NoModifier);

    const QKeyEvent controlEnter(QEvent::KeyPress, Qt::Key_Enter,
                                 Qt::ControlModifier | Qt::KeypadModifier);
    CHECK(modifiersWithoutKeypad(controlEnter) == Qt::ControlModifier);
}

TEST_CASE("A key outside the keypad keeps its modifiers", "[gui][keys]") {
    const QKeyEvent shiftDown(QEvent::KeyPress, Qt::Key_Down,
                              Qt::ShiftModifier | Qt::AltModifier);
    CHECK(modifiersWithoutKeypad(shiftDown) == (Qt::ShiftModifier | Qt::AltModifier));
}
