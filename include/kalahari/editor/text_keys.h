// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_keys.h
/// @brief The keys of the text: what each key does in the editor, on each system
///
/// One table serves the editor (BookEditor::keyPressEvent) and the list of keys the
/// shortcuts of the commands cannot take (Settings > Keyboard Shortcuts). Windows and
/// Linux have the keys of Windows word processors; macOS has the keys of its own text
/// fields. On macOS Qt reports Cmd as Ctrl, Option as Alt and Control as Meta.

#ifndef KALAHARI_EDITOR_TEXT_KEYS_H
#define KALAHARI_EDITOR_TEXT_KEYS_H

#include <QKeyCombination>
#include <Qt>

#include <vector>

namespace kalahari::editor {

/// @brief What a key does in the text
enum class TextKeyAction {
    None,                 ///< Nothing

    // The cursor (with Shift the selection goes with it)
    CharacterLeft,        ///< One character left
    CharacterRight,       ///< One character right
    WordLeft,             ///< To the start of the word (Windows, Linux: Ctrl+Left)
    WordRight,            ///< To the start of the next word (Windows, Linux: Ctrl+Right)
    WordStartBackward,    ///< To the start of the word, across paragraphs (macOS: Option+Left)
    WordEndForward,       ///< To the end of the word, across paragraphs (macOS: Option+Right)
    LineUp,               ///< One line up on the screen
    LineDown,             ///< One line down on the screen
    LineStart,            ///< To the start of the line on the screen
    LineEnd,              ///< To the end of the line on the screen
    ParagraphStart,       ///< To the start of the paragraph (macOS: Control+A)
    ParagraphEnd,         ///< To the end of the paragraph (macOS: Control+E)
    ParagraphUp,          ///< To the start of the paragraph; there already, of the one before
    ParagraphDown,        ///< To the start of the next paragraph; in the last, to its end
    ParagraphEndForward,  ///< To the end of the paragraph; there already, of the next one
    DocumentStart,        ///< To the start of the text
    DocumentEnd,          ///< To the end of the text
    PageUp,               ///< The cursor and the view one view height up
    PageDown,             ///< The cursor and the view one view height down

    // The view only: the cursor stays (macOS)
    ScrollPageUp,         ///< One view height up (Page Up)
    ScrollPageDown,       ///< One view height down (Page Down)
    ScrollToStart,        ///< To the start of the text (Home)
    ScrollToEnd,          ///< To the end of the text (End)
    CenterCursor,         ///< The cursor's line to the middle of the view (Control+L)

    // Deleting (a selection goes whole)
    DeleteBackward,       ///< The character before the cursor
    DeleteForward,        ///< The character after the cursor
    DeleteDiacritic,      ///< The last mark of the character before the cursor, or the
                          ///< character (macOS: Control+Backspace)
    DeleteWordBackward,   ///< To where WordLeft goes (Windows, Linux: Ctrl+Backspace)
    DeleteWordForward,    ///< To where WordRight goes (Windows, Linux: Ctrl+Delete)
    DeleteToWordStart,    ///< To where WordStartBackward goes (macOS: Option+Backspace)
    DeleteToWordEnd,      ///< To where WordEndForward goes (macOS: Option+Delete)
    DeleteToLineStart,    ///< To the start of the line on the screen (macOS: Cmd+Backspace)
    KillToParagraphEnd,   ///< To the end of the paragraph, kept for Yank (macOS: Control+K)

    // Typing
    NewParagraph,         ///< A paragraph break (Enter)
    NewLine,              ///< A line break in the paragraph (Shift+Enter)
    OpenLine,             ///< A paragraph break after the cursor (macOS: Control+O)
    Tab,                  ///< A tab character (Tab), as in word processors: in the text
                          ///< the key does not go to the next field
    Transpose,            ///< The characters around the cursor change places (Control+T)
    Yank,                 ///< The text the last Control+K took (macOS: Control+Y)
    // Moving the text
    MoveUp,               ///< The rows of the cursor's cells in a table, or the selected
                          ///< paragraphs, one place up (Alt+Shift+Up; macOS: Control+Shift+Up)
    MoveDown,             ///< One place down (Alt+Shift+Down; macOS: Control+Shift+Down)

    // The second keys of commands, and the context menu
    Undo,                 ///< Alt+Backspace (Windows, Linux)
    Redo,                 ///< Ctrl+Shift+Z; Alt+Shift+Backspace (Windows, Linux)
    Cut,                  ///< Shift+Delete (Windows, Linux)
    Copy,                 ///< Ctrl+Insert (Windows, Linux)
    Paste,                ///< Shift+Insert (Windows, Linux)
    ContextMenu,          ///< Shift+F10, as the menu key (Windows, Linux)
};

/// @brief One key of the text
struct TextKey {
    QKeyCombination keys;                        ///< The key and its modifiers
    TextKeyAction action = TextKeyAction::None;  ///< What it does
    bool extendSelection = false;                ///< The move selects (the key with Shift)
};

/// @brief The keys of the text on macOS, or on Windows and Linux
[[nodiscard]] const std::vector<TextKey>& textKeys(bool macOS);

/// @brief What a key press does in the text
///
/// The keypad and the group switch make no difference (macOS reports the arrows as keypad
/// keys); the other modifiers must be exactly those of the key.
/// @return The key of the text, or one with TextKeyAction::None
[[nodiscard]] TextKey textKeyFor(int key, Qt::KeyboardModifiers modifiers, bool macOS);

/// @brief Whether a key press with a character types it in the text
///
/// Ctrl gives a command (Cmd on macOS). On Windows and Linux Alt with a letter is the access
/// key of a menu item and types nothing, as in the fields of the system; AltGr types
/// (Windows reports it as Ctrl+Alt, Linux as the key of the character it gives, without
/// Alt), and so does the character Alt with the digits of the keypad composes, which comes
/// without a key. On macOS Option types: Option+A is "ą" on the Polish keyboard.
/// @param key The key (Qt::Key); 0 or Qt::Key_unknown for a character without one
/// @param modifiers The modifiers of the key press
/// @param macOS The keys of macOS
[[nodiscard]] bool typesText(int key, Qt::KeyboardModifiers modifiers, bool macOS);

/// @brief Whether the program runs on macOS (its keys of the text)
constexpr bool isMacOS() {
#ifdef Q_OS_MACOS
    return true;
#else
    return false;
#endif
}

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_TEXT_KEYS_H
