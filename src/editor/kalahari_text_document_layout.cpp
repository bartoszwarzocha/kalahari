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
constexpr int LAYOUT_OBJECTS[] = {HORIZONTAL_RULE_OBJECT, SCENE_BREAK_OBJECT,  PAGE_BREAK_OBJECT,
                                  IMAGE_OBJECT,           FIGURE_LIST_OBJECT,  CAPTION_NUMBER_OBJECT,
                                  CROSS_REFERENCE_OBJECT, FOOTNOTE_OBJECT};

}  // anonymous namespace

// =============================================================================
// Constructor
// =============================================================================

KalahariTextDocumentLayout::KalahariTextDocumentLayout(QTextDocument* doc)
    : QAbstractTextDocumentLayout(doc)
    , m_layoutWidth(doc ? doc->textWidth() : -1)
    , m_layoutFont(doc ? doc->defaultFont() : QFont())
    , m_backgroundTimer(new QTimer(this)) {
    if (doc) {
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
        return;
    }

    // Every paragraph is shown in its style anew (restyle()): the text stays, so the blocks
    // keep their extents for the estimates
    if (m_restyling) {
        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
            applyStyleFormats(block);
        }
        invalidateAll();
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
    const int delta = doc->blockCount() - static_cast<int>(m_blockHeights.size());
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
        // The notes of a table are under its last block, which the change may have left
        for (const QTextBlock& end : {first, last}) {
            if (const QTextTable* table = tableOf(end)) {
                const int tableLast = doc->findBlock(table->lastPosition()).blockNumber();
                updateSpaceBelow(tableLast, tableLast);
            }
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
    // other rows keep their lines, and only move
    const QTextTable* firstTable = tableOf(first);
    const QTextTable* lastTable = tableOf(last);

    // An image alone in its paragraph keeps its room on the side of its caption, and the
    // caption keeps it: a change of either one lays out the other one too (imageBlockSpace())
    const auto ofImage = [](const QTextBlock& block) {
        return holdsImageAlone(block) || isCaptionBlock(block);
    };
    if ((firstTable == nullptr) && ofImage(first.previous())) {
        first = first.previous();
    }
    if ((lastTable == nullptr) && ofImage(last.next())) {
        last = last.next();
    }
    if (firstTable) {
        const int lastRow = firstTable == lastTable ? rowOfBlock(*firstTable, last) : firstTable->rows() - 1;
        const auto [firstRow, bandLast] = tableBand(*firstTable, rowOfBlock(*firstTable, first), lastRow);
        const auto [bandFirstBlock, bandLastBlock] = bandBlocks(*firstTable, firstRow, bandLast);
        first = bandFirstBlock;
        if (firstTable == lastTable) {
            last = bandLastBlock;
        }
    }
    if (lastTable && lastTable != firstTable) {
        const auto [firstRow, lastRow] = tableBand(*lastTable, 0, rowOfBlock(*lastTable, last));
        last = bandBlocks(*lastTable, firstRow, lastRow).second;
    }

    // A table keeps its room in the paragraphs next to it (tableBlockSpace()): a change of its
    // first or last row, as of its format, lays them out too
    if (const QTextTable* table = tableOf(first);
        table != nullptr && table->firstCursorPosition().block() == first && first.previous().isValid()) {
        first = first.previous();
    }
    if (const QTextTable* table = tableOf(last);
        table != nullptr && table->lastCursorPosition().block() == last && last.next().isValid()) {
        last = last.next();
    }
    return {first, last};
}

void KalahariTextDocumentLayout::clearLines(const QTextBlock& first, const QTextBlock& last) {
    const QTextBlock afterLast = last.next();
    for (QTextBlock block = first; block.isValid() && block != afterLast; block = block.next()) {
        block.clearLayout();
    }
}

void KalahariTextDocumentLayout::replaceRange(int first, int last, int oldLast) {
    const QTextDocument* doc = document();
    const int oldCount = static_cast<int>(m_blockHeights.size());

    if (oldLast < first - 1 || oldLast >= oldCount) {
        // The cache is out of step with the document: start it over
        invalidateAll();
        return;
    }

    // A small range is laid out now; a large one waits, with estimated heights
    const int rangeSize = std::max(last - first + 1, 0);
    const bool layOutNow = rangeSize <= IMMEDIATE_LAYOUT_LIMIT;
    std::vector<qreal> heights;
    std::vector<qreal> extents;
    std::vector<qreal> spaces;
    std::vector<qreal> notes;
    std::vector<FlowEntry> flowEntries;
    heights.reserve(static_cast<size_t>(rangeSize));
    extents.reserve(static_cast<size_t>(rangeSize));
    spaces.reserve(static_cast<size_t>(rangeSize));
    notes.reserve(static_cast<size_t>(rangeSize));
    flowEntries.reserve(static_cast<size_t>(rangeSize));
    // The tables whose head is in the range: the height of their header for the rows below
    // the range (tableHeader())
    struct HeaderOfRows {
        int first = 0;  // the blocks of the rows
        int last = 0;
        qreal header = 0;
    };
    std::vector<HeaderOfRows> headers;
    QTextBlock block = doc->findBlockByNumber(first);
    for (int number = first; number <= last && block.isValid(); ++number) {
        if (const QTextTable* table = tableOf(block)) {
            // Rows of a table: changedBlocks() gives the rows laid out together (tableBand())
            const int tableLast = doc->findBlock(table->lastPosition()).blockNumber();
            const QTextBlock end = doc->findBlockByNumber(std::min(last, tableLast));
            const auto [firstRow, lastRow] =
                tableBand(*table, rowOfBlock(*table, block), rowOfBlock(*table, end));
            qreal header = 0;
            const std::vector<TableBlockLayout> entries =
                layoutTable(*table, !layOutNow, true, firstRow, lastRow, &header);
            if (entries.empty()) {
                // No rows or columns: laid out as a paragraph
                const BlockMetrics& metrics = blockMetrics(block);
                qreal extent = block.length();
                heights.push_back(estimatedHeight(extent, metrics));
                extents.push_back(extent);
                qreal blockNotes = 0.0;
                spaces.push_back(askSpaceBelow(block, &blockNotes));
                notes.push_back(blockNotes);
                flowEntries.push_back(flowEntry(metrics, metrics.spaceBefore + metrics.estimatedLineHeight));
                block = block.next();
                continue;
            }
            const int bandFirst = bandBlocks(*table, firstRow, lastRow).first.blockNumber();
            for (size_t i = static_cast<size_t>(std::max(0, number - bandFirst)); i < entries.size(); ++i) {
                heights.push_back(entries[i].height);
                extents.push_back(entries[i].extent);
                // No cards in the cells: no space under them, but the notes of the table under
                // its last block
                qreal blockNotes = 0.0;
                const int entryNumber = bandFirst + static_cast<int>(i);
                spaces.push_back(
                    entryNumber == tableLast
                        ? askSpaceBelow(doc->findBlockByNumber(entryNumber), &blockNotes)
                        : 0.0);
                notes.push_back(blockNotes);
                flowEntries.push_back(entries[i].flow);
            }
            number = bandFirst + static_cast<int>(entries.size()) - 1;
            if (firstRow == 0 && number < tableLast) {
                headers.push_back({number + 1, tableLast, header});
            }
            block = doc->findBlockByNumber(number).next();
            continue;
        }
        const BlockMetrics& metrics = blockMetrics(block);
        qreal extent = block.length();
        qreal lead = metrics.spaceBefore + metrics.estimatedLineHeight;
        heights.push_back(layOutNow ? layoutBlock(block, &extent, true, &lead)
                                    : estimatedHeight(extent, metrics));
        extents.push_back(extent);
        qreal blockNotes = 0.0;
        spaces.push_back(askSpaceBelow(block, &blockNotes));
        notes.push_back(blockNotes);
        flowEntries.push_back(flowEntry(metrics, lead));
        if (hasNotes(block)) {
            flowEntries.back().flags |= FLOW_NOTES;
        }
        addFloat(flowEntries.back(), block);
        block = block.next();
    }
    const std::vector<char> pending(heights.size(), layOutNow ? 0 : 1);
    const std::vector<qreal> unplaced(heights.size(), FLOW_UNPLACED);
    const std::vector<qreal> noFlowHeights(heights.size(), 0.0);

    // Replace the range's cache entries. Positions only move when a height changed or
    // blocks were added/removed - typing within a line leaves them valid.
    const auto begin = static_cast<std::ptrdiff_t>(first);
    // oldLast + 1: oldLast is -1 when the cache is empty or blocks were inserted at the
    // very start, and begin() - 1 is not a valid iterator
    const auto oldEnd = static_cast<std::ptrdiff_t>(oldLast) + 1;
    m_pendingCount -= static_cast<int>(
        std::count(m_blockPending.begin() + begin, m_blockPending.begin() + oldEnd, 1));
    m_pendingCount += layOutNow ? 0 : static_cast<int>(pending.size());
    bool geometryChanged = true;
    if (static_cast<std::ptrdiff_t>(heights.size()) == oldEnd - begin) {
        geometryChanged =
            !std::equal(heights.begin(), heights.end(), m_blockHeights.begin() + begin) ||
            !std::equal(spaces.begin(), spaces.end(), m_blockSpaceBelow.begin() + begin);
        std::copy(heights.begin(), heights.end(), m_blockHeights.begin() + begin);
        std::copy(extents.begin(), extents.end(), m_blockExtents.begin() + begin);
        std::copy(spaces.begin(), spaces.end(), m_blockSpaceBelow.begin() + begin);
        std::copy(notes.begin(), notes.end(), m_blockNotesBelow.begin() + begin);
        std::copy(pending.begin(), pending.end(), m_blockPending.begin() + begin);
        std::copy(unplaced.begin(), unplaced.end(), m_blockFlowOffsets.begin() + begin);
        std::copy(noFlowHeights.begin(), noFlowHeights.end(), m_blockFlowHeights.begin() + begin);
        std::copy(flowEntries.begin(), flowEntries.end(), m_blockFlowEntries.begin() + begin);
    } else {
        const auto replace = [begin, oldEnd](auto& cache, const auto& entries) {
            cache.erase(cache.begin() + begin, cache.begin() + oldEnd);
            cache.insert(cache.begin() + begin, entries.begin(), entries.end());
        };
        replace(m_blockHeights, heights);
        replace(m_blockExtents, extents);
        replace(m_blockSpaceBelow, spaces);
        replace(m_blockNotesBelow, notes);
        replace(m_blockPending, pending);
        replace(m_blockFlowOffsets, unplaced);
        replace(m_blockFlowHeights, noFlowHeights);
        replace(m_blockFlowEntries, flowEntries);
    }
    for (const HeaderOfRows& rows : headers) {
        setTableHeader(rows.first, rows.last, rows.header);
    }
    // With page flow, the range's new lines are placed on the pages with the positions;
    // whether that moves the blocks below is known only then. The lines beside an image the
    // text flows around are placed with the positions too.
    geometryChanged |= m_pageFlow.enabled || m_hasFloats;
    if (geometryChanged) {
        m_positionsDirty = true;
    }

    if (layOutNow && !heights.empty()) {
        emit blocksLaidOut(first, static_cast<int>(heights.size()));
    }
    if (m_pendingCount > 0) {
        m_backgroundTimer->start();
    } else {
        m_backgroundTimer->stop();
    }

    // Repaint the changed blocks, and everything below them if they moved it
    notifyGeometryChanged(first, (geometryChanged || heights.empty())
                                     ? UNBOUNDED_EXTENT
                                     : blockY(last) + blockHeight(last));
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
    if (!layout) {
        return QFontMetricsF(document()->defaultFont()).height() + paragraphSpacing();
    }
    const BlockMetrics& metrics = blockMetrics(block);

    // Glyph fonts come from the document's character formats (resolved against the
    // document's default font) with the formats of the paragraph's style on top
    // (applyStyleFormats()), so the QTextLayout's own font is irrelevant here.

    // A paragraph without its own alignment has the alignment of its style
    const Qt::Alignment own = ownAlignment(block.blockFormat());
    const Qt::Alignment alignment = own ? own : metrics.alignment;

    QTextOption textOption;
    textOption.setAlignment(alignment);
    textOption.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    // Every view is zoomed by a scaled painter: with the font's design metrics the glyph
    // advances scale linearly, so lines break the same way and letters stay evenly
    // spaced at every zoom, in the pages and in the endless page alike
    textOption.setUseDesignMetrics(true);
    if (metrics.tabStopDistance > 0) {
        textOption.setTabStopDistance(metrics.tabStopDistance);
    }
    // The lines lie between the margins of the style, in a cell between those of its text,
    // the first one indented (lineFrame()). Right-to-left lines keep x at the margin: the
    // shorter line already leaves the indent on their leading (right) side.
    const LineFrame frame = lineFrame(block, metrics, cell);

    // The tab guides across the page: a Tab goes to the next one
    textOption.setTabs(tabGuideTabs(block, frame));
    layout->setTextOption(textOption);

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
    if (extent) {
        *extent = textLength / m_averageCharWidth;
    }
    if (lead) {
        // A heading is kept with the first row of a list of figures, as with the first line
        // of a paragraph: the list goes on to the next pages
        if (blockObject(block) == TextObject::FigureList) {
            const FigureListPlacement& placement = figureListPlacement();
            if (!placement.rows.empty()) {
                firstBox = placement.rows.front().height;
            }
        }
        *lead = metrics.spaceBefore + firstBox;
    }
    return y + metrics.spaceAfter;
}

// =============================================================================
// Block Position Management
// =============================================================================

void KalahariTextDocumentLayout::updateBlockPositions() const {
    if (!m_positionsDirty) return;

    const size_t count = m_blockHeights.size();
    m_blockYPositions.resize(count);
    resetFloats();
    if (!m_pageFlow.enabled) {
        placeContinuously();
        return;
    }
    qreal y = 0;

    // Page flow: blocks are placed in order, each where the one above ends. A laid out
    // block whose place on its page is the same as when its lines were placed keeps
    // them (a block moved by whole pages does too); the others are placed again.
    //
    // Queried in the middle of a document change (Qt asks for block rects then), the
    // cache is out of step with the blocks: positions then come from the cached heights,
    // without touching any lines, and are computed again on the next query.
    //
    // A block kept with the next one (a heading) starts on the next page when it would end
    // its own, the space it leaves belonging to the block above. The text after a page
    // break starts on the next page, the rest of the break's page belonging to the break.
    const bool inStep = document()->blockCount() == static_cast<int>(count);
    m_headerRepeats.clear();
    m_pageNotes.clear();
    m_notesLastPage = -1;
    m_endnoteLines.clear();
    m_endnotesTop = -1.0;
    const bool withNotes = inStep && (!footnoteNumbers().notes().empty() ||
                                      !m_footnoteContext.otherEndnotes.empty());
    const bool withFloats = inStep && m_hasFloats;
    qreal lastSpacing = 0;
    y = m_pageFlow.firstPageTop;  // below the text before it on its page
    QTextBlock block = document()->begin();
    for (size_t i = 0; i < count; ++i, block = block.next()) {
        // An image the text flows around, with its caption: in a box of its own, taking no
        // room in the flow
        if (withFloats && placeFloatsAt(i, block, y)) {
            lastSpacing = 0;
            continue;
        }
        const FlowEntry& entry = m_blockFlowEntries[i];
        if ((entry.flags & FLOW_TABLE) != 0) {
            // A row of a table goes on the next page as a whole when it does not fit in the
            // rest of its own, a row higher than a page (or one that may be) split between
            // pages; its blocks have its top
            if ((entry.flags & FLOW_ROW_START) == 0) {
                m_blockYPositions[i] = y;
                y += m_blockHeights[i];
                lastSpacing = 0;
                continue;
            }
            size_t last = i;
            while (last + 1 < count && (m_blockFlowEntries[last + 1].flags & FLOW_TABLE) != 0 &&
                   (m_blockFlowEntries[last + 1].flags & FLOW_ROW_START) == 0) {
                ++last;
            }
            int tableFirst = -1;
            if (entry.header > 0 && inStep && block.isValid()) {
                if (const QTextTable* table = tableOf(block)) {
                    tableFirst = document()->findBlock(table->firstPosition()).blockNumber();
                }
            }
            const auto [top, height] = placeRow(i, last, y, inStep, tableFirst);
            for (size_t k = i; k <= last; ++k) {
                m_blockYPositions[k] = top;
            }
            y = top + height;
            lastSpacing = 0;
            // The footnotes of its cells under it, on the page where it ends
            const QTextBlock rowFirst = block;
            for (; i < last; ++i) {
                block = block.next();
            }
            if (withNotes && block.isValid()) {
                const std::vector<size_t> notes = notesBetween(
                    rowFirst.position(), block.position() + block.length(), NoteKind::Footnote);
                if (!notes.empty()) {
                    reserveNotes(y, notes);
                }
            }
            continue;
        }
        if ((entry.flags & FLOW_PAGE_BREAK_BEFORE) != 0 &&
            y - std::floor((y + FLOW_EPSILON) / m_pageFlow.pitch) * m_pageFlow.pitch > FLOW_EPSILON) {
            y = nextPageTop(y);
        }
        if ((entry.flags & FLOW_KEEP_WITH_NEXT) != 0) {
            y = keptBlockTop(i, y);
        }
        m_blockYPositions[i] = y;
        const qreal offset = std::fmod(y, m_pageFlow.pitch);
        // A block with notes, or on a page with notes, is placed again: the notes may take
        // another part of the page now
        const bool withPageNotes =
            withNotes && ((entry.flags & FLOW_NOTES) != 0 ||
                          std::floor((y + FLOW_EPSILON) / m_pageFlow.pitch) <= m_notesLastPage);
        // A block on a page whose top an image above and below the text takes (reserveTop())
        // is placed again too: the image may take another part of it now
        qreal height = 0;
        if (m_blockPending[i] != 0) {
            height = (entry.flags & FLOW_PAGE_BREAK) != 0 ? nextPageTop(y) - y
                                                          : flowEstimate(m_blockHeights[i], y, entry);
        } else if (withFloats && wrapsBeside(i)) {
            height = wrapBlock(i, block, y);
        } else if (!withPageNotes && std::abs(m_blockFlowOffsets[i] - offset) < FLOW_EPSILON &&
                   !touchesTops(y, m_blockFlowHeights[i])) {
            height = m_blockFlowHeights[i];
        } else if (!inStep || !block.isValid() || !block.layout()) {
            height = m_blockFlowOffsets[i] == FLOW_UNPLACED ? m_blockHeights[i]
                                                             : m_blockFlowHeights[i];
        } else {
            height = paginateBlock(block, y, blockMetrics(block));
            m_blockFlowOffsets[i] =
                withPageNotes || touchesTops(y, height) ? FLOW_PLACE_AGAIN : offset;
            m_blockFlowHeights[i] = height;
        }
        y += height;
        // A page break ending the text leaves the next page in the document, empty
        lastSpacing = (entry.flags & FLOW_PAGE_BREAK) != 0 ? -2.0 * FLOW_EPSILON : entry.spaceAfter;
    }
    m_cachedDocumentHeight = floatsBottom(y);
    m_contentBottom = floatsBottom(y - lastSpacing);
    if (withNotes) {
        // The endnotes after the last line; the pages end with the last of the notes
        m_contentBottom = placeEndnotes(m_contentBottom);
        if (m_notesLastPage >= 0) {
            m_contentBottom = std::max(m_contentBottom, m_notesLastPage * m_pageFlow.pitch + 1.0);
        }
    }
    m_positionsDirty = !inStep;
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
        const qreal page = std::floor((placed + FLOW_EPSILON) / pitch);
        const qreal areaHeight = flowAreaHeight(page);
        const bool reduced = areaHeight < m_pageFlow.textHeight - FLOW_EPSILON;  // by notes
        const qreal offset = placed - page * pitch;
        // Below an image above and below the text at the top of the area (reserveTop())
        if (const qreal areaTop = areaTopOf(page); offset < areaTop - FLOW_EPSILON) {
            placed = page * pitch + areaTop;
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

qreal KalahariTextDocumentLayout::paginateBlock(const QTextBlock& block, qreal top,
                                                const BlockMetrics& metrics) const {
    QTextLayout* layout = block.layout();
    // Line boxes are stacked as layoutBlock() stacks them; a page break moves a line and
    // all lines after it down to the next text area. A page break's own line stays where it
    // is (a thin line that says why the page ends there): it may end in the page's margin.
    const bool empty = layout->text().isEmpty();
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
        const qreal boxTop = top + metrics.spaceBefore;
        const std::vector<qreal> tops = figureListTops(boxTop);
        if (!tops.empty() && tops.size() == placement.rows.size()) {
            line.setPosition(QPointF(line.x(), metrics.spaceBefore + tops.front()));
            return metrics.spaceBefore + tops.back() + placement.rows.back().height +
                   metrics.spaceAfter;
        }
    }

    // The footnotes of each line (with page flow they take the bottom of its page); placed
    // again with the lines, the notes of the pages from the block's on as they were before it
    std::vector<std::vector<size_t>> lineNotes;
    const std::vector<size_t> notes =
        notesBetween(block.position(), block.position() + block.length(), NoteKind::Footnote);
    if (!notes.empty()) {
        lineNotes.resize(static_cast<size_t>(count));
        const std::vector<NotePlace>& places = footnoteNumbers().notes();
        for (const size_t index : notes) {
            const QTextLine line = layout->lineForTextPosition(places[index].position -
                                                               block.position());
            if (line.isValid()) {
                lineNotes[static_cast<size_t>(line.lineNumber())].push_back(index);
            }
        }
    }
    const auto firstPage = static_cast<size_t>(
        std::max<qreal>(0.0, std::floor((top + FLOW_EPSILON) / m_pageFlow.pitch)));
    const std::vector<PageNotes> notesBefore =
        lineNotes.empty() || firstPage >= m_pageNotes.size()
            ? std::vector<PageNotes>{}
            : std::vector<PageNotes>(m_pageNotes.begin() + static_cast<std::ptrdiff_t>(firstPage),
                                     m_pageNotes.end());
    const int notesLastBefore = m_notesLastPage;

    // A line marked here starts the next text area, though it would fit in its own: to keep
    // the first or the last two lines of the paragraph together, or all of them
    const qreal pitch = m_pageFlow.pitch;
    std::vector<char> breakBefore(static_cast<size_t>(count), 0);
    std::vector<qreal> pages(static_cast<size_t>(count), 0.0);
    qreal natural = 0;  // box top within the block without page breaks
    qreal shift = 0;    // how far page breaks moved the lines so far
    const auto place = [&]() {
        natural = metrics.spaceBefore;
        shift = 0;
        if (!lineNotes.empty()) {
            m_pageNotes.resize(std::min(m_pageNotes.size(), firstPage));
            m_pageNotes.insert(m_pageNotes.end(), notesBefore.begin(), notesBefore.end());
            m_notesLastPage = notesLastBefore;
        }
        for (int i = 0; i < count; ++i) {
            QTextLine line = layout->lineAt(i);
            const qreal excess = imageExcess(block, line, metrics);
            const qreal boxHeight = lineBoxHeight(line, metrics, empty, excess);
            const qreal boxTop = top + natural + shift;
            const std::vector<size_t>* ownNotes =
                lineNotes.empty() || lineNotes[static_cast<size_t>(i)].empty()
                    ? nullptr
                    : &lineNotes[static_cast<size_t>(i)];
            const qreal needed = ownNotes != nullptr ? notesNeeded(*ownNotes) : 0.0;
            qreal placed = metrics.pageBreak ? boxTop : flowLineTop(boxTop, boxHeight, needed);
            // To the top of the next text area: below an image above and below the text that
            // takes the top of its page (reserveTop()), as flowLineTop() places a line
            const qreal page = std::floor((placed + FLOW_EPSILON) / pitch);
            if (breakBefore[static_cast<size_t>(i)] != 0 &&
                placed - (page * pitch) > areaTopOf(page) + FLOW_EPSILON) {
                placed = flowLineTop(nextPageTop(placed), boxHeight, needed);
            }
            if (ownNotes != nullptr) {
                reserveNotes(placed + boxHeight, *ownNotes);
            }
            shift += placed - boxTop;
            pages[static_cast<size_t>(i)] = std::floor((placed + FLOW_EPSILON) / pitch);
            line.setPosition(
                QPointF(line.x(), natural + shift + lineTopInBox(line, metrics, empty, excess)));
            natural += boxHeight;
        }
    };
    place();
    if (metrics.pageBreak) {
        return nextPageTop(top) - top;
    }
    for (int round = 0; round < KEEP_LINES_ROUNDS && pages.front() != pages.back(); ++round) {
        // The whole paragraph on the next page: the breaks marked before are not needed
        const auto startOnNextPage = [&]() {
            if (breakBefore[0] != 0) {
                return false;
            }
            std::fill(breakBefore.begin(), breakBefore.end(), 0);
            breakBefore[0] = 1;
            return true;
        };
        bool moved = false;
        const qreal linesHeight = natural - metrics.spaceBefore;
        if (metrics.keepTogether && linesHeight <= m_pageFlow.textHeight + FLOW_EPSILON) {
            moved = startOnNextPage();
        } else if (metrics.widowControl && count >= 2) {
            // The first line alone at the end of a page goes on with the second; the last
            // line alone at the top of a page takes the line before it
            const auto last = static_cast<size_t>(count - 1);
            if (pages[0] != pages[1]) {
                moved = startOnNextPage();
            } else if (pages[last] != pages[last - 1] && breakBefore[last - 1] == 0) {
                breakBefore[last - 1] = 1;
                moved = true;
            }
        }
        if (!moved) {
            break;
        }
        place();
    }
    return natural + shift + metrics.spaceAfter;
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

qreal KalahariTextDocumentLayout::nextPageTop(qreal y) const {
    const qreal page = std::floor((y + FLOW_EPSILON) / m_pageFlow.pitch);
    return (page + 1.0) * m_pageFlow.pitch;
}

qreal KalahariTextDocumentLayout::keptBlockTop(size_t index, qreal top) const {
    // The blocks kept with the next one from this one on, and the paragraph after them
    const size_t count = m_blockHeights.size();
    qreal needed = 0;  // from the top down to the end of that paragraph's first line
    size_t next = index;
    for (; next < count && (m_blockFlowEntries[next].flags & FLOW_KEEP_WITH_NEXT) != 0; ++next) {
        needed += m_blockHeights[next];
    }
    if (next >= count ||
        (m_blockFlowEntries[next].flags & (FLOW_PAGE_BREAK | FLOW_PAGE_BREAK_BEFORE)) != 0) {
        return top;  // nothing to keep them with: they stay where the text puts them
    }
    needed += m_blockFlowEntries[next].lead;

    // They move only from below the top of a text area, and only when they fit in the next
    // one (a longer run would not fit there either)
    const qreal pitch = m_pageFlow.pitch;
    const qreal page = std::floor((top + FLOW_EPSILON) / pitch);
    const qreal areaHeight = flowAreaHeight(page);
    const qreal offset = top - page * pitch;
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
    return lastPage * m_pageFlow.pitch + m_pageFlow.textHeight;
}

}  // namespace kalahari::editor
