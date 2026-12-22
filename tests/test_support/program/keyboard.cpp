// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file keyboard.cpp
/// @brief The keys the writer presses in a widget

#include "kalahari_tests/program/keyboard.h"

#include "kalahari_tests/editor/editor_test_utils.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QKeyEvent>
#include <QString>
#include <QWidget>

namespace kalahari::test {

namespace {

/// Press and release @p key with @p modifiers and the text it types, @p text
void pressTyping(QWidget& widget, int key, Qt::KeyboardModifiers modifiers, const QString& text) {
    QKeyEvent down(QEvent::KeyPress, key, modifiers, text);
    QCoreApplication::sendEvent(&widget, &down);
    QKeyEvent up(QEvent::KeyRelease, key, modifiers, text);
    QCoreApplication::sendEvent(&widget, &up);
}

}  // namespace

void focus(QWidget& widget) {
    // Its window in front, as the system puts it there (the tests have no system that does
    // it when a window over it closes)
    widget.activateWindow();
    REQUIRE(waitUntil([&widget] { return widget.isActiveWindow(); }));
    widget.setFocus(Qt::TabFocusReason);
}

void press(QWidget& widget, Qt::Key key, Qt::KeyboardModifiers modifiers) {
    const QString text = key == Qt::Key_Space ? QStringLiteral(" ") : QString();
    pressTyping(widget, key, modifiers, text);
}

void type(QWidget& widget, const QString& text) {
    for (const QChar character : text) {
        pressTyping(widget, character.toUpper().unicode(), Qt::NoModifier, QString(character));
    }
}

void typeOver(QWidget& widget, const QString& text) {
    press(widget, Qt::Key_A, Qt::ControlModifier);
    type(widget, text);
}

}  // namespace kalahari::test
