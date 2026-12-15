// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_tables.cpp
/// @brief Export to a Word document: the tables of the texts – their widths, places, borders
///        and columns, their rows and the cells with their paragraphs

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_units.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/text_tables.h>

#include <QLatin1String>
#include <QString>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace kalahari::editor::exporting::docx {

using editor::docx::TWIPS_PER_POINT;

namespace {

/// The widths of the borders of a table in eighths of a point, from a quarter of a point to
/// twelve points (Word's limits)
constexpr double EIGHTHS_PER_POINT = 8.0;
constexpr int THINNEST_BORDER = 2;
constexpr int THICKEST_BORDER = 96;

/// The margins of a cell on its sides, as the style Normal Table sets them (twips)
constexpr double CELL_MARGIN_TWIPS = 108.0;

/// A line of the borders as WordprocessingML names it
QString borderLineValue(BorderStyle style) {
    switch (style) {
        case BorderStyle::Dashed: return QStringLiteral("dashed");
        case BorderStyle::Dotted: return QStringLiteral("dotted");
        case BorderStyle::Double: return QStringLiteral("double");
        case BorderStyle::Solid: break;
    }
    return QStringLiteral("single");
}

/// The borders of a table: the lines it has drawn, the others none
QString bordersElement(const TableBorders& borders) {
    const QString line = borderLineValue(borders.style);
    const QString size = number(std::clamp(
        static_cast<int>(std::lround(borders.width * EIGHTHS_PER_POINT)), THINNEST_BORDER,
        THICKEST_BORDER));
    const QString color =
        borders.color.isValid() ? colorValue(borders.color) : QStringLiteral("auto");
    const auto border = [&](const char* name, TableBorderLine flag) {
        if (!borders.has(flag)) {
            return QStringLiteral("<w:") + QLatin1String(name) + QStringLiteral(" w:val=\"nil\"/>");
        }
        return QStringLiteral("<w:") + QLatin1String(name) + attribute("w:val", line) +
               attribute("w:sz", size) + QStringLiteral(" w:space=\"0\"") +
               attribute("w:color", color) + QStringLiteral("/>");
    };
    return QStringLiteral("<w:tblBorders>") + border("top", BORDER_TOP) +
           border("left", BORDER_LEFT) + border("bottom", BORDER_BOTTOM) +
           border("right", BORDER_RIGHT) + border("insideH", BORDER_ROWS) +
           border("insideV", BORDER_COLUMNS) + QStringLiteral("</w:tblBorders>");
}

/// The properties of a table: its width, its place, its borders, its columns fixed
QString tableProperties(const TableProperties& properties, double width) {
    QString xml = QStringLiteral("<w:tblPr><w:tblW") + attribute("w:w", number(twips(width))) +
                  QStringLiteral(" w:type=\"dxa\"/>");
    switch (properties.alignment) {
        case TableAlignment::Center:
            xml += valueElement("jc", QStringLiteral("center"));
            break;
        case TableAlignment::Right:
            xml += valueElement("jc", QStringLiteral("right"));
            break;
        case TableAlignment::Left:
            if (properties.indent != 0.0) {
                xml += QStringLiteral("<w:tblInd") +
                       attribute("w:w", number(twips(properties.indent))) +
                       QStringLiteral(" w:type=\"dxa\"/>");
            }
            break;
    }
    return xml + bordersElement(properties.borders) +
           QStringLiteral("<w:tblLayout w:type=\"fixed\"/><w:tblLook w:val=\"0000\" "
                          "w:firstRow=\"0\" w:lastRow=\"0\" w:firstColumn=\"0\" "
                          "w:lastColumn=\"0\" w:noHBand=\"1\" w:noVBand=\"1\"/></w:tblPr>");
}

/// The grid of a table: the widths of its columns
QString gridElement(const std::vector<double>& columns) {
    QString xml = QStringLiteral("<w:tblGrid>");
    for (const double column : columns) {
        xml += QStringLiteral("<w:gridCol") + attribute("w:w", number(twips(column))) +
               QStringLiteral("/>");
    }
    return xml + QStringLiteral("</w:tblGrid>");
}

/// The properties of a row: whether it may split between pages, its least height, whether it
/// repeats as a header; empty without any
QString rowProperties(const TableRowProperties& properties, bool header) {
    QString trPr;
    if (!properties.allowSplit) {
        trPr += QStringLiteral("<w:cantSplit/>");
    }
    if (properties.minHeight > 0.0) {
        trPr += QStringLiteral("<w:trHeight") +
                attribute("w:val", number(twips(properties.minHeight))) +
                QStringLiteral(" w:hRule=\"atLeast\"/>");
    }
    if (header) {
        trPr += QStringLiteral("<w:tblHeader/>");
    }
    return trPr.isEmpty() ? QString()
                          : QStringLiteral("<w:trPr>") + trPr + QStringLiteral("</w:trPr>");
}

/// The width of a cell in points: of the columns it spans
double cellWidth(const QTextTableCell& cell, const std::vector<double>& columns) {
    const auto first = static_cast<size_t>(cell.column());
    const size_t last = std::min(columns.size(), first + static_cast<size_t>(std::max(1, cell.columnSpan())));
    double width = 0.0;
    for (size_t column = first; column < last; ++column) {
        width += columns.at(column);
    }
    return width;
}

/// The properties of a cell in @p row: its width, the columns and rows it spans (a cell below
/// the first row of a cell goes on with it), its background and where its text is
QString cellProperties(const QTextTableCell& cell, int row, double width) {
    QString tcPr = QStringLiteral("<w:tcW") + attribute("w:w", number(twips(width))) +
                   QStringLiteral(" w:type=\"dxa\"/>");
    if (const int span = cell.columnSpan(); span > 1) {
        tcPr += valueElement("gridSpan", number(span));
    }
    if (cell.rowSpan() > 1) {
        tcPr += cell.row() != row ? QStringLiteral("<w:vMerge/>")
                                  : QStringLiteral("<w:vMerge w:val=\"restart\"/>");
    }
    const TableCellProperties properties = cellPropertiesOf(cell);
    if (properties.background.isValid() && properties.background.alpha() > 0) {
        tcPr += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\"") +
                attribute("w:fill", colorValue(properties.background)) + QStringLiteral("/>");
    }
    if (properties.alignment == CellAlignment::Middle) {
        tcPr += valueElement("vAlign", QStringLiteral("center"));
    } else if (properties.alignment == CellAlignment::Bottom) {
        tcPr += valueElement("vAlign", QStringLiteral("bottom"));
    }
    return QStringLiteral("<w:tcPr>") + tcPr + QStringLiteral("</w:tcPr>");
}

}  // namespace

void DocxWriter::writeTable(const ExportText& text, size_t item, QTextTable& table) {
    if (m_pageBreakPending) {
        // A table cannot start a page itself: a paragraph with the page break before it
        m_pageBreakPending = false;
        appendParagraph(QString(), PAGE_BREAK_RUN, true);
    }
    const TableShape shape = tableShapeOf(table);
    const double width = tableWidthPoints(shape, m_textWidth);
    const std::vector<double> columns = columnWidthsPoints(shape, width);
    m_body += QStringLiteral("<w:tbl>") + tableProperties(shape.properties, width) +
              gridElement(columns);
    for (int row = 0; row < shape.rows; ++row) {
        m_body += QStringLiteral("<w:tr>") +
                  rowProperties(rowPropertiesOf(table, row), row < shape.headerRows);
        for (int column = 0; column < shape.columns;) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (!cell.isValid()) {
                ++column;
                continue;
            }
            const double cellPoints = cellWidth(cell, columns);
            m_body += QStringLiteral("<w:tc>") + cellProperties(cell, row, cellPoints);
            if (cell.row() == row) {
                writeCell(text, item, cell, cellPoints);
            } else {
                m_body += QStringLiteral("<w:p/>");  // the rows below the first of a cell
            }
            m_body += QStringLiteral("</w:tc>");
            column = cell.column() + std::max(1, cell.columnSpan());
        }
        m_body += QStringLiteral("</w:tr>");
    }
    m_body += QStringLiteral("</w:tbl>");
    m_lastIsParagraph = false;
}

void DocxWriter::writeCell(const ExportText& text, size_t item, const QTextTableCell& cell,
                           double width) {
    // The paragraphs and objects of the cell in its width without its margins
    const double lineWidth = std::max(1.0, width - (2 * CELL_MARGIN_TWIPS / TWIPS_PER_POINT));
    const QTextDocument& document = text.document();
    const int last = document.findBlock(cell.lastPosition()).blockNumber();
    for (QTextBlock block = document.findBlock(cell.firstPosition());
         block.isValid() && block.blockNumber() <= last; block = block.next()) {
        writeBlock(text, item, block, lineWidth, false);
    }
}

}  // namespace kalahari::editor::exporting::docx
