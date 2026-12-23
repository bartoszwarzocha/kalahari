// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_tables.cpp
/// @brief BookEditor: tables, the keys in them and at their edges

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_tables.h>

#include <QPainter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// How near an edge between columns the mouse takes it, in pixels of the widget
constexpr qreal COLUMN_EDGE_GRIP = 3.0;

/// The parts of a row on the pages: one, but for a row split between pages
std::vector<std::pair<qreal, qreal>> rowParts(const KalahariTextDocumentLayout::TableRow& row)
{
    return row.parts.empty() ? std::vector<std::pair<qreal, qreal>>{{row.top, row.top + row.height}}
                             : row.parts;
}

/// Whether a height of the document is in one of the rows of a table (in one of its parts on
/// the pages)
bool inTableRow(const KalahariTextDocumentLayout& layout, const QTextTable& table, qreal y)
{
    for (const KalahariTextDocumentLayout::TableRow& row : layout.tableRows(table)) {
        for (const auto& [top, bottom] : rowParts(row)) {
            if (y >= top && y <= bottom) {
                return true;
            }
        }
    }
    return false;
}

/// The column of a table under x, in the document; the first without a layout
int tableColumnAt(const KalahariTextDocumentLayout* layout, const QTextTable& table, qreal x)
{
    if (layout == nullptr) {
        return 0;
    }
    const std::vector<qreal> edges = layout->tableColumnEdges(table);
    const auto after = std::upper_bound(edges.begin() + 1, edges.end() - 1, x);
    return static_cast<int>(std::distance(edges.begin() + 1, after));
}

/// The paragraph of a cell the cursor goes to: its last going up, its first going down
int cellBlockNumber(const QTextDocument& document, const QTextTableCell& cell, bool up)
{
    return document.findBlock(up ? cell.lastPosition() : cell.firstPosition()).blockNumber();
}

/// Up or down from a paragraph of a cell: the cell above or below, in the cell's columns (the
/// one of @p column among them); out of the table, the paragraph before or after it
int blockNextToCell(const QTextDocument& document, const QTextTable& table,
                    const QTextBlock& block, bool up, int column)
{
    const QTextTableCell cell = table.cellAt(block.position());
    const int inCell = std::clamp(column, cell.column(), cell.column() + cell.columnSpan() - 1);
    if (const int row = up ? cell.row() - 1 : cell.row() + cell.rowSpan();
        row >= 0 && row < table.rows()) {
        return cellBlockNumber(document, table.cellAt(row, inCell), up);
    }
    return document.findBlock(up ? table.firstPosition() - 1 : table.lastPosition() + 1)
        .blockNumber();
}

}  // namespace

QTextBlockFormat BookEditor::tableCellFormat() const
{
    // The styles of tables, when the book has both (user's test of 16.11): the header rows
    // take that of a header (cellParagraphFormat()); without them Normal
    QTextBlockFormat format = paragraphBlockFormat();
    if (m_paragraphStyles.contains(QString::fromLatin1(TABLE_ROW_STYLE_ID)) &&
        m_paragraphStyles.contains(QString::fromLatin1(TABLE_HEADER_STYLE_ID))) {
        setParagraphStyle(format, QString::fromLatin1(TABLE_ROW_STYLE_ID));
    }
    return format;
}

bool BookEditor::isInTable() const
{
    if (!m_textBuffer) {
        return false;
    }
    const CursorPosition place = hasSelection() ? m_selection.normalized().start : m_cursorPosition;
    return tableOf(m_textBuffer->findBlockByNumber(place.paragraph)) != nullptr;
}

void BookEditor::insertTable(int columns, int rows, bool headerRow)
{
    insertTable(columns, rows, headerRow, NewTableOptions{});
}

void BookEditor::insertTable(int columns, int rows, bool headerRow, const NewTableOptions& options)
{
    if (refusesChange() || isInTable()) {
        return;
    }
    ensureDocument();

    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    TableShape shape;
    shape.columns = std::clamp(columns, 1, MAX_INSERTED_TABLE_COLUMNS);
    shape.rows = std::clamp(rows, 1, MAX_INSERTED_TABLE_ROWS);
    shape.headerRows = headerRow ? 1 : 0;
    shape.properties.spaceAbove = std::clamp(options.spaceAbove, 0.0, MAX_TABLE_SPACE);
    shape.properties.spaceBelow = std::clamp(options.spaceBelow, 0.0, MAX_TABLE_SPACE);

    // One undo step: the replaced selection, the table with its cells in the format of the
    // text, and the empty paragraphs it leaves next to it
    cursor.beginEditBlock();
    removeKeepingAnnotations(cursor);
    QTextTable* table = editor::insertTable(cursor, shape);
    QTextCursor cells(m_textBuffer.get());
    for (int row = 0; row < shape.rows; ++row) {
        for (int column = 0; column < shape.columns; ++column) {
            cells.setPosition(table->cellAt(row, column).firstPosition());
            cells.setBlockFormat(cellParagraphFormat(tableCellFormat(), row < shape.headerRows));
            cells.setBlockCharFormat(QTextCharFormat());
        }
    }
    const QTextBlock after = m_textBuffer->findBlock(table->lastPosition() + 1);
    if (after.length() == 1 && canRemoveBlock(after)) {
        removeBlock(cells, after);
    }
    const QTextBlock before = m_textBuffer->findBlock(table->firstPosition() - 1);
    if (before.length() == 1 && canRemoveBlock(before)) {
        removeBlock(cells, before);
    }
    cursor.endEditBlock();

    cursor.setPosition(table->cellAt(0, 0).firstPosition());
    finishEdit(cursor);
}

bool BookEditor::moveToCell(bool back)
{
    if (!m_textBuffer) {
        return false;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    QTextTable* table = tableOf(block);
    if (table == nullptr) {
        return false;
    }

    // The cells are in the order of the blocks: the next one starts after the cell's last
    // block, the one before ends before its first block
    const QTextTableCell cell = table->cellAt(block.position());
    QTextBlock target = back ? m_textBuffer->findBlock(cell.firstPosition()).previous()
                             : m_textBuffer->findBlock(cell.lastPosition()).next();
    if (tableOf(target) != table) {
        if (back || m_readOnly) {
            return true;  // the first cell has none before it; a read-only table stays
        }
        appendTableRow(*table);
        target = m_textBuffer->findBlock(cell.lastPosition()).next();
    } else if (back) {
        target = m_textBuffer->findBlock(table->cellAt(target.position()).firstPosition());
    }
    clearSelection();
    m_preferredCursorXValid = false;
    setCursorPosition({.paragraph = target.blockNumber(), .offset = 0});
    return true;
}

void BookEditor::appendTableRow(QTextTable& table)
{
    // One undo step: the row, and its cells' empty paragraphs in the format of the text
    QTextCursor cursor(m_textBuffer.get());
    cursor.beginEditBlock();
    table.appendRows(1);
    const int row = table.rows() - 1;
    for (int column = 0; column < table.columns(); ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (cell.row() == row && cell.column() == column) {
            cursor.setPosition(cell.firstPosition());
            cursor.setBlockFormat(tableCellFormat());
        }
    }
    cursor.endEditBlock();

    ensureCursorVisible();
    update();
    emit contentChanged();
}

std::optional<int> BookEditor::verticalNeighbourInTable(const QTextBlock& block, bool up,
                                                        qreal x) const
{
    const QTextDocument& document = *m_textBuffer;
    const QTextBlock neighbour = up ? block.previous() : block.next();
    const int breakPosition = up ? block.position() - 1 : block.position() + block.length() - 1;
    if (!neighbour.isValid() || !isTableBreakAt(document, breakPosition)) {
        return std::nullopt;  // the paragraphs follow each other, in a cell too
    }
    const auto* layout = layoutOf(&document);
    if (const QTextTable* table = tableOf(block)) {
        return blockNextToCell(document, *table, block, up, tableColumnAt(layout, *table, x));
    }
    // Into a table from the paragraph before or after it: its first or last row
    const QTextTable* table = tableOf(neighbour);
    if (table == nullptr) {
        return std::nullopt;
    }
    return cellBlockNumber(
        document, table->cellAt(up ? table->rows() - 1 : 0, tableColumnAt(layout, *table, x)), up);
}

bool BookEditor::deleteAtTableEdge(bool backward)
{
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const bool atBreak = backward ? m_cursorPosition.offset == 0
                                  : m_cursorPosition.offset >= block.length() - 1;
    const QTextBlock neighbour = backward ? block.previous() : block.next();
    const int breakPosition =
        backward ? block.position() - 1 : block.position() + block.length() - 1;
    if (!atBreak || !neighbour.isValid() || !isTableBreakAt(*m_textBuffer, breakPosition)) {
        return false;
    }
    if (tableOf(block) != nullptr) {
        return true;  // a cell keeps its text: cells do not join, nor a cell and a paragraph
    }

    // Next to a table: an empty paragraph goes (unless the table needs it, at the start or
    // end of the text or before another table), and the cursor goes into the table
    const bool removable = block.length() == 1 && canRemoveBlock(block);
    const int cellPosition =
        backward ? neighbour.position() + neighbour.length() - 1 : neighbour.position();
    QTextCursor cursor(m_textBuffer.get());
    if (removable) {
        const int removedNumber = block.blockNumber();
        removeBlock(cursor, block);
        cursor.setPosition(backward ? cellPosition : cellPosition - 1);
        finishEdit(cursor);
        emit paragraphRemoved(removedNumber);
    } else {
        setCursorPosition({.paragraph = neighbour.blockNumber(),
                           .offset = backward ? neighbour.length() - 1 : 0});
    }
    return true;
}

std::optional<BookEditor::ColumnEdge> BookEditor::columnEdgeAt(const QPointF& widgetPos) const
{
    if (!m_textBuffer || m_readOnly || !m_renderPipeline) {
        return std::nullopt;
    }
    const auto* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr) {
        return std::nullopt;
    }
    // The table under the point: in one of its rows
    const QPointF point = m_renderPipeline->widgetToDocument(widgetPos);
    const int position =
        layout->hitTest(QPointF(std::max(0.0, point.x()), std::max(0.0, point.y())), Qt::FuzzyHit);
    QTextTable* table = position >= 0 ? tableAt(*m_textBuffer, position) : nullptr;
    if (table == nullptr || table->columns() < 2) {
        return std::nullopt;
    }
    if (!inTableRow(*layout, *table, point.y())) {
        return std::nullopt;
    }

    // The inner edge nearest the point, near enough on the screen
    const std::vector<qreal> edges = layout->tableColumnEdges(*table);
    int nearest = -1;
    qreal distance = COLUMN_EDGE_GRIP + HALF_PIXEL;
    for (int column = 1; column + 1 < static_cast<int>(edges.size()); ++column) {
        const qreal x =
            m_renderPipeline->documentToWidget(QPointF(edges[static_cast<size_t>(column)], point.y())).x();
        if (std::abs(x - widgetPos.x()) < distance) {
            distance = std::abs(x - widgetPos.x());
            nearest = column;
        }
    }
    if (nearest < 0) {
        return std::nullopt;
    }
    return ColumnEdge{.tableStart = table->firstPosition(), .column = nearest};
}

QTextTable* BookEditor::columnDragTable() const
{
    if (!m_columnDrag || !m_textBuffer) {
        return nullptr;
    }
    QTextTable* table = tableAt(*m_textBuffer, m_columnDrag->tableStart);
    return table != nullptr && table->firstPosition() == m_columnDrag->tableStart ? table : nullptr;
}

void BookEditor::dragColumnEdge(const QPointF& widgetPos)
{
    const auto* layout = layoutOf(m_textBuffer.get());
    QTextTable* table = columnDragTable();
    if (!m_columnDrag || table == nullptr || layout == nullptr) {
        return;
    }
    // Between the edges next to it, the columns at least as wide as the narrowest
    const std::vector<qreal> edges = layout->tableColumnEdges(*table);
    const auto column = static_cast<size_t>(m_columnDrag->column);
    if (column + 1 >= edges.size()) {
        return;
    }
    const qreal narrowest = std::max<qreal>(1.0, MIN_COLUMN_WIDTH * layout->pixelsPerPoint());
    const qreal left = edges[column - 1] + narrowest;
    const qreal right = std::max(left, edges[column + 1] - narrowest);
    m_columnDragX = std::clamp(m_renderPipeline->widgetToDocument(widgetPos).x(), left, right);
    update();
}

void BookEditor::paintColumnGuide(QPainter& painter) const
{
    const auto* layout = layoutOf(m_textBuffer.get());
    QTextTable* table = columnDragTable();
    if (table == nullptr || layout == nullptr) {
        return;
    }
    // A dashed line in the color of the text, down the table's rows on each page
    const QPen pen(m_appearance.colors.textColor(m_appearance.colorMode), 1.0, Qt::DashLine);
    painter.save();
    painter.setPen(pen);
    for (const KalahariTextDocumentLayout::TableRow& row : layout->tableRows(*table)) {
        for (const auto& [top, bottom] : rowParts(row)) {
            const QPointF from = m_renderPipeline->documentToWidget(QPointF(m_columnDragX, top));
            const QPointF to = m_renderPipeline->documentToWidget(QPointF(m_columnDragX, bottom));
            const qreal x = std::round(from.x()) + 0.5;
            painter.drawLine(QPointF(x, from.y()), QPointF(x, to.y()));
        }
    }
    painter.restore();
}

QTextCursor BookEditor::selectionToReplace()
{
    // Selected cells lose their text first, the cursor going to the first of them
    if (clearSelectedCells(true)) {
        return createCursor(m_textBuffer.get(), m_cursorPosition);
    }
    const SelectionRange sel = m_selection.normalized();
    const int from = calculateAbsolutePosition(sel.start);
    const int to = calculateAbsolutePosition(sel.end);
    if (partsAtTables(*m_textBuffer, from, to).size() <= 1) {
        return createCursor(m_textBuffer.get(), sel.start, sel.end);
    }
    // The text of the cells goes first, the cells staying
    QTextCursor cursor(m_textBuffer.get());
    removeKeepingTables(cursor, from, to);
    return cursor;
}

}  // namespace kalahari::editor
