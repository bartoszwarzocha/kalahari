// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_cell_split.cpp
/// @brief Tables: a cell split into rows and columns

#include "kalahari/editor/detail/table_editing_internal.h"
#include "kalahari/editor/table_editing.h"
#include "kalahari/editor/text_tables.h"

#include <QTextCursor>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <set>
#include <vector>

namespace kalahari::editor {

namespace {

using table_editing::edgesOf;
using table_editing::prepareNewCell;
using table_editing::startsAt;

/// @brief Widths in percent closer than this are the same edge
constexpr double WIDTH_EPSILON = 0.01;

/// @brief Whether all columns have the same width
bool hasEvenWidths(const std::vector<double>& widths) {
    return std::ranges::adjacent_find(widths, [](double a, double b) {
               return std::abs(a - b) > WIDTH_EPSILON;
           }) == widths.end();
}

/// @brief The paragraphs of a cell split put into its new cells in turn, the rest of them in
///        the last one
void distributeParagraphs(QTextCursor& cursor, const std::vector<QTextTableCell>& cells,
                          const std::vector<CopiedParagraph>& paragraphs) {
    clearCell(cursor, cells.front());
    for (size_t i = 0; i < cells.size() && i < paragraphs.size(); ++i) {
        const bool last = i + 1 == cells.size();
        const std::vector<CopiedParagraph> part =
            last ? std::vector<CopiedParagraph>(
                       std::next(paragraphs.begin(), static_cast<std::ptrdiff_t>(i)), paragraphs.end())
                 : std::vector<CopiedParagraph>{paragraphs[i]};
        setCellParagraphs(cursor, cells[i], part);
    }
}

/// @brief A cell split into rows and columns (splitTableCell())
class CellSplit {
public:
    CellSplit(QTextCursor& cursor, QTextTable& table, const QTextTableCell& cell, int rows,
              int columns)
        : m_cursor(&cursor),
          m_table(&table),
          m_rows(rows),
          m_columns(columns),
          m_top(cell.row()),
          m_left(cell.column()),
          m_headerRows(table.format().headerRowCount()),
          m_hadWidths(!table.format().columnWidthConstraints().isEmpty()),
          m_spannedRows(cell.rowSpan()),
          m_spannedColumns(cell.columnSpan()),
          m_widths(columnWidthsOf(table)) {}

    void run(bool distribute, const QTextBlockFormat& paragraphFormat) {
        const QTextTableCell cell = m_table->cellAt(m_top, m_left);
        const std::vector<CopiedParagraph> paragraphs =
            distribute ? cellParagraphs(cell) : std::vector<CopiedParagraph>{};
        const TableCellProperties properties = cellPropertiesOf(cell);

        // 1. A merged cell into the cells of its rows and columns
        if (m_spannedRows > 1 || m_spannedColumns > 1) {
            m_table->splitCell(m_top, m_left, 1, 1);
        }
        splitColumns();
        addRows();
        const std::vector<QTextTableCell> cells = mergeNewCells();
        for (size_t i = 1; i < cells.size(); ++i) {
            if (isCellEmpty(cells[i])) {
                prepareNewCell(*m_cursor, cells[i], paragraphFormat,
                               cells[i].row() < m_table->format().headerRowCount(), properties);
            }
        }

        // 5. The widths, and the paragraphs into the new cells in turn
        if (m_hadWidths || m_widths.size() != static_cast<size_t>(m_table->columns()) ||
            !hasEvenWidths(m_widths)) {
            setColumnWidths(*m_table, m_widths);
        }
        if (distribute && paragraphs.size() > 1) {
            distributeParagraphs(*m_cursor, cells, paragraphs);
        }
    }

private:
    /// 2. The new columns' edges: a column a new edge goes through splits in two, and the
    ///    cells of the other rows span both parts
    void splitColumns() {
        const std::vector<double> edges = edgesOf(m_widths);
        const double cellLeft = edges[static_cast<size_t>(m_left)];
        const double cellRight = edges[static_cast<size_t>(m_left) + static_cast<size_t>(m_spannedColumns)];
        for (int part = 0; part <= m_columns; ++part) {
            // A merged cell split back: its columns' edges
            m_targetEdges.push_back(m_columns == m_spannedColumns
                                        ? edges[static_cast<size_t>(m_left) + static_cast<size_t>(part)]
                                        : cellLeft + ((cellRight - cellLeft) * part / m_columns));
        }
        for (int part = 1; part < m_columns; ++part) {
            splitColumnAt(m_targetEdges[static_cast<size_t>(part)]);
        }
    }

    /// A new edge at @p x
    void splitColumnAt(double x) {
        const std::vector<double> edges = edgesOf(m_widths);
        const int split = columnThrough(edges, x);
        if (split < 0) {
            return;  // an edge the cell has already
        }
        m_table->insertColumns(split + 1, 1);
        const auto index = static_cast<size_t>(split);
        m_widths[index] = x - edges[index];
        m_widths.insert(m_widths.begin() + split + 1, edges[index + 1] - x);
        ++m_spannedColumns;
        widenOtherRows(split);
    }

    /// The column of the cell an edge at @p x goes through; -1: none
    [[nodiscard]] int columnThrough(const std::vector<double>& edges, double x) const {
        for (int grid = m_left; grid < m_left + m_spannedColumns; ++grid) {
            if (edges[static_cast<size_t>(grid)] + WIDTH_EPSILON < x &&
                x < edges[static_cast<size_t>(grid) + 1] - WIDTH_EPSILON) {
                return grid;
            }
        }
        return -1;
    }

    /// The cells of the other rows at a column split at @p split span both its parts
    void widenOtherRows(int split) {
        std::set<int> merged;  // the cells by their first position
        for (int other = 0; other < m_table->rows(); ++other) {
            if (other >= m_top && other < m_top + m_spannedRows) {
                continue;
            }
            const QTextTableCell before = m_table->cellAt(other, split);
            const QTextTableCell added = m_table->cellAt(other, split + 1);
            if (before == added || !startsAt(added, other, split + 1) ||
                merged.contains(before.firstPosition())) {
                continue;  // spanning the place, Qt made it wider
            }
            merged.insert(before.firstPosition());
            m_table->mergeCells(before.row(), before.column(), before.rowSpan(),
                               before.columnSpan() + 1);
        }
    }

    /// 3. The new rows: below the cell's ones, the cells of the other columns spanning them
    void addRows() {
        const int addedRows = std::max(0, m_rows - m_spannedRows);
        if (addedRows == 0) {
            return;
        }
        const TableRowProperties rowProperties =
            rowPropertiesOf(*m_table, m_top + m_spannedRows - 1);
        const int at = m_top + m_spannedRows;
        m_table->insertRows(at, addedRows);
        lengthenOtherColumns(at, addedRows);
        for (int added = at; added < at + addedRows; ++added) {
            setRowProperties(*m_cursor, *m_table, added, rowProperties);
        }
        m_spannedRows += addedRows;
        if (at - 1 < m_headerRows) {
            setHeaderRows(*m_table, m_headerRows + addedRows);
        }
    }

    /// The cells of the other columns above the rows added at @p at span them
    void lengthenOtherColumns(int at, int addedRows) {
        std::set<int> merged;
        for (int other = 0; other < m_table->columns(); ++other) {
            if (other >= m_left && other < m_left + m_spannedColumns) {
                continue;
            }
            const QTextTableCell above = m_table->cellAt(at - 1, other);
            const QTextTableCell added = m_table->cellAt(at, other);
            if (above == added || !startsAt(added, at, other) ||
                merged.contains(above.firstPosition())) {
                continue;
            }
            merged.insert(above.firstPosition());
            m_table->mergeCells(above.row(), above.column(), above.rowSpan() + addedRows,
                               above.columnSpan());
        }
    }

    /// 4. The new cells: groups of the cells of the grid between the new edges
    /// @return The new cells row by row
    std::vector<QTextTableCell> mergeNewCells() {
        const std::vector<int> rowStarts = newRowStarts();
        const std::vector<int> columnStarts = newColumnStarts();
        for (size_t i = 0; i + 1 < rowStarts.size(); ++i) {
            for (size_t j = 0; j + 1 < columnStarts.size(); ++j) {
                const int height = rowStarts[i + 1] - rowStarts[i];
                const int width = columnStarts[j + 1] - columnStarts[j];
                if (height > 1 || width > 1) {
                    m_table->mergeCells(rowStarts[i], columnStarts[j], height, width);
                }
            }
        }
        std::vector<QTextTableCell> cells;
        for (size_t i = 0; i + 1 < rowStarts.size(); ++i) {
            for (size_t j = 0; j + 1 < columnStarts.size(); ++j) {
                cells.push_back(m_table->cellAt(rowStarts[i], columnStarts[j]));
            }
        }
        return cells;
    }

    /// The first grid row of each new row, then the end
    [[nodiscard]] std::vector<int> newRowStarts() const {
        std::vector<int> starts;
        for (int part = 0, start = m_top; part <= m_rows; ++part) {
            starts.push_back(start);
            start += (m_spannedRows / m_rows) + (part < m_spannedRows % m_rows ? 1 : 0);
        }
        return starts;
    }

    /// The first grid column of each new column, then the end
    [[nodiscard]] std::vector<int> newColumnStarts() const {
        const std::vector<double> edges = edgesOf(m_widths);
        std::vector<int> starts;
        for (const double x : m_targetEdges) {
            int grid = m_left;
            while (grid < m_left + m_spannedColumns &&
                   edges[static_cast<size_t>(grid)] < x - WIDTH_EPSILON) {
                ++grid;
            }
            starts.push_back(grid);
        }
        return starts;
    }

    QTextCursor* m_cursor;              ///< Not null: the cursor outlives the split
    QTextTable* m_table;                ///< Not null: the table outlives the split
    int m_rows;                         ///< The rows the cell splits into
    int m_columns;                      ///< The columns the cell splits into
    int m_top;                          ///< The first grid row of the cell
    int m_left;                         ///< The first grid column of the cell
    int m_headerRows;                   ///< Before the split
    bool m_hadWidths;                   ///< The table had widths of its own columns
    int m_spannedRows;                  ///< The grid rows the cell spans
    int m_spannedColumns;               ///< The grid columns the cell spans
    std::vector<double> m_widths;       ///< Of the columns, in percent
    std::vector<double> m_targetEdges;  ///< Of the new columns, then the right one of the last
};

}  // namespace

void splitTableCell(QTextCursor& cursor, QTextTable& table, const QTextTableCell& cell, int rows,
                    int columns, bool distribute, const QTextBlockFormat& paragraphFormat)
{
    rows = std::clamp(rows, 1, MAX_SPLIT_CELLS);
    columns = std::clamp(columns, 1, MAX_SPLIT_CELLS);
    if (!cell.isValid() ||
        (rows == cell.rowSpan() && columns == cell.columnSpan() && rows * columns == 1)) {
        return;
    }
    CellSplit(cursor, table, cell, rows, columns).run(distribute, paragraphFormat);
}

}  // namespace kalahari::editor
