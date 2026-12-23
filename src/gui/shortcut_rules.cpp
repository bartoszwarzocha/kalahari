// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcut_rules.cpp
/// @brief Implementation of ShortcutRules

#include "kalahari/gui/shortcut_rules.h"

#include "kalahari/editor/text_keys.h"
#include "kalahari/gui/command.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QStringList>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

using editor::TextKey;
using editor::TextKeyAction;

constexpr Qt::KeyboardModifiers NONE = Qt::NoModifier;
constexpr Qt::KeyboardModifiers SHIFT = Qt::ShiftModifier;
constexpr Qt::KeyboardModifiers CTRL = Qt::ControlModifier;  // Cmd on macOS
constexpr Qt::KeyboardModifiers ALT = Qt::AltModifier;       // Option on macOS
constexpr Qt::KeyboardModifiers META = Qt::MetaModifier;     // Windows, Super; Control on macOS

/// The key without its modifiers, as a number (see KeyboardShortcut::toKeyCombination())
int keyCodeOf(QKeyCombination keys) {
    return KeyboardShortcut::fromKeyCombination(keys).keyCode;
}

/// The same key with other modifiers
QKeyCombination withModifiers(QKeyCombination keys, Qt::KeyboardModifiers modifiers) {
    return KeyboardShortcut(keyCodeOf(keys), modifiers).toKeyCombination();
}

/// The keypad and the group switch make no difference to a shortcut
QKeyCombination withoutKeypad(QKeyCombination keys) {
    return withModifiers(keys, keys.keyboardModifiers() &
                                   ~(Qt::KeypadModifier | Qt::GroupSwitchModifier));
}

QKeyCombination keyWith(Qt::KeyboardModifiers modifiers, Qt::Key key) {
    return QKeyCombination(modifiers, key);
}

/// Enter of the main keyboard and of the keypad
QList<QKeyCombination> enterKeys(Qt::KeyboardModifiers modifiers) {
    return {keyWith(modifiers, Qt::Key_Return), keyWith(modifiers, Qt::Key_Enter)};
}

/// A key that is a character (a letter, a digit, a mark, the space)
bool isCharacterKey(int key) {
    return key > 0 && key < Qt::Key_Escape && QChar::isPrint(static_cast<char32_t>(key));
}

/// The digit of a key of the row of digits above the letters (Qt::Key_0 to Qt::Key_9), by
/// the key's place on the keyboard, whatever it types; 0 for another key or a press without
/// the system's code of the key
int digitRowKey(const QKeyEvent* event) {
#if defined(Q_OS_WIN)
    // The virtual keys of the row are the codes of the digits
    const quint32 virtualKey = event->nativeVirtualKey();
    if (virtualKey >= '0' && virtualKey <= '9') {
        return Qt::Key_0 + static_cast<int>(virtualKey - '0');
    }
#elif defined(Q_OS_MACOS)
    // kVK_ANSI_0 to kVK_ANSI_9 of the Carbon key codes, in the order of the digits
    constexpr quint32 DIGIT_KEY_CODES[] = {0x1D, 0x12, 0x13, 0x14, 0x15,
                                           0x17, 0x16, 0x1A, 0x1C, 0x19};
    const quint32 keyCode = event->nativeVirtualKey();
    for (int digit = 0; digit < 10; ++digit) {
        if (DIGIT_KEY_CODES[digit] == keyCode) {
            return Qt::Key_0 + digit;
        }
    }
#else
    // The XKB key codes of X11 and Wayland: 10 to 18 for 1 to 9, 19 for 0
    constexpr quint32 FIRST_DIGIT_KEY = 10;
    constexpr quint32 ZERO_KEY = 19;
    const quint32 scanCode = event->nativeScanCode();
    if (scanCode >= FIRST_DIGIT_KEY && scanCode < ZERO_KEY) {
        return Qt::Key_1 + static_cast<int>(scanCode - FIRST_DIGIT_KEY);
    }
    if (scanCode == ZERO_KEY) {
        return Qt::Key_0;
    }
#endif
    return 0;
}

// The row of the group whose keys a command cannot have: a row may let one command have them
const FixedKeys* refusingRow(const FixedKeyGroup& group, QKeyCombination keys,
                             const std::string& commandId) {
    const auto row = std::ranges::find_if(group.rows, [&](const FixedKeys& fixed) {
        return fixed.covers(keys) && (fixed.allowedFor.empty() || fixed.allowedFor != commandId);
    });
    return row != group.rows.end() ? &*row : nullptr;
}

}  // namespace

// ============================================================================
// FixedKeys
// ============================================================================

bool FixedKeys::covers(QKeyCombination pressed) const {
    const QKeyCombination pressedKeys = withoutKeypad(pressed);
    if (anyKeyWith != Qt::NoModifier &&
        (pressedKeys.keyboardModifiers() & anyKeyWith) == anyKeyWith) {
        return true;
    }
    for (const QKeyCombination fixed : keys) {
        if (withoutKeypad(fixed) == pressedKeys) {
            return true;
        }
    }
    return false;
}

QString FixedKeys::keysText() const {
    if (!summary.isEmpty()) {
        return summary;
    }
    QStringList texts;
    for (const QKeyCombination fixed : keys) {
        // Enter of the keypad does what the main one does: the list names it once
        if (fixed.key() == Qt::Key_Enter &&
            keys.contains(QKeyCombination(fixed.keyboardModifiers(), Qt::Key_Return))) {
            continue;
        }
        const QString text = ShortcutRules::keysText(fixed);
        if (!texts.contains(text)) {
            texts.append(text);
        }
    }
    if (!anyKeyText.isEmpty()) {
        texts.append(anyKeyText);
    }
    return texts.join(QStringLiteral(", "));
}

QString FixedKeys::reasonFor(QKeyCombination pressed) const {
    const QKeyCombination pressedKeys = withoutKeypad(pressed);
    for (qsizetype index = 0; index < keys.size() && index < keyReasons.size(); ++index) {
        if (withoutKeypad(keys[index]) == pressedKeys) {
            return keyReasons[index];
        }
    }
    return reason.contains(QLatin1String("%1")) ? reason.arg(ShortcutRules::keysText(pressedKeys))
                                                : reason;
}

// ============================================================================
// ShortcutRules
// ============================================================================

ShortcutRules::ShortcutRules(ShortcutPlatform platform)
    : m_platform(platform)
{
}

QString ShortcutRules::keysText(QKeyCombination keys) {
#if !defined(Q_OS_MACOS)
    // Qt writes the Windows key and the Super key as Meta: they go by their own names, as
    // the rows of the system call them
    if (keys.keyboardModifiers().testFlag(Qt::MetaModifier)) {
#if defined(Q_OS_WIN)
        const QString metaKey = tr("Win");
#else
        const QString metaKey = tr("Super");
#endif
        const QKeyCombination rest =
            withModifiers(keys, keys.keyboardModifiers() & ~Qt::MetaModifier);
        return metaKey + QLatin1Char('+') + QKeySequence(rest).toString(QKeySequence::NativeText);
    }
#endif
    return QKeySequence(keys).toString(QKeySequence::NativeText);
}

QString ShortcutRules::shortcutText(const KeyboardShortcut& keys) {
    return keys.isEmpty() ? QString() : keysText(keys.toKeyCombination());
}

QString ShortcutRules::menuText(const QString& text, QKeyCombination keys) {
    if (QCoreApplication::testAttribute(Qt::AA_DontShowShortcutsInContextMenus)) {
        return text;
    }
    return text + u'\t' + keysText(keys);
}

QKeyCombination ShortcutRules::keysOf(const QKeyEvent* event) {
    int key = event->key();
    Qt::KeyboardModifiers modifiers =
        event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);

    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Meta:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_Hyper_L:
    case Qt::Key_Hyper_R:
    case Qt::Key_Mode_switch:
    case Qt::Key_unknown:
    case 0:
        return QKeyCombination(Qt::Key_unknown);
    case Qt::Key_Backtab:
        key = Qt::Key_Tab;
        modifiers |= Qt::ShiftModifier;
        break;
    default:
        break;
    }

    // Shift+1 comes as "!": a key of the row of digits is the digit with Shift, as the
    // shortcuts with Shift and a digit are written (Ctrl+Shift+8, not Ctrl+*) and as Qt
    // matches them too; any other key is the character, without Shift: Ctrl+_, not Ctrl+Shift+_
    if (modifiers.testFlag(Qt::ShiftModifier) && isCharacterKey(key) && key != Qt::Key_Space &&
        !QChar::isLetterOrNumber(static_cast<char32_t>(key))) {
        const int digit = digitRowKey(event);
        if (digit != 0) {
            key = digit;
        } else {
            modifiers &= ~Qt::ShiftModifier;
        }
    }
    return QKeyCombination(modifiers, static_cast<Qt::Key>(key));
}

std::vector<FixedKeyGroup> ShortcutRules::fixedGroups() const {
    std::vector<FixedKeyGroup> groups = textGroups();
    groups.push_back(systemGroup());
    return groups;
}

FixedKeys ShortcutRules::textKeysFor(bool mac, const QString& label,
                                     std::initializer_list<TextKeyAction> actions) {
    FixedKeys fixed{.label = label};
    for (const TextKey& textKey : editor::textKeys(mac)) {
        if (!textKey.extendSelection &&
            std::ranges::find(actions, textKey.action) != actions.end()) {
            fixed.keys.append(textKey.keys);
            fixed.keyReasons.append(textKeyReason(textKey.keys, textKey.action, false));
        }
    }
    return fixed;
}

FixedKeys ShortcutRules::selectingKeys(bool mac) {
    // Shift with every key of the text: two of them stand for all, as all would be too many
    // to read
    FixedKeys selecting{.label = tr("Selecting: Shift with the keys above")};
    for (const TextKey& textKey : editor::textKeys(mac)) {
        if (textKey.extendSelection) {
            selecting.keys.append(textKey.keys);
            selecting.keyReasons.append(textKeyReason(textKey.keys, textKey.action, true));
        }
    }
    const QKeyCombination byWord = keyWith((mac ? ALT : CTRL) | SHIFT, Qt::Key_Right);
    selecting.summary = keysText(keyWith(SHIFT, Qt::Key_Left)) + QStringLiteral(", ") +
                        keysText(byWord);
    return selecting;
}

FixedKeyGroup ShortcutRules::textGroup(bool mac) {
    using A = TextKeyAction;
    const auto keysFor = [mac](const QString& label, std::initializer_list<A> actions) {
        return textKeysFor(mac, label, actions);
    };

    // The text: the table of the editor, row by row; each key says what it does
    FixedKeyGroup text;
    text.title = tr("Fixed: in the text");
    const auto row = [&text](FixedKeys fixed) {
        if (!fixed.keys.isEmpty()) {
            text.rows.push_back(std::move(fixed));
        }
    };
    row(keysFor(tr("Character left / right"), {A::CharacterLeft, A::CharacterRight}));
    row(keysFor(tr("Word left / right"),
                {A::WordLeft, A::WordRight, A::WordStartBackward, A::WordEndForward}));
    row(keysFor(tr("Line up / down"), {A::LineUp, A::LineDown}));
    if (mac) {
        row(keysFor(tr("Start / end of the paragraph"),
                    {A::ParagraphUp, A::ParagraphEndForward, A::ParagraphStart, A::ParagraphEnd}));
    } else {
        row(keysFor(tr("Start of the paragraph / next paragraph"),
                    {A::ParagraphUp, A::ParagraphDown}));
    }
    row(keysFor(tr("Start / end of the line"), {A::LineStart, A::LineEnd}));
    row(keysFor(tr("Start / end of the text"), {A::DocumentStart, A::DocumentEnd}));
    row(keysFor(tr("Screen up / down"), {A::PageUp, A::PageDown}));
    row(keysFor(tr("Scrolling without the cursor"),
                {A::ScrollToStart, A::ScrollToEnd, A::ScrollPageUp, A::ScrollPageDown,
                 A::CenterCursor}));
    row(selectingKeys(mac));

    // Edit > Delete has Delete: in the text the key deletes the selection itself
    FixedKeys deleting = keysFor(tr("Delete the character before / after the cursor"),
                                 {A::DeleteBackward, A::DeleteForward});
    deleting.allowedFor = "edit.delete";
    row(std::move(deleting));
    row(keysFor(tr("Delete the word before / after the cursor"),
                {A::DeleteWordBackward, A::DeleteWordForward, A::DeleteToWordStart,
                 A::DeleteToWordEnd}));
    row(keysFor(tr("Delete to the start of the line"), {A::DeleteToLineStart}));
    row(keysFor(tr("Delete the diacritic"), {A::DeleteDiacritic}));
    row(keysFor(tr("Cut to the end of the paragraph / paste what was cut"),
                {A::KillToParagraphEnd, A::Yank}));
    row(keysFor(tr("Swap the characters around the cursor"), {A::Transpose}));
    row(keysFor(tr("Move the rows of a table, or the paragraphs, up / down"),
                {A::MoveUp, A::MoveDown}));
    row(keysFor(tr("New paragraph"), {A::NewParagraph}));
    row(keysFor(tr("New line in the paragraph"), {A::NewLine}));
    row(keysFor(tr("New paragraph after the cursor"), {A::OpenLine}));
    row(keysFor(tr("Tab character"), {A::Tab}));
    row(keysFor(tr("Undo (second shortcut)"), {A::Undo}));
    row(keysFor(tr("Redo (second shortcut)"), {A::Redo}));
    row(keysFor(tr("Cut, copy, paste (second shortcuts)"), {A::Cut, A::Copy, A::Paste}));
    if (!mac) {
        // The Menu key and Shift+F10 open it in every widget: the Menu key through Qt
        // (QContextMenuEvent), Shift+F10 through Windows and on Linux through WidgetKeys
        FixedKeys menu = keysFor(tr("Context menu"), {A::ContextMenu});
        const QKeyCombination menuKey = keyWith(NONE, Qt::Key_Menu);
        menu.keys.prepend(menuKey);
        menu.keyReasons.prepend(textKeyReason(menuKey, A::ContextMenu, false));
        row(std::move(menu));
    }
    return text;
}

std::vector<FixedKeyGroup> ShortcutRules::textGroups() const {
    const bool mac = m_platform == ShortcutPlatform::MacOS;
    std::vector<FixedKeyGroup> groups;
    groups.push_back(textGroup(mac));

    // The tabs of the books' texts: QTabWidget switches them with Ctrl+Tab (on macOS that
    // is Cmd+Tab, which the system takes)
    if (!mac) {
        FixedKeyGroup tabs;
        tabs.title = tr("Fixed: tabs");
        const QKeyCombination nextTab = keyWith(CTRL, Qt::Key_Tab);
        const QKeyCombination previousTab = keyWith(CTRL | SHIFT, Qt::Key_Tab);
        FixedKeys switching{.label = tr("Next / previous tab"), .keys = {nextTab, previousTab}};
        switching.keyReasons = {tr("%1 goes to the next tab.").arg(keysText(nextTab)),
                                tr("%1 goes back to the previous tab.").arg(keysText(previousTab))};
        tabs.rows.push_back(std::move(switching));
        groups.push_back(std::move(tabs));
    }

    // Esc closes what is open, wherever it is
    const QString escapeReason =
        tr("%1 closes the windows, the find bar and the frames of the annotations and notes.");

    // The find bar (FindReplaceBar): on macOS Option with a letter types a character, so the
    // options there are Option+Cmd with the letter
    const Qt::KeyboardModifiers toggle = mac ? (CTRL | ALT) : ALT;
    FixedKeyGroup find;
    find.title = tr("Fixed: the find bar");
    FixedKeys matches{.label = tr("Next / previous match")};
    for (const QKeyCombination enter : enterKeys(NONE)) {
        matches.keys.append(enter);
        matches.keyReasons.append(
            tr("In the find bar %1 goes to the next match.").arg(keysText(enter)));
    }
    for (const QKeyCombination enter : enterKeys(SHIFT)) {
        matches.keys.append(enter);
        matches.keyReasons.append(
            tr("In the find bar %1 goes to the previous match.").arg(keysText(enter)));
    }
    find.rows.push_back(std::move(matches));
    find.rows.push_back({.label = tr("Replace (in the replace field)"),
                         .keys = enterKeys(NONE),
                         .reason = tr("In the replace field %1 replaces the match.")});
    const QString turnsOn = tr("In the find bar %1 turns on “%2”.");
    // In the order of FindReplaceBar::optionKeys()
    const std::array<std::pair<QString, Qt::Key>, 4> options{
        {{tr("Match case"), Qt::Key_C},
         {tr("Whole words"), Qt::Key_W},
         {tr("Regular expression"), Qt::Key_R},
         //: The option of the find bar that finds a word in all its forms. In Polish:
         //: Wszystkie odmiany
         {tr("All forms"), Qt::Key_M}}};
    for (const auto& [label, key] : options) {
        const QKeyCombination optionKeys = keyWith(toggle, key);
        find.rows.push_back({.label = label,
                             .keys = {optionKeys},
                             .reason = turnsOn.arg(keysText(optionKeys), label)});
    }
    find.rows.push_back({.label = tr("Close the bar"),
                         .keys = {keyWith(NONE, Qt::Key_Escape)},
                         .reason = escapeReason});
    groups.push_back(std::move(find));

    // The frames an annotation and a note are written in (AnnotationFrame, NoteFrame)
    FixedKeyGroup frame;
    //: In Polish: Stałe: ramki uwag i przypisów
    frame.title = tr("Fixed: the annotation and note frames");
    // Insert > Page Break has Ctrl+Enter in the text, as in Word and LibreOffice: the frame
    // keeps it for its own text
    frame.rows.push_back({.label = tr("Keep the text"),
                          .keys = enterKeys(CTRL),
                          .reason = tr("In the annotation and note frames %1 keeps the text."),
                          .allowedFor = "insert.pageBreak"});
    frame.rows.push_back(
        {.label = tr("Discard"), .keys = {keyWith(NONE, Qt::Key_Escape)}, .reason = escapeReason});
    groups.push_back(std::move(frame));

    // The list of the Annotations panel takes its keys only while it has the keys
    FixedKeyGroup annotations;
    annotations.title = tr("Fixed: the Annotations panel");
    annotations.local = true;
    annotations.rows.push_back({.label = tr("Choose an annotation"),
                                .keys = {keyWith(NONE, Qt::Key_Up), keyWith(NONE, Qt::Key_Down),
                                         keyWith(NONE, Qt::Key_Home), keyWith(NONE, Qt::Key_End)}});
    QList<QKeyCombination> editKeys = enterKeys(NONE);
    editKeys.append(keyWith(NONE, Qt::Key_F2));
    annotations.rows.push_back({.label = tr("Edit"), .keys = editKeys});
    annotations.rows.push_back(
        {.label = tr("Done / resolved"), .keys = {keyWith(NONE, Qt::Key_Space)}});
    annotations.rows.push_back(
        {.label = tr("Delete the annotation"), .keys = {keyWith(NONE, Qt::Key_Delete)}});
    annotations.rows.push_back({.label = tr("The annotation's menu"),
                                .keys = {keyWith(NONE, Qt::Key_Menu), keyWith(SHIFT, Qt::Key_F10)}});
    annotations.rows.push_back(
        {.label = tr("Back to the text"), .keys = {keyWith(NONE, Qt::Key_Escape)}});
    groups.push_back(std::move(annotations));

    // The list of quick insert (editor/quick_insert_controller.h) takes its keys only while
    // it is open at the cursor; the text has them again when it closes
    FixedKeyGroup quickInsert;
    quickInsert.title = tr("Fixed: the quick insert list");
    quickInsert.local = true;
    quickInsert.rows.push_back(
        {.label = tr("Choose an item"),
         .keys = {keyWith(NONE, Qt::Key_Up), keyWith(NONE, Qt::Key_Down),
                  keyWith(NONE, Qt::Key_PageUp), keyWith(NONE, Qt::Key_PageDown)}});
    QList<QKeyCombination> insertKeys = enterKeys(NONE);
    insertKeys.append(keyWith(NONE, Qt::Key_Tab));
    quickInsert.rows.push_back({.label = tr("Insert the item"), .keys = insertKeys});
    quickInsert.rows.push_back(
        {.label = tr("Close the list"), .keys = {keyWith(NONE, Qt::Key_Escape)}});
    groups.push_back(std::move(quickInsert));

    // The selected image of the text (editor/book_editor.h) takes its keys only while it is
    // selected, and while it is cropped in the text: a command may have them too
    FixedKeyGroup image;
    //: In Polish: Stałe: obraz w tekście
    image.title = tr("Fixed: an image in the text");
    image.local = true;
    //: In Polish: Większy / mniejszy (zaznaczony obraz)
    image.rows.push_back(
        {.label = tr("Larger / smaller (the selected image)"),
         .keys = {keyWith(CTRL, Qt::Key_BracketRight), keyWith(CTRL, Qt::Key_BracketLeft)}});
    //: In Polish: Powrót do tekstu (zaznaczony obraz)
    image.rows.push_back({.label = tr("Back to the text (the selected image)"),
                          .keys = {keyWith(NONE, Qt::Key_Escape)}});
    //: In Polish: Przytnij (przycinanie w tekście)
    image.rows.push_back({.label = tr("Crop (cropping in the text)"), .keys = enterKeys(NONE)});
    //: In Polish: Zostaw bez zmian (przycinanie w tekście)
    image.rows.push_back({.label = tr("Leave as it was (cropping in the text)"),
                          .keys = {keyWith(NONE, Qt::Key_Escape)}});
    groups.push_back(std::move(image));

    // The lists of the Repetitions panel (panels/repetitions_panel.h) take their keys only
    // while they have the keys
    FixedKeyGroup repetitions;
    //: In Polish: Stałe: panel „Powtórzenia”
    repetitions.title = tr("Fixed: the Repetitions panel");
    repetitions.local = true;
    //: In Polish: Wybierz kartę albo słowo
    repetitions.rows.push_back({.label = tr("Choose a card or a word"),
                                .keys = {keyWith(NONE, Qt::Key_Up), keyWith(NONE, Qt::Key_Down),
                                         keyWith(NONE, Qt::Key_Home), keyWith(NONE, Qt::Key_End)}});
    //: In Polish: Przejdź do słów w tekście
    repetitions.rows.push_back(
        {.label = tr("Go to the words in the text"), .keys = enterKeys(NONE)});
    //: In Polish: Pomijaj słowo karty
    repetitions.rows.push_back(
        {.label = tr("Skip the word of the card"), .keys = {keyWith(NONE, Qt::Key_Delete)}});
    //: In Polish: Menu karty
    repetitions.rows.push_back({.label = tr("The card's menu"),
                                .keys = {keyWith(NONE, Qt::Key_Menu), keyWith(SHIFT, Qt::Key_F10)}});
    if (!mac) {
        //: In Polish: Przełącz karty „Blisko siebie” i „Najczęstsze”
        repetitions.rows.push_back(
            {.label = tr("Switch the pages Close Together and Most Frequent"),
             .keys = {keyWith(CTRL, Qt::Key_Tab), keyWith(CTRL | SHIFT, Qt::Key_Tab)}});
    }
    repetitions.rows.push_back(
        {.label = tr("Back to the text"), .keys = {keyWith(NONE, Qt::Key_Escape)}});
    groups.push_back(std::move(repetitions));

    // The tree of the Navigator takes its keys only while it has the keys: F2 elsewhere shows
    // the Navigator, and Ctrl+Shift+Enter elsewhere is Book > Add... for what is in front
    FixedKeyGroup navigator;
    navigator.title = tr("Fixed: the Navigator");
    navigator.local = true;
    QList<QKeyCombination> addKeys{keyWith(NONE, Qt::Key_Insert)};
    addKeys.append(enterKeys(CTRL | SHIFT));
    navigator.rows.push_back({.label = tr("Add... on the node"), .keys = addKeys});
    navigator.rows.push_back({.label = tr("Open the element"), .keys = enterKeys(NONE)});
    navigator.rows.push_back({.label = tr("Rename the node"), .keys = {keyWith(NONE, Qt::Key_F2)}});
    navigator.rows.push_back(
        {.label = tr("Delete the element"), .keys = {keyWith(NONE, Qt::Key_Delete)}});
    groups.push_back(std::move(navigator));

    FixedKeyGroup distractionFree;
    distractionFree.title = tr("Fixed: Distraction-Free");
    distractionFree.rows.push_back(
        {.label = tr("Exit"), .keys = {keyWith(NONE, Qt::Key_Escape)}, .reason = escapeReason});
    groups.push_back(std::move(distractionFree));

    // The access keys of the menus (Windows, Linux): Alt with the letter underlined in a
    // menu's name opens it, in every language. macOS has none: there Option with a letter
    // types a character
    if (!mac) {
        FixedKeyGroup menus;
        menus.title = tr("Fixed: the menus");
        FixedKeys accessKeys{.label = tr("Open a menu (underlined letter)"),
                             .keys = {},
                             .reason = tr(
                                 "%1 is kept for the menus: Alt with a letter opens the menu "
                                 "with that letter underlined in its name.")};
        for (int key = Qt::Key_A; key <= Qt::Key_Z; ++key) {
            accessKeys.keys.append(keyWith(ALT, static_cast<Qt::Key>(key)));
        }
        accessKeys.summary = keysText(keyWith(ALT, Qt::Key_A)) + QStringLiteral("…Z");
        menus.rows.push_back(std::move(accessKeys));
        groups.push_back(std::move(menus));
    }

    return groups;
}

FixedKeyGroup ShortcutRules::systemGroup() const {
    FixedKeyGroup system;
    system.system = true;
    const QString switchReason =
        tr("%1 switches the windows of the system: it does not reach the program.");

    // Tab and Shift+Tab work as in every program: fixed keys rather than the system's. In the
    // text Tab types a tab character (the keys of the text, textGroups())
    const QKeyCombination nextField = keyWith(NONE, Qt::Key_Tab);
    const QKeyCombination previousField = keyWith(SHIFT, Qt::Key_Tab);
    FixedKeys fields{.label = tr("Field by field"), .keys = {nextField, previousField}};
    fields.keyReasons = {
        fixedKeyReason(tr("%1 goes to the next field; in the text it types a tab character.")
                           .arg(keysText(nextField))),
        fixedKeyReason(tr("%1 goes back to the previous field.").arg(keysText(previousField)))};
    fields.brief = tr("a fixed key");

    switch (m_platform) {
    case ShortcutPlatform::Windows: {
        system.title = tr("Fixed: the Windows system");
        system.rows.push_back(
            {.label = tr("Close the window (also the Exit command)"),
             .keys = {keyWith(ALT, Qt::Key_F4)},
             .reason = tr("%1 closes the window in Windows, so only the Exit command can have it."),
             .allowedFor = "file.exit"});
        system.rows.push_back(
            {.label = tr("Switch windows"),
             .keys = {keyWith(ALT, Qt::Key_Tab), keyWith(ALT | SHIFT, Qt::Key_Tab),
                      keyWith(ALT, Qt::Key_Escape), keyWith(ALT | SHIFT, Qt::Key_Escape)},
             .reason = switchReason});
        system.rows.push_back({.label = tr("Window menu"),
                               .keys = {keyWith(ALT, Qt::Key_Space)},
                               .reason = tr("%1 opens the window menu of the system.")});
        // The Windows key alone opens it too: the list names it, a shortcut cannot be it
        FixedKeys start{.label = tr("Start menu"),
                        .keys = {keyWith(CTRL, Qt::Key_Escape)},
                        .reason = tr("%1 opens the Start menu.")};
        start.summary = tr("Win") + QStringLiteral(", ") + keysText(start.keys.first());
        system.rows.push_back(std::move(start));
        system.rows.push_back({.label = tr("Task Manager"),
                               .keys = {keyWith(CTRL | SHIFT, Qt::Key_Escape)},
                               .reason = tr("%1 opens the Task Manager.")});
        FixedKeys windowsKey{.label = tr("Windows key"),
                             .keys = {},
                             .anyKeyWith = META,
                             .anyKeyText = tr("Win+…"),
                             .reason = tr(
                                 "%1: the Windows key belongs to the system: the program will "
                                 "not get it.")};
        windowsKey.brief = tr("the Windows key");
        system.rows.push_back(std::move(windowsKey));
        FixedKeys altGr{.label = tr("Polish letters (AltGr)"),
                        .keys = {},
                        .anyKeyWith = CTRL | ALT,
                        .anyKeyText = tr("Ctrl+Alt+…"),
                        .reason = tr(
                            "In Windows Ctrl+Alt is the AltGr key, with which ą, ć, ę… are typed. "
                            "A shortcut with Ctrl+Alt would type a letter or not work. Choose a "
                            "shortcut without Ctrl+Alt.")};
        altGr.brief = tr("Ctrl+Alt is AltGr");
        system.rows.push_back(std::move(altGr));
        system.rows.push_back({.label = tr("Screenshot"),
                               .keys = {keyWith(NONE, Qt::Key_Print), keyWith(ALT, Qt::Key_Print)},
                               .reason = tr("%1 takes a screenshot in the system.")});
        system.rows.push_back(std::move(fields));
        break;
    }
    case ShortcutPlatform::Linux: {
        system.title = tr("Fixed: the Linux desktop");
        system.rows.push_back(
            {.label = tr("Close the window (also the Exit command)"),
             .keys = {keyWith(ALT, Qt::Key_F4)},
             .reason = tr(
                 "%1 closes the window on the Linux desktops, so only the Exit command can have "
                 "it."),
             .allowedFor = "file.exit"});
        system.rows.push_back(
            {.label = tr("Switch windows"),
             .keys = {keyWith(ALT, Qt::Key_Tab), keyWith(ALT | SHIFT, Qt::Key_Tab)},
             .reason = switchReason});
        system.rows.push_back({.label = tr("Window menu"),
                               .keys = {keyWith(ALT, Qt::Key_Space)},
                               .reason = tr("%1 opens the window menu of the desktop.")});
        FixedKeys superKey{.label = tr("Super key"),
                           .keys = {},
                           .anyKeyWith = META,
                           .anyKeyText = tr("Super+…"),
                           .reason = tr(
                               "%1: the Super key belongs to the desktop: the program will not "
                               "get it.")};
        superKey.brief = tr("the Super key");
        system.rows.push_back(std::move(superKey));
        FixedKeys desktopKeys{.label = tr("Desktop keys (Ctrl+Alt)"),
                              .keys = {},
                              .anyKeyWith = CTRL | ALT,
                              .anyKeyText = tr("Ctrl+Alt+…"),
                              .reason = tr(
                                  "The Linux desktops take keys with Ctrl+Alt for themselves (the "
                                  "terminal, the workspaces, the consoles), and in Windows "
                                  "Ctrl+Alt is the AltGr key, with which ą, ć, ę… are typed. "
                                  "Choose a shortcut without Ctrl+Alt.")};
        desktopKeys.brief = tr("Ctrl+Alt belongs to the desktop");
        system.rows.push_back(std::move(desktopKeys));
        system.rows.push_back({.label = tr("Screenshot"),
                               .keys = {keyWith(NONE, Qt::Key_Print), keyWith(ALT, Qt::Key_Print)},
                               .reason = tr("%1 takes a screenshot on the desktop.")});
        system.rows.push_back(std::move(fields));
        break;
    }
    case ShortcutPlatform::MacOS:
        system.title = tr("Fixed: the macOS system");
        system.rows = {
            {.label = tr("Quit (also the Exit command)"),
             .keys = {keyWith(CTRL, Qt::Key_Q)},
             .reason = tr("%1 quits programs in macOS, so only the Exit command can have it."),
             .allowedFor = "file.exit"},
            {.label = tr("Switch programs"),
             .keys = {keyWith(CTRL, Qt::Key_Tab), keyWith(CTRL | SHIFT, Qt::Key_Tab)},
             .reason = tr(
                 "%1 switches the programs of the system: it does not reach the program.")},
            {.label = tr("Hide Kalahari / the other programs"),
             .keys = {keyWith(CTRL, Qt::Key_H), keyWith(CTRL | ALT, Qt::Key_H)},
             .reason = tr("%1 hides programs in macOS.")},
            {.label = tr("Force Quit"),
             .keys = {keyWith(CTRL | ALT, Qt::Key_Escape)},
             .reason = tr("%1 opens Force Quit Applications.")},
            {.label = tr("Spotlight and input sources"),
             .keys = {keyWith(CTRL, Qt::Key_Space), keyWith(CTRL | ALT, Qt::Key_Space),
                      keyWith(META, Qt::Key_Space), keyWith(META | ALT, Qt::Key_Space)},
             .reason = tr("%1 opens Spotlight or switches the input source.")},
            {.label = tr("Mission Control and Spaces"),
             .keys = {keyWith(META, Qt::Key_Up), keyWith(META, Qt::Key_Down),
                      keyWith(META, Qt::Key_Left), keyWith(META, Qt::Key_Right)},
             .reason = tr("%1 belongs to Mission Control: it does not reach the program.")},
            {.label = tr("Keyboard navigation"),
             .keys = {keyWith(META, Qt::Key_F1), keyWith(META, Qt::Key_F2),
                      keyWith(META, Qt::Key_F3), keyWith(META, Qt::Key_F4),
                      keyWith(META, Qt::Key_F5), keyWith(META, Qt::Key_F6),
                      keyWith(META, Qt::Key_F7), keyWith(META, Qt::Key_F8)},
             .reason = tr("%1 moves the keys to the menu bar, the Dock or the windows of macOS.")},
            // Cmd+Shift+3 comes as Cmd+# from a press without the key's code (keysOf())
            {.label = tr("Screenshots"),
             .keys = {keyWith(CTRL | SHIFT, Qt::Key_3), keyWith(CTRL | SHIFT, Qt::Key_4),
                      keyWith(CTRL | SHIFT, Qt::Key_5), keyWith(CTRL, Qt::Key_NumberSign),
                      keyWith(CTRL, Qt::Key_Dollar), keyWith(CTRL, Qt::Key_Percent)},
             .reason = tr("%1 takes a screenshot in macOS.")},
            {.label = tr("Settings"),
             .keys = {keyWith(CTRL, Qt::Key_Comma)},
             .reason = tr(
                 "%1 opens the settings of programs in macOS, so only the Settings command can "
                 "have it."),
             .allowedFor = "edit.settings"},
        };
        system.rows.push_back(std::move(fields));
        break;
    }
    return system;
}

QString ShortcutRules::textKeyReason(QKeyCombination keys, TextKeyAction action, bool selecting) {
    const auto [moving, extending] = textKeyDoes(action);
    return tr("In the text %1 %2.")
        .arg(keysText(keys), selecting && !extending.isEmpty() ? extending : moving);
}

std::pair<QString, QString> ShortcutRules::textKeyDoes(TextKeyAction action) {
    switch (action) {
    case TextKeyAction::None:
        return {};
    case TextKeyAction::CharacterLeft:
    case TextKeyAction::CharacterRight:
        return {tr("moves the cursor by a character"), tr("extends the selection by a character")};
    case TextKeyAction::WordLeft:
    case TextKeyAction::WordRight:
        return {tr("moves the cursor by a word"), tr("extends the selection by a word")};
    case TextKeyAction::WordStartBackward:
        return {tr("moves the cursor to the start of the word"),
                tr("extends the selection to the start of the word")};
    case TextKeyAction::WordEndForward:
        return {tr("moves the cursor to the end of the word"),
                tr("extends the selection to the end of the word")};
    case TextKeyAction::LineUp:
    case TextKeyAction::LineDown:
        return {tr("moves the cursor by a line"), tr("extends the selection by a line")};
    case TextKeyAction::LineStart:
        return {tr("moves the cursor to the start of the line"),
                tr("extends the selection to the start of the line")};
    case TextKeyAction::LineEnd:
        return {tr("moves the cursor to the end of the line"),
                tr("extends the selection to the end of the line")};
    case TextKeyAction::ParagraphStart:
    case TextKeyAction::ParagraphUp:
        return {tr("moves the cursor to the start of the paragraph"),
                tr("extends the selection to the start of the paragraph")};
    case TextKeyAction::ParagraphDown:
        return {tr("moves the cursor to the next paragraph"),
                tr("extends the selection to the next paragraph")};
    case TextKeyAction::ParagraphEnd:
    case TextKeyAction::ParagraphEndForward:
        return {tr("moves the cursor to the end of the paragraph"),
                tr("extends the selection to the end of the paragraph")};
    case TextKeyAction::DocumentStart:
        return {tr("moves the cursor to the start of the text"),
                tr("extends the selection to the start of the text")};
    case TextKeyAction::DocumentEnd:
        return {tr("moves the cursor to the end of the text"),
                tr("extends the selection to the end of the text")};
    case TextKeyAction::PageUp:
    case TextKeyAction::PageDown:
        return {tr("scrolls the text by a screen"), tr("extends the selection by a screen")};
    case TextKeyAction::ScrollPageUp:
    case TextKeyAction::ScrollPageDown:
        return {tr("scrolls the text by a screen without moving the cursor"), {}};
    case TextKeyAction::ScrollToStart:
        return {tr("scrolls the text to the start without moving the cursor"), {}};
    case TextKeyAction::ScrollToEnd:
        return {tr("scrolls the text to the end without moving the cursor"), {}};
    case TextKeyAction::CenterCursor:
        return {tr("scrolls the text so that the cursor is in the middle"), {}};
    case TextKeyAction::DeleteBackward:
        return {tr("deletes the character before the cursor"), {}};
    case TextKeyAction::DeleteForward:
        return {tr("deletes the character after the cursor"), {}};
    case TextKeyAction::DeleteDiacritic:
        return {tr("deletes the diacritic of the letter before the cursor"), {}};
    case TextKeyAction::DeleteWordBackward:
        return {tr("deletes the word before the cursor"), {}};
    case TextKeyAction::DeleteWordForward:
        return {tr("deletes the word after the cursor"), {}};
    case TextKeyAction::DeleteToWordStart:
        return {tr("deletes the text to the start of the word"), {}};
    case TextKeyAction::DeleteToWordEnd:
        return {tr("deletes the text to the end of the word"), {}};
    case TextKeyAction::DeleteToLineStart:
        return {tr("deletes the text to the start of the line"), {}};
    case TextKeyAction::KillToParagraphEnd:
        return {tr("cuts the text to the end of the paragraph"), {}};
    case TextKeyAction::NewParagraph:
        return {tr("starts a new paragraph"), {}};
    case TextKeyAction::NewLine:
        return {tr("starts a new line in the paragraph"), {}};
    case TextKeyAction::OpenLine:
        return {tr("starts a new paragraph after the cursor"), {}};
    case TextKeyAction::Tab:
        return {tr("types a tab character"), {}};
    case TextKeyAction::Transpose:
        return {tr("swaps the characters around the cursor"), {}};
    case TextKeyAction::Yank:
        return {tr("pastes the text cut last"), {}};
    case TextKeyAction::MoveUp:
        return {tr("moves the rows of a table, or the selected paragraphs, one place up"), {}};
    case TextKeyAction::MoveDown:
        return {tr("moves the rows of a table, or the selected paragraphs, one place down"), {}};
    case TextKeyAction::Undo:
        return {tr("undoes (the second shortcut of Undo)"), {}};
    case TextKeyAction::Redo:
        return {tr("redoes (the second shortcut of Redo)"), {}};
    case TextKeyAction::Cut:
        return {tr("cuts (the second shortcut of Cut)"), {}};
    case TextKeyAction::Copy:
        return {tr("copies (the second shortcut of Copy)"), {}};
    case TextKeyAction::Paste:
        return {tr("pastes (the second shortcut of Paste)"), {}};
    case TextKeyAction::ContextMenu:
        return {tr("opens the context menu"), {}};
    }
    return {};
}

QString ShortcutRules::fixedKeyReason(const QString& does) {
    return does + QLatin1Char(' ') + tr("It is a fixed key: choose another shortcut.");
}

QString ShortcutRules::typingReason(QKeyCombination keys) const {
    if (!isCharacterKey(keyCodeOf(keys))) {
        return {};
    }
    const Qt::KeyboardModifiers modifiers = keys.keyboardModifiers();
    if (m_platform == ShortcutPlatform::MacOS) {
        // Option (Alt) with a key types a character too
        if (modifiers.testAnyFlags(CTRL | META)) {
            return {};
        }
        return tr("%1 types text. Add ⌘ or ⌃ to it, or choose one of the keys F1–F12.")
            .arg(keysText(keys));
    }
    if (modifiers.testAnyFlags(CTRL | ALT | META)) {
        return {};
    }
    return tr("%1 types text. Add Ctrl or Alt to it, or choose one of the keys F1–F12.")
        .arg(keysText(keys));
}

QString ShortcutRules::desktopWarning(QKeyCombination keys) const {
    const int key = keyCodeOf(keys);
    const Qt::KeyboardModifiers modifiers = keys.keyboardModifiers();
    const bool functionKey = key >= Qt::Key_F1 && key <= Qt::Key_F12;
    if (m_platform == ShortcutPlatform::Linux && functionKey) {
        // KDE switches its desktops with Ctrl+F1–F4, Xfce with Ctrl+F1–F12
        if (modifiers == CTRL && key <= Qt::Key_F4) {
            return tr("In KDE and Xfce %1 switches the desktops, so there it may not reach the "
                      "program.")
                .arg(keysText(keys));
        }
        if (modifiers == CTRL) {
            return tr("In Xfce %1 switches the desktops, so there it may not reach the program.")
                .arg(keysText(keys));
        }
        // Alt+F4 closes the window: the rows of the system say who may have it
        if (modifiers == ALT && key <= Qt::Key_F10 && key != Qt::Key_F4) {
            return tr("The Linux desktops use %1 for their menus and windows, so there it may not "
                      "reach the program.")
                .arg(keysText(keys));
        }
    }
    if (m_platform == ShortcutPlatform::MacOS && key == Qt::Key_F11 && modifiers == NONE) {
        return tr("%1 shows the desktop in macOS, so it may not reach the program.")
            .arg(keysText(keys));
    }
    return {};
}

KeyCheck ShortcutRules::check(QKeyCombination pressed, const std::string& commandId) const {
    const QKeyCombination keys = withoutKeypad(pressed);

    if (const QString typing = typingReason(keys); !typing.isEmpty()) {
        return {.result = KeyCheck::Result::Refused, .reason = typing, .brief = tr("types text")};
    }

    // What the keys do first: in the text, in the bars and frames, then in the system
    for (const FixedKeyGroup& group : fixedGroups()) {
        if (group.local) {
            continue;  // they work only in their list: a command may have them too
        }
        if (const FixedKeys* const row = refusingRow(group, keys, commandId); row != nullptr) {
            return refusal(group, *row, keys);
        }
    }

    if (const QString warning = desktopWarning(keys); !warning.isEmpty()) {
        return {.result = KeyCheck::Result::Warning, .reason = warning};
    }
    return {};
}

KeyCheck ShortcutRules::refusal(const FixedKeyGroup& group, const FixedKeys& row,
                                QKeyCombination keys) {
    if (group.system) {
        return {.result = KeyCheck::Result::Refused,
                .reason = row.reasonFor(keys),
                .brief = row.brief.isEmpty() ? tr("a key of the system") : row.brief};
    }
    return {.result = KeyCheck::Result::Refused,
            .reason = fixedKeyReason(row.reasonFor(keys)),
            .brief = tr("a fixed key")};
}

} // namespace kalahari::gui
