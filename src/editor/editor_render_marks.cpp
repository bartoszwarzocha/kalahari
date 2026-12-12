// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_marks.cpp
/// @brief EditorRenderPipeline: the tab guides and the marks of the fragments linked to the
///        points

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>

#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRect>
#include <QRectF>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The tab guides: dashes and gaps of this length (screen pixels), in a line one pixel wide
constexpr double TAB_GUIDE_DASH = 4.0;
constexpr double TAB_GUIDE_GAP = 3.0;

/// The bars of the fragments linked to the points, on the left margin (points of the view):
/// the gap between the text and the first bar, the width of a bar and the room of each lane
constexpr double POINT_BAR_GAP = 3.0;
constexpr double POINT_BAR_WIDTH = 2.5;
constexpr double POINT_BAR_STEP = 4.5;

}  // namespace

void EditorRenderPipeline::setPointMarks(std::vector<PointMark> marks) {
    if (m_pointMarks == marks) {
        return;
    }
    m_pointMarks = std::move(marks);
    markRepaintOnly();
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
        const double right = textLeft - ((POINT_BAR_GAP + (mark.lane * POINT_BAR_STEP)) * scale);
        painter->fillRect(QRectF(right - width, widgetY + (piece.line.y() * scale), width,
                                 piece.line.height() * scale),
                          mark.bar);
    }
}

}  // namespace kalahari::editor
