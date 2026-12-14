// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_sorting.cpp
/// @brief BookEditor: Table > Sort... – the rows of a table, the selected paragraphs or the
///        items of a list

#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_sorting.h>
#include <kalahari/editor/text_tables.h>

#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextTable>

#include <algorithm>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// Whether a block is a paragraph of text outside the tables: one that can be sorted
bool isTextParagraph(const QTextBlock& block)
{
    return tableOf(block) == nullptr && blockObject(block) == TextObject::None;
}

/// The first and the last block of the list of the item @p block, around it; std::nullopt
/// when it is not an item of a list, or the only one
std::optional<std::pair<int, int>> listAround(const QTextBlock& block)
{
    const std::optional<ListItem> item = listItemOf(block.blockFormat());
    if (!item || !isTextParagraph(block)) {
        return std::nullopt;
    }
    const int list = item->id;
    const auto sameList = [list](const QTextBlock& other) {
        const std::optional<ListItem> otherItem = listItemOf(other.blockFormat());
        return other.isValid() && isTextParagraph(other) && otherItem && otherItem->id == list;
    };
    int first = block.blockNumber();
    int last = first;
    for (QTextBlock before = block.previous(); sameList(before); before = before.previous()) {
        first = before.blockNumber();
    }
    for (QTextBlock after = block.next(); sameList(after); after = after.next()) {
        last = after.blockNumber();
    }
    if (first == last) {
        return std::nullopt;
    }
    return std::pair{first, last};
}

/// The names of the columns of the rows to sort: the texts of the last header row of their
/// table, empty ones without a header
QStringList columnNames(const QTextTable& table)
{
    const int header = table.format().headerRowCount();
    QStringList names;
    for (int column = 0; column < table.columns(); ++column) {
        names << (header > 0 ? cellText(table.cellAt(header - 1, column), QLatin1Char(' '))
                                   .simplified()
                             : QString());
    }
    return names;
}

/// The texts of the rows to sort: those of their cells, an empty one for a part of a cell
/// merged from the left
std::vector<QStringList> rowTexts(const TableCellRange& rows)
{
    const QTextTable& table = *rows.table;
    std::vector<QStringList> texts;
    for (int row = rows.firstRow; row <= rows.lastRow; ++row) {
        QStringList columns;
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            const bool starts = cell.row() == row && cell.column() == column;
            columns << (starts ? cellText(cell, QLatin1Char(' ')) : QString());
        }
        texts.push_back(columns);
    }
    return texts;
}

/// Whether an order of sorting keeps everything in its place
bool keepsPlaces(const std::vector<int>& order)
{
    std::vector<int> unchanged(order.size());
    std::iota(unchanged.begin(), unchanged.end(), 0);
    return order == unchanged;
}

}  // anonymous namespace

// =============================================================================
// Sorting
// =============================================================================

std::optional<std::pair<int, int>> BookEditor::sortedParagraphs() const
{
    if (!m_textBuffer) {
        return std::nullopt;
    }
    const auto [first, last] = selectedBlockRange();
    if (first == last) {
        return listAround(m_textBuffer->findBlockByNumber(first));  // the cursor's list
    }
    for (int number = first; number <= last; ++number) {
        if (!isTextParagraph(m_textBuffer->findBlockByNumber(number))) {
            return std::nullopt;
        }
    }
    return std::pair{first, last};
}

std::optional<TableCellRange> BookEditor::sortedRows() const
{
    const std::optional<TableCellRange> cells = tableCells();
    if (!cells) {
        return std::nullopt;
    }
    QTextTable& table = *cells->table;
    const int header = std::clamp(table.format().headerRowCount(), 0, table.rows());
    TableCellRange rows{.table = &table,
                        .firstRow = header,
                        .lastRow = table.rows() - 1,
                        .firstColumn = 0,
                        .lastColumn = table.columns() - 1};
    if (selectedCellRange() && cells->rows() > 1) {
        rows.firstRow = std::max(cells->firstRow, header);  // the header stays on top
        rows.lastRow = cells->lastRow;
    }
    if (rows.lastRow <= rows.firstRow || hasRowSpans(table, rows.firstRow, rows.lastRow)) {
        return std::nullopt;
    }
    return rows;
}

std::optional<BookEditor::SortSubject> BookEditor::sortSubject() const
{
    if (!m_textBuffer) {
        return std::nullopt;
    }
    SortSubject subject;
    if (isInTable()) {
        const std::optional<TableCellRange> rows = sortedRows();
        if (!rows) {
            return std::nullopt;
        }
        subject.tableRows = true;
        subject.count = rows->rows();
        subject.header = rows->table->format().headerRowCount() > 0;
        subject.columns = columnNames(*rows->table);
        return subject;
    }
    const std::optional<std::pair<int, int>> paragraphs = sortedParagraphs();
    if (!paragraphs) {
        return std::nullopt;
    }
    subject.count = paragraphs->second - paragraphs->first + 1;
    return subject;
}

QString BookEditor::sortRefusal() const
{
    if (!m_textBuffer || sortSubject()) {
        return {};
    }
    if (isInTable()) {
        const std::optional<TableCellRange> cells = tableCells();
        if (cells) {
            const QTextTable& table = *cells->table;
            const int header = std::clamp(table.format().headerRowCount(), 0, table.rows());
            if (table.rows() - header < 2) {
                return tr("The table has no rows to sort under its header");
            }
        }
        return tr("Rows with cells merged across rows cannot be sorted");
    }
    const auto [first, last] = selectedBlockRange();
    if (first == last) {
        return tr("Select the paragraphs to sort, or put the cursor in a list");
    }
    return tr("Only paragraphs of text can be sorted: the selection holds a table or an object");
}

void BookEditor::sortSelection(SortOptions options)
{
    if (refusesChange()) {
        return;
    }
    if (options.language.isEmpty() && m_textLanguage) {
        options.language = m_textLanguage();
    }
    if (options.keys.empty()) {
        options.keys.push_back(SortKey{});
    }
    if (isInTable()) {
        sortTableRows(options);
    } else {
        sortParagraphs(std::move(options));
    }
}

void BookEditor::sortTableRows(const SortOptions& options)
{
    const std::optional<TableCellRange> rows = sortedRows();
    if (!rows) {
        return;
    }
    const std::vector<int> order = sortedOrder(rowTexts(*rows), options);
    if (keepsPlaces(order)) {
        return;
    }
    QTextTable& table = *rows->table;
    const std::optional<TableCellRange> selected = selectedCellRange();
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    reorderTableRows(cursor, table, rows->firstRow, order);
    if (selected) {
        const auto [from, to] = cornersOf(table, selected->firstRow, selected->firstColumn,
                                          selected->lastRow, selected->lastColumn);
        endTableStep(cursor, to, from);
    } else {
        endTableStep(cursor, table.cellAt(rows->firstRow, 0).firstPosition());
    }
}

void BookEditor::sortParagraphs(SortOptions options)
{
    const std::optional<std::pair<int, int>> paragraphs = sortedParagraphs();
    if (!paragraphs) {
        return;
    }
    const bool textSelected = hasSelection();
    const auto [first, last] = *paragraphs;
    std::vector<QStringList> texts;
    for (int number = first; number <= last; ++number) {
        texts.push_back({m_textBuffer->findBlockByNumber(number).text()});
    }
    for (SortKey& key : options.keys) {
        key.column = 0;
    }
    const std::vector<int> order = sortedOrder(texts, options);
    if (keepsPlaces(order)) {
        return;
    }
    QTextCursor cursor(m_textBuffer.get());
    beginTableStep(cursor);
    reorderParagraphs(cursor, first, order);
    const QTextBlock firstBlock = m_textBuffer->findBlockByNumber(first);
    const QTextBlock lastBlock = m_textBuffer->findBlockByNumber(last);
    if (textSelected) {
        endTableStep(cursor, lastBlock.position() + lastBlock.length() - 1, firstBlock.position());
    } else {
        endTableStep(cursor, firstBlock.position());
    }
}

}  // namespace kalahari::editor
