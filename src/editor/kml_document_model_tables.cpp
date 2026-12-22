// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model_tables.cpp
/// @brief KML reader: the tables of a chapter (their columns, rows and cells, and the tables
///        inside cells)

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/editor/text_tables.h"

#include <QString>
#include <QTextCharFormat>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief The width of a <col> element: the number before its unit ("40%", "120px");
///        std::nullopt without a number greater than 0 ("auto")
std::optional<double> columnWidthOf(const QString& written)
{
    const QString value = written.trimmed();
    qsizetype digits = 0;
    while (digits < value.size() &&
           (value.at(digits).isDigit() || value.at(digits) == QLatin1Char('.'))) {
        ++digits;
    }
    bool ok = false;
    const double width = value.left(digits).toDouble(&ok);
    if (!ok || width <= 0) {
        return std::nullopt;
    }
    return width;
}

/// @brief The widths of a table's columns in percent, from those its <col> elements give
///
/// The widths, in percent or another unit, are taken in proportion to one another. A column
/// without a <col> element gets the average width of the others; together the widths make
/// a hundred percent.
/// @return The widths; empty (equal columns) without <col> elements, or when one of them
///         has no width
std::vector<double> columnWidthsInPercent(std::vector<double> widths, bool known, int columns)
{
    if (!known || widths.empty() || columns <= 0) {
        return {};
    }
    widths.resize(std::min(widths.size(), static_cast<size_t>(columns)));
    double sum = 0;
    for (const double width : widths) {
        sum += width;
    }
    const double average = sum / static_cast<double>(widths.size());
    while (widths.size() < static_cast<size_t>(columns)) {
        widths.push_back(average);
        sum += average;
    }
    for (double& width : widths) {
        width = width * 100.0 / sum;
    }
    return widths;
}

/// @brief The first column from @p column that the cells above a row do not span into
int firstFreeColumn(const std::vector<int>& takenUntil, int row, int column)
{
    while (static_cast<size_t>(column) < takenUntil.size() &&
           takenUntil[static_cast<size_t>(column)] > row) {
        ++column;
    }
    return column;
}

/// @brief Take the columns a cell asks for from its first one, for the rows it spans: as many
///        of them as are free in its row
/// @return The columns it spans
int takeColumns(std::vector<int>& takenUntil, int row, int column, int rows, int columns)
{
    const size_t end = static_cast<size_t>(column) + static_cast<size_t>(columns);
    if (takenUntil.size() < end) {
        takenUntil.resize(end, 0);
    }
    for (int free = 1; free < columns; ++free) {
        if (takenUntil[static_cast<size_t>(column) + static_cast<size_t>(free)] > row) {
            columns = free;
            break;
        }
    }
    for (int taken = column; taken < column + columns; ++taken) {
        takenUntil[static_cast<size_t>(taken)] = row + rows;
    }
    return columns;
}

}  // anonymous namespace

KmlDocumentModel::BlockElement KmlDocumentModel::openTable(QXmlStreamReader& reader,
                                                          TextReading& text)
{
    if (text.inCell) {
        reader.readNext();
        return InnerTableElement{};  // inside a cell: its cells' paragraphs are the cell's
    }
    text.table = TableReading();
    text.table.index = static_cast<int>(m_tables.size());
    text.table.shape.properties = tablePropertiesOfKml(reader.attributes());
    reader.readNext();
    return RowsElement{.table = true};
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     const RowsElement& rows)
{
    if (!toNextElement(reader)) {
        readEnd(reader);
        if (rows.table) {
            endTable(text);
        }
        return BlockStep::end();
    }
    TableReading& table = text.table;
    const QString child = reader.name().toString();
    if (child == QStringLiteral("tr")) {
        return BlockStep::into(openRow(reader, table));
    }
    if (child == QStringLiteral("colgroup") || child == QStringLiteral("thead") ||
        child == QStringLiteral("tbody") || child == QStringLiteral("tfoot")) {
        reader.readNext();
        return BlockStep::into(RowsElement{.table = false});  // its rows are the table's
    }
    if (child == QStringLiteral("col")) {
        if (const std::optional<double> width =
                columnWidthOf(reader.attributes().value(QStringLiteral("width")).toString())) {
            table.widths.push_back(*width);
        } else {
            table.knownWidths = false;
        }
    }
    skipElement(reader);
    return {};
}

void KmlDocumentModel::endTable(TextReading& text)
{
    TableReading table = std::exchange(text.table, TableReading());
    TableShape& shape = table.shape;
    if (shape.rows == 0 || shape.columns == 0) {
        return;  // without cells: no paragraphs either
    }
    // A cell spanning more rows than the table has spans those it has
    for (TableSpan& span : shape.spans) {
        span.rows = std::min(span.rows, shape.rows - span.row);
    }
    std::erase_if(shape.spans,
                  [](const TableSpan& span) { return span.rows <= 1 && span.columns <= 1; });
    shape.columnWidths = columnWidthsInPercent(table.widths, table.knownWidths, shape.columns);
    m_tables.push_back(std::move(shape));
}

KmlDocumentModel::RowElement KmlDocumentModel::openRow(QXmlStreamReader& reader,
                                                       TableReading& table)
{
    const int row = table.shape.rows++;
    if (const TableRowProperties properties = rowPropertiesOfKml(reader.attributes());
        properties != TableRowProperties()) {
        table.shape.rowFormats.push_back({.row = row, .properties = properties});
    }
    table.headerCells = false;
    table.dataCells = false;
    reader.readNext();
    return RowElement{.row = row, .column = 0};
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     RowElement& row)
{
    if (!toNextElement(reader)) {
        readEnd(reader);
        endRow(text.table, row.row);
        return BlockStep::end();
    }
    if (reader.name() == u"td" || reader.name() == u"th") {
        return BlockStep::into(openCell(reader, text, row));
    }
    skipElement(reader);
    return {};
}

void KmlDocumentModel::endRow(TableReading& table, int row)
{
    if (row == table.shape.headerRows && !table.dataCells && (table.headerCells || row > 0)) {
        table.shape.headerRows = row + 1;
    }
}

KmlDocumentModel::CellElement KmlDocumentModel::openCell(QXmlStreamReader& reader,
                                                         TextReading& text, RowElement& row)
{
    // The cell goes in the first column the cells above do not span into, and spans the free
    // columns after it it asks for
    TableReading& table = text.table;
    const int column = firstFreeColumn(table.takenUntil, row.row, row.column);
    const QXmlStreamAttributes attrs = reader.attributes();
    const int rows = cellSpanOfKml(attrs, QStringLiteral("rowspan"));
    const int columns = takeColumns(table.takenUntil, row.row, column, rows,
                                    cellSpanOfKml(attrs, QStringLiteral("colspan")));
    if (rows > 1 || columns > 1) {
        table.shape.spans.push_back(
            {.row = row.row, .column = column, .rows = rows, .columns = columns});
    }
    table.shape.columns = std::max(table.shape.columns, column + columns);
    (reader.name() == u"th" ? table.headerCells : table.dataCells) = true;
    if (const TableCellProperties properties = cellPropertiesOfKml(attrs);
        properties != TableCellProperties()) {
        table.shape.cellFormats.push_back(
            {.row = row.row, .column = column, .properties = properties});
    }
    row.column = column + columns;

    text.inCell = true;
    CellElement cell{.tag = reader.name().toString(),
                     .place = {.table = table.index, .row = row.row, .column = column},
                     .firstParagraph = m_paragraphs.size()};
    reader.readNext();
    return cell;
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     const CellElement& cell)
{
    if (!readCellText(reader, cell.tag)) {
        return readBlockInCell(reader, text);
    }
    endCell(text, cell);
    return BlockStep::end();
}

bool KmlDocumentModel::readCellText(QXmlStreamReader& reader, const QString& tag)
{
    Paragraph loose;
    const bool ended = parseInlineContent(reader, loose, QTextCharFormat(), tag, true);
    trimIndentation(loose);
    trimLeadingIndentation(loose);
    if (!loose.text.trimmed().isEmpty() || !loose.startAnnotations.isEmpty()) {
        m_paragraphs.push_back(std::move(loose));
    }
    return ended;
}

KmlDocumentModel::BlockStep KmlDocumentModel::readBlockInCell(QXmlStreamReader& reader,
                                                              TextReading& text)
{
    const QStringView child = reader.name();
    if (child == QStringLiteral("ol") || child == QStringLiteral("ul")) {
        return BlockStep::into(openList(reader, text));
    }
    if (child == QStringLiteral("table")) {
        return BlockStep::into(openTable(reader, text));
    }
    Paragraph para;
    parseParagraphElement(reader, para);
    m_paragraphs.push_back(std::move(para));
    return {};
}

void KmlDocumentModel::endCell(TextReading& text, const CellElement& cell)
{
    if (m_paragraphs.size() == cell.firstParagraph) {
        m_paragraphs.emplace_back();  // an empty cell has an empty paragraph
    }
    for (Paragraph& para : std::span(m_paragraphs).subspan(cell.firstParagraph)) {
        para.cell = cell.place;
    }
    text.inCell = false;
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader,
                                                     TextReading& /*text*/,
                                                     const InnerTableElement& /*element*/)
{
    if (!toNextElement(reader)) {
        readEnd(reader);
        return BlockStep::end();
    }
    const QString child = reader.name().toString();
    if (child == QStringLiteral("td") || child == QStringLiteral("th")) {
        reader.readNext();
        return BlockStep::into(InnerCellElement{.tag = child});
    }
    if (child == QStringLiteral("tr") || child == QStringLiteral("thead") ||
        child == QStringLiteral("tbody") || child == QStringLiteral("tfoot") ||
        child == QStringLiteral("table")) {
        reader.readNext();
        return BlockStep::into(InnerTableElement{});
    }
    skipElement(reader);
    return {};
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     const InnerCellElement& cell)
{
    if (!readCellText(reader, cell.tag)) {
        return readBlockInCell(reader, text);
    }
    return BlockStep::end();
}

}  // namespace kalahari::editor
