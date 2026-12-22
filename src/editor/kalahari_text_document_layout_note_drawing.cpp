// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_note_drawing.cpp
/// @brief KalahariTextDocumentLayout: the notes drawn – under their paragraphs (the continuous
///        views) and at the bottom of the pages (page flow), with the marks of their texts

#include "kalahari/editor/detail/layout_flow_internal.h"
#include "kalahari/editor/detail/layout_notes_internal.h"
#include "kalahari/editor/editor_types.h"
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/text_highlight.h>

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTextLine>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace kalahari::editor {

namespace {

/// The short line above the notes: this share of the text's width
constexpr qreal NOTE_SEPARATOR_SHARE = 1.0 / 3.0;

/// A clip as wide as anything a note's lines may take
constexpr qreal NOTE_CLIP_WIDTH = 10000.0;

/// @brief A mark of a note's text drawn: a background under the text, or a wave over it
struct NoteMark {
    int start = 0;  ///< In the note's text (noteText())
    int length = 0;
    QColor color;
    bool wave = false;
};

/// @brief The color a highlight of a note's text is drawn in: the backgrounds of the matches
///        under the text (not @p waves), the waves of the issues over it; invalid: not now
QColor markColorOf(HighlightKind kind, const KalahariTextDocumentLayout::NoteColors& colors,
                   bool waves) {
    switch (kind) {
    case HighlightKind::SearchMatch:
        return waves ? QColor() : colors.searchMatch;
    case HighlightKind::CurrentSearchMatch:
        return waves ? QColor() : colors.currentMatch;
    case HighlightKind::Spelling:
        return waves ? colors.spelling : QColor();
    case HighlightKind::Grammar:
        return waves ? colors.grammar : QColor();
    case HighlightKind::BookRule:
        return waves ? colors.bookRule : QColor();
    default:
        return {};
    }
}

/// @brief The marks of the text of the note @p id drawn now: the backgrounds, the selection
///        over them as in the text; or the waves
std::vector<NoteMark> noteMarksOf(const QString& id,
                                  const KalahariTextDocumentLayout::NoteColors& colors,
                                  bool waves) {
    std::vector<NoteMark> marks;
    if (colors.marks != nullptr) {
        if (const auto found = colors.marks->constFind(id); found != colors.marks->cend()) {
            for (const TextHighlight& mark : *found) {
                const QColor color = markColorOf(mark.kind, colors, waves);
                if (color.isValid() && mark.length > 0) {
                    marks.push_back({.start = mark.start, .length = mark.length, .color = color, .wave = waves});
                }
            }
        }
    }
    if (!waves && colors.selected && colors.selected->id == id && colors.selection.isValid()) {
        marks.push_back({.start = colors.selected->start, .length = colors.selected->length, .color = colors.selection, .wave = false});
    }
    return marks;
}

/// @brief Draw the part of a mark in a line, the characters [from, to) of its layout, the line
///        @p shift down
void drawMarkInLine(QPainter* painter, const QTextLine& line, int from, int to, qreal shift,
                    const NoteMark& mark) {
    const int start = std::max(from, line.textStart());
    const int end = std::min(to, line.textStart() + line.textLength());
    if (start >= end) {
        return;
    }
    const qreal x1 = std::min(line.cursorToX(start), line.cursorToX(end));
    const qreal x2 = std::max(line.cursorToX(start), line.cursorToX(end));
    if (!mark.wave) {
        painter->fillRect(QRectF(x1, line.y() + shift, x2 - x1, line.height()), mark.color);
        return;
    }
    // A wave under the baseline, as under the text's words
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(QPen(mark.color, 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(issueWave(x1, x2, line.y() + shift + line.ascent(), WAVE_AMPLITUDE));
    painter->restore();
}

}  // namespace

void KalahariTextDocumentLayout::drawNoteSeparator(QPainter* painter, qreal top, bool continued,
                                                   const NoteColors& colors) const {
    const qreal width = wrapWidth();
    const qreal length = continued ? width : std::round(width * NOTE_SEPARATOR_SHARE);
    const qreal y = top + std::round(noteSeparatorRoom() / 2.0) + 0.5;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    QPen pen(colors.line.isValid() ? colors.line : colors.text, 1.0);
    pen.setCapStyle(Qt::FlatCap);
    painter->setPen(pen);
    painter->drawLine(QPointF(0.0, y), QPointF(length, y));
    painter->restore();
}

void KalahariTextDocumentLayout::drawNoteLines(QPainter* painter, size_t note, size_t first,
                                               size_t last, qreal top,
                                               const NoteColors& colors) const {
    const NoteBox& box = noteBox(note);
    last = std::min(last, box.lines.size());
    if (first >= last) {
        return;
    }
    // Only the lines of the part: the clip holds them whole and none of their neighbours
    const qreal shift = top - box.lines[first].top;
    const QRectF clip(-NOTE_CLIP_WIDTH, top + 0.5, 3.0 * NOTE_CLIP_WIDTH,
                      std::max<qreal>(0.0, box.heightOf(first, last) - 1.0));
    painter->save();
    painter->setClipRect(clip, Qt::IntersectClip);
    drawNoteMarks(painter, note, first, last, shift, colors, false);
    painter->setPen(colors.text);
    for (size_t p = box.lines[first].paragraph; p <= box.lines[last - 1].paragraph; ++p) {
        const NoteBox::Paragraph& paragraph = box.paragraphs[p];
        QList<QTextLayout::FormatRange> links = paragraph.links;
        for (QTextLayout::FormatRange& link : links) {
            link.format = QTextCharFormat();
            link.format.setForeground(colors.link.isValid() ? colors.link : colors.text);
            link.format.setFontUnderline(true);
        }
        paragraph.layout->draw(painter, QPointF(0.0, shift), links, clip);
    }
    drawNoteMarks(painter, note, first, last, shift, colors, true);
    painter->restore();
}

void KalahariTextDocumentLayout::drawNoteMarks(QPainter* painter, size_t note, size_t first,
                                               size_t last, qreal shift,
                                               const NoteColors& colors, bool waves) const {
    // Only this text's notes have marks
    const auto [id, elementId] = noteKey(note);
    if (!elementId.isEmpty()) {
        return;
    }
    const NoteBox& box = noteBox(note);
    for (const NoteMark& mark : noteMarksOf(id, colors, waves)) {
        // Line by line, in the lines drawn of the paragraphs it is in
        size_t line = 0;  // the first of each paragraph among the note's lines
        for (const NoteBox::Paragraph& paragraph : box.paragraphs) {
            const auto lines = static_cast<size_t>(paragraph.layout->lineCount());
            const int from = std::max(mark.start, paragraph.noteStart) - paragraph.noteStart;
            const int to = std::min(mark.start + mark.length,
                                    paragraph.noteStart + paragraph.length) -
                           paragraph.noteStart;
            const size_t end = std::min(line + lines, last);
            for (size_t k = std::max(line, first); from < to && k < end; ++k) {
                drawMarkInLine(painter, paragraph.layout->lineAt(static_cast<int>(k - line)),
                               paragraph.textStart + from, paragraph.textStart + to, shift, mark);
            }
            line += lines;
        }
    }
}

void KalahariTextDocumentLayout::drawNotesBelow(QPainter* painter, const QTextBlock& block,
                                                const NoteColors& colors) const {
    if (painter == nullptr || notesBelow(block.blockNumber()) <= 0.0) {
        return;
    }
    drawNoteParts(painter, notePartsUnder(block, 0.0), colors);
}

void KalahariTextDocumentLayout::drawPageNotes(QPainter* painter, int page,
                                               const NoteColors& colors) const {
    if (painter == nullptr || !m_pageFlow.enabled || page < 0) {
        return;
    }
    updateBlockPositions();

    // The footnotes at the bottom of the text area
    drawNoteParts(painter, pageNoteParts(static_cast<size_t>(page), 0.0), colors);

    // The endnotes placed on it, each note's lines on the page together
    const qreal pageTop = page * m_pageFlow.pitch;
    const qreal pageBottom = pageTop + m_pageFlow.textHeight;
    const auto onPage = [pageTop, pageBottom](qreal top) {
        return top >= pageTop - FLOW_EPSILON && top < pageBottom;
    };
    if (onPage(m_endnotesTop)) {
        drawNoteSeparator(painter, m_endnotesTop - pageTop, false, colors);
    }
    for (const NotePart& part : endnoteParts()) {
        if (onPage(part.top)) {
            drawNoteLines(painter, part.note, part.first, part.last, part.top - pageTop, colors);
        }
    }
}

void KalahariTextDocumentLayout::drawNoteParts(QPainter* painter,
                                               const std::vector<NotePart>& parts,
                                               const NoteColors& colors) const {
    for (const NotePart& part : parts) {
        if (part.separated) {
            drawNoteSeparator(painter, part.top - noteSeparatorRoom(), part.continued, colors);
        }
        drawNoteLines(painter, part.note, part.first, part.last, part.top, colors);
    }
}

}  // namespace kalahari::editor
