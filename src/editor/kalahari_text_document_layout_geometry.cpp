// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_geometry.cpp
/// @brief KalahariTextDocumentLayout: where the blocks and their lines are (line boxes,
///        block positions, hit tests) and the answers to QAbstractTextDocumentLayout

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QPalette>
#include <QTextFrame>
#include <QTextLayout>
#include <QTextLine>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <optional>
#include <vector>

namespace kalahari::editor {

using layout::extraLeading;
using layout::leadingAbove;

// =============================================================================
// Line boxes
// =============================================================================

qreal KalahariTextDocumentLayout::boxHeightOf(qreal height, const BlockMetrics& metrics) {
    switch (metrics.lineSpacingRule) {
        case LineSpacingRule::Exactly:
            return metrics.lineHeight;
        case LineSpacingRule::AtLeast:
            return std::max(height + extraLeading(height, metrics.lineSpacing), metrics.lineHeight);
        case LineSpacingRule::Multiple:
            break;
    }
    return height + extraLeading(height, metrics.lineSpacing);
}

qreal KalahariTextDocumentLayout::lineBoxHeight(const QTextLine& line, const BlockMetrics& metrics,
                                                bool empty, qreal excess) {
    // An image's height above the text's line is added to the box, without line spacing:
    // an image is never cut by an exact line height, nor gets a share of a multiple
    const qreal height = empty ? std::max(line.height(), metrics.emptyLineHeight) : line.height();
    return boxHeightOf(height - excess, metrics) + excess;
}

qreal KalahariTextDocumentLayout::lineTopInBox(const QTextLine& line, const BlockMetrics& metrics,
                                               bool empty, qreal excess) {
    const qreal height = empty ? std::max(line.height(), metrics.emptyLineHeight) : line.height();
    // The line of an empty paragraph sits on the baseline of a line in the style's font
    const qreal baseline = empty ? std::max<qreal>(0.0, std::round(metrics.emptyAscent - line.ascent()))
                                 : 0.0;
    const qreal text = height - excess;
    return leadingAbove(boxHeightOf(text, metrics) - text) + baseline;
}

qreal KalahariTextDocumentLayout::imageExcess(const QTextBlock& block, const QTextLine& line,
                                              const BlockMetrics& metrics) const {
    if (!m_hasImages || !line.isValid()) {
        return 0.0;  // Qt sizes each image before the lines are placed: none was sized
    }
    const int start = block.position() + line.textStart();
    const int end = start + line.textLength();
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        if (!fragment.isValid() || fragment.position() + fragment.length() <= start) {
            continue;
        }
        if (fragment.position() >= end) {
            break;
        }
        if (isImageFormat(fragment.charFormat())) {
            return std::max<qreal>(0.0, line.ascent() - metrics.emptyAscent);
        }
    }
    return 0.0;
}

qreal KalahariTextDocumentLayout::areaWidth(const QTextBlock& block) const {
    const QTextTable* table = tableOf(block);
    if (table == nullptr) {
        return wrapWidth();
    }
    // The width of the cell's text, as layoutTable() places it
    const std::vector<qreal> edges = tableColumnEdges(*table);
    const int columns = static_cast<int>(edges.size()) - 1;
    const QTextTableCell cell = table->cellAt(block.position());
    const int column = std::clamp(cell.column(), 0, std::max(0, columns - 1));
    const int right = std::clamp(column + cell.columnSpan(), column + 1, columns);
    return std::max<qreal>(1.0, edges[static_cast<size_t>(right)] -
                                    edges[static_cast<size_t>(column)] - (2 * cellPadding()));
}

QRectF KalahariTextDocumentLayout::lineBox(const QTextLine& line, qreal lineSpacing) {
    const qreal extra = extraLeading(line.height(), lineSpacing);
    return {line.x(), line.y() - leadingAbove(extra), line.width(), line.height() + extra};
}

QRectF KalahariTextDocumentLayout::lineBoxOf(const QTextBlock& block, const QTextLine& line) const {
    const BlockMetrics& metrics = blockMetrics(block);
    const bool empty = block.length() <= 1;
    const qreal excess = imageExcess(block, line, metrics);
    return {line.x(), line.y() - lineTopInBox(line, metrics, empty, excess), line.width(),
            lineBoxHeight(line, metrics, empty, excess)};
}

QRectF KalahariTextDocumentLayout::blockLineBox(const QTextBlock& block, const QTextLine& line) {
    const auto* layout = block.isValid() ? qobject_cast<const KalahariTextDocumentLayout*>(
                                               block.document()->documentLayout())
                                         : nullptr;
    return layout != nullptr ? layout->lineBoxOf(block, line) : lineBox(line, 1.0);
}

int KalahariTextDocumentLayout::lineIndexAt(const QTextLayout& layout, qreal localY,
                                            qreal lineSpacing) {
    return lineIndexAt(layout, localY,
                       [lineSpacing](const QTextLine& line) { return lineBox(line, lineSpacing); });
}

int KalahariTextDocumentLayout::lineIndexAt(const QTextBlock& block, const QTextLayout& layout,
                                            qreal localY) {
    return lineIndexAt(layout, localY,
                       [&block](const QTextLine& line) { return blockLineBox(block, line); });
}

int KalahariTextDocumentLayout::lineIndexAt(const QTextLayout& layout, qreal localY,
                                            const std::function<QRectF(const QTextLine&)>& boxOf) {
    const int count = layout.lineCount();
    if (count == 0) {
        return -1;
    }
    // First line whose box ends below localY (boxes are stacked in line order)
    int low = 0;
    int high = count - 1;
    while (low < high) {
        const int middle = low + ((high - low) / 2);
        if (localY < boxOf(layout.lineAt(middle)).bottom()) {
            high = middle;
        } else {
            low = middle + 1;
        }
    }
    return low;
}
// =============================================================================
// Block positions
// =============================================================================

qreal KalahariTextDocumentLayout::blockY(int blockNumber) const {
    updateBlockPositions();

    if (blockNumber < 0) {
        return 0;
    }
    if (static_cast<size_t>(blockNumber) >= m_blockYPositions.size()) {
        return m_cachedDocumentHeight;
    }
    return m_blockYPositions[static_cast<size_t>(blockNumber)];
}

qreal KalahariTextDocumentLayout::blockHeight(int blockNumber) const {
    const auto index = static_cast<size_t>(blockNumber);
    if (blockNumber < 0 || index >= m_blockHeights.size()) {
        return 0;
    }
    if (!m_pageFlow.enabled && !m_hasFloats) {
        return m_blockHeights[index] + m_blockSpaceBelow[index];
    }
    // Page flow, or the text flowing around images: from the block's top to the next block's
    // (page breaks included)
    updateBlockPositions();
    const qreal bottom =
        index + 1 < m_blockYPositions.size() ? m_blockYPositions[index + 1] : m_cachedDocumentHeight;
    return bottom - m_blockYPositions[index];
}

int KalahariTextDocumentLayout::blockNumberAtY(qreal y) const {
    updateBlockPositions();

    if (m_blockYPositions.empty()) {
        return -1;
    }
    // Last block starting at or above y
    const auto it = std::ranges::upper_bound(m_blockYPositions, y);
    if (it == m_blockYPositions.begin()) {
        return 0;
    }
    return static_cast<int>(std::distance(m_blockYPositions.begin(), it)) - 1;
}

int KalahariTextDocumentLayout::firstBlockOfRow(int blockNumber) const {
    const auto count = static_cast<int>(m_blockFlowEntries.size());
    int number = blockNumber;
    while (number > 0 && number < count &&
           (m_blockFlowEntries[static_cast<size_t>(number)].flags & FLOW_TABLE) != 0 &&
           (m_blockFlowEntries[static_cast<size_t>(number)].flags & FLOW_ROW_START) == 0) {
        --number;
    }
    return number;
}

int KalahariTextDocumentLayout::lastBlockOfRow(int blockNumber) const {
    const auto count = static_cast<int>(m_blockFlowEntries.size());
    if (blockNumber < 0 || blockNumber >= count ||
        (m_blockFlowEntries[static_cast<size_t>(blockNumber)].flags & FLOW_TABLE) == 0) {
        return blockNumber;
    }
    int number = blockNumber;
    while (number + 1 < count &&
           (m_blockFlowEntries[static_cast<size_t>(number) + 1].flags & FLOW_TABLE) != 0 &&
           (m_blockFlowEntries[static_cast<size_t>(number) + 1].flags & FLOW_ROW_START) == 0) {
        ++number;
    }
    return number;
}

qreal KalahariTextDocumentLayout::rowHeight(size_t first) const {
    qreal height = m_blockHeights[first];
    for (size_t i = first + 1; i < m_blockHeights.size() &&
                               (m_blockFlowEntries[i].flags & FLOW_TABLE) != 0 &&
                               (m_blockFlowEntries[i].flags & FLOW_ROW_START) == 0;
         ++i) {
        height += m_blockHeights[i];
    }
    return height;
}

int KalahariTextDocumentLayout::blockNumberAt(const QPointF& point) const {
    // An image the text flows around (or its caption) under the point: its own box
    if (m_hasFloats) {
        updateBlockPositions();
        if (const std::optional<int> image = floatBlockAt(point)) {
            return *image;
        }
    }
    const int number = laidOutBlockAtY(point.y());
    const QTextBlock block = document()->findBlockByNumber(number);
    const QTextTable* table = tableOf(block);
    if (table == nullptr) {
        return number;
    }

    // The cell of the row in the column under the point, and in it the last paragraph
    // starting above the point (a cell spanning rows starts in a row above)
    const std::vector<qreal> edges = tableColumnEdges(*table);
    const auto after = std::upper_bound(edges.begin() + 1, edges.end() - 1, point.x());
    const int column = static_cast<int>(std::distance(edges.begin() + 1, after));
    const int row = table->cellAt(document()->findBlockByNumber(firstBlockOfRow(number)).position()).row();
    const QTextTableCell cell = table->cellAt(row, column);
    if (!cell.isValid()) {
        return number;
    }
    QTextBlock found = document()->findBlock(cell.firstPosition());
    const QTextBlock end = document()->findBlock(cell.lastPosition()).next();
    const qreal localY = point.y() - blockY(found.blockNumber());
    for (QTextBlock candidate = found.next(); candidate.isValid() && candidate != end;
         candidate = candidate.next()) {
        const QTextLayout* lines = candidate.layout();
        if (lines == nullptr || lines->lineCount() == 0 ||
            lineBoxOf(candidate, lines->lineAt(0)).top() > localY) {
            break;
        }
        found = candidate;
    }
    return found.blockNumber();
}

qreal KalahariTextDocumentLayout::documentWidth() const {
    return qMax<qreal>(0, document()->textWidth());
}

qreal KalahariTextDocumentLayout::wrapWidth() const {
    const qreal width = document()->textWidth();
    return width > 0 ? width : UNWRAPPED_LINE_WIDTH;
}

// =============================================================================
// QAbstractTextDocumentLayout Overrides
// =============================================================================

void KalahariTextDocumentLayout::draw(QPainter* painter, const PaintContext& context) {
    if (painter == nullptr) {
        return;
    }

    const QRectF& clip = context.clip;
    painter->save();
    if (!clip.isEmpty()) {
        painter->setClipRect(clip);
    }

    // From the first block shown in the clip (an image the text flows around reaches below
    // its block's top)
    int number = clip.isEmpty() ? 0 : firstBlockOfRow(laidOutBlockAtY(clip.top()));
    if (!clip.isEmpty() && m_hasFloats) {
        number = std::min(number, firstBlockShownAtY(clip.top()));
    }
    for (QTextBlock block = document()->findBlockByNumber(number); block.isValid();
         block = block.next(), ++number) {
        ensureLaidOut(number, number);
        const qreal y = blockY(number);
        if (!clip.isEmpty() && y > clip.bottom()) {
            break;
        }
        if (const QTextLayout* layout = block.layout()) {
            layout->draw(painter, QPointF(0, y));
            drawListMarker(painter, block, QPointF(0, y), context.palette.color(QPalette::Text));
        }
    }

    painter->restore();
}

int KalahariTextDocumentLayout::hitTest(const QPointF& point, Qt::HitTestAccuracy accuracy) const {
    const bool exact = (accuracy == Qt::ExactHit);
    const qreal y = point.y();
    if (exact && (y < 0 || y >= documentSize().height())) {
        return -1;
    }

    // A fuzzy hit above or below the document snaps to the first or last block; in a row of
    // a table, the paragraph of the cell under the point
    const int number = blockNumberAt(point);
    const QTextBlock block = document()->findBlockByNumber(number);
    const QTextLayout* layout = block.isValid() ? block.layout() : nullptr;
    if (layout == nullptr || layout->lineCount() == 0) {
        return exact ? -1 : qMax(0, document()->characterCount() - 1);
    }

    // Line whose box covers the point (or the nearest line, for a fuzzy hit)
    const qreal localY = y - blockY(number);
    const QTextLine line = layout->lineAt(lineIndexAt(block, *layout, localY));
    if (exact) {
        // An exact hit is on the text of a line: not in the spacing after the paragraph,
        // nor before or after the text of the line
        const QRectF box = lineBoxOf(block, line);
        const qreal startX = line.cursorToX(line.textStart());
        const qreal endX = line.cursorToX(line.textStart() + line.textLength());
        if (localY < box.top() || localY >= box.bottom() || point.x() < qMin(startX, endX) ||
            point.x() > qMax(startX, endX)) {
            return -1;
        }
    }
    const int pos = line.xToCursor(point.x(), exact ? QTextLine::CursorOnCharacter
                                                    : QTextLine::CursorBetweenCharacters);
    return block.position() + pos;
}

int KalahariTextDocumentLayout::pageCount() const {
    if (!m_pageFlow.enabled) {
        return 1;  // Continuous layout, single page
    }
    updateBlockPositions();
    return static_cast<int>(std::lround((flowDocumentHeight() - m_pageFlow.textHeight) /
                                        m_pageFlow.pitch)) + 1;
}

QSizeF KalahariTextDocumentLayout::documentSize() const {
    updateBlockPositions();
    // Without the flow the endless text area is at least as high as a page's
    return {documentWidth(), m_pageFlow.enabled
                                 ? flowDocumentHeight()
                                 : std::max(m_cachedDocumentHeight, m_pageFlow.textHeight)};
}

QRectF KalahariTextDocumentLayout::frameBoundingRect(QTextFrame* frame) const {
    if (frame == document()->rootFrame()) {
        return {QPointF(0, 0), documentSize()};
    }
    return {};
}

QRectF KalahariTextDocumentLayout::blockBoundingRect(const QTextBlock& block) const {
    if (!block.isValid()) {
        return {};
    }

    const int number = block.blockNumber();
    // A block the height cache does not know yet (queried while the document is in the
    // middle of a change) gets the default line height
    // A block of a table has the row's top and height: its lines are placed in the row
    const qreal height = static_cast<size_t>(number) < m_blockHeights.size()
        ? blockHeight(lastBlockOfRow(number))
        : QFontMetricsF(document()->defaultFont()).height();
    return {0, blockY(number), documentWidth(), height};
}

}  // namespace kalahari::editor
