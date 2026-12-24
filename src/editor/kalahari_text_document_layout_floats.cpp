// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_floats.cpp
/// @brief KalahariTextDocumentLayout: the images the text flows around - beside the text (on
///        the left or the right of the text column) or above and below it; with page flow
///        such an image goes on to the next page when it does not fit in the rest of its own,
///        and the text after it fills that rest

#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>

#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The narrowest room beside an image a line takes, in centimeters: with less, the line goes
/// on below the image
constexpr qreal NARROWEST_BESIDE_CENTIMETERS = 2.5;

/// Times a line is fitted beside the images: where the height of the line before puts it,
/// again where its own height (and its notes) put it; one more for each image beside the text
/// (below which a line may go)
constexpr int FIT_ROUNDS = 3;

bool isSquare(ImageWrap wrap) {
    return wrap == ImageWrap::SquareLeft || wrap == ImageWrap::SquareRight;
}

}  // namespace

/// @brief What laying out the lines of a block beside the images needs, and what it gives
struct KalahariTextDocumentLayout::WrapLines {
    QTextBlock block;                       ///< The block whose lines these are
    const BlockMetrics* metrics = nullptr;  ///< Not null: the block's metrics
    LineFrame frame;
    qreal top = 0.0;               ///< The block's top (document coordinates)
    bool paged = false;            ///< With page flow
    std::vector<size_t> notes;     ///< Its footnotes (indices of footnoteNumbers())
    std::vector<char> breakBefore; ///< Per line: it starts the next text area
    std::vector<qreal> pages;      ///< Per line: the page it is on (page flow)
    qreal linesHeight = 0.0;       ///< Its line boxes together, without page breaks
};

// =============================================================================
// The images and their blocks
// =============================================================================

void KalahariTextDocumentLayout::addFloat(FlowEntry& entry, const QTextBlock& block) const {
    // In a cell of a table an image is a part of its line (floatingImage())
    const std::optional<ImageProperties> image = floatingImage(block);
    if (!image) {
        return;
    }
    entry.flags |= FLOW_FLOAT;
    entry.floatWrap = image->wrap;
    entry.floatSize = imageSize(block, *image);
    entry.floatGap = std::round(image->spaceBeside * packagePixels());
    m_hasFloats = true;
}

std::optional<KalahariTextDocumentLayout::FloatRun> KalahariTextDocumentLayout::floatRunAt(
    size_t index, const QTextBlock& block) const {
    const size_t count = m_blockFlowEntries.size();
    if ((m_blockFlowEntries[index].flags & FLOW_FLOAT) == 0) {
        // The caption above the image of the next block starts its blocks
        if (index + 1 >= count || (m_blockFlowEntries[index + 1].flags & FLOW_FLOAT) == 0 ||
            captionBlockOf(block.next()) != block) {
            return std::nullopt;
        }
        return FloatRun{.first = index, .image = index + 1, .last = index + 1};
    }
    const QTextBlock caption = captionBlockOf(block);
    if (caption.isValid() && caption == block.previous()) {
        return std::nullopt;  // its blocks start with its caption above it
    }
    if (caption.isValid() && caption == block.next() && index + 1 < count) {
        return FloatRun{.first = index, .image = index, .last = index + 1};
    }
    return FloatRun{.first = index, .image = index, .last = index};
}

bool KalahariTextDocumentLayout::placeFloatsAt(size_t& index, QTextBlock& block, qreal& y) const {
    if (!m_hasFloats) {
        return false;
    }
    pruneFloats(y);
    const FlowEntry& entry = m_blockFlowEntries[index];
    const std::optional<FloatRun> run = floatRunAt(index, block);
    if (!run) {
        // A row of a table and an object (a line, a break) take the whole width: below the
        // images beside the text
        const bool row = (entry.flags & FLOW_ROW_START) != 0;
        const bool object =
            (entry.flags & FLOW_TABLE) == 0 && blockObject(block) != TextObject::None;
        if (!m_activeFloats.empty() && (row || object)) {
            y = belowFloats(y);
        }
        return false;
    }
    if (!isSquare(m_blockFlowEntries[run->image].floatWrap)) {
        y = belowFloats(y);  // above and below the text: all the width
    }
    if (!placeFloat(*run, block, y)) {
        return false;
    }
    // Its blocks take no room in the flow; in the continuous views the room under them stays
    for (; index < run->last; ++index, block = block.next()) {
        y += m_pageFlow.enabled ? 0.0 : m_blockSpaceBelow[index];
    }
    y += m_pageFlow.enabled ? 0.0 : m_blockSpaceBelow[index];
    return true;
}

std::optional<KalahariTextDocumentLayout::FloatBox> KalahariTextDocumentLayout::floatBoxOf(
    const FloatRun& run, const QTextBlock& first, qreal y) const {
    const FlowEntry& entry = m_blockFlowEntries[run.image];
    const ImageWrap wrap = entry.floatWrap;
    const bool square = isSquare(wrap);
    if (!square && !m_pageFlow.enabled) {
        return std::nullopt;  // above and below the text: where the text puts it
    }
    const auto from = static_cast<std::ptrdiff_t>(run.first);
    const auto to = static_cast<std::ptrdiff_t>(run.last) + 1;
    if (std::any_of(m_blockPending.begin() + from, m_blockPending.begin() + to,
                    [](char pending) { return pending != 0; })) {
        return std::nullopt;  // its lines are not laid out yet: estimated, in the flow
    }

    // Its box: beside the text as wide as the image, its caption's lines as wide; above and
    // below the text its blocks as they are
    const qreal textWidth = wrapWidth();
    const qreal width =
        square ? std::clamp<qreal>(entry.floatSize.width(), 1.0, textWidth) : textWidth;
    const qreal flowHeight =
        std::accumulate(m_blockHeights.begin() + from, m_blockHeights.begin() + to, 0.0);
    qreal top = floatTop(y, square ? 0.0 : flowHeight, wrap);
    if (!square && top <= y + FLOW_EPSILON) {
        return std::nullopt;  // it fits where it is: in the flow
    }
    FloatBox box;
    qreal height = 0.0;
    QTextBlock block = first;
    for (size_t k = run.first; k <= run.last; ++k, block = block.next()) {
        const BlockMetrics& metrics = blockMetrics(block);
        box.tops.push_back(height);
        LineFrame frame = lineFrame(block, metrics);
        if (square) {
            frame.left = 0.0;
            frame.right = width;
            frame.firstIndent = 0.0;
        }
        height += stackLines(block, metrics, frame);
    }
    if (square) {
        top = floatTop(y, height, wrap);
    }
    const qreal x = wrap == ImageWrap::SquareRight ? textWidth - width : 0.0;
    box.rect = QRectF(x, top, width, height);
    return box;
}

bool KalahariTextDocumentLayout::placeFloat(const FloatRun& run, const QTextBlock& first,
                                            qreal y) const {
    const std::optional<FloatBox> box = floatBoxOf(run, first, y);
    if (!box) {
        return false;
    }
    // Its blocks where the text puts them, with no height in the flow; their lines in its box
    QTextBlock block = first;
    for (size_t k = run.first; k <= run.last; ++k, block = block.next()) {
        shiftLines(block, box->rect.left(), box->rect.top() - y + box->tops[k - run.first]);
        m_blockYPositions[k] = y;
        m_blockFlowOffsets[k] = FLOW_WRAPPED;
        m_blockFlowHeights[k] = 0.0;
    }
    const FlowEntry& entry = m_blockFlowEntries[run.image];
    m_floats.push_back(
        FloatPlace{.first = run.first,
                   .image = run.image,
                   .last = run.last,
                   .wrap = entry.floatWrap,
                   .rect = box->rect,
                   .gap = entry.floatGap});
    if (isSquare(entry.floatWrap)) {
        m_activeFloats.push_back(m_floats.size() - 1);
    } else {
        reserveTop(box->rect.top(), box->rect.height());
    }
    return true;
}

qreal KalahariTextDocumentLayout::floatTop(qreal y, qreal height, ImageWrap wrap) const {
    // On its page when it fits there, else at the top of the next one; below another image on
    // its side
    qreal top = y;
    for (size_t round = 0; round <= m_activeFloats.size(); ++round) {
        if (m_pageFlow.enabled) {
            top = topOnPage(top, height);
        }
        qreal below = top;
        for (const size_t index : m_activeFloats) {
            const FloatPlace& place = m_floats[index];
            if (place.wrap == wrap && place.rect.top() < top + std::max(height, 1.0) &&
                place.rect.bottom() > top + FLOW_EPSILON) {
                below = std::max(below, place.rect.bottom());
            }
        }
        if (below <= top + FLOW_EPSILON) {
            return top;
        }
        top = below;
    }
    return top;
}

qreal KalahariTextDocumentLayout::topOnPage(qreal top, qreal height) const {
    const qreal pitch = m_pageFlow.pitch;
    const qreal page = flowPageOf(top);
    const qreal areaTop = areaTopOf(page);
    const qreal offset = std::max(top - (page * pitch), areaTop);
    // At the top of a text area it stays, as a line does, though it is higher than the area
    if (offset <= areaTop + FLOW_EPSILON ||
        offset + height <= flowAreaHeight(page) + FLOW_EPSILON) {
        return (page * pitch) + offset;
    }
    const qreal next = page + 1.0;
    return (next * pitch) + areaTopOf(next);
}

qreal KalahariTextDocumentLayout::areaTopOf(qreal page) const {
    const auto index = static_cast<size_t>(std::max<qreal>(0.0, page));
    return page >= 0.0 && index < m_pageTops.size() ? m_pageTops[index] : 0.0;
}

bool KalahariTextDocumentLayout::touchesTops(qreal top, qreal height) const {
    if (m_pageTops.empty()) {
        return false;
    }
    const qreal pitch = m_pageFlow.pitch;
    const auto first = static_cast<int>(flowPageOf(top));
    const int last =
        std::max(first, static_cast<int>(std::floor((top + height - FLOW_EPSILON) / pitch)));
    for (int page = first; page <= last; ++page) {
        if (areaTopOf(static_cast<qreal>(page)) > FLOW_EPSILON) {
            return true;
        }
    }
    return false;
}

void KalahariTextDocumentLayout::reserveTop(qreal top, qreal height) const {
    const qreal page = flowPageOf(top);
    const auto index = static_cast<size_t>(std::max<qreal>(0.0, page));
    if (index >= m_pageTops.size()) {
        m_pageTops.resize(index + 1, 0.0);
    }
    m_pageTops[index] = std::max(m_pageTops[index], top + height - (page * m_pageFlow.pitch));
}

void KalahariTextDocumentLayout::resetFloats() const {
    m_floats.clear();
    m_activeFloats.clear();
    m_pageTops.clear();
}

qreal KalahariTextDocumentLayout::floatsBottom(qreal bottom) const {
    for (const FloatPlace& place : m_floats) {
        bottom = std::max(bottom, place.rect.bottom());
    }
    return bottom;
}

void KalahariTextDocumentLayout::pruneFloats(qreal y) const {
    std::erase_if(m_activeFloats, [this, y](size_t index) {
        return m_floats[index].rect.bottom() <= y + FLOW_EPSILON;
    });
}

qreal KalahariTextDocumentLayout::belowFloats(qreal y) const {
    qreal below = y;
    for (const size_t index : m_activeFloats) {
        if (const QRectF& rect = m_floats[index].rect; rect.top() <= y + FLOW_EPSILON) {
            below = std::max(below, rect.bottom());
        }
    }
    pruneFloats(below);
    return below;
}

// =============================================================================
// Lines
// =============================================================================

KalahariTextDocumentLayout::LineFrame KalahariTextDocumentLayout::lineFrame(
    const QTextBlock& block, const BlockMetrics& metrics, const CellPlacement* cell) const {
    // The lines lie between the margins of the style, in a cell between those of its text.
    // The first-line indent belongs to paragraphs whose lines start at their leading edge
    // (left-aligned and justified ones), never more than half of the line (a negative one, a
    // hanging indent, never out of the left margin). A list item's first line starts after
    // its number. A paragraph of a table has no first-line indent: the cell's text starts at
    // its edge.
    const qreal textWidth = wrapWidth();
    const qreal width = cell != nullptr ? cell->width : textWidth;
    const qreal lineWidth = std::max<qreal>(1.0, width - metrics.leftMargin - metrics.rightMargin);
    const Qt::Alignment own = ownAlignment(block.blockFormat());
    const Qt::Alignment alignment = own != Qt::Alignment() ? own : metrics.alignment;
    const bool leadingAligned = !(alignment & (Qt::AlignRight | Qt::AlignHCenter));
    qreal ownIndent = metrics.firstLineIndent;
    if (metrics.listItem) {
        ownIndent = markerOverflow(block, metrics);
    } else if (cell != nullptr) {
        ownIndent = 0.0;
    }
    LineFrame frame;
    frame.left = metrics.leftMargin;
    frame.right = metrics.leftMargin + lineWidth;
    frame.firstIndent =
        leadingAligned ? std::clamp(ownIndent, -metrics.leftMargin, lineWidth / 2) : 0.0;
    frame.rightToLeft = block.textDirection() == Qt::RightToLeft;
    frame.empty = block.length() <= 1;
    return frame;
}

qreal KalahariTextDocumentLayout::stackLines(const QTextBlock& block, const BlockMetrics& metrics,
                                             const LineFrame& frame) const {
    // As layoutBlock() stacks them, between the edges of the frame
    QTextLayout* layout = block.layout();
    layout->beginLayout();
    qreal y = metrics.spaceBefore;
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        const qreal indent = line.lineNumber() == 0 ? frame.firstIndent : 0.0;
        line.setLineWidth(std::max<qreal>(1.0, frame.right - frame.left - indent));
        const qreal excess = imageExcess(block, line, metrics);
        line.setPosition(QPointF(frame.left + (frame.rightToLeft ? 0.0 : indent),
                                 y + lineTopInBox(line, metrics, frame.empty, excess)));
        y += lineBoxHeight(line, metrics, frame.empty, excess);
    }
    layout->endLayout();
    return y + metrics.spaceAfter;
}

void KalahariTextDocumentLayout::shiftLines(const QTextBlock& block, qreal dx, qreal dy) {
    QTextLayout* layout = block.layout();
    for (int i = 0; i < layout->lineCount(); ++i) {
        QTextLine line = layout->lineAt(i);
        line.setPosition(line.position() + QPointF(dx, dy));
    }
}

KalahariTextDocumentLayout::SideRoom KalahariTextDocumentLayout::sideRoom(
    qreal y, qreal height, const LineFrame& frame) const {
    SideRoom room{.left = frame.left, .right = frame.right, .below = -1.0};
    for (const size_t index : m_activeFloats) {
        const FloatPlace& place = m_floats[index];
        if (y + height <= place.rect.top() + FLOW_EPSILON ||
            y >= place.rect.bottom() - FLOW_EPSILON) {
            continue;
        }
        if (place.wrap == ImageWrap::SquareLeft) {
            room.left = std::max(room.left, place.rect.right() + place.gap);
        } else {
            room.right = std::min(room.right, place.rect.left() - place.gap);
        }
        room.below = std::max(room.below, place.rect.bottom());
    }
    return room;
}

KalahariTextDocumentLayout::LineRoom KalahariTextDocumentLayout::roomBeside(
    qreal top, qreal height, const LineFrame& frame, qreal indent) const {
    const qreal pixels = packagePixels();
    const qreal narrowest = NARROWEST_BESIDE_CENTIMETERS * POINTS_PER_CENTIMETRE * pixels;
    const qreal shift = frame.rightToLeft ? 0.0 : indent;
    qreal y = top;
    for (size_t round = 0; round <= m_activeFloats.size(); ++round) {
        const SideRoom room = sideRoom(y, height, frame);
        const qreal width = room.right - room.left - indent;
        if (room.below < 0.0 || width >= narrowest) {
            return LineRoom{.top = y, .x = room.left + shift, .width = std::max<qreal>(1.0, width)};
        }
        y = room.below;  // too little room beside them: below them
    }
    return LineRoom{.top = y,
                    .x = frame.left + shift,
                    .width = std::max<qreal>(1.0, frame.right - frame.left - indent)};
}

bool KalahariTextDocumentLayout::wrapsBeside(size_t index) const {
    // A laid out paragraph (not of a table) beside the images, or laid out beside them before
    return m_blockPending[index] == 0 && (m_blockFlowEntries[index].flags & FLOW_TABLE) == 0 &&
           (!m_activeFloats.empty() || m_blockFlowOffsets[index] == FLOW_WRAPPED);
}

qreal KalahariTextDocumentLayout::wrapBlock(size_t index, const QTextBlock& block,
                                            qreal top) const {
    const int linesBefore = block.layout()->lineCount();
    const qreal height = m_activeFloats.empty() ? layOutAcross(index, block, top)
                                                : layOutBeside(index, block, top);
    if (block.layout()->lineCount() != linesBefore) {
        m_marginCountsFrom = std::min(m_marginCountsFrom, static_cast<int>(index));
    }
    return height;
}

qreal KalahariTextDocumentLayout::layOutAcross(size_t index, const QTextBlock& block,
                                               qreal top) const {
    // No image beside it any more: its lines across the whole width again
    const BlockMetrics& metrics = blockMetrics(block);
    qreal extent = 0.0;
    qreal lead = 0.0;
    const qreal natural = layoutBlock(block, &extent, block.layout()->cacheEnabled(), &lead);
    m_blockFlowHeights[index] = 0.0;
    if (!m_pageFlow.enabled) {
        m_blockFlowOffsets[index] = FLOW_UNPLACED;
        return natural;
    }
    m_blockFlowOffsets[index] = FLOW_PLACE_AGAIN;
    const qreal height = paginateBlock(block, top, metrics);
    m_blockFlowHeights[index] = height;
    return height;
}

qreal KalahariTextDocumentLayout::layOutBeside(size_t index, const QTextBlock& block,
                                               qreal top) const {
    const BlockMetrics& metrics = blockMetrics(block);
    WrapLines wrap{.block = block,
                   .metrics = &metrics,
                   .frame = lineFrame(block, metrics),
                   .top = top,
                   .paged = m_pageFlow.enabled,
                   .notes = {},
                   .breakBefore = {},
                   .pages = {},
                   .linesHeight = 0.0};
    if (wrap.paged) {
        wrap.notes = notesBetween(block.position(), block.position() + block.length(),
                                  NoteKind::Footnote);
    }
    // The notes of the pages from the block's on as they were before it: placed again with
    // its lines
    const auto firstPage =
        static_cast<size_t>(wrap.paged ? std::max<qreal>(0.0, flowPageOf(top)) : 0.0);
    const std::vector<PageNotes> notesBefore =
        wrap.notes.empty() || firstPage >= m_pageNotes.size()
            ? std::vector<PageNotes>{}
            : std::vector<PageNotes>(m_pageNotes.begin() + static_cast<std::ptrdiff_t>(firstPage),
                                     m_pageNotes.end());
    const int notesLastBefore = m_notesLastPage;
    qreal height = linesBeside(wrap);
    for (int round = 0; round < KEEP_LINES_ROUNDS && wrap.paged && !metrics.pageBreak &&
                        wrap.pages.size() > 1 && wrap.pages.front() != wrap.pages.back() &&
                        keepLines(wrap);
         ++round) {
        if (!wrap.notes.empty()) {
            m_pageNotes.resize(std::min(m_pageNotes.size(), firstPage));
            m_pageNotes.insert(m_pageNotes.end(), notesBefore.begin(), notesBefore.end());
            m_notesLastPage = notesLastBefore;
        }
        height = linesBeside(wrap);
    }
    m_blockFlowOffsets[index] = FLOW_WRAPPED;
    m_blockFlowHeights[index] = height;
    return height;
}

qreal KalahariTextDocumentLayout::linesBeside(WrapLines& wrap) const {
    // Each line is laid out where it goes: beside the images in the room they leave, below
    // them when that is too little; with page flow on the pages as paginateBlock() places the
    // lines of a paragraph
    QTextLayout* layout = wrap.block.layout();
    const BlockMetrics& metrics = *wrap.metrics;
    wrap.pages.clear();
    wrap.linesHeight = 0.0;
    qreal bottom = wrap.top + metrics.spaceBefore;  // of the last line's box
    qreal box = boxHeightOf(metrics.emptyLineHeight, metrics);
    layout->beginLayout();
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        std::vector<size_t> own;
        const LineRoom room = fitLine(line, wrap, bottom, box, own);
        if (!own.empty()) {
            reserveNotes(room.top + box, own);
        }
        if (wrap.paged) {
            wrap.pages.push_back(flowPageOf(room.top));
        }
        const qreal excess = imageExcess(wrap.block, line, metrics);
        const qreal lineTop = lineTopInBox(line, metrics, wrap.frame.empty, excess);
        line.setPosition(QPointF(room.x, room.top - wrap.top + lineTop));
        wrap.linesHeight += box;
        bottom = room.top + box;
    }
    layout->endLayout();
    return bottom - wrap.top + metrics.spaceAfter;
}

KalahariTextDocumentLayout::LineRoom KalahariTextDocumentLayout::fitLine(
    QTextLine& line, const WrapLines& wrap, qreal boxTop, qreal& box,
    std::vector<size_t>& own) const {
    const auto number = static_cast<size_t>(line.lineNumber());
    const qreal indent = number == 0 ? wrap.frame.firstIndent : 0.0;
    const bool breaks = number < wrap.breakBefore.size() && wrap.breakBefore[number] != 0;
    qreal candidate = boxTop;
    LineRoom room;
    const auto rounds = static_cast<int>(FIT_ROUNDS + m_activeFloats.size());
    for (int round = 0; round < rounds; ++round) {
        const qreal placed = placedInFlow(wrap, candidate, box, breaks, own);
        room = roomBeside(placed, box, wrap.frame, indent);
        line.setLineWidth(room.width);
        const qreal excess = imageExcess(wrap.block, line, *wrap.metrics);
        const qreal height = lineBoxHeight(line, *wrap.metrics, wrap.frame.empty, excess);
        own = lineNotes(wrap, line);
        const bool settled =
            room.top <= placed + FLOW_EPSILON && std::abs(height - box) < FLOW_EPSILON &&
            placedInFlow(wrap, candidate, height, breaks, own) <= placed + FLOW_EPSILON;
        box = height;
        if (settled) {
            break;
        }
        candidate = std::max(candidate, room.top);  // below the images, with too little room
    }
    return room;
}

qreal KalahariTextDocumentLayout::placedInFlow(const WrapLines& wrap, qreal top, qreal height,
                                               bool breakBefore,
                                               const std::vector<size_t>& notes) const {
    if (!wrap.paged || wrap.metrics->pageBreak) {
        return top;
    }
    const qreal needed = notes.empty() ? 0.0 : notesNeeded(notes);
    qreal placed = flowLineTop(top, height, needed);
    const qreal page = flowPageOf(placed);
    if (breakBefore && placed - (page * m_pageFlow.pitch) > areaTopOf(page) + FLOW_EPSILON) {
        placed = flowLineTop(nextPageTop(placed), height, needed);
    }
    return placed;
}

std::vector<size_t> KalahariTextDocumentLayout::lineNotes(const WrapLines& wrap,
                                                          const QTextLine& line) const {
    std::vector<size_t> own;
    if (wrap.notes.empty()) {
        return own;
    }
    const std::vector<NotePlace>& places = footnoteNumbers().notes();
    const int start = wrap.block.position() + line.textStart();
    const int end = start + line.textLength();
    for (const size_t index : wrap.notes) {
        if (index < places.size() && places[index].position >= start &&
            places[index].position < end) {
            own.push_back(index);
        }
    }
    return own;
}

bool KalahariTextDocumentLayout::keepLines(WrapLines& wrap) const {
    // As paginateBlock() keeps them: the whole paragraph on the next page (all its lines on
    // one page, or its first line alone at the end of a page); its last line alone at the top
    // of a page takes the line before it
    std::vector<char>& breakBefore = wrap.breakBefore;
    const std::vector<qreal>& pages = wrap.pages;
    breakBefore.resize(pages.size(), 0);
    const auto startOnNextPage = [&breakBefore]() {
        if (breakBefore.front() != 0) {
            return false;
        }
        std::ranges::fill(breakBefore, 0);
        breakBefore.front() = 1;
        return true;
    };
    if (wrap.metrics->keepTogether && wrap.linesHeight <= m_pageFlow.textHeight + FLOW_EPSILON) {
        return startOnNextPage();
    }
    if (!wrap.metrics->widowControl || pages.size() < 2) {
        return false;
    }
    const size_t last = pages.size() - 1;
    if (pages[0] != pages[1]) {
        return startOnNextPage();
    }
    if (pages[last] != pages[last - 1] && breakBefore[last - 1] == 0) {
        breakBefore[last - 1] = 1;
        return true;
    }
    return false;
}

// =============================================================================
// Queries
// =============================================================================

std::optional<int> KalahariTextDocumentLayout::floatBlockAt(const QPointF& point) const {
    for (const FloatPlace& place : m_floats) {
        if (!place.rect.contains(point)) {
            continue;
        }
        // The block of the line under the point: the image's, or its caption's
        QTextBlock block = document()->findBlockByNumber(static_cast<int>(place.first));
        for (size_t k = place.first; k <= place.last && block.isValid();
             ++k, block = block.next()) {
            const QTextLayout* layout = block.layout();
            const qreal localY = point.y() - m_blockYPositions[k];
            for (int i = 0; layout != nullptr && i < layout->lineCount(); ++i) {
                const QRectF box = lineBoxOf(block, layout->lineAt(i));
                if (localY >= box.top() && localY < box.bottom()) {
                    return static_cast<int>(k);
                }
            }
        }
        return static_cast<int>(place.image);
    }
    return std::nullopt;
}

int KalahariTextDocumentLayout::firstBlockShownAtY(qreal y) const {
    int number = firstBlockOfRow(blockNumberAtY(y));
    // An image placed below the block it goes with (on the next page) reaches up to y
    for (const FloatPlace& place : m_floats) {
        if (place.rect.bottom() > y && std::cmp_less(place.first, number)) {
            number = static_cast<int>(place.first);
        }
    }
    return number;
}

}  // namespace kalahari::editor
