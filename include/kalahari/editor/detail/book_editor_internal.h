// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_internal.h
/// @brief Helpers shared by the BookEditor source files (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H

#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_tables.h>

#include <QAbstractUndoItem>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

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
    if (!doc) return 0;
    QTextBlock block = doc->findBlockByNumber(index);
    return block.isValid() ? (block.length() - 1) : 0;
}

/// @brief Undo item that calls back when its step is undone or redone
class CallbackUndoItem final : public QAbstractUndoItem {
public:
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
inline void appendParagraphs(QTextCursor& cursor, const KmlDocumentModel& model) {
    QTextBlockFormat zeroMarginFormat;
    zeroMarginFormat.setTopMargin(0);
    zeroMarginFormat.setBottomMargin(0);
    const int listIdOffset = newListId(*cursor.document()) - 1;

    QTextTable* table = nullptr;       // the table being filled
    int tableIndex = -1;               // its index in the model
    std::optional<TableCellPlace> lastCell;  // the cell of the previous paragraph
    bool emptyBlock = true;            // the cursor's block is a new one, without text
    const auto leaveTable = [&]() {
        // Its cells span their rows and columns, and get their properties and those of
        // their rows, once their paragraphs have their formats
        finishTableCells(*table, model.table(static_cast<size_t>(tableIndex)));
        cursor.setPosition(table->lastPosition() + 1);  // the block after it
        cursor.setBlockFormat(zeroMarginFormat);
        cursor.setBlockCharFormat(QTextCharFormat());
        table = nullptr;
        tableIndex = -1;
        lastCell.reset();
        emptyBlock = true;
    };

    for (size_t i = 0; i < model.paragraphCount(); ++i) {
        QTextBlockFormat blockFormat = zeroMarginFormat;
        if (const Qt::Alignment alignment = model.paragraphAlignment(i); alignment) {
            blockFormat.setAlignment(alignment);
        }
        setParagraphStyle(blockFormat, model.paragraphStyle(i));
        mergeParagraphFormat(blockFormat, model.paragraphOwnFormat(i));
        setCaptionAbove(blockFormat, model.paragraphCaptionAbove(i));
        if (std::optional<ListItem> item = model.paragraphList(i)) {
            item->id += listIdOffset;
            setListItem(blockFormat, *item);
        }
        QTextCharFormat paragraphFormat;  // nothing of the previous paragraph's last run
        setAnnotations(paragraphFormat, model.paragraphStartAnnotations(i));

        // A paragraph of a table goes into its cell: the first one of a cell into its
        // (empty) block, the next ones after it
        const std::optional<TableCellPlace> cell = model.paragraphCell(i);
        if (table && (!cell || cell->table != tableIndex)) {
            leaveTable();
        }
        if (cell && !table) {
            if (emptyBlock) {
                cursor.setBlockFormat(zeroMarginFormat);
                cursor.setBlockCharFormat(QTextCharFormat());
            }
            table = insertTable(cursor, model.table(static_cast<size_t>(cell->table)));
            tableIndex = cell->table;
        }
        if (cell && table && lastCell != cell) {
            cursor.setPosition(table->cellAt(cell->row, cell->column).firstPosition());
            emptyBlock = true;
        }
        lastCell = cell;

        if (emptyBlock) {
            cursor.setBlockFormat(blockFormat);
            cursor.setBlockCharFormat(paragraphFormat);
            emptyBlock = false;
        } else {
            cursor.insertBlock(blockFormat, paragraphFormat);
        }

        if (const TextObject object = model.paragraphObject(i); object != TextObject::None) {
            QTextCharFormat objectFormat = objectCharFormat(object);
            setSceneBreakAttributes(objectFormat, model.paragraphSceneAttributes(i));
            cursor.insertText(QString(QChar::ObjectReplacementCharacter), objectFormat);
            continue;
        }

        // An EXPLICIT default char format, so the text does not take the format the cursor
        // still carries from the previous paragraph's last run (formatting bled into every
        // following paragraph on reload); the runs then format only their own ranges.
        const int blockStart = cursor.position();
        cursor.insertText(model.paragraphText(i), QTextCharFormat());
        for (const auto& run : model.paragraphFormats(i)) {
            cursor.setPosition(blockStart + static_cast<int>(run.start));
            cursor.setPosition(blockStart + static_cast<int>(run.end), QTextCursor::KeepAnchor);
            cursor.mergeCharFormat(run.format);
        }
        cursor.movePosition(QTextCursor::EndOfBlock);
    }
    if (table) {
        leaveTable();  // the KML ends with the table: the empty paragraph after it
    }
}

/// @brief Fill an empty document with a text's KML as the editor reads it
///        (BookEditor::fromKml()), so that its paragraphs and positions are those of the
///        editor's document, with its tab guides; the reading is not undoable
/// @return False for unreadable KML: the document has the paragraphs read before the error
inline bool readKmlInto(QTextDocument& document, const QString& kml) {
    document.setUndoRedoEnabled(false);
    KmlDocumentModel model;
    const bool complete = model.loadKml(kml);
    setTabGuidesOf(document, model.tabGuides());
    QTextCursor cursor(&document);
    cursor.beginEditBlock();
    appendParagraphs(cursor, model);
    cursor.endEditBlock();
    return complete;
}

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_INTERNAL_H
