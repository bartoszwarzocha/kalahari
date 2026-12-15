// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_text_conversion.cpp
/// @brief Changes of tables (the Table menu): turning text into a table and back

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
#include <cstddef>
#include <vector>

namespace kalahari::editor {

using table_editing::appendParagraphs;
using table_editing::removeTableFrame;
using table_editing::startingCells;

namespace {

/// Whether a paragraph is in one of the styles of tables
bool isInTableStyle(const QTextBlockFormat& format)
{
    const QString style = paragraphStyleOf(format);
    return style == QLatin1String(TABLE_ROW_STYLE_ID) ||
           style == QLatin1String(TABLE_HEADER_STYLE_ID);
}

/// The paragraph of a table in Normal in the style of the new cells of its row, as the
/// editor gives them (cellParagraphFormat()); the paragraph's own formatting stays
void giveCellStyle(CopiedParagraph& paragraph, const QTextBlockFormat& cellFormat)
{
    if (paragraphStyleOf(paragraph.blockFormat) == QLatin1String(NORMAL_STYLE_ID)) {
        setParagraphStyle(paragraph.blockFormat, paragraphStyleOf(cellFormat));
    }
}

/// Remove the spaces at the start (or the end) of the runs, and the runs left empty
void trimRuns(std::vector<CopiedRun>& runs, bool atStart)
{
    while (!runs.empty()) {
        QString& text = atStart ? runs.front().text : runs.back().text;
        qsizetype count = 0;
        while (count < text.size() &&
               text.at(atStart ? count : text.size() - 1 - count) == QLatin1Char(' ')) {
            ++count;
        }
        text.remove(atStart ? 0 : text.size() - count, count);
        if (!text.isEmpty()) {
            return;
        }
        runs.erase(atStart ? runs.begin() : runs.end() - 1);
    }
}

/// Remove the spaces next to the separators from the parts of a divided paragraph: at the
/// start of each part but the first, at the end of each but the last
void trimSeparatorSpaces(std::vector<CopiedParagraph>& parts)
{
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            trimRuns(parts[i].runs, true);
        }
        if (i + 1 < parts.size()) {
            trimRuns(parts[i].runs, false);
        }
    }
}

/// A part of a paragraph divided at the separator, without text yet: in the paragraph's
/// formats
CopiedParagraph emptyPartOf(const CopiedParagraph& paragraph)
{
    CopiedParagraph part;
    part.blockFormat = paragraph.blockFormat;
    part.charFormat = paragraph.charFormat;
    return part;
}

/// The paragraphs of a paragraph divided at the separator: each part one, in its formats;
/// at a separator other than a tab the spaces next to it go ("Anna; Bartek")
std::vector<CopiedParagraph> divided(const CopiedParagraph& paragraph, QChar separator)
{
    std::vector<CopiedParagraph> parts{emptyPartOf(paragraph)};
    for (const CopiedRun& run : paragraph.runs) {
        const QStringList pieces = run.text.split(separator);
        for (qsizetype i = 0; i < pieces.size(); ++i) {
            if (i > 0) {
                parts.push_back(emptyPartOf(paragraph));
            }
            if (!pieces[i].isEmpty()) {
                parts.back().runs.push_back({.text = pieces[i], .format = run.format});
            }
        }
    }
    if (separator != QLatin1Char('\t')) {
        trimSeparatorSpaces(parts);
    }
    return parts;
}

/// The cells of a table made of paragraphs, row by row, and the number of its columns
struct TextCells {
    std::vector<std::vector<CopiedParagraph>> rows;  ///< The paragraphs of the cells of each
    int columns = 1;                                 ///< The most cells a row has
};

/// The paragraphs as the cells of a table: each a row, its text divided into cells at the
/// separator; a null @p separator: each a cell, row by row in @p columns columns
TextCells textCells(const std::vector<CopiedParagraph>& paragraphs, QChar separator,
                    int columns)
{
    TextCells cells;
    if (separator.isNull()) {
        cells.columns = std::max(1, columns);
        const auto perRow = static_cast<std::size_t>(cells.columns);
        for (std::size_t i = 0; i < paragraphs.size(); ++i) {
            if (i % perRow == 0) {
                cells.rows.emplace_back();
            }
            cells.rows.back().push_back(paragraphs[i]);
        }
        return cells;
    }
    for (const CopiedParagraph& paragraph : paragraphs) {
        cells.rows.push_back(divided(paragraph, separator));
        cells.columns = std::max(cells.columns, static_cast<int>(cells.rows.back().size()));
    }
    return cells;
}

/// Give the cells of a new table of the shape the paragraphs @p rows, in the format of new
/// cells (cellParagraphFormat() of @p paragraphFormat); a paragraph in Normal takes their
/// style
void fillTable(QTextCursor& cursor, const QTextTable& table, const TableShape& shape,
               const std::vector<std::vector<CopiedParagraph>>& rows,
               const QTextBlockFormat& paragraphFormat)
{
    for (int row = 0; row < shape.rows; ++row) {
        const QTextBlockFormat cellFormat =
            cellParagraphFormat(paragraphFormat, row < shape.headerRows);
        const std::vector<CopiedParagraph>& cells = rows[static_cast<std::size_t>(row)];
        for (int column = 0; column < shape.columns; ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            cursor.setPosition(cell.firstPosition());
            cursor.setBlockFormat(cellFormat);
            cursor.setBlockCharFormat(QTextCharFormat());
            if (static_cast<std::size_t>(column) < cells.size()) {
                CopiedParagraph paragraph = cells[static_cast<std::size_t>(column)];
                giveCellStyle(paragraph, cellFormat);
                setCellParagraphs(cursor, cell, {paragraph});
            }
        }
    }
}

/// Remove the empty paragraphs next to a new table it does not need, as Insert > Table does
void removeEmptyNeighbours(QTextCursor& cursor, const QTextTable& table)
{
    const QTextDocument& document = *cursor.document();
    const QTextBlock after = document.findBlock(table.lastPosition() + 1);
    if (after.length() == 1 && canRemoveBlock(after)) {
        removeBlock(cursor, after);
    }
    const QTextBlock before = document.findBlock(table.firstPosition() - 1);
    if (before.length() == 1 && canRemoveBlock(before)) {
        removeBlock(cursor, before);
    }
}

/// Append to @p runs the runs of the paragraphs, joined by spaces
void appendJoined(std::vector<CopiedRun>& runs, const std::vector<CopiedParagraph>& paragraphs)
{
    for (std::size_t i = 0; i < paragraphs.size(); ++i) {
        if (i > 0) {
            runs.push_back({.text = QStringLiteral(" "), .format = QTextCharFormat()});
        }
        runs.insert(runs.end(), paragraphs[i].runs.begin(), paragraphs[i].runs.end());
    }
}

/// A row of a table as one paragraph, in the formats of its first paragraph: its cells
/// separated by the separator (a semicolon and a comma with a space after them, as in a
/// sentence), a cell's paragraphs joined by spaces
CopiedParagraph rowParagraph(const std::vector<QTextTableCell>& cells, QChar separator)
{
    const bool spaced = separator == QLatin1Char(';') || separator == QLatin1Char(',');
    const QString between = spaced ? QString(separator) + QLatin1Char(' ') : QString(separator);
    CopiedParagraph line;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        const std::vector<CopiedParagraph> own = cellParagraphs(cells[i]);
        if (i == 0 && !own.empty()) {
            line.blockFormat = own.front().blockFormat;
            line.charFormat = own.front().charFormat;
        }
        if (i > 0) {
            line.runs.push_back({.text = between, .format = QTextCharFormat()});
        }
        appendJoined(line.runs, own);
    }
    return line;
}

/// The paragraphs a table turns into (tableToText()), those in the styles of tables in
/// Normal
std::vector<CopiedParagraph> paragraphsOfTable(const QTextTable& table, QChar separator)
{
    std::vector<CopiedParagraph> paragraphs;
    for (int row = 0; row < table.rows(); ++row) {
        const std::vector<QTextTableCell> cells = startingCells(table, row);
        if (separator.isNull()) {
            for (const QTextTableCell& cell : cells) {
                const std::vector<CopiedParagraph> own = cellParagraphs(cell);
                paragraphs.insert(paragraphs.end(), own.begin(), own.end());
            }
        } else if (!cells.empty()) {  // none: covered whole by cells spanning from above
            paragraphs.push_back(rowParagraph(cells, separator));
        }
    }
    for (CopiedParagraph& paragraph : paragraphs) {
        if (isInTableStyle(paragraph.blockFormat)) {
            setParagraphStyle(paragraph.blockFormat, QString::fromLatin1(NORMAL_STYLE_ID));
        }
    }
    return paragraphs;
}

/// Remove the empty paragraph at the end of the document a table had after it, when it is
/// after the block @p lastNumber
void removeEmptyEnd(QTextCursor& cursor, int lastNumber)
{
    const QTextBlock lastBlock = cursor.document()->lastBlock();
    if (lastBlock.blockNumber() > lastNumber && lastBlock.length() == 1 &&
        canRemoveBlock(lastBlock)) {
        removeBlock(cursor, lastBlock);
    }
}

}  // anonymous namespace

// =============================================================================
// Text to table and back
// =============================================================================

QStringList cellTexts(const QString& paragraph, QChar separator)
{
    return separator.isNull() ? QStringList{paragraph} : paragraph.split(separator);
}

QChar likeliestSeparator(const QStringList& paragraphs)
{
    QChar best;
    qsizetype bestCount = 0;
    for (const QChar candidate : {QChar(u'\t'), QChar(u';'), QChar(u',')}) {
        const auto count = std::ranges::count_if(
            paragraphs, [candidate](const QString& text) { return text.contains(candidate); });
        if (count > bestCount) {
            best = candidate;
            bestCount = count;
        }
    }
    return best;
}

QTextTable* textToTable(QTextCursor& cursor, int first, int last, QChar separator, int columns,
                        bool headerRow, const QTextBlockFormat& paragraphFormat)
{
    const QTextDocument& document = *cursor.document();
    const QTextBlock firstBlock = document.findBlockByNumber(first);
    const QTextBlock lastBlock = document.findBlockByNumber(last);
    if (!firstBlock.isValid() || !lastBlock.isValid() || last < first) {
        return nullptr;
    }
    const TextCells cells = textCells(
        copyParagraphs(document, firstBlock.position(),
                       lastBlock.position() + lastBlock.length() - 1),
        separator, columns);
    if (cells.rows.empty()) {
        return nullptr;
    }

    // In the place of the paragraphs, an empty one the table splits
    cursor.setPosition(firstBlock.position());
    cursor.setPosition(lastBlock.position() + lastBlock.length() - 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    cursor.setBlockFormat(paragraphBlockFormat());  // the paragraph after the table: Normal
    setParagraphCharFormat(cursor, QTextCharFormat());

    TableShape shape;
    shape.rows = static_cast<int>(cells.rows.size());
    shape.columns = std::min(cells.columns, MAX_TABLE_SPAN);
    shape.headerRows = headerRow ? 1 : 0;
    QTextTable* table = insertTable(cursor, shape);
    fillTable(cursor, *table, shape, cells.rows, paragraphFormat);
    removeEmptyNeighbours(cursor, *table);
    return table;
}

int tableToText(QTextCursor& cursor, QTextTable& table, QChar separator)
{
    const QTextDocument& document = *cursor.document();
    const std::vector<CopiedParagraph> paragraphs = paragraphsOfTable(table, separator);

    const QTextBlock before = document.findBlock(table.firstPosition() - 1);
    const QTextBlock after = document.findBlock(table.lastPosition() + 1);
    const bool emptyStart = before.blockNumber() == 0 && before.length() == 1;
    const bool emptyEnd = !after.next().isValid() && after.length() == 1;
    const int beforeNumber = removeTableFrame(cursor, table);

    const QTextBlock start = document.findBlockByNumber(beforeNumber);
    int firstNumber = beforeNumber + 1;
    if (emptyStart) {
        cursor.setPosition(start.position());
        insertParagraphs(cursor, paragraphs);
        firstNumber = beforeNumber;
    } else {
        cursor.setPosition(start.position() + start.length() - 1);
        appendParagraphs(cursor, paragraphs);
    }
    if (emptyEnd) {
        removeEmptyEnd(cursor, firstNumber + static_cast<int>(paragraphs.size()) - 1);
    }
    return firstNumber;
}

}  // namespace kalahari::editor
