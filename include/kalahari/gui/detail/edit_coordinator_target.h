// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file edit_coordinator_target.h
/// @brief EditCoordinator::Target, what the commands work on; used only by the sources of
///        EditCoordinator

#ifndef KALAHARI_GUI_DETAIL_EDIT_COORDINATOR_TARGET_H
#define KALAHARI_GUI_DETAIL_EDIT_COORDINATOR_TARGET_H

#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/copy_target.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/edit_target.h"

#include <QAbstractItemView>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>

namespace kalahari::gui {

/// @brief What the commands work on for an element: one of these, or nothing
struct EditCoordinator::Target {
    QLineEdit* line = nullptr;              ///< A field of one line
    QTextEdit* text = nullptr;              ///< A field of many lines
    QPlainTextEdit* plainText = nullptr;    ///< A field of many lines of plain text
    QAbstractItemView* list = nullptr;      ///< A list: Copy, Paste and Select All
    CopyTarget* copy = nullptr;             ///< A view with text to copy: Copy and Select All
    editor::BookEditor* book = nullptr;     ///< The book's text: every command
    editor::BookEditor* history = nullptr;  ///< The text's undo history only: Undo and Redo
    EditTarget* own = nullptr;              ///< A view that does the commands it takes itself

    /// @brief Whether it is a field or the book's text, where the commands are theirs
    [[nodiscard]] bool isField() const {
        return line != nullptr || text != nullptr || plainText != nullptr || book != nullptr;
    }
    /// @brief Whether the view does @p edit itself
    [[nodiscard]] bool ownTakes(Edit edit) const { return own != nullptr && own->takesEdit(edit); }
    /// @brief Whether @p edit is the target's own, though now it does nothing: the view's own,
    ///        Undo and Redo of the text's undo history, Copy and Select All of a view with text
    ///        to copy
    [[nodiscard]] bool hasEdit(Edit edit) const {
        const bool undoRedo = edit == Edit::Undo || edit == Edit::Redo;
        const bool copies = edit == Edit::Copy || edit == Edit::SelectAll;
        return ownTakes(edit) || (history != nullptr && undoRedo) || (copy != nullptr && copies);
    }
    /// @brief Whether its field or the book's text only shows
    [[nodiscard]] bool isReadOnly() const {
        return (line != nullptr && line->isReadOnly()) || (text != nullptr && text->isReadOnly()) ||
               (plainText != nullptr && plainText->isReadOnly()) ||
               (book != nullptr && book->isReadOnly());
    }
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_DETAIL_EDIT_COORDINATOR_TARGET_H
