// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_tables.cpp
/// @brief KalahariTextDocumentLayout: tables (their columns, rows and cells, and the
///        header rows repeated on each page)

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFontMetricsF>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::bandBlocks;
using layout::tableBand;

namespace {

/// The narrowest a table gets: so many paddings of its cells for each column (pixels)
constexpr qreal MIN_COLUMN_PADDINGS = 3.0;

/// Space between the edges of a cell and its text, in lines of the document font
constexpr qreal CELL_PADDING_LINES = 0.25;

/// The least space between the edges of a cell and its text (pixels)
constexpr qreal MIN_CELL_PADDING = 2.0;

/// Rows [firstRow, lastRow] of a table with the rows their cells span: no cell spans into
/// them from the other rows
std::pair<int, int> spannedRows(const QTextTable& table, int firstRow, int lastRow) {
    const int rows = table.rows();
    for (bool grown = true; grown;) {
        grown = false;
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell top = table.cellAt(firstRow, column);
            if (top.isValid() && top.row() < firstRow) {
                firstRow = top.row();
                grown = true;
            }
            const QTextTableCell bottom = table.cellAt(lastRow, column);
            const int end = bottom.isValid() ? std::min(bottom.row() + bottom.rowSpan(), rows) - 1 : lastRow;
            if (end > lastRow) {
                lastRow = end;
                grown = true;
            }
        }
    }
    return {firstRow, lastRow};
}

/// The last row of the head of a table: its header rows with the first row below them,
/// and the rows their cells span; -1 for a table without header rows
int headEndOf(const QTextTable& table) {
    const int rows = table.rows();
    const int headerRows = std::clamp(table.format().headerRowCount(), 0, rows);
    return headerRows > 0 ? spannedRows(table, 0, std::min(headerRows, rows - 1)).second : -1;
}

/// Where a table starts in the text's width and how wide it is
struct TablePlace {
    qreal left = 0.0;
    qreal width = 0.0;
};

/// A table's place in a text @p textWidth wide: never wider than the text, never narrower
/// than @p narrowest; its points shown as the style's points are (@p pixels each)
TablePlace tablePlace(const TableProperties& properties, qreal textWidth, qreal narrowest,
                      qreal pixels) {
    const qreal indent =
        properties.alignment == TableAlignment::Left
            ? std::clamp(std::round(properties.indent * pixels), 0.0, textWidth - narrowest)
            : 0.0;
    const qreal width = std::clamp(properties.width ? std::round(*properties.width * pixels)
                                                    : textWidth - indent,
                                   narrowest, textWidth - indent);
    switch (properties.alignment) {
        case TableAlignment::Center: return {.left = std::round((textWidth - width) / 2), .width = width};
        case TableAlignment::Right: return {.left = textWidth - width, .width = width};
        case TableAlignment::Left: break;
    }
    return {.left = indent, .width = width};
}

/// The shares of a table's columns in its width: the widths of its format in percent, else
/// equal ones
std::vector<qreal> columnShares(const QTextTable& table, int columns) {
    std::vector<qreal> shares;
    const QList<QTextLength> widths = table.format().columnWidthConstraints();
    if (widths.size() == columns) {
        for (const QTextLength& length : widths) {
            if (length.type() != QTextLength::PercentageLength || length.rawValue() <= 0) {
                break;
            }
            shares.push_back(length.rawValue());
        }
    }
    if (shares.size() != static_cast<size_t>(columns)) {
        shares.assign(static_cast<size_t>(columns), 1.0);
    }
    return shares;
}

}  // anonymous namespace

/// The rows [firstRow, lastRow] of a table while layoutTable() lays them out: each cell's
/// paragraphs one below another on the cell's width; a row as high as its highest cell, or
/// as its least height, a cell spanning rows makes the last of them higher when they are
/// too low
struct KalahariTextDocumentLayout::TablePass {
    /// A cell laid out: the rows it spans, its blocks (indices of blocks) and its height
    struct Cell {
        int row = 0;
        int rows = 1;
        int firstIndex = 0;
        int lastIndex = -1;
        qreal height = 0;
        CellAlignment alignment = CellAlignment::Top;
    };

    bool estimate = false;    ///< layoutTable()'s
    bool keepGlyphs = false;  ///< layoutTable()'s
    int firstRow = 0;
    int lastRow = -1;
    int firstNumber = 0;  ///< The number of the first block of the rows
    std::vector<TableBlockLayout> blocks;
    std::vector<qreal> edges;  ///< tableColumnEdges()
    qreal padding = 0;         ///< cellPadding()
    std::vector<qreal> rowHeights;
    std::vector<int> firstOfRow;    ///< Index of a row's first block (-1: none)
    std::vector<int> lastOfRow;     ///< and of its last one
    std::vector<qreal> firstLines;  ///< The space a row's first lines need
    std::vector<TableRowProperties> rowProperties;
    std::vector<Cell> cells;

    /// Room for the table's rows
    void setRowCount(int rows);

    /// Lay out (or estimate) the cells starting in a row
    void layOutRow(const KalahariTextDocumentLayout& layout, const QTextTable& table, int row);

    /// Lay out (or estimate) the blocks of a cell spanning @p rows rows
    void layOutCell(const KalahariTextDocumentLayout& layout, const QTextTableCell& cell,
                    int rows);

    /// The height of rows [first, end)
    [[nodiscard]] qreal rowsHeight(int first, int end) const;

    /// A cell spanning rows makes the last of them higher when they are too low
    void growSpannedRows();

    /// A cell's text in the middle or at the bottom of its rows: its lines lower
    void alignCells(const QTextDocument& doc);

    /// A cell's lines @p shift lower
    void shiftCell(const QTextDocument& doc, const Cell& cell, qreal shift);

    /// A row's height goes to its last block, and the rows after it without blocks of their
    /// own (covered whole by cells spanning from above) with it
    void giveRowHeights();

    /// What the rows' first blocks keep with them on a page: a header row the rows below it
    /// in the head and the first row of the body, a row of the body itself (and the header
    /// repeated above it, @p header high)
    void setLeads(int headerRows, qreal header);
};

void KalahariTextDocumentLayout::TablePass::setRowCount(int rows) {
    const auto count = static_cast<size_t>(std::max(0, rows));
    rowHeights.assign(count, 0.0);
    firstOfRow.assign(count, -1);
    lastOfRow.assign(count, -1);
    firstLines.assign(count, 0.0);
    rowProperties.assign(count, TableRowProperties());
}

void KalahariTextDocumentLayout::TablePass::layOutRow(const KalahariTextDocumentLayout& layout,
                                                      const QTextTable& table, int row) {
    const auto index = static_cast<size_t>(row);
    rowProperties[index] = rowPropertiesOf(table, row);
    const auto columns = static_cast<int>(edges.size()) - 1;
    for (int column = 0; column < columns; ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (cell.row() == row && cell.column() == column) {
            layOutCell(layout, cell, std::min(cell.rowSpan(), table.rows() - row));
        }
    }
    const qreal least = std::round(rowProperties[index].minHeight * layout.packagePixels());
    rowHeights[index] = std::max(rowHeights[index], least);
}

void KalahariTextDocumentLayout::TablePass::layOutCell(const KalahariTextDocumentLayout& layout,
                                                       const QTextTableCell& cell, int rows) {
    const int row = cell.row();
    const auto rowIndex = static_cast<size_t>(row);
    const auto column = static_cast<size_t>(cell.column());
    const auto right = static_cast<size_t>(
        std::min(cell.column() + cell.columnSpan(), static_cast<int>(edges.size()) - 1));
    CellPlacement placement;
    placement.left = edges[column] + padding;
    placement.top = padding;
    placement.width = std::max<qreal>(1.0, edges[right] - edges[column] - (2 * padding));

    // The cell's text starts and ends at its padding: without the space above its first
    // paragraph and below its last one
    const QTextDocument* doc = layout.document();
    QTextBlock block = doc->findBlock(cell.firstPosition());
    const QTextBlock end = doc->findBlock(cell.lastPosition()).next();
    const BlockMetrics& firstMetrics = layout.blockMetrics(block);
    placement.top -= firstMetrics.spaceBefore;
    firstLines[rowIndex] =
        std::max(firstLines[rowIndex], (2 * padding) + firstMetrics.estimatedLineHeight);
    Cell laid{.row = row,
              .rows = rows,
              .firstIndex = block.blockNumber() - firstNumber,
              .lastIndex = -1,
              .height = 0,
              .alignment = cellPropertiesOf(cell).alignment};
    qreal spaceAfter = 0;
    for (; block.isValid() && block != end; block = block.next()) {
        const int index = block.blockNumber() - firstNumber;
        if (index < 0 || static_cast<size_t>(index) >= blocks.size()) {
            continue;
        }
        TableBlockLayout& entry = blocks[static_cast<size_t>(index)];
        const BlockMetrics& metrics = layout.blockMetrics(block);
        entry.flow.cellTop = placement.top;
        qreal extent = block.length();
        const qreal height =
            estimate ? layout.estimatedHeight(extent, metrics, placement.width)
                     : layout.layoutBlock(block, &extent, keepGlyphs, nullptr, &placement);
        entry.extent = extent;
        placement.top += height;
        spaceAfter = metrics.spaceAfter;
        if (firstOfRow[rowIndex] < 0) {
            firstOfRow[rowIndex] = index;
        }
        lastOfRow[rowIndex] = index;
        laid.lastIndex = index;
    }
    laid.height = placement.top - spaceAfter + padding;
    if (laid.rows <= 1) {
        rowHeights[rowIndex] = std::max(rowHeights[rowIndex], laid.height);
    }
    cells.push_back(laid);
}

qreal KalahariTextDocumentLayout::TablePass::rowsHeight(int first, int end) const {
    qreal height = 0;
    for (int row = first; row < end; ++row) {
        height += rowHeights[static_cast<size_t>(row)];
    }
    return height;
}

void KalahariTextDocumentLayout::TablePass::growSpannedRows() {
    for (const Cell& cell : cells) {
        if (cell.rows <= 1) {
            continue;
        }
        const qreal height = rowsHeight(cell.row, cell.row + cell.rows);
        if (height < cell.height) {
            rowHeights[static_cast<size_t>(cell.row + cell.rows - 1)] += cell.height - height;
        }
    }
}

void KalahariTextDocumentLayout::TablePass::alignCells(const QTextDocument& doc) {
    for (const Cell& cell : cells) {
        if (cell.alignment == CellAlignment::Top || cell.lastIndex < cell.firstIndex) {
            continue;
        }
        const qreal room = rowsHeight(cell.row, cell.row + cell.rows) - cell.height;
        const qreal shift = std::round(cell.alignment == CellAlignment::Middle ? room / 2 : room);
        if (shift > 0) {
            shiftCell(doc, cell, shift);
        }
    }
}

void KalahariTextDocumentLayout::TablePass::shiftCell(const QTextDocument& doc, const Cell& cell,
                                                      qreal shift) {
    QTextBlock block = doc.findBlockByNumber(firstNumber + cell.firstIndex);
    for (int index = cell.firstIndex; index <= cell.lastIndex && block.isValid();
         ++index, block = block.next()) {
        blocks[static_cast<size_t>(index)].flow.cellTop += shift;
        const QTextLayout* lines = estimate ? nullptr : block.layout();
        for (int i = 0; lines != nullptr && i < lines->lineCount(); ++i) {
            QTextLine line = lines->lineAt(i);
            line.setPosition(line.position() + QPointF(0.0, shift));
        }
    }
}

void KalahariTextDocumentLayout::TablePass::giveRowHeights() {
    int unit = -1;
    for (int row = firstRow; row <= lastRow; ++row) {
        const auto index = static_cast<size_t>(row);
        if (firstOfRow[index] >= 0) {
            unit = row;
            FlowEntry& flow = blocks[static_cast<size_t>(firstOfRow[index])].flow;
            flow.flags |= FLOW_ROW_START;
            if (rowProperties[index].allowSplit) {
                flow.flags |= FLOW_ROW_SPLIT;
            }
            flow.estimatedLineHeight = firstLines[index];
        }
        if (unit >= 0) {
            blocks[static_cast<size_t>(lastOfRow[static_cast<size_t>(unit)])].height +=
                rowHeights[index];
        }
    }
}

void KalahariTextDocumentLayout::TablePass::setLeads(int headerRows, qreal header) {
    const auto rows = static_cast<int>(rowHeights.size());
    const qreal firstBody = headerRows < rows ? rowHeights[static_cast<size_t>(headerRows)] : 0.0;
    for (int row = firstRow; row <= lastRow; ++row) {
        const int index = firstOfRow[static_cast<size_t>(row)];
        if (index < 0) {
            continue;
        }
        FlowEntry& flow = blocks[static_cast<size_t>(index)].flow;
        if (row < headerRows) {
            // The space a row takes is what keeps a heading above the table with it
            flow.lead = firstBody + rowsHeight(row, headerRows);
        } else {
            flow.lead = blocks[static_cast<size_t>(lastOfRow[static_cast<size_t>(row)])].height;
            flow.header = header;
        }
    }
}

std::pair<int, int> layout::tableBand(const QTextTable& table, int firstRow, int lastRow) {
    const int rows = table.rows();
    if (rows <= 0) {
        return {0, -1};
    }
    firstRow = std::clamp(firstRow, 0, rows - 1);
    lastRow = std::clamp(lastRow, firstRow, rows - 1);
    auto band = spannedRows(table, firstRow, lastRow);
    if (const int headEnd = headEndOf(table); headEnd >= 0 && band.first <= headEnd + 1) {
        band = {0, std::max(band.second, headEnd)};
    }
    return band;
}

std::pair<QTextBlock, QTextBlock> layout::bandBlocks(const QTextTable& table, int firstRow, int lastRow) {
    const QTextDocument* doc = table.document();
    const QTextBlock first = doc->findBlock(table.cellAt(firstRow, 0).firstPosition());
    const QTextBlock last = lastRow + 1 < table.rows()
                                ? doc->findBlock(table.cellAt(lastRow + 1, 0).firstPosition()).previous()
                                : doc->findBlock(table.lastPosition());
    return {first, last};
}

qreal KalahariTextDocumentLayout::cellPadding() const {
    const qreal line = QFontMetricsF(document()->defaultFont()).height();
    return std::max(MIN_CELL_PADDING, std::round(line * CELL_PADDING_LINES));
}

qreal KalahariTextDocumentLayout::tableBorderWidth(const QTextTable& table) const {
    return std::max<qreal>(0.0, tablePropertiesOf(table.format()).borders.width * packagePixels());
}

std::vector<qreal> KalahariTextDocumentLayout::tableColumnEdges(const QTextTable& table) const {
    const int columns = std::max(1, table.columns());
    const qreal documentWidth = document()->textWidth();
    const qreal textWidth = documentWidth > 0 ? documentWidth : UNWRAPPED_LINE_WIDTH;
    const qreal narrowest = std::min(textWidth, MIN_COLUMN_PADDINGS * cellPadding() * columns);
    const auto [left, width] =
        tablePlace(tablePropertiesOf(table.format()), textWidth, narrowest, packagePixels());

    const std::vector<qreal> shares = columnShares(table, columns);
    qreal total = 0;
    for (const qreal share : shares) {
        total += share;
    }
    std::vector<qreal> edges(shares.size() + 1, left);
    qreal sum = 0;
    for (size_t i = 0; i < shares.size(); ++i) {
        sum += shares[i];
        edges[i + 1] = left + std::round(width * sum / total);
    }
    edges.back() = left + std::round(width);
    return edges;
}

std::vector<KalahariTextDocumentLayout::TableRow> KalahariTextDocumentLayout::tableRows(
    const QTextTable& table) const {
    // Each row from its first block: its top, and the height of its blocks together (in
    // the page flow, as the flow places them)
    updateBlockPositions();
    std::vector<TableRow> rows(static_cast<size_t>(std::max(0, table.rows())));
    qreal bottom = 0;
    qreal header = 0;
    for (int row = 0; row < table.rows(); ++row) {
        TableRow& place = rows[static_cast<size_t>(row)];
        place.top = bottom;
        if (const std::optional<size_t> first = rowFirstBlock(table, row)) {
            place.top = blockY(static_cast<int>(*first));
            place.height = rowFlowHeight(*first);
            header = m_blockFlowEntries[*first].header;
        }
        bottom = place.top + place.height;
        place.parts = rowParts(place.top, bottom, header);
    }
    return rows;
}

std::optional<size_t> KalahariTextDocumentLayout::rowFirstBlock(const QTextTable& table,
                                                                int row) const {
    for (int column = 0; column < table.columns(); ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (cell.row() != row || cell.column() != column) {
            continue;  // a cell spanning from another row or column
        }
        const int first = document()->findBlock(cell.firstPosition()).blockNumber();
        if (first < 0 || static_cast<size_t>(first) >= m_blockHeights.size()) {
            return std::nullopt;
        }
        return static_cast<size_t>(first);
    }
    return std::nullopt;
}

std::vector<std::pair<qreal, qreal>> KalahariTextDocumentLayout::rowParts(qreal top, qreal bottom,
                                                                          qreal header) const {
    // A part goes to the end of its page's text area, the next one starts below the header
    // repeated on the next page
    std::vector<std::pair<qreal, qreal>> parts;
    while (m_pageFlow.enabled && m_pageFlow.pitch > 0) {
        const qreal pageTop = pageTopOf(top);
        const qreal areaEnd =
            pageTop + flowAreaHeight(std::floor((pageTop / m_pageFlow.pitch) + 0.5));
        if (bottom <= areaEnd + FLOW_EPSILON) {
            break;
        }
        parts.emplace_back(top, areaEnd);
        top = nextPageTop(top) + header;
    }
    parts.emplace_back(top, std::max(top, bottom));
    return parts;
}

std::vector<qreal> KalahariTextDocumentLayout::tableRowHeights(const QTextTable& table) const {
    std::vector<qreal> heights(static_cast<size_t>(std::max(0, table.rows())), 0.0);
    for (int row = 0; row < table.rows(); ++row) {
        if (const std::optional<size_t> first = rowFirstBlock(table, row)) {
            heights[static_cast<size_t>(row)] = rowHeight(*first);
        }
    }
    return heights;
}

std::vector<qreal> KalahariTextDocumentLayout::headerRepeats(const QTextTable& table) const {
    updateBlockPositions();
    std::vector<qreal> tops;
    const int first = document()->findBlock(table.firstPosition()).blockNumber();
    for (const HeaderRepeat& repeat : m_headerRepeats) {
        if (repeat.tableFirstBlock == first) {
            tops.push_back(repeat.top);
        }
    }
    return tops;
}

QPointF KalahariTextDocumentLayout::fromRepeatedHeader(const QPointF& point) const {
    updateBlockPositions();
    const auto after = std::ranges::upper_bound(m_headerRepeats, point.y(), {}, &HeaderRepeat::top);
    if (after == m_headerRepeats.begin()) {
        return point;
    }
    const HeaderRepeat& repeat = *std::prev(after);
    if (point.y() >= repeat.top + repeat.height) {
        return point;
    }
    return {point.x(), point.y() - repeat.top + blockY(repeat.tableFirstBlock)};
}

qreal KalahariTextDocumentLayout::rowFlowHeight(size_t first) const {
    if (m_pageFlow.enabled && first < m_blockFlowHeights.size() &&
        m_blockFlowHeights[first] > 0) {
        return m_blockFlowHeights[first];
    }
    return rowHeight(first);
}

qreal KalahariTextDocumentLayout::pageTopOf(qreal y) const {
    return std::floor((y + FLOW_EPSILON) / m_pageFlow.pitch) * m_pageFlow.pitch;
}

qreal KalahariTextDocumentLayout::paginateRow(size_t first, size_t last, qreal top,
                                              qreal header, bool natural) const {
    // Each cell's lines stacked as layoutTable() stacks them; a line that does not fit in
    // the rest of its page goes on to the next one, below the repeated header, with the
    // cell's lines after it
    const qreal padding = cellPadding();
    qreal height = rowHeight(first);
    qreal shift = 0;
    int cell = -1;
    QTextBlock block = document()->findBlockByNumber(static_cast<int>(first));
    for (size_t index = first; index <= last && block.isValid(); ++index, block = block.next()) {
        const QTextTable* table = tableOf(block);
        const int own = table != nullptr ? table->cellAt(block.position()).firstPosition() : -1;
        if (own != cell) {
            cell = own;
            shift = 0;
        }
        const QTextLayout* layout = block.layout();
        if (layout == nullptr) {
            continue;
        }
        const BlockMetrics& metrics = blockMetrics(block);
        const bool empty = block.length() <= 1;
        qreal y = m_blockFlowEntries[index].cellTop + metrics.spaceBefore;
        for (int i = 0; i < layout->lineCount(); ++i) {
            QTextLine line = layout->lineAt(i);
            const qreal excess = imageExcess(block, line, metrics);
            const qreal box = lineBoxHeight(line, metrics, empty, excess);
            if (!natural) {
                shift += pageShift(top + y + shift, box, header);
            }
            line.setPosition(QPointF(line.x(), y + shift + lineTopInBox(line, metrics, empty, excess)));
            y += box;
        }
        height = std::max(height, y + shift + padding);
    }
    return height;
}

qreal KalahariTextDocumentLayout::pageShift(qreal boxTop, qreal box, qreal header) const {
    const qreal moved = flowLineTop(boxTop, box);
    return moved > boxTop + FLOW_EPSILON ? moved + header - boxTop : 0.0;
}

std::pair<qreal, qreal> KalahariTextDocumentLayout::placeRow(size_t i, size_t last, qreal y,
                                                             bool inStep, int tableFirst) const {
    const FlowEntry& entry = m_blockFlowEntries[i];
    const qreal natural = rowHeight(i);
    const qreal header = entry.header;
    const bool splits = (entry.flags & FLOW_ROW_SPLIT) != 0;

    // On this page when it fits (a header row with the first row after the header), else
    // on the next one; a row that may be split starts here when its first lines fit
    qreal top = flowLineTop(y, splits ? entry.estimatedLineHeight : std::max(natural, entry.lead));
    const qreal pageTop = pageTopOf(top);
    const bool moved = top > y + FLOW_EPSILON;
    const bool startsPage = top - pageTop < FLOW_EPSILON;
    if (header > 0 && startsPage) {
        // A row starting a page the table goes on to: the header rows above it again
        addHeaderRepeat(top, header, tableFirst);
        top += header;
    }
    const qreal pageIndex = std::floor((pageTop + FLOW_EPSILON) / m_pageFlow.pitch);
    const bool fits = top + natural <= pageTop + flowAreaHeight(pageIndex) + FLOW_EPSILON;
    const bool split = !fits && (splits || moved || startsPage);
    const bool laidOut = inStep && m_blockPending[i] == 0;

    qreal height = natural;
    if (split) {
        // Placed again on a page with notes: they may take another part of it now
        height = laidOut ? splitRowHeight(i, last, top, top - pageTop, pageIndex <= m_notesLastPage)
                         : estimatedSplitHeight(natural, top, header);
        // The pages a split row goes on to start with the header too
        if (header > 0) {
            repeatHeaderBelow(top, top + height, header, tableFirst);
        }
    } else if (laidOut && m_blockFlowOffsets[i] != FLOW_UNPLACED) {
        paginateRow(i, last, top, header, true);  // its lines as they were
        m_blockFlowOffsets[i] = FLOW_UNPLACED;
    }
    m_blockFlowHeights[i] = height;
    return {top, height};
}

qreal KalahariTextDocumentLayout::splitRowHeight(size_t i, size_t last, qreal top, qreal offset,
                                                 bool underNotes) const {
    if (!underNotes && std::abs(m_blockFlowOffsets[i] - offset) < FLOW_EPSILON &&
        m_blockFlowHeights[i] > 0) {
        return m_blockFlowHeights[i];  // placed there already
    }
    const qreal height = paginateRow(i, last, top, m_blockFlowEntries[i].header, false);
    m_blockFlowOffsets[i] = underNotes ? FLOW_PLACE_AGAIN : offset;
    return height;
}

qreal KalahariTextDocumentLayout::estimatedSplitHeight(qreal natural, qreal top,
                                                       qreal header) const {
    // A page break taking the rest of a page and the header
    qreal rest = natural;
    qreal partTop = top;
    qreal height = 0;
    while (m_pageFlow.textHeight > header + FLOW_EPSILON &&
           rest > pageTopOf(partTop) + m_pageFlow.textHeight - partTop + FLOW_EPSILON) {
        rest -= pageTopOf(partTop) + m_pageFlow.textHeight - partTop;
        const qreal next = nextPageTop(partTop) + header;
        height += next - partTop;
        partTop = next;
    }
    return height + rest;
}

void KalahariTextDocumentLayout::addHeaderRepeat(qreal top, qreal header, int tableFirst) const {
    if (tableFirst >= 0) {
        m_headerRepeats.push_back({.top = top, .height = header, .tableFirstBlock = tableFirst});
    }
}

void KalahariTextDocumentLayout::repeatHeaderBelow(qreal top, qreal bottom, qreal header,
                                                   int tableFirst) const {
    qreal page = nextPageTop(top);
    while (page < bottom - FLOW_EPSILON) {
        addHeaderRepeat(page, header, tableFirst);
        page = nextPageTop(page);
    }
}

qreal KalahariTextDocumentLayout::cellTextLeft(const QTextBlock& block) const {
    const QTextTable* table = tableOf(block);
    if (table == nullptr) {
        return 0.0;
    }
    const std::vector<qreal> edges = tableColumnEdges(*table);
    const int column = std::clamp(table->cellAt(block.position()).column(), 0,
                                  static_cast<int>(edges.size()) - 2);
    return edges[static_cast<size_t>(column)] + cellPadding();
}

std::vector<KalahariTextDocumentLayout::TableBlockLayout> KalahariTextDocumentLayout::layoutTable(
    const QTextTable& table, bool estimate, bool keepGlyphs, int firstRow, int lastRow,
    qreal* headerHeight) const {
    const int rows = table.rows();
    if (lastRow < 0 || lastRow >= rows) {
        lastRow = rows - 1;
    }
    firstRow = std::clamp(firstRow, 0, std::max(0, lastRow));
    if (rows <= 0 || table.columns() <= 0) {
        return {};
    }
    const auto [firstBlock, lastBlock] = bandBlocks(table, firstRow, lastRow);
    TablePass pass;
    pass.estimate = estimate;
    pass.keepGlyphs = keepGlyphs;
    pass.firstRow = firstRow;
    pass.lastRow = lastRow;
    pass.firstNumber = firstBlock.blockNumber();
    pass.blocks.resize(
        static_cast<size_t>(std::max(0, lastBlock.blockNumber() - pass.firstNumber + 1)));
    for (TableBlockLayout& entry : pass.blocks) {
        entry.flow.flags = FLOW_TABLE;
    }
    pass.edges = tableColumnEdges(table);
    pass.padding = cellPadding();
    pass.setRowCount(rows);
    for (int row = firstRow; row <= lastRow; ++row) {
        pass.layOutRow(*this, table, row);
    }
    pass.growSpannedRows();
    pass.alignCells(*document());
    pass.giveRowHeights();

    // The header rows go with the first row after them, and are repeated above a row
    // starting a page the table goes on to. Rows below the head (tableBand()) have the
    // height of the header from the rows laid out before.
    const int headerRows = std::clamp(table.format().headerRowCount(), 0, rows);
    qreal header = 0;
    if (firstRow > 0) {
        header = tableHeader(table);
    } else if (headerRows < rows) {
        header = pass.rowsHeight(0, headerRows);
    }
    if (headerHeight != nullptr) {
        *headerHeight = header;
    }
    pass.setLeads(headerRows, header);
    return std::move(pass.blocks);
}

qreal KalahariTextDocumentLayout::tableHeader(const QTextTable& table) const {
    // The first row below the head starts no later than the rows laid out
    const int headEnd = headEndOf(table);
    if (headEnd < 0 || headEnd + 1 >= table.rows()) {
        return 0.0;
    }
    const auto index = static_cast<size_t>(
        document()->findBlock(table.cellAt(headEnd + 1, 0).firstPosition()).blockNumber());
    return index < m_blockFlowEntries.size() && (m_blockFlowEntries[index].flags & FLOW_ROW_START) != 0
               ? m_blockFlowEntries[index].header
               : 0.0;
}

void KalahariTextDocumentLayout::setTableHeader(int first, int last, qreal header) {
    last = std::min(last, static_cast<int>(m_blockFlowEntries.size()) - 1);
    for (int i = std::max(first, 0); i <= last; ++i) {
        FlowEntry& entry = m_blockFlowEntries[static_cast<size_t>(i)];
        if ((entry.flags & FLOW_TABLE) == 0) {
            break;
        }
        if ((entry.flags & FLOW_ROW_START) != 0) {
            entry.header = header;
        }
    }
}

std::pair<int, int> KalahariTextDocumentLayout::layOutTableRows(const QTextTable& table, int firstRow,
                                                              int lastRow, bool* heightChanged) {
    const auto [bandFirst, bandLast] = tableBand(table, firstRow, lastRow);
    qreal header = 0;
    const std::vector<TableBlockLayout> entries =
        layoutTable(table, false, false, bandFirst, bandLast, &header);
    const int first = entries.empty() ? 0 : bandBlocks(table, bandFirst, bandLast).first.blockNumber();
    const int last = first + static_cast<int>(entries.size()) - 1;
    if (entries.empty() || first < 0 || static_cast<size_t>(last) >= m_blockHeights.size()) {
        return {first, first - 1};  // the cache is out of step with the document
    }
    for (size_t i = 0; i < entries.size(); ++i) {
        const size_t index = static_cast<size_t>(first) + i;
        if (entries[i].height != m_blockHeights[index] && heightChanged != nullptr) {
            *heightChanged = true;
        }
        m_blockHeights[index] = entries[i].height;
        m_blockExtents[index] = entries[i].extent;
        m_blockFlowOffsets[index] = FLOW_UNPLACED;
        m_blockFlowEntries[index] = entries[i].flow;
        if (m_blockPending[index] != 0) {
            m_blockPending[index] = 0;
            --m_pendingCount;
        }
    }
    if (bandFirst == 0) {
        // The rows below have the height of the header too
        setTableHeader(last + 1, document()->findBlock(table.lastPosition()).blockNumber(), header);
    }
    return {first, last};
}

}  // namespace kalahari::editor
