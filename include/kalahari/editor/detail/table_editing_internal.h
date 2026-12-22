// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_editing_internal.h
/// @brief The parts of the changes of tables the table_editing sources share (not part of the
///        editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_TABLE_EDITING_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_TABLE_EDITING_INTERNAL_H

#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_tables.h>

#include <QTextTableCell>

#include <vector>

class QTextBlockFormat;
class QTextCursor;
class QTextTable;

namespace kalahari::editor::table_editing {

/// @brief The cells starting in a row, from left to right
std::vector<QTextTableCell> startingCells(const QTextTable& table, int row);

/// @brief Whether the cell is one of its own at the row and column (not a part of a merged
///        one)
bool startsAt(const QTextTableCell& cell, int row, int column);

/// @brief Append the paragraphs after the cursor's paragraph, each a new one
void appendParagraphs(QTextCursor& cursor, const std::vector<CopiedParagraph>& paragraphs);

/// @brief Remove the table with all its rows
///
/// The marks of the table's start and end end the paragraphs next to it, so without them
/// Qt joins the paragraph before the table and the one after it; the one after is split
/// off again, in its own formats.
/// @return The number of the paragraph before it
int removeTableFrame(QTextCursor& cursor, QTextTable& table);

/// @brief Widths in percent closer than this are the same edge
inline constexpr double WIDTH_EPSILON = 0.01;

/// @brief Give a new cell an empty paragraph of the format (in a header row of its style:
///        cellParagraphFormat()), without the formatting of the cell it was copied from, and
///        the properties
void prepareNewCell(QTextCursor& cursor, const QTextTableCell& cell,
                    const QTextBlockFormat& paragraphFormat, bool headerRow,
                    const TableCellProperties& properties);

/// @brief The left edge of each column and the right one of the last, in percent
std::vector<double> edgesOf(const std::vector<double>& widths);

}  // namespace kalahari::editor::table_editing

#endif  // KALAHARI_EDITOR_DETAIL_TABLE_EDITING_INTERNAL_H
