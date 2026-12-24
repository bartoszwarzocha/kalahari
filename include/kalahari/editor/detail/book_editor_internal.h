// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_internal.h
/// @brief Helpers shared by the BookEditor source files (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H

#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_document_model.h>

#include <QAbstractUndoItem>
#include <QString>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <functional>
#include <utility>

namespace kalahari::editor {

/// @brief The layout of a document (nullptr: none, or not Kalahari's)
inline KalahariTextDocumentLayout* layoutOf(const QTextDocument* document) {
    return document != nullptr
               ? qobject_cast<KalahariTextDocumentLayout*>(document->documentLayout())
               : nullptr;
}

/// @brief Get paragraph length (excluding block separator)
/// @param doc QTextDocument pointer
/// @param index Block/paragraph index
/// @return Character count in paragraph (length - 1 to exclude block separator)
inline int paragraphLength(QTextDocument* doc, int index) {
    if (doc == nullptr) {
        return 0;
    }
    const QTextBlock block = doc->findBlockByNumber(index);
    return block.isValid() ? (block.length() - 1) : 0;
}

/// @brief Undo item that calls back when its step is undone or redone
class CallbackUndoItem final : public QAbstractUndoItem {
public:
    /// @brief An undo item that calls @p callback on Undo and on Redo
    explicit CallbackUndoItem(std::function<void()> callback)
        : m_callback(std::move(callback)) {}

    void undo() override { m_callback(); }
    void redo() override { m_callback(); }

private:
    std::function<void()> m_callback;
};

/// @brief An undo step of something a document keeps beside its text: undo gives back what it
///        was before the step, redo what it is after it
class StateUndoItem final : public QAbstractUndoItem {
public:
    /// @brief Undo calls @p before, redo calls @p after
    StateUndoItem(std::function<void()> before, std::function<void()> after)
        : m_before(std::move(before)), m_after(std::move(after)) {}

    void undo() override { m_before(); }
    void redo() override { m_after(); }

private:
    std::function<void()> m_before;
    std::function<void()> m_after;
};

/// @brief Fill a document from a parsed KML model, starting at the cursor's (empty) block
///
/// Each paragraph gets zero margins, its own alignment, if it has one (without one it is
/// shown with the alignment of its style), its style, its own formatting, its place in a
/// list, the annotations on its start as its own character format, and its text on a clean
/// base format with the run formats on top. The lists get ids the document's lists do not
/// have. An object (a horizontal line, a break) is a block with its character. A table is
/// built with its first paragraph, its paragraphs going into their cells; the paragraph
/// after it (an empty one when the table ends the KML) is the block Qt keeps after a table.
/// Shared by loading a chapter and pasting Kalahari content, so both read KML the same way.
void appendParagraphs(QTextCursor& cursor, const KmlDocumentModel& model);

/// @brief Fill an empty document with a text's KML as the editor reads it
///        (BookEditor::fromKml()), so that its paragraphs and positions are those of the
///        editor's document, with its tab guides; the reading is not undoable
/// @return False for unreadable KML: the document has the paragraphs read before the error
bool readKmlInto(QTextDocument& document, const QString& kml);

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H
