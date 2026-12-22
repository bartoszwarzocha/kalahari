// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_tables.cpp
/// @brief Import of a Word document (DOCX): its tables, their rows, cells and merges

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/detail/word_units.h>

#include <QLatin1String>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// Whether the elements under an element of a table go on in the table: a content control
bool isContentControl(const Node& node) {
    return node.is("sdt"_L1) || node.is("sdtContent"_L1) || node.is("customXml"_L1);
}

/// The alignment of a table of its w:jc: "center", "right"; empty: left
QString tableAlignmentOf(const QString& jc) {
    if (jc == QLatin1String("center")) {
        return QStringLiteral("center");
    }
    if (jc == QLatin1String("right") || jc == QLatin1String("end")) {
        return QStringLiteral("right");
    }
    return {};
}

/// The vertical alignment of a cell of its w:vAlign: "middle", "bottom"; empty: top
QString cellAlignmentOf(const QString& vAlign) {
    if (vAlign == QLatin1String("center")) {
        return QStringLiteral("middle");
    }
    if (vAlign == QLatin1String("bottom")) {
        return QStringLiteral("bottom");
    }
    return {};
}

/// A cell of its w:tcPr (nullptr: none): its span, its background and its alignment
ImportCell cellOf(const Node* properties) {
    ImportCell cell;
    if (properties == nullptr) {
        return cell;
    }
    cell.columnSpan = std::max(1, properties->value("gridSpan"_L1).toInt());
    if (const Node* shading = properties->child("shd"_L1)) {
        if (const QString fill = colorOf(shading->attr("fill"_L1));
            fill != QLatin1String("#ffffff")) {
            cell.background = fill;
        }
    }
    cell.valign = cellAlignmentOf(properties->value("vAlign"_L1));
    return cell;
}

/// The vertical merge of a cell of its w:tcPr (nullptr: none): the w:val of its w:vMerge
/// ("restart" starts a merge, else it goes on); std::nullopt: none
std::optional<QString> verticalMergeOf(const Node* properties) {
    const Node* vertical = properties != nullptr ? properties->child("vMerge"_L1) : nullptr;
    return vertical != nullptr ? std::optional<QString>(vertical->attr("val"_L1)) : std::nullopt;
}

}  // namespace

std::vector<const Node*> tableRowsOf(const Node& table) {
    return elementsOf(table, "tr"_L1, isContentControl);
}

std::vector<const Node*> rowCellsOf(const Node& row) {
    return elementsOf(row, "tc"_L1, isContentControl);
}

TableBuilder::TableBuilder(const Node& table) : m_table(std::make_shared<ImportTable>()) {
    if (const Node* properties = table.child("tblPr"_L1)) {
        m_table->align = tableAlignmentOf(properties->value("jc"_L1));
    }
    if (const Node* grid = table.child("tblGrid"_L1)) {
        for (const Node& column : grid->children) {
            if (column.is("gridCol"_L1)) {
                m_table->columns.push_back(numberOf(column.attr("w"_L1)).value_or(0.0));
            }
        }
    }
}

void TableBuilder::startRow(const Node& row) {
    ImportRow result;
    if (const Node* properties = row.child("trPr"_L1)) {
        result.header = isOn(properties->child("tblHeader"_L1));
        if (const Node* height = properties->child("trHeight"_L1)) {
            result.height = numberOf(height->attr("val"_L1)).value_or(0.0) / TWIPS_PER_POINT;
        }
    }
    m_table->rows.push_back(std::move(result));
    m_column = 0;
}

ImportCell* TableBuilder::addCell(const Node& cell) {
    const Node* properties = cell.child("tcPr"_L1);
    ImportCell result = cellOf(properties);
    const std::optional<QString> merge = verticalMergeOf(properties);
    const int column = m_column;
    const int span = result.columnSpan;
    m_column += span;
    if (std::cmp_less(m_merges.size(), m_column)) {
        m_merges.resize(static_cast<size_t>(m_column), {-1, -1});
    }
    if (merge && *merge != QLatin1String("restart")) {
        // A cell that goes on the merge above it
        if (const auto [startRow, startCell] = m_merges.at(static_cast<size_t>(column));
            startRow >= 0) {
            ++m_table->rows.at(static_cast<size_t>(startRow))
                  .cells.at(static_cast<size_t>(startCell))
                  .rowSpan;
            return nullptr;
        }
    }
    ImportRow& row = m_table->rows.back();
    const int rowIndex = static_cast<int>(m_table->rows.size()) - 1;
    const auto start = merge ? std::pair(rowIndex, static_cast<int>(row.cells.size()))
                             : std::pair(-1, -1);
    std::fill_n(std::next(m_merges.begin(), column), span, start);
    row.cells.push_back(std::move(result));
    return &row.cells.back();
}

ImportBlock TableBuilder::block() {
    // Only the first rows are header rows
    bool header = true;
    for (ImportRow& row : m_table->rows) {
        header = header && row.header;
        row.header = header;
    }
    ImportBlock block;
    block.kind = ImportBlock::Kind::Table;
    block.table = std::move(m_table);
    return block;
}

}  // namespace kalahari::editor::docx
