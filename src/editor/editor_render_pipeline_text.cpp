// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_text.cpp
/// @brief Render pipeline: the paragraphs, the colors of their text as shown, their
///        formatting marks and what the view adds under them, and Focus dimming them

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/character_format.h>
#include <kalahari/editor/formatting_marks.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/view_modes.h>

#include <QColor>
#include <QList>
#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QTextLayout>
#include <QTextLine>
#include <Qt>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// How far left and right of its paragraph a line of a printed page may reach (document
/// units): the clip of renderPrintedPage() cuts only above and below the page's text area
constexpr double PRINTED_LINE_REACH = 1.0e6;

/// What the view adds beside the paragraphs Focus dims is dimmed as much
constexpr double DIMMED_MARK_OPACITY = 0.45;

/// The color a run of text with a color of its own is shown in, or a link without one; an
/// invalid one where it is shown in the paragraph's pen
/// @param under What is under it: its highlight as shown, else the paper
QColor shownForeground(const ColoredText& run, const RenderColors& colors, bool dimmed,
                       const QColor& under) {
    if (!run.color.isValid()) {
        if (!run.link) {
            return {};
        }
        return dimmed ? colors.inactiveText : colors.link;
    }
    QColor shown = run.color;
    if (dimmed) {
        shown = colors.inactiveText;
    } else if (isDarkPaper(colors.background)) {
        shown = lightenedForDarkPaper(run.color, under);
    }
    return shown != run.color || run.link ? shown : QColor();
}

/// How a run of colored text is shown: on dark paper the text and highlights of colors of their
/// own are lighter and darker, so the text stays readable; Focus dims colored text as the
/// rest; a link is underlined, in the link color unless it has a color of its own (the layout
/// draws the underline of a range only with its color). The format has no property where the
/// run is shown as it is.
QTextLayout::FormatRange shownColorOf(const ColoredText& run, const RenderColors& colors,
                                      bool dimmed) {
    QTextLayout::FormatRange range;
    range.start = run.start;
    range.length = run.length;
    QColor under = colors.background;
    if (run.highlight.isValid()) {
        under = isDarkPaper(colors.background) ? darkenedForDarkPaper(run.highlight, colors.text)
                                               : run.highlight;
        if (under != run.highlight) {
            range.format.setBackground(under);
        }
    }
    if (const QColor foreground = shownForeground(run, colors, dimmed, under);
        foreground.isValid()) {
        range.format.setForeground(foreground);
    }
    if (run.link) {
        range.format.setFontUnderline(true);
    }
    return range;
}

}  // namespace

void EditorRenderPipeline::renderParagraphs(QPainter* painter, const QRect& clipRect) {
    if (!m_textSource) {
        return;
    }

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const size_t count = m_textSource->paragraphCount();

    const double scale = m_context.computed.viewScale;
    for (size_t i = first; i <= last && i < count; ++i) {
        const double widgetY = paragraphWidgetY(i);
        double height = m_textSource->paragraphHeight(i) * scale;

        // Check if paragraph intersects clip rect. The lines of an image the text flows
        // around lie in its own box, which takes no room in the flow (on the next page when
        // it does not fit in the rest of its own): the paragraph reaches as far as they do.
        double top = widgetY;
        if (const QTextLayout* layout = m_textSource->layout(i);
            layout != nullptr && layout->lineCount() > 0) {
            const QTextLine lastLine = layout->lineAt(layout->lineCount() - 1);
            top += std::min(0.0, layout->lineAt(0).y() * scale);
            height = std::max(widgetY + height, widgetY + (lastLine.rect().bottom() * scale)) - top;
        }
        if (QRectF(0, top, m_context.viewportSize.width(), height).intersects(clipRect)) {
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

void EditorRenderPipeline::renderParagraph(QPainter* painter, size_t index, double widgetY,
                                           double copyShift) {
    const QTextLayout* layout = m_textSource->layout(index);
    if (layout == nullptr) {
        return;
    }

    // Focus dims every paragraph but the cursor's
    painter->setPen(isDimmed(static_cast<int>(index)) ? m_context.colors.inactiveText
                                                      : m_context.colors.text);
    const QList<QTextLayout::FormatRange> colors = shownColors(index);

    // The pages of the paragraph's lines (of the copy's)
    const RenderContext::Computed& computed = m_context.computed;
    const double paragraphY = m_textSource->paragraphY(index) + copyShift;
    const auto [firstPage, lastPage] = pagesOfLines(*layout, paragraphY);
    const double scale = computed.viewScale;
    for (int page = firstPage; page <= lastPage; ++page) {
        painter->save();
        if (firstPage != lastPage) {
            // The page's sheet, with the gap below it (pageAtDocumentY())
            const double sheetTop = pageTextTop(page) - computed.marginTop;
            const double top = documentToWidget(QPointF(0.0, sheetTop)).y();
            painter->setClipRect(
                QRectF(0.0, top, m_context.viewportSize.width(), computed.pagePitch * scale),
                Qt::IntersectClip);
        }
        // The zoom scales the painter
        painter->translate(computed.originX + (pageShiftX(page) * scale), widgetY);
        painter->scale(scale, scale);
        drawParagraphLines(painter, *layout, index, paragraphY, colors);
        painter->restore();
    }
}

std::pair<int, int> EditorRenderPipeline::pagesOfLines(const QTextLayout& layout,
                                                       double paragraphY) const {
    // A printed page: only its lines on the page, with its margins
    if (m_printedArea && m_context.pageMode.mirrorMargins) {
        return {m_printedArea->page, m_printedArea->page};
    }
    // With mirror margins a paragraph going on to a page with its text further right or left
    // is drawn once for each page, cut to the page
    if (!m_context.pageMode.mirrorMargins || m_context.viewMode != ViewMode::Page ||
        layout.lineCount() == 0) {
        return {0, 0};
    }
    return {pageAtDocumentY(paragraphY + layout.lineAt(0).y()),
            pageAtDocumentY(paragraphY + layout.lineAt(layout.lineCount() - 1).y())};
}

QList<QTextLayout::FormatRange> EditorRenderPipeline::shownColors(size_t index) const {
    // A printed page has the light paper and its links in their document's formats
    // (BookPages): the layout draws a range twice, which would put its text twice in a PDF
    // (two links where one is). The saved colors stay as they are.
    QList<QTextLayout::FormatRange> shown;
    if (m_printedArea) {
        return shown;
    }
    const bool dimmed = isDimmed(static_cast<int>(index));
    const bool darkPaper = isDarkPaper(m_context.colors.background);
    for (const ColoredText& run : m_textSource->paragraphColors(index)) {
        if (!run.link && !darkPaper && !dimmed) {
            continue;  // shown as it is
        }
        if (QTextLayout::FormatRange range = shownColorOf(run, m_context.colors, dimmed);
            range.format.propertyCount() > 0) {
            shown.append(std::move(range));
        }
    }
    return shown;
}

void EditorRenderPipeline::drawParagraphLines(QPainter* painter, const QTextLayout& layout,
                                              size_t index, double paragraphY,
                                              const QList<QTextLayout::FormatRange>& colors) {
    if (!m_printedArea) {
        layout.draw(painter, QPointF(0, 0), colors);
        m_textSource->drawListMarker(painter, index);
        return;
    }
    // A printed page only its own lines, so no text of another page hides under its clip in
    // the file; the number or bullet of a list item with the first line
    const double areaTop = m_printedArea->top;
    const double areaBottom = m_printedArea->bottom;
    const QRectF lines(-PRINTED_LINE_REACH, areaTop - paragraphY, 2 * PRINTED_LINE_REACH,
                       areaBottom - areaTop);
    layout.draw(painter, QPointF(0, 0), colors, lines);
    const double firstLine =
        layout.lineCount() > 0 ? paragraphY + layout.lineAt(0).y() : paragraphY;
    if (firstLine >= areaTop - SAME_PLACE && firstLine < areaBottom) {
        m_textSource->drawListMarker(painter, index);
    }
}

void EditorRenderPipeline::renderFormattingMarks(QPainter* painter, size_t index,
                                                 const std::vector<FormattingMark>& marks,
                                                 double widgetY) {
    if (marks.empty()) {
        return;
    }

    // In the paragraph's coordinates, zoomed as its text, each on the page of its line
    const double paragraphY = m_textSource->paragraphY(index);
    const double scale = m_context.computed.viewScale;
    painter->save();
    painter->translate(m_context.computed.originX, widgetY);
    painter->scale(scale, scale);
    painter->setPen(m_context.colors.formattingMarks);
    for (const FormattingMark& mark : marks) {
        painter->setFont(mark.font);
        const double shift = shiftAtY(paragraphY + mark.position.y());
        painter->drawText(mark.position + QPointF(shift, 0.0), QString(mark.glyph));
    }
    painter->restore();
}

void EditorRenderPipeline::setParagraphDecorator(ParagraphDecorator decorator) {
    m_paragraphDecorator = std::move(decorator);
    markAllDirty();
}

void EditorRenderPipeline::renderParagraphDecoration(QPainter* painter, size_t index,
                                                     double widgetY) {
    if (!m_paragraphDecorator) {
        return;
    }

    // In the paragraph's coordinates, zoomed as its text; faint as its marks when Focus
    // dims it
    painter->save();
    painter->translate(m_context.computed.originX, widgetY);
    painter->scale(m_context.computed.viewScale, m_context.computed.viewScale);
    painter->setOpacity(marksOpacity(static_cast<int>(index)));
    m_paragraphDecorator(painter, index);
    painter->restore();
}

bool EditorRenderPipeline::isDimmed(int paragraph) const {
    return m_context.focus && paragraph != m_cursorPosition.paragraph;
}

double EditorRenderPipeline::marksOpacity(int paragraph) const {
    return isDimmed(paragraph) ? DIMMED_MARK_OPACITY : 1.0;
}

}  // namespace kalahari::editor
