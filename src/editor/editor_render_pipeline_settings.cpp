// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_settings.cpp
/// @brief Render pipeline: its settings, and what they compute (the scales, the page and its
///        margins, the width of the text, the page's place in the view)

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/editor/viewport_manager.h>

#include <QColor>
#include <QFont>
#include <QMarginsF>
#include <QSizeF>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kalahari::editor {

// =============================================================================
// The context and its shortcuts
// =============================================================================

void EditorRenderPipeline::setContext(const RenderContext& context) {
    const bool fontChanged = m_context.font != context.font;

    m_context = context;

    // Update text source if the font changed
    if (m_textSource && fontChanged) {
        m_textSource->setFont(m_context.font);
        m_textSource->setTextWidth(m_context.computed.textWidth);
    }

    markAllDirty();
}

void EditorRenderPipeline::setViewMode(ViewMode mode) {
    if (m_context.viewMode != mode) {
        m_context.viewMode = mode;
        markAllDirty();
    }
}

void EditorRenderPipeline::setViewportSize(const QSizeF& size) {
    if (m_context.viewportSize == size) {
        return;  // No change
    }
    m_context.viewportSize = size;
    updateVisibleRange();
}

void EditorRenderPipeline::setScreenDpi(double dpi) {
    if (dpi < 1.0) {
        dpi = DEFAULT_DPI;  // Sanity check
    }
    if (qFuzzyCompare(m_context.screenDpi, dpi)) {
        return;  // No change
    }

    // No relayout: the text is sized in points, which Qt converts with this same logical
    // DPI. Only the page geometry depends on it (recomputed by applyInitialConfig()).
    m_context.screenDpi = dpi;
    markAllDirty();
}

// =============================================================================
// Everything at once
// =============================================================================

void EditorRenderPipeline::configure(const RenderContext& context) {
    m_context = context;
    applyInitialConfig();
}

void EditorRenderPipeline::applyInitialConfig() {
    // Perform ALL calculations in order
    computeDpiScaling();
    computeTypography();
    computePageLayout();
    computeMargins();
    computeTextWidth();
    computeViewGeometry();
    applyComputedToSource();
    markAllDirty();
}

// =============================================================================
// What the settings compute
// =============================================================================

void EditorRenderPipeline::computeDpiScaling() {
    // screenDpi is the logical DPI Qt already uses for the font's points, so only zoom
    // scales the text; the DPI converts page sizes (points) and margins (mm) to pixels.
    RenderContext::Computed& computed = m_context.computed;
    computed.mmToPixels = m_context.screenDpi / MM_PER_INCH;
    computed.totalScale = m_context.zoomFactor;

    // Every view zooms the page as a whole with the painter, so the line breaks stay; at
    // 100% the page has its size on paper
    computed.viewScale = computed.totalScale * m_context.paperScale;
}

void EditorRenderPipeline::computeTypography() {
    // Spacing and indent are pixels at 100% zoom, i.e. for the base font; the zoom scales
    // them with the painter, like the text
    LayoutTypography typography = m_context.typography;
    typography.referencePointSize = m_context.font.pointSizeF();
    // The tab guides are millimetres of the page, whatever the font
    typography.pixelsPerMillimetre = m_context.screenDpi / MM_PER_INCH;
    m_context.computed.typography = typography;
}

void EditorRenderPipeline::computeMargins() {
    // The page's own margins (computePageLayout() fits them to the page) in every view:
    // the continuous views are an endless page
    RenderContext::Computed& computed = m_context.computed;
    computed.marginLeft = computed.pageMargins.left();
    computed.marginTop = computed.pageMargins.top();
    computed.marginRight = computed.pageMargins.right();
    computed.marginBottom = computed.pageMargins.bottom();
}

void EditorRenderPipeline::computePageLayout() {
    RenderContext::Computed& computed = m_context.computed;

    // Page size in document units (the page size is in points, the margins in mm)
    const double pointsToPixels = m_context.screenDpi / POINTS_PER_INCH;
    computed.pageWidthPixels = m_context.pageMode.pageSize.width() * pointsToPixels;
    computed.pageHeightPixels = m_context.pageMode.pageSize.height() * pointsToPixels;
    // A text field: the page takes the view beside the scroll bar, in document units (the
    // view scale zooms it), less the gap around it. Not before the view has a size.
    const bool fillsView = m_context.pageMode.fillsView && !m_context.viewportSize.isEmpty();
    if (fillsView) {
        const double scale = computed.viewScale > 0.0 ? computed.viewScale : 1.0;
        const double gap = std::max(0.0, m_context.pageMode.pageSpacing);
        const double width =
            std::max(0.0, m_context.viewportSize.width() - m_context.scrollBarWidth);
        const double height =
            std::max(0.0, m_context.viewportSize.height() - m_context.topBarHeight);
        computed.pageWidthPixels = std::max(1.0, (width / scale) - (2 * gap));
        computed.pageHeightPixels = std::max(1.0, (height / scale) - (2 * gap));
    }

    // Margins taking more than the page leaves for text are scaled down together
    const auto fit = [](double first, double second, double extent) {
        first = std::max(0.0, first);
        second = std::max(0.0, second);
        const double available = extent * (1.0 - MIN_PAGE_TEXT_SHARE);
        const double total = first + second;
        const double factor = total > available && total > 0.0 ? available / total : 1.0;
        return std::pair{first * factor, second * factor};
    };
    const QMarginsF& mm = m_context.pageMode.marginsMm;
    const auto [left, right] = fit(mm.left() * computed.mmToPixels,
                                   mm.right() * computed.mmToPixels, computed.pageWidthPixels);
    const auto [top, bottom] = fit(mm.top() * computed.mmToPixels,
                                   mm.bottom() * computed.mmToPixels, computed.pageHeightPixels);
    computed.pageMargins = QMarginsF(left, top, right, bottom);

    // Whole pixels, as the layout places the lines (on the pixel grid): the sheets follow
    // the same pitch, or the text drifts off them page by page (A4 is 1122.52 px high at
    // 96 dpi)
    // A text field's text area is rounded down: a short text leaves nothing to scroll
    const double textArea = computed.pageHeightPixels - top - bottom;
    computed.textAreaHeight =
        std::max(1.0, fillsView ? std::floor(textArea) : std::round(textArea));
    computed.pagePitch = std::max(
        computed.textAreaHeight,
        std::round(computed.pageHeightPixels + std::max(0.0, m_context.pageMode.pageSpacing)));
}

void EditorRenderPipeline::computeTextWidth() {
    // The page width minus its margins in every view: the lines break as on the printed
    // page, whatever the size of the view
    const RenderContext::Computed& computed = m_context.computed;
    const double width = computed.pageWidthPixels - computed.marginLeft - computed.marginRight;
    // A page whose margins take nearly all of it must not wrap the text a few glyphs per
    // line
    m_context.computed.textWidth = std::max(MIN_TEXT_WIDTH, width);
}

void EditorRenderPipeline::computeViewGeometry() {
    RenderContext::Computed& computed = m_context.computed;
    const double scale = computed.viewScale;
    const double viewWidth = m_context.viewportSize.width();
    const double viewHeight = m_context.viewportSize.height();

    // Typewriter scrolling: room below the last line, so that the last lines can be
    // scrolled up to the focus height. None above the first line: the text starts at the
    // top, and the cursor line stays at the focus height once it has come down to it.
    double typewriterBottom = 0.0;
    if (m_context.typewriter.enabled && viewHeight > 0.0) {
        const double focus = std::clamp(m_context.typewriter.focusPosition, 0.0, 1.0);
        typewriterBottom = (1.0 - focus) * viewHeight;
    }

    // The pages, or the endless page of the continuous views, are a column with the page
    // gap around it, the same in every view. It is centred while it fits the view and
    // scrolls sideways when the zoom makes it wider.
    // The desk left of the page has room for the numbers on the margin where the margin is
    // narrower than they are
    const double gap = std::max(0.0, m_context.pageMode.pageSpacing);
    computed.deskLeft = gap + marginNumbersRoom();
    const double pageWidth = computed.pageWidthPixels * scale;
    const double pagesViewWidth = std::max(0.0, viewWidth - m_context.scrollBarWidth);
    computed.contentWidth = pageWidth + ((computed.deskLeft + gap) * scale);
    const double maxX = std::max(0.0, computed.contentWidth - pagesViewWidth);
    m_context.scrollX = std::clamp(m_context.scrollX, 0.0, maxX);
    computed.pageCenterOffset =
        maxX > 0.0 ? (computed.deskLeft * scale) - m_context.scrollX
                   : std::max((pagesViewWidth - pageWidth) / 2, computed.deskLeft * scale);
    computed.originX = computed.pageCenterOffset + (computed.marginLeft * scale);
    // A bar over the view's top edge (find/replace) takes the top of the view: the pages
    // start below it, and the scroll range has room for it, so that no line is hidden under
    // the bar at the start of the text
    const double topBar = m_context.topBarHeight;
    computed.originY = topBar + ((gap + computed.marginTop) * scale);
    computed.scrollPaddingTop = (topBar / scale) + gap + computed.marginTop;
    computed.scrollPaddingBottom = gap + computed.marginBottom + (typewriterBottom / scale);

    // The viewport manager works in document units: it needs the scale and where the
    // scroll position is shown to tell the visible paragraphs and the scroll range
    if (m_viewportManager != nullptr) {
        m_viewportManager->setViewGeometry(scale, computed.originY);
        m_viewportManager->setTopScrollPadding(computed.scrollPaddingTop);
        m_viewportManager->setBottomScrollPadding(computed.scrollPaddingBottom);
    }
}

void EditorRenderPipeline::recomputePage() {
    computePageLayout();
    computeMargins();
    computeTextWidth();
    applyWidthToSource();
    applyPageFlowToSource();
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::fitPageToView() {
    if (m_context.pageMode.fillsView) {
        recomputePage();
        return;
    }
    computeViewGeometry();
    markAllDirty();
}

// =============================================================================
// What the text is given
// =============================================================================

void EditorRenderPipeline::applyComputedToSource() {
    applyFontToSource();
    applyWidthToSource();
    applyTypographyToSource();
    applyPageFlowToSource();
}

void EditorRenderPipeline::applyFontToSource() {
    if (m_textSource) {
        m_textSource->setFont(m_context.font);
    }
}

void EditorRenderPipeline::applyWidthToSource() {
    if (m_textSource) {
        m_textSource->setTextWidth(m_context.computed.textWidth);
    }
}

void EditorRenderPipeline::applyTypographyToSource() {
    if (m_textSource) {
        m_textSource->setTypography(m_context.computed.typography);
    }
}

void EditorRenderPipeline::applyPageFlowToSource() {
    if (!m_textSource) {
        return;
    }
    // The layout places the lines on the pages; the other views have one endless page, at
    // least as high as a page (a short chapter looks as in the page view)
    PageFlow flow;
    flow.textHeight = m_context.computed.textAreaHeight;
    if (m_context.viewMode == ViewMode::Page) {
        flow.enabled = true;
        flow.pitch = m_context.computed.pagePitch;
        flow.firstPageTop = m_context.pageMode.firstPageTop;
    }
    m_textSource->setPageFlow(flow);
}

// =============================================================================
// One setting at a time
// =============================================================================

void EditorRenderPipeline::setConfigFont(const QFont& font) {
    if (m_context.font == font) {
        return;  // No change
    }

    m_context.font = font;
    computeTypography();  // the base font size is the typography's reference size
    applyFontToSource();
    applyTypographyToSource();
    markAllDirty();
}

void EditorRenderPipeline::setConfigZoom(double factor) {
    factor = std::clamp(factor, MIN_ZOOM_FACTOR, MAX_ZOOM_FACTOR);
    if (qFuzzyCompare(m_context.zoomFactor, factor)) {
        return;  // No change
    }

    // Only the painter scale changes: the text keeps its font, width and line breaks (a
    // text field's text takes the field's width again)
    m_context.zoomFactor = factor;
    computeDpiScaling();  // Recalculates totalScale, viewScale
    fitPageToView();
}

void EditorRenderPipeline::setConfigPaperScale(double scale) {
    scale = scale > 0.0 ? scale : 1.0;
    if (qFuzzyCompare(m_context.paperScale, scale)) {
        return;  // No change
    }

    m_context.paperScale = scale;
    computeDpiScaling();  // The page view's scale
    fitPageToView();
}

void EditorRenderPipeline::setConfigTypography(const LayoutTypography& typography) {
    if (m_context.typography == typography) {
        return;  // No change
    }

    m_context.typography = typography;
    computeTypography();
    applyTypographyToSource();
    markAllDirty();
}

void EditorRenderPipeline::setConfigViewportSize(const QSizeF& size) {
    if (m_context.viewportSize == size) {
        return;  // No change
    }

    // The text keeps the page's width in every view: only the page's place in the view
    // changes. A text field's text takes the field's new size.
    m_context.viewportSize = size;
    fitPageToView();
    updateVisibleRange();
}

void EditorRenderPipeline::setConfigPageLayout(const QSizeF& pageSize, const QMarginsF& marginsMm,
                                               double pageGap, bool mirrorMargins) {
    PageModeConfig& page = m_context.pageMode;
    if (page.pageSize == pageSize && page.marginsMm == marginsMm &&
        qFuzzyCompare(page.pageSpacing, pageGap) && page.mirrorMargins == mirrorMargins) {
        return;
    }

    page.pageSize = pageSize;
    page.marginsMm = marginsMm;
    page.pageSpacing = pageGap;
    page.mirrorMargins = mirrorMargins;  // the text of every page is as wide: no relayout
    recomputePage();
}

void EditorRenderPipeline::setConfigFillsView(bool fills) {
    if (m_context.pageMode.fillsView == fills) {
        return;
    }

    m_context.pageMode.fillsView = fills;
    recomputePage();
}

void EditorRenderPipeline::setConfigShowPageNumbers(bool show) {
    if (m_context.pageMode.showPageNumbers == show) {
        return;
    }

    m_context.pageMode.showPageNumbers = show;
    markAllDirty();
}

void EditorRenderPipeline::setConfigFirstPageNumber(int number) {
    if (m_context.pageMode.firstPageNumber == number) {
        return;
    }

    m_context.pageMode.firstPageNumber = number;
    markAllDirty();
}

void EditorRenderPipeline::setConfigTypewriter(bool enabled, double focusPosition) {
    TypewriterConfig& typewriter = m_context.typewriter;
    if (typewriter.enabled == enabled && qFuzzyCompare(typewriter.focusPosition, focusPosition)) {
        return;
    }

    typewriter.enabled = enabled;
    typewriter.focusPosition = focusPosition;
    computeViewGeometry();
    updateVisibleRange();
    markAllDirty();
}

void EditorRenderPipeline::setConfigFocus(bool enabled) {
    if (m_context.focus == enabled) {
        return;
    }

    m_context.focus = enabled;
    markAllDirty();
}

void EditorRenderPipeline::setConfigFormattingMarks(bool show) {
    if (m_context.showFormattingMarks == show) {
        return;
    }

    m_context.showFormattingMarks = show;
    markAllDirty();
}

void EditorRenderPipeline::setConfigMarginNumbers(const MarginNumbers& numbers) {
    if (m_context.marginNumbers == numbers) {
        return;
    }

    m_context.marginNumbers = numbers;
    // The desk beside the page may need room for them, or no more
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigAnnotationMarkScale(double scale) {
    if (qFuzzyCompare(m_context.annotationMarkScale, scale)) {
        return;
    }

    m_context.annotationMarkScale = scale;
    markAllDirty();
}

void EditorRenderPipeline::setConfigTextFrameBorder(bool show, const QColor& color, int width) {
    if (m_context.showTextFrameBorder == show && m_context.textFrameBorderColor == color &&
        m_context.textFrameBorderWidth == width) {
        return;
    }

    m_context.showTextFrameBorder = show;
    m_context.textFrameBorderColor = color;
    m_context.textFrameBorderWidth = width;
    markAllDirty();
}

void EditorRenderPipeline::setConfigScrollX(double x) {
    const double oldScrollX = m_context.scrollX;
    m_context.scrollX = x;
    computeViewGeometry();  // clamps the offset
    if (!qFuzzyCompare(m_context.scrollX, oldScrollX)) {
        markAllDirty();
    }
}

void EditorRenderPipeline::setConfigScrollBarWidth(double width) {
    if (qFuzzyCompare(m_context.scrollBarWidth, width)) {
        return;
    }

    m_context.scrollBarWidth = width;
    fitPageToView();
}

void EditorRenderPipeline::setConfigTopBarHeight(double height) {
    height = std::max(0.0, height);
    if (qFuzzyCompare(m_context.topBarHeight, height)) {
        return;
    }

    m_context.topBarHeight = height;
    fitPageToView();
}

void EditorRenderPipeline::setConfigColors(const RenderColors& colors) {
    m_context.colors = colors;
    // No layout recalculation needed - just repaint
    markAllDirty();
}

void EditorRenderPipeline::setConfigViewMode(ViewMode mode) {
    if (m_context.viewMode == mode) {
        return;
    }

    m_context.viewMode = mode;

    // Every view has the page's width, margins and zoom, so the line breaks stay: only
    // the page view places the lines on pages
    applyPageFlowToSource();
    computeViewGeometry();
    markAllDirty();
}

// =============================================================================
// Lightweight updates
// =============================================================================

void EditorRenderPipeline::updateScroll(double scrollY) {
    m_context.scrollY = scrollY;
}

}  // namespace kalahari::editor
