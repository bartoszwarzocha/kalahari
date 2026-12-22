// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_tables.cpp
/// @brief Import of RTF: the tables, of the definitions of their rows and cells

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/detail/word_units.h"

#include <QByteArray>
#include <QLatin1Char>
#include <QLatin1String>

#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

bool RtfReader::handleTableWord(const QByteArray& word, std::optional<int> parameter) {
    if (handleDefinitionWord(word)) {
        return true;
    }
    if (word == "intbl") {
        state().paragraph.inTable = true;
    } else if (word == "cell") {
        endCell();
    } else if (word == "nestcell") {
        addTab();
    } else if (word == "row") {
        endRow();
    } else if (word == "nestrow") {
        endParagraph();
    } else if (parameter) {
        return handleTableValue(word, *parameter);
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handleDefinitionWord(const QByteArray& word) {
    CellDefinition& cell = m_row.next;
    if (word == "trowd") {
        m_row = RowDefinition();
    } else if (word == "trhdr") {
        m_row.header = true;
    } else if (word == "trqc") {
        m_row.align = QStringLiteral("center");
    } else if (word == "trqr") {
        m_row.align = QStringLiteral("right");
    } else if (word == "clmrg") {
        cell.merged = true;
    } else if (word == "clvmgf") {
        cell.verticalFirst = true;
    } else if (word == "clvmrg") {
        cell.verticalMerged = true;
    } else if (word == "clvertalc") {
        cell.valign = QStringLiteral("middle");
    } else if (word == "clvertalb") {
        cell.valign = QStringLiteral("bottom");
    } else {
        return false;
    }
    return true;
}

bool RtfReader::handleTableValue(const QByteArray& word, int value) {
    if (word == "trleft") {
        m_row.left = value;
    } else if (word == "trrh") {
        m_row.height = std::abs(value) / TWIPS_PER_POINT;
    } else if (word == "clcbpat") {
        m_row.next.background = m_colors.value(value);
    } else if (word == "cellx") {
        m_row.next.right = value;
        m_row.cells.push_back(std::exchange(m_row.next, CellDefinition()));
    } else if (word == "itap") {
        if (value > 0) {
            state().paragraph.inTable = true;
        }
    } else {
        return false;
    }
    return true;
}

void RtfReader::endCell() {
    if (m_sinks.size() > 1) {
        addTab();
        return;
    }
    if (!sink().paragraph.runs.empty() || m_cell.blocks.empty()) {
        m_cell.blocks.push_back(finishParagraph(state().paragraph));
    }
    m_rowCells.push_back(std::exchange(m_cell, ImportCell()));
}

void RtfReader::endRow() {
    if (m_sinks.size() > 1) {
        endParagraph();
        return;
    }
    if (!sink().paragraph.runs.empty()) {
        endCell();
    }
    if (!m_rowCells.empty()) {
        finishRow();
    }
}

void RtfReader::finishRow() {
    if (!m_table) {
        m_table = std::make_shared<ImportTable>();
        m_table->align = m_row.align;
    }
    ImportRow row;
    row.header = m_row.header;
    row.height = m_row.height;
    const size_t rowIndex = m_table->rows.size();
    for (size_t column = 0; column < m_rowCells.size(); ++column) {
        const CellDefinition definition =
            column < m_row.cells.size() ? m_row.cells[column] : CellDefinition();
        if (definition.merged && !row.cells.empty()) {
            ++row.cells.back().columnSpan;
            continue;
        }
        const auto above = m_verticalStarts.find(column);
        if (definition.verticalMerged && above != m_verticalStarts.end()) {
            ++m_table->rows[above->second.first].cells[above->second.second].rowSpan;
            continue;
        }
        if (definition.verticalFirst) {
            m_verticalStarts[column] = {rowIndex, row.cells.size()};
        } else {
            m_verticalStarts.erase(column);
        }
        ImportCell cell = std::move(m_rowCells[column]);
        cell.background = definition.background;
        cell.valign = definition.valign;
        row.cells.push_back(std::move(cell));
    }
    m_rowCells.clear();
    if (m_row.cells.size() > m_table->columns.size()) {
        m_table->columns = columnsOf(m_row);
    }
    m_table->rows.push_back(std::move(row));
}

std::vector<double> RtfReader::columnsOf(const RowDefinition& row) {
    std::vector<double> columns;
    int left = row.left;
    for (const CellDefinition& cell : row.cells) {
        if (cell.right <= left) {
            return {};
        }
        columns.push_back(cell.right - left);
        left = cell.right;
    }
    return columns;
}

void RtfReader::flushTable() {
    if (!m_cell.blocks.empty()) {
        m_rowCells.push_back(std::exchange(m_cell, ImportCell()));
    }
    if (!m_rowCells.empty()) {
        finishRow();
    }
    if (!m_table) {
        return;
    }
    ImportBlock block;
    block.kind = ImportBlock::Kind::Table;
    block.table = std::move(m_table);
    m_table.reset();
    m_verticalStarts.clear();
    m_document.blocks.push_back(std::move(block));
}

}  // namespace kalahari::editor::rtf
