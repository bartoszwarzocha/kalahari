// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_source_adapter.cpp
/// @brief Implementation of ITextSource adapters (OpenSpec #00043 Phase 12.1)

#include <kalahari/editor/text_source_adapter.h>

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/character_format.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/formatting_marks.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_tables.h>

#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The height of a paragraph not laid out yet, guessed, in pixels: a line
constexpr double GUESSED_PARAGRAPH_HEIGHT = 20.0;

}  // namespace

// =============================================================================
// QTextDocumentSource Implementation
// =============================================================================

QTextDocumentSource::QTextDocumentSource(QTextDocument* document)
    : m_document(document) {
}

size_t QTextDocumentSource::paragraphCount() const {
    if (m_document == nullptr) {
        return 0;
    }
    return static_cast<size_t>(m_document->blockCount());
}

QString QTextDocumentSource::paragraphText(size_t index) const {
    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return {};
    }
    return block.text();
}

size_t QTextDocumentSource::paragraphLength(size_t index) const {
    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return 0;
    }
    return static_cast<size_t>(block.length());
}

QString QTextDocumentSource::plainText() const {
    if (m_document == nullptr) {
        return {};
    }
    return m_document->toPlainText();
}

size_t QTextDocumentSource::characterCount() const {
    if (m_document == nullptr) {
        return 0;
    }
    return static_cast<size_t>(m_document->characterCount());
}

namespace {

/// The check results of a paragraph: only those made for its current text
void addCheckHighlights(std::vector<TextHighlight>& highlights, const QTextBlock& block) {
    const ParagraphData* data = ParagraphData::find(block);
    if (data == nullptr || (data->spelling.issues.empty() && data->grammar.issues.empty())) {
        return;
    }
    const QString text = block.text();
    for (const ParagraphCheck* check : {&data->spelling, &data->grammar}) {
        if (const auto* issues = check->issuesFor(text)) {
            highlights.insert(highlights.end(), issues->begin(), issues->end());
        }
    }
}

/// The fields of a paragraph, character by character: a cross-reference to a caption the book
/// does not have on a background of its own
void addFieldHighlights(std::vector<TextHighlight>& highlights, const QTextBlock& block,
                        const KalahariTextDocumentLayout* layout) {
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid() || !isFieldFormat(fragment.charFormat())) {
            continue;
        }
        for (int i = 0; i < fragment.length(); ++i) {
            const int position = fragment.position() + i;
            const bool broken =
                layout != nullptr && layout->fieldText(position, fragment.charFormat()).broken;
            highlights.push_back({.start = position - block.position(), .length = 1,
                                  .kind = broken ? HighlightKind::BrokenField : HighlightKind::Field});
        }
    }
}

}  // namespace

std::vector<TextHighlight> QTextDocumentSource::paragraphHighlights(size_t index) const {
    std::vector<TextHighlight> highlights;
    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return highlights;
    }
    addCheckHighlights(highlights, block);
    if (hasFields(block)) {
        addFieldHighlights(
            highlights, block,
            qobject_cast<const KalahariTextDocumentLayout*>(m_document->documentLayout()));
    }
    std::ranges::stable_sort(highlights, [](const TextHighlight& a, const TextHighlight& b) {
        return a.start < b.start;
    });
    return highlights;
}

std::vector<AnnotationMark> QTextDocumentSource::paragraphAnnotationMarks(size_t index) const {
    return annotationMarksIn(blockAt(index));
}

std::vector<FormattingMark> QTextDocumentSource::paragraphFormattingMarks(size_t index) const {
    return formattingMarksOf(blockAt(index));
}

std::vector<ColoredText> QTextDocumentSource::paragraphColors(size_t index) const {
    std::vector<ColoredText> colored;
    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return colored;
    }
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const QColor color = textColorOf(fragment.charFormat());
        const QColor highlight = highlightColorOf(fragment.charFormat());
        const bool link = !linkAddressOf(fragment.charFormat()).isEmpty();
        if (color.isValid() || highlight.isValid() || link) {
            colored.push_back({.start = fragment.position() - block.position(),
                               .length = fragment.length(),
                               .color = color,
                               .highlight = highlight,
                               .link = link});
        }
    }
    return colored;
}

void QTextDocumentSource::drawListMarker(QPainter* painter, size_t index) const {
    if (const KalahariTextDocumentLayout* layout = kalahariLayout();
        layout != nullptr && painter != nullptr) {
        layout->drawListMarker(painter, blockAt(index), QPointF(0, 0), painter->pen().color());
    }
}

QTextLayout* QTextDocumentSource::layout(size_t index) const {
    // The pipeline also reads blocks outside the viewport (the cursor's, the pages'):
    // one waiting for layout gets its lines now
    return KalahariTextDocumentLayout::blockLayout(blockAt(index));
}

bool QTextDocumentSource::hasLayout(size_t index) const {
    QTextLayout* lay = layout(index);
    return lay != nullptr && lay->lineCount() > 0;
}

void QTextDocumentSource::ensureLayouted(size_t first, size_t last) {
    // After a width or font change, a load or a large edit, blocks wait for layout with
    // estimated heights until they are shown
    if (auto* layout = kalahariLayout()) {
        layout->ensureLaidOut(static_cast<int>(first), static_cast<int>(last));
    }
}

double QTextDocumentSource::paragraphY(size_t index) const {
    if (m_document == nullptr) {
        return 0.0;
    }

    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return 0.0;
    }

    // Use document layout for accurate positioning
    QAbstractTextDocumentLayout* docLayout = m_document->documentLayout();
    if (docLayout != nullptr) {
        const QRectF rect = docLayout->blockBoundingRect(block);
        return rect.y();
    }

    // Fallback: sum heights of previous blocks
    double y = 0.0;
    QTextBlock b = m_document->begin();
    while (b.isValid() && b.blockNumber() < static_cast<int>(index)) {
        QTextLayout* lay = b.layout();
        if (lay != nullptr && lay->lineCount() > 0) {
            y += lay->boundingRect().height();
        } else {
            y += GUESSED_PARAGRAPH_HEIGHT;
        }
        b = b.next();
    }
    return y;
}

double QTextDocumentSource::paragraphHeight(size_t index) const {
    if (m_document == nullptr) {
        return GUESSED_PARAGRAPH_HEIGHT;
    }

    const QTextBlock block = blockAt(index);
    if (!block.isValid()) {
        return GUESSED_PARAGRAPH_HEIGHT;
    }

    // Use document layout for accurate height
    QAbstractTextDocumentLayout* docLayout = m_document->documentLayout();
    if (docLayout != nullptr) {
        const QRectF rect = docLayout->blockBoundingRect(block);
        return rect.height();
    }

    // Fallback: use layout bounding rect
    QTextLayout* lay = block.layout();
    if (lay != nullptr && lay->lineCount() > 0) {
        return lay->boundingRect().height();
    }

    return GUESSED_PARAGRAPH_HEIGHT;
}

double QTextDocumentSource::totalHeight() const {
    if (m_document == nullptr) {
        return 0.0;
    }

    // Use document layout for accurate total height
    QAbstractTextDocumentLayout* docLayout = m_document->documentLayout();
    if (docLayout != nullptr) {
        return docLayout->documentSize().height();
    }

    // Fallback: sum all block heights
    double total = 0.0;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        total += paragraphHeight(static_cast<size_t>(block.blockNumber()));
        block = block.next();
    }
    return total;
}

size_t QTextDocumentSource::firstParagraphAtY(double y) const {
    // In a row of a table its first block; an image the text flows around reaching y from a
    // block above
    if (const auto* layout = kalahariLayout(); layout != nullptr && m_document != nullptr) {
        return static_cast<size_t>(std::max(0, layout->firstBlockShownAtY(y)));
    }
    return paragraphAtY(y);
}

size_t QTextDocumentSource::paragraphAt(const QPointF& point) const {
    if (const auto* layout = kalahariLayout();
        layout != nullptr && m_document != nullptr && point.y() >= 0) {
        return static_cast<size_t>(std::max(0, layout->blockNumberAt(point)));
    }
    return paragraphAtY(point.y());
}

namespace {

/// The columns and rows of a table as the layout lays it out
void addTableGeometry(TableGrid& grid, const KalahariTextDocumentLayout& layout,
                      const QTextTable& table) {
    for (const qreal edge : layout.tableColumnEdges(table)) {
        grid.columnEdges.push_back(edge);
    }
    for (const KalahariTextDocumentLayout::TableRow& row : layout.tableRows(table)) {
        grid.rowTops.push_back(row.top);
        grid.rowHeights.push_back(row.height);
        std::vector<std::pair<double, double>> parts;
        parts.reserve(row.parts.size());
        for (const auto& [top, bottom] : row.parts) {
            parts.emplace_back(top, bottom);
        }
        grid.rowParts.push_back(std::move(parts));
    }
}

/// The rows of a table in view: from the paragraph @p first to @p last, and a row more on
/// each side
std::pair<int, int> rowsInView(const QTextDocument& document, const QTextTable& table,
                               int first, int last) {
    const int rows = table.rows();
    const auto rowOf = [&document, &table](int paragraph) {
        return table.cellAt(document.findBlockByNumber(paragraph).position()).row();
    };
    const int tableFirst = document.findBlock(table.firstPosition()).blockNumber();
    const int tableLast = document.findBlock(table.lastPosition()).blockNumber();
    return {first > tableFirst ? std::max(0, rowOf(first) - 1) : 0,
            last < tableLast ? std::min(rows - 1, rowOf(last) + 1) : rows - 1};
}

/// The cells of a table's rows added to its grid, row after row, with the cells spanning
/// into the first rows added from above
class GridCells {
public:
    GridCells(TableGrid& grid, const QTextTable& table) : m_grid(&grid), m_table(&table) {}

    /// The cells of the rows from @p from to @p to that are not in yet
    void add(int from, int to) {
        for (int row = from; row <= to; ++row) {
            for (int column = 0; column < m_table->columns(); ++column) {
                addCell(row, column, row == from);
            }
        }
        m_added = std::max(m_added, to);
    }

private:
    void addCell(int row, int column, bool firstRow) {
        const QTextTableCell cell = m_table->cellAt(row, column);
        const bool starts = cell.row() == row || (firstRow && cell.row() > m_added);
        if (cell.isValid() && starts && cell.column() == column) {
            m_grid->cells.push_back({.row = cell.row(),
                                     .column = column,
                                     .rows = cell.rowSpan(),
                                     .columns = cell.columnSpan(),
                                     .background = cellPropertiesOf(cell).background});
        }
    }

    TableGrid* m_grid;          ///< Not null: the grid outlives the cells added
    const QTextTable* m_table;  ///< Not null: the table outlives the cells added
    int m_added = -1;           ///< The last row whose cells are in
};

/// The header rows of a table: where they end and where the layout repeats them
void addHeader(TableGrid& grid, const QTextDocument& document,
               const KalahariTextDocumentLayout& layout, const QTextTable& table) {
    grid.headerEnd = grid.firstParagraph;
    if (grid.headerRows <= 0) {
        return;
    }
    const QTextTableCell lastHeaderCell = table.cellAt(grid.headerRows - 1, table.columns() - 1);
    const QTextBlock lastHeaderBlock = document.findBlock(lastHeaderCell.lastPosition());
    grid.headerEnd = static_cast<size_t>(lastHeaderBlock.blockNumber()) + 1;
    for (const qreal top : layout.headerRepeats(table)) {
        grid.headerRepeats.push_back(top);
    }
}

/// The grid of a table, with the cells of the rows in view (from the paragraph @p first to
/// @p last), the cells spanning into them from above, and of the header rows (repeated at
/// the top of the pages): a long table draws only what is seen
TableGrid gridOf(const QTextDocument& document, const KalahariTextDocumentLayout& layout,
                 const QTextTable& table, int first, int last) {
    TableGrid grid;
    addTableGeometry(grid, layout, table);
    const QTextTableFormat format = table.format();
    const auto [firstRow, lastRow] = rowsInView(document, table, first, last);
    grid.headerRows = std::clamp(format.headerRowCount(), 0, table.rows());
    GridCells cells(grid, table);
    if (firstRow <= grid.headerRows) {
        cells.add(0, std::max(lastRow, grid.headerRows - 1));
    } else {
        cells.add(0, grid.headerRows - 1);
        cells.add(firstRow, lastRow);
    }
    grid.borders = tablePropertiesOf(format).borders;
    grid.borderWidth = layout.tableBorderWidth(table);
    grid.firstParagraph =
        static_cast<size_t>(document.findBlock(table.firstPosition()).blockNumber());
    addHeader(grid, document, layout, table);
    return grid;
}

}  // namespace

std::vector<TableGrid> QTextDocumentSource::tablesIn(size_t first, size_t last) const {
    std::vector<TableGrid> grids;
    const auto* layout = kalahariLayout();
    if (layout == nullptr || m_document == nullptr) {
        return grids;
    }
    QTextBlock block = blockAt(first);
    for (size_t index = first; index <= last && block.isValid();) {
        const QTextTable* table = tableOf(block);
        if (table == nullptr) {
            ++index;
            block = block.next();
            continue;
        }
        grids.push_back(gridOf(*m_document, *layout, *table, static_cast<int>(first),
                               static_cast<int>(last)));
        // On after the table
        block = m_document->findBlock(table->lastPosition()).next();
        index = block.isValid() ? static_cast<size_t>(block.blockNumber()) : last + 1;
    }
    return grids;
}

std::optional<TableCellSelection> QTextDocumentSource::cellSelection(
    const SelectionRange& selection) const {
    if (m_document == nullptr || selection.isEmpty()) {
        return std::nullopt;
    }
    const QTextBlock anchorBlock = m_document->findBlockByNumber(selection.start.paragraph);
    const QTextBlock endBlock = m_document->findBlockByNumber(selection.end.paragraph);
    if (!anchorBlock.isValid() || !endBlock.isValid()) {
        return std::nullopt;
    }
    const std::optional<TableCellRange> range =
        selectedCells(*m_document, anchorBlock.position() + selection.start.offset,
                      endBlock.position() + selection.end.offset);
    if (!range) {
        return std::nullopt;
    }
    TableCellSelection cells;
    cells.tableFirstParagraph =
        static_cast<size_t>(m_document->findBlock(range->table->firstPosition()).blockNumber());
    cells.firstRow = range->firstRow;
    cells.lastRow = range->lastRow;
    cells.firstColumn = range->firstColumn;
    cells.lastColumn = range->lastColumn;
    return cells;
}


size_t QTextDocumentSource::paragraphAtY(double y) const {
    if (m_document == nullptr || y < 0) {
        return 0;
    }

    // The editor's layout finds the block from its cached positions
    if (const auto* layout = kalahariLayout()) {
        return static_cast<size_t>(std::max(0, layout->blockNumberAtY(y)));
    }

    // Use document layout for accurate hit testing
    QAbstractTextDocumentLayout* docLayout = m_document->documentLayout();
    if (docLayout != nullptr) {
        const int pos = docLayout->hitTest(QPointF(0, y), Qt::FuzzyHit);
        if (pos >= 0) {
            const QTextBlock block = m_document->findBlock(pos);
            if (block.isValid()) {
                return static_cast<size_t>(block.blockNumber());
            }
        }
    }

    // Fallback: linear search
    double cumY = 0.0;
    QTextBlock block = m_document->begin();
    while (block.isValid()) {
        const double h = paragraphHeight(static_cast<size_t>(block.blockNumber()));
        if (cumY + h > y) {
            return static_cast<size_t>(block.blockNumber());
        }
        cumY += h;
        block = block.next();
    }

    return paragraphCount();
}

void QTextDocumentSource::setTextWidth(double width) {
    // The document's text width is what the layout wraps at. QTextDocument re-lays out
    // the whole document on every setTextWidth() call, even for an unchanged width.
    if (m_document != nullptr && m_document->textWidth() != width) {
        m_document->setTextWidth(width);
    }
}

double QTextDocumentSource::textWidth() const {
    return m_document != nullptr ? m_document->textWidth() : 0.0;
}

void QTextDocumentSource::setFont(const QFont& font) {
    // setDefaultFont() re-lays out every block (also for an unchanged font)
    if (m_document != nullptr && m_document->defaultFont() != font) {
        m_document->setDefaultFont(font);
    }
}

QFont QTextDocumentSource::font() const {
    if (m_document != nullptr) {
        return m_document->defaultFont();
    }
    return {};
}

void QTextDocumentSource::setTypography(const LayoutTypography& typography) {
    // Typography lives in the layout (it is a view setting, the document knows nothing
    // about it); the layout re-lays out the text only when it changes
    if (auto* layout = kalahariLayout()) {
        layout->setTypography(typography);
    }
}

QRectF QTextDocumentSource::lineBox(size_t index, const QTextLine& line) const {
    return KalahariTextDocumentLayout::blockLineBox(blockAt(index), line);
}

double QTextDocumentSource::paragraphSpacing() const {
    const auto* layout = kalahariLayout();
    return layout != nullptr ? layout->paragraphSpacing() : 0.0;
}

void QTextDocumentSource::setPageFlow(const PageFlow& flow) {
    // Pages are a view setting of the layout, like the typography
    if (auto* layout = kalahariLayout()) {
        layout->setPageFlow(flow);
    }
}

int QTextDocumentSource::pageCount() const {
    const auto* layout = kalahariLayout();
    return layout != nullptr ? layout->pageCount() : 1;
}

std::vector<double> QTextDocumentSource::tabGuidePositions() const {
    const auto* layout = kalahariLayout();
    return layout != nullptr ? layout->tabGuidePositions() : std::vector<double>{};
}

MarginCounts QTextDocumentSource::marginCountsBefore(size_t index) const {
    if (const auto* layout = kalahariLayout()) {
        return layout->marginCountsBefore(static_cast<int>(index));
    }
    return ITextSource::marginCountsBefore(index);
}

bool QTextDocumentSource::isNumberedParagraph(size_t index) const {
    const QTextBlock block = blockAt(index);
    return block.isValid() && KalahariTextDocumentLayout::isNumberedParagraph(block);
}

KalahariTextDocumentLayout* QTextDocumentSource::kalahariLayout() const {
    return m_document != nullptr
               ? qobject_cast<KalahariTextDocumentLayout*>(m_document->documentLayout())
               : nullptr;
}

QTextBlock QTextDocumentSource::blockAt(size_t index) const {
    if (m_document == nullptr) {
        return {};
    }
    return m_document->findBlockByNumber(static_cast<int>(index));
}

}  // namespace kalahari::editor
