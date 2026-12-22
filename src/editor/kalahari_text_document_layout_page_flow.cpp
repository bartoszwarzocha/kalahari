// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_page_flow.cpp
/// @brief KalahariTextDocumentLayout: the positions of the blocks, and with page flow the
///        blocks placed on the pages, their lines across the ends of the pages

#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/detail/layout_internal.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_tables.h>

#include <QFontMetricsF>
#include <QPointF>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace kalahari::editor {

// =============================================================================
// Block Position Management
// =============================================================================

/// @brief One placing of the blocks in the page flow, from the first block to the last.
///
/// Blocks are placed in order, each where the one above ends. A laid out block whose place
/// on its page is the same as when its lines were placed keeps them (a block moved by whole
/// pages does too); the others are placed again.
///
/// Queried in the middle of a document change (Qt asks for block rects then), the cache is
/// out of step with the blocks: positions then come from the cached heights, without
/// touching any lines, and are computed again on the next query.
///
/// A block kept with the next one (a heading) starts on the next page when it would end its
/// own, the space it leaves belonging to the block above. The text after a page break starts
/// on the next page, the rest of the break's page belonging to the break.
class KalahariTextDocumentLayout::PageFlowPass {
public:
    explicit PageFlowPass(const KalahariTextDocumentLayout& layout)
        : m_layout(&layout),
          m_count(layout.m_blockHeights.size()),
          m_inStep(layout.document()->blockCount() == static_cast<int>(m_count)),
          m_withNotes(m_inStep && (!layout.footnoteNumbers().notes().empty() ||
                                   !layout.m_footnoteContext.otherEndnotes.empty())),
          m_withFloats(m_inStep && layout.m_hasFloats),
          m_y(layout.m_pageFlow.firstPageTop),  // below the text before it on its page
          m_block(layout.document()->begin()) {}

    /// @brief Place every block, then the endnotes after the last line
    void run() {
        for (m_index = 0; m_index < m_count; ++m_index, m_block = m_block.next()) {
            // An image the text flows around, with its caption: in a box of its own, taking
            // no room in the flow
            if (m_withFloats && m_layout->placeFloatsAt(m_index, m_block, m_y)) {
                m_lastSpacing = 0;
                continue;
            }
            const FlowEntry& entry = m_layout->m_blockFlowEntries[m_index];
            if ((entry.flags & FLOW_TABLE) != 0) {
                placeTableRow(entry);
            } else {
                placeBlock(entry);
            }
        }
        finish();
    }

private:
    /// @brief A row of a table goes on the next page as a whole when it does not fit in the
    ///        rest of its own, a row higher than a page (or one that may be) split between
    ///        pages; its blocks have its top. The footnotes of its cells go under it, on the
    ///        page where it ends.
    void placeTableRow(const FlowEntry& entry) {
        m_lastSpacing = 0;
        if ((entry.flags & FLOW_ROW_START) == 0) {
            m_layout->m_blockYPositions[m_index] = m_y;
            m_y += m_layout->m_blockHeights[m_index];
            return;
        }
        const size_t last = rowEnd();
        const auto [top, height] =
            m_layout->placeRow(m_index, last, m_y, m_inStep, headedTableFirst(entry));
        for (size_t k = m_index; k <= last; ++k) {
            m_layout->m_blockYPositions[k] = top;
        }
        m_y = top + height;
        const QTextBlock rowFirst = m_block;
        for (; m_index < last; ++m_index) {
            m_block = m_block.next();
        }
        if (m_withNotes && m_block.isValid()) {
            const std::vector<size_t> notes =
                m_layout->notesBetween(rowFirst.position(), m_block.position() + m_block.length(),
                                      NoteKind::Footnote);
            if (!notes.empty()) {
                m_layout->reserveNotes(m_y, notes);
            }
        }
    }

    /// @brief The last block of the row of the table that starts at the block placed now
    [[nodiscard]] size_t rowEnd() const {
        size_t last = m_index;
        while (last + 1 < m_count) {
            const std::uint16_t flags = m_layout->m_blockFlowEntries[last + 1].flags;
            if ((flags & FLOW_TABLE) == 0 || (flags & FLOW_ROW_START) != 0) {
                break;
            }
            ++last;
        }
        return last;
    }

    /// @brief The first block of the table of a row that repeats its header on the next pages;
    ///        -1: none
    [[nodiscard]] int headedTableFirst(const FlowEntry& entry) const {
        if (entry.header <= 0 || !m_inStep || !m_block.isValid()) {
            return -1;
        }
        const QTextTable* table = tableOf(m_block);
        return table != nullptr
                   ? m_layout->document()->findBlock(table->firstPosition()).blockNumber()
                   : -1;
    }

    /// @brief A block that is not part of a table, at its top on the page
    void placeBlock(const FlowEntry& entry) {
        m_y = blockTop(entry);
        m_layout->m_blockYPositions[m_index] = m_y;
        m_y += blockHeight(entry);
        // A page break ending the text leaves the next page in the document, empty
        m_lastSpacing =
            (entry.flags & FLOW_PAGE_BREAK) != 0 ? -2 * FLOW_EPSILON : entry.spaceAfter;
    }

    /// @brief The top of a block: on the next page after a page break before it, there too
    ///        when it is kept with the next block and would end its own
    [[nodiscard]] qreal blockTop(const FlowEntry& entry) const {
        qreal top = m_y;
        if ((entry.flags & FLOW_PAGE_BREAK_BEFORE) != 0 &&
            top - m_layout->pageTopOf(top) > FLOW_EPSILON) {
            top = m_layout->nextPageTop(top);
        }
        if ((entry.flags & FLOW_KEEP_WITH_NEXT) != 0) {
            top = m_layout->keptBlockTop(m_index, top);
        }
        return top;
    }

    /// @brief The height of the block placed now at its top (m_y) in the flow: estimated while
    ///        it waits for layout, the height its lines had there before, or its lines placed
    ///        anew
    [[nodiscard]] qreal blockHeight(const FlowEntry& entry) const {
        const size_t i = m_index;
        if (m_layout->m_blockPending[i] != 0) {
            return (entry.flags & FLOW_PAGE_BREAK) != 0
                       ? m_layout->nextPageTop(m_y) - m_y
                       : m_layout->flowEstimate(m_layout->m_blockHeights[i], m_y, entry);
        }
        if (m_withFloats && m_layout->wrapsBeside(i)) {
            return m_layout->wrapBlock(i, m_block, m_y);
        }
        // A block on a page whose top an image above and below the text takes (reserveTop())
        // is placed again too: the image may take another part of it now
        const qreal offset = std::fmod(m_y, m_layout->m_pageFlow.pitch);
        const bool withPageNotes = placedWithNotes(entry);
        const qreal flowHeight = m_layout->m_blockFlowHeights[i];
        if (!withPageNotes && std::abs(m_layout->m_blockFlowOffsets[i] - offset) < FLOW_EPSILON &&
            !m_layout->touchesTops(m_y, flowHeight)) {
            return flowHeight;
        }
        if (!m_inStep || !m_block.isValid() || m_block.layout() == nullptr) {
            return m_layout->m_blockFlowOffsets[i] == FLOW_UNPLACED ? m_layout->m_blockHeights[i]
                                                                    : flowHeight;
        }
        const qreal height = m_layout->paginateBlock(m_block, m_y, m_layout->blockMetrics(m_block));
        m_layout->m_blockFlowOffsets[i] =
            withPageNotes || m_layout->touchesTops(m_y, height) ? FLOW_PLACE_AGAIN : offset;
        m_layout->m_blockFlowHeights[i] = height;
        return height;
    }

    /// @brief A block with notes, or on a page with notes, is placed again: the notes may take
    ///        another part of the page now
    [[nodiscard]] bool placedWithNotes(const FlowEntry& entry) const {
        if (!m_withNotes) {
            return false;
        }
        return (entry.flags & FLOW_NOTES) != 0 ||
               m_layout->flowPageOf(m_y) <=
                   m_layout->m_notesLastPage;
    }

    /// @brief The height of the document and the bottom of its content; the endnotes after
    ///        the last line, the pages ending with the last of the notes
    void finish() {
        m_layout->m_cachedDocumentHeight = m_layout->floatsBottom(m_y);
        m_layout->m_contentBottom = m_layout->floatsBottom(m_y - m_lastSpacing);
        if (m_withNotes) {
            m_layout->m_contentBottom = m_layout->placeEndnotes(m_layout->m_contentBottom);
            if (m_layout->m_notesLastPage >= 0) {
                m_layout->m_contentBottom =
                    std::max(m_layout->m_contentBottom,
                             (m_layout->m_notesLastPage * m_layout->m_pageFlow.pitch) + 1.0);
            }
        }
        m_layout->m_positionsDirty = !m_inStep;
    }

    const KalahariTextDocumentLayout* m_layout;  ///< Not null: the layout whose places it fills
    size_t m_count;     ///< The blocks of the cache
    bool m_inStep;      ///< The cache is in step with the document's blocks
    bool m_withNotes;   ///< The notes take the bottom of the pages, the endnotes the end
    bool m_withFloats;  ///< Images the text flows around
    qreal m_y;          ///< Where the next block goes
    qreal m_lastSpacing = 0;  ///< The space after the last block placed
    QTextBlock m_block;       ///< The block placed now
    size_t m_index = 0;       ///< Its number
};

void KalahariTextDocumentLayout::updateBlockPositions() const {
    if (!m_positionsDirty) {
        return;
    }

    m_blockYPositions.resize(m_blockHeights.size());
    resetFloats();
    if (!m_pageFlow.enabled) {
        placeContinuously();
        return;
    }
    m_headerRepeats.clear();
    m_pageNotes.clear();
    m_notesLastPage = -1;
    m_endnoteLines.clear();
    m_endnotesTop = -1.0;
    PageFlowPass(*this).run();
}

void KalahariTextDocumentLayout::placeContinuously() const {
    // Each block where the one above ends, with the room under it; the lines of a paragraph
    // beside an image the text flows around in the room the image leaves. Queried in the
    // middle of a document change, the blocks keep their lines.
    const size_t count = m_blockHeights.size();
    const bool withFloats =
        m_hasFloats && document()->blockCount() == static_cast<int>(count);
    qreal y = 0;
    QTextBlock block = document()->begin();
    for (size_t i = 0; i < count; ++i, block = block.next()) {
        if (withFloats && placeFloatsAt(i, block, y)) {
            continue;
        }
        m_blockYPositions[i] = y;
        const qreal height = withFloats && wrapsBeside(i) ? wrapBlock(i, block, y)
                                                          : m_blockHeights[i];
        y += height + m_blockSpaceBelow[i];
    }
    m_cachedDocumentHeight = floatsBottom(y);
    m_contentBottom = m_cachedDocumentHeight;
    m_positionsDirty = false;
}

qreal KalahariTextDocumentLayout::flowLineTop(qreal top, qreal height, qreal notes) const {
    const qreal pitch = m_pageFlow.pitch;
    qreal placed = top;
    for (;;) {
        const qreal page = flowPageOf(placed);
        const qreal areaHeight = flowAreaHeight(page);
        const bool reduced = areaHeight < m_pageFlow.textHeight - FLOW_EPSILON;  // by notes
        const qreal offset = placed - (page * pitch);
        // Below an image above and below the text at the top of the area (reserveTop())
        if (const qreal areaTop = areaTopOf(page); offset < areaTop - FLOW_EPSILON) {
            placed = (page * pitch) + areaTop;
            continue;
        }
        // The notes of the line need the line above them on a page without notes yet
        const qreal needed = notes > 0.0 ? notes + (reduced ? 0.0 : noteSeparatorRoom()) : 0.0;
        const bool betweenAreas = offset >= areaHeight - FLOW_EPSILON;
        // A line at the top of a whole area stays even when it is taller than the area:
        // moving it on would not make it fit; an area made smaller by notes it leaves
        const bool crossesEnd = (offset > FLOW_EPSILON || reduced) &&
                                offset + height + needed > areaHeight + FLOW_EPSILON;
        if (!betweenAreas && !crossesEnd) {
            return placed;
        }
        placed = (page + 1.0) * pitch;
    }
}

/// @brief The lines of a laid out block placed in the page flow: line boxes are stacked as
///        layoutBlock() stacks them; a page break moves a line and all lines after it down to
///        the next text area. A page break's own line stays where it is (a thin line that says
///        why the page ends there): it may end in the page's margin.
class KalahariTextDocumentLayout::BlockPagination {
public:
    BlockPagination(const KalahariTextDocumentLayout& layout, const QTextBlock& block, qreal top,
                    const BlockMetrics& metrics)
        : m_layout(&layout),
          m_block(block),
          m_top(top),
          m_metrics(&metrics),
          m_lines(block.layout()),
          m_empty(m_lines->text().isEmpty()),
          m_count(m_lines->lineCount()),
          m_lineNotes(notesOfLines()),
          m_firstPage(static_cast<size_t>(
              std::max<qreal>(0.0, layout.flowPageOf(top)))),
          m_notesBefore(pageNotesBefore()),
          m_notesLastBefore(layout.m_notesLastPage),
          m_breakBefore(static_cast<size_t>(m_count), 0),
          m_pages(static_cast<size_t>(m_count), 0.0) {}

    /// @brief Place the lines, again while lines kept together move on to the next page
    /// @return The height of the block in the flow, with its spacing above and below
    qreal run() {
        place();
        if (m_metrics->pageBreak) {
            return m_layout->nextPageTop(m_top) - m_top;
        }
        for (int round = 0; round < KEEP_LINES_ROUNDS && m_pages.front() != m_pages.back();
             ++round) {
            if (!markKeptLines()) {
                break;
            }
            place();
        }
        return m_natural + m_shift + m_metrics->spaceAfter;
    }

private:
    /// @brief The footnotes of each line (with page flow they take the bottom of its page);
    ///        empty: the block has none
    [[nodiscard]] std::vector<std::vector<size_t>> notesOfLines() const {
        const std::vector<size_t> notes = m_layout->notesBetween(
            m_block.position(), m_block.position() + m_block.length(), NoteKind::Footnote);
        if (notes.empty()) {
            return {};
        }
        std::vector<std::vector<size_t>> lineNotes(static_cast<size_t>(m_count));
        const std::vector<NotePlace>& places = m_layout->footnoteNumbers().notes();
        for (const size_t index : notes) {
            const QTextLine line =
                m_lines->lineForTextPosition(places[index].position - m_block.position());
            if (line.isValid()) {
                lineNotes[static_cast<size_t>(line.lineNumber())].push_back(index);
            }
        }
        return lineNotes;
    }

    /// @brief The notes of the pages from the block's on as they were before it: they are
    ///        placed again with its lines
    [[nodiscard]] std::vector<PageNotes> pageNotesBefore() const {
        if (m_lineNotes.empty() || m_firstPage >= m_layout->m_pageNotes.size()) {
            return {};
        }
        return {m_layout->m_pageNotes.begin() + static_cast<std::ptrdiff_t>(m_firstPage),
                m_layout->m_pageNotes.end()};
    }

    /// @brief Place every line from the block's top, the notes of the pages as before it
    void place() {
        m_natural = m_metrics->spaceBefore;
        m_shift = 0;
        if (!m_lineNotes.empty()) {
            m_layout->m_pageNotes.resize(std::min(m_layout->m_pageNotes.size(), m_firstPage));
            m_layout->m_pageNotes.insert(m_layout->m_pageNotes.end(), m_notesBefore.begin(),
                                        m_notesBefore.end());
            m_layout->m_notesLastPage = m_notesLastBefore;
        }
        for (int i = 0; i < m_count; ++i) {
            placeLine(i);
        }
    }

    /// @brief Place a line below the lines before it, its notes at the bottom of its page
    void placeLine(int i) {
        const auto index = static_cast<size_t>(i);
        QTextLine line = m_lines->lineAt(i);
        const qreal excess = m_layout->imageExcess(m_block, line, *m_metrics);
        const qreal boxHeight = lineBoxHeight(line, *m_metrics, m_empty, excess);
        const qreal boxTop = m_top + m_natural + m_shift;
        const std::vector<size_t>* ownNotes =
            m_lineNotes.empty() || m_lineNotes[index].empty() ? nullptr : &m_lineNotes[index];
        const qreal placed = lineTop(index, boxTop, boxHeight,
                                     ownNotes != nullptr ? m_layout->notesNeeded(*ownNotes) : 0.0);
        if (ownNotes != nullptr) {
            m_layout->reserveNotes(placed + boxHeight, *ownNotes);
        }
        m_shift += placed - boxTop;
        m_pages[index] = m_layout->flowPageOf(placed);
        line.setPosition(
            QPointF(line.x(), m_natural + m_shift + lineTopInBox(line, *m_metrics, m_empty, excess)));
        m_natural += boxHeight;
    }

    /// @brief The top of a line box in the flow (flowLineTop()); one marked to start the next
    ///        text area there: below an image above and below the text that takes the top of
    ///        its page (reserveTop()), as flowLineTop() places a line
    [[nodiscard]] qreal lineTop(size_t index, qreal boxTop, qreal boxHeight, qreal needed) const {
        const qreal pitch = m_layout->m_pageFlow.pitch;
        const qreal placed =
            m_metrics->pageBreak ? boxTop : m_layout->flowLineTop(boxTop, boxHeight, needed);
        const qreal page = m_layout->flowPageOf(placed);
        if (m_breakBefore[index] != 0 &&
            placed - (page * pitch) > m_layout->areaTopOf(page) + FLOW_EPSILON) {
            return m_layout->flowLineTop(m_layout->nextPageTop(placed), boxHeight, needed);
        }
        return placed;
    }

    /// @brief Mark a line to start the next text area, though it would fit in its own: to
    ///        keep the first or the last two lines of the paragraph together, or all of them
    /// @return Whether a line was marked (the lines are placed again)
    bool markKeptLines() {
        const qreal linesHeight = m_natural - m_metrics->spaceBefore;
        if (m_metrics->keepTogether &&
            linesHeight <= m_layout->m_pageFlow.textHeight + FLOW_EPSILON) {
            return startOnNextPage();
        }
        if (!m_metrics->widowControl || m_count < 2) {
            return false;
        }
        // The first line alone at the end of a page goes on with the second; the last line
        // alone at the top of a page takes the line before it
        const auto last = static_cast<size_t>(m_count - 1);
        if (m_pages[0] != m_pages[1]) {
            return startOnNextPage();
        }
        if (m_pages[last] != m_pages[last - 1] && m_breakBefore[last - 1] == 0) {
            m_breakBefore[last - 1] = 1;
            return true;
        }
        return false;
    }

    /// @brief The whole paragraph on the next page: the breaks marked before are not needed
    /// @return Whether it was not there already
    bool startOnNextPage() {
        if (m_breakBefore[0] != 0) {
            return false;
        }
        std::ranges::fill(m_breakBefore, 0);
        m_breakBefore[0] = 1;
        return true;
    }

    const KalahariTextDocumentLayout* m_layout;  ///< Not null: the layout of the block
    QTextBlock m_block;              ///< The block placed
    qreal m_top;                     ///< Its top in the document
    const BlockMetrics* m_metrics;   ///< Not null: its style's metrics
    QTextLayout* m_lines;            ///< Its lines
    bool m_empty;                    ///< It has no text
    int m_count;                     ///< Its lines
    std::vector<std::vector<size_t>> m_lineNotes;  ///< notesOfLines()
    size_t m_firstPage;                            ///< The page of its top
    std::vector<PageNotes> m_notesBefore;          ///< pageNotesBefore()
    int m_notesLastBefore;                ///< The last page with notes before it
    std::vector<char> m_breakBefore;      ///< The lines marked to start the next text area
    std::vector<qreal> m_pages;           ///< The page of each line
    qreal m_natural = 0;  ///< Box top within the block without page breaks
    qreal m_shift = 0;    ///< How far page breaks moved the lines so far
};

qreal KalahariTextDocumentLayout::paginateBlock(const QTextBlock& block, qreal top,
                                                const BlockMetrics& metrics) const {
    QTextLayout* layout = block.layout();
    const int count = layout->lineCount();
    if (count == 0) {
        // No lines (not laid out by this layout): the block keeps its default height
        const qreal height = QFontMetricsF(document()->defaultFont()).height();
        const qreal natural = metrics.spaceBefore;
        const qreal shift = flowLineTop(top + natural, height) - (top + natural);
        return metrics.pageBreak ? nextPageTop(top) - top
                                 : natural + height + shift + metrics.spaceAfter;
    }

    // A list of figures goes on to the next pages as the lines of a paragraph do, row by row:
    // its line at the top of its first row, the block as high as its rows on the pages
    if (count == 1 && blockObject(block) == TextObject::FigureList) {
        QTextLine line = layout->lineAt(0);
        const FigureListPlacement& placement = figureListPlacement();
        const std::vector<qreal> tops = figureListTops(top + metrics.spaceBefore);
        if (!tops.empty() && tops.size() == placement.rows.size()) {
            line.setPosition(QPointF(line.x(), metrics.spaceBefore + tops.front()));
            return metrics.spaceBefore + tops.back() + placement.rows.back().height +
                   metrics.spaceAfter;
        }
    }
    return BlockPagination(*this, block, top, metrics).run();
}

qreal KalahariTextDocumentLayout::flowEstimate(qreal height, qreal top,
                                               const FlowEntry& entry) const {
    // The estimate is a whole number of estimated lines; they are placed as lines are
    const qreal lineHeight = entry.estimatedLineHeight;
    const int lines = std::max(
        1, static_cast<int>(std::lround((height - entry.spaceBefore - entry.spaceAfter) / lineHeight)));
    qreal y = top + entry.spaceBefore;
    for (int i = 0; i < lines; ++i) {
        y = flowLineTop(y, lineHeight) + lineHeight;
    }
    return y - top + entry.spaceAfter;
}

qreal KalahariTextDocumentLayout::flowPageOf(qreal y) const {
    return std::floor((y + FLOW_EPSILON) / m_pageFlow.pitch);
}

qreal KalahariTextDocumentLayout::pageTopOf(qreal y) const {
    return flowPageOf(y) * m_pageFlow.pitch;
}

qreal KalahariTextDocumentLayout::nextPageTop(qreal y) const {
    return (flowPageOf(y) + 1.0) * m_pageFlow.pitch;
}

qreal KalahariTextDocumentLayout::keptBlockTop(size_t index, qreal top) const {
    // The blocks kept with the next one from this one on, and the paragraph after them
    const size_t count = m_blockHeights.size();
    qreal needed = 0;  // from the top down to the end of that paragraph's first line
    size_t next = index;
    for (; next < count && (m_blockFlowEntries[next].flags & FLOW_KEEP_WITH_NEXT) != 0; ++next) {
        needed += m_blockHeights[next];
    }
    const auto breaksPage = [this](size_t block) {
        const std::uint16_t flags = m_blockFlowEntries[block].flags;
        return (flags & FLOW_PAGE_BREAK) != 0 || (flags & FLOW_PAGE_BREAK_BEFORE) != 0;
    };
    if (next >= count || breaksPage(next)) {
        return top;  // nothing to keep them with: they stay where the text puts them
    }
    needed += m_blockFlowEntries[next].lead;

    // They move only from below the top of a text area, and only when they fit in the next
    // one (a longer run would not fit there either)
    const qreal pitch = m_pageFlow.pitch;
    const qreal page = flowPageOf(top);
    const qreal areaHeight = flowAreaHeight(page);
    const qreal offset = top - (page * pitch);
    const bool fits = offset + needed <= areaHeight + FLOW_EPSILON;
    if (offset <= FLOW_EPSILON || fits || needed > areaHeight + FLOW_EPSILON) {
        return top;
    }
    return nextPageTop(top);
}

qreal KalahariTextDocumentLayout::flowDocumentHeight() const {
    // The page holding the bottom of the last line ends the document
    const qreal bottom = std::max<qreal>(0.0, m_contentBottom - FLOW_EPSILON);
    const qreal lastPage = std::floor(bottom / m_pageFlow.pitch);
    return (lastPage * m_pageFlow.pitch) + m_pageFlow.textHeight;
}

}  // namespace kalahari::editor
