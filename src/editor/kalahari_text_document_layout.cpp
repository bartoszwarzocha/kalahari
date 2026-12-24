// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout.cpp
/// @brief Custom QAbstractTextDocumentLayout implementation (OpenSpec #00043)

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/detail/layout_internal.h>
#include <kalahari/editor/detail/layout_notes_internal.h>  // IWYU pragma: keep (NoteBox complete for the destructor)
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
#include <QTextOption>
#include <QTextTable>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::bandBlocks;
using layout::rowOfBlock;
using layout::tableBand;
using layout::UNBOUNDED_EXTENT;

namespace {

/// An edit touching at most this many blocks lays them out at once. A larger one (a
/// load, a long paste or its undo) leaves them waiting for layout.
constexpr int IMMEDIATE_LAYOUT_LIMIT = 32;

/// The object types the layout sizes and draws
constexpr std::array LAYOUT_OBJECTS = {HORIZONTAL_RULE_OBJECT, SCENE_BREAK_OBJECT,
                                       PAGE_BREAK_OBJECT,      IMAGE_OBJECT,
                                       FIGURE_LIST_OBJECT,     CAPTION_NUMBER_OBJECT,
                                       CROSS_REFERENCE_OBJECT, FOOTNOTE_OBJECT};

/// @brief An image alone in its paragraph keeps its room on the side of its caption, and the
///        caption keeps it (imageBlockSpace()): a change of either one lays out the other one
bool holdsImageOrCaption(const QTextBlock& block) {
    return holdsImageAlone(block) || isCaptionBlock(block);
}

/// @brief The first and the last block of the rows laid out with rows [firstRow, lastRow] of
///        a table (tableBand())
std::pair<QTextBlock, QTextBlock> bandOf(const QTextTable& table, int firstRow, int lastRow) {
    const auto [bandFirst, bandLast] = tableBand(table, firstRow, lastRow);
    return bandBlocks(table, bandFirst, bandLast);
}

/// @brief A table keeps its room in the paragraphs next to it (tableBlockSpace()): a change of
///        its first row, as of its format, lays out the paragraph before it too
QTextBlock withParagraphBeforeTable(const QTextBlock& block) {
    const QTextTable* table = tableOf(block);
    const bool tableStart = table != nullptr && table->firstCursorPosition().block() == block;
    return tableStart && block.previous().isValid() ? block.previous() : block;
}

/// @brief ... and a change of its last row lays out the paragraph after it
QTextBlock withParagraphAfterTable(const QTextBlock& block) {
    const QTextTable* table = tableOf(block);
    const bool tableEnd = table != nullptr && table->lastCursorPosition().block() == block;
    return tableEnd && block.next().isValid() ? block.next() : block;
}

}  // anonymous namespace

/// @brief The cache entries of the blocks of a range measured anew (replaceRange())
struct KalahariTextDocumentLayout::RangeEntries {
    /// @brief The rows of a table whose head is in the range: the height of its header, for
    ///        the rows below the range (tableHeader())
    struct HeaderOfRows {
        int first = 0;  ///< The first block of the rows
        int last = 0;   ///< Their last block
        qreal header = 0;
    };

    RangeEntries(int lastBlock, bool now, size_t size) : last(lastBlock), layOutNow(now) {
        heights.reserve(size);
        extents.reserve(size);
        spaces.reserve(size);
        notes.reserve(size);
        flowEntries.reserve(size);
    }

    /// @brief The entries of the next block
    void add(qreal height, qreal extent, qreal space, qreal blockNotes, const FlowEntry& flow) {
        heights.push_back(height);
        extents.push_back(extent);
        spaces.push_back(space);
        notes.push_back(blockNotes);
        flowEntries.push_back(flow);
    }

    int last;        ///< The last block of the range
    bool layOutNow;  ///< Its blocks are laid out now, not estimated
    std::vector<qreal> heights;
    std::vector<qreal> extents;
    std::vector<qreal> spaces;  ///< The room under the blocks
    std::vector<qreal> notes;   ///< The notes under them
    std::vector<FlowEntry> flowEntries;
    std::vector<HeaderOfRows> headers;
};

// =============================================================================
// Constructor
// =============================================================================

KalahariTextDocumentLayout::KalahariTextDocumentLayout(QTextDocument* doc)
    : QAbstractTextDocumentLayout(doc)
    , m_layoutWidth(doc != nullptr ? doc->textWidth() : -1)
    , m_layoutFont(doc != nullptr ? doc->defaultFont() : QFont())
    , m_backgroundTimer(new QTimer(this)) {
    if (doc != nullptr) {
        updateEstimateMetrics();

        // Qt announces a change of the text (contentsChange) before it has the changed
        // blocks laid out again (documentChanged()), and an edited block keeps its old lines
        // until then. Whoever reads the lines in between (the find bar giving the keys to
        // the text, which places the cursor) measured the new text by the old lines: past
        // its end after a shorter replacement, where Qt's debug build stops (QList::at). The
        // changed blocks lose their lines first, before the document's other listeners, as
        // the layout is made before they connect.
        connect(doc, &QTextDocument::contentsChange, this,
                [this](int from, int, int charsAdded) {
                    const auto [first, last] = changedBlocks(from, charsAdded);
                    clearLines(first, last);
                });

        // The tab guides the document has, and those it is given (eventFilter())
        m_tabGuides = tabGuidesOf(*doc);
        doc->installEventFilter(this);
    }
    // Qt takes U+FFFC for an object only while the layout has a handler
    for (const int objectType : LAYOUT_OBJECTS) {
        registerHandler(objectType, this);
    }
    // Runs whenever the event loop has nothing else to do, while blocks wait for layout
    m_backgroundTimer->setInterval(0);
    connect(m_backgroundTimer, &QTimer::timeout, this, &KalahariTextDocumentLayout::layoutStep);
}

KalahariTextDocumentLayout::~KalahariTextDocumentLayout() {
    // A handler's destroyed() goes to the layout; while the layout itself is destroyed, a
    // debug Qt stops there, as the layout's part of the object is gone already
    for (const int objectType : LAYOUT_OBJECTS) {
        unregisterHandler(objectType, this);
    }
}

int KalahariTextDocumentLayout::laidOutBlockAtY(qreal y) const {
    // Laying out a block changes its height, and so which block covers y. The layout is
    // a cache of the document: filling it in leaves the query const for its callers.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    auto* self = const_cast<KalahariTextDocumentLayout*>(this);
    int number = blockNumberAtY(y);
    while (number >= 0 && self->ensureLaidOut(number, number)) {
        number = blockNumberAtY(y);
    }
    return number;
}

// =============================================================================
// Document Changed - Core Layout Logic
// =============================================================================

void KalahariTextDocumentLayout::documentChanged(int from, int charsRemoved, int charsAdded) {
    if (invalidateForWholeChange()) {
        return;
    }

    // Every block touching the change is laid out again. Blocks outside it are untouched.
    const auto [first, last] = changedBlocks(from, charsAdded);
    recountMarginsFrom(first.blockNumber());  // the text, and so the lines, changed

    // The changed blocks lose their lines, as QTextDocumentLayout clears them (when the
    // document announced the change, they have lost them already): Qt keeps the lines of an
    // edited block, and a QTextCursor placed in one still waiting for layout measured the
    // new text by them (past its end after a shorter replacement)
    clearLines(first, last);

    // ... and get the fonts of their styles (a split block's new half has none, an edited
    // fragment may have its own now)
    const QTextBlock afterLast = last.next();
    for (QTextBlock block = first; block.isValid() && block != afterLast; block = block.next()) {
        applyStyleFormats(block);
    }

    // Untouched blocks keep their cache entries, so the old entries of the changed range
    // end where the new range ends, shifted by the change in block count.
    const int lastNumber = last.blockNumber();
    const int delta = document()->blockCount() - static_cast<int>(m_blockHeights.size());
    const int oldLast = lastNumber - delta;

    // The numbers of the list items are counted again (the changed items are laid out with
    // the new ones), and the items whose numbers changed are laid out again
    const bool hadLists = m_hasLists;
    const bool numbersKnown = !m_listMarkersDirty;
    std::vector<QString> oldMarkers;
    if (numbersKnown) {
        oldMarkers = std::move(m_listMarkers);
    }
    m_listMarkersDirty = true;

    // A change touching a field (its paragraph, a field removed or brought) may change what
    // the fields outside it show: they are counted again (the changed ones are laid out with
    // the new numbers); any other change moves them
    const bool fieldsTouched = touchesFields(from, charsRemoved, charsAdded, first, last);
    std::vector<std::pair<int, QString>> oldSignatures;
    if (fieldsTouched) {
        oldSignatures = std::move(m_fieldSignatures);
        m_captionNumbersDirty = true;
    } else {
        shiftFields(from, charsRemoved, charsAdded, first.blockNumber(), oldLast, delta);
    }
    replaceRange(first.blockNumber(), lastNumber, oldLast);
    renumberLists(first.blockNumber(), lastNumber, delta, oldMarkers, numbersKnown, hadLists);
    if (fieldsTouched) {
        refreshFields(first.blockNumber(), lastNumber, delta, oldSignatures);
        updateTableNotes(first, last);
    }
}

bool KalahariTextDocumentLayout::invalidateForWholeChange() {
    const QTextDocument* doc = document();

    // A new wrap width or default font (QTextDocument reports either as a change of the
    // whole document): every block waits for layout. The view lays out what it shows
    // before the next paint, the background pass the rest.
    if (doc->textWidth() != m_layoutWidth || doc->defaultFont() != m_layoutFont) {
        const bool fontChanged = doc->defaultFont() != m_layoutFont;
        m_layoutWidth = doc->textWidth();
        m_layoutFont = doc->defaultFont();
        clearMetrics();
        if (fontChanged) {
            // The fonts of the styles are sizes relative to the document font
            restyle();
        } else {
            invalidateAll();
        }
        return true;
    }

    // Every paragraph is shown in its style anew (restyle()): the text stays, so the blocks
    // keep their extents for the estimates
    if (m_restyling) {
        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
            applyStyleFormats(block);
        }
        invalidateAll();
        return true;
    }
    return false;
}

void KalahariTextDocumentLayout::updateTableNotes(const QTextBlock& first,
                                                  const QTextBlock& last) {
    for (const QTextBlock& end : {first, last}) {
        if (const QTextTable* table = tableOf(end)) {
            const int tableLast = document()->findBlock(table->lastPosition()).blockNumber();
            updateSpaceBelow(tableLast, tableLast);
        }
    }
}

std::pair<QTextBlock, QTextBlock> KalahariTextDocumentLayout::changedBlocks(int from,
                                                                          int charsAdded) const {
    // Qt reports a change in new-document coordinates: [from, from + charsAdded) holds
    // everything inserted or reformatted. The blocks touching that range changed, including
    // the block holding the first character after it: it may have been split off from, or
    // merged with, the changed text.
    const QTextDocument* doc = document();
    QTextBlock first = doc->findBlock(from);
    if (!first.isValid()) {
        first = doc->firstBlock();
    }
    QTextBlock last = doc->findBlock(from + charsAdded);
    if (!last.isValid()) {
        last = doc->lastBlock();
    }

    // The rows of a table are laid out with the rows that go with them (tableBand()); the
    // other rows keep their lines, and only move. Outside a table an image alone in its
    // paragraph and its caption are laid out together.
    const QTextTable* firstTable = tableOf(first);
    const QTextTable* lastTable = tableOf(last);
    if (firstTable != nullptr) {
        const bool oneTable = firstTable == lastTable;
        const auto [bandFirst, bandLast] =
            bandOf(*firstTable, rowOfBlock(*firstTable, first),
                   oneTable ? rowOfBlock(*firstTable, last) : firstTable->rows() - 1);
        first = bandFirst;
        if (oneTable) {
            last = bandLast;
        }
    } else if (holdsImageOrCaption(first.previous())) {
        first = first.previous();
    }
    if (lastTable == nullptr) {
        if (holdsImageOrCaption(last.next())) {
            last = last.next();
        }
    } else if (lastTable != firstTable) {
        last = bandOf(*lastTable, 0, rowOfBlock(*lastTable, last)).second;
    }
    return {withParagraphBeforeTable(first), withParagraphAfterTable(last)};
}

void KalahariTextDocumentLayout::clearLines(const QTextBlock& first, const QTextBlock& last) {
    const QTextBlock afterLast = last.next();
    for (QTextBlock block = first; block.isValid() && block != afterLast; block = block.next()) {
        block.clearLayout();
    }
}

void KalahariTextDocumentLayout::replaceRange(int first, int last, int oldLast) {
    const int oldCount = static_cast<int>(m_blockHeights.size());
    if (oldLast < first - 1 || oldLast >= oldCount) {
        // The cache is out of step with the document: start it over
        invalidateAll();
        return;
    }

    // A small range is laid out now; a large one waits, with estimated heights
    const bool layOutNow = std::max(last - first + 1, 0) <= IMMEDIATE_LAYOUT_LIMIT;
    const RangeEntries entries = measureRange(first, last, layOutNow);
    bool geometryChanged = storeRange(first, oldLast, entries);
    for (const RangeEntries::HeaderOfRows& rows : entries.headers) {
        setTableHeader(rows.first, rows.last, rows.header);
    }
    // With page flow, the range's new lines are placed on the pages with the positions;
    // whether that moves the blocks below is known only then. The lines beside an image the
    // text flows around are placed with the positions too.
    geometryChanged |= m_pageFlow.enabled || m_hasFloats;
    if (geometryChanged) {
        m_positionsDirty = true;
    }

    const auto laidOut = static_cast<int>(entries.heights.size());
    if (layOutNow && laidOut > 0) {
        emit blocksLaidOut(first, laidOut);
    }
    if (m_pendingCount > 0) {
        m_backgroundTimer->start();
    } else {
        m_backgroundTimer->stop();
    }

    // Repaint the changed blocks, and everything below them if they moved it
    notifyGeometryChanged(first, (geometryChanged || laidOut == 0)
                                     ? UNBOUNDED_EXTENT
                                     : blockY(last) + blockHeight(last));
}

KalahariTextDocumentLayout::RangeEntries
KalahariTextDocumentLayout::measureRange(int first, int last, bool layOutNow) const {
    RangeEntries entries(last, layOutNow, static_cast<size_t>(std::max(last - first + 1, 0)));
    const QTextDocument* doc = document();
    QTextBlock block = doc->findBlockByNumber(first);
    for (int number = first; number <= last && block.isValid(); ++number) {
        if (const QTextTable* table = tableOf(block)) {
            number = measureTableRows(*table, block, number, entries);
            block = doc->findBlockByNumber(number).next();
        } else {
            measureParagraph(block, entries);
            block = block.next();
        }
    }
    return entries;
}

int KalahariTextDocumentLayout::measureTableRows(const QTextTable& table, const QTextBlock& block,
                                                 int number, RangeEntries& entries) const {
    // Rows of a table: changedBlocks() gives the rows laid out together (tableBand())
    const QTextDocument* doc = document();
    const int tableLast = doc->findBlock(table.lastPosition()).blockNumber();
    const QTextBlock end = doc->findBlockByNumber(std::min(entries.last, tableLast));
    const auto [firstRow, lastRow] =
        tableBand(table, rowOfBlock(table, block), rowOfBlock(table, end));
    qreal header = 0;
    const std::vector<TableBlockLayout> rows =
        layoutTable(table, !entries.layOutNow, true, firstRow, lastRow, &header);
    if (rows.empty()) {
        // No rows or columns: laid out as a paragraph
        const BlockMetrics& metrics = blockMetrics(block);
        const qreal extent = block.length();
        qreal blockNotes = 0.0;
        const qreal space = askSpaceBelow(block, &blockNotes);
        entries.add(estimatedHeight(extent, metrics), extent, space, blockNotes,
                    flowEntry(metrics, metrics.spaceBefore + metrics.estimatedLineHeight));
        return number;
    }
    const int bandFirst = bandBlocks(table, firstRow, lastRow).first.blockNumber();
    for (auto i = static_cast<size_t>(std::max(0, number - bandFirst)); i < rows.size(); ++i) {
        // No cards in the cells: no space under them, but the notes of the table under its
        // last block
        qreal blockNotes = 0.0;
        const int entryNumber = bandFirst + static_cast<int>(i);
        const qreal space = entryNumber == tableLast
                                ? askSpaceBelow(doc->findBlockByNumber(entryNumber), &blockNotes)
                                : 0.0;
        entries.add(rows[i].height, rows[i].extent, space, blockNotes, rows[i].flow);
    }
    const int lastNumber = bandFirst + static_cast<int>(rows.size()) - 1;
    if (firstRow == 0 && lastNumber < tableLast) {
        entries.headers.push_back({.first = lastNumber + 1, .last = tableLast, .header = header});
    }
    return lastNumber;
}

void KalahariTextDocumentLayout::measureParagraph(const QTextBlock& block,
                                                  RangeEntries& entries) const {
    const BlockMetrics& metrics = blockMetrics(block);
    qreal extent = block.length();
    qreal lead = metrics.spaceBefore + metrics.estimatedLineHeight;
    const qreal height = entries.layOutNow ? layoutBlock(block, &extent, true, &lead)
                                           : estimatedHeight(extent, metrics);
    qreal blockNotes = 0.0;
    const qreal space = askSpaceBelow(block, &blockNotes);
    FlowEntry flow = flowEntry(metrics, lead);
    if (hasNotes(block)) {
        flow.flags |= FLOW_NOTES;
    }
    addFloat(flow, block);
    entries.add(height, extent, space, blockNotes, flow);
}

bool KalahariTextDocumentLayout::storeRange(int first, int oldLast, const RangeEntries& entries) {
    const size_t size = entries.heights.size();
    const std::vector<char> pending(size, entries.layOutNow ? 0 : 1);
    const std::vector<qreal> unplaced(size, FLOW_UNPLACED);
    const std::vector<qreal> noFlowHeights(size, 0.0);

    // Replace the range's cache entries. Positions only move when a height changed or
    // blocks were added/removed - typing within a line leaves them valid.
    const auto begin = static_cast<std::ptrdiff_t>(first);
    // oldLast + 1: oldLast is -1 when the cache is empty or blocks were inserted at the
    // very start, and begin() - 1 is not a valid iterator
    const auto oldEnd = static_cast<std::ptrdiff_t>(oldLast) + 1;
    m_pendingCount -= static_cast<int>(
        std::count(m_blockPending.begin() + begin, m_blockPending.begin() + oldEnd, 1));
    m_pendingCount += entries.layOutNow ? 0 : static_cast<int>(size);
    const bool sameCount = static_cast<std::ptrdiff_t>(size) == oldEnd - begin;
    const bool changed =
        !sameCount ||
        !std::equal(entries.heights.begin(), entries.heights.end(), m_blockHeights.begin() + begin) ||
        !std::equal(entries.spaces.begin(), entries.spaces.end(), m_blockSpaceBelow.begin() + begin);
    const auto store = [begin, oldEnd, sameCount](auto& cache, const auto& values) {
        if (sameCount) {
            std::copy(values.begin(), values.end(), cache.begin() + begin);
            return;
        }
        cache.erase(cache.begin() + begin, cache.begin() + oldEnd);
        cache.insert(cache.begin() + begin, values.begin(), values.end());
    };
    store(m_blockHeights, entries.heights);
    store(m_blockExtents, entries.extents);
    store(m_blockSpaceBelow, entries.spaces);
    store(m_blockNotesBelow, entries.notes);
    store(m_blockPending, pending);
    store(m_blockFlowOffsets, unplaced);
    store(m_blockFlowHeights, noFlowHeights);
    store(m_blockFlowEntries, entries.flowEntries);
    return changed;
}

bool KalahariTextDocumentLayout::layOutBlock(int number, const QTextBlock& block) {
    if (const QTextTable* table = tableOf(block)) {
        bool changed = false;
        const int row = rowOfBlock(*table, block);
        layOutTableRows(*table, row, row, &changed);
        return changed;
    }
    const auto index = static_cast<size_t>(number);
    qreal extent = block.length();
    qreal lead = 0.0;
    const qreal height = layoutBlock(block, &extent, false, &lead);
    const bool changed = height != m_blockHeights[index];
    recountMarginsFrom(number);  // its lines, no longer estimated
    m_blockHeights[index] = height;
    m_blockExtents[index] = extent;
    m_blockFlowOffsets[index] = FLOW_UNPLACED;  // the new lines follow the block's top
    storeFlowEntries(number, block, lead);
    if (m_pageFlow.enabled || m_hasFloats) {
        // and go on the pages again, also when the block is as high as before (a line moved
        // to the next page would stay at the end of its own), or beside an image again
        m_positionsDirty = true;
    }
    if (m_blockPending[index] != 0) {
        m_blockPending[index] = 0;
        --m_pendingCount;
    }
    return changed;
}

qreal KalahariTextDocumentLayout::layoutBlock(const QTextBlock& block, qreal* extent,
                                              bool keepGlyphs, qreal* lead,
                                              const CellPlacement* cell) const {
    QTextLayout* layout = block.layout();
    if (layout == nullptr) {
        return QFontMetricsF(document()->defaultFont()).height() + paragraphSpacing();
    }
    const BlockMetrics& metrics = blockMetrics(block);

    // Glyph fonts come from the document's character formats (resolved against the
    // document's default font) with the formats of the paragraph's style on top
    // (applyStyleFormats()), so the QTextLayout's own font is irrelevant here.

    // The lines lie between the margins of the style, in a cell between those of its text,
    // the first one indented (lineFrame()). Right-to-left lines keep x at the margin: the
    // shorter line already leaves the indent on their leading (right) side.
    const LineFrame frame = lineFrame(block, metrics, cell);
    layout->setTextOption(lineOptions(block, metrics, frame));

    // Blocks laid out on demand keep only the line breaks: their glyphs are shaped again
    // when a line is drawn (only the visible ones are). Cached glyphs of a whole chapter
    // took most of the editor's memory. A block laid out after an edit keeps its glyphs:
    // the cursor works there, and each cursor position query would shape the whole
    // paragraph again. Justified lines come out the same either way (tested).
    layout->setCacheEnabled(keepGlyphs);

    const qreal lineWidth = frame.right - frame.left;
    const QPointF cellOffset = cell != nullptr ? QPointF(cell->left, cell->top) : QPointF();

    // Lines are stacked from the space above the paragraph, each with its extra leading
    // split above and below it. Horizontal alignment is Qt's (QTextOption) - the only manual
    // x offsets are the margin and the indent, which also shortens the line (Qt aligns
    // within the shorter width).
    layout->beginLayout();
    qreal y = metrics.spaceBefore;
    qreal textLength = 0;
    qreal firstBox = 0;
    for (QTextLine line = layout->createLine(); line.isValid(); line = layout->createLine()) {
        const qreal lineIndent = line.lineNumber() == 0 ? frame.firstIndent : 0.0;
        line.setLineWidth(lineWidth - lineIndent);
        const qreal excess = imageExcess(block, line, metrics);
        line.setPosition(cellOffset +
                         QPointF(frame.left + (frame.rightToLeft ? 0.0 : lineIndent),
                                 y + lineTopInBox(line, metrics, frame.empty, excess)));
        const qreal box = lineBoxHeight(line, metrics, frame.empty, excess);
        if (line.lineNumber() == 0) {
            firstBox = box;
        }
        y += box;
        textLength += line.naturalTextWidth();
    }
    layout->endLayout();
    if (extent != nullptr) {
        *extent = textLength / m_averageCharWidth;
    }
    if (lead != nullptr) {
        *lead = metrics.spaceBefore + keptBoxHeight(block, firstBox);
    }
    return y + metrics.spaceAfter;
}

QTextOption KalahariTextDocumentLayout::lineOptions(const QTextBlock& block,
                                                    const BlockMetrics& metrics,
                                                    const LineFrame& frame) const {
    QTextOption textOption;
    // A paragraph without its own alignment has the alignment of its style
    textOption.setAlignment(shownAlignment(block));
    textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    // Every view is zoomed by a scaled painter: with the font's design metrics the glyph
    // advances scale linearly, so lines break the same way and letters stay evenly
    // spaced at every zoom, in the pages and in the endless page alike
    textOption.setUseDesignMetrics(true);
    if (metrics.tabStopDistance > 0) {
        textOption.setTabStopDistance(metrics.tabStopDistance);
    }
    // The tab guides across the page: a Tab goes to the next one
    textOption.setTabs(tabGuideTabs(block, frame));
    return textOption;
}

qreal KalahariTextDocumentLayout::keptBoxHeight(const QTextBlock& block, qreal firstBox) const {
    // A heading is kept with the first row of a list of figures, as with the first line of a
    // paragraph: the list goes on to the next pages
    if (blockObject(block) == TextObject::FigureList) {
        const FigureListPlacement& placement = figureListPlacement();
        if (!placement.rows.empty()) {
            return placement.rows.front().height;
        }
    }
    return firstBox;
}

}  // namespace kalahari::editor
