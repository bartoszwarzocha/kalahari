// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_pages.cpp
/// @brief Render pipeline: the desk, the sheets of the pages and of the endless page, their
///        frames, tab guides, numbers and decorations, and a page as it is printed

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/view_modes.h>

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <Qt>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// Size of the page numbers relative to the text font, and how strong their color is
constexpr double PAGE_NUMBER_FONT_SCALE = 0.8;
constexpr int PAGE_NUMBER_ALPHA = 150;

/// Shade of the desk around the pages, from the paper color, where the desk has no color of its
/// own: QColor::darker() for light paper (lightness above the middle of its 0-255 scale),
/// QColor::lighter() for dark paper
constexpr int MIDDLE_LIGHTNESS = 127;
constexpr int DESK_DARKER_FACTOR = 118;
constexpr int DESK_LIGHTER_FACTOR = 160;

/// Shadow of the sheets (the pages and the endless page): offset down and to the right,
/// blurred in a few passes
constexpr double SHEET_SHADOW_OFFSET = 4.0;
constexpr double SHEET_SHADOW_BLUR = 8.0;
constexpr int SHEET_SHADOW_PASSES = 4;

/// How strong the edge of a sheet is (the color of the text, nearly transparent)
constexpr int SHEET_EDGE_ALPHA = 30;

/// The tab guides: dashes and gaps of this length (screen pixels), in a line one pixel wide
constexpr double TAB_GUIDE_DASH = 4.0;
constexpr double TAB_GUIDE_GAP = 3.0;

}  // namespace

void EditorRenderPipeline::renderBackground(QPainter* painter, const QRect& clipRect) const {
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
    painter->fillRect(clipRect, paper.lightness() > MIDDLE_LIGHTNESS
                                    ? paper.darker(DESK_DARKER_FACTOR)
                                    : paper.lighter(DESK_LIGHTER_FACTOR));
}

// =============================================================================
// The page view
// =============================================================================

void EditorRenderPipeline::renderPages(QPainter* painter, const QRect& clipRect) const {
    const RenderContext::Computed& computed = m_context.computed;
    const double scale = computed.viewScale;

    // Pages whose sheets reach into the clip rect
    const double clipTop = widgetToDocument(QPointF(0.0, clipRect.top())).y();
    const double clipBottom = widgetToDocument(QPointF(0.0, clipRect.bottom() + 1.0)).y();
    const int firstPage = pageAtDocumentY(clipTop);
    const int lastPage = pageAtDocumentY(clipBottom);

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

        if (m_context.pageMode.showPageNumbers) {
            renderPageNumber(painter, sheet, page);
        }
    }
}

void EditorRenderPipeline::renderPageNumber(QPainter* painter, const QRectF& sheet,
                                            int page) const {
    // At the bottom centre: from 1 in each text, or its page in the book. Drawn in page units,
    // scaled with the page
    const RenderContext::Computed& computed = m_context.computed;
    QColor numberColor = m_context.colors.text;
    numberColor.setAlpha(PAGE_NUMBER_ALPHA);
    QFont numberFont = m_context.font;
    numberFont.setPointSizeF(m_context.font.pointSizeF() * PAGE_NUMBER_FONT_SCALE);

    painter->save();
    painter->translate(sheet.topLeft());
    painter->scale(computed.viewScale, computed.viewScale);
    painter->setFont(numberFont);
    painter->setPen(numberColor);
    const QRectF bottomMargin(0.0, computed.pageHeightPixels - computed.marginBottom,
                              computed.pageWidthPixels, computed.marginBottom);
    painter->drawText(bottomMargin, Qt::AlignCenter,
                      QString::number(m_context.pageMode.firstPageNumber + page));
    painter->restore();
}

void EditorRenderPipeline::renderPrintedPage(QPainter* painter, int page) {
    if (painter == nullptr || !m_textSource || m_context.viewMode != ViewMode::Page) {
        return;
    }

    // The page's sheet at the painter's origin, at 100%: the context is kept and given back,
    // so the view (if any) is drawn as before
    const RenderContext kept = m_context;
    RenderContext::Computed& computed = m_context.computed;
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
        m_printedArea = PrintedArea{.page = page,
                                    .top = top,
                                    .bottom = top + computed.textAreaHeight};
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

// =============================================================================
// The continuous views
// =============================================================================

void EditorRenderPipeline::renderEndlessPage(QPainter* painter, const QRect& clipRect) const {
    // A text field is all paper (renderBackground()): no sheet on a desk
    if (!m_context.pageMode.fillsView) {
        renderEndlessSheet(painter, clipRect);
    }
    const QRectF textArea = endlessTextArea();
    renderTextFrameBorder(painter, textArea, clipRect);
    renderTabGuides(painter, textArea, clipRect);
}

void EditorRenderPipeline::renderEndlessSheet(QPainter* painter, const QRect& clipRect) const {
    // One sheet as wide as the page and as long as the text (at least a page), with the page's
    // top margin above the text and its bottom margin below it
    const RenderContext::Computed& computed = m_context.computed;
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

QRectF EditorRenderPipeline::endlessTextArea() const {
    const RenderContext::Computed& computed = m_context.computed;
    const double textHeight = m_textSource ? m_textSource->totalHeight() : 0.0;
    return {documentToWidget(QPointF(0.0, 0.0)),
            QSizeF(computed.textWidth * computed.viewScale,
                   std::max(textHeight, computed.textAreaHeight) * computed.viewScale)};
}

void EditorRenderPipeline::renderTextFrameBorder(QPainter* painter, const QRectF& frame,
                                                 const QRect& clipRect) const {
    if (!m_context.showTextFrameBorder) {
        return;
    }

    // A chapter's frame is far taller than the view: its sides are cut to the clip rect,
    // so the coordinates stay small, and its top and bottom are drawn only where they are
    const double room = m_context.textFrameBorderWidth + 1.0;
    const double shownTop = clipRect.top() - room;
    const double shownBottom = clipRect.bottom() + 1.0 + room;
    const double top = std::max(frame.top(), shownTop);
    const double bottom = std::min(frame.bottom(), shownBottom);
    if (top > bottom) {
        return;
    }

    painter->save();
    painter->setPen(QPen(m_context.textFrameBorderColor, m_context.textFrameBorderWidth));
    painter->drawLine(QPointF(frame.left(), top), QPointF(frame.left(), bottom));
    painter->drawLine(QPointF(frame.right(), top), QPointF(frame.right(), bottom));
    if (frame.top() >= shownTop) {
        painter->drawLine(frame.topLeft(), frame.topRight());
    }
    if (frame.bottom() <= shownBottom) {
        painter->drawLine(frame.bottomLeft(), frame.bottomRight());
    }
    painter->restore();
}

// =============================================================================
// A sheet and what is on it
// =============================================================================

void EditorRenderPipeline::renderSheet(QPainter* painter, const QRectF& sheet) const {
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
    borderColor.setAlpha(SHEET_EDGE_ALPHA);
    painter->fillRect(sheet, m_context.colors.background);
    painter->save();
    QPen borderPen(borderColor);
    borderPen.setWidthF(1.0);
    painter->setPen(borderPen);
    painter->drawRect(sheet);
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

void EditorRenderPipeline::setPageDecorator(PageDecorator decorator) {
    m_pageDecorator = std::move(decorator);
    markAllDirty();
}

void EditorRenderPipeline::renderPageDecorations(QPainter* painter, const QRect& clipRect) {
    if (!m_pageDecorator || m_context.viewMode != ViewMode::Page) {
        return;
    }

    // The pages whose sheets reach into the clip rect, each at the top left of its text area
    const RenderContext::Computed& computed = m_context.computed;
    const double scale = computed.viewScale;
    const int firstPage = pageAtDocumentY(widgetToDocument(QPointF(0.0, clipRect.top())).y());
    const int lastPage =
        pageAtDocumentY(widgetToDocument(QPointF(0.0, clipRect.bottom() + 1.0)).y());
    for (int page = firstPage; page <= lastPage; ++page) {
        painter->save();
        painter->translate(computed.originX + (pageShiftX(page) * scale),
                           documentToWidget(QPointF(0.0, pageTextTop(page))).y());
        painter->scale(scale, scale);
        m_pageDecorator(painter, page);
        painter->restore();
    }
}

}  // namespace kalahari::editor
