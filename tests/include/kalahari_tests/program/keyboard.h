// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file keyboard.h
/// @brief The keys the writer presses in a widget, for the tests of the whole program

#ifndef KALAHARI_TESTS_PROGRAM_KEYBOARD_H
#define KALAHARI_TESTS_PROGRAM_KEYBOARD_H

#include <Qt>

class QString;
class QWidget;

namespace kalahari::test {

/// @brief Put the focus in @p widget, as the writer does with Tab or a click, its window in
///        front
void focus(QWidget& widget);

/// @brief Press and release @p key with @p modifiers in @p widget, which has the focus
void press(QWidget& widget, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier);

/// @brief Type @p text in @p widget, which has the focus, key by key
void type(QWidget& widget, const QString& text);

/// @brief Type @p text over all the text of field @p widget, which has the focus: Ctrl+A,
///        then the text
void typeOver(QWidget& widget, const QString& text);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_KEYBOARD_H
