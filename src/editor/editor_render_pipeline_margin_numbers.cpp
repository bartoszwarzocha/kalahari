// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_margin_numbers.cpp
/// @brief Render pipeline: the numbers of the lines or the paragraphs on the left margin, the
///        room they take and the lines they need laid out

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/editor/view_modes.h>

#include <QFont>
#include <QFontMetricsF>
#include <QLatin1Char>
#include <QPainter>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QTextLayout>
#include <QTextLine>

#include <algorithm>
#include <cstddef>
#include <map>

namespace kalahari::editor {

namespace {

/// The numbers on the margin: their right edge this far left of the text (or half the
/// margin, when it is narrower than twice as much, but never closer than the smallest gap),
/// and their size without a valid one. A margin narrower than the numbers leaves them on the
/// desk beside the page, which has room for as many digits at least
constexpr double MARGIN_NUMBER_GAP_MM = 8.0;
constexpr double MIN_MARGIN_NUMBER_GAP_MM = 2.0;
constexpr double DEFAULT_MARGIN_NUMBER_POINTS = 8.0;
constexpr qsizetype MARGIN_NUMBER_DIGITS = 4;

}  // namespace

void EditorRenderPipeline::renderMarginNumbers(QPainter* painter, const QRect& clipRect) {
    const MarginNumbers& numbers = m_context.marginNumbers;
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    if (numbers.numbering == MarginNumbering::None || count == 0) {
        return;
    }
    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = std::min(m_context.computed.lastVisibleParagraph, count - 1);
    if (first > last) {
        return;
    }

    // The numbers go on from what is counted above the view
    m_paintedMarginFirst = first;
    m_paintedMarginBase = m_textSource->marginCountsBefore(first);

    const QFont font = marginNumberFont();
    const QFontMetricsF metrics(font);
    const int interval = std::max(1, numbers.interval);
    painter->save();
    painter->setFont(font);
    painter->setPen(numbers.color);
    std::map<int, int> pageFirstLines;
    for (size_t paragraph = first; paragraph <= last; ++paragraph) {
        if (numbers.numbering == MarginNumbering::Lines) {
            renderLineNumbers(painter, metrics, paragraph, clipRect, pageFirstLines);
        } else if (m_textSource->isNumberedParagraph(paragraph)) {
            // At the paragraph's first line
            const QTextLayout* layout = m_textSource->layout(paragraph);
            const int number = m_textSource->marginCountsBefore(paragraph).paragraphs + 1;
            if (layout != nullptr && layout->lineCount() > 0 && number % interval == 0) {
                drawMarginNumber(painter, metrics, number, m_textSource->paragraphY(paragraph),
                                 layout->lineAt(0), clipRect);
            }
        }
    }
    painter->restore();
}

void EditorRenderPipeline::renderLineNumbers(QPainter* painter, const QFontMetricsF& metrics,
                                             size_t paragraph, const QRect& clipRect,
                                             std::map<int, int>& pageFirstLines) const {
    // A paragraph whose lines are not counted (in a cell of a table) has no numbers
    const QTextLayout* layout = m_textSource->layout(paragraph);
    const int before = m_textSource->marginCountsBefore(paragraph).lines;
    if (layout == nullptr || m_textSource->marginCountsBefore(paragraph + 1).lines == before) {
        return;
    }
    const MarginNumbers& numbers = m_context.marginNumbers;
    const bool restart = numbers.restartEachPage && m_context.viewMode == ViewMode::Page;
    const int interval = std::max(1, numbers.interval);
    const double paragraphY = m_textSource->paragraphY(paragraph);
    for (int i = 0; i < layout->lineCount(); ++i) {
        const QTextLine line = layout->lineAt(i);
        int number = before + i + 1;
        if (restart) {
            const int page = pageAtDocumentY(paragraphY + line.y());
            auto it = pageFirstLines.find(page);
            if (it == pageFirstLines.end()) {
                it = pageFirstLines.emplace(page, firstLineOfPage(page)).first;
            }
            number -= it->second - 1;
        }
        if (number % interval == 0) {
            drawMarginNumber(painter, metrics, number, paragraphY, line, clipRect);
        }
    }
}

void EditorRenderPipeline::drawMarginNumber(QPainter* painter, const QFontMetricsF& metrics,
                                            int number, double paragraphY, const QTextLine& line,
                                            const QRect& clipRect) const {
    const double scale = m_context.computed.viewScale;
    const double lineY = paragraphY + line.y();
    const QPointF lineTop = documentToWidget(QPointF(0.0, lineY));
    if (lineTop.y() > clipRect.bottom() + 1.0 ||
        lineTop.y() + (line.height() * scale) < clipRect.top()) {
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
}

int EditorRenderPipeline::firstLineOfPage(int page) const {
    // The first line whose top is in the page's text area: of the paragraph at its top, or
    // of one after it (the paragraph at the top may end on the page before)
    const double top = pageTextTop(page);
    const size_t count = m_textSource->paragraphCount();
    for (size_t paragraph = std::min(m_textSource->paragraphAtY(top), count - 1);
         paragraph < count; ++paragraph) {
        const QTextLayout* layout = m_textSource->layout(paragraph);
        const double paragraphY = m_textSource->paragraphY(paragraph);
        const int before = m_textSource->marginCountsBefore(paragraph).lines;
        if (m_textSource->marginCountsBefore(paragraph + 1).lines == before) {
            continue;  // its lines are not counted (in a cell of a table)
        }
        for (int i = 0; layout != nullptr && i < layout->lineCount(); ++i) {
            if (paragraphY + layout->lineAt(i).y() >= top - SAME_PLACE) {
                return before + i + 1;
            }
        }
    }
    return m_textSource->marginCountsBefore(count).lines + 1;
}

int EditorRenderPipeline::largestMarginNumber() const {
    const size_t count = m_textSource ? m_textSource->paragraphCount() : 0;
    const MarginCounts all = count > 0 ? m_textSource->marginCountsBefore(count) : MarginCounts{};
    return m_context.marginNumbers.numbering == MarginNumbering::Lines ? all.lines
                                                                       : all.paragraphs;
}

QFont EditorRenderPipeline::marginNumberFont() const {
    const MarginNumbers& numbers = m_context.marginNumbers;
    QFont font(numbers.fontFamily);
    font.setPointSizeF(numbers.pointSize > 0.0 ? numbers.pointSize : DEFAULT_MARGIN_NUMBER_POINTS);
    return font;
}

double EditorRenderPipeline::marginNumberGap(int page) const {
    return marginNumberGapFor(m_context.computed.marginLeft + pageShiftX(page));
}

double EditorRenderPipeline::marginNumberGapFor(double margin) const {
    const double mm = m_context.computed.mmToPixels;
    return std::max(MIN_MARGIN_NUMBER_GAP_MM * mm, std::min(MARGIN_NUMBER_GAP_MM * mm, margin / 2));
}

double EditorRenderPipeline::marginNumbersRoom() const {
    if (m_context.marginNumbers.numbering == MarginNumbering::None) {
        return 0.0;
    }
    // The widest number: as many digits as the text has, MARGIN_NUMBER_DIGITS at least
    const qsizetype digits =
        std::max(MARGIN_NUMBER_DIGITS, QString::number(largestMarginNumber()).size());
    const double width =
        QFontMetricsF(marginNumberFont()).horizontalAdvance(QString(digits, QLatin1Char('8')));
    // The narrowest left margin: with mirror margins every other page has the right one
    const RenderContext::Computed& computed = m_context.computed;
    const double margin = m_context.viewMode == ViewMode::Page && m_context.pageMode.mirrorMargins
                              ? std::min(computed.marginLeft, computed.marginRight)
                              : computed.marginLeft;
    return std::max(0.0, marginNumberGapFor(margin) + width - margin);
}

double EditorRenderPipeline::marginNumbersLeft(double documentY) const {
    const double textLeft = documentToWidget(QPointF(0.0, documentY)).x();
    const QString widest = QString::number(std::max(1, largestMarginNumber()));
    const double width = QFontMetricsF(marginNumberFont()).horizontalAdvance(widest);
    return textLeft -
           ((marginNumberGap(pageAtDocumentY(documentY)) + width) * m_context.computed.viewScale);
}

bool EditorRenderPipeline::marginNumbersOutdated() const {
    const MarginNumbering numbering = m_context.marginNumbers.numbering;
    if (numbering == MarginNumbering::None || !m_textSource ||
        m_paintedMarginFirst >= m_textSource->paragraphCount()) {
        return false;
    }
    // Only the lines are estimated: the paragraphs with text are known without the layout
    const MarginCounts counts = m_textSource->marginCountsBefore(m_paintedMarginFirst);
    return numbering == MarginNumbering::Lines
               ? counts.lines != m_paintedMarginBase.lines
               : counts.paragraphs != m_paintedMarginBase.paragraphs;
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

}  // namespace kalahari::editor
