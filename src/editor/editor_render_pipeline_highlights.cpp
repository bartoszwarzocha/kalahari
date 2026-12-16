// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline_highlights.cpp
/// @brief Render pipeline: ranges of the text and what the view shows on them, the checks'
///        waves, the search matches, the word read aloud, the repeated words, the fragment of
///        a card and the fragments linked to the points

#include <kalahari/editor/editor_render_pipeline.h>

#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_source_adapter.h>

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QTextLayout>
#include <QTextLine>
#include <Qt>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// How opaque the background of a repeated word is, and of one chosen in the Repetitions
/// panel: the text stays readable on a light and a dark paper
constexpr float REPETITION_ALPHA = 0.3F;
constexpr float CURRENT_REPETITION_ALPHA = 0.45F;

/// The frame of the words of the repetition chosen in the panel: its line (at least
/// MIN_REPETITION_FRAME_WIDTH pixels of the screen) and the radius of its corners, in pixels at
/// zoom 100%
constexpr double REPETITION_FRAME_WIDTH = 2.0;
constexpr double MIN_REPETITION_FRAME_WIDTH = 1.5;
constexpr double REPETITION_FRAME_RADIUS = 2.0;

/// The wave under a word: how far it goes up and down from its middle, in pixels at zoom 100%
constexpr double WAVE_AMPLITUDE = 1.5;

/// The line along the bottom of a fragment shown in a color, in pixels at zoom 100%
constexpr double FRAGMENT_LINE_WIDTH = 2.0;

/// The bars of the fragments linked to the points, on the left margin (points of the view):
/// the gap between the text and the first bar, the width of a bar and the room of each lane
constexpr double POINT_BAR_GAP = 3.0;
constexpr double POINT_BAR_WIDTH = 2.5;
constexpr double POINT_BAR_STEP = 4.5;

}  // namespace

// =============================================================================
// Ranges of the text
// =============================================================================

std::vector<EditorRenderPipeline::TextPart> EditorRenderPipeline::visibleParts(
    const CursorPosition& start, const CursorPosition& end) const {
    std::vector<TextPart> parts;
    if (!m_textSource) {
        return parts;
    }
    const size_t count = m_textSource->paragraphCount();
    const int first =
        std::max(start.paragraph, static_cast<int>(m_context.computed.firstVisibleParagraph));
    const int last =
        std::min(end.paragraph, static_cast<int>(m_context.computed.lastVisibleParagraph));
    for (int paragraph = first; paragraph <= last && std::cmp_less(paragraph, count);
         ++paragraph) {
        const auto index = static_cast<size_t>(paragraph);
        const auto length = static_cast<int>(m_textSource->paragraphText(index).length());
        const int from = paragraph == start.paragraph ? start.offset : 0;
        const int to = paragraph == end.paragraph ? std::min(end.offset, length) : length;
        if (from < to) {
            parts.push_back({.paragraph = index, .start = from, .end = to});
        }
    }
    return parts;
}

std::vector<EditorRenderPipeline::LinePiece> EditorRenderPipeline::linePieces(
    size_t paraIndex, int startOffset, int endOffset) const {
    std::vector<LinePiece> pieces;
    const QTextLayout* layout = m_textSource ? m_textSource->layout(paraIndex) : nullptr;
    if (layout == nullptr) {
        return pieces;
    }

    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(paraIndex);
    const double widgetY = paragraphWidgetY(paraIndex);
    for (int i = 0; i < layout->lineCount(); ++i) {
        const QTextLine line = layout->lineAt(i);
        const int lineStart = line.textStart();
        const int lineEnd = lineStart + line.textLength();
        if (startOffset >= lineEnd || endOffset <= lineStart) {
            continue;
        }
        const qreal from = line.cursorToX(std::max(startOffset, lineStart));
        const qreal to = line.cursorToX(std::min(endOffset, lineEnd));
        // On the page of the line
        const double originX = documentToWidget(QPointF(0.0, paragraphY + line.y())).x();
        const double left = originX + (std::min(from, to) * scale);
        const double right = originX + (std::max(from, to) * scale);
        pieces.push_back({.line = line,
                          .rect = QRectF(left, widgetY + (line.y() * scale), right - left,
                                         line.height() * scale)});
    }
    return pieces;
}

void EditorRenderPipeline::fillTextRange(QPainter* painter, size_t paraIndex, int startOffset,
                                         int endOffset, const QColor& color,
                                         bool lineBoxes) const {
    const double scale = m_context.computed.viewScale;
    const double widgetY = paragraphWidgetY(paraIndex);
    for (const LinePiece& piece : linePieces(paraIndex, startOffset, endOffset)) {
        QRectF band = piece.rect;
        if (lineBoxes) {
            const QRectF box = lineBox(paraIndex, piece.line);
            band.setTop(widgetY + (box.y() * scale));
            band.setHeight(box.height() * scale);
        }
        painter->fillRect(band, color);
    }
}

// =============================================================================
// The highlights
// =============================================================================

std::vector<EditorRenderPipeline::ParagraphHighlight> EditorRenderPipeline::visibleHighlights(
    const QRect& clipRect) const {
    std::vector<ParagraphHighlight> highlights;
    if (!m_textSource) {
        return highlights;
    }

    const size_t first = m_context.computed.firstVisibleParagraph;
    const size_t last = m_context.computed.lastVisibleParagraph;
    const size_t count = m_textSource->paragraphCount();

    // Check results of the paragraphs in the clip rect (a cursor blink repaints one line)
    const double scale = m_context.computed.viewScale;
    for (size_t paragraph = first; paragraph <= last && paragraph < count; ++paragraph) {
        const QRectF paragraphRect(0.0, paragraphWidgetY(paragraph), m_context.viewportSize.width(),
                                   m_textSource->paragraphHeight(paragraph) * scale);
        if (!paragraphRect.intersects(clipRect)) {
            continue;
        }
        for (const TextHighlight& highlight : m_textSource->paragraphHighlights(paragraph)) {
            highlights.emplace_back(paragraph, highlight);
        }
    }

    addSearchMatches(highlights);

    if (m_spokenWord && m_spokenWord->first >= first && m_spokenWord->first <= last &&
        m_spokenWord->first < count) {
        highlights.push_back(*m_spokenWord);
    }

    // The repeated words, sorted by paragraph
    const auto firstRepetition = std::ranges::lower_bound(m_repetitions, first, {},
                                                          &ParagraphHighlight::first);
    for (auto it = firstRepetition; it != m_repetitions.end() && it->first <= last; ++it) {
        if (it->first < count) {
            highlights.push_back(*it);
        }
    }
    return highlights;
}

void EditorRenderPipeline::addSearchMatches(std::vector<ParagraphHighlight>& highlights) const {
    if (m_searchEngine == nullptr || !m_searchEngine->isActive()) {
        return;
    }
    // They are sorted by position, so the ones in the visible paragraphs are found by binary
    // search instead of measuring all
    const auto first = static_cast<int>(m_context.computed.firstVisibleParagraph);
    const auto last = static_cast<int>(m_context.computed.lastVisibleParagraph);
    const auto& matches = m_searchEngine->matches();
    const int current = m_searchEngine->currentMatchIndex();
    const auto firstMatch = std::ranges::lower_bound(matches, first, {}, &SearchMatch::paragraph);
    for (auto it = firstMatch; it != matches.end() && it->paragraph <= last; ++it) {
        if (it->inNote()) {
            continue;  // in the text of a note: drawn with it (BookEditor's note marks)
        }
        // A match is within one paragraph, but may wrap onto the next line
        const HighlightKind kind = std::distance(matches.begin(), it) == current
                                       ? HighlightKind::CurrentSearchMatch
                                       : HighlightKind::SearchMatch;
        highlights.emplace_back(static_cast<size_t>(it->paragraph),
                                TextHighlight{.start = it->paragraphOffset,
                                              .length = static_cast<int>(it->length),
                                              .kind = kind});
    }
}

void EditorRenderPipeline::renderHighlightBackgrounds(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) const {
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
                      color, false);
    }
}

void EditorRenderPipeline::renderFieldBackgrounds(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) const {
    const RenderColors& colors = m_context.colors;
    for (const auto& [paragraph, highlight] : highlights) {
        if (highlight.kind != HighlightKind::Field &&
            highlight.kind != HighlightKind::BrokenField) {
            continue;
        }
        // The text's height of its line, as the paper of a form's field
        fillTextRange(painter, paragraph, highlight.start, highlight.start + highlight.length,
                      highlight.kind == HighlightKind::Field ? colors.field : colors.brokenField,
                      false);
    }
}

void EditorRenderPipeline::renderHighlightMarks(
    QPainter* painter, const std::vector<ParagraphHighlight>& highlights) const {
    const RenderColors& colors = m_context.colors;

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
            case HighlightKind::CurrentRepetition:
                markRepetition(painter, paragraph, highlight);
                break;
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

void EditorRenderPipeline::markRepetition(QPainter* painter, size_t paragraph,
                                          const TextHighlight& range) const {
    if (m_repetitionStyle == RepetitionMarkStyle::Wave) {
        drawWave(painter, paragraph, range, m_context.colors.repetition);
    }
    if (range.kind != HighlightKind::CurrentRepetition) {
        return;
    }
    // The words of the repetition chosen in the panel: framed, line by line
    const double scale = m_context.computed.viewScale;
    const double radius = REPETITION_FRAME_RADIUS * scale;
    painter->setPen(QPen(m_context.colors.repetition,
                         std::max(MIN_REPETITION_FRAME_WIDTH, REPETITION_FRAME_WIDTH * scale)));
    painter->setBrush(Qt::NoBrush);
    for (const LinePiece& piece : linePieces(paragraph, range.start, range.start + range.length)) {
        painter->drawRoundedRect(piece.rect, radius, radius);
    }
}

void EditorRenderPipeline::drawWave(QPainter* painter, size_t paragraph,
                                    const TextHighlight& range, const QColor& color) const {
    const std::vector<LinePiece> pieces =
        linePieces(paragraph, range.start, range.start + range.length);
    if (pieces.empty()) {
        return;
    }

    // A wave under the baseline
    const double scale = m_context.computed.viewScale;
    const double amplitude = std::max(1.0, WAVE_AMPLITUDE * scale);
    const double step = 2 * amplitude;
    painter->setPen(QPen(color, std::max(1.0, scale)));
    painter->setBrush(Qt::NoBrush);
    for (const LinePiece& piece : pieces) {
        const double left = piece.rect.left();
        const double right = piece.rect.right();
        const double y = piece.rect.top() + (piece.line.ascent() * scale) + amplitude + 1.0;
        QPainterPath wave(QPointF(left, y));
        const auto steps = static_cast<int>(std::ceil((right - left) / step));
        for (int i = 1; i <= steps; ++i) {
            wave.lineTo(QPointF(std::min(left + (i * step), right),
                                i % 2 == 1 ? y - amplitude : y + amplitude));
        }
        painter->drawPath(wave);
    }
}

// =============================================================================
// The word read aloud, the repeated words
// =============================================================================

void EditorRenderPipeline::setSpokenWord(int paragraph, int offset, int length) {
    std::optional<ParagraphHighlight> word;
    if (paragraph >= 0 && length > 0) {
        word = ParagraphHighlight{
            static_cast<size_t>(paragraph),
            TextHighlight{.start = offset, .length = length, .kind = HighlightKind::SpokenWord}};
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
                TextHighlight{.start = mark.start,
                              .length = mark.length,
                              .kind = mark.current ? HighlightKind::CurrentRepetition
                                                   : HighlightKind::Repetition});
        }
    }
    // By paragraph: the ones in view are found by binary search
    std::ranges::stable_sort(repetitions, {}, &ParagraphHighlight::first);
    if (repetitions == m_repetitions && style == m_repetitionStyle) {
        return;
    }
    m_repetitions = std::move(repetitions);
    m_repetitionStyle = style;
    markAllDirty();
}

// =============================================================================
// The fragment of a card, the fragments of the points
// =============================================================================

void EditorRenderPipeline::setFragmentHighlight(
    const std::optional<FragmentHighlight>& highlight) {
    if (m_fragmentHighlight == highlight) {
        return;
    }
    m_fragmentHighlight = highlight;
    markAllDirty();
}

void EditorRenderPipeline::renderFragmentHighlight(QPainter* painter) const {
    if (!m_fragmentHighlight) {
        return;
    }

    // The text's height of each line, with the line along its bottom
    const FragmentHighlight& fragment = *m_fragmentHighlight;
    const double lineWidth = std::max(1.0, FRAGMENT_LINE_WIDTH * m_context.computed.viewScale);
    for (const TextPart& part : visibleParts(fragment.start, fragment.end)) {
        for (const LinePiece& piece : linePieces(part.paragraph, part.start, part.end)) {
            const QRectF& band = piece.rect;
            painter->fillRect(band, fragment.fill);
            painter->fillRect(QRectF(band.left(), band.bottom() - lineWidth, band.width(),
                                     lineWidth),
                              fragment.line);
        }
    }
}

void EditorRenderPipeline::setPointMarks(std::vector<PointMark> marks) {
    if (m_pointMarks == marks) {
        return;
    }
    m_pointMarks = std::move(marks);
    markAllDirty();
}

void EditorRenderPipeline::renderPointMarks(QPainter* painter) const {
    for (const PointMark& mark : m_pointMarks) {
        for (const TextPart& part : visibleParts(mark.start, mark.end)) {
            if (mark.fill.isValid()) {
                fillTextRange(painter, part.paragraph, part.start, part.end, mark.fill, false);
            }
            if (mark.bar.isValid()) {
                renderPointBars(painter, mark, part);
            }
        }
    }
}

void EditorRenderPipeline::renderPointBars(QPainter* painter, const PointMark& mark,
                                           const TextPart& part) const {
    const double scale = m_context.computed.viewScale;
    const double paragraphY = m_textSource->paragraphY(part.paragraph);
    const double width = std::max(1.0, POINT_BAR_WIDTH * scale);
    for (const LinePiece& piece : linePieces(part.paragraph, part.start, part.end)) {
        const double textLeft = documentToWidget(QPointF(0.0, paragraphY + piece.line.y())).x();
        const double right = textLeft - ((POINT_BAR_GAP + (mark.lane * POINT_BAR_STEP)) * scale);
        painter->fillRect(QRectF(right - width, piece.rect.top(), width, piece.rect.height()),
                          mark.bar);
    }
}

}  // namespace kalahari::editor
