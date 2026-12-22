// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_filling.cpp
/// @brief A document filled from KML as the editor reads it: its paragraphs with their
///        formats, styles and lists, its objects and its tables

#include "kalahari/editor/detail/book_editor_internal.h"

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QString>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <cstddef>
#include <optional>

namespace kalahari::editor {

namespace {

/// @brief Fills a document from a KML model, paragraph after paragraph (appendParagraphs())
class ParagraphFilling {
public:
    ParagraphFilling(QTextCursor& cursor, const KmlDocumentModel& model)
        : m_cursor(&cursor), m_model(&model), m_listIdOffset(newListId(*cursor.document()) - 1) {
        m_zeroMargins.setTopMargin(0);
        m_zeroMargins.setBottomMargin(0);
    }

    void run() {
        for (size_t i = 0; i < m_model->paragraphCount(); ++i) {
            enterCellOf(i);
            startParagraph(blockFormatOf(i), paragraphFormatOf(i));
            writeContent(i);
        }
        if (m_table != nullptr) {
            leaveTable();  // the KML ends with the table: the empty paragraph after it
        }
    }

private:
    /// The format of a paragraph: zero margins, its own alignment, if it has one (without one
    /// it is shown with the alignment of its style), its style, its own formatting, its caption
    /// above it and its place in a list (with an id the document's lists do not have)
    [[nodiscard]] QTextBlockFormat blockFormatOf(size_t i) const {
        QTextBlockFormat format = m_zeroMargins;
        if (const Qt::Alignment alignment = m_model->paragraphAlignment(i); alignment) {
            format.setAlignment(alignment);
        }
        setParagraphStyle(format, m_model->paragraphStyle(i));
        mergeParagraphFormat(format, m_model->paragraphOwnFormat(i));
        setCaptionAbove(format, m_model->paragraphCaptionAbove(i));
        if (std::optional<ListItem> item = m_model->paragraphList(i)) {
            item->id += m_listIdOffset;
            setListItem(format, *item);
        }
        return format;
    }

    /// The character format of a paragraph: the annotations on its start, nothing of the
    /// previous paragraph's last run
    [[nodiscard]] QTextCharFormat paragraphFormatOf(size_t i) const {
        QTextCharFormat format;
        setAnnotations(format, m_model->paragraphStartAnnotations(i));
        return format;
    }

    /// The cursor where a paragraph goes: a paragraph of a table into its cell, the first one
    /// of a cell into its (empty) block, the next ones after it
    void enterCellOf(size_t i) {
        const std::optional<TableCellPlace> cell = m_model->paragraphCell(i);
        if ((m_table != nullptr) && (!cell || cell->table != m_tableIndex)) {
            leaveTable();
        }
        if (!cell) {
            m_lastCell.reset();
            return;
        }
        if (m_table == nullptr) {
            if (m_emptyBlock) {
                clearBlockFormats();
            }
            m_table = insertTable(*m_cursor, m_model->table(static_cast<size_t>(cell->table)));
            m_tableIndex = cell->table;
        }
        if ((m_table != nullptr) && m_lastCell != cell) {
            m_cursor->setPosition(m_table->cellAt(cell->row, cell->column).firstPosition());
            m_emptyBlock = true;
        }
        m_lastCell = cell;
    }

    /// The table filled is left: its cells span their rows and columns, and get their
    /// properties and those of their rows, once their paragraphs have their formats
    void leaveTable() {
        finishTableCells(*m_table, m_model->table(static_cast<size_t>(m_tableIndex)));
        m_cursor->setPosition(m_table->lastPosition() + 1);  // the block after it
        clearBlockFormats();
        m_table = nullptr;
        m_tableIndex = -1;
        m_lastCell.reset();
        m_emptyBlock = true;
    }

    void clearBlockFormats() {
        m_cursor->setBlockFormat(m_zeroMargins);
        m_cursor->setBlockCharFormat(QTextCharFormat());
    }

    /// A paragraph: in the cursor's block while it is a new one without text, else a new one
    void startParagraph(const QTextBlockFormat& format, const QTextCharFormat& charFormat) {
        if (m_emptyBlock) {
            m_cursor->setBlockFormat(format);
            m_cursor->setBlockCharFormat(charFormat);
            m_emptyBlock = false;
        } else {
            m_cursor->insertBlock(format, charFormat);
        }
    }

    /// The text of a paragraph with its formats, or its object (a horizontal line, a break):
    /// its character
    void writeContent(size_t i) {
        if (const TextObject object = m_model->paragraphObject(i); object != TextObject::None) {
            QTextCharFormat objectFormat = objectCharFormat(object);
            setSceneBreakAttributes(objectFormat, m_model->paragraphSceneAttributes(i));
            m_cursor->insertText(QString(QChar::ObjectReplacementCharacter), objectFormat);
            return;
        }
        // An EXPLICIT default char format, so the text does not take the format the cursor
        // still carries from the previous paragraph's last run (formatting bled into every
        // following paragraph on reload); the runs then format only their own ranges.
        const int blockStart = m_cursor->position();
        m_cursor->insertText(m_model->paragraphText(i), QTextCharFormat());
        for (const auto& run : m_model->paragraphFormats(i)) {
            m_cursor->setPosition(blockStart + static_cast<int>(run.start));
            m_cursor->setPosition(blockStart + static_cast<int>(run.end), QTextCursor::KeepAnchor);
            m_cursor->mergeCharFormat(run.format);
        }
        m_cursor->movePosition(QTextCursor::EndOfBlock);
    }

    QTextCursor* m_cursor;                     ///< Not null: the cursor outlives the filling
    const KmlDocumentModel* m_model;           ///< Not null: the model outlives the filling
    QTextBlockFormat m_zeroMargins;            ///< The format of a block without margins
    int m_listIdOffset;                        ///< Added to the ids of the model's lists
    QTextTable* m_table = nullptr;             ///< The table being filled
    int m_tableIndex = -1;                     ///< Its index in the model
    std::optional<TableCellPlace> m_lastCell;  ///< The cell of the previous paragraph
    bool m_emptyBlock = true;                  ///< The cursor's block is a new one, without text
};

}  // namespace

void appendParagraphs(QTextCursor& cursor, const KmlDocumentModel& model) {
    ParagraphFilling(cursor, model).run();
}

bool readKmlInto(QTextDocument& document, const QString& kml) {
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
