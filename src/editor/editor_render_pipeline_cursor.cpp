// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_cursor.cpp
/// @brief Render pipeline: the cursor in its styles, the drop caret and the selection

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QTextLayout>
#include <QTextLine>
#include <Qt>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

namespace kalahari::editor {

namespace {

/// The height of the underline cursor, in pixels at zoom 100%
constexpr double UNDERLINE_CURSOR_HEIGHT = 2.0;

}  // namespace

// =============================================================================
// The cursor and the drop caret
// =============================================================================

void EditorRenderPipeline::setCursorPosition(const CursorPosition& position) {
    if (m_cursorPosition == position) {
        return;
    }
    const int oldParagraph = m_cursorPosition.paragraph;
    markCursorDirty();
    m_cursorPosition = position;
    markCursorDirty();

    // Focus: the paragraph left becomes dimmed, the one entered bright
    if (m_context.focus && oldParagraph != position.paragraph) {
        markParagraphDirty(static_cast<size_t>(oldParagraph));
        markParagraphDirty(static_cast<size_t>(position.paragraph));
    }
}

void EditorRenderPipeline::setCursorVisible(bool visible) {
    if (m_context.cursor.visible != visible) {
        m_context.cursor.visible = visible;
        markCursorDirty();
    }
}

void EditorRenderPipeline::setCursorBlinkState(bool on) {
    if (m_context.cursor.blinkState != on) {
        m_context.cursor.blinkState = on;
        markCursorDirty();
    }
}

void EditorRenderPipeline::setCursorStyle(CursorStyle style) {
    if (m_cursorStyle != style) {
        markCursorDirty();
        m_cursorStyle = style;
        markCursorDirty();
    }
}

void EditorRenderPipeline::setCursorWidth(double width) {
    width = std::max(1.0, width);
    if (!qFuzzyCompare(m_context.cursor.width, width)) {
        markCursorDirty();
        m_context.cursor.width = width;
        markCursorDirty();
    }
}

void EditorRenderPipeline::markCursorDirty() {
    markDirty(cursorPaintRect().toAlignedRect());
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
    if (!m_textSource || position.paragraph < 0 ||
        std::cmp_greater_equal(position.paragraph, m_textSource->paragraphCount())) {
        return {};
    }

    const auto paragraph = static_cast<size_t>(position.paragraph);
    const double scale = m_context.computed.viewScale;
    const QTextLayout* layout = m_textSource->layout(paragraph);
    if (layout == nullptr || layout->lineCount() == 0) {
        // Fallback: return default cursor rect
        const double docY = m_textSource->paragraphY(paragraph);
        return {documentToWidget(QPointF(0.0, docY)),
                QSizeF(m_context.cursor.width, QFontMetricsF(m_context.font).height() * scale)};
    }

    // Find line containing cursor - O(log n) using Qt's binary search
    QTextLine line = layout->lineForTextPosition(position.offset);
    if (!line.isValid()) {
        line = layout->lineAt(layout->lineCount() - 1);
    }

    // The cursor is as wide at every zoom, like the caret of a word processor
    const double docY = m_textSource->paragraphY(paragraph) + line.y();
    return {documentToWidget(QPointF(line.cursorToX(position.offset), docY)),
            QSizeF(m_context.cursor.width, line.height() * scale)};
}

QRectF EditorRenderPipeline::cursorPaintRect() const {
    QRectF rect = cursorRect();
    if (rect.isEmpty() || !m_textSource || m_cursorStyle == CursorStyle::Line) {
        return rect;
    }

    // Block and underline cursors are as wide as the character at the cursor, with its
    // format and the zoom
    const double scale = m_context.computed.viewScale;
    rect.setWidth(caretCharWidth(m_cursorPosition) * scale);
    if (m_cursorStyle == CursorStyle::Underline) {
        // A thin bar under the character
        rect.setTop(rect.bottom() - (UNDERLINE_CURSOR_HEIGHT * scale));
    }
    return rect;
}

double EditorRenderPipeline::caretCharWidth(const CursorPosition& position) const {
    const double averageWidth = QFontMetricsF(m_context.font).averageCharWidth();
    if (!m_textSource || position.paragraph < 0 ||
        std::cmp_greater_equal(position.paragraph, m_textSource->paragraphCount())) {
        return averageWidth;
    }
    const QTextLayout* layout = m_textSource->layout(static_cast<size_t>(position.paragraph));
    if (layout == nullptr || layout->lineCount() == 0) {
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

void EditorRenderPipeline::renderCarets(QPainter* painter) const {
    // Only where their paragraph is in the visible range
    const RenderContext::Computed& computed = m_context.computed;
    const auto isVisible = [&computed](int paragraph) {
        return std::cmp_greater_equal(paragraph, computed.firstVisibleParagraph) &&
               std::cmp_less_equal(paragraph, computed.lastVisibleParagraph);
    };
    if (isVisible(m_cursorPosition.paragraph)) {
        renderCursor(painter);
    }
    if (m_dropCaret && isVisible(m_dropCaret->paragraph)) {
        painter->fillRect(caretRect(*m_dropCaret), m_context.colors.cursor);
    }
}

void EditorRenderPipeline::renderCursor(QPainter* painter) const {
    if (!m_context.cursor.visible || !m_context.cursor.blinkState) {
        return;
    }

    const QRectF rect = cursorPaintRect();
    if (rect.isEmpty()) {
        return;
    }

    painter->fillRect(rect, m_context.colors.cursor);
    if (m_cursorStyle != CursorStyle::Block) {
        return;
    }

    // The character under the block is drawn again in the background color, so it stays
    // readable
    const auto paragraph = static_cast<size_t>(m_cursorPosition.paragraph);
    const QTextLayout* layout = m_textSource->layout(paragraph);
    const QTextLine line =
        layout != nullptr ? layout->lineForTextPosition(m_cursorPosition.offset) : QTextLine();
    if (!line.isValid()) {
        return;
    }

    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    painter->setPen(m_context.colors.background);
    // On the page of the line
    const double lineY = m_textSource->paragraphY(paragraph) + line.y();
    painter->translate(documentToWidget(QPointF(0.0, lineY)).x(), paragraphWidgetY(paragraph));
    painter->scale(m_context.computed.viewScale, m_context.computed.viewScale);
    line.draw(painter, layout->position());
    painter->restore();
}

// =============================================================================
// The selection
// =============================================================================

void EditorRenderPipeline::setSelection(const SelectionRange& selection) {
    if (m_selection.start == selection.start && m_selection.end == selection.end) {
        return;
    }
    markSelectionDirty();
    m_selection = selection;
    markSelectionDirty();
}

bool EditorRenderPipeline::hasSelection() const {
    return m_selection.start != m_selection.end;
}

void EditorRenderPipeline::clearSelection() {
    setSelection(SelectionRange{});
}

void EditorRenderPipeline::markSelectionDirty() {
    const SelectionRange selection = m_selection.normalized();
    for (int paragraph = selection.start.paragraph; paragraph <= selection.end.paragraph;
         ++paragraph) {
        markParagraphDirty(static_cast<size_t>(paragraph));
    }
}

void EditorRenderPipeline::renderSelection(QPainter* painter) const {
    if (!hasSelection()) {
        return;
    }
    // The band covers the whole line boxes, so the lines of a selection join up
    const SelectionRange selection = m_selection.normalized();
    for (const TextPart& part : visibleParts(selection.start, selection.end)) {
        fillTextRange(painter, part.paragraph, part.start, part.end, m_context.colors.selection,
                      true);
    }
}

}  // namespace kalahari::editor
