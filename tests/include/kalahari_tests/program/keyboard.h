// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file keyboard.h
/// @brief The keys the writer presses, for the tests of the whole program
///
/// Each key comes as the system gives it (Qt Test, to the window with the focus): the presses
/// of its modifiers first, then the key as a shortcut (ShortcutOverride to the widget with the
/// keys, then the shortcuts of Qt: the commands of the window, QShortcut), else to the widget
/// with the keys: the one that holds the keyboard, a menu or a list open over the window, or
/// the widget with the focus. A key of a command runs the command, as the writer's key does.

#ifndef KALAHARI_TESTS_PROGRAM_KEYBOARD_H
#define KALAHARI_TESTS_PROGRAM_KEYBOARD_H

#include <Qt>

class QKeySequence;
class QString;
class QWidget;

namespace kalahari::test {

/// @brief Put the focus in @p widget, as the writer does with Tab or a click, its window in
///        front
void focus(QWidget& widget);

/// @brief Put the focus in the first widget of @p area that Tab comes to, as the writer comes
///        into a group with Tab: the first one in the order of Tab that is shown, enabled and
///        takes Tab
void tabInto(QWidget& area);

/// @brief The widget the keys go to now: the one that holds the keyboard, else a menu or a
///        list open over the window (its widget with the focus), else the widget with the
///        focus; none when no window has the focus
[[nodiscard]] QWidget* keysWidget();

/// @brief Where the keys go now (keysWidget()), as a finding names it: the class of the
///        widget, or "nowhere"
[[nodiscard]] QString keysPlace();

/// @brief Press and release @p key with @p modifiers where the keys go now
void press(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier);

/// @brief Press the keys of @p keys one after another where the keys go:
///        QKeySequence(QStringLiteral("Ctrl+Shift+M")); after the Menu key the system asks for
///        the context menu, as Windows and X11 do
void press(const QKeySequence& keys);

/// @brief Type @p text where the keys go, key by key: a capital letter with Shift; the
///        characters of the text, Return and Tab are pressed with press()
void type(const QString& text);

/// @brief Write @p keys where the keys go: its characters typed, each key in braces pressed,
///        as QKeySequence names it in its portable text: " Then{Ctrl+Backspace}{Shift+Return}"
///        (on macOS Ctrl is Cmd, Meta is Control and Alt is Option); a key that a layout of the
///        system gives with another text than its letter has the text after "=":
///        "{Ctrl+Alt+A=ą}", AltGr and A of the Polish layout as Windows gives them
void write(const QString& keys);

/// @brief Press @p key with @p modifiers in @p widget, which has to have the keys
void press(QWidget& widget, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier);

/// @brief Type @p text in @p widget, which has to have the keys
void type(QWidget& widget, const QString& text);

/// @brief Type @p text over all the text of field @p widget, which has to have the keys:
///        Ctrl+A, then the text
void typeOver(QWidget& widget, const QString& text);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_KEYBOARD_H
