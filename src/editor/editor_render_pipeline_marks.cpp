// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_marks.cpp
/// @brief Render pipeline: the places of the annotations and their marks under the text, and
///        the marks beside the paragraphs in the margin

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>

#include <QColor>
#include <QIcon>
#include <QPaintDevice>
#include <QPainter>
#include <QPixmap>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTextLayout>
#include <QTextLine>
#include <Qt>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The marks of the annotations: a small triangle, its tip up, just under the line's
/// baseline. Its height as a share of the line's ascent (at the mark size of 100%), its
/// width to its height, the gap under the baseline as a share of the line's descent, and
/// the room between marks on one place as a share of their width.
constexpr double MARK_HEIGHT_SHARE = 0.54;
constexpr double MARK_WIDTH_RATIO = 1.3;
constexpr double MARK_GAP_SHARE = 0.15;
constexpr double MARK_SPACING = 1.2;

/// The area around a mark a click or the mouse finds it in, in pixels of the screen
constexpr double MARK_HIT_SIZE = 14.0;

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

/// Where a click or the mouse finds a mark drawn in @p rect: at least MARK_HIT_SIZE wide and
/// high around its middle
QRectF hitAreaOf(const QRectF& rect) {
    const double growX = std::max(0.0, (MARK_HIT_SIZE - rect.width()) / 2);
    const double growY = std::max(0.0, (MARK_HIT_SIZE - rect.height()) / 2);
    return rect.adjusted(-growX, -growY, growX, growY);
}

/// The color of the marks of an annotation's kind (the text's, where the kind has none)
QColor annotationColor(AnnotationKind kind, const RenderColors& colors) {
    QColor color;
    switch (kind) {
        case AnnotationKind::Comment: color = colors.annotationComment; break;
        case AnnotationKind::Todo: color = colors.annotationTodo; break;
        case AnnotationKind::Note: color = colors.annotationNote; break;
    }
    return color.isValid() ? color : colors.text;
}

}  // namespace

// =============================================================================
// The places of the annotations and their marks
// =============================================================================

QRectF EditorRenderPipeline::placeRect(const CursorPosition& position, bool afterText) const {
    if (!m_textSource || position.paragraph < 0 ||
        std::cmp_greater_equal(position.paragraph, m_textSource->paragraphCount())) {
        return {};
    }
    const auto paragraph = static_cast<size_t>(position.paragraph);
    const QTextLayout* layout = m_textSource->layout(paragraph);
    if (layout == nullptr || layout->lineCount() == 0) {
        return caretRect(position);
    }
    const QTextLine line = placeLine(*layout, position.offset, afterText);
    const double docY = m_textSource->paragraphY(paragraph) + line.y();
    return {documentToWidget(QPointF(line.cursorToX(position.offset), docY)),
            QSizeF(m_context.cursor.width, line.height() * m_context.computed.viewScale)};
}

QString EditorRenderPipeline::annotationMarkAt(const QPointF& point) const {
    const std::optional<AnnotationMarkShape> shape = annotationMarkShapeAt(point);
    return shape ? shape->mark.id : QString();
}

std::optional<AnnotationMark> EditorRenderPipeline::annotationMarkDetailsAt(
    const QPointF& point) const {
    const std::optional<AnnotationMarkShape> shape = annotationMarkShapeAt(point);
    if (!shape) {
        return std::nullopt;
    }
    return shape->mark;
}

std::vector<EditorRenderPipeline::AnnotationMarkShape> EditorRenderPipeline::annotationMarkShapes(
    size_t paragraph) const {
    std::vector<AnnotationMarkShape> shapes;
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) {
        return shapes;
    }
    const std::vector<AnnotationMark> marks = m_textSource->paragraphAnnotationMarks(paragraph);
    if (marks.empty()) {
        return shapes;
    }
    const QTextLayout* layout = m_textSource->layout(paragraph);
    if (layout == nullptr || layout->lineCount() == 0) {
        return shapes;
    }

    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paragraph);
    const double widgetY = paragraphWidgetY(paragraph);

    int samePlace = 0;  // marks before this one on the same place: they stand side by side
    const AnnotationMark* before = nullptr;
    for (const AnnotationMark& mark : marks) {
        samePlace = before != nullptr && before->offset == mark.offset ? samePlace + 1 : 0;
        before = &mark;

        // A place after text (a fragment's end) is on the line of the character before it
        const QTextLine line = placeLine(*layout, mark.offset, mark.offset > 0);
        const double height = line.ascent() * MARK_HEIGHT_SHARE * m_context.annotationMarkScale;
        const double width = height * MARK_WIDTH_RATIO;
        const double x = line.cursorToX(mark.offset) + (samePlace * width * MARK_SPACING);
        const double top = line.y() + line.ascent() + (line.descent() * MARK_GAP_SHARE);
        // On the page of its line
        const double originX = documentToWidget(QPointF(0.0, paragraphY + line.y())).x();
        const auto toWidget = [scale, originX, widgetY](double atX, double atY) {
            return QPointF(originX + (atX * scale), widgetY + (atY * scale));
        };

        AnnotationMarkShape shape;
        shape.mark = mark;
        shape.triangle << toWidget(x, top) << toWidget(x + (width / 2), top + height)
                       << toWidget(x - (width / 2), top + height);
        shape.hitArea = hitAreaOf(shape.triangle.boundingRect());
        shapes.push_back(std::move(shape));
    }
    return shapes;
}

std::optional<EditorRenderPipeline::AnnotationMarkShape>
EditorRenderPipeline::annotationMarkShapeAt(const QPointF& point) const {
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    if (count == 0) {
        return std::nullopt;
    }
    const size_t last = std::min(m_context.computed.lastVisibleParagraph, count - 1);
    for (size_t paragraph = m_context.computed.firstVisibleParagraph; paragraph <= last;
         ++paragraph) {
        // The mark drawn last (on top) first
        const std::vector<AnnotationMarkShape> shapes = annotationMarkShapes(paragraph);
        for (const AnnotationMarkShape& shape : std::views::reverse(shapes)) {
            if (shape.hitArea.contains(point)) {
                return shape;
            }
        }
    }
    return std::nullopt;
}

void EditorRenderPipeline::renderAnnotationMarks(QPainter* painter, const QRect& clipRect) const {
    if (!m_textSource) {
        return;
    }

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
        if (!paragraphRect.intersects(clipRect)) {
            continue;
        }
        painter->setOpacity(marksOpacity(static_cast<int>(paragraph)));
        for (const AnnotationMarkShape& shape : annotationMarkShapes(paragraph)) {
            painter->setBrush(annotationColor(shape.mark.kind, m_context.colors));
            painter->drawPolygon(shape.triangle);
        }
    }
    painter->restore();
}

// =============================================================================
// The marks beside the paragraphs
// =============================================================================

void EditorRenderPipeline::setParagraphMarks(std::vector<ParagraphMark> marks,
                                             const QMap<ParagraphMarkKind, QIcon>& icons,
                                             const QHash<QString, QIcon>& cardIcons) {
    m_paragraphMarks = std::move(marks);
    m_paragraphMarkIcons = icons;
    m_paragraphCardIcons = cardIcons;
    // A mark goes left of those of its paragraph before it
    m_paragraphMarkSlots.assign(m_paragraphMarks.size(), 0);
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        const auto before = std::ranges::subrange(
            m_paragraphMarks.cbegin(),
            std::next(m_paragraphMarks.cbegin(), static_cast<std::ptrdiff_t>(i)));
        m_paragraphMarkSlots[i] = static_cast<size_t>(
            std::ranges::count(before, m_paragraphMarks[i].paragraph, &ParagraphMark::paragraph));
    }
    markAllDirty();
}

std::optional<ParagraphMark> EditorRenderPipeline::paragraphMarkAt(const QPointF& point) const {
    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        const ParagraphMark& mark = m_paragraphMarks[i];
        const auto paragraph = static_cast<size_t>(std::max(mark.paragraph, 0));
        if (paragraph < first || paragraph > last) {
            continue;
        }
        const QRectF rect = paragraphMarkRect(paragraph, m_paragraphMarkSlots[i]);
        if (!rect.isEmpty() && hitAreaOf(rect).contains(point)) {
            return mark;
        }
    }
    return std::nullopt;
}

QRectF EditorRenderPipeline::paragraphMarkRect(size_t paragraph, size_t slot) const {
    if (!m_textSource || paragraph >= m_textSource->paragraphCount()) {
        return {};
    }
    const QTextLayout* layout = m_textSource->layout(paragraph);
    if (layout == nullptr || layout->lineCount() == 0) {
        return {};
    }

    // In the left margin of the line's page (mirror margins: its margin), beside the middle
    // of the paragraph's first line
    const QTextLine line = layout->lineAt(0);
    const double scale = m_context.computed.viewScale;
    const double size =
        std::max(PARAGRAPH_MARK_MINIMUM, line.height() * scale * PARAGRAPH_MARK_SHARE);
    const double lineY = m_textSource->paragraphY(paragraph) + line.y();
    // The numbers on the margin are next to the text: the mark goes left of their column, so
    // that a large first line (a heading) does not cover them
    const double besides = m_context.marginNumbers.numbering == MarginNumbering::None
                               ? documentToWidget(QPointF(0.0, lineY)).x()
                               : marginNumbersLeft(lineY);
    const double x = besides - (size * (1.0 + PARAGRAPH_MARK_GAP_SHARE)) -
                     (static_cast<double>(slot) * size * (1.0 + PARAGRAPH_MARKS_SPACING_SHARE));
    const double middle =
        paragraphWidgetY(paragraph) + ((line.y() + (line.height() / 2)) * scale);
    return {x, middle - (size / 2), size, size};
}

void EditorRenderPipeline::renderParagraphMarks(QPainter* painter, const QRect& clipRect) const {
    if (!m_textSource || m_paragraphMarks.empty()) {
        return;
    }

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const qreal ratio = painter->device() != nullptr ? painter->device()->devicePixelRatioF() : 1.0;
    painter->save();
    for (size_t i = 0; i < m_paragraphMarks.size(); ++i) {
        const ParagraphMark& mark = m_paragraphMarks[i];
        const auto paragraph = static_cast<size_t>(std::max(mark.paragraph, 0));
        if (paragraph < first || paragraph > last) {
            continue;
        }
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
    painter.setOpacity(PARAGRAPH_MARK_OPACITY * marksOpacity(mark.paragraph));
    painter.drawPixmap(rect, pixmap, QRectF(pixmap.rect()));
}

}  // namespace kalahari::editor
