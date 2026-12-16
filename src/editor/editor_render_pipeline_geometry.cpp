// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_geometry.cpp
/// @brief Render pipeline: where the document is in the widget, and its pages

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/view_modes.h>

#include <QPointF>
#include <QRectF>
#include <QTextLine>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace kalahari::editor {

QPointF EditorRenderPipeline::documentToWidget(const QPointF& point) const {
    const RenderContext::Computed& computed = m_context.computed;
    const double scale = computed.viewScale;
    return {computed.originX + ((point.x() + shiftAtY(point.y())) * scale),
            computed.originY + ((point.y() - m_context.scrollY) * scale)};
}

QRectF EditorRenderPipeline::paragraphRectToWidget(size_t paragraph, const QRectF& rect) const {
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) {
        return {};
    }
    const double scale = m_context.computed.viewScale;
    const QPointF topLeft =
        documentToWidget(QPointF(rect.x(), m_textSource->paragraphY(paragraph) + rect.y()));
    return {topLeft, rect.size() * scale};
}

QPointF EditorRenderPipeline::widgetToDocument(const QPointF& point) const {
    const RenderContext::Computed& computed = m_context.computed;
    const double scale = computed.viewScale;
    const double y = ((point.y() - computed.originY) / scale) + m_context.scrollY;
    return {((point.x() - computed.originX) / scale) - shiftAtY(y), y};
}

double EditorRenderPipeline::paragraphWidgetY(size_t index) const {
    const double docY = m_textSource ? m_textSource->paragraphY(index) : 0.0;
    return documentToWidget(QPointF(0.0, docY)).y();
}

QRectF EditorRenderPipeline::lineBox(size_t paraIndex, const QTextLine& line) const {
    return m_textSource ? m_textSource->lineBox(paraIndex, line)
                        : QRectF(line.x(), line.y(), line.width(), line.height());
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
    const RenderContext::Computed& computed = m_context.computed;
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
    return std::max(0.0,
                    m_context.computed.contentWidth -
                        std::max(0.0, m_context.viewportSize.width() - m_context.scrollBarWidth));
}

}  // namespace kalahari::editor
