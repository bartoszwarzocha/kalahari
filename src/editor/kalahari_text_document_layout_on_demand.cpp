// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_on_demand.cpp
/// @brief KalahariTextDocumentLayout: its configuration and the layout on demand (estimates,
///        the blocks laid out in the background)

#include <kalahari/editor/kalahari_text_document_layout.h>

#include <kalahari/editor/detail/layout_internal.h>

#include <kalahari/editor/block_space.h>
#include <kalahari/editor/detail/layout_flow_internal.h>
#include <kalahari/editor/detail/layout_notes_internal.h>  // IWYU pragma: keep (NoteBox complete for m_noteBoxes.clear())
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QDynamicPropertyChangeEvent>
#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextOption>
#include <QTextTable>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::editor {

using layout::extraLeading;
using layout::MAX_LINE_SPACING;
using layout::MIN_LINE_SPACING;
using layout::rowOfBlock;
using layout::UNBOUNDED_EXTENT;

namespace {

/// Accepted range of the spaces between two tab stops
constexpr int MIN_TAB_SPACES = 1;

constexpr int MAX_TAB_SPACES = 32;

/// Time one step of the background pass may take, so input stays responsive
constexpr qint64 BACKGROUND_STEP_MS = 4;

/// Share of the line width that wrapped text fills on average (estimates)
constexpr qreal AVERAGE_LINE_FILL = 0.95;

/// Prose whose width per character is the average character width of the estimates
const QString& estimateSample() {
    static const QString sample = QStringLiteral(
        "The quick brown fox jumps over the lazy dog. Zażółć gęślą jaźń, mówiła.");
    return sample;
}

/// Add blocks [first, last], laid out, to runs of consecutive blocks (first, count)
void addRun(std::vector<std::pair<int, int>>& runs, int first, int last) {
    if (!runs.empty() && runs.back().first + runs.back().second == first) {
        runs.back().second += last - first + 1;
    } else {
        runs.emplace_back(first, last - first + 1);
    }
}

}  // anonymous namespace

// =============================================================================
// Configuration
// =============================================================================

void KalahariTextDocumentLayout::setTextWidth(qreal width) {
    // QTextDocument::setTextWidth() re-lays out the whole document through
    // documentChanged() even when the width does not change.
    if (document()->textWidth() != width) {
        document()->setTextWidth(width);
    }
}

qreal KalahariTextDocumentLayout::textWidth() const {
    return document()->textWidth();
}

void KalahariTextDocumentLayout::setFont(const QFont& font) {
    // Same as setTextWidth(): setDefaultFont() always re-lays out the whole document.
    if (document()->defaultFont() != font) {
        document()->setDefaultFont(font);
    }
}

QFont KalahariTextDocumentLayout::font() const {
    return document()->defaultFont();
}

bool KalahariTextDocumentLayout::eventFilter(QObject* watched, QEvent* event) {
    if (watched == document() && event->type() == QEvent::DynamicPropertyChange &&
        static_cast<QDynamicPropertyChangeEvent*>(event)->propertyName() ==
            TAB_GUIDES_PROPERTY) {
        if (std::vector<double> guides = tabGuidesOf(*document()); guides != m_tabGuides) {
            m_tabGuides = std::move(guides);
            invalidateAll();  // the tabs of every paragraph go to the guides
        }
    }
    return QAbstractTextDocumentLayout::eventFilter(watched, event);
}

std::vector<qreal> KalahariTextDocumentLayout::tabGuidePositions() const {
    std::vector<qreal> positions;
    if (m_typography.pixelsPerMillimetre <= 0.0) {
        return positions;
    }
    positions.reserve(m_tabGuides.size());
    for (const double guide : m_tabGuides) {
        positions.push_back(guide * m_typography.pixelsPerMillimetre);
    }
    return positions;
}

QList<QTextOption::Tab> KalahariTextDocumentLayout::tabGuideTabs(const QTextBlock& block,
                                                                const LineFrame& frame) const {
    // The cells of a table have their own edges. Qt counts the tabs from the start of each
    // line, and a paragraph has one set of them: they are counted from its first line, which
    // a guide is mostly for (a line of its own: "Name<Tab>John"), so the lines after it are as
    // far off as its indent.
    QList<QTextOption::Tab> tabs;
    if (m_tabGuides.empty() || frame.rightToLeft || tableOf(block) != nullptr) {
        return tabs;
    }
    const qreal lineStart = frame.left + frame.firstIndent;
    for (const qreal position : tabGuidePositions()) {
        if (position > lineStart) {
            tabs.append(QTextOption::Tab(position - lineStart, QTextOption::LeftTab));
        }
    }
    return tabs;
}

void KalahariTextDocumentLayout::setPageFlow(const PageFlow& flow) {
    // Whole pixels keep the lines on the pixel grid; a page's text area is at least a pixel
    // high and fits within the pitch
    PageFlow normalized;
    normalized.textHeight = std::max<qreal>(0.0, std::round(flow.textHeight));
    if (flow.enabled) {
        normalized.enabled = true;
        normalized.textHeight = std::max<qreal>(1.0, normalized.textHeight);
        normalized.pitch = std::max(normalized.textHeight, std::round(flow.pitch));
        normalized.firstPageTop =
            std::clamp<qreal>(std::round(flow.firstPageTop), 0.0, normalized.textHeight);
    }
    if (normalized == m_pageFlow) {
        return;
    }
    const bool placementChanged = normalized.enabled || m_pageFlow.enabled;
    // An image is never higher than a page's text: the images get their sizes again
    const bool imagesChanged = m_hasImages && normalized.textHeight != m_pageFlow.textHeight;
    m_pageFlow = normalized;
    if (imagesChanged || placementChanged) {
        // New sizes of the images; or the line breaks stay (design metrics in every view),
        // but the lines of each block are placed anew: on the pages, or one under another
        invalidateAll();
    } else {
        // Only the height the endless text area takes at least: the lines stay
        reportDocumentSize();
    }
}

void KalahariTextDocumentLayout::setImageStore(std::shared_ptr<ImageStore> store) {
    if (store == m_imageStore) {
        return;
    }
    m_imageStore = std::move(store);
    if (m_hasImages) {
        invalidateAll();  // the sizes of their files
    }
}

void KalahariTextDocumentLayout::refreshImages() {
    if (m_hasImages) {
        invalidateAll();
    }
}

void KalahariTextDocumentLayout::setMissingImageColor(const QColor& color) {
    if (color == m_missingImageColor) {
        return;
    }
    m_missingImageColor = color;
    if (m_hasImages) {
        emit update(QRectF(0, 0, UNBOUNDED_EXTENT, UNBOUNDED_EXTENT));
    }
}

void KalahariTextDocumentLayout::setTypography(const LayoutTypography& typography) {
    LayoutTypography normalized = typography;
    normalized.lineSpacing = std::clamp(typography.lineSpacing, MIN_LINE_SPACING, MAX_LINE_SPACING);
    normalized.paragraphSpacing = std::max<qreal>(0, typography.paragraphSpacing);
    normalized.firstLineIndent = std::max<qreal>(0, typography.firstLineIndent);
    normalized.referencePointSize = std::max<qreal>(0, typography.referencePointSize);
    normalized.tabIndent = std::max<qreal>(0, typography.tabIndent);
    normalized.tabSpaces = std::clamp(typography.tabSpaces, MIN_TAB_SPACES, MAX_TAB_SPACES);
    if (normalized == m_typography) {
        return;
    }
    m_typography = normalized;
    clearMetrics();
    invalidateAll();
}

qreal KalahariTextDocumentLayout::typographyScale() const {
    if (m_typography.referencePointSize <= 0) {
        return 1.0;
    }
    const qreal pointSize = document()->defaultFont().pointSizeF();
    return pointSize > 0 ? pointSize / m_typography.referencePointSize : 1.0;
}

qreal KalahariTextDocumentLayout::paragraphSpacing() const {
    // Whole pixels keep the blocks below on the pixel grid
    return std::round(m_typography.paragraphSpacing * typographyScale());
}

qreal KalahariTextDocumentLayout::firstLineIndent() const {
    return m_typography.firstLineIndent * typographyScale();
}

void KalahariTextDocumentLayout::layoutAllBlocks() {
    invalidateAll();
    layoutPendingBlocks();
}

// =============================================================================
// Layout on demand
// =============================================================================

bool KalahariTextDocumentLayout::isLaidOut(int blockNumber) const {
    return blockNumber >= 0 && static_cast<size_t>(blockNumber) < m_blockPending.size() &&
           m_blockPending[static_cast<size_t>(blockNumber)] == 0;
}

bool KalahariTextDocumentLayout::ensureLaidOut(int first, int last) {
    const int pendingBefore = m_pendingCount;
    if (pendingBefore > 0) {
        layOutPending(first, last, -1);
    }
    return m_pendingCount != pendingBefore;
}

void KalahariTextDocumentLayout::layoutPendingBlocks() {
    layOutPending(0, static_cast<int>(m_blockHeights.size()) - 1, -1);
}

void KalahariTextDocumentLayout::ensureLaidOutTo(qreal y) {
    // Laying blocks out changes their heights, and so which block is at y
    while (ensureLaidOut(0, blockNumberAtY(y))) {
    }
}

QTextLayout* KalahariTextDocumentLayout::blockLayout(const QTextBlock& block) {
    if (!block.isValid()) {
        return nullptr;
    }
    if (auto* layout =
            qobject_cast<KalahariTextDocumentLayout*>(block.document()->documentLayout())) {
        layout->ensureLaidOut(block.blockNumber(), block.blockNumber());
    }
    return block.layout();
}

int KalahariTextDocumentLayout::layOutPending(int first, int last, qint64 budgetMs) {
    first = std::max(first, 0);
    last = std::min(last, static_cast<int>(m_blockHeights.size()) - 1);
    if (m_pendingCount == 0 || first > last) {
        return last;
    }

    QElapsedTimer timer;
    timer.start();

    // Runs of consecutive blocks laid out, announced once the caches are consistent
    std::vector<std::pair<int, int>> runs;
    bool heightChanged = false;
    int number = first;
    QTextBlock block = document()->findBlockByNumber(first);
    for (; number <= last && block.isValid(); ++number, block = block.next()) {
        if (m_blockPending[static_cast<size_t>(number)] == 0) {
            continue;
        }
        if (const QTextTable* table = tableOf(block)) {
            // The row, with the rows laid out with it (tableBand()), and on after them
            const int row = rowOfBlock(*table, block);
            const auto [bandFirst, bandLast] = layOutTableRows(*table, row, row, &heightChanged);
            addRun(runs, bandFirst, bandLast);
            number = std::max(number, bandLast);
            block = document()->findBlockByNumber(number);
        } else {
            heightChanged |= layOutBlock(number, block);
            addRun(runs, number, number);
        }
        if (m_pendingCount == 0 || (budgetMs >= 0 && timer.elapsed() >= budgetMs)) {
            ++number;
            break;
        }
    }
    if (!runs.empty()) {
        announceLaidOut(runs, heightChanged);
    }
    return number - 1;
}

void KalahariTextDocumentLayout::announceLaidOut(const std::vector<std::pair<int, int>>& runs,
                                                 bool heightChanged) {
    // With page flow, the new lines are placed on the pages with the positions; whether
    // that moves the blocks below is known only then. The lines of a paragraph beside an
    // image the text flows around are placed beside it with the positions too.
    heightChanged = heightChanged || m_pageFlow.enabled || m_hasFloats;
    if (heightChanged) {
        m_positionsDirty = true;
    }
    if (m_pendingCount == 0) {
        m_backgroundTimer->stop();
    }
    for (const auto& [runFirst, runCount] : runs) {
        emit blocksLaidOut(runFirst, runCount);
    }
    const int firstLaidOut = runs.front().first;
    const int lastLaidOut = runs.back().first + runs.back().second - 1;
    // Also for unchanged heights: the lines are new (a block's estimate can be exact while
    // its text wraps differently from before)
    emit blockGeometryChanged(firstLaidOut);
    notifyGeometryChanged(firstLaidOut,
                          heightChanged ? UNBOUNDED_EXTENT
                                        : blockY(lastLaidOut) + blockHeight(lastLaidOut));
}

void KalahariTextDocumentLayout::layoutStep() {
    const auto count = static_cast<int>(m_blockPending.size());
    if (m_pendingCount == 0 || count == 0) {
        m_backgroundTimer->stop();
        return;
    }

    // The next waiting block from where the last step stopped, wrapping around
    if (m_backgroundNext >= count) {
        m_backgroundNext = 0;
    }
    auto it = std::ranges::find(m_blockPending.begin() + m_backgroundNext, m_blockPending.end(), 1);
    if (it == m_blockPending.end()) {
        it = std::ranges::find(m_blockPending, 1);
    }
    if (it == m_blockPending.end()) {
        m_pendingCount = 0;  // nothing waits after all
        m_backgroundTimer->stop();
        return;
    }
    const auto first = static_cast<int>(std::distance(m_blockPending.begin(), it));
    m_backgroundNext = layOutPending(first, count - 1, BACKGROUND_STEP_MS) + 1;
}

void KalahariTextDocumentLayout::invalidateAll() {
    const QTextDocument* doc = document();
    updateEstimateMetrics();
    recountMarginsFrom(0);

    const auto count = static_cast<size_t>(doc->blockCount());
    if (m_blockHeights.size() != count || m_blockExtents.size() != count) {
        // Out of step with the document (first layout, or a change the cache missed):
        // the text length is the only extent known
        m_blockExtents.clear();
        m_blockExtents.reserve(count);
        for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
            m_blockExtents.push_back(block.length());
        }
        m_blockExtents.resize(count, 1);
        m_blockHeights.resize(count);
    }
    m_blockFlowEntries.assign(count, FlowEntry());
    m_hasFloats = false;  // until a block has an image the text flows around (addFloat())
    m_blockSpaceBelow.assign(count, 0.0);
    m_blockNotesBelow.assign(count, 0.0);
    m_noteBoxes.clear();

    QTextBlock block = doc->begin();
    size_t i = 0;
    while (i < count && block.isValid()) {
        if (const QTextTable* table = tableOf(block)) {
            i = estimateTable(*table, i);
            block = doc->findBlockByNumber(static_cast<int>(i));
            continue;
        }
        const BlockMetrics& metrics = blockMetrics(block);
        m_blockHeights[i] = estimatedHeight(m_blockExtents[i], metrics);
        m_blockSpaceBelow[i] = askSpaceBelow(block, &m_blockNotesBelow[i]);
        storeFlowEntries(static_cast<int>(i), block,
                         metrics.spaceBefore + metrics.estimatedLineHeight);
        ++i;
        block = block.next();
    }
    m_blockPending.assign(count, 1);
    m_blockFlowOffsets.assign(count, FLOW_UNPLACED);
    m_blockFlowHeights.assign(count, 0.0);
    m_pendingCount = static_cast<int>(count);
    m_positionsDirty = true;
    m_backgroundNext = 0;
    if (m_pendingCount > 0) {
        m_backgroundTimer->start();
    }
    emit blockGeometryChanged(0);
    notifyGeometryChanged(0, UNBOUNDED_EXTENT);
}

size_t KalahariTextDocumentLayout::estimateTable(const QTextTable& table, size_t first) {
    // Its rows from the estimated heights of its cells
    const size_t count = m_blockHeights.size();
    size_t next = first;
    for (const TableBlockLayout& entry : layoutTable(table, true, false)) {
        if (next < count) {
            m_blockHeights[next] = entry.height;
            m_blockFlowEntries[next] = entry.flow;
        }
        ++next;
    }
    // The notes of its cells under its last block
    const QTextBlock tableLast = document()->findBlock(table.lastPosition());
    if (tableLast.isValid() && std::cmp_less(tableLast.blockNumber(), count)) {
        const auto last = static_cast<size_t>(tableLast.blockNumber());
        m_blockSpaceBelow[last] = askSpaceBelow(tableLast, &m_blockNotesBelow[last]);
    }
    return next;
}

void KalahariTextDocumentLayout::updateEstimateMetrics() {
    const QFontMetricsF metrics(document()->defaultFont());
    const QString& sample = estimateSample();
    m_averageCharWidth =
        std::max<qreal>(1.0, metrics.horizontalAdvance(sample) / static_cast<qreal>(sample.size()));
    // As Qt sizes a line: ascent + descent, rounded up to whole pixels
    const qreal lineHeight = std::ceil(metrics.ascent() + metrics.descent());
    m_estimatedLineHeight = lineHeight + extraLeading(lineHeight, m_typography.lineSpacing);
}

qreal KalahariTextDocumentLayout::estimatedHeight(qreal extent, const BlockMetrics& metrics,
                                                  qreal ownWidth) const {
    return (estimatedLines(extent, metrics, ownWidth) * metrics.estimatedLineHeight) +
           metrics.spaceBefore + metrics.spaceAfter;
}

qreal KalahariTextDocumentLayout::estimatedLines(qreal extent, const BlockMetrics& metrics,
                                                 qreal ownWidth) const {
    const qreal width = ownWidth >= 0 ? ownWidth : document()->textWidth();
    const qreal lineWidth =
        std::max<qreal>(1.0, (width > 0 ? width : UNWRAPPED_LINE_WIDTH) - metrics.leftMargin -
                                 metrics.rightMargin) *
        AVERAGE_LINE_FILL;
    return std::max<qreal>(1.0, std::ceil(extent * m_averageCharWidth / lineWidth));
}

void KalahariTextDocumentLayout::recountMarginsFrom(int blockNumber) {
    m_marginCountsFrom = std::min(m_marginCountsFrom, std::max(blockNumber, 0));
}

qreal KalahariTextDocumentLayout::askSpaceBelow(const QTextBlock& block, qreal* notes) const {
    // The notes first, the cards of the annotations under them
    const qreal notesRoom = askNotesBelow(block);
    if (notes != nullptr) {
        *notes = notesRoom;
    }
    // The cells of a row side by side are as high as the row: no space under one of them
    if (!m_spaceBelowProvider || m_pageFlow.enabled || tableOf(block) != nullptr) {
        return notesRoom;
    }
    return notesRoom + std::ceil(std::max<qreal>(0.0, m_spaceBelowProvider(block)));
}

void KalahariTextDocumentLayout::setSpaceBelowProvider(SpaceBelowProvider provider) {
    if (!provider && !m_spaceBelowProvider) {
        return;
    }
    m_spaceBelowProvider = std::move(provider);
    updateSpaceBelow(0);
}

void KalahariTextDocumentLayout::updateSpaceBelow(int first, int last) {
    // Asked in the middle of a change, the cache is out of step with the blocks: the change
    // asks every block it touched by itself
    const auto count = static_cast<int>(m_blockSpaceBelow.size());
    if (document()->blockCount() != count || m_blockNotesBelow.size() != m_blockSpaceBelow.size()) {
        return;
    }
    first = std::max(first, 0);
    last = last < 0 ? count - 1 : std::min(last, count - 1);
    bool changed = false;
    QTextBlock block = document()->findBlockByNumber(first);
    for (int number = first; number <= last && block.isValid(); ++number, block = block.next()) {
        qreal notes = 0.0;
        const qreal space = askSpaceBelow(block, &notes);
        qreal& stored = m_blockSpaceBelow[static_cast<size_t>(number)];
        m_blockNotesBelow[static_cast<size_t>(number)] = notes;
        if (space != stored) {
            stored = space;
            changed = true;
        }
    }
    if (!changed) {
        return;
    }
    // The blocks below move; their lines stay
    m_positionsDirty = true;
    emit blockGeometryChanged(first);
    notifyGeometryChanged(first, UNBOUNDED_EXTENT);
}

qreal KalahariTextDocumentLayout::spaceBelow(int blockNumber) const {
    const auto index = static_cast<size_t>(blockNumber);
    return blockNumber >= 0 && index < m_blockSpaceBelow.size() ? m_blockSpaceBelow[index] : 0.0;
}

void KalahariTextDocumentLayout::reportDocumentSize() {
    const QSizeF size = documentSize();
    if (size != m_lastReportedSize) {
        m_lastReportedSize = size;
        emit documentSizeChanged(size);
    }
    // The page fields count the pages again after the change, once the layout is done (the
    // fields not counted yet may have one)
    if (m_pageFlow.enabled && !m_pageFieldsQueued &&
        (m_hasPageFields || m_captionNumbersDirty) && pageCount() != m_fieldPages) {
        m_pageFieldsQueued = true;
        QMetaObject::invokeMethod(this, "refreshPageFields", Qt::QueuedConnection);
    }
}

void KalahariTextDocumentLayout::notifyGeometryChanged(int first, qreal bottom) {
    reportDocumentSize();

    const qreal top = blockY(first);
    emit update(QRectF(0, top, UNBOUNDED_EXTENT, bottom - top));
}

}  // namespace kalahari::editor
