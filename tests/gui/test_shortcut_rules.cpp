// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_shortcut_rules.cpp
/// @brief Which keys a command can have: the keys of the text, of the bars and of the system

#include "kalahari/editor/find_replace_bar.h"
#include "kalahari/editor/text_keys.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QKeyEvent>
#include <QKeySequence>
#include <QRegularExpression>
#include <QShortcut>

#include <algorithm>
#include <string>
#include <vector>

using namespace kalahari::gui;
using Result = KeyCheck::Result;

namespace {

QKeyCombination keys(Qt::KeyboardModifiers modifiers, Qt::Key key) {
    return QKeyCombination(modifiers, key);
}

Result resultOf(ShortcutPlatform platform, QKeyCombination combination,
                const std::string& commandId = "file.close") {
    return ShortcutRules(platform).check(combination, commandId).result;
}

const Qt::KeyboardModifiers NONE = Qt::NoModifier;
const Qt::KeyboardModifiers SHIFT = Qt::ShiftModifier;
const Qt::KeyboardModifiers CTRL = Qt::ControlModifier;
const Qt::KeyboardModifiers ALT = Qt::AltModifier;
const Qt::KeyboardModifiers META = Qt::MetaModifier;

}  // namespace

TEST_CASE("Shortcut rules: keys that type text are refused", "[gui][shortcuts][rules]") {
    for (const ShortcutPlatform platform : {ShortcutPlatform::Windows, ShortcutPlatform::Linux}) {
        CHECK(resultOf(platform, keys(NONE, Qt::Key_K)) == Result::Refused);
        CHECK(resultOf(platform, keys(SHIFT, Qt::Key_K)) == Result::Refused);
        CHECK(resultOf(platform, keys(NONE, Qt::Key_Space)) == Result::Refused);
        CHECK(resultOf(platform, keys(SHIFT, Qt::Key_5)) == Result::Refused);
        CHECK(resultOf(platform, keys(NONE, Qt::Key_Exclam)) == Result::Refused);
        CHECK(resultOf(platform, keys(CTRL, Qt::Key_K)) == Result::Allowed);
        CHECK(resultOf(platform, keys(ALT | SHIFT, Qt::Key_K)) == Result::Allowed);
        CHECK(resultOf(platform, keys(CTRL | SHIFT, Qt::Key_K)) == Result::Allowed);
        CHECK(resultOf(platform, keys(NONE, Qt::Key_F7)) == Result::Allowed);
        const KeyCheck typing = ShortcutRules(platform).check(keys(NONE, Qt::Key_K), "file.close");
        CHECK(typing.reason.contains(QStringLiteral("types text")));
        CHECK(typing.brief == QStringLiteral("types text"));
    }

    // On macOS Option with a key types a character as well: Cmd or Control makes a shortcut
    const ShortcutPlatform mac = ShortcutPlatform::MacOS;
    CHECK(resultOf(mac, keys(NONE, Qt::Key_K)) == Result::Refused);
    CHECK(resultOf(mac, keys(ALT, Qt::Key_K)) == Result::Refused);
    CHECK(resultOf(mac, keys(ALT | SHIFT, Qt::Key_K)) == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_K)) == Result::Allowed);
    CHECK(resultOf(mac, keys(META, Qt::Key_G)) == Result::Allowed);
    CHECK(resultOf(mac, keys(CTRL | ALT, Qt::Key_K)) == Result::Allowed);
}

TEST_CASE("Shortcut rules: Alt with a letter is kept for the menus", "[gui][shortcuts][rules]") {
    // Regression: a command could get Alt+P, the access key of the File menu in Polish
    // (&Plik), and then neither the command nor the menu worked with it
    for (const ShortcutPlatform platform : {ShortcutPlatform::Windows, ShortcutPlatform::Linux}) {
        const ShortcutRules rules(platform);
        for (int key = Qt::Key_A; key <= Qt::Key_Z; ++key) {
            const QKeyCombination letter = keys(ALT, static_cast<Qt::Key>(key));
            INFO(ShortcutRules::keysText(letter).toStdString());
            CHECK(rules.check(letter, "file.close").result == Result::Refused);
        }
        const KeyCheck menu = rules.check(keys(ALT, Qt::Key_P), "file.close");
        CHECK(menu.reason == QStringLiteral("%1 is kept for the menus: Alt with a letter opens "
                                            "the menu with that letter underlined in its name.")
                                     .arg(ShortcutRules::keysText(keys(ALT, Qt::Key_P))) +
                                 QStringLiteral(" It is a fixed key: choose another shortcut."));
        CHECK(menu.brief == QStringLiteral("a fixed key"));

        // Alt with other keys, and with Shift, stays free; the keys of the find bar say what
        // they do there
        CHECK(rules.check(keys(ALT, Qt::Key_1), "file.close").result == Result::Allowed);
        CHECK(rules.check(keys(ALT, Qt::Key_F7), "file.close").result != Result::Refused);
        CHECK(rules.check(keys(ALT | SHIFT, Qt::Key_P), "file.close").result == Result::Allowed);
        CHECK(rules.check(keys(ALT, Qt::Key_W), "file.close").reason.startsWith(
            QStringLiteral("In the find bar ")));
    }
}

TEST_CASE("Shortcut rules: Ctrl+Alt is AltGr on Windows and the desktop's on Linux",
          "[gui][shortcuts][rules]") {
    const KeyCheck windows =
        ShortcutRules(ShortcutPlatform::Windows).check(keys(CTRL | ALT, Qt::Key_K), "file.close");
    CHECK(windows.result == Result::Refused);
    CHECK(windows.reason.contains(QStringLiteral("AltGr")));
    CHECK(windows.brief == QStringLiteral("Ctrl+Alt is AltGr"));
    CHECK(resultOf(ShortcutPlatform::Windows, keys(CTRL | ALT | SHIFT, Qt::Key_F5)) ==
          Result::Refused);

    const KeyCheck linux =
        ShortcutRules(ShortcutPlatform::Linux).check(keys(CTRL | ALT, Qt::Key_T), "file.close");
    CHECK(linux.result == Result::Refused);
    CHECK(linux.reason.contains(QStringLiteral("Ctrl+Alt")));
    CHECK(linux.brief == QStringLiteral("Ctrl+Alt belongs to the desktop"));
}

TEST_CASE("Shortcut rules: the keys of the system", "[gui][shortcuts][rules]") {
    const ShortcutPlatform windows = ShortcutPlatform::Windows;
    CHECK(resultOf(windows, keys(ALT, Qt::Key_Tab)) == Result::Refused);
    CHECK(resultOf(windows, keys(ALT, Qt::Key_Space)) == Result::Refused);
    CHECK(resultOf(windows, keys(CTRL, Qt::Key_Escape)) == Result::Refused);
    CHECK(resultOf(windows, keys(CTRL | SHIFT, Qt::Key_Escape)) == Result::Refused);
    CHECK(resultOf(windows, keys(META, Qt::Key_E)) == Result::Refused);
    CHECK(resultOf(windows, keys(NONE, Qt::Key_Print)) == Result::Refused);
    CHECK(resultOf(windows, keys(NONE, Qt::Key_Tab)) == Result::Refused);
    CHECK(resultOf(windows, keys(SHIFT, Qt::Key_Tab)) == Result::Refused);
    // Alt+F4 closes the window: only Exit may have it
    CHECK(resultOf(windows, keys(ALT, Qt::Key_F4), "file.close") == Result::Refused);
    CHECK(resultOf(windows, keys(ALT, Qt::Key_F4), "file.exit") == Result::Allowed);

    // Each says what the keys do, and in a few words why for a summary
    const ShortcutRules windowsRules(windows);
    const KeyCheck switching = windowsRules.check(keys(ALT, Qt::Key_Tab), "file.close");
    CHECK(switching.reason ==
          QStringLiteral("%1 switches the windows of the system: it does not reach the program.")
              .arg(ShortcutRules::keysText(keys(ALT, Qt::Key_Tab))));
    CHECK(switching.brief == QStringLiteral("a key of the system"));
    CHECK(windowsRules.check(keys(META, Qt::Key_E), "file.close").brief ==
          QStringLiteral("the Windows key"));
    // Shift+Tab works as in every program: a fixed key; Tab types a tab character in the text
    const KeyCheck field = windowsRules.check(keys(SHIFT, Qt::Key_Tab), "file.close");
    CHECK(field.reason ==
          QStringLiteral(
              "%1 goes back to the previous field. It is a fixed key: choose another shortcut.")
              .arg(ShortcutRules::keysText(keys(SHIFT, Qt::Key_Tab))));
    CHECK(field.brief == QStringLiteral("a fixed key"));
    const KeyCheck tab = windowsRules.check(keys(NONE, Qt::Key_Tab), "file.close");
    CHECK(tab.reason ==
          QStringLiteral(
              "In the text %1 types a tab character. It is a fixed key: choose another shortcut.")
              .arg(ShortcutRules::keysText(keys(NONE, Qt::Key_Tab))));
    CHECK(tab.brief == QStringLiteral("a fixed key"));

    const ShortcutPlatform linux = ShortcutPlatform::Linux;
    CHECK(resultOf(linux, keys(ALT, Qt::Key_Tab)) == Result::Refused);
    CHECK(resultOf(linux, keys(META, Qt::Key_E)) == Result::Refused);
    CHECK(resultOf(linux, keys(ALT, Qt::Key_F4), "file.close") == Result::Refused);
    CHECK(resultOf(linux, keys(ALT, Qt::Key_F4), "file.exit") == Result::Allowed);

    // macOS: Cmd is Ctrl, Control is Meta
    const ShortcutPlatform mac = ShortcutPlatform::MacOS;
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Q), "file.close") == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Q), "file.exit") == Result::Allowed);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Comma), "file.close") == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Comma), "edit.settings") == Result::Allowed);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_H)) == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Tab)) == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Space)) == Result::Refused);
    CHECK(resultOf(mac, keys(META, Qt::Key_Up)) == Result::Refused);
    CHECK(resultOf(mac, keys(META, Qt::Key_F2)) == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL | SHIFT, Qt::Key_4)) == Result::Refused);
    CHECK(resultOf(mac, keys(CTRL, Qt::Key_Dollar)) == Result::Refused);
    // Alt+F4 is no key of macOS
    CHECK(resultOf(mac, keys(ALT, Qt::Key_F4)) == Result::Allowed);
}

TEST_CASE("Shortcut rules: the fixed keys say what they do", "[gui][shortcuts][rules]") {
    const ShortcutRules windows(ShortcutPlatform::Windows);
    const QString fixed = QStringLiteral(" It is a fixed key: choose another shortcut.");

    const KeyCheck word = windows.check(keys(CTRL, Qt::Key_Backspace), "file.close");
    CHECK(word.result == Result::Refused);
    CHECK(word.reason == QStringLiteral("In the text %1 deletes the word before the cursor.")
                                 .arg(ShortcutRules::keysText(keys(CTRL, Qt::Key_Backspace))) +
                             fixed);
    CHECK(word.brief == QStringLiteral("a fixed key"));
    CHECK(windows.check(keys(SHIFT, Qt::Key_Right), "file.close")
              .reason.contains(QStringLiteral("extends the selection by a character")));
    CHECK(windows.check(keys(CTRL, Qt::Key_Tab), "file.close")
              .reason.startsWith(ShortcutRules::keysText(keys(CTRL, Qt::Key_Tab)) +
                                 QStringLiteral(" goes to the next tab.")));

    // Esc closes what is open, wherever it is
    const KeyCheck escape = windows.check(keys(NONE, Qt::Key_Escape), "file.close");
    CHECK(escape.result == Result::Refused);
    CHECK(escape.reason ==
          QStringLiteral(
              "%1 closes the windows, the find bar and the frames of the annotations and notes.")
                  .arg(ShortcutRules::keysText(keys(NONE, Qt::Key_Escape))) +
              fixed);

    CHECK(windows.check(keys(ALT, Qt::Key_C), "file.close").reason ==
          QStringLiteral("In the find bar %1 turns on “Match case”.")
                  .arg(ShortcutRules::keysText(keys(ALT, Qt::Key_C))) +
              fixed);
    CHECK(windows.check(keys(CTRL, Qt::Key_Return), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(CTRL, Qt::Key_Enter), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(CTRL, Qt::Key_Tab), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(CTRL | SHIFT, Qt::Key_Tab), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(NONE, Qt::Key_Return), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(SHIFT, Qt::Key_F10), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(NONE, Qt::Key_Menu), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(CTRL | SHIFT, Qt::Key_Z), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(SHIFT, Qt::Key_Delete), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(CTRL | SHIFT, Qt::Key_Right), "file.close").result == Result::Refused);
    CHECK(windows.check(keys(NONE, Qt::Key_PageDown), "file.close").result == Result::Refused);
    // The keypad makes no difference
    CHECK(windows.check(QKeyCombination(CTRL | Qt::KeypadModifier, Qt::Key_Home), "file.close")
              .result == Result::Refused);

    // The keys of the Annotations panel work only in its list: a command may have them
    CHECK(windows.check(keys(NONE, Qt::Key_F2), "view.navigator").result == Result::Allowed);
    CHECK(windows.check(keys(NONE, Qt::Key_Delete), "file.close").result == Result::Refused);

    // macOS: Option+arrows move by words, and the options of the find bar are Option+Cmd
    const ShortcutRules mac(ShortcutPlatform::MacOS);
    CHECK(mac.check(keys(ALT, Qt::Key_Left), "file.close").result == Result::Refused);
    CHECK(mac.check(keys(CTRL, Qt::Key_Up), "file.close").result == Result::Refused);
    CHECK(mac.check(keys(META, Qt::Key_K), "file.close").result == Result::Refused);
    CHECK(mac.check(keys(CTRL | ALT, Qt::Key_C), "file.close").result == Result::Refused);
    CHECK(mac.check(keys(ALT, Qt::Key_Down), "file.close").result == Result::Refused);
    CHECK(mac.check(keys(CTRL | ALT, Qt::Key_Down), "edit.nextTodo").result == Result::Allowed);
}

TEST_CASE("Shortcut rules: keys some desktops take only bring a warning",
          "[gui][shortcuts][rules]") {
    const ShortcutRules linux(ShortcutPlatform::Linux);
    const KeyCheck desktops = linux.check(keys(CTRL, Qt::Key_F2), "file.close");
    CHECK(desktops.result == Result::Warning);
    CHECK(desktops.reason.contains(QStringLiteral("KDE and Xfce")));
    // KDE switches its desktops with Ctrl+F1–F4 only, Xfce with Ctrl+F1–F12
    const KeyCheck xfce = linux.check(keys(CTRL, Qt::Key_F7), "file.close");
    CHECK(xfce.result == Result::Warning);
    CHECK(xfce.reason.startsWith(QStringLiteral("In Xfce ")));
    CHECK(linux.check(keys(ALT, Qt::Key_F2), "file.close").result == Result::Warning);
    CHECK(linux.check(keys(ALT, Qt::Key_F11), "file.close").result == Result::Allowed);
    CHECK(linux.check(keys(CTRL | SHIFT, Qt::Key_F2), "file.close").result == Result::Allowed);

    CHECK(resultOf(ShortcutPlatform::Windows, keys(CTRL, Qt::Key_F2)) == Result::Allowed);
    CHECK(resultOf(ShortcutPlatform::Windows, keys(ALT, Qt::Key_F2)) == Result::Allowed);

    CHECK(resultOf(ShortcutPlatform::MacOS, keys(NONE, Qt::Key_F11)) == Result::Warning);
    CHECK(resultOf(ShortcutPlatform::MacOS, keys(SHIFT, Qt::Key_F11)) == Result::Allowed);
}

TEST_CASE("Shortcut rules: every shortcut of the program is allowed", "[gui][shortcuts][rules]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    const ShortcutRules rules;
    for (const Command& command : kalahari::test::commands().getAllCommands()) {
        if (command.shortcut.isEmpty()) {
            continue;
        }
        const QKeyCombination combination = command.shortcut.toQKeySequence()[0];
        const KeyCheck check = rules.check(combination, command.id);
        INFO(command.id << ": " << check.reason.toStdString());
        CHECK(check.result != Result::Refused);
    }
}

TEST_CASE("Shortcut rules: the list shows every key of the text", "[gui][shortcuts][rules]") {
    for (const ShortcutPlatform platform :
         {ShortcutPlatform::Windows, ShortcutPlatform::Linux, ShortcutPlatform::MacOS}) {
        const bool mac = platform == ShortcutPlatform::MacOS;
        const std::vector<FixedKeyGroup> groups = ShortcutRules(platform).fixedGroups();
        REQUIRE_FALSE(groups.empty());
        const FixedKeyGroup& text = groups.front();
        CHECK(text.title == QStringLiteral("Fixed: in the text"));
        CHECK(groups.back().system);
        for (const FixedKeyGroup& group : groups) {
            CHECK(group.title.startsWith(QStringLiteral("Fixed: ")));
        }

        for (const kalahari::editor::TextKey& textKey : kalahari::editor::textKeys(mac)) {
            bool shown = false;
            for (const FixedKeys& row : text.rows) {
                shown = shown || row.covers(textKey.keys);
            }
            INFO(QKeySequence(textKey.keys).toString(QKeySequence::PortableText).toStdString()
                 << (mac ? " (macOS)" : ""));
            CHECK(shown);
        }
    }
}

TEST_CASE("Shortcut rules: Shift+Enter starts a new line in the paragraph",
          "[gui][shortcuts][rules][linebreak]") {
    for (const ShortcutPlatform platform :
         {ShortcutPlatform::Windows, ShortcutPlatform::Linux, ShortcutPlatform::MacOS}) {
        const ShortcutRules rules(platform);
        const std::vector<FixedKeyGroup> groups = rules.fixedGroups();
        REQUIRE_FALSE(groups.empty());
        const std::vector<FixedKeys>& rows = groups.front().rows;  // the keys of the text
        const auto rowOf = [&rows](const QString& label) -> const FixedKeys* {
            const auto it = std::find_if(rows.cbegin(), rows.cend(),
                                         [&label](const FixedKeys& r) { return r.label == label; });
            return it != rows.cend() ? &*it : nullptr;
        };
        const FixedKeys* newLine = rowOf(QStringLiteral("New line in the paragraph"));
        const FixedKeys* newParagraph = rowOf(QStringLiteral("New paragraph"));
        REQUIRE(newLine != nullptr);
        REQUIRE(newParagraph != nullptr);

        CHECK(newLine->covers(keys(SHIFT, Qt::Key_Return)));
        CHECK(newLine->covers(QKeyCombination(SHIFT | Qt::KeypadModifier, Qt::Key_Enter)));
        CHECK_FALSE(newParagraph->covers(keys(SHIFT, Qt::Key_Return)));
        CHECK(newParagraph->covers(keys(NONE, Qt::Key_Return)));

        const KeyCheck check = rules.check(keys(SHIFT, Qt::Key_Return), "file.close");
        CHECK(check.result == Result::Refused);
        CHECK(check.reason.contains(QStringLiteral("starts a new line in the paragraph")));
    }
}

TEST_CASE("Shortcut rules: the keys of the find bar are fixed", "[gui][shortcuts][rules]") {
    // The bar's keys work while it is shown: a command with one of them would not get it
    // there, or be ambiguous
    const kalahari::editor::FindReplaceBar bar;
    QList<QKeyCombination> barKeys = kalahari::editor::FindReplaceBar::optionKeys();
    const QList<QShortcut*> shortcuts = bar.findChildren<QShortcut*>();
    REQUIRE_FALSE(shortcuts.isEmpty());
    for (const QShortcut* shortcut : shortcuts) {
        barKeys.append(shortcut->key()[0]);
    }
    const ShortcutRules rules;
    for (const QKeyCombination keys : barKeys) {
        INFO(QKeySequence(keys).toString(QKeySequence::PortableText).toStdString());
        CHECK(rules.check(keys, "file.close").result == Result::Refused);
    }
}

TEST_CASE("Shortcut rules: a key press is written as the shortcuts are",
          "[gui][shortcuts][rules]") {
    const auto pressed = [](int key, Qt::KeyboardModifiers modifiers) {
        const QKeyEvent event(QEvent::KeyPress, key, modifiers);
        return ShortcutRules::keysOf(&event);
    };
    CHECK(pressed(Qt::Key_Backtab, SHIFT) == keys(SHIFT, Qt::Key_Tab));
    CHECK(pressed(Qt::Key_Backtab, CTRL | SHIFT) == keys(CTRL | SHIFT, Qt::Key_Tab));
    // Shift+1 is "!", which Qt matches without Shift
    CHECK(pressed(Qt::Key_Exclam, CTRL | SHIFT) == keys(CTRL, Qt::Key_Exclam));
    CHECK(pressed(Qt::Key_Plus, CTRL | SHIFT) == keys(CTRL, Qt::Key_Plus));
    CHECK(pressed(Qt::Key_A, CTRL | SHIFT) == keys(CTRL | SHIFT, Qt::Key_A));
    CHECK(pressed(Qt::Key_5, CTRL | SHIFT) == keys(CTRL | SHIFT, Qt::Key_5));
    CHECK(pressed(Qt::Key_Space, SHIFT) == keys(SHIFT, Qt::Key_Space));
    CHECK(pressed(Qt::Key_Plus, CTRL | Qt::KeypadModifier) == keys(CTRL, Qt::Key_Plus));
    CHECK(pressed(Qt::Key_Control, CTRL).key() == Qt::Key_unknown);
    CHECK(pressed(Qt::Key_Shift, SHIFT).key() == Qt::Key_unknown);
    CHECK(pressed(Qt::Key_Alt, ALT).key() == Qt::Key_unknown);
}

TEST_CASE("Shortcut rules: Shift with a key of the row of digits is written with the digit",
          "[gui][shortcuts][rules]") {
    // The system's codes of the key 8 above the letters and of the key - beside 0
#if defined(Q_OS_WIN)
    const quint32 eightScanCode = 0x09;
    const quint32 eightVirtualKey = '8';
    const quint32 minusScanCode = 0x0C;
    const quint32 minusVirtualKey = 0xBD;  // VK_OEM_MINUS
#elif defined(Q_OS_MACOS)
    const quint32 eightScanCode = 0;
    const quint32 eightVirtualKey = 0x1C;  // kVK_ANSI_8
    const quint32 minusScanCode = 0;
    const quint32 minusVirtualKey = 0x1B;  // kVK_ANSI_Minus
#else
    const quint32 eightScanCode = 17;  // XKB key codes
    const quint32 eightVirtualKey = 0x2a;  // the key sym of "*"
    const quint32 minusScanCode = 20;
    const quint32 minusVirtualKey = 0x5f;  // the key sym of "_"
#endif
    const auto pressed = [](int key, Qt::KeyboardModifiers modifiers, quint32 scanCode,
                            quint32 virtualKey) {
        const QKeyEvent event(QEvent::KeyPress, key, modifiers, scanCode, virtualKey, 0);
        return ShortcutRules::keysOf(&event);
    };

    // Ctrl+Shift+8 comes as Ctrl+* on Polish and American keyboards: the shortcut of
    // View > Show Formatting Marks, so the list of shortcuts finds it taken
    CHECK(pressed(Qt::Key_Asterisk, CTRL | SHIFT, eightScanCode, eightVirtualKey) ==
          keys(CTRL | SHIFT, Qt::Key_8));
    CHECK(pressed(Qt::Key_8, CTRL | SHIFT, eightScanCode, eightVirtualKey) ==
          keys(CTRL | SHIFT, Qt::Key_8));
    // Without Shift the key is what it types
    CHECK(pressed(Qt::Key_8, CTRL, eightScanCode, eightVirtualKey) == keys(CTRL, Qt::Key_8));
    // Any other key is the character Shift types, without Shift
    CHECK(pressed(Qt::Key_Underscore, CTRL | SHIFT, minusScanCode, minusVirtualKey) ==
          keys(CTRL, Qt::Key_Underscore));
}

TEST_CASE("Shortcut rules: the Windows key and the Super key go by their names",
          "[gui][shortcuts][rules]") {
#if !defined(Q_OS_MACOS)
    // Qt writes them as Meta, which neither Windows nor the Linux desktops call them
#if defined(Q_OS_WIN)
    const QString metaKey = QStringLiteral("Win");
#else
    const QString metaKey = QStringLiteral("Super");
#endif
    CHECK(ShortcutRules::keysText(keys(META, Qt::Key_J)) == metaKey + QStringLiteral("+J"));
    CHECK(ShortcutRules::keysText(keys(META | CTRL | SHIFT, Qt::Key_F5)) ==
          metaKey + QStringLiteral("+") + ShortcutRules::keysText(keys(CTRL | SHIFT, Qt::Key_F5)));

    // The refusal names them as the row of the system does
    const KeyCheck check = ShortcutRules().check(keys(META, Qt::Key_J), "file.close");
    CHECK(check.result == Result::Refused);
    CHECK(check.reason.startsWith(metaKey + QStringLiteral("+J")));
#endif
    // Keys without them are written as Qt writes them
    CHECK(ShortcutRules::keysText(keys(CTRL | SHIFT, Qt::Key_F5)) ==
          QKeySequence(keys(CTRL | SHIFT, Qt::Key_F5)).toString(QKeySequence::NativeText));
}

TEST_CASE("Shortcut rules: rows of every key with some modifiers", "[gui][shortcuts][rules]") {
    FixedKeys altGr;
    altGr.anyKeyWith = CTRL | ALT;
    altGr.anyKeyText = QStringLiteral("Ctrl+Alt+…");
    CHECK(altGr.covers(keys(CTRL | ALT, Qt::Key_K)));
    CHECK(altGr.covers(keys(CTRL | ALT | SHIFT, Qt::Key_F5)));
    CHECK_FALSE(altGr.covers(keys(CTRL, Qt::Key_K)));
    CHECK(altGr.keysText() == QStringLiteral("Ctrl+Alt+…"));

    FixedKeys enter;
    enter.keys = {keys(NONE, Qt::Key_Return), keys(NONE, Qt::Key_Enter)};
    CHECK(enter.covers(QKeyCombination(Qt::KeypadModifier, Qt::Key_Enter)));
    CHECK_FALSE(enter.covers(keys(SHIFT, Qt::Key_Return)));
    // Enter of the keypad does what the main one does: the list names it once
    CHECK(enter.keysText() == ShortcutRules::keysText(keys(NONE, Qt::Key_Return)));
    enter.keys.append(keys(CTRL, Qt::Key_Enter));
    CHECK(enter.keysText() == ShortcutRules::keysText(keys(NONE, Qt::Key_Return)) +
                                  QStringLiteral(", ") +
                                  ShortcutRules::keysText(keys(CTRL, Qt::Key_Enter)));
}

TEST_CASE("Shortcut rules: two keys that select stand for all", "[gui][shortcuts][rules]") {
    for (const ShortcutPlatform platform :
         {ShortcutPlatform::Windows, ShortcutPlatform::Linux, ShortcutPlatform::MacOS}) {
        const bool mac = platform == ShortcutPlatform::MacOS;
        const FixedKeyGroup text = ShortcutRules(platform).fixedGroups().front();
        const auto selecting =
            std::find_if(text.rows.begin(), text.rows.end(), [](const FixedKeys& row) {
                return row.label == QStringLiteral("Selecting: Shift with the keys above");
            });
        REQUIRE(selecting != text.rows.end());
        // A list of every key with Shift would be too long to read
        const QKeyCombination byWord = keys((mac ? ALT : CTRL) | SHIFT, Qt::Key_Right);
        CHECK(selecting->keysText() == ShortcutRules::keysText(keys(SHIFT, Qt::Key_Left)) +
                                           QStringLiteral(", ") + ShortcutRules::keysText(byWord));
        for (const kalahari::editor::TextKey& textKey : kalahari::editor::textKeys(mac)) {
            if (textKey.extendSelection) {
                INFO(QKeySequence(textKey.keys).toString(QKeySequence::PortableText).toStdString());
                CHECK(selecting->covers(textKey.keys));
                CHECK(selecting->reasonFor(textKey.keys)
                          .contains(QStringLiteral("extends the selection")));
            }
        }
    }
}

TEST_CASE("Shortcut rules: every fixed key says what it does", "[gui][shortcuts][rules]") {
    const QRegularExpression placeholder(QStringLiteral("%[0-9]"));
    for (const ShortcutPlatform platform :
         {ShortcutPlatform::Windows, ShortcutPlatform::Linux, ShortcutPlatform::MacOS}) {
        for (const FixedKeyGroup& group : ShortcutRules(platform).fixedGroups()) {
            if (group.local) {
                continue;  // a command may have them: nothing to refuse
            }
            for (const FixedKeys& row : group.rows) {
                CHECK((row.keyReasons.isEmpty() || row.keyReasons.size() == row.keys.size()));
                for (const QKeyCombination fixedKeys : row.keys) {
                    const QString reason = row.reasonFor(fixedKeys);
                    INFO(group.title.toStdString() << " › " << row.label.toStdString() << ": "
                                                   << reason.toStdString());
                    CHECK(reason.contains(ShortcutRules::keysText(fixedKeys)));
                    // Every place of the text is filled ("%" itself is a key: Cmd+%)
                    CHECK_FALSE(reason.contains(placeholder));
                }
            }
        }
    }
}

TEST_CASE("Shortcut rules: a command's keys as a key press brings them and as text",
          "[gui][shortcuts][rules]") {
    const KeyboardShortcut save(Qt::Key_S, Qt::ControlModifier);
    const QKeyCombination pressed = save.toKeyCombination();
    CHECK(pressed == QKeyCombination(Qt::ControlModifier, Qt::Key_S));
    CHECK(KeyboardShortcut::fromKeyCombination(pressed) == save);
    CHECK(KeyboardShortcut::fromQKeySequence(save.toQKeySequence()) == save);
    // A key Qt::Key has no name for (Cyrillic Zhe) goes through as its number
    constexpr int ZHE = 0x0416;
    const KeyboardShortcut zhe(ZHE, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(KeyboardShortcut::fromKeyCombination(zhe.toKeyCombination()) == zhe);

    CHECK(ShortcutRules::shortcutText(save) == ShortcutRules::keysText(pressed));
    CHECK(ShortcutRules::shortcutText(KeyboardShortcut()).isEmpty());
}
