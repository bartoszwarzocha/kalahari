// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file keyboard.cpp
/// @brief The keys the writer presses

#include "kalahari_tests/program/keyboard.h"

#include "kalahari_tests/program/window_views.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyCombination>
#include <QKeySequence>
#include <QPoint>
#include <QString>
#include <QTest>
#include <QWidget>
#include <QWindow>

namespace kalahari::test {

namespace {

/// Where the keys go: Qt Test sends them as the system does when it is given no widget
// A null pointer of type QWidget picks the functions of Qt Test for widgets, not for windows
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
QWidget* const SYSTEM = nullptr;

/// The widget @p widget has the keys
void requireKeysIn(const QWidget& widget) {
    INFO("The keys go to " << (keysWidget() == nullptr
                                   ? "no widget"
                                   : keysWidget()->metaObject()->className())
                           << ", not to " << widget.metaObject()->className());
    REQUIRE(keysWidget() == &widget);
}

/// After the Menu key the system asks for the context menu (Qt's X11 plugin and its key map
/// of Windows do), from the window with the keys, which gives it to its widget with the keys
/// (QWidgetWindow): Qt Test sends only the key
void askForMenuAfter(const QKeyCombination& key) {
    if (key.key() != Qt::Key_Menu || key.keyboardModifiers() != Qt::NoModifier) {
        return;
    }
    QWindow* window = QGuiApplication::focusWindow();
    REQUIRE(window != nullptr);
    QContextMenuEvent menu(QContextMenuEvent::Keyboard, QPoint(), QPoint());
    QCoreApplication::sendEvent(window, &menu);
}

/// The key that @p name in braces of write() names: as QKeySequence names it, and after "="
/// the text it gives where a layout of the system gives another than its letter
void pressNamed(const QString& name) {
    const qsizetype equals = name.lastIndexOf(QLatin1Char('='));
    const bool withText = equals > 0 && equals + 1 < name.size();
    const QKeySequence key(withText ? name.left(equals) : name, QKeySequence::PortableText);
    INFO("The key " << name.toStdString());
    REQUIRE(key.count() == 1);
    if (withText) {
        QTest::sendKeyEvent(QTest::Click, SYSTEM, key[0].key(), name.mid(equals + 1),
                            key[0].keyboardModifiers());
    } else {
        press(key);
    }
}

}  // namespace

void focus(QWidget& widget) {
    bringToFront(*widget.window());
    widget.setFocus(Qt::TabFocusReason);
}

void tabInto(QWidget& area) {
    const auto takesTab = [&area](const QWidget& widget) {
        return area.isAncestorOf(&widget) && widget.isVisible() && widget.isEnabled() &&
               (widget.focusPolicy() & Qt::TabFocus) != 0;
    };
    QWidget* widget = area.nextInFocusChain();
    while (widget != &area && !takesTab(*widget)) {
        widget = widget->nextInFocusChain();
    }
    INFO("No widget of " << area.metaObject()->className() << " takes Tab");
    REQUIRE(widget != &area);
    focus(*widget);
}

QWidget* keysWidget() {
    if (QWidget* grabber = QWidget::keyboardGrabber()) {
        return grabber;
    }
    if (QWidget* popup = QApplication::activePopupWidget()) {
        return popup->focusWidget() != nullptr ? popup->focusWidget() : popup;
    }
    return QApplication::focusWidget();
}

QString keysPlace() {
    const QWidget* keys = keysWidget();
    return keys == nullptr ? QStringLiteral("nowhere")
                           : QString::fromLatin1(keys->metaObject()->className());
}

void press(Qt::Key key, Qt::KeyboardModifiers modifiers) {
    QTest::keyClick(SYSTEM, key, modifiers);
    askForMenuAfter(QKeyCombination(modifiers, key));
}

void press(const QKeySequence& keys) {
    for (int index = 0; index < keys.count(); ++index) {
        QTest::keySequence(SYSTEM, QKeySequence(keys[index]));
        askForMenuAfter(keys[index]);
    }
}

void type(const QString& text) {
    for (const QChar character : text) {
        // The key of a character is the code of its capital letter (Qt::Key_A, Qt::Key_0)
        const auto key = static_cast<Qt::Key>(character.toUpper().unicode());
        const Qt::KeyboardModifiers modifiers =
            character.isUpper() ? Qt::ShiftModifier : Qt::NoModifier;
        QTest::sendKeyEvent(QTest::Click, SYSTEM, key, QString(character), modifiers);
    }
}

void write(const QString& keys) {
    qsizetype from = 0;
    while (from < keys.size()) {
        const qsizetype open = keys.indexOf(QLatin1Char('{'), from);
        const qsizetype close = open < 0 ? -1 : keys.indexOf(QLatin1Char('}'), open);
        if (close < 0) {
            type(keys.mid(from));
            return;
        }
        type(keys.mid(from, open - from));
        pressNamed(keys.mid(open + 1, close - open - 1));
        from = close + 1;
    }
}

void press(QWidget& widget, Qt::Key key, Qt::KeyboardModifiers modifiers) {
    requireKeysIn(widget);
    press(key, modifiers);
}

void type(QWidget& widget, const QString& text) {
    requireKeysIn(widget);
    type(text);
}

void typeOver(QWidget& widget, const QString& text) {
    press(widget, Qt::Key_A, Qt::ControlModifier);
    type(widget, text);
}

}  // namespace kalahari::test
