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

void KmlDocumentModel::parseTable(QXmlStreamReader& reader)
{
    TableReading table;
    table.index = static_cast<int>(m_tables.size());
    table.shape.properties = tablePropertiesOfKml(reader.attributes());
    parseTableRows(reader, table);

    TableShape& shape = table.shape;
    if (shape.rows == 0 || shape.columns == 0) {
        return;  // without cells: no paragraphs either
    }
    // A cell spanning more rows than the table has spans those it has
    for (TableSpan& span : shape.spans) {
        span.rows = std::min(span.rows, shape.rows - span.row);
    }
    shape.spans.erase(std::remove_if(shape.spans.begin(), shape.spans.end(),
                                     [](const TableSpan& span) {
                                         return span.rows <= 1 && span.columns <= 1;
                                     }),
                      shape.spans.end());
    shape.columnWidths = columnWidthsInPercent(table.widths, table.knownWidths, shape.columns);
    m_tables.push_back(std::move(shape));
}

void KmlDocumentModel::parseTableRows(QXmlStreamReader& reader, TableReading& table)
{
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();  // the element's own: its children are read whole
            return;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QString child = reader.name().toString();
        if (child == QStringLiteral("tr")) {
            parseTableRow(reader, table);
        } else if (child == QStringLiteral("col")) {
            const auto width = columnWidthOf(reader.attributes().value(QStringLiteral("width")).toString());
            if (width) {
                table.widths.push_back(*width);
            } else {
                table.knownWidths = false;
            }
            reader.skipCurrentElement();
            reader.readNext();
        } else if (child == QStringLiteral("colgroup") || child == QStringLiteral("thead") ||
                   child == QStringLiteral("tbody") || child == QStringLiteral("tfoot")) {
            parseTableRows(reader, table);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }
}

void KmlDocumentModel::parseTableRow(QXmlStreamReader& reader, TableReading& table)
{
    const int row = table.shape.rows++;
    if (const TableRowProperties properties = rowPropertiesOfKml(reader.attributes());
        properties != TableRowProperties()) {
        table.shape.rowFormats.push_back({row, properties});
    }
    table.headerCells = false;
    table.dataCells = false;
    int column = 0;
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();  // the row's own: its cells are read whole
            break;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
        } else if (reader.name() == u"td" || reader.name() == u"th") {
            column = parseTableCell(reader, table, row, column);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }

    // The first rows of header cells only are the table's header, with a row the cells of
    // the header span whole
    if (row == table.shape.headerRows && !table.dataCells && (table.headerCells || row > 0)) {
        table.shape.headerRows = row + 1;
    }
}

int KmlDocumentModel::parseTableCell(QXmlStreamReader& reader, TableReading& table, int row,
                                     int column)
{
    // The cell goes in the first column the cells above do not span into, and spans the free
    // columns after it it asks for
    column = firstFreeColumn(table.takenUntil, row, column);
    const QXmlStreamAttributes attrs = reader.attributes();
    const int rows = cellSpanOfKml(attrs, QStringLiteral("rowspan"));
    const int columns = takeColumns(table.takenUntil, row, column, rows,
                                    cellSpanOfKml(attrs, QStringLiteral("colspan")));
    if (rows > 1 || columns > 1) {
        table.shape.spans.push_back({row, column, rows, columns});
    }
    table.shape.columns = std::max(table.shape.columns, column + columns);
    (reader.name() == u"th" ? table.headerCells : table.dataCells) = true;
    if (const TableCellProperties properties = cellPropertiesOfKml(attrs);
        properties != TableCellProperties()) {
        table.shape.cellFormats.push_back({row, column, properties});
    }

    // An empty cell has an empty paragraph
    const size_t before = m_paragraphs.size();
    const TableCellPlace place{table.index, row, column};
    parseCellContent(reader, place);
    if (m_paragraphs.size() == before) {
        Paragraph empty;
        empty.cell = place;
        m_paragraphs.push_back(std::move(empty));
    }
    return column + columns;
}

void KmlDocumentModel::parseCellContent(QXmlStreamReader& reader, const TableCellPlace& place)
{
    const QString tag = reader.name().toString();
    reader.readNext();
    for (;;) {
        // Text outside a paragraph (between its paragraphs: the indentation of the KML)
        Paragraph loose;
        const bool ended = parseInlineContent(reader, loose, QTextCharFormat(), tag, true);
        trimIndentation(loose);
        trimLeadingIndentation(loose);
        if (!loose.text.trimmed().isEmpty() || !loose.startAnnotations.isEmpty()) {
            loose.cell = place;
            m_paragraphs.push_back(std::move(loose));
        }
        if (ended) {
            return;
        }

        const QString child = reader.name().toString();
        const size_t first = m_paragraphs.size();
        if (child == QStringLiteral("ol") || child == QStringLiteral("ul")) {
            parseTopLevelList(reader);
        } else if (child == QStringLiteral("table")) {
            flattenInnerTable(reader, place);
        } else {
            Paragraph para;
            parseParagraphElement(reader, para);
            m_paragraphs.push_back(std::move(para));
        }
        for (size_t index = first; index < m_paragraphs.size(); ++index) {
            m_paragraphs[index].cell = place;
        }
    }
}

void KmlDocumentModel::flattenInnerTable(QXmlStreamReader& reader, const TableCellPlace& place)
{
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();
            return;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QString child = reader.name().toString();
        if (child == QStringLiteral("td") || child == QStringLiteral("th")) {
            parseCellContent(reader, place);
        } else if (child == QStringLiteral("tr") || child == QStringLiteral("thead") ||
                   child == QStringLiteral("tbody") || child == QStringLiteral("tfoot") ||
                   child == QStringLiteral("table")) {
            flattenInnerTable(reader, place);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }
}

}  // namespace kalahari::editor
