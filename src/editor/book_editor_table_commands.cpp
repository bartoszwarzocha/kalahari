// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_table_commands.cpp
/// @brief BookEditor: the Table menu – rows, columns, cells, the header, moving, turning text
///        into a table and back, and the properties of a table

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numeric>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Shares of the width of a table, in percent, that differ less are the same
constexpr double WIDTH_SHARE_EPSILON = 0.05;

/// @brief The order of the rows of a range and the row next to it after they change places:
///        down, the next row goes above them; up, the row before goes below them
std::vector<int> swappedRowOrder(int count, bool down)
{
    std::vector<int> order(static_cast<size_t>(count) + 1);
    std::iota(order.begin(), order.end(), 0);
    if (down) {
        std::ranges::rotate(order, order.end() - 1);
    } else {
        std::ranges::rotate(order, order.begin() + 1);
    }
    return order;
}

/// @brief What new properties of a table change
struct TableChanges {
    bool table = false;    ///< The table's own, or its header rows
    bool rows = false;     ///< Those of its rows
    bool columns = false;  ///< The widths of its columns, in proportion
    bool cells = false;    ///< Those of the cells of the range

    [[nodiscard]] bool any() const { return table || rows || columns || cells; }
};

/// @brief Whether the widths of the columns change, in proportion: only when they are given
///        for all columns (a table of equal columns keeps none)
bool columnWidthsChange(const std::vector<double>& wanted, const std::vector<double>& current,
                        int columns)
{
    if (wanted.size() != static_cast<size_t>(columns) || wanted.size() != current.size()) {
        return false;
    }
    const double total = std::accumulate(wanted.begin(), wanted.end(), 0.0);
    const double now = std::accumulate(current.begin(), current.end(), 0.0);
    if (total <= 0 || now <= 0) {
        return false;
    }
    for (size_t column = 0; column < wanted.size(); ++column) {
        if (std::abs((wanted[column] * 100.0 / total) - (current[column] * 100.0 / now)) >
            WIDTH_SHARE_EPSILON) {
            return true;
        }
    }
    return false;
}

/// @brief What the properties wanted of a table change of those it has
TableChanges tableChangesOf(const TablePropertiesData& wanted, const TablePropertiesData& before,
                            int columns)
{
    return {.table = wanted.table != before.table || wanted.headerRows != before.headerRows,
            .rows = wanted.rows.size() == before.rows.size() && wanted.rows != before.rows,
            .columns = columnWidthsChange(wanted.columnWidths, before.columnWidths, columns),
            .cells = wanted.cellChanged};
}

/// @brief Give a table, and the cells of a range of it, the properties wanted that change
void applyTableChanges(QTextCursor& cursor, const TableCellRange& cells,
                       const TablePropertiesData& wanted, const TablePropertiesData& before,
                       const TableChanges& changes)
{
    QTextTable& table = *cells.table;
    if (changes.table) {
        QTextTableFormat format = table.format();
        setTableProperties(format, wanted.table);
        format.setHeaderRowCount(std::clamp(wanted.headerRows, 0, table.rows()));
        table.setFormat(format);
        restyleHeaderRows(cursor, table, before.headerRows);
    }
    for (int row = 0; changes.rows && row < table.rows(); ++row) {
        if (const auto index = static_cast<size_t>(row); wanted.rows[index] != before.rows[index]) {
            setRowProperties(cursor, table, row, wanted.rows[index]);
        }
    }
    if (changes.columns) {
        setColumnWidths(table, wanted.columnWidths);
    }
    if (changes.cells) {
        for (const QTextTableCell& cell : startingCellsOf(cells)) {
            setCellProperties(cursor, cell, wanted.cell);
        }
    }
}

}  // namespace

// =============================================================================
// The cells
// =============================================================================

std::optional<TableCellRange> BookEditor::selectedCellRange() const
{
    if (!m_textBuffer || !hasSelection()) {
        return std::nullopt;
    }
    const SelectionRange sel = m_selection.normalized();
    return selectedCells(*m_textBuffer, calculateAbsolutePosition(sel.start),
                         calculateAbsolutePosition(sel.end));
}

std::optional<TableCellRange> BookEditor::tableCells() const
{
    if (std::optional<TableCellRange> selected = selectedCellRange()) {
        return selected;
    }
    if (!m_textBuffer) {
        return std::nullopt;
    }
    const CursorPosition place = hasSelection() ? m_selection.normalized().start : m_cursorPosition;
    const int position = calculateAbsolutePosition(place);
    QTextTable* table = tableAt(*m_textBuffer, position);
    if (table == nullptr) {
        return std::nullopt;
    }
    const QTextTableCell cell = table->cellAt(position);
    if (!cell.isValid()) {
        return std::nullopt;
    }
    return TableCellRange{.table = table,
                          .firstRow = cell.row(),
                          .lastRow = cell.row() + cell.rowSpan() - 1,
                          .firstColumn = cell.column(),
                          .lastColumn = cell.column() + cell.columnSpan() - 1};
}

void BookEditor::beginTableStep(QTextCursor& cursor)
{
    m_stepCursor.reset();
    m_pendingFormat = QTextCharFormat();
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
}

void BookEditor::endTableStep(QTextCursor& cursor, int position, int anchor)
{
    const int end = std::max(0, m_textBuffer->characterCount() - 1);
    position = std::clamp(position, 0, end);
    anchor = anchor < 0 ? position : std::clamp(anchor, 0, end);
    const CursorPosition at = calculateCursorPosition(position);
    const CursorPosition from = calculateCursorPosition(anchor);
    const SelectionRange selection = anchor != position
                                         ? SelectionRange{.start = from, .end = at}.normalized()
                                         : SelectionRange{};
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = at, .selection = selection}] { m_stepCursor = state; }));
    cursor.endEditBlock();

    clearSelection();
    m_preferredCursorXValid = false;
    m_cursorPosition = at;
    if (anchor != position) {
        m_selectionAnchor = from;
        setSelection({.start = from, .end = at});
    }
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    emit paragraphModified(m_cursorPosition.paragraph);
    emit cursorPositionChanged(m_cursorPosition);
}

bool BookEditor::clearSelectedCells(bool keepAnnotations)
{
    const std::optional<TableCellRange> cells = selectedCellRange();
    if (!cells) {
        return false;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    // From the last cell back: the places of the cells before stay where they are
    const std::vector<QTextTableCell> cleared = startingCellsOf(*cells);
    for (const QTextTableCell& cell : std::views::reverse(cleared)) {
        clearCell(cursor, cell, keepAnnotations);
    }
    endTableStep(cursor, cells->table->cellAt(cells->firstRow, cells->firstColumn).firstPosition());
    return true;
}

// =============================================================================
// Rows and columns
// =============================================================================

void BookEditor::insertTableRows(bool below)
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    changeTableInPlace([&](QTextCursor& cursor) {
        editor::insertTableRows(cursor, *cells->table, below ? cells->lastRow : cells->firstRow,
                                cells->rows(), below, tableCellFormat());
    });
}

void BookEditor::insertTableColumns(bool right)
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    changeTableInPlace([&](QTextCursor& cursor) {
        editor::insertTableColumns(cursor, *cells->table,
                                   right ? cells->lastColumn : cells->firstColumn,
                                   cells->columns(), right, tableCellFormat());
    });
}

void BookEditor::deleteTableRows()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    const int place = removeTableRows(cursor, *cells->table, cells->firstRow, cells->rows());
    endTableStep(cursor, place);
}

void BookEditor::deleteTableColumns()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    const int place =
        removeTableColumns(cursor, *cells->table, cells->firstColumn, cells->columns());
    endTableStep(cursor, place);
}

void BookEditor::deleteTable()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    const int place = removeWholeTable(cursor, *cells->table);
    endTableStep(cursor, place);
}

void BookEditor::selectTablePart(TablePart part)
{
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    const QTextTable& table = *cells->table;
    std::pair<int, int> corners;
    switch (part) {
        case TablePart::Cell: {
            const QTextTableCell cell = table.cellAt(cells->firstRow, cells->firstColumn);
            corners = {cell.firstPosition(), cell.lastPosition()};
            break;
        }
        case TablePart::Row:
            corners = cornersOf(table, cells->firstRow, 0, cells->lastRow, table.columns() - 1);
            break;
        case TablePart::Column:
            corners = cornersOf(table, 0, cells->firstColumn, table.rows() - 1, cells->lastColumn);
            break;
        case TablePart::Table:
            corners = cornersOf(table, 0, 0, table.rows() - 1, table.columns() - 1);
            break;
    }
    const CursorPosition anchor = calculateCursorPosition(corners.first);
    const CursorPosition position = calculateCursorPosition(corners.second);
    clearSelection();
    m_preferredCursorXValid = false;
    m_selectionAnchor = anchor;
    m_cursorPosition = position;
    if (anchor != position) {
        setSelection({.start = anchor, .end = position});
    }
    syncPipelineCursor();
    ensureCursorVisible();
    update();
    emit cursorPositionChanged(m_cursorPosition);
}

// =============================================================================
// Merging and splitting
// =============================================================================

bool BookEditor::canMergeTableCells() const
{
    return selectedCellRange().has_value();
}

void BookEditor::mergeTableCells()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = selectedCellRange();
    if (!cells) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    editor::mergeTableCells(cursor, *cells);
    endTableStep(cursor, cells->table->cellAt(cells->firstRow, cells->firstColumn).firstPosition());
}

bool BookEditor::canSplitTableCells() const
{
    return tableCells().has_value();
}

int BookEditor::splitCellParagraphs(bool mergeFirst) const
{
    const std::optional<TableCellRange> selected = mergeFirst ? selectedCellRange() : std::nullopt;
    if (selected) {
        // The paragraphs of the cells merged: an empty cell adds none
        int count = 0;
        for (const QTextTableCell& cell : startingCellsOf(*selected)) {
            if (!isCellEmpty(cell)) {
                count += static_cast<int>(cellParagraphs(cell).size());
            }
        }
        return std::max(1, count);
    }
    if (!m_textBuffer) {
        return 0;
    }
    const int position = calculateAbsolutePosition(m_cursorPosition);
    const QTextTable* table = tableAt(*m_textBuffer, position);
    return table != nullptr ? static_cast<int>(cellParagraphs(table->cellAt(position)).size()) : 0;
}

void BookEditor::splitTableCells(int columns, int rows, bool mergeFirst, bool distribute)
{
    if (refusesChange()) {
        return;
    }
    columns = std::clamp(columns, 1, MAX_SPLIT_CELLS);
    rows = std::clamp(rows, 1, MAX_SPLIT_CELLS);
    const std::optional<TableCellRange> selected = mergeFirst ? selectedCellRange() : std::nullopt;
    const int position = calculateAbsolutePosition(m_cursorPosition);
    QTextTable* table = selected ? selected->table : tableAt(*m_textBuffer, position);
    if (table == nullptr || (columns == 1 && rows == 1 && !selected)) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    int row = 0;
    int column = 0;
    if (selected) {
        editor::mergeTableCells(cursor, *selected);
        row = selected->firstRow;
        column = selected->firstColumn;
    } else {
        const QTextTableCell cell = table->cellAt(position);
        row = cell.row();
        column = cell.column();
    }
    splitTableCell(cursor, *table, table->cellAt(row, column), rows, columns, distribute,
                   tableCellFormat());
    endTableStep(cursor, table->cellAt(row, column).firstPosition());
}

// =============================================================================
// Rows and columns evenly
// =============================================================================

void BookEditor::distributeTableRows()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    const auto* layout = layoutOf(m_textBuffer.get());
    if (!cells || layout == nullptr) {
        return;
    }
    QTextTable& table = *cells->table;
    const bool selected = selectedCellRange().has_value();
    const int first = selected ? cells->firstRow : 0;
    const int last = selected ? cells->lastRow : table.rows() - 1;

    // The least height of the highest row, in points (as the layout shows points)
    const std::vector<qreal> heights = layout->tableRowHeights(table);
    qreal highest = 0;
    for (int row = first; row <= last; ++row) {
        highest = std::max(highest, heights[static_cast<size_t>(row)]);
    }
    const qreal pixels = layout->pixelsPerPoint();
    if (highest <= 0 || pixels <= 0) {
        return;
    }
    const double points = std::min(std::round(highest / pixels * 100.0) / 100.0, MAX_ROW_HEIGHT);

    changeTableInPlace([&](QTextCursor& cursor) {
        for (int row = first; row <= last; ++row) {
            TableRowProperties properties = rowPropertiesOf(table, row);
            properties.minHeight = points;
            setRowProperties(cursor, table, row, properties);
        }
    });
}

void BookEditor::distributeTableColumns()
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    QTextTable& table = *cells->table;
    const bool selected = selectedCellRange().has_value();
    changeTableInPlace([&](QTextCursor&) {
        if (selected) {
            distributeColumns(table, cells->firstColumn, cells->lastColumn);
        } else {
            distributeColumns(table, 0, table.columns() - 1);
        }
    });
}

// =============================================================================
// The header
// =============================================================================

bool BookEditor::isTableHeader() const
{
    const std::optional<TableCellRange> cells = tableCells();
    return cells && cells->firstRow < cells->table->format().headerRowCount();
}

bool BookEditor::canChangeTableHeader() const
{
    const std::optional<TableCellRange> cells = tableCells();
    return cells && cells->firstRow <= std::max(0, cells->table->format().headerRowCount());
}

void BookEditor::setTableHeader(bool header)
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells || !canChangeTableHeader()) {
        return;
    }
    const int rows = header ? cells->lastRow + 1 : cells->firstRow;
    if (rows == cells->table->format().headerRowCount()) {
        return;
    }
    changeTableInPlace([&](QTextCursor& cursor) {
        const int before = cells->table->format().headerRowCount();
        setHeaderRows(*cells->table, rows);
        restyleHeaderRows(cursor, *cells->table, before);
    });
}

// =============================================================================
// Paragraphs of the selection
// =============================================================================

std::pair<int, int> BookEditor::selectedBlockRange() const
{
    if (!hasSelection()) {
        return {m_cursorPosition.paragraph, m_cursorPosition.paragraph};
    }
    const SelectionRange sel = m_selection.normalized();
    int last = sel.end.paragraph;
    if (sel.end.offset == 0 && last > sel.start.paragraph) {
        --last;  // the selection ends at the start of the paragraph: not in it
    }
    return {sel.start.paragraph, last};
}

// =============================================================================
// Moving rows and paragraphs
// =============================================================================

bool BookEditor::moveParagraphsOrRows(bool down)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    if (const std::optional<TableCellRange> cells = tableCells()) {
        return moveTableRows(*cells, down);
    }
    return moveSelectedParagraphs(down);
}

bool BookEditor::moveTableRows(const TableCellRange& cells, bool down)
{
    QTextTable& table = *cells.table;
    // A selection going out of the table moves nothing: it is more than rows
    const int position = calculateAbsolutePosition(m_cursorPosition);
    const int anchorPosition =
        calculateAbsolutePosition(hasSelection() ? m_selectionAnchor : m_cursorPosition);
    if (tableAt(*m_textBuffer, position) != &table ||
        tableAt(*m_textBuffer, anchorPosition) != &table) {
        return false;
    }
    const int neighbour = down ? cells.lastRow + 1 : cells.firstRow - 1;
    if (neighbour < 0 || neighbour >= table.rows()) {
        return false;
    }
    // A cell spanning the neighbour row, or one of the rows, holds them together
    const int lowest = std::min(cells.firstRow, neighbour);
    const int highest = std::max(cells.lastRow, neighbour);
    const int header = table.format().headerRowCount();
    if ((cells.firstRow < header) != (neighbour < header) || hasRowSpans(table, lowest, highest)) {
        return false;
    }

    // The cursor and the selection go with the rows, at the same place of their cells
    const int shift = down ? 1 : -1;
    const auto placeInCell = [&table](int at) {
        const QTextTableCell cell = table.cellAt(at);
        return std::tuple{cell.row(), cell.column(), at - cell.firstPosition()};
    };
    const auto [cursorRow, cursorColumn, cursorOffset] = placeInCell(position);
    const auto [anchorRow, anchorColumn, anchorOffset] = placeInCell(anchorPosition);

    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    reorderTableRows(cursor, table, lowest, swappedRowOrder(cells.rows(), down));
    const auto placeAfter = [&table, shift](int row, int column, int offset) {
        const QTextTableCell cell = table.cellAt(row + shift, column);
        return std::min(cell.firstPosition() + offset, cell.lastPosition());
    };
    endTableStep(cursor, placeAfter(cursorRow, cursorColumn, cursorOffset),
                 placeAfter(anchorRow, anchorColumn, anchorOffset));
    return true;
}

bool BookEditor::moveSelectedParagraphs(bool down)
{
    // Paragraphs outside a table, past the paragraph, the object or the table next to them
    const auto [first, last] = selectedBlockRange();
    for (int number = first; number <= last; ++number) {
        if (tableOf(m_textBuffer->findBlockByNumber(number)) != nullptr) {
            return false;
        }
    }
    const QTextBlock neighbour = down ? m_textBuffer->findBlockByNumber(last).next()
                                      : m_textBuffer->findBlockByNumber(first).previous();
    if (!neighbour.isValid()) {
        return false;  // the start or the end of the text
    }
    const CursorPosition cursorAt = m_cursorPosition;
    const CursorPosition anchorAt = hasSelection() ? m_selectionAnchor : m_cursorPosition;
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    const int moved = std::max(0, moveParagraphs(cursor, first, last, down));
    const int shift = moved - first;
    const auto placeAfter = [this, shift](const CursorPosition& place) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(place.paragraph + shift);
        return block.position() + std::min(place.offset, block.length() - 1);
    };
    endTableStep(cursor, placeAfter(cursorAt), placeAfter(anchorAt));
    return true;
}

// =============================================================================
// Text to table and back
// =============================================================================

QStringList BookEditor::paragraphsForTable() const
{
    if (!m_textBuffer || isInTable()) {
        return {};
    }
    const auto [first, last] = selectedBlockRange();
    QStringList texts;
    for (int number = first; number <= last; ++number) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(number);
        if (!block.isValid() || tableOf(block) != nullptr ||
            blockObject(block) != TextObject::None) {
            return {};
        }
        texts << block.text();
    }
    return texts;
}

bool BookEditor::canConvertTextToTable() const
{
    if (!m_textBuffer || isInTable()) {
        return false;
    }
    const auto [first, last] = selectedBlockRange();
    for (int number = first; number <= last; ++number) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(number);
        if (!block.isValid() || tableOf(block) != nullptr ||
            blockObject(block) != TextObject::None) {
            return false;
        }
    }
    return true;
}

void BookEditor::convertTextToTable(QChar separator, int columns, bool headerRow)
{
    convertTextToTable(separator, columns, headerRow, NewTableOptions{});
}

void BookEditor::convertTextToTable(QChar separator, int columns, bool headerRow,
                                    const NewTableOptions& options)
{
    if (refusesChange() || !canConvertTextToTable()) {
        return;
    }
    const auto [first, last] = selectedBlockRange();
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    QTextTable* table =
        textToTable(cursor, first, last, separator, std::clamp(columns, 1, MAX_INSERTED_TABLE_COLUMNS),
                    headerRow, tableCellFormat());
    if (table != nullptr) {
        // The room of a new table from the text around it
        TableProperties properties = tablePropertiesOf(table->format());
        properties.spaceAbove = std::clamp(options.spaceAbove, 0.0, MAX_TABLE_SPACE);
        properties.spaceBelow = std::clamp(options.spaceBelow, 0.0, MAX_TABLE_SPACE);
        QTextTableFormat format = table->format();
        setTableProperties(format, properties);
        table->setFormat(format);
    }
    endTableStep(cursor,
                 table != nullptr ? table->cellAt(0, 0).firstPosition() : cursor.position());
}

std::vector<QStringList> BookEditor::tableTexts() const
{
    std::vector<QStringList> rows;
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return rows;
    }
    const QTextTable& table = *cells->table;
    for (int row = 0; row < table.rows(); ++row) {
        QStringList texts;
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (cell.row() == row && cell.column() == column) {
                texts << cellText(cell, QChar(QChar::LineSeparator));
            }
        }
        rows.push_back(texts);
    }
    return rows;
}

void BookEditor::convertTableToText(QChar separator)
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    const int first = tableToText(cursor, *cells->table, separator);
    endTableStep(cursor, m_textBuffer->findBlockByNumber(first).position());
}

// =============================================================================
// Properties
// =============================================================================

std::optional<TablePropertiesData> BookEditor::tablePropertiesData() const
{
    const std::optional<TableCellRange> cells = tableCells();
    const auto* layout = layoutOf(m_textBuffer.get());
    if (!cells || layout == nullptr || layout->pixelsPerPoint() <= 0) {
        return std::nullopt;
    }
    const QTextTable& table = *cells->table;
    const qreal pixels = layout->pixelsPerPoint();
    TablePropertiesData properties;
    properties.table = tablePropertiesOf(table.format());
    properties.textWidth = std::round(m_textBuffer->textWidth() / pixels * 100.0) / 100.0;
    const std::vector<qreal> edges = layout->tableColumnEdges(table);
    for (size_t column = 0; column + 1 < edges.size(); ++column) {
        properties.columnWidths.push_back((edges[column + 1] - edges[column]) / pixels);
    }
    for (int row = 0; row < table.rows(); ++row) {
        properties.rows.push_back(rowPropertiesOf(table, row));
    }
    properties.headerRows = std::clamp(table.format().headerRowCount(), 0, table.rows());
    properties.row = cells->firstRow;
    properties.column = cells->firstColumn;
    properties.cell = cellPropertiesOf(table.cellAt(cells->firstRow, cells->firstColumn));
    return properties;
}

void BookEditor::setTablePropertiesData(const TablePropertiesData& properties)
{
    if (refusesChange()) {
        return;
    }
    const std::optional<TableCellRange> cells = tableCells();
    const std::optional<TablePropertiesData> before = tablePropertiesData();
    if (!cells || !before) {
        return;
    }
    // What changed: nothing, no undo step
    const TableChanges changes = tableChangesOf(properties, *before, cells->table->columns());
    if (!changes.any()) {
        return;
    }
    changeTableInPlace([&](QTextCursor& cursor) {
        applyTableChanges(cursor, *cells, properties, *before, changes);
    });
}

void BookEditor::changeTableInPlace(const std::function<void(QTextCursor&)>& change)
{
    // The cursor and the selection stay at their text
    QTextCursor const anchor =
        createCursor(m_textBuffer.get(), hasSelection() ? m_selectionAnchor : m_cursorPosition);
    const QTextCursor place = createCursor(m_textBuffer.get(), m_cursorPosition);
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    change(cursor);
    endTableStep(cursor, place.position(), anchor.position());
}

void BookEditor::setColumnEdge(QTextTable& table, int column, qreal x)
{
    if (refusesChange()) {
        return;
    }
    const auto* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || column < 1 || column >= table.columns()) {
        return;
    }
    std::vector<qreal> edges = layout->tableColumnEdges(table);
    const qreal narrowest = std::max<qreal>(1.0, MIN_COLUMN_WIDTH * layout->pixelsPerPoint());
    const qreal left = edges[static_cast<size_t>(column - 1)] + narrowest;
    const qreal right = edges[static_cast<size_t>(column) + 1] - narrowest;
    if (left > right) {
        return;
    }
    const qreal edge = std::round(std::clamp(x, left, right));
    if (std::abs(edge - edges[static_cast<size_t>(column)]) < 1.0) {
        return;
    }
    edges[static_cast<size_t>(column)] = edge;
    std::vector<double> widths;
    for (size_t i = 0; i + 1 < edges.size(); ++i) {
        widths.push_back(edges[i + 1] - edges[i]);
    }
    changeTableInPlace([&](QTextCursor&) { setColumnWidths(table, widths); });
}

}  // namespace kalahari::editor
