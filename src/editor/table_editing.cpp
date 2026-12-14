// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_editing.cpp
/// @brief Changes of tables (the Table menu): rows, columns, cells, widths and the header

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
#include <set>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace table_editing {

std::vector<QTextTableCell> startingCells(const QTextTable& table, int row) {
    std::vector<QTextTableCell> cells;
    for (int column = 0; column < table.columns(); ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (cell.row() == row && cell.column() == column) {
            cells.push_back(cell);
        }
    }
    return cells;
}

bool startsAt(const QTextTableCell& cell, int row, int column) {
    return cell.isValid() && cell.row() == row && cell.column() == column;
}

void appendParagraphs(QTextCursor& cursor, const std::vector<CopiedParagraph>& paragraphs) {
    for (const CopiedParagraph& paragraph : paragraphs) {
        cursor.insertBlock(paragraph.blockFormat, paragraph.charFormat);
        for (const CopiedRun& run : paragraph.runs) {
            cursor.insertText(run.text, run.format);
        }
    }
}

int removeTableFrame(QTextCursor& cursor, QTextTable& table) {
    QTextDocument& document = *cursor.document();
    const QTextBlock before = document.findBlock(table.firstPosition() - 1);
    const QTextBlock after = document.findBlock(table.lastPosition() + 1);
    const int beforeNumber = before.blockNumber();
    const int beforeLength = before.length();
    const int expectedBlocks = document.blockCount() - (after.blockNumber() - beforeNumber - 1);
    const QTextBlockFormat afterFormat = after.blockFormat();
    const QTextCharFormat afterCharFormat = paragraphCharFormat(after);

    table.removeRows(0, table.rows());

    if (document.blockCount() < expectedBlocks) {
        const QTextBlock joined = document.findBlockByNumber(beforeNumber);
        cursor.setPosition(joined.position() + beforeLength - 1);
        cursor.insertBlock(afterFormat, afterCharFormat);
    }
    return beforeNumber;
}

}  // namespace table_editing

using table_editing::appendParagraphs;
using table_editing::removeTableFrame;
using table_editing::startingCells;
using table_editing::startsAt;

namespace {

/// Widths in percent closer than this are the same edge
constexpr double WIDTH_EPSILON = 0.01;

/// Give a new cell an empty paragraph of the format (in a header row of its style:
/// cellParagraphFormat()), without the formatting of the cell it was copied from, and the
/// properties
void prepareNewCell(QTextCursor& cursor, const QTextTableCell& cell,
                    const QTextBlockFormat& paragraphFormat, bool headerRow,
                    const TableCellProperties& properties) {
    cursor.setPosition(cell.firstPosition());
    cursor.setBlockFormat(cellParagraphFormat(paragraphFormat, headerRow));
    setParagraphCharFormat(cursor, QTextCharFormat());
    setCellProperties(cursor, cell, properties);
}

/// The left edge of each column and the right one of the last, in percent
std::vector<double> edgesOf(const std::vector<double>& widths) {
    std::vector<double> edges(widths.size() + 1, 0.0);
    for (size_t i = 0; i < widths.size(); ++i) {
        edges[i + 1] = edges[i] + widths[i];
    }
    return edges;
}

}  // anonymous namespace

// =============================================================================
// Paragraphs copied with their formats
// =============================================================================

QString CopiedParagraph::text() const
{
    QString text;
    for (const CopiedRun& run : runs) {
        text += run.text;
    }
    return text;
}

std::vector<CopiedParagraph> copyParagraphs(const QTextDocument& document, int from, int to)
{
    std::vector<CopiedParagraph> paragraphs;
    for (QTextBlock block = document.findBlock(from); block.isValid() && block.position() <= to;
         block = block.next()) {
        CopiedParagraph paragraph;
        paragraph.blockFormat = block.blockFormat();
        paragraph.charFormat = paragraphCharFormat(block);
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            const int start = std::max(from, fragment.position());
            const int end = std::min(to, fragment.position() + fragment.length());
            if (start < end) {
                paragraph.runs.push_back(
                    {fragment.text().mid(start - fragment.position(), end - start),
                     fragment.charFormat()});
            }
        }
        paragraphs.push_back(std::move(paragraph));
    }
    return paragraphs;
}

void insertParagraphs(QTextCursor& cursor, const std::vector<CopiedParagraph>& paragraphs)
{
    bool first = true;
    for (const CopiedParagraph& paragraph : paragraphs) {
        if (first) {
            if (cursor.block().length() == 1) {
                cursor.setBlockFormat(paragraph.blockFormat);
                setParagraphCharFormat(cursor, paragraph.charFormat);
            }
            first = false;
        } else {
            cursor.insertBlock(paragraph.blockFormat, paragraph.charFormat);
        }
        for (const CopiedRun& run : paragraph.runs) {
            cursor.insertText(run.text, run.format);
        }
    }
}

std::vector<CopiedParagraph> cellParagraphs(const QTextTableCell& cell)
{
    if (!cell.isValid()) {
        return {};
    }
    const QTextCursor start = cell.firstCursorPosition();
    return copyParagraphs(*start.document(), cell.firstPosition(), cell.lastPosition());
}

QString cellText(const QTextTableCell& cell, QChar separator)
{
    QStringList paragraphs;
    for (const CopiedParagraph& paragraph : cellParagraphs(cell)) {
        paragraphs << paragraph.text();
    }
    return paragraphs.join(separator);
}

std::pair<int, int> cornersOf(const QTextTable& table, int firstRow, int firstColumn,
                              int lastRow, int lastColumn)
{
    return {table.cellAt(firstRow, firstColumn).firstPosition(),
            table.cellAt(lastRow, lastColumn).lastPosition()};
}

std::vector<QTextTableCell> startingCellsOf(const TableCellRange& range)
{
    std::vector<QTextTableCell> cells;
    if (!range.table) {
        return cells;
    }
    for (int row = range.firstRow; row <= range.lastRow; ++row) {
        for (int column = range.firstColumn; column <= range.lastColumn; ++column) {
            const QTextTableCell cell = range.table->cellAt(row, column);
            if (startsAt(cell, row, column)) {
                cells.push_back(cell);
            }
        }
    }
    return cells;
}

bool isCellEmpty(const QTextTableCell& cell)
{
    return cell.firstPosition() == cell.lastPosition();
}

void clearCell(QTextCursor& cursor, const QTextTableCell& cell, bool keepAnnotations)
{
    if (isCellEmpty(cell)) {
        return;
    }
    const QTextBlock first = cursor.document()->findBlock(cell.firstPosition());
    const QTextBlockFormat format = first.blockFormat();
    cursor.setPosition(cell.firstPosition());
    cursor.setPosition(cell.lastPosition(), QTextCursor::KeepAnchor);
    if (keepAnnotations) {
        removeKeepingAnnotations(cursor);
    } else {
        removeSelectionKeepingObjects(cursor);
    }
    cursor.setBlockFormat(format);
}

void setCellParagraphs(QTextCursor& cursor, const QTextTableCell& cell,
                       const std::vector<CopiedParagraph>& paragraphs)
{
    clearCell(cursor, cell);
    cursor.setPosition(cell.firstPosition());
    insertParagraphs(cursor, paragraphs);
}

// =============================================================================
// Columns and header
// =============================================================================

std::vector<double> columnWidthsOf(const QTextTable& table)
{
    const int columns = std::max(1, table.columns());
    const QList<QTextLength> constraints = table.format().columnWidthConstraints();
    std::vector<double> widths;
    if (constraints.size() == columns) {
        for (const QTextLength& length : constraints) {
            if (length.type() != QTextLength::PercentageLength || length.rawValue() <= 0) {
                widths.clear();
                break;
            }
            widths.push_back(length.rawValue());
        }
    }
    if (widths.empty()) {
        widths.assign(static_cast<size_t>(columns), 100.0 / columns);
    }
    const double total = std::accumulate(widths.begin(), widths.end(), 0.0);
    for (double& width : widths) {
        width = width * 100.0 / total;
    }
    return widths;
}

void setColumnWidths(QTextTable& table, const std::vector<double>& widths)
{
    if (widths.size() != static_cast<size_t>(table.columns()) || widths.empty()) {
        return;
    }
    const double total = std::accumulate(widths.begin(), widths.end(), 0.0);
    if (total <= 0) {
        return;
    }
    QList<QTextLength> constraints;
    double sum = 0;
    for (size_t i = 0; i < widths.size(); ++i) {
        double width = std::round(widths[i] * 10000.0 / total) / 100.0;
        if (i + 1 == widths.size()) {
            width = std::round((100.0 - sum) * 100.0) / 100.0;
        }
        sum += width;
        constraints.append(QTextLength(QTextLength::PercentageLength, std::max(0.01, width)));
    }
    QTextTableFormat format = table.format();
    format.setColumnWidthConstraints(constraints);
    table.setFormat(format);
}

void distributeColumns(QTextTable& table, int first, int last)
{
    first = std::clamp(first, 0, table.columns() - 1);
    last = std::clamp(last, first, table.columns() - 1);
    if (first == 0 && last == table.columns() - 1) {
        QTextTableFormat format = table.format();
        format.clearColumnWidthConstraints();
        table.setFormat(format);
        return;
    }
    std::vector<double> widths = columnWidthsOf(table);
    double together = 0;
    for (int column = first; column <= last; ++column) {
        together += widths[static_cast<size_t>(column)];
    }
    for (int column = first; column <= last; ++column) {
        widths[static_cast<size_t>(column)] = together / (last - first + 1);
    }
    setColumnWidths(table, widths);
}

void setHeaderRows(QTextTable& table, int rows)
{
    QTextTableFormat format = table.format();
    format.setHeaderRowCount(std::clamp(rows, 0, table.rows()));
    table.setFormat(format);
}

QTextBlockFormat cellParagraphFormat(const QTextBlockFormat& paragraphFormat, bool headerRow)
{
    QTextBlockFormat format = paragraphFormat;
    if (headerRow && paragraphStyleOf(format) == QLatin1String(TABLE_ROW_STYLE_ID)) {
        setParagraphStyle(format, QString::fromLatin1(TABLE_HEADER_STYLE_ID));
    }
    return format;
}

void restyleHeaderRows(QTextCursor& cursor, const QTextTable& table, int headerRowsBefore)
{
    const int headerRows = table.format().headerRowCount();
    const int first = std::clamp(std::min(headerRowsBefore, headerRows), 0, table.rows());
    const int last = std::clamp(std::max(headerRowsBefore, headerRows), 0, table.rows());
    for (int row = first; row < last; ++row) {
        const bool header = row < headerRows;
        const QString from =
            QString::fromLatin1(header ? TABLE_ROW_STYLE_ID : TABLE_HEADER_STYLE_ID);
        const QString to = QString::fromLatin1(header ? TABLE_HEADER_STYLE_ID : TABLE_ROW_STYLE_ID);
        for (const QTextTableCell& cell : startingCells(table, row)) {
            const QTextDocument& document = *cursor.document();
            for (QTextBlock block = document.findBlock(cell.firstPosition());
                 block.isValid() && block.position() <= cell.lastPosition();
                 block = block.next()) {
                if (paragraphStyleOf(block.blockFormat()) != from) {
                    continue;
                }
                QTextBlockFormat format = block.blockFormat();
                setParagraphStyle(format, to);
                cursor.setPosition(block.position());
                cursor.setBlockFormat(format);
            }
        }
    }
}

// =============================================================================
// Rows and columns
// =============================================================================

void insertTableRows(QTextCursor& cursor, QTextTable& table, int row, int count, bool below,
                     const QTextBlockFormat& paragraphFormat)
{
    if (count <= 0 || row < 0 || row >= table.rows()) {
        return;
    }
    // The new rows are of the row: its properties, its cells' ones and their spans in it
    const TableRowProperties rowProperties = rowPropertiesOf(table, row);
    std::vector<TableCellProperties> cellProperties(static_cast<size_t>(table.columns()));
    std::vector<int> spans(static_cast<size_t>(table.columns()), 1);
    for (int column = 0; column < table.columns(); ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        cellProperties[static_cast<size_t>(column)] = cellPropertiesOf(cell);
        if (cell.column() == column && cell.rowSpan() == 1) {
            spans[static_cast<size_t>(column)] = cell.columnSpan();
        }
    }
    const int headerRows = table.format().headerRowCount();
    const int at = below ? row + 1 : row;
    table.insertRows(at, count);

    for (int added = at; added < at + count; ++added) {
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(added, column);
            if (startsAt(cell, added, column)) {
                prepareNewCell(cursor, cell, paragraphFormat, row < headerRows,
                               cellProperties[static_cast<size_t>(column)]);
            }
        }
        for (int column = 0; column < table.columns(); ++column) {
            const int span = spans[static_cast<size_t>(column)];
            if (span <= 1 || column + span > table.columns()) {
                continue;
            }
            bool fresh = true;  // only new cells merge as the row's did
            for (int part = column; part < column + span; ++part) {
                const QTextTableCell cell = table.cellAt(added, part);
                fresh = fresh && cell.row() == added && cell.rowSpan() == 1 && cell.columnSpan() == 1;
            }
            if (fresh) {
                table.mergeCells(added, column, 1, span);
            }
        }
        setRowProperties(cursor, table, added, rowProperties);
    }
    if (row < headerRows) {
        setHeaderRows(table, headerRows + count);
    }
}

void insertTableColumns(QTextCursor& cursor, QTextTable& table, int column, int count,
                        bool right, const QTextBlockFormat& paragraphFormat)
{
    if (count <= 0 || column < 0 || column >= table.columns()) {
        return;
    }
    const bool hadWidths = !table.format().columnWidthConstraints().isEmpty();
    std::vector<double> widths = columnWidthsOf(table);
    std::vector<TableCellProperties> cellProperties(static_cast<size_t>(table.rows()));
    for (int row = 0; row < table.rows(); ++row) {
        cellProperties[static_cast<size_t>(row)] = cellPropertiesOf(table.cellAt(row, column));
    }
    const int at = right ? column + 1 : column;
    const double width = widths[static_cast<size_t>(column)];
    const int headerRows = table.format().headerRowCount();
    table.insertColumns(at, count);

    for (int row = 0; row < table.rows(); ++row) {
        bool added = false;
        for (int part = at; part < at + count; ++part) {
            const QTextTableCell cell = table.cellAt(row, part);
            if (startsAt(cell, row, part)) {
                prepareNewCell(cursor, cell, paragraphFormat, row < headerRows,
                               cellProperties[static_cast<size_t>(row)]);
                added = true;
            }
        }
        if (added) {
            setRowProperties(cursor, table, row, rowPropertiesOf(table, row));
        }
    }
    if (hadWidths) {
        widths.insert(widths.begin() + at, static_cast<size_t>(count), width);
        setColumnWidths(table, widths);
    } else {
        QTextTableFormat format = table.format();
        format.clearColumnWidthConstraints();
        table.setFormat(format);
    }
}

int removeTableRows(QTextCursor& cursor, QTextTable& table, int first, int count)
{
    first = std::clamp(first, 0, table.rows() - 1);
    count = std::clamp(count, 1, table.rows() - first);
    if (first == 0 && count == table.rows()) {
        return removeWholeTable(cursor, table);
    }
    const int headerRows = table.format().headerRowCount();
    const int removedHeader = std::max(0, std::min(headerRows, first + count) - first);
    table.removeRows(first, count);
    if (removedHeader > 0) {
        setHeaderRows(table, headerRows - removedHeader);
    }
    const int row = std::min(first, table.rows() - 1);
    return table.cellAt(row, 0).firstPosition();
}

int removeTableColumns(QTextCursor& cursor, QTextTable& table, int first, int count)
{
    first = std::clamp(first, 0, table.columns() - 1);
    count = std::clamp(count, 1, table.columns() - first);
    if (first == 0 && count == table.columns()) {
        return removeWholeTable(cursor, table);
    }
    const bool hadWidths = !table.format().columnWidthConstraints().isEmpty();
    std::vector<double> widths = columnWidthsOf(table);
    table.removeColumns(first, count);
    if (hadWidths) {
        widths.erase(widths.begin() + first, widths.begin() + first + count);
        setColumnWidths(table, widths);
    } else {
        QTextTableFormat format = table.format();
        format.clearColumnWidthConstraints();
        table.setFormat(format);
    }
    const int column = std::min(first, table.columns() - 1);
    return table.cellAt(0, column).firstPosition();
}

int removeWholeTable(QTextCursor& cursor, QTextTable& table)
{
    QTextDocument& document = *cursor.document();
    const QTextBlock before = document.findBlock(table.firstPosition() - 1);
    const QTextBlock after = document.findBlock(table.lastPosition() + 1);
    const bool emptyStart = before.blockNumber() == 0 && before.length() == 1;
    const bool emptyEnd = !after.next().isValid() && after.length() == 1;
    const int beforeNumber = removeTableFrame(cursor, table);

    // An empty paragraph Qt kept only for the table goes, unless the text would be empty
    if (emptyEnd) {
        const QTextBlock last = document.lastBlock();
        if (last.blockNumber() > beforeNumber && last.length() == 1 && canRemoveBlock(last)) {
            removeBlock(cursor, last);
        }
    }
    const QTextBlock start = document.findBlockByNumber(beforeNumber);
    if (emptyStart && start.length() == 1 && start.next().isValid() && canRemoveBlock(start)) {
        removeBlock(cursor, start);
        return document.findBlockByNumber(beforeNumber).position();
    }
    const QTextBlock next = document.findBlockByNumber(beforeNumber + 1);
    return next.isValid() ? next.position() : start.position();
}

// =============================================================================
// Merging and splitting
// =============================================================================

void mergeTableCells(QTextCursor& cursor, const TableCellRange& range)
{
    QTextTable* table = range.table;
    if (!table || (range.rows() <= 1 && range.columns() <= 1)) {
        return;
    }
    const QTextTableCell target = table->cellAt(range.firstRow, range.firstColumn);
    std::vector<CopiedParagraph> moved;
    for (int row = range.firstRow; row <= range.lastRow; ++row) {
        for (int column = range.firstColumn; column <= range.lastColumn; ++column) {
            const QTextTableCell cell = table->cellAt(row, column);
            if (!startsAt(cell, row, column) || cell == target || isCellEmpty(cell)) {
                continue;
            }
            const std::vector<CopiedParagraph> paragraphs = cellParagraphs(cell);
            moved.insert(moved.end(), paragraphs.begin(), paragraphs.end());
            clearCell(cursor, cell);
        }
    }
    if (!moved.empty()) {
        if (isCellEmpty(target)) {
            setCellParagraphs(cursor, target, moved);
        } else {
            cursor.setPosition(target.lastPosition());
            appendParagraphs(cursor, moved);
        }
    }
    table->mergeCells(range.firstRow, range.firstColumn, range.rows(), range.columns());
}

void splitTableCell(QTextCursor& cursor, QTextTable& table, int row, int column, int rows,
                    int columns, bool distribute, const QTextBlockFormat& paragraphFormat)
{
    rows = std::clamp(rows, 1, MAX_SPLIT_CELLS);
    columns = std::clamp(columns, 1, MAX_SPLIT_CELLS);
    const QTextTableCell cell = table.cellAt(row, column);
    if (!cell.isValid()) {
        return;
    }
    const int top = cell.row();
    const int left = cell.column();
    int spannedRows = cell.rowSpan();
    int spannedColumns = cell.columnSpan();
    if (rows == spannedRows && columns == spannedColumns && rows * columns == 1) {
        return;
    }
    const std::vector<CopiedParagraph> paragraphs =
        distribute ? cellParagraphs(cell) : std::vector<CopiedParagraph>{};
    const TableCellProperties properties = cellPropertiesOf(cell);
    const int headerRows = table.format().headerRowCount();
    const bool hadWidths = !table.format().columnWidthConstraints().isEmpty();
    std::vector<double> widths = columnWidthsOf(table);

    // 1. A merged cell into the cells of its rows and columns
    if (spannedRows > 1 || spannedColumns > 1) {
        table.splitCell(top, left, 1, 1);
    }

    // 2. The new columns' edges: a column a new edge goes through splits in two, and the
    //    cells of the other rows span both parts
    std::vector<double> edges = edgesOf(widths);
    const double cellLeft = edges[static_cast<size_t>(left)];
    const double cellRight = edges[static_cast<size_t>(left) + static_cast<size_t>(spannedColumns)];
    std::vector<double> targetEdges;  // a merged cell split back: its columns' edges
    for (int part = 0; part <= columns; ++part) {
        targetEdges.push_back(columns == spannedColumns
                                  ? edges[static_cast<size_t>(left) + static_cast<size_t>(part)]
                                  : cellLeft + (cellRight - cellLeft) * part / columns);
    }
    for (int part = 1; part < columns; ++part) {
        const double x = targetEdges[static_cast<size_t>(part)];
        edges = edgesOf(widths);
        int split = -1;
        for (int grid = left; grid < left + spannedColumns; ++grid) {
            if (edges[static_cast<size_t>(grid)] + WIDTH_EPSILON < x &&
                x < edges[static_cast<size_t>(grid) + 1] - WIDTH_EPSILON) {
                split = grid;
                break;
            }
        }
        if (split < 0) {
            continue;  // an edge the cell has already
        }
        table.insertColumns(split + 1, 1);
        const double splitLeft = edges[static_cast<size_t>(split)];
        const double splitRight = edges[static_cast<size_t>(split) + 1];
        widths[static_cast<size_t>(split)] = x - splitLeft;
        widths.insert(widths.begin() + split + 1, splitRight - x);
        ++spannedColumns;
        std::set<int> merged;  // the cells by their first position
        for (int other = 0; other < table.rows(); ++other) {
            if (other >= top && other < top + spannedRows) {
                continue;
            }
            const QTextTableCell before = table.cellAt(other, split);
            const QTextTableCell added = table.cellAt(other, split + 1);
            if (before == added || !startsAt(added, other, split + 1) ||
                merged.count(before.firstPosition()) > 0) {
                continue;  // spanning the place, Qt made it wider
            }
            merged.insert(before.firstPosition());
            table.mergeCells(before.row(), before.column(), before.rowSpan(),
                             before.columnSpan() + 1);
        }
    }

    // 3. The new rows: below the cell's ones, the cells of the other columns spanning them
    const int addedRows = std::max(0, rows - spannedRows);
    if (addedRows > 0) {
        const TableRowProperties rowProperties = rowPropertiesOf(table, top + spannedRows - 1);
        const int at = top + spannedRows;
        table.insertRows(at, addedRows);
        std::set<int> merged;
        for (int other = 0; other < table.columns(); ++other) {
            if (other >= left && other < left + spannedColumns) {
                continue;
            }
            const QTextTableCell above = table.cellAt(at - 1, other);
            const QTextTableCell added = table.cellAt(at, other);
            if (above == added || !startsAt(added, at, other) ||
                merged.count(above.firstPosition()) > 0) {
                continue;
            }
            merged.insert(above.firstPosition());
            table.mergeCells(above.row(), above.column(), above.rowSpan() + addedRows,
                             above.columnSpan());
        }
        for (int added = at; added < at + addedRows; ++added) {
            setRowProperties(cursor, table, added, rowProperties);
        }
        spannedRows += addedRows;
        if (top + spannedRows - addedRows - 1 < headerRows) {
            setHeaderRows(table, headerRows + addedRows);
        }
    }

    // 4. The new cells: groups of the cells of the grid between the new edges
    std::vector<int> rowStarts;  // the first grid row of each new row, then the end
    for (int part = 0, start = top; part <= rows; ++part) {
        rowStarts.push_back(start);
        if (part < rows) {
            start += spannedRows / rows + (part < spannedRows % rows ? 1 : 0);
        }
    }
    edges = edgesOf(widths);
    std::vector<int> columnStarts;
    for (const double x : targetEdges) {
        int grid = left;
        while (grid < left + spannedColumns &&
               edges[static_cast<size_t>(grid)] < x - WIDTH_EPSILON) {
            ++grid;
        }
        columnStarts.push_back(grid);
    }
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j) {
            const int firstRow = rowStarts[static_cast<size_t>(i)];
            const int firstColumn = columnStarts[static_cast<size_t>(j)];
            const int height = rowStarts[static_cast<size_t>(i) + 1] - firstRow;
            const int width = columnStarts[static_cast<size_t>(j) + 1] - firstColumn;
            if (height > 1 || width > 1) {
                table.mergeCells(firstRow, firstColumn, height, width);
            }
        }
    }
    std::vector<QTextTableCell> cells;  // the new cells row by row
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j) {
            cells.push_back(table.cellAt(rowStarts[static_cast<size_t>(i)],
                                         columnStarts[static_cast<size_t>(j)]));
        }
    }
    for (size_t i = 1; i < cells.size(); ++i) {
        if (isCellEmpty(cells[i])) {
            prepareNewCell(cursor, cells[i], paragraphFormat,
                           cells[i].row() < table.format().headerRowCount(), properties);
        }
    }

    // 5. The widths, and the paragraphs into the new cells in turn
    if (hadWidths || widths.size() != static_cast<size_t>(table.columns()) ||
        std::adjacent_find(widths.begin(), widths.end(), [](double a, double b) {
            return std::abs(a - b) > WIDTH_EPSILON;
        }) != widths.end()) {
        setColumnWidths(table, widths);
    }
    if (distribute && paragraphs.size() > 1) {
        clearCell(cursor, cells.front());
        for (size_t i = 0; i < cells.size(); ++i) {
            if (i >= paragraphs.size()) {
                break;
            }
            const bool last = i + 1 == cells.size();
            const std::vector<CopiedParagraph> part =
                last ? std::vector<CopiedParagraph>(paragraphs.begin() + static_cast<long>(i), paragraphs.end())
                     : std::vector<CopiedParagraph>{paragraphs[i]};
            setCellParagraphs(cursor, cells[i], part);
        }
    }
}

}  // namespace kalahari::editor
