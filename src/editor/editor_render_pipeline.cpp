// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline.cpp
/// @brief Render pipeline: what it draws from, what it draws in which order, and the repaints
///        (OpenSpec #00043 Phase 12.1)

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/text_tables.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/editor/viewport_manager.h>

#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QRegion>

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

EditorRenderPipeline::EditorRenderPipeline(QObject* parent) : QObject(parent) {}

EditorRenderPipeline::~EditorRenderPipeline() = default;

void EditorRenderPipeline::setTextSource(std::unique_ptr<ITextSource> source) {
    m_textSource = std::move(source);
    markAllDirty();
}

void EditorRenderPipeline::setViewportManager(ViewportManager* viewport) {
    m_viewportManager = viewport;
}

void EditorRenderPipeline::setSearchEngine(SearchEngine* engine) {
    m_searchEngine = engine;
}

// =============================================================================
// What is drawn, in order
// =============================================================================

void EditorRenderPipeline::ensureVisibleLaidOut() {
    // Blocks waiting for layout have estimated heights; laying them out changes the
    // heights, and the viewport keeps the text at its top in place by moving the scroll
    // position. Repeat until the range shown is laid out.
    updateVisibleRange();
    if (!m_textSource) {
        return;
    }
    const RenderContext::Computed& computed = m_context.computed;
    bool moved = true;
    while (moved) {
        const size_t first = computed.firstVisibleParagraph;
        const size_t last = computed.lastVisibleParagraph;
        m_textSource->ensureLayouted(firstParagraphToLayOut(first), last);
        updateVisibleRange();
        moved = first != computed.firstVisibleParagraph || last != computed.lastVisibleParagraph;
    }
}

void EditorRenderPipeline::render(QPainter* painter, const QRect& clipRect) {
    if (painter == nullptr) {
        return;
    }

    painter->save();
    painter->setClipRect(clipRect);

    // Stage 1+2: Get visible range and ensure layouts
    ensureVisibleLaidOut();

    // Stage 4: Render. One path for every view mode: the layout has placed the lines on
    // the pages (page mode), so only the visible paragraphs are drawn, through the same
    // document-to-widget mapping.
    renderBackground(painter, clipRect);
    if (m_context.viewMode == ViewMode::Page) {
        renderPages(painter, clipRect);
    } else {
        renderEndlessPage(painter, clipRect);
    }
    renderText(painter, clipRect);

    painter->restore();
}

void EditorRenderPipeline::renderText(QPainter* painter, const QRect& clipRect) {
    // The grids of the tables, under the selection and the text; a selection of whole
    // cells is drawn as their background
    const RenderContext::Computed& computed = m_context.computed;
    const std::vector<TableGrid> tables =
        m_textSource ? m_textSource->tablesIn(computed.firstVisibleParagraph,
                                              computed.lastVisibleParagraph)
                     : std::vector<TableGrid>{};
    const std::optional<TableCellSelection> selectedCells =
        hasSelection() && m_textSource ? m_textSource->cellSelection(m_selection) : std::nullopt;
    renderTables(painter, tables, selectedCells);

    // Highlights: the backgrounds of the fields under the selection, the others under the
    // text like the selection, the marks over it
    const std::vector<ParagraphHighlight> highlights = visibleHighlights(clipRect);
    renderFieldBackgrounds(painter, highlights);
    if (!selectedCells) {
        renderSelection(painter);
    }
    renderHighlightBackgrounds(painter, highlights);

    // The fragment of the annotation whose card the mouse is on, under the text too
    renderFragmentHighlight(painter);

    // The fragments linked to the points of a text for publishers: under the text, and their
    // bars on the margin
    renderPointMarks(painter);

    // The annotations' marks, under the text: the letters stay readable; the paperclips of
    // the paragraphs, in the margin
    renderAnnotationMarks(painter, clipRect);
    renderParagraphMarks(painter, clipRect);

    // Paragraph text (already viewport-culled internally), and the copies of the header
    // rows of the tables at the top of the pages they go on to
    renderParagraphs(painter, clipRect);
    if (!tables.empty()) {
        renderHeaderCopies(painter, tables, clipRect);
    }
    renderPageDecorations(painter, clipRect);

    // The numbers on the left margin
    renderMarginNumbers(painter, clipRect);

    renderHighlightMarks(painter, highlights);
    renderCarets(painter);
}

void EditorRenderPipeline::updateVisibleRange() {
    RenderContext::Computed& computed = m_context.computed;
    if (!m_textSource || m_context.viewportSize.isEmpty()) {
        computed.firstVisibleParagraph = 0;
        computed.lastVisibleParagraph = 0;
        return;
    }

    // Use viewport manager if available
    if (m_viewportManager != nullptr) {
        computed.firstVisibleParagraph = m_viewportManager->firstVisibleParagraph();
        computed.lastVisibleParagraph = m_viewportManager->lastVisibleParagraph();
        return;
    }

    // Calculate visible range from the document y shown at the top and bottom edges
    const double viewTop = widgetToDocument(QPointF(0.0, 0.0)).y();
    const double viewBottom = widgetToDocument(QPointF(0.0, m_context.viewportSize.height())).y();
    computed.firstVisibleParagraph = m_textSource->firstParagraphAtY(viewTop);
    computed.lastVisibleParagraph = m_textSource->paragraphAtY(viewBottom);

    // Clamp to valid range
    const size_t count = m_textSource->paragraphCount();
    if (count > 0 && computed.lastVisibleParagraph >= count) {
        computed.lastVisibleParagraph = count - 1;
    }
}

// =============================================================================
// Repaints
// =============================================================================

void EditorRenderPipeline::markAllDirty() {
    const auto width = static_cast<int>(m_context.viewportSize.width());
    const auto height = static_cast<int>(m_context.viewportSize.height());
    if (width > 0 && height > 0) {
        emit repaintRequested(QRegion(0, 0, width, height));
    }
}

void EditorRenderPipeline::markDirty(const QRect& region) {
    if (!region.isEmpty()) {
        emit repaintRequested(QRegion(region));
    }
}

void EditorRenderPipeline::markParagraphDirty(size_t paragraphIndex) {
    if (!m_textSource) {
        return;
    }
    const double widgetY = paragraphWidgetY(paragraphIndex);
    const double height =
        m_textSource->paragraphHeight(paragraphIndex) * m_context.computed.viewScale;
    markDirty(QRect(0, static_cast<int>(widgetY), static_cast<int>(m_context.viewportSize.width()),
                    static_cast<int>(height + 1)));
}

}  // namespace kalahari::editor
