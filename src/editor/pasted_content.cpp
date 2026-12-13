// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file pasted_content.cpp
/// @brief Pasted content put into a document: Kalahari's own text (KML), the HTML of other
///        programs, tables, the text of a cell, plain text

#include "kalahari/editor/detail/pasted_content.h"
#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/core/logger.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QMimeData>

#include <functional>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Insert the fragments of a block at the cursor, each with its character format
/// @param objects With the objects (lines, breaks); without them, an object's paragraph is
///        empty
void insertFragments(QTextCursor& cursor, const QTextBlock& block, bool objects = true) {
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (objects || textObjectOf(fragment.charFormat()) == TextObject::None) {
            cursor.insertText(fragment.text(), fragment.charFormat());
        }
    }
}

/// @brief Insert the paragraphs of a cell of a table of another document at the start of the
///        cell the cursor is in, each with its formats: the first one in the cell's paragraph
/// @param document The document of the table of @p cell
void insertCellCopy(QTextCursor& cursor, const QTextDocument& document,
                    const QTextTableCell& cell) {
    const QTextBlock last = document.findBlock(cell.lastPosition());
    for (QTextBlock block = document.findBlock(cell.firstPosition()); block.isValid();
         block = block.next()) {
        if (block.position() == cell.firstPosition()) {
            cursor.setBlockFormat(block.blockFormat());
            cursor.setBlockCharFormat(paragraphCharFormat(block));
        } else {
            cursor.insertBlock(block.blockFormat(), block.charFormat());
        }
        insertFragments(cursor, block);
        if (block == last) {
            break;
        }
    }
}

/// @brief Insert a copy of a table of another document at the cursor, splitting its
///        paragraph as insertTable() does: its shape and properties, and the paragraphs of
///        its cells with their formats
/// @return The copy; the cursor ends at the start of the paragraph after it
QTextTable* insertTableCopy(QTextCursor& cursor, const QTextTable& source) {
    const TableShape shape = tableShapeOf(source);
    QTextTable* copy = insertTable(cursor, shape);
    for (int row = 0; row < shape.rows; ++row) {
        for (int column = 0; column < shape.columns; ++column) {
            const QTextTableCell cell = source.cellAt(row, column);
            if (cell.row() != row || cell.column() != column) {
                continue;  // a part of a merged cell: empty, as merging needs it
            }
            cursor.setPosition(copy->cellAt(row, column).firstPosition());
            insertCellCopy(cursor, *source.document(), cell);
        }
    }
    finishTableCells(*copy, shape);
    cursor.setPosition(copy->lastPosition() + 1);
    return copy;
}

/// @brief Starts a paragraph of the text of a cell with the formats of a paragraph
using StartParagraph = std::function<void(const QTextBlock&)>;

/// @brief Insert the text of a cell of a table as a cell of a table holds it, its paragraphs
///        separated by line breaks, after a tab when it is not the first of its row
/// @param startsRow The cell is the first of its row: it starts a paragraph (@p startParagraph)
void insertCellAsText(QTextCursor& cursor, const QTextTableCell& cell, bool startsRow,
                      const StartParagraph& startParagraph) {
    const QTextDocument& source = *cell.firstCursorPosition().document();
    const QTextBlock last = source.findBlock(cell.lastPosition());
    for (QTextBlock part = source.findBlock(cell.firstPosition()); part.isValid();
         part = part.next()) {
        const bool cellStart = part.position() == cell.firstPosition();
        if (cellStart && startsRow) {
            startParagraph(part);
        } else if (!cellStart) {
            cursor.insertText(QString(QChar(QChar::LineSeparator)));
        }
        if (cellStart && cell.column() > 0) {
            cursor.insertText(QStringLiteral("\t"));
        }
        insertFragments(cursor, part, false);
        if (part == last) {
            break;
        }
    }
}

/// @brief Insert a table as a cell of a table holds it: each row a paragraph, its cells
///        separated by tabs (insertCellAsText())
void insertTableAsCellText(QTextCursor& cursor, const QTextTable& table,
                           const StartParagraph& startParagraph) {
    for (int row = 0; row < table.rows(); ++row) {
        bool rowStarted = false;
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (cell.row() != row || cell.column() != column) {
                continue;  // a part of a merged cell
            }
            insertCellAsText(cursor, cell, !rowStarted, startParagraph);
            rowStarted = true;
        }
    }
}

/// @brief The text of a document as a cell of a table holds it: each row of a table a
///        paragraph, its cells separated by tabs and the paragraphs of a cell by line breaks,
///        and the paragraph of an object (a line, a break) empty
///
/// The empty paragraph Qt keeps before a table at the start of the document and after one
/// at its end stays out. @p target is empty.
void copyAsCellText(const QTextDocument& source, QTextDocument& target) {
    QTextCursor cursor(&target);
    bool first = true;
    const auto startParagraph = [&](const QTextBlock& block) {
        if (first) {
            cursor.setBlockFormat(block.blockFormat());
            cursor.setBlockCharFormat(paragraphCharFormat(block));
            first = false;
        } else {
            cursor.insertBlock(block.blockFormat(), paragraphCharFormat(block));
        }
    };

    for (QTextBlock block = source.begin(); block.isValid(); block = block.next()) {
        if (const QTextTable* table = tableOf(block)) {
            insertTableAsCellText(cursor, *table, startParagraph);
            block = source.findBlock(table->lastPosition());  // its last paragraph
            continue;
        }
        const bool aroundTable =
            block.length() == 1 &&
            ((block == source.firstBlock() && tableOf(block.next()) != nullptr) ||
             (block == source.lastBlock() && tableOf(block.previous()) != nullptr));
        if (!aroundTable) {
            startParagraph(block);
            insertFragments(cursor, block, false);
        }
    }
}

/// @brief Start a paragraph of a document being inserted, with @p format and the character
///        format of @p block: after a table in the paragraph the table split off, else in a
///        new one
void startInsertedParagraph(QTextCursor& cursor, const QTextBlock& block,
                            const QTextBlockFormat& format, bool afterTable) {
    if (afterTable) {
        cursor.setBlockFormat(format);  // the paragraph the table split off
        cursor.setBlockCharFormat(paragraphCharFormat(block));
    } else {
        cursor.insertBlock(format, paragraphCharFormat(block));
    }
}

/// @brief Remove the empty paragraph at @p position Qt keeps next to a table, where the
///        document can do without it
void removeEmptyBlock(QTextDocument& document, int position) {
    const QTextBlock block = document.findBlock(position);
    if (block.length() == 1 && canRemoveBlock(block)) {
        QTextCursor remover(&document);
        removeBlock(remover, block);
    }
}

/// @brief The first and the last table a document put in at the cursor brought (nullptr: none)
struct InsertedTables {
    QTextTable* first = nullptr;  ///< The first one
    QTextTable* last = nullptr;   ///< The last one
};

/// @brief Insert the paragraphs and tables of a document at the cursor (insertDocument()),
///        each paragraph after the first with its formats
/// @param targetFormat The format of the paragraph the document goes into, which the last
///        paragraph inserted keeps when the text after the insertion point joins it
/// @param atParagraphEnd The document goes in at the end of a paragraph
InsertedTables insertBlocks(QTextCursor& cursor, const QTextDocument& source,
                            const QTextBlockFormat& targetFormat, bool atParagraphEnd) {
    InsertedTables tables;
    bool afterTable = false;  // the cursor is at the start of the paragraph after a table
    for (QTextBlock block = source.firstBlock(); block.isValid(); block = block.next()) {
        if (const QTextTable* table = tableOf(block)) {
            tables.last = insertTableCopy(cursor, *table);
            if (tables.first == nullptr) {
                tables.first = tables.last;
            }
            afterTable = true;
            block = source.findBlock(table->lastPosition());  // its last paragraph
            continue;
        }
        if (block != source.firstBlock()) {
            // The last inserted paragraph also holds the text after the insertion point,
            // unless there is none
            const bool whole =
                block != source.lastBlock() || (atParagraphEnd && block.length() > 1);
            startInsertedParagraph(cursor, block, whole ? block.blockFormat() : targetFormat,
                                   afterTable);
        }
        afterTable = false;
        insertFragments(cursor, block);
    }
    return tables;
}

/// @brief Insert a document at the cursor, replacing its selection, as one edit block
///
/// Each fragment keeps its character format. Paragraphs inserted whole keep their block
/// format; the paragraph the document goes into keeps its own, also on the text after the
/// insertion point. A table goes in as a table, splitting the paragraph; at the start or end
/// of the document it leaves no empty paragraph next to it that it does not need, as Insert >
/// Table. The cursor ends after the inserted text.
void insertDocument(QTextCursor& cursor, const QTextDocument& source) {
    QTextDocument& document = *cursor.document();
    cursor.beginEditBlock();
    cursor.removeSelectedText();

    const QTextBlockFormat targetFormat = cursor.blockFormat();
    const bool atParagraphStart = cursor.atBlockStart();
    const bool atParagraphEnd = cursor.atBlockEnd();
    const int insertionStart = cursor.position();
    const QTextBlock firstBlock = source.firstBlock();
    const QTextBlock lastBlock = source.lastBlock();
    const InsertedTables tables = insertBlocks(cursor, source, targetFormat, atParagraphEnd);

    // The first inserted paragraph is whole when it starts a paragraph and more follow
    if (firstBlock != lastBlock && atParagraphStart && firstBlock.length() > 1) {
        QTextCursor first(&document);
        first.setPosition(insertionStart);
        first.setBlockFormat(firstBlock.blockFormat());
    }

    // An object that went into a paragraph gets a block of its own
    separateObjects(cursor, insertionStart, cursor.position());

    // The empty paragraph before a table the document starts with, and after one it ends
    // with, goes when the table does not need it
    if (tables.last != nullptr && lastBlock.length() == 1 &&
        tableOf(lastBlock.previous()) != nullptr) {
        removeEmptyBlock(document, tables.last->lastPosition() + 1);
    }
    if (tables.first != nullptr && firstBlock.length() == 1 &&
        tableOf(firstBlock.next()) != nullptr) {
        removeEmptyBlock(document, tables.first->firstPosition() - 1);
    }
    cursor.endEditBlock();
}

/// @brief Put a format under the text of a document: each character takes it, with its own
///        format on top, and so does each paragraph's own format
void putFormatUnder(QTextDocument& content, const QTextCharFormat& under) {
    struct Piece {
        int from = 0;
        int to = -1;  ///< -1: the paragraph's own format at @c from
        QTextCharFormat format;
    };
    std::vector<Piece> pieces;
    for (QTextBlock block = content.begin(); block.isValid(); block = block.next()) {
        QTextCharFormat paragraph = under;
        paragraph.merge(block.charFormat());
        pieces.push_back({.from = block.position(), .to = -1, .format = paragraph});
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            QTextCharFormat format = under;
            format.merge(fragment.charFormat());
            pieces.push_back({.from = fragment.position(),
                              .to = fragment.position() + fragment.length(),
                              .format = format});
        }
    }
    QTextCursor cursor(&content);
    for (const Piece& piece : pieces) {
        cursor.setPosition(piece.from);
        if (piece.to < 0) {
            cursor.setBlockCharFormat(piece.format);
        } else {
            cursor.setPosition(piece.to, QTextCursor::KeepAnchor);
            cursor.setCharFormat(piece.format);
        }
    }
}

/// @brief Insert text with annotations at the cursor, replacing its selection, as one edit
/// block
///
/// The annotations of the replaced selection stay on its place, and the text joins the
/// fragments of the place; its annotations the document already has come in as copies.
/// @param placeFormat The text takes the format of the place (insertionFormat()), with
///        @p typed on top and then its own format, as text of another program pasted in
///        PasteMode::Merge
/// @param typed A format given for the text typed next
void insertAnnotatedDocument(QTextCursor& cursor, QTextDocument& content,
                             bool placeFormat = false,
                             const QTextCharFormat& typed = QTextCharFormat()) {
    QTextDocument& document = *cursor.document();
    cursor.beginEditBlock();
    const AnnotationList fragments = removeForReplacement(cursor);
    if (placeFormat) {
        QTextCharFormat under = insertionFormat(cursor);
        setAnnotations(under, {});  // the text joins the place's fragments below
        under.merge(typed);
        putFormatUnder(content, under);
    }
    prepareForInsertion(content, document, fragments);
    giveListsNewIds(content, document);

    // The annotations on the start of the first paragraph go on the place of the text
    const AnnotationList startPlaces = annotationsOf(content.firstBlock().charFormat());
    const int place = cursor.position();
    insertDocument(cursor, content);
    anchorToPlace(document, place, startPlaces);
    cursor.endEditBlock();
}

/// @brief Insert KML at the cursor as insertAnnotatedDocument() does; in a cell of a table
///        only its text (copyAsCellText())
/// @return false when the KML has no paragraph the editor can read: nothing changed
bool insertKml(QTextCursor& cursor, const QString& kml, bool placeFormat = false,
               const QTextCharFormat& typed = QTextCharFormat()) {
    KmlDocumentModel model;
    if (kml.isEmpty() || !model.loadKml(kml) || model.paragraphCount() == 0) {
        return false;
    }
    QTextDocument content;
    content.setUndoRedoEnabled(false);
    QTextCursor contentCursor(&content);
    appendParagraphs(contentCursor, model);
    if (tableAt(*cursor.document(), cursor.selectionStart()) != nullptr) {
        // A cell holds only text: no table in a table, no line or break
        QTextDocument text;
        text.setUndoRedoEnabled(false);
        copyAsCellText(content, text);
        insertAnnotatedDocument(cursor, text, placeFormat, typed);
        return true;
    }
    insertAnnotatedDocument(cursor, content, placeFormat, typed);
    return true;
}

}  // namespace

namespace pasting {

QString pastedPlainText(const QString& text) {
    QString result;
    result.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        const char16_t code = ch.unicode();
        if (code == u'\r' && i + 1 < text.size() && text.at(i + 1) == u'\n') {
            continue;  // the \n that follows makes the break
        }
        if (code == u'\v' || code == QChar::LineSeparator) {
            result += QChar(QChar::LineSeparator);
        } else if (code == u'\n' || code == u'\r' || code == u'\f' ||
                   code == QChar::ParagraphSeparator) {
            result += u'\n';
        } else if (ch.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
            result += ch;
            result += text.at(++i);
        } else if ((code >= u' ' || code == u'\t') && !ch.isSurrogate() && code != u'\uFFFE' &&
                   code != u'\uFFFF') {
            result += ch;
        }
    }
    return result;
}

void insertMimeData(QTextCursor& cursor, const QMimeData& source, PasteMode mode,
                    const QTextCharFormat& typed) {
    if (source.hasFormat(QString::fromLatin1(MIME_KML))) {
        if (insertKml(cursor, QString::fromUtf8(source.data(QString::fromLatin1(MIME_KML))))) {
            return;
        }
        core::Logger::getInstance().warn("BookEditor: unreadable KML, inserting the text");
    }

    if (mode != PasteMode::Text && source.hasHtml() &&
        insertKml(cursor, ClipboardHandler::htmlToKml(source.html(), mode),
                  mode == PasteMode::Merge, typed)) {
        return;
    }

    const QString text = ClipboardHandler::withLineEndsOf(source.text(), source.html());
    cursor.beginEditBlock();  // the replaced selection and the text: one undo step
    insertKeepingAnnotations(cursor, pastedPlainText(text), typed);
    cursor.endEditBlock();
}

}  // namespace pasting

}  // namespace kalahari::editor
