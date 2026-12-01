// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline.cpp
/// @brief Implementation of unified rendering pipeline (OpenSpec #00043 Phase 12.1)

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/core/logger.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/character_format.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/formatting_marks.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/text_tables.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/editor/viewport_manager.h>

#include <QFont>
#include <QFontMetricsF>
#include <QPaintDevice>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextLine>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// How far left and right of its paragraph a line of a printed page may reach (document
/// units): the clip of renderPrintedPage() cuts only above and below the page's text area
constexpr double PRINTED_LINE_REACH = 1.0e6;

/// Size of the page numbers relative to the text font
constexpr double PAGE_NUMBER_FONT_SCALE = 0.8;

/// The numbers on the margin: their right edge this far left of the text (or half the
/// margin, when it is narrower than twice as much, but never closer than the smallest gap),
/// and their size without a valid one. A margin narrower than the numbers leaves them on the
/// desk beside the page, which has room for as many digits at least
constexpr double MARGIN_NUMBER_GAP_MM = 8.0;
constexpr double MIN_MARGIN_NUMBER_GAP_MM = 2.0;
constexpr double DEFAULT_MARGIN_NUMBER_POINTS = 8.0;
constexpr int MARGIN_NUMBER_DIGITS = 4;

/// Shade of the desk around the pages, from the paper color, where the desk has no color of its
/// own (QColor::darker() for light paper, QColor::lighter() for dark paper)
constexpr int DESK_DARKER_FACTOR = 118;
constexpr int DESK_LIGHTER_FACTOR = 160;

/// Shadow of the sheets (the pages and the endless page): offset down and to the right,
/// blurred in a few passes
constexpr double SHEET_SHADOW_OFFSET = 4.0;
constexpr double SHEET_SHADOW_BLUR = 8.0;
constexpr int SHEET_SHADOW_PASSES = 4;

/// The tab guides: dashes and gaps of this length (screen pixels), in a line one pixel wide
constexpr double TAB_GUIDE_DASH = 4.0;
constexpr double TAB_GUIDE_GAP = 3.0;

/// The marks of the annotations: a small triangle, its tip up, just under the line's
/// baseline. Its height as a share of the line's ascent (at the mark size of 100%), its
/// width to its height, the gap under the baseline as a share of the line's descent, and
/// the room between marks on one place as a share of their width.
constexpr double MARK_HEIGHT_SHARE = 0.54;
constexpr double MARK_WIDTH_RATIO = 1.3;
constexpr double MARK_GAP_SHARE = 0.15;
constexpr double MARK_SPACING = 1.2;

/// The marks of the paragraphs Focus dims are dimmed as much
constexpr double DIMMED_MARK_OPACITY = 0.45;

/// The line along the bottom of a fragment shown in a color, in pixels at zoom 100%
constexpr double FRAGMENT_LINE_WIDTH = 2.0;

/// The bars of the fragments linked to the points, on the left margin (points of the view):
/// the gap between the text and the first bar, the width of a bar and the room of each lane
constexpr double POINT_BAR_GAP = 3.0;
constexpr double POINT_BAR_WIDTH = 2.5;
constexpr double POINT_BAR_STEP = 4.5;

/// The area around a mark a click or the mouse finds it in, in pixels of the screen
constexpr double MARK_HIT_SIZE = 14.0;

/// How opaque the background of a repeated word is, and of one chosen in the Repetitions
/// panel: the text stays readable on a light and a dark paper
constexpr float REPETITION_ALPHA = 0.3F;
constexpr float CURRENT_REPETITION_ALPHA = 0.45F;

/// The marks beside the paragraphs (paperclips): their size as a share of the height of the
/// paragraph's first line, at least PARAGRAPH_MARK_MINIMUM pixels of the screen; the gap
/// between a mark and the text as a share of its size; how strong its color is, so that it
/// does not draw the eye away from the text
constexpr double PARAGRAPH_MARK_SHARE = 0.8;
constexpr double PARAGRAPH_MARK_MINIMUM = 10.0;
constexpr double PARAGRAPH_MARK_GAP_SHARE = 0.6;
/// Space between the marks of one paragraph, as a share of their size
constexpr double PARAGRAPH_MARKS_SPACING_SHARE = 0.25;
constexpr double PARAGRAPH_MARK_OPACITY = 0.6;

/// The line a place is on: of the character before it for a place after text (the end of
/// a wrapped line belongs to that line, not to the next one)
QTextLine placeLine(const QTextLayout& layout, int offset, bool afterText) {
    QTextLine line = layout.lineForTextPosition(afterText && offset > 0 ? offset - 1 : offset);
    if (!line.isValid()) {
        line = layout.lineAt(layout.lineCount() - 1);
    }
    return line;
}

}  // anonymous namespace

// =============================================================================
// Constructor / Destructor
// =============================================================================

EditorRenderPipeline::EditorRenderPipeline(QObject* parent)
    : QObject(parent) {
    // Initialize with default context
    m_context.font = QFont("Segoe UI", 11);
}

EditorRenderPipeline::~EditorRenderPipeline() = default;

// =============================================================================
// Text Source (Stage 1)
// =============================================================================

void EditorRenderPipeline::setTextSource(std::unique_ptr<ITextSource> source) {
    m_textSource = std::move(source);
    m_heightDirty = true;
    markAllDirty();
}

// =============================================================================
// Render Context (Stage 2)
// =============================================================================

void EditorRenderPipeline::setContext(const RenderContext& context) {
    const bool fontChanged = (m_context.font != context.font);

    m_context = context;

    // Update text source if the font changed
    if (m_textSource && fontChanged) {
        m_textSource->setFont(m_context.font);
        m_textSource->setTextWidth(m_context.computed.textWidth);
        m_heightDirty = true;
    }

    markAllDirty();
}

void EditorRenderPipeline::setFont(const QFont& font) {
    if (m_context.font != font) {
        m_context.font = font;
        computeTypography();  // the base font size is the typography's reference size
        if (m_textSource) {
            m_textSource->setFont(font);
            m_textSource->setTypography(m_context.computed.typography);
            m_heightDirty = true;
        }
        markAllDirty();
    }
}

void EditorRenderPipeline::setTextColor(const QColor& color) {
    if (m_context.colors.text != color) {
        m_context.colors.text = color;
        markRepaintOnly();  // Color-only change, no layout invalidation needed
    }
}

void EditorRenderPipeline::setBackgroundColor(const QColor& color) {
    if (m_context.colors.background != color) {
        m_context.colors.background = color;
        markRepaintOnly();  // Color-only change, no layout invalidation needed
    }
}

void EditorRenderPipeline::setViewMode(ViewMode mode) {
    if (m_context.viewMode != mode) {
        m_context.viewMode = mode;
        markAllDirty();
    }
}

void EditorRenderPipeline::setScrollY(double y) {
    m_context.scrollY = y;
    updateVisibleRange();
}

void EditorRenderPipeline::setViewportSize(const QSizeF& size) {
    if (m_context.viewportSize == size) {
        return;  // No change
    }
    m_context.viewportSize = size;
    updateVisibleRange();
}

void EditorRenderPipeline::setScreenDpi(double dpi) {
    if (dpi < 1.0) dpi = DEFAULT_DPI;  // Sanity check

    if (std::abs(m_context.screenDpi - dpi) < 0.001) {
        return;  // No change
    }

    // No relayout: the text is sized in points, which Qt converts with this same logical
    // DPI. Only the page geometry depends on it (recomputed by applyInitialConfig()).
    m_context.screenDpi = dpi;
    markAllDirty();
}

// =============================================================================
// Configuration (Phase 14)
// =============================================================================

void EditorRenderPipeline::configure(const RenderContext& context) {
    m_context = context;

    // Perform ALL calculations in order
    computeDpiScaling();
    computeTypography();
    computePageLayout();
    computeMargins();
    computeTextWidth();
    computeViewGeometry();
    applyComputedToSource();

    m_heightDirty = true;
    markAllDirty();
}

void EditorRenderPipeline::computeDpiScaling() {
    // screenDpi is the logical DPI Qt already uses for the font's points, so only zoom
    // scales the text; the DPI converts page sizes (points) and margins (mm) to pixels.
    m_context.computed.mmToPixels = m_context.screenDpi / MM_PER_INCH;
    m_context.computed.totalScale = m_context.zoomFactor;

    // Every view zooms the page as a whole with the painter, so the line breaks stay; at
    // 100% the page has its size on paper
    m_context.computed.viewScale = m_context.computed.totalScale * m_context.paperScale;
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
    auto& computed = m_context.computed;
    computed.marginLeft = computed.pageMargins.left();
    computed.marginTop = computed.pageMargins.top();
    computed.marginRight = computed.pageMargins.right();
    computed.marginBottom = computed.pageMargins.bottom();
}

void EditorRenderPipeline::computePageLayout() {
    auto& computed = m_context.computed;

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
    const double width = m_context.computed.pageWidthPixels
                       - m_context.computed.marginLeft
                       - m_context.computed.marginRight;
    // A page whose margins take nearly all of it must not wrap the text a few glyphs per
    // line
    m_context.computed.textWidth = std::max(MIN_TEXT_WIDTH, width);
}

void EditorRenderPipeline::computeViewGeometry() {
    auto& computed = m_context.computed;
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
    computed.contentWidth = pageWidth + (computed.deskLeft + gap) * scale;
    const double maxX = std::max(0.0, computed.contentWidth - pagesViewWidth);
    m_context.scrollX = std::clamp(m_context.scrollX, 0.0, maxX);
    computed.pageCenterOffset =
        maxX > 0.0 ? computed.deskLeft * scale - m_context.scrollX
                   : std::max((pagesViewWidth - pageWidth) / 2.0, computed.deskLeft * scale);
    computed.originX = computed.pageCenterOffset + computed.marginLeft * scale;
    // A bar over the view's top edge (find/replace) takes the top of the view: the pages
    // start below it, and the scroll range has room for it, so that no line is hidden under
    // the bar at the start of the text
    const double topBar = m_context.topBarHeight;
    computed.originY = topBar + (gap + computed.marginTop) * scale;
    computed.scrollPaddingTop = topBar / scale + gap + computed.marginTop;
    computed.scrollPaddingBottom = gap + computed.marginBottom + typewriterBottom / scale;

    // The viewport manager works in document units: it needs the scale and where the
    // scroll position is shown to tell the visible paragraphs and the scroll range
    if (m_viewportManager) {
        m_viewportManager->setViewGeometry(scale, computed.originY);
        m_viewportManager->setTopScrollPadding(computed.scrollPaddingTop);
        m_viewportManager->setBottomScrollPadding(computed.scrollPaddingBottom);
    }
}

void EditorRenderPipeline::applyComputedToSource() {
    if (!m_textSource) return;

    m_textSource->setFont(m_context.font);
    m_textSource->setTextWidth(m_context.computed.textWidth);
    m_textSource->setTypography(m_context.computed.typography);
    applyPageFlowToSource();
}

// =============================================================================
// Targeted Apply Methods (Phase 15)
// =============================================================================

void EditorRenderPipeline::applyFontToSource() {
    if (!m_textSource) return;
    m_textSource->setFont(m_context.font);
}

void EditorRenderPipeline::applyWidthToSource() {
    if (!m_textSource) return;
    m_textSource->setTextWidth(m_context.computed.textWidth);
}

void EditorRenderPipeline::applyTypographyToSource() {
    if (!m_textSource) return;
    m_textSource->setTypography(m_context.computed.typography);
}

void EditorRenderPipeline::applyPageFlowToSource() {
    if (!m_textSource) return;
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
// Granular Configuration (Phase 15)
// =============================================================================

void EditorRenderPipeline::setConfigDpi(double dpi) {
    if (std::abs(m_context.screenDpi - dpi) < 0.01) return;  // No change

    m_context.screenDpi = dpi;
    computeDpiScaling();
    computeTypography();  // the millimetres of the tab guides
    computePageLayout();
    computeMargins();
    computeTextWidth();
    applyWidthToSource();
    applyTypographyToSource();
    applyPageFlowToSource();
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigFont(const QFont& font) {
    if (m_context.font == font) return;  // No change

    m_context.font = font;
    computeTypography();  // the base font size is the typography's reference size
    applyFontToSource();
    applyTypographyToSource();
    m_heightDirty = true;
    markAllDirty();
}

void EditorRenderPipeline::setConfigZoom(double factor) {
    factor = std::clamp(factor, MIN_ZOOM_FACTOR, MAX_ZOOM_FACTOR);
    if (std::abs(m_context.zoomFactor - factor) < 0.001) return;  // No change

    m_context.zoomFactor = factor;

    // Only the painter scale changes: the text keeps its font, width and line breaks (a
    // text field's text takes the field's width again)
    computeDpiScaling();  // Recalculates totalScale, viewScale
    if (m_context.pageMode.fillsView) {
        recomputePage();
        return;
    }
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigPaperScale(double scale) {
    scale = scale > 0.0 ? scale : 1.0;
    if (std::abs(m_context.paperScale - scale) < 1e-6) return;  // No change

    m_context.paperScale = scale;
    computeDpiScaling();  // The page view's scale
    if (m_context.pageMode.fillsView) {
        recomputePage();
        return;
    }
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigTypography(const LayoutTypography& typography) {
    if (m_context.typography == typography) return;  // No change

    m_context.typography = typography;
    computeTypography();
    applyTypographyToSource();
    m_heightDirty = true;
    markAllDirty();
}

void EditorRenderPipeline::setConfigViewportSize(const QSizeF& size) {
    if (m_context.viewportSize == size) return;  // No change

    m_context.viewportSize = size;

    // The text keeps the page's width in every view: only the page's place in the view
    // changes. A text field's text takes the field's new size.
    if (m_context.pageMode.fillsView) {
        recomputePage();
    } else {
        computeViewGeometry();
    }

    updateVisibleRange();
    markAllDirty();
}

void EditorRenderPipeline::setConfigPageLayout(const QSizeF& pageSize, const QMarginsF& marginsMm,
                                               double pageGap, bool mirrorMargins) {
    PageModeConfig& page = m_context.pageMode;
    if (page.pageSize == pageSize && page.marginsMm == marginsMm &&
        std::abs(page.pageSpacing - pageGap) < 0.01 && page.mirrorMargins == mirrorMargins) return;

    page.pageSize = pageSize;
    page.marginsMm = marginsMm;
    page.pageSpacing = pageGap;
    page.mirrorMargins = mirrorMargins;  // the text of every page is as wide: no relayout
    recomputePage();
}

void EditorRenderPipeline::setConfigFillsView(bool fills) {
    if (m_context.pageMode.fillsView == fills) { return;
}

    m_context.pageMode.fillsView = fills;
    recomputePage();
}

void EditorRenderPipeline::recomputePage() {
    computePageLayout();
    computeMargins();
    computeTextWidth();
    applyWidthToSource();
    applyPageFlowToSource();
    computeViewGeometry();

    m_heightDirty = true;
    markAllDirty();
}

void EditorRenderPipeline::setConfigShowPageNumbers(bool show) {
    if (m_context.pageMode.showPageNumbers == show) return;

    m_context.pageMode.showPageNumbers = show;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigFirstPageNumber(int number) {
    if (m_context.pageMode.firstPageNumber == number) {
        return;
    }

    m_context.pageMode.firstPageNumber = number;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigTypewriter(bool enabled, double focusPosition) {
    TypewriterConfig& typewriter = m_context.typewriter;
    if (typewriter.enabled == enabled &&
        std::abs(typewriter.focusPosition - focusPosition) < 0.0001) return;

    typewriter.enabled = enabled;
    typewriter.focusPosition = focusPosition;
    computeViewGeometry();
    updateVisibleRange();
    markAllDirty();
}

void EditorRenderPipeline::setConfigFocus(bool enabled) {
    if (m_context.focus == enabled) return;

    m_context.focus = enabled;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigFormattingMarks(bool show) {
    if (m_context.showFormattingMarks == show) return;

    m_context.showFormattingMarks = show;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigMarginNumbers(const MarginNumbers& numbers) {
    if (m_context.marginNumbers == numbers) return;

    m_context.marginNumbers = numbers;
    // The desk beside the page may need room for them, or no more
    computeViewGeometry();
    markRepaintOnly();
}

bool EditorRenderPipeline::marginNumbersOutdated() const {
    const MarginNumbering numbering = m_context.marginNumbers.numbering;
    if (numbering == MarginNumbering::None || !m_textSource ||
        m_paintedMarginFirst >= m_textSource->paragraphCount()) {
        return false;
    }
    // Only the lines are estimated: the paragraphs with text are known without the layout
    const MarginCounts counts = m_textSource->marginCountsBefore(m_paintedMarginFirst);
    return numbering == MarginNumbering::Lines ? counts.lines != m_paintedMarginBase.lines
                                               : counts.paragraphs != m_paintedMarginBase.paragraphs;
}

void EditorRenderPipeline::setConfigAnnotationMarkScale(double scale) {
    if (m_context.annotationMarkScale == scale) return;

    m_context.annotationMarkScale = scale;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigTextFrameBorder(bool show, const QColor& color, int width) {
    if (m_context.showTextFrameBorder == show && m_context.textFrameBorderColor == color &&
        m_context.textFrameBorderWidth == width) return;

    m_context.showTextFrameBorder = show;
    m_context.textFrameBorderColor = color;
    m_context.textFrameBorderWidth = width;
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigScrollX(double x) {
    const double oldScrollX = m_context.scrollX;
    m_context.scrollX = x;
    computeViewGeometry();  // clamps the offset
    if (std::abs(m_context.scrollX - oldScrollX) > 0.001) {
        markAllDirty();
    }
}

void EditorRenderPipeline::setConfigScrollBarWidth(double width) {
    if (std::abs(m_context.scrollBarWidth - width) < 0.01) return;

    m_context.scrollBarWidth = width;
    if (m_context.pageMode.fillsView) {
        recomputePage();
        return;
    }
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigTopBarHeight(double height) {
    height = std::max(0.0, height);
    if (std::abs(m_context.topBarHeight - height) < 0.01) return;

    m_context.topBarHeight = height;
    if (m_context.pageMode.fillsView) {
        recomputePage();
        return;
    }
    computeViewGeometry();
    markAllDirty();
}

void EditorRenderPipeline::setConfigColors(const RenderColors& colors) {
    m_context.colors = colors;
    // No layout recalculation needed - just repaint
    markRepaintOnly();
}

void EditorRenderPipeline::setConfigViewMode(ViewMode mode) {
    if (m_context.viewMode == mode) return;

    m_context.viewMode = mode;

    // Every view has the page's width, margins and zoom, so the line breaks stay: only
    // the page view places the lines on pages
    applyPageFlowToSource();
    computeViewGeometry();

    m_heightDirty = true;
    markAllDirty();
}

void EditorRenderPipeline::applyInitialConfig() {
    computeDpiScaling();
    computeTypography();
    computePageLayout();
    computeMargins();
    computeTextWidth();
    computeViewGeometry();
    applyComputedToSource();

    m_heightDirty = true;
    markAllDirty();
}

// Lightweight updates
void EditorRenderPipeline::updateCursor(const CursorPosition& pos, bool visible, bool blinkState) {
    m_cursorPosition = pos;
    m_context.cursor.visible = visible;
    m_context.cursor.blinkState = blinkState;
}

void EditorRenderPipeline::updateSelection(const SelectionRange& selection) {
    m_selection = selection;
}

void EditorRenderPipeline::updateScroll(double scrollY) {
    m_context.scrollY = scrollY;
}

// =============================================================================
// Cursor & Selection
// =============================================================================

void EditorRenderPipeline::setCursorPosition(const CursorPosition& position) {
    if (m_cursorPosition != position) {
        // Track old paragraph for Focus
        int oldParagraph = m_cursorPosition.paragraph;

        // Mark old cursor position dirty
        markDirty(cursorPaintRect().toAlignedRect());

        m_cursorPosition = position;

        // Mark new cursor position dirty
        markDirty(cursorPaintRect().toAlignedRect());

        // Focus: the paragraph left becomes dimmed, the one entered bright
        if (m_context.focus && oldParagraph != position.paragraph) {
            markParagraphDirty(static_cast<size_t>(oldParagraph));
            markParagraphDirty(static_cast<size_t>(position.paragraph));
        }
    }
}

void EditorRenderPipeline::setCursorVisible(bool visible) {
    if (m_context.cursor.visible != visible) {
        m_context.cursor.visible = visible;
        markDirty(cursorPaintRect().toAlignedRect());
    }
}

void EditorRenderPipeline::setCursorBlinkState(bool on) {
    if (m_context.cursor.blinkState != on) {
        m_context.cursor.blinkState = on;
        markDirty(cursorPaintRect().toAlignedRect());
    }
}

void EditorRenderPipeline::setCursorStyle(CursorStyle style) {
    if (m_cursorStyle != style) {
        markDirty(cursorPaintRect().toAlignedRect());
        m_cursorStyle = style;
        markDirty(cursorPaintRect().toAlignedRect());
    }
}

void EditorRenderPipeline::setCursorWidth(double width) {
    width = std::max(1.0, width);
    if (m_context.cursor.width != width) {
        markDirty(cursorPaintRect().toAlignedRect());
        m_context.cursor.width = width;
        markDirty(cursorPaintRect().toAlignedRect());
    }
}

void EditorRenderPipeline::setSelection(const SelectionRange& selection) {
    if (m_selection.start != selection.start || m_selection.end != selection.end) {
        // Mark old selection dirty
        SelectionRange oldSel = m_selection.normalized();
        for (int i = oldSel.start.paragraph; i <= oldSel.end.paragraph; ++i) {
            markParagraphDirty(static_cast<size_t>(i));
        }

        m_selection = selection;

        // Mark new selection dirty
        SelectionRange newSel = m_selection.normalized();
        for (int i = newSel.start.paragraph; i <= newSel.end.paragraph; ++i) {
            markParagraphDirty(static_cast<size_t>(i));
        }
    }
}

bool EditorRenderPipeline::hasSelection() const {
    return m_selection.start != m_selection.end;
}

void EditorRenderPipeline::clearSelection() {
    setSelection(SelectionRange{});
}

void EditorRenderPipeline::setDropCaret(const std::optional<CursorPosition>& position) {
    if (m_dropCaret == position) {
        return;
    }
    // Repaint the old and the new caret line
    if (m_dropCaret) {
        markDirty(caretRect(*m_dropCaret).toAlignedRect());
    }
    m_dropCaret = position;
    if (m_dropCaret) {
        markDirty(caretRect(*m_dropCaret).toAlignedRect());
    }
}

QRectF EditorRenderPipeline::cursorRect() const {
    return caretRect(m_cursorPosition);
}

QRectF EditorRenderPipeline::caretRect(const CursorPosition& position) const {
    if (!m_textSource) {
        return QRectF();
    }

    int paraIndex = position.paragraph;
    if (paraIndex < 0 || static_cast<size_t>(paraIndex) >= m_textSource->paragraphCount()) {
        return QRectF();
    }

    const double scale = m_context.computed.viewScale;
    QTextLayout* layout = m_textSource->layout(static_cast<size_t>(paraIndex));
    if (!layout || layout->lineCount() == 0) {
        // Fallback: return default cursor rect
        const double docY = m_textSource->paragraphY(static_cast<size_t>(paraIndex));
        QFontMetricsF fm(m_context.font);
        return QRectF(documentToWidget(QPointF(0.0, docY)),
                      QSizeF(m_context.cursor.width, fm.height() * scale));
    }

    // Find line containing cursor - O(log n) using Qt's binary search
    int offset = position.offset;
    QTextLine line = layout->lineForTextPosition(offset);
    if (!line.isValid()) {
        line = layout->lineAt(layout->lineCount() - 1);
    }

    // Calculate cursor X position
    qreal cursorX = line.cursorToX(offset);

    // The cursor is as wide at every zoom, like the caret of a word processor
    const double docY = m_textSource->paragraphY(static_cast<size_t>(paraIndex)) + line.y();
    return QRectF(documentToWidget(QPointF(cursorX, docY)),
                  QSizeF(m_context.cursor.width, line.height() * scale));
}

QRectF EditorRenderPipeline::placeRect(const CursorPosition& position, bool afterText) const {
    if (!m_textSource || position.paragraph < 0 ||
        static_cast<size_t>(position.paragraph) >= m_textSource->paragraphCount()) {
        return QRectF();
    }
    const auto paragraph = static_cast<size_t>(position.paragraph);
    QTextLayout* layout = m_textSource->layout(paragraph);
    if (!layout || layout->lineCount() == 0) {
        return caretRect(position);
    }
    const QTextLine line = placeLine(*layout, position.offset, afterText);
    const double docY = m_textSource->paragraphY(paragraph) + line.y();
    return QRectF(documentToWidget(QPointF(line.cursorToX(position.offset), docY)),
                  QSizeF(m_context.cursor.width, line.height() * m_context.computed.viewScale));
}

QString EditorRenderPipeline::annotationMarkAt(const QPointF& point) const {
    const std::optional<AnnotationMarkShape> shape = annotationMarkShapeAt(point);
    return shape ? shape->mark.id : QString();
}

std::optional<AnnotationMark> EditorRenderPipeline::annotationMarkDetailsAt(
    const QPointF& point) const {
    const std::optional<AnnotationMarkShape> shape = annotationMarkShapeAt(point);
    if (!shape) return std::nullopt;
    return shape->mark;
}

std::vector<EditorRenderPipeline::AnnotationMarkShape> EditorRenderPipeline::annotationMarkShapes(
    size_t paragraph) const {
    std::vector<AnnotationMarkShape> shapes;
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) return shapes;
    const std::vector<AnnotationMark> marks = m_textSource->paragraphAnnotationMarks(paragraph);
    if (marks.empty()) return shapes;
    QTextLayout* layout = m_textSource->layout(paragraph);
    if (!layout || layout->lineCount() == 0) return shapes;

    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paragraph);
    const double widgetY = paragraphWidgetY(paragraph);

    int samePlace = 0;  // marks before this one on the same place: they stand side by side
    for (size_t i = 0; i < marks.size(); ++i) {
        const AnnotationMark& mark = marks[i];
        samePlace = i > 0 && marks[i - 1].offset == mark.offset ? samePlace + 1 : 0;

        // A place after text (a fragment's end) is on the line of the character before it
        const QTextLine line = placeLine(*layout, mark.offset, mark.offset > 0);
        const double height = line.ascent() * MARK_HEIGHT_SHARE * m_context.annotationMarkScale;
        const double width = height * MARK_WIDTH_RATIO;
        const double x = line.cursorToX(mark.offset) + samePlace * width * MARK_SPACING;
        const double top = line.y() + line.ascent() + line.descent() * MARK_GAP_SHARE;
        // On the page of its line
        const double originX = documentToWidget(QPointF(0.0, paragraphY + line.y())).x();
        const auto toWidget = [scale, originX, widgetY](double atX, double atY) {
            return QPointF(originX + atX * scale, widgetY + atY * scale);
        };

        AnnotationMarkShape shape;
        shape.mark = mark;
        shape.triangle << toWidget(x, top) << toWidget(x + width / 2.0, top + height)
                       << toWidget(x - width / 2.0, top + height);
        const QRectF bounds = shape.triangle.boundingRect();
        const double growX = std::max(0.0, (MARK_HIT_SIZE - bounds.width()) / 2.0);
        const double growY = std::max(0.0, (MARK_HIT_SIZE - bounds.height()) / 2.0);
        shape.hitArea = bounds.adjusted(-growX, -growY, growX, growY);
        shapes.push_back(std::move(shape));
    }
    return shapes;
}

std::optional<EditorRenderPipeline::AnnotationMarkShape> EditorRenderPipeline::annotationMarkShapeAt(
    const QPointF& point) const {
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    if (count == 0) return std::nullopt;
    const size_t last = std::min(m_context.computed.lastVisibleParagraph, count - 1);
    for (size_t paragraph = m_context.computed.firstVisibleParagraph; paragraph <= last;
         ++paragraph) {
        // The mark drawn last (on top) first
        const std::vector<AnnotationMarkShape> shapes = annotationMarkShapes(paragraph);
        for (auto it = shapes.rbegin(); it != shapes.rend(); ++it) {
            if (it->hitArea.contains(point)) {
                return *it;
            }
        }
    }
    return std::nullopt;
}

void EditorRenderPipeline::renderAnnotationMarks(QPainter* painter, const QRect& clipRect) {
    if (!m_textSource) return;

    const RenderColors& colors = m_context.colors;
    const auto colorOf = [&colors](AnnotationKind kind) {
        QColor color;
        switch (kind) {
            case AnnotationKind::Comment: color = colors.annotationComment; break;
            case AnnotationKind::Todo: color = colors.annotationTodo; break;
            case AnnotationKind::Note: color = colors.annotationNote; break;
        }
        return color.isValid() ? color : colors.text;
    };

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const size_t count = m_textSource->paragraphCount();
    const double scale = m_context.computed.viewScale;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    for (size_t paragraph = first; paragraph <= last && paragraph < count; ++paragraph) {
        const QRectF paragraphRect(0.0, paragraphWidgetY(paragraph), m_context.viewportSize.width(),
                                   m_textSource->paragraphHeight(paragraph) * scale);
        if (!paragraphRect.intersects(clipRect)) continue;
        const bool dimmed =
            m_context.focus && static_cast<int>(paragraph) != m_cursorPosition.paragraph;
        painter->setOpacity(dimmed ? DIMMED_MARK_OPACITY : 1.0);
        for (const AnnotationMarkShape& shape : annotationMarkShapes(paragraph)) {
            painter->setBrush(colorOf(shape.mark.kind));
            painter->drawPolygon(shape.triangle);
        }
    }
    painter->restore();
}

void EditorRenderPipeline::setParagraphMarks(std::vector<ParagraphMark> marks,
                                             const QMap<ParagraphMarkKind, QIcon>& icons,
                                             const QHash<QString, QIcon>& cardIcons) {
    m_paragraphMarks = std::move(marks);
    m_paragraphMarkIcons = icons;
    m_paragraphCardIcons = cardIcons;
    // A mark goes left of those of its paragraph before it
    m_paragraphMarkSlots.assign(m_paragraphMarks.size(), 0);
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        m_paragraphMarkSlots[i] = static_cast<size_t>(
            std::count_if(m_paragraphMarks.cbegin(),
                          m_paragraphMarks.cbegin() + static_cast<std::ptrdiff_t>(i),
                          [&mark = m_paragraphMarks[i]](const ParagraphMark& before) {
                              return before.paragraph == mark.paragraph;
                          }));
    }
    markRepaintOnly();
}

std::optional<ParagraphMark> EditorRenderPipeline::paragraphMarkAt(const QPointF& point) const {
    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        const ParagraphMark& mark = m_paragraphMarks[i];
        const auto paragraph = static_cast<size_t>(std::max(mark.paragraph, 0));
        if (paragraph < first || paragraph > last) continue;
        const QRectF rect = paragraphMarkRect(paragraph, m_paragraphMarkSlots[i]);
        const double growX = std::max(0.0, (MARK_HIT_SIZE - rect.width()) / 2.0);
        const double growY = std::max(0.0, (MARK_HIT_SIZE - rect.height()) / 2.0);
        if (!rect.isEmpty() && rect.adjusted(-growX, -growY, growX, growY).contains(point)) {
            return mark;
        }
    }
    return std::nullopt;
}

QRectF EditorRenderPipeline::paragraphMarkRect(size_t paragraph, size_t slot) const {
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) return {};
    QTextLayout* layout = m_textSource->layout(paragraph);
    if (!layout || layout->lineCount() == 0) return {};

    // In the left margin of the line's page (mirror margins: its margin), beside the middle
    // of the paragraph's first line
    const QTextLine line = layout->lineAt(0);
    const double scale = m_context.computed.viewScale;
    const double size =
        std::max(PARAGRAPH_MARK_MINIMUM, line.height() * scale * PARAGRAPH_MARK_SHARE);
    const double lineY = m_textSource->paragraphY(paragraph) + line.y();
    const double textLeft = documentToWidget(QPointF(0.0, lineY)).x();
    // The numbers on the margin are next to the text: the mark goes left of their column, so
    // that a large first line (a heading) does not cover them
    const double besides = m_context.marginNumbers.numbering == MarginNumbering::None
                               ? textLeft
                               : marginNumbersLeft(lineY);
    const double x = besides - size * (1.0 + PARAGRAPH_MARK_GAP_SHARE) -
                     static_cast<double>(slot) * size * (1.0 + PARAGRAPH_MARKS_SPACING_SHARE);
    const double middle = paragraphWidgetY(paragraph) + (line.y() + line.height() / 2.0) * scale;
    return QRectF(x, middle - size / 2.0, size, size);
}

void EditorRenderPipeline::renderParagraphMarks(QPainter* painter, const QRect& clipRect) {
    if (!m_textSource || m_paragraphMarks.empty()) {
        return;
    }

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
    painter->save();
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        const ParagraphMark& mark = m_paragraphMarks[i];
        const auto paragraph = static_cast<size_t>(std::max(mark.paragraph, 0));
        if (paragraph < first || paragraph > last) continue;
        const QRectF rect = paragraphMarkRect(paragraph, m_paragraphMarkSlots[i]);
        if (!rect.isEmpty() && rect.intersects(clipRect)) {
            drawParagraphMark(*painter, mark, rect, ratio);
        }
    }
    painter->restore();
}

void EditorRenderPipeline::drawParagraphMark(QPainter& painter, const ParagraphMark& mark,
                                             const QRectF& rect, qreal ratio) const {
    // The sign of its cards, else the icon of its kind (the paperclip, the scissors)
    const QIcon icon = mark.kind == ParagraphMarkKind::Materials && !mark.icon.isEmpty()
                           ? m_paragraphCardIcons.value(mark.icon)
                           : m_paragraphMarkIcons.value(mark.kind);
    if (icon.isNull()) {
        return;
    }
    // The icon in the color of the text, whatever the colors of the program's icons: it is
    // read on the paper
    QPixmap pixmap = icon.pixmap(rect.size().toSize(), ratio);
    {
        QPainter tint(&pixmap);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(QRectF(QPointF(0.0, 0.0), pixmap.deviceIndependentSize()),
                      m_context.colors.text);
    }
    const bool dimmed = m_context.focus && mark.paragraph != m_cursorPosition.paragraph;
    painter.setOpacity(PARAGRAPH_MARK_OPACITY * (dimmed ? DIMMED_MARK_OPACITY : 1.0));
    painter.drawPixmap(rect, pixmap, QRectF(pixmap.rect()));
}

// =============================================================================
// Integration
// =============================================================================

void EditorRenderPipeline::setViewportManager(ViewportManager* viewport) {
    m_viewportManager = viewport;
}

void EditorRenderPipeline::setSearchEngine(SearchEngine* engine) {
    m_searchEngine = engine;
}

void EditorRenderPipeline::setSpokenWord(int paragraph, int offset, int length) {
    std::optional<ParagraphHighlight> word;
    if (paragraph >= 0 && length > 0) {
        word = ParagraphHighlight{static_cast<size_t>(paragraph),
                                  TextHighlight{offset, length, HighlightKind::SpokenWord}};
    }
    if (m_spokenWord == word) {
        return;
    }
    // Repaint the old and the new word's paragraph
    if (m_spokenWord) {
        markParagraphDirty(m_spokenWord->first);
    }
    m_spokenWord = word;
    if (m_spokenWord) {
        markParagraphDirty(m_spokenWord->first);
    }
}

void EditorRenderPipeline::setRepetitionMarks(const std::vector<RepetitionMark>& marks,
                                              RepetitionMarkStyle style) {
    std::vector<ParagraphHighlight> repetitions;
    repetitions.reserve(marks.size());
    for (const RepetitionMark& mark : marks) {
        if (mark.paragraph >= 0 && mark.length > 0) {
            repetitions.emplace_back(
                static_cast<size_t>(mark.paragraph),
                TextHighlight{mark.start, mark.length,
                              mark.current ? HighlightKind::CurrentRepetition
                                           : HighlightKind::Repetition});
        }
    }
    // By paragraph: the ones in view are found by binary search
    std::stable_sort(repetitions.begin(), repetitions.end(),
                     [](const ParagraphHighlight& a, const ParagraphHighlight& b) {
                         return a.first < b.first;
                     });
    if (repetitions == m_repetitions && style == m_repetitionStyle) {
        return;
    }
    m_repetitions = std::move(repetitions);
    m_repetitionStyle = style;
    markRepaintOnly();
}

void EditorRenderPipeline::setParagraphDecorator(ParagraphDecorator decorator) {
    m_paragraphDecorator = std::move(decorator);
    markAllDirty();
}

void EditorRenderPipeline::setPageDecorator(PageDecorator decorator) {
    m_pageDecorator = std::move(decorator);
    markRepaintOnly();
}

void EditorRenderPipeline::setFragmentHighlight(
    const std::optional<FragmentHighlight>& highlight) {
    if (m_fragmentHighlight == highlight) {
        return;
    }
    m_fragmentHighlight = highlight;
    markAllDirty();
}

void EditorRenderPipeline::setPointMarks(std::vector<PointMark> marks) {
    if (m_pointMarks == marks) {
        return;
    }
    m_pointMarks = std::move(marks);
    markRepaintOnly();
}

// =============================================================================
// Main Render Entry Point (Stage 3+4)
// =============================================================================

void EditorRenderPipeline::ensureVisibleLaidOut() {
    // Blocks waiting for layout have estimated heights; laying them out changes the
    // heights, and the viewport keeps the text at its top in place by moving the scroll
    // position. Repeat until the range shown is laid out.
    updateVisibleRange();
    if (!m_textSource) {
        return;
    }
    size_t first = 0;
    size_t last = 0;
    do {
        first = m_context.computed.firstVisibleParagraph;
        last = m_context.computed.lastVisibleParagraph;
        m_textSource->ensureLayouted(firstParagraphToLayOut(first), last);
        updateVisibleRange();
    } while (first != m_context.computed.firstVisibleParagraph ||
             last != m_context.computed.lastVisibleParagraph);
}

size_t EditorRenderPipeline::firstParagraphToLayOut(size_t first) const {
    // The lines numbered from 1 on every page: the lines of the first page in view are
    // counted from its top, which may be above the view
    const MarginNumbers& numbers = m_context.marginNumbers;
    if (numbers.numbering != MarginNumbering::Lines || !numbers.restartEachPage ||
        m_context.viewMode != ViewMode::Page || first >= m_textSource->paragraphCount()) {
        return first;
    }
    const int page = pageAtDocumentY(m_textSource->paragraphY(first));
    return std::min(first, m_textSource->paragraphAtY(pageTextTop(page)));
}

void EditorRenderPipeline::render(QPainter* painter, const QRect& clipRect) {
    if (!painter) return;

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
        // A text field is all paper (renderBackground()): no sheet on a desk
        if (!m_context.pageMode.fillsView) {
            renderEndlessPage(painter, clipRect);
        }
        renderTextFrameBorder(painter, clipRect);
        // The text area of the endless page, as its frame (renderTextFrameBorder())
        const auto& computed = m_context.computed;
        const double textHeight = m_textSource ? m_textSource->totalHeight() : 0.0;
        renderTabGuides(painter,
                        QRectF(documentToWidget(QPointF(0.0, 0.0)),
                               QSizeF(computed.textWidth * computed.viewScale,
                                      std::max(textHeight, computed.textAreaHeight) *
                                          computed.viewScale)),
                        clipRect);
    }
    renderText(painter, clipRect);

    painter->restore();

    // Clear dirty region after paint
    clearDirtyRegion();
}

// =============================================================================
// Dirty Region Tracking
// =============================================================================

void EditorRenderPipeline::markAllDirty() {
    int w = static_cast<int>(m_context.viewportSize.width());
    int h = static_cast<int>(m_context.viewportSize.height());
    if (w > 0 && h > 0) {
        m_dirtyRegion = QRegion(0, 0, w, h);
        emit repaintRequested(m_dirtyRegion);
    }
}

void EditorRenderPipeline::markRepaintOnly() {
    // Lightweight repaint request for color-only changes.
    // Does NOT imply layout invalidation.
    // Callers use this instead of markAllDirty() when only visual
    // appearance changed (colors, highlights) without affecting geometry.
    int w = static_cast<int>(m_context.viewportSize.width());
    int h = static_cast<int>(m_context.viewportSize.height());
    if (w > 0 && h > 0) {
        m_dirtyRegion = QRegion(0, 0, w, h);
        emit repaintRequested(m_dirtyRegion);
    }
}

void EditorRenderPipeline::markDirty(const QRect& region) {
    if (!region.isEmpty()) {
        m_dirtyRegion = m_dirtyRegion.united(region);
        emit repaintRequested(QRegion(region));
    }
}

void EditorRenderPipeline::markParagraphDirty(size_t paragraphIndex) {
    if (!m_textSource) return;

    double widgetY = paragraphWidgetY(paragraphIndex);
    double height = m_textSource->paragraphHeight(paragraphIndex) * m_context.computed.viewScale;

    QRect rect(0, static_cast<int>(widgetY),
               static_cast<int>(m_context.viewportSize.width()),
               static_cast<int>(height + 1));

    markDirty(rect);
}

void EditorRenderPipeline::clearDirtyRegion() {
    m_dirtyRegion = QRegion();
}

// =============================================================================
// Internal Render Methods
// =============================================================================

void EditorRenderPipeline::renderBackground(QPainter* painter, const QRect& clipRect) {
    // A text field outside the page view: the paper, up to the edges of the view
    if (m_context.pageMode.fillsView && m_context.viewMode != ViewMode::Page) {
        painter->fillRect(clipRect, m_context.colors.background);
        return;
    }
    // The desk around the page: the theme's color, otherwise a shade of the paper, darker for
    // light paper and lighter for dark paper, so the sheets stand out in both color modes
    if (m_context.colors.desk.isValid()) {
        painter->fillRect(clipRect, m_context.colors.desk);
        return;
    }
    const QColor& paper = m_context.colors.background;
    painter->fillRect(clipRect, paper.lightness() > 127 ? paper.darker(DESK_DARKER_FACTOR)
                                                        : paper.lighter(DESK_LIGHTER_FACTOR));
}

void EditorRenderPipeline::renderTextFrameBorder(QPainter* painter, const QRect& clipRect) {
    if (!m_context.showTextFrameBorder) return;

    // The text area of the endless page: as tall as the text, and at least as a page's
    // text area, as the sheet around it (renderEndlessPage())
    const auto& computed = m_context.computed;
    const double textHeight = m_textSource ? m_textSource->totalHeight() : 0.0;
    const double scale = computed.viewScale;
    const QRectF frame(documentToWidget(QPointF(0.0, 0.0)),
                       QSizeF(computed.textWidth * scale,
                              std::max(textHeight, computed.textAreaHeight) * scale));

    // A chapter's frame is far taller than the view: its sides are cut to the clip rect,
    // so the coordinates stay small, and its top and bottom are drawn only where they are
    const double room = m_context.textFrameBorderWidth + 1.0;
    const double top = std::max(frame.top(), clipRect.top() - room);
    const double bottom = std::min(frame.bottom(), clipRect.bottom() + 1.0 + room);
    if (top > bottom) return;

    painter->save();
    painter->setPen(QPen(m_context.textFrameBorderColor, m_context.textFrameBorderWidth));
    painter->drawLine(QPointF(frame.left(), top), QPointF(frame.left(), bottom));
    painter->drawLine(QPointF(frame.right(), top), QPointF(frame.right(), bottom));
    if (top == frame.top()) {
        painter->drawLine(frame.topLeft(), frame.topRight());
    }
    if (bottom == frame.bottom()) {
        painter->drawLine(frame.bottomLeft(), frame.bottomRight());
    }
    painter->restore();
}

void EditorRenderPipeline::renderTabGuides(QPainter* painter, const QRectF& textArea,
                                           const QRect& clipRect) const {
    if (!m_textSource || !m_context.colors.tabGuide.isValid()) {
        return;
    }
    const std::vector<qreal> positions = m_textSource->tabGuidePositions();
    if (positions.empty()) {
        return;
    }

    // A chapter's text area is far taller than the view: the lines are cut to the clip rect,
    // their dashes counted from the top of the text area, so a part drawn again matches
    const double top = std::max(textArea.top(), clipRect.top() - 1.0);
    const double bottom = std::min(textArea.bottom(), clipRect.bottom() + 2.0);
    if (top >= bottom) {
        return;
    }

    QPen pen(m_context.colors.tabGuide);
    pen.setCosmetic(true);
    pen.setWidthF(1.0);
    pen.setDashPattern({TAB_GUIDE_DASH, TAB_GUIDE_GAP});
    pen.setDashOffset(std::fmod(top - textArea.top(), TAB_GUIDE_DASH + TAB_GUIDE_GAP));
    painter->save();
    painter->setPen(pen);
    const double scale = m_context.computed.viewScale;
    for (const qreal position : positions) {
        if (position <= 0.0 || position >= m_context.computed.textWidth) {
            continue;  // beyond the right edge of the text: no line of it reaches it
        }
        const double x = textArea.left() + (position * scale);
        painter->drawLine(QPointF(x, top), QPointF(x, bottom));
    }
    painter->restore();
}

void EditorRenderPipeline::renderParagraphs(QPainter* painter, const QRect& clipRect) {
    if (!m_textSource) return;

    size_t first = m_context.computed.firstVisibleParagraph;
    size_t last = m_context.computed.lastVisibleParagraph;
    size_t count = m_textSource->paragraphCount();

    const double scale = m_context.computed.viewScale;
    for (size_t i = first; i <= last && i < count; ++i) {
        double widgetY = paragraphWidgetY(i);
        double height = m_textSource->paragraphHeight(i) * scale;

        // Check if paragraph intersects clip rect. The lines of an image the text flows
        // around lie in its own box, which takes no room in the flow (on the next page when
        // it does not fit in the rest of its own): the paragraph reaches as far as they do.
        double top = widgetY;
        if (const QTextLayout* layout = m_textSource->layout(i);
            layout != nullptr && layout->lineCount() > 0) {
            const QTextLine lastLine = layout->lineAt(layout->lineCount() - 1);
            top += std::min(0.0, layout->lineAt(0).y() * scale);
            height = std::max(widgetY + height, widgetY + lastLine.rect().bottom() * scale) - top;
        }
        QRectF paraRect(0, top, m_context.viewportSize.width(), height);
        if (paraRect.intersects(clipRect)) {
            // Finding the marks shapes the paragraph's glyphs, which drawing it then uses (a
            // paragraph laid out on demand keeps no glyphs once drawn)
            const std::vector<FormattingMark> marks = m_context.showFormattingMarks
                ? m_textSource->paragraphFormattingMarks(i)
                : std::vector<FormattingMark>{};
            renderParagraph(painter, i, widgetY);
            renderFormattingMarks(painter, i, marks, widgetY);
            renderParagraphDecoration(painter, i, widgetY);
        }
    }
}

void EditorRenderPipeline::renderTables(QPainter* painter, const std::vector<TableGrid>& tables,
                                        const std::optional<TableCellSelection>& selected) {
    for (const TableGrid& grid : tables) {
        const auto rows = static_cast<int>(grid.rowTops.size());
        if (grid.columnEdges.size() < 2 || rows < 1) {
            continue;
        }
        const bool selectedHere = selected && selected->tableFirstParagraph == grid.firstParagraph;
        renderTableGrid(painter, grid, selectedHere ? selected : std::nullopt, rows - 1, 0.0);
        for (const double top : grid.headerRepeats) {
            renderTableGrid(painter, grid, std::nullopt, grid.headerRows - 1, top - grid.rowTops.front());
        }
    }
}

void EditorRenderPipeline::renderTableGrid(QPainter* painter, const TableGrid& grid,
                                           const std::optional<TableCellSelection>& selected,
                                           int lastRow, double shift) {
    const auto columns = static_cast<int>(grid.columnEdges.size()) - 1;
    const auto rows = static_cast<int>(grid.rowTops.size());
    const double scale = m_context.computed.viewScale;
    // On the page of the part of a row (mirror margins: its margins), in whole pixels
    const auto widgetX = [this, shift](double x, double y) {
        return std::round(documentToWidget(QPointF(x, y + shift)).x());
    };
    const auto widgetY = [this, shift](double y) {
        return std::round(documentToWidget(QPointF(0.0, y + shift)).y());
    };

    // The pens: the borders in their style, width and color (Automatic: the settings'),
    // the faint dotted lines where the table has no border
    const TableBorders& borders = grid.borders;
    const QColor borderColor = borders.color.isValid() ? borders.color : m_context.colors.tableLines;
    const double width = std::max(1.0, std::round(grid.borderWidth * scale));
    const bool doubled = borders.style == BorderStyle::Double;
    QPen borderPen(borderColor, doubled ? std::max(1.0, std::round(width / 2.0)) : width);
    borderPen.setCapStyle(Qt::FlatCap);
    borderPen.setStyle(borders.style == BorderStyle::Dashed   ? Qt::DashLine
                       : borders.style == BorderStyle::Dotted ? Qt::DotLine
                                                              : Qt::SolidLine);
    const double gap = doubled ? std::max(1.0, width) : 0.0;  // between the lines of a double one
    QPen gridPen(m_context.colors.tableGridlines, 0, Qt::DotLine);
    const bool darkPaper = isDarkPaper(m_context.colors.background);

    // A line of an edge: a border when the table has its kind of lines, else a faint one
    const auto drawEdge = [&](bool border, const QPointF& from, const QPointF& to) {
        if (!border && gridPen.color().alpha() == 0) {
            return;  // a printed page has no faint lines
        }
        painter->setPen(border ? borderPen : gridPen);
        if (border && doubled) {
            const QPointF offset = from.y() == to.y() ? QPointF(0.0, gap) : QPointF(gap, 0.0);
            painter->drawLine(from - offset, to - offset);
            painter->drawLine(from + offset, to + offset);
        } else {
            painter->drawLine(from, to);
        }
    };

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    for (const TableGridCell& cell : grid.cells) {
        if (cell.row > lastRow) {
            continue;
        }
        const int lastColumn = std::min(cell.column + cell.columns, columns);
        const int cellLastRow = std::min({cell.row + cell.rows, rows, lastRow + 1}) - 1;

        // The cell's parts on the pages: its rows' parts, those that touch joined, each with
        // its top in the text (its page)
        struct Segment {
            double top = 0;
            double bottom = 0;
            double documentTop = 0;
        };
        std::vector<Segment> segments;
        for (int row = cell.row; row <= cellLastRow; ++row) {
            const std::vector<std::pair<double, double>>& parts =
                static_cast<size_t>(row) < grid.rowParts.size() && !grid.rowParts[static_cast<size_t>(row)].empty()
                    ? grid.rowParts[static_cast<size_t>(row)]
                    : std::vector<std::pair<double, double>>{
                          {grid.rowTops[static_cast<size_t>(row)],
                           grid.rowTops[static_cast<size_t>(row)] + grid.rowHeights[static_cast<size_t>(row)]}};
            for (const auto& [top, bottom] : parts) {
                const double widgetTop = widgetY(top);
                const double widgetBottom = widgetY(bottom);
                if (widgetBottom <= widgetTop) {
                    continue;
                }
                if (!segments.empty() && std::abs(segments.back().bottom - widgetTop) < 1.0) {
                    segments.back().bottom = widgetBottom;
                } else {
                    segments.push_back({widgetTop, widgetBottom, top});
                }
            }
        }
        if (segments.empty()) {
            continue;
        }

        // Its background: its own (on the dark paper darker, as a highlight of the text, so
        // the text stays readable), else the shade of the header; the selection over it
        const QColor background = cell.background.isValid()
                                      ? (darkPaper ? darkenedForDarkPaper(cell.background, m_context.colors.text)
                                                   : cell.background)
                                  : cell.row < grid.headerRows ? m_context.colors.tableHeader
                                                               : QColor();
        const bool isSelected = selected && cell.row >= selected->firstRow &&
                                cell.row <= selected->lastRow && cell.column >= selected->firstColumn &&
                                cell.column <= selected->lastColumn;
        const auto leftOf = [&](const Segment& segment) {
            return widgetX(grid.columnEdges[static_cast<size_t>(cell.column)], segment.documentTop);
        };
        const auto rightOf = [&](const Segment& segment) {
            return widgetX(grid.columnEdges[static_cast<size_t>(lastColumn)], segment.documentTop);
        };
        for (const Segment& segment : segments) {
            const double left = leftOf(segment);
            const QRectF area(left, segment.top, rightOf(segment) - left, segment.bottom - segment.top);
            if (background.isValid()) {
                painter->fillRect(area, background);
            }
            if (isSelected) {
                painter->fillRect(area, m_context.colors.selection);
            }
        }

        // Its edges, the faint ones first so the borders cover them: between the parts on
        // two pages the edges of the table
        for (const bool borderPass : {false, true}) {
            const bool leftBorder = (borders.lines & (cell.column == 0 ? BORDER_LEFT : BORDER_COLUMNS)) != 0;
            const bool rightBorder = (borders.lines & (lastColumn == columns ? BORDER_RIGHT : BORDER_COLUMNS)) != 0;
            for (size_t i = 0; i < segments.size(); ++i) {
                const double top = segments[i].top;
                const double bottom = segments[i].bottom;
                const double left = leftOf(segments[i]);
                const double right = rightOf(segments[i]);
                const bool topBorder =
                    i == 0 ? (borders.lines & (cell.row == 0 ? BORDER_TOP : BORDER_ROWS)) != 0
                           : (borders.lines & (grid.headerRows > 0 ? BORDER_ROWS : BORDER_TOP)) != 0;
                const bool bottomBorder =
                    i + 1 == segments.size()
                        ? (borders.lines & (cell.row + cell.rows >= rows ? BORDER_BOTTOM : BORDER_ROWS)) != 0
                        : (borders.lines & BORDER_BOTTOM) != 0;
                if (leftBorder == borderPass) {
                    drawEdge(leftBorder, QPointF(left, top), QPointF(left, bottom));
                }
                if (rightBorder == borderPass) {
                    drawEdge(rightBorder, QPointF(right, top), QPointF(right, bottom));
                }
                if (topBorder == borderPass) {
                    drawEdge(topBorder, QPointF(left, top), QPointF(right, top));
                }
                if (bottomBorder == borderPass) {
                    drawEdge(bottomBorder, QPointF(left, bottom), QPointF(right, bottom));
                }
            }
        }
    }
    painter->restore();
}

void EditorRenderPipeline::renderHeaderCopies(QPainter* painter, const std::vector<TableGrid>& tables,
                                              const QRect& clipRect) {
    const double scale = m_context.computed.viewScale;
    for (const TableGrid& grid : tables) {
        if (grid.headerRepeats.empty() || grid.headerEnd <= grid.firstParagraph || grid.rowTops.empty()) {
            continue;
        }
        const size_t count = m_textSource->paragraphCount();
        const size_t last = std::min(grid.headerEnd, count) - 1;
        m_textSource->ensureLayouted(grid.firstParagraph, last);
        double height = 0;
        for (int row = 0; row < grid.headerRows && static_cast<size_t>(row) < grid.rowHeights.size(); ++row) {
            height += grid.rowHeights[static_cast<size_t>(row)];
        }
        for (const double top : grid.headerRepeats) {
            const double copyShift = top - grid.rowTops.front();
            const double widgetTop = documentToWidget(QPointF(0.0, top)).y();
            if (widgetTop > clipRect.bottom() || widgetTop + height * scale < clipRect.top()) {
                continue;
            }
            for (size_t i = grid.firstParagraph; i <= last; ++i) {
                renderParagraph(painter, i, paragraphWidgetY(i) + copyShift * scale, copyShift);
            }
        }
    }
}

void EditorRenderPipeline::renderParagraphDecoration(QPainter* painter, size_t index,
                                                     double widgetY) {
    if (!m_paragraphDecorator) return;

    // In the paragraph's coordinates, zoomed as its text; faint as its marks when Focus
    // dims it
    painter->save();
    painter->translate(m_context.computed.originX, widgetY);
    const double scale = m_context.computed.viewScale;
    if (scale != 1.0) {
        painter->scale(scale, scale);
    }
    const bool dimmed = m_context.focus && static_cast<int>(index) != m_cursorPosition.paragraph;
    painter->setOpacity(dimmed ? DIMMED_MARK_OPACITY : 1.0);
    m_paragraphDecorator(painter, index);
    painter->restore();
}

void EditorRenderPipeline::renderPageDecorations(QPainter* painter, const QRect& clipRect) {
    if (!m_pageDecorator || m_context.viewMode != ViewMode::Page) return;

    // The pages whose sheets reach into the clip rect, each at the top left of its text area
    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;
    const int firstPage = pageAtDocumentY(widgetToDocument(QPointF(0.0, clipRect.top())).y());
    const int lastPage =
        pageAtDocumentY(widgetToDocument(QPointF(0.0, clipRect.bottom() + 1.0)).y());
    for (int page = firstPage; page <= lastPage; ++page) {
        painter->save();
        painter->translate(computed.originX + pageShiftX(page) * scale,
                           documentToWidget(QPointF(0.0, pageTextTop(page))).y());
        if (scale != 1.0) {
            painter->scale(scale, scale);
        }
        m_pageDecorator(painter, page);
        painter->restore();
    }
}

void EditorRenderPipeline::renderParagraph(QPainter* painter, size_t index, double widgetY,
                                           double copyShift) {
    QTextLayout* layout = m_textSource->layout(index);
    if (!layout) return;

    // Focus dims every paragraph but the cursor's
    const bool isDimmed = m_context.focus &&
                          static_cast<int>(index) != m_cursorPosition.paragraph;

    QColor textColor = isDimmed ? m_context.colors.inactiveText : m_context.colors.text;
    painter->setPen(textColor);

    // The pages of the paragraph's lines (of the copy's). With mirror margins a paragraph going
    // on to a page with its text further right or left is drawn once for each page, cut to the
    // page.
    const double paragraphY = m_textSource->paragraphY(index) + copyShift;
    int firstPage = 0;
    int lastPage = 0;
    if (m_context.pageMode.mirrorMargins && m_context.viewMode == ViewMode::Page &&
        layout->lineCount() > 0) {
        firstPage = pageAtDocumentY(paragraphY + layout->lineAt(0).y());
        lastPage = pageAtDocumentY(paragraphY + layout->lineAt(layout->lineCount() - 1).y());
    }
    if (m_printedArea && m_context.pageMode.mirrorMargins) {
        firstPage = m_printedArea->page;  // only its lines on the printed page, with its margins
        lastPage = m_printedArea->page;
    }

    // The colors of the text as shown. On dark paper the text and highlights of colors of
    // their own are lighter and darker, so the text stays readable; focus dims colored text as
    // the rest. The saved colors stay as they are. A link is underlined, in the link color
    // unless it has a color of its own (the layout draws the underline of a range only with
    // its color). A printed page has the light paper and its links in their document's
    // formats (BookPages): the layout draws a range twice, which would put its text twice in a
    // PDF (two links where one is).
    QList<QTextLayout::FormatRange> shownColors;
    const QColor paper = m_context.colors.background;
    const bool darkPaper = isDarkPaper(paper);
    for (const ColoredText& run : m_textSource->paragraphColors(index)) {
        if (m_printedArea || (!run.link && !darkPaper && !isDimmed)) {
            continue;
        }
        QTextLayout::FormatRange range;
        range.start = run.start;
        range.length = run.length;
        QColor under = paper;
        if (run.highlight.isValid()) {
            under = darkPaper ? darkenedForDarkPaper(run.highlight, m_context.colors.text)
                              : run.highlight;
            if (under != run.highlight) {
                range.format.setBackground(under);
            }
        }
        if (run.color.isValid()) {
            const QColor shown = isDimmed    ? textColor
                                 : darkPaper ? lightenedForDarkPaper(run.color, under)
                                             : run.color;
            if (shown != run.color || run.link) {
                range.format.setForeground(shown);
            }
        } else if (run.link) {
            range.format.setForeground(isDimmed ? textColor : m_context.colors.link);
        }
        if (run.link) {
            range.format.setFontUnderline(true);
        }
        if (range.format.propertyCount() > 0) {
            shownColors.append(range);
        }
    }

    const double scale = m_context.computed.viewScale;
    for (int page = firstPage; page <= lastPage; ++page) {
        painter->save();
        if (firstPage != lastPage) {
            // The page's sheet, with the gap below it (pageAtDocumentY())
            const double sheetTop = pageTextTop(page) - m_context.computed.marginTop;
            const double top = documentToWidget(QPointF(0.0, sheetTop)).y();
            painter->setClipRect(QRectF(0.0, top, m_context.viewportSize.width(),
                                        m_context.computed.pagePitch * scale),
                                 Qt::IntersectClip);
        }
        painter->translate(m_context.computed.originX + pageShiftX(page) * scale, widgetY);

        // The zoom scales the painter
        if (scale != 1.0) {
            painter->scale(scale, scale);
        }

        // Draw the layout, and the number or bullet of a list item; a printed page only its
        // own lines, so no text of another page hides under its clip in the file
        if (m_printedArea) {
            const double areaTop = m_printedArea->top;
            const double areaBottom = m_printedArea->bottom;
            const QRectF lines(-PRINTED_LINE_REACH, areaTop - paragraphY, 2.0 * PRINTED_LINE_REACH,
                               areaBottom - areaTop);
            layout->draw(painter, QPointF(0, 0), shownColors, lines);
            const double firstLine = layout->lineCount() > 0 ? paragraphY + layout->lineAt(0).y()
                                                             : paragraphY;
            if (firstLine >= areaTop - 0.5 && firstLine < areaBottom) {
                m_textSource->drawListMarker(painter, index);
            }
        } else {
            layout->draw(painter, QPointF(0, 0), shownColors);
            m_textSource->drawListMarker(painter, index);
        }

        painter->restore();
    }
}

void EditorRenderPipeline::renderFormattingMarks(QPainter* painter, size_t index,
                                                 const std::vector<FormattingMark>& marks,
                                                 double widgetY) {
    if (marks.empty()) return;

    // In the paragraph's coordinates, zoomed as its text, each on the page of its line
    const double paragraphY = m_textSource->paragraphY(index);
    const double scale = m_context.computed.viewScale;
    painter->save();
    painter->translate(m_context.computed.originX, widgetY);
    if (scale != 1.0) {
        painter->scale(scale, scale);
    }
    painter->setPen(m_context.colors.formattingMarks);
    for (const FormattingMark& mark : marks) {
        painter->setFont(mark.font);
        const double shift = shiftAtY(paragraphY + mark.position.y());
        painter->drawText(mark.position + QPointF(shift, 0.0), QString(mark.glyph));
    }
    painter->restore();
}

void EditorRenderPipeline::renderSelection(QPainter* painter, [[maybe_unused]] const QRect& clipRect) {
    if (!hasSelection() || !m_textSource) return;

    SelectionRange sel = m_selection.normalized();
    size_t count = m_textSource->paragraphCount();

    for (int para = sel.start.paragraph; para <= sel.end.paragraph; ++para) {
        if (para < 0 || static_cast<size_t>(para) >= count) continue;

        // Calculate selection bounds for this paragraph
        QString text = m_textSource->paragraphText(static_cast<size_t>(para));
        int textLen = text.length();

        int startOffset = (para == sel.start.paragraph) ? sel.start.offset : 0;
        int endOffset = (para == sel.end.paragraph)
                            ? std::min(sel.end.offset, textLen)
                            : textLen;

        if (startOffset < endOffset) {
            renderParagraphSelection(painter, static_cast<size_t>(para), startOffset, endOffset,
                                     paragraphWidgetY(static_cast<size_t>(para)));
        }
    }
}

void EditorRenderPipeline::renderParagraphSelection(QPainter* painter, size_t paraIndex,
                                                     int startOffset, int endOffset,
                                                     double widgetY) {
    // The band covers the whole line boxes, so the lines of a selection join up
    fillTextRange(painter, paraIndex, startOffset, endOffset, widgetY, m_context.colors.selection,
                  true);
}

std::vector<EditorRenderPipeline::LinePiece> EditorRenderPipeline::linePieces(
    size_t paraIndex, int startOffset, int endOffset) const {
    std::vector<LinePiece> pieces;
    QTextLayout* layout = m_textSource ? m_textSource->layout(paraIndex) : nullptr;
    if (!layout) return pieces;

    for (int i = 0; i < layout->lineCount(); ++i) {
        const QTextLine line = layout->lineAt(i);
        const int lineStart = line.textStart();
        const int lineEnd = lineStart + line.textLength();
        if (startOffset >= lineEnd || endOffset <= lineStart) continue;

        qreal x1 = line.cursorToX(std::max(startOffset, lineStart));
        qreal x2 = line.cursorToX(std::min(endOffset, lineEnd));
        if (x1 > x2) std::swap(x1, x2);
        pieces.push_back({line, x1, x2});
    }
    return pieces;
}

void EditorRenderPipeline::fillTextRange(QPainter* painter, size_t paraIndex, int startOffset,
                                         int endOffset, double widgetY, const QColor& color,
                                         bool lineBoxes) {
    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paraIndex);
    for (const LinePiece& piece : linePieces(paraIndex, startOffset, endOffset)) {
        const QRectF band = lineBoxes ? lineBox(paraIndex, piece.line)
                                      : QRectF(piece.line.x(), piece.line.y(), piece.line.width(),
                                               piece.line.height());
        // On the page of the line
        const double originX = documentToWidget(QPointF(0.0, paragraphY + piece.line.y())).x();
        const double x1 = originX + piece.x1 * scale;
        const double x2 = originX + piece.x2 * scale;
        painter->fillRect(QRectF(x1, widgetY + band.y() * scale, x2 - x1, band.height() * scale),
                          color);
    }
}

std::vector<EditorRenderPipeline::ParagraphHighlight> EditorRenderPipeline::visibleHighlights(
    const QRect& clipRect) const {
    std::vector<ParagraphHighlight> highlights;
    if (!m_textSource) return highlights;

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const size_t count = m_textSource->paragraphCount();

    // Check results of the paragraphs in the clip rect (a cursor blink repaints one line)
    const double scale = m_context.computed.viewScale;
    for (size_t paragraph = first; paragraph <= last && paragraph < count; ++paragraph) {
        const QRectF paragraphRect(0.0, paragraphWidgetY(paragraph), m_context.viewportSize.width(),
                                   m_textSource->paragraphHeight(paragraph) * scale);
        if (!paragraphRect.intersects(clipRect)) continue;
        for (const TextHighlight& highlight : m_textSource->paragraphHighlights(paragraph)) {
            highlights.emplace_back(paragraph, highlight);
        }
    }

    // Search matches. They are sorted by position, so the ones in the visible paragraphs
    // are found by binary search instead of measuring all.
    if (m_searchEngine && m_searchEngine->isActive()) {
        const auto& matches = m_searchEngine->matches();
        const auto firstMatch = std::lower_bound(
            matches.begin(), matches.end(), static_cast<int>(first),
            [](const SearchMatch& match, int paragraph) { return match.paragraph < paragraph; });
        const int currentIdx = m_searchEngine->currentMatchIndex();
        for (auto it = firstMatch; it != matches.end() && it->paragraph <= static_cast<int>(last);
             ++it) {
            if (it->inNote()) {
                continue;  // in the text of a note: drawn with it (BookEditor's note marks)
            }
            // A match is within one paragraph, but may wrap onto the next line
            const HighlightKind kind = static_cast<int>(it - matches.begin()) == currentIdx
                                           ? HighlightKind::CurrentSearchMatch
                                           : HighlightKind::SearchMatch;
            highlights.emplace_back(static_cast<size_t>(it->paragraph),
                                    TextHighlight{it->paragraphOffset,
                                                  static_cast<int>(it->length), kind});
        }
    }

    if (m_spokenWord && m_spokenWord->first >= first && m_spokenWord->first <= last &&
        m_spokenWord->first < count) {
        highlights.push_back(*m_spokenWord);
    }

    // The repeated words, sorted by paragraph
    const auto firstRepetition = std::lower_bound(
        m_repetitions.begin(), m_repetitions.end(), first,
        [](const ParagraphHighlight& mark, size_t paragraph) { return mark.first < paragraph; });
    for (auto it = firstRepetition; it != m_repetitions.end() && it->first <= last; ++it) {
        if (it->first < count) {
            highlights.push_back(*it);
        }
    }
    return highlights;
}

void EditorRenderPipeline::renderHighlightBackgrounds(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) {
    const RenderColors& colors = m_context.colors;
    for (const auto& [paragraph, highlight] : highlights) {
        QColor color;
        switch (highlight.kind) {
            case HighlightKind::SearchMatch: color = colors.searchHighlight; break;
            case HighlightKind::CurrentSearchMatch: color = colors.currentMatch; break;
            case HighlightKind::SpokenWord: color = colors.spokenWord; break;
            case HighlightKind::Repetition:
            case HighlightKind::CurrentRepetition:
                if (m_repetitionStyle != RepetitionMarkStyle::Background) {
                    continue;  // a wave
                }
                // Translucent, as the search matches: the text stays readable on any paper
                color = colors.repetition;
                color.setAlphaF(highlight.kind == HighlightKind::CurrentRepetition
                                    ? CURRENT_REPETITION_ALPHA
                                    : REPETITION_ALPHA);
                break;
            // Drawn as marks only; the fields' under the selection (renderFieldBackgrounds())
            case HighlightKind::Spelling:
            case HighlightKind::Grammar:
            case HighlightKind::BookRule:
            case HighlightKind::Field:
            case HighlightKind::BrokenField: continue;
        }
        fillTextRange(painter, paragraph, highlight.start, highlight.start + highlight.length,
                      paragraphWidgetY(paragraph), color, false);
    }
}

void EditorRenderPipeline::renderFieldBackgrounds(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) {
    const RenderColors& colors = m_context.colors;
    for (const auto& [paragraph, highlight] : highlights) {
        if (highlight.kind != HighlightKind::Field && highlight.kind != HighlightKind::BrokenField) {
            continue;
        }
        // The text's height of its line, as the paper of a form's field
        fillTextRange(painter, paragraph, highlight.start, highlight.start + highlight.length,
                      paragraphWidgetY(paragraph),
                      highlight.kind == HighlightKind::Field ? colors.field : colors.brokenField,
                      false);
    }
}

void EditorRenderPipeline::renderFragmentHighlight(QPainter* painter) {
    if (!m_fragmentHighlight || !m_textSource) return;

    const FragmentHighlight& fragment = *m_fragmentHighlight;
    const size_t count = m_textSource->paragraphCount();
    const int first = std::max(fragment.start.paragraph,
                               static_cast<int>(m_context.computed.firstVisibleParagraph));
    const int last = std::min(fragment.end.paragraph,
                              static_cast<int>(m_context.computed.lastVisibleParagraph));
    const double scale = m_context.computed.viewScale;
    const double originX = m_context.computed.originX;
    const double lineWidth = std::max(1.0, FRAGMENT_LINE_WIDTH * scale);

    for (int paragraph = first; paragraph <= last && static_cast<size_t>(paragraph) < count;
         ++paragraph) {
        const auto index = static_cast<size_t>(paragraph);
        const int length = static_cast<int>(m_textSource->paragraphText(index).length());
        const int start = paragraph == fragment.start.paragraph ? fragment.start.offset : 0;
        const int end = paragraph == fragment.end.paragraph ? std::min(fragment.end.offset, length)
                                                            : length;
        if (start >= end) continue;

        // The text's height of each line, with the line along its bottom
        const double widgetY = paragraphWidgetY(index);
        for (const LinePiece& piece : linePieces(index, start, end)) {
            const QRectF band(originX + piece.x1 * scale, widgetY + piece.line.y() * scale,
                              (piece.x2 - piece.x1) * scale, piece.line.height() * scale);
            painter->fillRect(band, fragment.fill);
            painter->fillRect(QRectF(band.left(), band.bottom() - lineWidth, band.width(), lineWidth),
                              fragment.line);
        }
    }
}

void EditorRenderPipeline::renderPointMarks(QPainter* painter) {
    if (m_pointMarks.empty() || !m_textSource) {
        return;
    }
    const size_t count = m_textSource->paragraphCount();
    const auto firstVisible = static_cast<int>(m_context.computed.firstVisibleParagraph);
    const auto lastVisible = static_cast<int>(m_context.computed.lastVisibleParagraph);
    for (const PointMark& mark : m_pointMarks) {
        const int first = std::max(mark.start.paragraph, firstVisible);
        const int last = std::min(mark.end.paragraph, lastVisible);
        for (int paragraph = first; paragraph <= last && std::cmp_less(paragraph, count);
             ++paragraph) {
            renderPointMarkIn(painter, mark, paragraph);
        }
    }
}

void EditorRenderPipeline::renderPointMarkIn(QPainter* painter, const PointMark& mark,
                                             int paragraph) {
    const auto index = static_cast<size_t>(paragraph);
    const int length = static_cast<int>(m_textSource->paragraphText(index).length());
    const int start = paragraph == mark.start.paragraph ? mark.start.offset : 0;
    const int end = paragraph == mark.end.paragraph ? std::min(mark.end.offset, length) : length;
    if (start >= end) {
        return;
    }
    const double widgetY = paragraphWidgetY(index);
    if (mark.fill.isValid()) {
        fillTextRange(painter, index, start, end, widgetY, mark.fill, false);
    }
    if (mark.bar.isValid()) {
        renderPointBars(painter, mark, index, start, end, widgetY);
    }
}

void EditorRenderPipeline::renderPointBars(QPainter* painter, const PointMark& mark,
                                           size_t paraIndex, int start, int end,
                                           double widgetY) {
    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paraIndex);
    const double width = std::max(1.0, POINT_BAR_WIDTH * scale);
    for (const LinePiece& piece : linePieces(paraIndex, start, end)) {
        const double textLeft = documentToWidget(QPointF(0.0, paragraphY + piece.line.y())).x();
        const double right = textLeft - ((POINT_BAR_GAP + mark.lane * POINT_BAR_STEP) * scale);
        painter->fillRect(QRectF(right - width, widgetY + (piece.line.y() * scale), width,
                                 piece.line.height() * scale),
                          mark.bar);
    }
}

void EditorRenderPipeline::renderHighlightMarks(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) {
    const RenderColors& colors = m_context.colors;
    const double scale = m_context.computed.viewScale;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    for (const auto& [paragraph, highlight] : highlights) {
        switch (highlight.kind) {
            case HighlightKind::Spelling:
                drawWave(painter, paragraph, highlight, colors.spellError);
                break;
            case HighlightKind::Grammar:
                drawWave(painter, paragraph, highlight, colors.grammarWarning);
                break;
            case HighlightKind::BookRule:
                drawWave(painter, paragraph, highlight, colors.bookRule);
                break;
            case HighlightKind::Repetition:
            case HighlightKind::CurrentRepetition: {
                if (m_repetitionStyle == RepetitionMarkStyle::Wave) {
                    drawWave(painter, paragraph, highlight, colors.repetition);
                }
                if (highlight.kind != HighlightKind::CurrentRepetition) {
                    break;
                }
                // The words of the repetition chosen in the panel: framed, line by line
                const double paragraphY = m_textSource->paragraphY(paragraph);
                const double widgetY = paragraphWidgetY(paragraph);
                painter->setPen(QPen(colors.repetition, std::max(1.5, 2.0 * scale)));
                painter->setBrush(Qt::NoBrush);
                for (const LinePiece& piece : linePieces(paragraph, highlight.start,
                                                         highlight.start + highlight.length)) {
                    // On the page of the line
                    const double originX =
                        documentToWidget(QPointF(0.0, paragraphY + piece.line.y())).x();
                    const double x1 = originX + piece.x1 * scale;
                    const double x2 = originX + piece.x2 * scale;
                    painter->drawRoundedRect(
                        QRectF(x1, widgetY + piece.line.y() * scale, x2 - x1,
                               piece.line.height() * scale),
                        2.0 * scale, 2.0 * scale);
                }
                break;
            }
            // Backgrounds only
            case HighlightKind::SearchMatch:
            case HighlightKind::CurrentSearchMatch:
            case HighlightKind::SpokenWord:
            case HighlightKind::Field:
            case HighlightKind::BrokenField: break;
        }
    }
    painter->restore();
}

void EditorRenderPipeline::drawWave(QPainter* painter, size_t paragraph,
                                    const TextHighlight& range, const QColor& color) {
    const auto pieces = linePieces(paragraph, range.start, range.start + range.length);
    if (pieces.empty()) return;

    // A wave under the baseline
    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paragraph);
    const double widgetY = paragraphWidgetY(paragraph);
    const double amplitude = std::max(1.0, 1.5 * scale);
    const double step = 2.0 * amplitude;
    painter->setPen(QPen(color, std::max(1.0, scale)));
    painter->setBrush(Qt::NoBrush);
    for (const LinePiece& piece : pieces) {
        // On the page of the line
        const double originX = documentToWidget(QPointF(0.0, paragraphY + piece.line.y())).x();
        const double x1 = originX + piece.x1 * scale;
        const double x2 = originX + piece.x2 * scale;
        const double y = widgetY + (piece.line.y() + piece.line.ascent()) * scale + amplitude + 1.0;
        QPainterPath wave(QPointF(x1, y));
        const int steps = static_cast<int>(std::ceil((x2 - x1) / step));
        for (int i = 1; i <= steps; ++i) {
            wave.lineTo(QPointF(std::min(x1 + i * step, x2),
                                i % 2 == 1 ? y - amplitude : y + amplitude));
        }
        painter->drawPath(wave);
    }
}

QRectF EditorRenderPipeline::cursorPaintRect() const {
    QRectF rect = cursorRect();
    if (rect.isEmpty() || !m_textSource || m_cursorStyle == CursorStyle::Line) return rect;

    // Block and underline cursors are as wide as the character at the cursor, with its
    // format and the zoom
    const double scale = m_context.computed.viewScale;
    rect.setWidth(caretCharWidth(m_cursorPosition) * scale);
    if (m_cursorStyle == CursorStyle::Underline) {
        // A thin bar under the character
        rect.setTop(rect.bottom() - 2.0 * scale);
    }
    return rect;
}

double EditorRenderPipeline::caretCharWidth(const CursorPosition& position) const {
    const double averageWidth = QFontMetricsF(m_context.font).averageCharWidth();
    if (!m_textSource || position.paragraph < 0 ||
        static_cast<size_t>(position.paragraph) >= m_textSource->paragraphCount()) {
        return averageWidth;
    }
    QTextLayout* layout = m_textSource->layout(static_cast<size_t>(position.paragraph));
    if (!layout || layout->lineCount() == 0) {
        return averageWidth;
    }
    const QTextLine line = layout->lineForTextPosition(position.offset);
    if (!line.isValid() || position.offset >= line.textStart() + line.textLength()) {
        return averageWidth;
    }
    const int next = layout->nextCursorPosition(position.offset);
    const double width = std::abs(line.cursorToX(next) - line.cursorToX(position.offset));
    return width > 0.0 ? width : averageWidth;
}

void EditorRenderPipeline::renderCursor(QPainter* painter) {
    if (!m_context.cursor.visible || !m_context.cursor.blinkState) return;

    const QRectF rect = cursorPaintRect();
    if (rect.isEmpty()) return;

    painter->fillRect(rect, m_context.colors.cursor);
    if (m_cursorStyle != CursorStyle::Block) return;

    // The character under the block is drawn again in the background color, so it stays
    // readable
    const auto paragraph = static_cast<size_t>(m_cursorPosition.paragraph);
    QTextLayout* layout = m_textSource->layout(paragraph);
    const QTextLine line = layout ? layout->lineForTextPosition(m_cursorPosition.offset) : QTextLine();
    if (!line.isValid()) return;

    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    painter->setPen(m_context.colors.background);
    // On the page of the line
    const double lineY = m_textSource->paragraphY(paragraph) + line.y();
    painter->translate(documentToWidget(QPointF(0.0, lineY)).x(), paragraphWidgetY(paragraph));
    if (m_context.computed.viewScale != 1.0) {
        painter->scale(m_context.computed.viewScale, m_context.computed.viewScale);
    }
    line.draw(painter, layout->position());
    painter->restore();
}

// =============================================================================
// Text and Pages
// =============================================================================

void EditorRenderPipeline::renderText(QPainter* painter, const QRect& clipRect) {
    // Only the visible paragraphs (firstVisibleParagraph..lastVisibleParagraph): O(visible)
    // instead of O(n) -- ~30 draw calls vs ~3000.

    // The grids of the tables, under the selection and the text; a selection of whole
    // cells is drawn as their background
    const std::vector<TableGrid> tables =
        m_textSource ? m_textSource->tablesIn(m_context.computed.firstVisibleParagraph,
                                              m_context.computed.lastVisibleParagraph)
                     : std::vector<TableGrid>{};
    const std::optional<TableCellSelection> selectedCells =
        hasSelection() && m_textSource ? m_textSource->cellSelection(m_selection) : std::nullopt;
    renderTables(painter, tables, selectedCells);

    // Highlights: the backgrounds of the fields under the selection, the others under the
    // text like the selection, the marks over it
    const std::vector<ParagraphHighlight> highlights = visibleHighlights(clipRect);
    renderFieldBackgrounds(painter, highlights);

    // Selection highlights (only visible paragraphs)
    if (hasSelection() && m_textSource && !selectedCells) {
        SelectionRange sel = m_selection.normalized();
        size_t first = m_context.computed.firstVisibleParagraph;
        size_t last = m_context.computed.lastVisibleParagraph;
        size_t count = m_textSource->paragraphCount();

        // Clamp selection to visible range
        int selFirst = std::max(sel.start.paragraph, static_cast<int>(first));
        int selLast = std::min(sel.end.paragraph, static_cast<int>(last));

        for (int para = selFirst; para <= selLast && static_cast<size_t>(para) < count; ++para) {
            QString text = m_textSource->paragraphText(static_cast<size_t>(para));
            int textLen = text.length();

            int startOffset = (para == sel.start.paragraph) ? sel.start.offset : 0;
            int endOffset = (para == sel.end.paragraph)
                                ? std::min(sel.end.offset, textLen)
                                : textLen;

            if (startOffset < endOffset) {
                renderParagraphSelection(painter, static_cast<size_t>(para), startOffset,
                                         endOffset, paragraphWidgetY(static_cast<size_t>(para)));
            }
        }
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

    // Cursor and drop caret (only if their paragraph is in visible range)
    const auto isVisible = [this](int paragraph) {
        return paragraph >= 0 &&
               static_cast<size_t>(paragraph) >= m_context.computed.firstVisibleParagraph &&
               static_cast<size_t>(paragraph) <= m_context.computed.lastVisibleParagraph;
    };
    if (m_context.cursor.visible && m_context.cursor.blinkState && m_textSource &&
        isVisible(m_cursorPosition.paragraph)) {
        renderCursor(painter);
    }
    if (m_dropCaret && isVisible(m_dropCaret->paragraph)) {
        painter->fillRect(caretRect(*m_dropCaret), m_context.colors.cursor);
    }
}

void EditorRenderPipeline::renderMarginNumbers(QPainter* painter, const QRect& clipRect) {
    const MarginNumbers& numbers = m_context.marginNumbers;
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    if (numbers.numbering == MarginNumbering::None || count == 0) return;
    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = std::min(m_context.computed.lastVisibleParagraph, count - 1);
    if (first > last) return;

    // The numbers go on from what is counted above the view
    m_paintedMarginFirst = first;
    m_paintedMarginBase = m_textSource->marginCountsBefore(first);

    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;
    const bool lines = numbers.numbering == MarginNumbering::Lines;
    const bool restart = lines && numbers.restartEachPage && m_context.viewMode == ViewMode::Page;
    const int interval = std::max(1, numbers.interval);

    const QFont font = marginNumberFont();
    const QFontMetricsF metrics(font);
    painter->save();
    painter->setFont(font);
    painter->setPen(numbers.color);

    std::map<int, int> pageFirstLines;  // restart: the number of the first line of a page
    const auto drawNumber = [&](int number, double paragraphY, const QTextLine& line) {
        const double lineY = paragraphY + line.y();
        const QPointF lineTop = documentToWidget(QPointF(0.0, lineY));
        if (lineTop.y() > clipRect.bottom() + 1.0 || lineTop.y() + line.height() * scale < clipRect.top()) {
            return;
        }
        // Right-aligned, left of the text of the line's page (mirror margins: its margin)
        const double gap = marginNumberGap(pageAtDocumentY(lineY));
        const QString text = QString::number(number);
        painter->save();
        painter->translate(lineTop);
        painter->scale(scale, scale);
        painter->drawText(QPointF(-gap - metrics.horizontalAdvance(text), line.ascent()), text);
        painter->restore();
    };

    for (size_t paragraph = first; paragraph <= last; ++paragraph) {
        QTextLayout* layout = m_textSource->layout(paragraph);
        if (!layout || layout->lineCount() == 0) continue;
        const double paragraphY = m_textSource->paragraphY(paragraph);
        const MarginCounts before = m_textSource->marginCountsBefore(paragraph);
        if (lines) {
            // A paragraph whose lines are not counted (in a cell of a table) has no numbers
            if (m_textSource->marginCountsBefore(paragraph + 1).lines == before.lines) continue;
            for (int i = 0; i < layout->lineCount(); ++i) {
                const QTextLine line = layout->lineAt(i);
                int number = before.lines + i + 1;
                if (restart) {
                    const int page = pageAtDocumentY(paragraphY + line.y());
                    auto it = pageFirstLines.find(page);
                    if (it == pageFirstLines.end()) {
                        it = pageFirstLines.emplace(page, firstLineOfPage(page)).first;
                    }
                    number -= it->second - 1;
                }
                if (number % interval == 0) {
                    drawNumber(number, paragraphY, line);
                }
            }
        } else if (m_textSource->isNumberedParagraph(paragraph)) {
            // At the paragraph's first line
            const int number = before.paragraphs + 1;
            if (number % interval == 0) {
                drawNumber(number, paragraphY, layout->lineAt(0));
            }
        }
    }
    painter->restore();
}

QFont EditorRenderPipeline::marginNumberFont() const {
    const MarginNumbers& numbers = m_context.marginNumbers;
    QFont font(numbers.fontFamily);
    font.setPointSizeF(numbers.pointSize > 0.0 ? numbers.pointSize : DEFAULT_MARGIN_NUMBER_POINTS);
    return font;
}

double EditorRenderPipeline::marginNumberGap(int page) const {
    const auto& computed = m_context.computed;
    return marginNumberGapFor(computed.marginLeft + pageShiftX(page));
}

double EditorRenderPipeline::marginNumberGapFor(double margin) const {
    const double mm = m_context.computed.mmToPixels;
    return std::max(MIN_MARGIN_NUMBER_GAP_MM * mm,
                    std::min(MARGIN_NUMBER_GAP_MM * mm, margin / 2.0));
}

double EditorRenderPipeline::marginNumbersRoom() const {
    const MarginNumbers& numbers = m_context.marginNumbers;
    if (numbers.numbering == MarginNumbering::None) return 0.0;
    // The widest number: as many digits as the text has, MARGIN_NUMBER_DIGITS at least
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    const MarginCounts all = count > 0 ? m_textSource->marginCountsBefore(count) : MarginCounts{};
    const int largest = numbers.numbering == MarginNumbering::Lines ? all.lines : all.paragraphs;
    const auto digits = static_cast<qsizetype>(
        std::max<size_t>(MARGIN_NUMBER_DIGITS, QString::number(largest).size()));
    const double width =
        QFontMetricsF(marginNumberFont()).horizontalAdvance(QString(digits, QLatin1Char('8')));
    // The narrowest left margin: with mirror margins every other page has the right one
    const auto& computed = m_context.computed;
    const double margin = m_context.viewMode == ViewMode::Page && m_context.pageMode.mirrorMargins
                              ? std::min(computed.marginLeft, computed.marginRight)
                              : computed.marginLeft;
    return std::max(0.0, marginNumberGapFor(margin) + width - margin);
}

double EditorRenderPipeline::marginNumbersLeft(double documentY) const {
    const double textLeft = documentToWidget(QPointF(0.0, documentY)).x();
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    const MarginCounts all = count > 0 ? m_textSource->marginCountsBefore(count) : MarginCounts{};
    const int largest =
        std::max(1, m_context.marginNumbers.numbering == MarginNumbering::Lines ? all.lines
                                                                                : all.paragraphs);
    const double width = QFontMetricsF(marginNumberFont()).horizontalAdvance(QString::number(largest));
    return textLeft -
           (marginNumberGap(pageAtDocumentY(documentY)) + width) * m_context.computed.viewScale;
}

int EditorRenderPipeline::firstLineOfPage(int page) const {
    // The first line whose top is in the page's text area: of the paragraph at its top, or
    // of one after it (the paragraph at the top may end on the page before)
    const double top = pageTextTop(page);
    const size_t count = m_textSource->paragraphCount();
    for (size_t paragraph = std::min(m_textSource->paragraphAtY(top), count - 1);
         paragraph < count; ++paragraph) {
        QTextLayout* layout = m_textSource->layout(paragraph);
        const double paragraphY = m_textSource->paragraphY(paragraph);
        const int before = m_textSource->marginCountsBefore(paragraph).lines;
        if (m_textSource->marginCountsBefore(paragraph + 1).lines == before) {
            continue;  // its lines are not counted (in a cell of a table)
        }
        for (int i = 0; layout && i < layout->lineCount(); ++i) {
            if (paragraphY + layout->lineAt(i).y() >= top - 0.5) {
                return before + i + 1;
            }
        }
    }
    return m_textSource->marginCountsBefore(count).lines + 1;
}

void EditorRenderPipeline::renderPages(QPainter* painter, const QRect& clipRect) {
    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;

    // Pages whose sheets reach into the clip rect
    const double clipTop = widgetToDocument(QPointF(0.0, clipRect.top())).y();
    const double clipBottom = widgetToDocument(QPointF(0.0, clipRect.bottom() + 1.0)).y();
    const int firstPage = pageAtDocumentY(clipTop);
    const int lastPage = pageAtDocumentY(clipBottom);

    QColor numberColor = m_context.colors.text;
    numberColor.setAlpha(150);
    // Page numbers are drawn in page units, scaled with the page
    QFont numberFont = m_context.font;
    numberFont.setPointSizeF(m_context.font.pointSizeF() * PAGE_NUMBER_FONT_SCALE);

    for (int page = firstPage; page <= lastPage; ++page) {
        // The sheets are one below the other; with mirror margins the text of every other
        // page is further right or left on its sheet (pageShiftX())
        const double sheetTop = pageTextTop(page) - computed.marginTop;
        const QRectF sheet(QPointF(computed.pageCenterOffset,
                                   documentToWidget(QPointF(0.0, sheetTop)).y()),
                           QSizeF(computed.pageWidthPixels * scale,
                                  computed.pageHeightPixels * scale));
        renderSheet(painter, sheet);

        const QRectF textRect(QPointF(computed.originX + (pageShiftX(page) * scale),
                                      documentToWidget(QPointF(0.0, pageTextTop(page))).y()),
                              QSizeF(computed.textWidth * scale, computed.textAreaHeight * scale));
        renderTabGuides(painter, textRect, clipRect);

        // Text frame border if enabled
        if (m_context.showTextFrameBorder) {
            painter->save();
            QPen framePen(m_context.textFrameBorderColor);
            framePen.setWidth(m_context.textFrameBorderWidth);
            painter->setPen(framePen);
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(textRect);
            painter->restore();
        }

        // Page number at the bottom centre: from 1 in each text, or its page in the book
        if (m_context.pageMode.showPageNumbers) {
            painter->save();
            painter->translate(sheet.topLeft());
            painter->scale(scale, scale);
            painter->setFont(numberFont);
            painter->setPen(numberColor);
            const QRectF bottomMargin(0.0, computed.pageHeightPixels - computed.marginBottom,
                                      computed.pageWidthPixels, computed.marginBottom);
            painter->drawText(bottomMargin, Qt::AlignCenter,
                              QString::number(m_context.pageMode.firstPageNumber + page));
            painter->restore();
        }
    }
}

void EditorRenderPipeline::renderPrintedPage(QPainter* painter, int page) {
    if (!painter || !m_textSource || m_context.viewMode != ViewMode::Page) return;

    // The page's sheet at the painter's origin, at 100%: the context is kept and given back,
    // so the view (if any) is drawn as before
    const RenderContext kept = m_context;
    auto& computed = m_context.computed;
    computed.viewScale = 1.0;
    computed.pageCenterOffset = 0.0;
    computed.originX = computed.marginLeft;
    computed.originY = computed.marginTop;
    m_context.scrollY = pageTextTop(page);
    m_context.viewportSize = QSizeF(computed.pageWidthPixels, computed.pageHeightPixels);
    m_context.focus = false;
    m_context.showFormattingMarks = false;

    // The paragraphs on the page: from the one at the top of its sheet to the one at its
    // bottom
    const double top = pageTextTop(page);
    const size_t count = m_textSource->paragraphCount();
    if (count > 0) {
        computed.firstVisibleParagraph =
            std::min(m_textSource->firstParagraphAtY(top - computed.marginTop), count - 1);
        computed.lastVisibleParagraph = std::min(
            m_textSource->paragraphAtY(top + computed.textAreaHeight + computed.marginBottom),
            count - 1);
        m_textSource->ensureLayouted(computed.firstVisibleParagraph, computed.lastVisibleParagraph);

        const QRect sheet(0, 0, static_cast<int>(std::ceil(computed.pageWidthPixels)),
                          static_cast<int>(std::ceil(computed.pageHeightPixels)));
        painter->save();
        painter->setClipRect(sheet, Qt::IntersectClip);
        const std::vector<TableGrid> tables =
            m_textSource->tablesIn(computed.firstVisibleParagraph, computed.lastVisibleParagraph);
        renderTables(painter, tables, std::nullopt);
        m_printedArea = PrintedArea{page, top, top + computed.textAreaHeight};
        renderParagraphs(painter, sheet);
        if (!tables.empty()) {
            renderHeaderCopies(painter, tables, sheet);
        }
        m_printedArea.reset();
        if (m_pageDecorator) {
            // Its notes, at the top left of its text area (pageShiftX(): mirror margins)
            painter->save();
            painter->translate(computed.marginLeft + pageShiftX(page), computed.marginTop);
            m_pageDecorator(painter, page);
            painter->restore();
        }
        painter->restore();
    }
    m_context = kept;
}

void EditorRenderPipeline::renderEndlessPage(QPainter* painter, const QRect& clipRect) {
    // The continuous views: one sheet as wide as the page and as long as the text (at
    // least a page), with the page's top margin above the text and its bottom margin
    // below it
    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;
    // A page, longer by as much as the text is longer than a page's text area: a chapter
    // shorter than a page has the very sheet of the page view (the text area is in whole
    // pixels, the page is not)
    const double textHeight = m_textSource ? m_textSource->totalHeight() : 0.0;
    const double sheetHeight =
        computed.pageHeightPixels + std::max(0.0, textHeight - computed.textAreaHeight);
    QRectF sheet(documentToWidget(QPointF(-computed.marginLeft, -computed.marginTop)),
                 QSizeF(computed.pageWidthPixels * scale, sheetHeight * scale));

    // A chapter's sheet is far taller than the view: it is cut to the clip rect, with room
    // for the shadow, so the coordinates stay small and the cut edges are not painted
    const double room = SHEET_SHADOW_OFFSET + SHEET_SHADOW_BLUR + 1.0;
    sheet.setTop(std::max(sheet.top(), clipRect.top() - room));
    sheet.setBottom(std::min(sheet.bottom(), clipRect.bottom() + 1.0 + room));
    if (sheet.height() > 0.0) {
        renderSheet(painter, sheet);
    }
}

void EditorRenderPipeline::renderSheet(QPainter* painter, const QRectF& sheet) {
    if (m_context.pageMode.showPageBreaks) {
        const QRectF shadowRect = sheet.translated(SHEET_SHADOW_OFFSET, SHEET_SHADOW_OFFSET);
        for (int i = 0; i < SHEET_SHADOW_PASSES; ++i) {
            QColor shadow = m_context.pageMode.pageShadow;
            shadow.setAlpha(shadow.alpha() / (i + 1));
            const double expand = SHEET_SHADOW_BLUR * (i + 1) / SHEET_SHADOW_PASSES;
            painter->fillRect(shadowRect.adjusted(-expand, -expand, expand, expand), shadow);
        }
    }

    // Paper and its edge
    QColor borderColor = m_context.colors.text;
    borderColor.setAlpha(30);
    painter->fillRect(sheet, m_context.colors.background);
    painter->save();
    QPen borderPen(borderColor);
    borderPen.setWidthF(1.0);
    painter->setPen(borderPen);
    painter->drawRect(sheet);
    painter->restore();
}

// =============================================================================
// Layout Helpers
// =============================================================================

void EditorRenderPipeline::updateVisibleRange() {
    if (!m_textSource || m_context.viewportSize.isEmpty()) {
        m_context.computed.firstVisibleParagraph = 0;
        m_context.computed.lastVisibleParagraph = 0;
        return;
    }

    // Use viewport manager if available
    if (m_viewportManager) {
        m_context.computed.firstVisibleParagraph = m_viewportManager->firstVisibleParagraph();
        m_context.computed.lastVisibleParagraph = m_viewportManager->lastVisibleParagraph();
        return;
    }

    // Calculate visible range from the document y shown at the top and bottom edges
    const double viewTop = widgetToDocument(QPointF(0.0, 0.0)).y();
    const double viewBottom = widgetToDocument(QPointF(0.0, m_context.viewportSize.height())).y();

    m_context.computed.firstVisibleParagraph = m_textSource->firstParagraphAtY(viewTop);
    m_context.computed.lastVisibleParagraph = m_textSource->paragraphAtY(viewBottom);

    // Clamp to valid range
    size_t count = m_textSource->paragraphCount();
    if (m_context.computed.lastVisibleParagraph >= count && count > 0) {
        m_context.computed.lastVisibleParagraph = count - 1;
    }
}

QRectF EditorRenderPipeline::lineBox(size_t paraIndex, const QTextLine& line) const {
    return m_textSource ? m_textSource->lineBox(paraIndex, line)
                        : QRectF(line.x(), line.y(), line.width(), line.height());
}

double EditorRenderPipeline::paragraphWidgetY(size_t index) const {
    const double docY = m_textSource ? m_textSource->paragraphY(index) : 0.0;
    return documentToWidget(QPointF(0.0, docY)).y();
}

// =============================================================================
// Geometry: document <-> widget, pages
// =============================================================================

QPointF EditorRenderPipeline::documentToWidget(const QPointF& point) const {
    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;
    return QPointF(computed.originX + (point.x() + shiftAtY(point.y())) * scale,
                   computed.originY + (point.y() - m_context.scrollY) * scale);
}

QRectF EditorRenderPipeline::paragraphRectToWidget(size_t paragraph, const QRectF& rect) const {
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) {
        return QRectF();
    }
    const double scale = m_context.computed.viewScale;
    const QPointF topLeft =
        documentToWidget(QPointF(rect.x(), m_textSource->paragraphY(paragraph) + rect.y()));
    return QRectF(topLeft, rect.size() * scale);
}

QPointF EditorRenderPipeline::widgetToDocument(const QPointF& point) const {
    const auto& computed = m_context.computed;
    const double scale = computed.viewScale;
    const double y = (point.y() - computed.originY) / scale + m_context.scrollY;
    return QPointF((point.x() - computed.originX) / scale - shiftAtY(y), y);
}

double EditorRenderPipeline::pageShiftX(int page) const {
    // Page 1 has the margins as set (the first page of a chapter is a right page, unless the
    // chapter starts on a left one: BookEditor::applyPageLayout()); the page facing it has
    // them swapped
    if (m_context.viewMode != ViewMode::Page || !m_context.pageMode.mirrorMargins ||
        page % 2 == 0) {
        return 0.0;
    }
    return m_context.computed.marginRight - m_context.computed.marginLeft;
}

double EditorRenderPipeline::shiftAtY(double y) const {
    if (m_context.viewMode != ViewMode::Page || !m_context.pageMode.mirrorMargins) {
        return 0.0;
    }
    return pageShiftX(pageAtDocumentY(y));
}

int EditorRenderPipeline::pageCount() const {
    if (m_context.viewMode != ViewMode::Page || !m_textSource) {
        return 1;
    }
    return std::max(1, m_textSource->pageCount());
}

int EditorRenderPipeline::pageAtDocumentY(double y) const {
    // Sheet i spans [i * pitch - top margin, i * pitch - top margin + page height); the
    // gap below a sheet counts to it
    const auto& computed = m_context.computed;
    if (computed.pagePitch <= 0.0) {
        return 0;
    }
    const double page = std::floor((y + computed.marginTop) / computed.pagePitch);
    return static_cast<int>(std::clamp(page, 0.0, static_cast<double>(pageCount() - 1)));
}

double EditorRenderPipeline::pageTextTop(int page) const {
    return page * m_context.computed.pagePitch;
}

double EditorRenderPipeline::maxScrollX() const {
    return std::max(0.0, m_context.computed.contentWidth -
                             std::max(0.0, m_context.viewportSize.width() - m_context.scrollBarWidth));
}

CursorPosition EditorRenderPipeline::positionFromPoint(const QPointF& point) const {
    if (!m_textSource || m_textSource->paragraphCount() == 0) {
        return CursorPosition{0, 0};
    }

    // The document position under the point; the layout has the lines where they are
    // shown, on their pages too, and in a row of a table the cell under the point
    const QPointF docPoint = m_textSource->fromRepeatedHeader(widgetToDocument(point));
    size_t paraIndex = m_textSource->paragraphAt(docPoint);
    if (paraIndex >= m_textSource->paragraphCount()) {
        paraIndex = m_textSource->paragraphCount() - 1;
    }

    QTextLayout* layout = m_textSource->layout(paraIndex);
    if (!layout || layout->lineCount() == 0) {
        return CursorPosition{static_cast<int>(paraIndex), 0};
    }

    // Line whose box covers the point (the nearest one above or below the lines)
    const double localY = docPoint.y() - m_textSource->paragraphY(paraIndex);
    const QTextLine line = layout->lineAt(KalahariTextDocumentLayout::lineIndexAt(
        *layout, localY, [this, paraIndex](const QTextLine& candidate) {
            return lineBox(paraIndex, candidate);
        }));
    const int offset = line.xToCursor(docPoint.x(), QTextLine::CursorBetweenCharacters);

    return CursorPosition{static_cast<int>(paraIndex), offset};
}

}  // namespace kalahari::editor
