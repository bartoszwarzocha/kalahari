// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_reordering.cpp
/// @brief Changes of tables (the Table menu): moving and sorting rows, and moving paragraphs
///        up and down past a paragraph or a whole table

#include "kalahari/editor/table_editing.h"

#include "kalahari/editor/annotation.h"
#include "kalahari/editor/detail/table_editing_internal.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/text_tables.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <utility>
#include <vector>

namespace kalahari::editor {

using table_editing::appendParagraphs;
using table_editing::startsAt;

namespace {

/// Insert the paragraphs before the block, each a new one; the block keeps its text and
/// formats after them
void insertParagraphsBefore(QTextCursor& cursor, const QTextBlock& block,
                            const std::vector<CopiedParagraph>& paragraphs) {
    const QTextBlockFormat format = block.blockFormat();
    const QTextCharFormat charFormat = paragraphCharFormat(block);
    cursor.setPosition(block.position());
    for (const CopiedParagraph& paragraph : paragraphs) {
        cursor.setBlockFormat(paragraph.blockFormat);
        setParagraphCharFormat(cursor, paragraph.charFormat);
        for (const CopiedRun& run : paragraph.runs) {
            cursor.insertText(run.text, run.format);
        }
        cursor.insertBlock(format, charFormat);
    }
}

/// Remove the blocks with one paragraph break: the one after them, or before them when
/// that is a break at a table; between two such breaks only their text goes
void removeBlocks(QTextCursor& cursor, const QTextBlock& first, const QTextBlock& last) {
    const QTextDocument& document = *cursor.document();
    const int end = last.position() + last.length() - 1;
    if (last.next().isValid() && !isTableBreakAt(document, end)) {
        cursor.setPosition(first.position());
        cursor.setPosition(last.next().position(), QTextCursor::KeepAnchor);
    } else if (first.previous().isValid() && !isTableBreakAt(document, first.position() - 1)) {
        cursor.setPosition(first.position() - 1);
        cursor.setPosition(end, QTextCursor::KeepAnchor);
    } else {
        cursor.setPosition(first.position());
        cursor.setPosition(end, QTextCursor::KeepAnchor);
    }
    cursor.removeSelectedText();
}

/// A row of a table as reorderTableRows() copies it
struct CopiedRow {
    TableRowProperties properties;                       ///< The row's own
    std::vector<std::vector<CopiedParagraph>> cells;     ///< The paragraphs of each column
    std::vector<TableCellProperties> cellProperties;     ///< The properties of each column
    std::vector<int> spans;  ///< The columns the cell starting in each column spans; 0: none
};

/// A row of a table with its cells' paragraphs, their properties and spans
CopiedRow copiedRow(const QTextTable& table, int row)
{
    const auto columns = static_cast<std::size_t>(table.columns());
    CopiedRow copy{.properties = rowPropertiesOf(table, row),
                   .cells = std::vector<std::vector<CopiedParagraph>>(columns),
                   .cellProperties = std::vector<TableCellProperties>(columns),
                   .spans = std::vector<int>(columns, 0)};
    for (std::size_t column = 0; column < columns; ++column) {
        const QTextTableCell cell = table.cellAt(row, static_cast<int>(column));
        if (cell.column() == static_cast<int>(column)) {
            copy.cells[column] = cellParagraphs(cell);
            copy.cellProperties[column] = cellPropertiesOf(cell);
            copy.spans[column] = cell.columnSpan();
        }
    }
    return copy;
}

/// Give a row of a table a copied row: its cells' paragraphs, their properties and spans,
/// and the properties of the row
void pasteRow(QTextCursor& cursor, QTextTable& table, int row, const CopiedRow& copy)
{
    const int columns = table.columns();
    for (int column = 0; column < columns; ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (startsAt(cell, row, column) && cell.columnSpan() > 1) {
            table.splitCell(row, column, 1, 1);
        }
    }
    for (int column = 0; column < columns; ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        const auto index = static_cast<std::size_t>(column);
        setCellParagraphs(cursor, cell, copy.cells[index]);
        setCellProperties(cursor, cell, copy.cellProperties[index]);
    }
    setRowProperties(cursor, table, row, copy.properties);
    for (int column = 0; column < columns; ++column) {
        const int span = copy.spans[static_cast<std::size_t>(column)];
        if (span > 1) {
            table.mergeCells(row, column, 1, std::min(span, columns - column));
        }
    }
}

/// Move the @p count paragraphs from block @p first one place up or down, past the paragraph
/// or object next to them
/// @return The number of the block the first of them is in after
int moveParagraphsPastParagraph(QTextCursor& cursor, int first, int count, bool down)
{
    std::vector<int> order(static_cast<std::size_t>(count) + 1);
    if (down) {
        order[0] = count;
        std::iota(order.begin() + 1, order.end(), 0);
        reorderParagraphs(cursor, first, order);
        return first + 1;
    }
    std::iota(order.begin(), order.end() - 1, 1);
    order.back() = 0;
    reorderParagraphs(cursor, first - 1, order);
    return first - 1;
}

/// Put paragraphs after a table
/// @return The number of the block the first of them is in
int putParagraphsAfter(QTextCursor& cursor, const QTextTable& table,
                       const std::vector<CopiedParagraph>& paragraphs)
{
    const QTextBlock after = cursor.document()->findBlock(table.lastPosition() + 1);
    const int number = after.blockNumber();
    if (after.length() == 1 && !after.next().isValid()) {
        cursor.setPosition(after.position());
        insertParagraphs(cursor, paragraphs);  // the empty paragraph Qt keeps at the end
    } else {
        insertParagraphsBefore(cursor, after, paragraphs);
    }
    return number;
}

/// Put paragraphs before a table
/// @return The number of the block the first of them is in
int putParagraphsBefore(QTextCursor& cursor, const QTextTable& table,
                        const std::vector<CopiedParagraph>& paragraphs)
{
    const QTextBlock before = cursor.document()->findBlock(table.firstPosition() - 1);
    if (before.length() == 1 && before.blockNumber() == 0) {
        cursor.setPosition(before.position());
        insertParagraphs(cursor, paragraphs);  // the empty paragraph Qt keeps at the start
        return 0;
    }
    cursor.setPosition(before.position() + before.length() - 1);
    appendParagraphs(cursor, paragraphs);
    return before.blockNumber() + 1;
}

}  // anonymous namespace

// =============================================================================
// Moving and sorting rows
// =============================================================================

bool hasRowSpans(const QTextTable& table, int first, int last)
{
    for (int row = std::max(0, first); row <= std::min(last, table.rows() - 1); ++row) {
        for (int column = 0; column < table.columns(); ++column) {
            if (table.cellAt(row, column).rowSpan() > 1) {
                return true;
            }
        }
    }
    return false;
}

void reorderTableRows(QTextCursor& cursor, QTextTable& table, int first,
                      const std::vector<int>& order)
{
    std::vector<CopiedRow> rows;
    rows.reserve(order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        rows.push_back(copiedRow(table, first + static_cast<int>(i)));
    }
    for (std::size_t i = 0; i < order.size(); ++i) {
        const int source = order[i];
        const bool stays = std::cmp_equal(source, i);
        const bool known = source >= 0 && std::cmp_less(source, rows.size());
        if (!stays && known) {
            pasteRow(cursor, table, first + static_cast<int>(i),
                     rows[static_cast<std::size_t>(source)]);
        }
    }
}

void reorderParagraphs(QTextCursor& cursor, int first, const std::vector<int>& order)
{
    const QTextDocument& document = *cursor.document();
    std::vector<CopiedParagraph> paragraphs;
    paragraphs.reserve(order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        const QTextBlock block = document.findBlockByNumber(first + static_cast<int>(i));
        std::vector<CopiedParagraph> copy =
            copyParagraphs(document, block.position(), block.position() + block.length() - 1);
        paragraphs.push_back(copy.empty() ? CopiedParagraph{} : std::move(copy.front()));
    }
    std::vector<CopiedParagraph> ordered;
    ordered.reserve(order.size());
    for (const int source : order) {
        ordered.push_back(paragraphs[static_cast<std::size_t>(source)]);
    }
    const QTextBlock firstBlock = document.findBlockByNumber(first);
    const QTextBlock lastBlock =
        document.findBlockByNumber(first + static_cast<int>(order.size()) - 1);
    cursor.setPosition(firstBlock.position());
    cursor.setPosition(lastBlock.position() + lastBlock.length() - 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    insertParagraphs(cursor, ordered);
}

int moveParagraphs(QTextCursor& cursor, int first, int last, bool down)
{
    const QTextDocument& document = *cursor.document();
    const QTextBlock firstBlock = document.findBlockByNumber(first);
    const QTextBlock lastBlock = document.findBlockByNumber(last);
    const QTextBlock neighbour = down ? lastBlock.next() : firstBlock.previous();
    const bool placed = firstBlock.isValid() && lastBlock.isValid() && neighbour.isValid();
    if (!placed || tableOf(firstBlock) != nullptr || tableOf(lastBlock) != nullptr) {
        return -1;
    }
    const QTextTable* table = tableOf(neighbour);
    if (table == nullptr) {
        return moveParagraphsPastParagraph(cursor, first, last - first + 1, down);
    }

    // Past the whole table: they go, and come back on its other side
    const std::vector<CopiedParagraph> paragraphs = copyParagraphs(
        document, firstBlock.position(), lastBlock.position() + lastBlock.length() - 1);
    removeBlocks(cursor, firstBlock, lastBlock);
    return down ? putParagraphsAfter(cursor, *table, paragraphs)
                : putParagraphsBefore(cursor, *table, paragraphs);
}

}  // namespace kalahari::editor
