// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_text_document_layout_notes.cpp
/// @brief KalahariTextDocumentLayout: the notes - their numbers in the text, their texts under
///        their paragraphs (the continuous views) and at the bottom of the pages (page flow)

#include "kalahari/editor/detail/layout_flow_internal.h"
#include "kalahari/editor/detail/layout_notes_internal.h"
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_tables.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QTextDocument>
#include <QTextLine>
#include <QTextOption>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The room of the line above the notes, the gap under the notes of a paragraph and the gap
/// above the endnotes, in lines of the notes
constexpr qreal NOTE_SEPARATOR_LINES = 0.8;
constexpr qreal NOTE_BOTTOM_GAP_LINES = 0.5;
constexpr qreal ENDNOTES_GAP_LINES = 1.0;

/// Between a note's number and its text
constexpr QChar NOTE_NUMBER_GAP(0x00A0);

/// @brief What the box of a note is laid out from
struct NoteSource {
    QString key;  ///< Its key in the cache: a note of this text by its id, an endnote of
                  ///< another one by that text's and its own (ids of texts may meet)
    NoteKind kind = NoteKind::Endnote;
    QString number;
    QString content;
};

/// @brief The note @p index of a text's notes, or past them of the book's other endnotes
NoteSource noteSourceOf(const FootnoteNumbers& numbers, const FootnoteContext& context,
                        size_t index) {
    const size_t own = numbers.notes().size();
    if (index < own) {
        const Footnote& note = numbers.notes()[index].note;
        return {.key = note.id, .kind = note.kind, .number = numbers.number(index),
                .content = note.content};
    }
    const BookEndnote& other = context.otherEndnotes.at(index - own);
    return {.key = other.elementId + QLatin1Char('\x1f') + other.id,
            .kind = NoteKind::Endnote,
            .number = other.number,
            .content = other.content};
}

/// @brief What a note's box shows: its kind, number, width and text
QString noteSignature(const NoteSource& source, qreal width) {
    return (source.kind == NoteKind::Endnote ? QStringLiteral("e") : QStringLiteral("f")) +
           source.number + QLatin1Char('\x1f') + QString::number(width) + QLatin1Char('\x1f') +
           source.content;
}

/// @brief A paragraph of a note as its box shows it
struct ShownParagraph {
    QString text;
    QList<QTextLayout::FormatRange> formats;
    QList<QTextLayout::FormatRange> links;  ///< The ranges of its links
    int textStart = 0;  ///< Where the note's text starts (after the number)
    int length = 0;     ///< Its characters of the note's text
};

/// @brief Append a text without its objects (a note has none)
/// @return Where each of its characters went among those appended, and at its end their count
std::vector<int> appendWithoutObjects(QString& to, const QString& text) {
    std::vector<int> shownAt(static_cast<size_t>(text.size()) + 1, 0);
    int kept = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        shownAt[static_cast<size_t>(i)] = kept;
        if (text.at(i) != QChar::ObjectReplacementCharacter) {
            to += text.at(i);
            ++kept;
        }
    }
    shownAt.back() = kept;
    return shownAt;
}

/// @brief A run of a format where its characters went (appendWithoutObjects()), from @p offset
QTextLayout::FormatRange shownRange(const FormatRun& run, const std::vector<int>& shownAt,
                                    int offset) {
    const size_t end = std::min(run.end, shownAt.size() - 1);
    const size_t start = std::min(run.start, end);
    QTextLayout::FormatRange range;
    range.start = offset + shownAt[start];
    range.length = shownAt[end] - shownAt[start];
    range.format = run.format;
    return range;
}

/// @brief A paragraph of a note: the number in front of the first one (@p first), raised; the
///        text without objects, each format where its characters went
ShownParagraph shownParagraph(const NoteParagraph& paragraph, const QString& number, bool first) {
    ShownParagraph shown;
    if (first) {
        shown.text = number + NOTE_NUMBER_GAP;
        QTextLayout::FormatRange raised;
        raised.start = 0;
        raised.length = static_cast<int>(number.size());
        raised.format.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        shown.formats.append(raised);
    }
    shown.textStart = static_cast<int>(shown.text.size());
    const std::vector<int> shownAt = appendWithoutObjects(shown.text, paragraph.text);
    shown.length = shownAt.back();
    for (const FormatRun& run : paragraph.formats) {
        const QTextLayout::FormatRange range = shownRange(run, shownAt, shown.textStart);
        if (range.length <= 0) {
            continue;
        }
        shown.formats.append(range);
        if (!linkAddressOf(run.format).isEmpty()) {
            shown.links.append(range);
        }
    }
    return shown;
}

}  // namespace

size_t KalahariTextDocumentLayout::NoteBox::linesFitting(size_t first, qreal room) const {
    size_t end = first;
    while (end < lines.size() && heightOf(first, end + 1) <= room + FLOW_EPSILON) {
        ++end;
    }
    return end;
}

// =============================================================================
// The texts of the notes
// =============================================================================

const KalahariTextDocumentLayout::BlockMetrics& KalahariTextDocumentLayout::noteMetrics() const {
    const ParagraphStyle& style = m_styles.shownStyle(QLatin1String(FOOTNOTE_STYLE_ID));
    auto it = m_styleMetrics.find(style.id);
    if (it == m_styleMetrics.end()) {
        it = m_styleMetrics.emplace(style.id, styleMetrics(style)).first;
    }
    return it->second;
}

qreal KalahariTextDocumentLayout::noteSeparatorRoom() const {
    return std::round(noteMetrics().estimatedLineHeight * NOTE_SEPARATOR_LINES);
}

qreal KalahariTextDocumentLayout::noteBottomGap() const {
    return std::round(noteMetrics().estimatedLineHeight * NOTE_BOTTOM_GAP_LINES);
}

qreal KalahariTextDocumentLayout::endnotesGap() const {
    return std::round(noteMetrics().estimatedLineHeight * ENDNOTES_GAP_LINES);
}

const KalahariTextDocumentLayout::NoteBox& KalahariTextDocumentLayout::noteBox(size_t index) const {
    const NoteSource source = noteSourceOf(footnoteNumbers(), m_footnoteContext, index);
    const qreal width = wrapWidth();
    const QString signature = noteSignature(source, width);
    std::unique_ptr<NoteBox>& slot = m_noteBoxes[source.key];
    if (slot && slot->signature == signature) {
        return *slot;
    }
    slot = std::make_unique<NoteBox>();
    slot->signature = signature;
    layOutNoteBox(*slot, source.number, source.content, width);
    return *slot;
}

void KalahariTextDocumentLayout::layOutNoteBox(NoteBox& box, const QString& number,
                                               const QString& content, qreal width) const {
    // In the style Footnote: its font over the document's, its line spacing and margins
    const BlockMetrics& metrics = noteMetrics();
    QTextCharFormat base;
    base.setFont(document()->defaultFont());
    base.merge(metrics.charFormat);
    const QFont font = base.font();
    const qreal lineWidth = std::max<qreal>(1.0, width - metrics.leftMargin - metrics.rightMargin);
    QTextOption option;
    option.setAlignment(metrics.alignment);
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setUseDesignMetrics(true);

    const std::vector<NoteParagraph> paragraphs = noteParagraphs(content);
    qreal y = 0.0;
    int noteStart = 0;
    for (size_t p = 0; p < paragraphs.size(); ++p) {
        const ShownParagraph shown = shownParagraph(paragraphs[p], number, p == 0);
        NoteBox::Paragraph paragraph;
        paragraph.links = shown.links;
        paragraph.textStart = shown.textStart;
        paragraph.noteStart = noteStart;
        paragraph.length = shown.length;
        noteStart += shown.length + 1;  // the paragraph's end: '\n' in noteText()

        paragraph.layout = std::make_unique<QTextLayout>(shown.text, font);
        QTextLayout& layout = *paragraph.layout;
        layout.setTextOption(option);
        layout.setFormats(shown.formats);
        layout.setCacheEnabled(true);
        const bool empty = shown.text.isEmpty();
        layout.beginLayout();
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(lineWidth);
            line.setPosition(QPointF(metrics.leftMargin, y + lineTopInBox(line, metrics, empty)));
            const qreal height = lineBoxHeight(line, metrics, empty);
            box.lines.push_back({.paragraph = p, .top = y, .height = height});
            y += height;
        }
        layout.endLayout();
        if (p + 1 < paragraphs.size()) {
            y += metrics.spaceAfter;
        }
        box.paragraphs.push_back(std::move(paragraph));
    }
    box.height = box.heightOf(0, box.lines.size());
}

// =============================================================================
// Where the notes are
// =============================================================================

std::optional<KalahariTextDocumentLayout::NoteArea> KalahariTextDocumentLayout::noteAreaAt(
    const QPointF& point) const {
    if (footnoteNumbers().notes().empty() && m_footnoteContext.otherEndnotes.empty()) {
        return std::nullopt;
    }
    const qreal width = wrapWidth();
    if (point.x() < 0.0 || point.x() > width) {
        return std::nullopt;
    }
    for (const NotePart& part : notePartsAt(point.y())) {
        if (point.y() >= part.top && point.y() < part.top + part.height) {
            const auto [id, elementId] = noteKey(part.note);
            return NoteArea{.id = id,
                            .rect = QRectF(0.0, part.top, width, part.height),
                            .elementId = elementId,
                            .firstLine = part.first};
        }
    }
    return std::nullopt;
}

std::vector<KalahariTextDocumentLayout::NotePart> KalahariTextDocumentLayout::notePartsAt(
    qreal y) const {
    if (m_pageFlow.enabled) {
        updateBlockPositions();
        const qreal pitch = m_pageFlow.pitch;
        const int page = static_cast<int>(std::floor(y / pitch));
        const qreal pageTop = page * pitch;
        if (page < 0 || y >= pageTop + m_pageFlow.textHeight) {
            return {};
        }
        std::vector<NotePart> parts = pageNoteParts(static_cast<size_t>(page), pageTop);
        const std::vector<NotePart> endnotes = endnoteParts();
        parts.insert(parts.end(), endnotes.begin(), endnotes.end());
        return parts;
    }
    // The continuous views: in the room under the block
    const int number = blockNumberAtY(y);
    const QTextBlock block = document()->findBlockByNumber(number);
    if (!block.isValid() || notesBelow(number) <= 0.0) {
        return {};
    }
    return notePartsUnder(block, blockY(number));
}

std::vector<KalahariTextDocumentLayout::NotePart> KalahariTextDocumentLayout::pageNoteParts(
    size_t page, qreal top) const {
    std::vector<NotePart> parts;
    if (page >= m_pageNotes.size()) {
        return parts;
    }
    const PageNotes& onPage = m_pageNotes[page];
    qreal y = top + m_pageFlow.textHeight - onPage.reserved + noteSeparatorRoom();
    for (const PageNote& part : onPage.parts) {
        const qreal height = noteBox(part.note).heightOf(part.first, part.last);
        const bool first = parts.empty();
        parts.push_back({.note = part.note,
                         .first = part.first,
                         .last = part.last,
                         .top = y,
                         .height = height,
                         .separated = first,
                         .continued = first && part.continued});
        y += height;
    }
    return parts;
}

std::vector<KalahariTextDocumentLayout::NotePart> KalahariTextDocumentLayout::endnoteParts()
    const {
    std::vector<NotePart> parts;
    for (size_t i = 0; i < m_endnoteLines.size();) {
        const EndnoteLine& line = m_endnoteLines[i];
        size_t end = i + 1;
        while (end < m_endnoteLines.size() && m_endnoteLines[end].note == line.note &&
               flowPageOf(m_endnoteLines[end].top) == flowPageOf(line.top)) {
            ++end;
        }
        const EndnoteLine& last = m_endnoteLines[end - 1];
        parts.push_back({.note = line.note,
                         .first = line.line,
                         .last = last.line + 1,
                         .top = line.top,
                         .height = last.top + noteBox(line.note).advance(last.line) - line.top,
                         .separated = false,
                         .continued = false});
        i = end;
    }
    return parts;
}

std::vector<KalahariTextDocumentLayout::NotePart> KalahariTextDocumentLayout::pageFlowNoteParts()
    const {
    updateBlockPositions();
    std::vector<NotePart> parts;
    for (size_t page = 0; page < m_pageNotes.size(); ++page) {
        const std::vector<NotePart> onPage =
            pageNoteParts(page, static_cast<qreal>(page) * m_pageFlow.pitch);
        parts.insert(parts.end(), onPage.begin(), onPage.end());
    }
    const std::vector<NotePart> endnotes = endnoteParts();
    parts.insert(parts.end(), endnotes.begin(), endnotes.end());
    return parts;
}

QTextBlock KalahariTextDocumentLayout::blockOfNote(size_t index) const {
    const NotePlace& place = footnoteNumbers().notes()[index];
    QTextBlock block = place.note.kind == NoteKind::Endnote ? document()->lastBlock()
                                                            : document()->findBlock(place.position);
    if (const QTextTable* table = tableOf(block)) {
        block = document()->findBlock(table->lastPosition());
    }
    return block.isValid() && notesBelow(block.blockNumber()) > 0.0 ? block : QTextBlock();
}

std::vector<KalahariTextDocumentLayout::NotePart> KalahariTextDocumentLayout::notePartsUnder(
    const QTextBlock& block, qreal top) const {
    // Below the block's own height (a table's: its last row's), in the room under it
    std::vector<NotePart> parts;
    qreal y = top + m_blockHeights[static_cast<size_t>(block.blockNumber())];
    const auto add = [this, &parts, &y](const std::vector<size_t>& notes) {
        y += noteSeparatorRoom();
        for (size_t i = 0; i < notes.size(); ++i) {
            const qreal room = noteRoom(notes[i]);
            parts.push_back({.note = notes[i],
                             .first = 0,
                             .last = noteBox(notes[i]).lines.size(),
                             .top = y,
                             .height = room,
                             .separated = i == 0,
                             .continued = false});
            y += room;
        }
    };
    if (const std::vector<size_t> footnotes = footnotesUnder(block); !footnotes.empty()) {
        add(footnotes);
        y += noteBottomGap();
    }
    if (block == document()->lastBlock()) {
        if (const std::vector<size_t> endnotes = shownEndnotes(); !endnotes.empty()) {
            y += endnotesGap();
            add(endnotes);
        }
    }
    return parts;
}

std::optional<NoteRange> KalahariTextDocumentLayout::notePositionAt(const QPointF& point) const {
    const std::optional<NoteArea> area = noteAreaAt(point);
    if (!area || !area->elementId.isEmpty()) {
        return std::nullopt;
    }
    const std::optional<size_t> index = noteIndexOf(area->id);
    if (!index) {
        return std::nullopt;
    }
    const NoteBox& box = noteBox(*index);
    if (box.lines.empty() || area->firstLine >= box.lines.size()) {
        return NoteRange{.id = area->id, .start = 0, .length = 0};
    }

    // The line under the point, the character nearest to it in that line
    const qreal y = box.lines[area->firstLine].top + (point.y() - area->rect.top());
    size_t line = area->firstLine;
    while (line + 1 < box.lines.size() && box.lines[line + 1].top <= y) {
        ++line;
    }
    const size_t paragraph = box.lines[line].paragraph;
    size_t first = line;
    while (first > 0 && box.lines[first - 1].paragraph == paragraph) {
        --first;
    }
    const NoteBox::Paragraph& shown = box.paragraphs[paragraph];
    const QTextLine textLine = shown.layout->lineAt(static_cast<int>(line - first));
    const int cursor = textLine.isValid() ? textLine.xToCursor(point.x()) : shown.textStart;
    const int offset = std::clamp(cursor - shown.textStart, 0, shown.length);
    return NoteRange{.id = area->id, .start = shown.noteStart + offset, .length = 0};
}

std::optional<QRectF> KalahariTextDocumentLayout::noteRangeRect(const NoteRange& range) const {
    const std::optional<size_t> index = noteIndexOf(range.id);
    if (!index) {
        return std::nullopt;
    }
    const NoteBox& box = noteBox(*index);
    size_t line = 0;
    for (size_t p = 0; p < box.paragraphs.size(); ++p) {
        const NoteBox::Paragraph& shown = box.paragraphs[p];
        const bool last = p + 1 == box.paragraphs.size();
        if (range.start > shown.noteStart + shown.length && !last) {
            line += static_cast<size_t>(shown.layout->lineCount());
            continue;
        }
        // Its line in the paragraph, and that line where the note is shown
        const int start = shown.textStart + std::clamp(range.start - shown.noteStart, 0,
                                                       shown.length);
        const int end = shown.textStart + std::clamp(range.start + range.length -
                                                         shown.noteStart,
                                                     0, shown.length);
        const QTextLine textLine = shown.layout->lineForTextPosition(start);
        if (!textLine.isValid()) {
            return std::nullopt;
        }
        line += static_cast<size_t>(textLine.lineNumber());
        const std::optional<qreal> top = noteLineTop(*index, line);
        if (!top || line >= box.lines.size()) {
            return std::nullopt;
        }
        const qreal x1 = textLine.cursorToX(start);
        const qreal x2 = textLine.cursorToX(
            std::min(end, textLine.textStart() + textLine.textLength()));
        return QRectF(std::min(x1, x2), *top, std::abs(x2 - x1), box.lines[line].height);
    }
    return std::nullopt;
}

std::optional<size_t> KalahariTextDocumentLayout::noteIndexOf(const QString& id) const {
    const std::vector<NotePlace>& notes = footnoteNumbers().notes();
    const auto found = std::find_if(notes.begin(), notes.end(),
                                    [&id](const NotePlace& place) { return place.note.id == id; });
    if (found == notes.end()) {
        return std::nullopt;
    }
    return static_cast<size_t>(std::distance(notes.begin(), found));
}

std::optional<qreal> KalahariTextDocumentLayout::noteLineTop(size_t index, size_t line) const {
    const NoteBox& box = noteBox(index);
    if (line >= box.lines.size()) {
        return std::nullopt;
    }
    if (m_pageFlow.enabled) {
        for (const NotePart& part : pageFlowNoteParts()) {
            if (part.note == index && line >= part.first && line < part.last) {
                return part.top + (box.lines[line].top - box.lines[part.first].top);
            }
        }
        return std::nullopt;
    }
    const std::optional<QRectF> rect = noteRect(noteKey(index).first);
    if (!rect) {
        return std::nullopt;
    }
    return rect->top() + box.lines[line].top;
}

std::optional<QRectF> KalahariTextDocumentLayout::noteRect(const QString& id) const {
    const std::optional<size_t> index = noteIndexOf(id);
    if (!index) {
        return std::nullopt;
    }
    std::vector<NotePart> parts;
    if (m_pageFlow.enabled) {
        parts = pageFlowNoteParts();
    } else if (const QTextBlock block = blockOfNote(*index); block.isValid()) {
        parts = notePartsUnder(block, blockY(block.blockNumber()));
    }
    const auto found = std::ranges::find(parts, *index, &NotePart::note);
    if (found == parts.end()) {
        return std::nullopt;
    }
    return QRectF(0.0, found->top, wrapWidth(), found->height);
}

// =============================================================================
// Page flow
// =============================================================================

qreal KalahariTextDocumentLayout::pageNotesHeight(int page) const {
    updateBlockPositions();
    if (!m_pageFlow.enabled || page < 0 || static_cast<size_t>(page) >= m_pageNotes.size()) {
        return 0.0;
    }
    return m_pageNotes[static_cast<size_t>(page)].reserved;
}

qreal KalahariTextDocumentLayout::contentBottom() const {
    updateBlockPositions();
    return m_contentBottom;
}

qreal KalahariTextDocumentLayout::flowAreaHeight(qreal page) const {
    const auto index = static_cast<size_t>(std::max<qreal>(0.0, page));
    if (page < 0.0 || index >= m_pageNotes.size()) {
        return m_pageFlow.textHeight;
    }
    return std::max<qreal>(0.0, m_pageFlow.textHeight - m_pageNotes[index].reserved);
}

qreal KalahariTextDocumentLayout::notesNeeded(const std::vector<size_t>& notes) const {
    qreal needed = 0.0;
    for (size_t i = 0; i < notes.size(); ++i) {
        const NoteBox& box = noteBox(notes[i]);
        if (box.lines.empty()) {
            continue;
        }
        needed += i + 1 < notes.size() ? box.height : box.lines.front().height;
    }
    return needed;
}

void KalahariTextDocumentLayout::reserveNotes(qreal bottom,
                                              const std::vector<size_t>& notes) const {
    const qreal pitch = m_pageFlow.pitch;
    const int linePage = static_cast<int>(std::floor((bottom - FLOW_EPSILON) / pitch));
    const qreal used = bottom - (linePage * pitch);  // the text on the line's page down to it
    int page = linePage;
    for (const size_t index : notes) {
        page = reserveNote(index, page, linePage, used);
    }
}

int KalahariTextDocumentLayout::reserveNote(size_t index, int page, int linePage,
                                            qreal used) const {
    const NoteBox& box = noteBox(index);
    size_t line = 0;
    bool continued = false;
    while (line < box.lines.size()) {
        PageNotes& onPage = pageNotesOf(page);
        const qreal separator = onPage.parts.empty() ? noteSeparatorRoom() : 0.0;
        const qreal text = page == linePage ? used : 0.0;
        size_t end = box.linesFitting(
            line, m_pageFlow.textHeight - text - onPage.reserved - separator);
        if (end == line) {
            if (!onPage.parts.empty() || text > FLOW_EPSILON) {
                ++page;  // nothing more fits on this page: the next one
                continue;
            }
            // Not even a line on an empty page: one, though it does not fit
            end = line + 1;
        }
        onPage.parts.push_back({.note = index, .first = line, .last = end, .continued = continued});
        onPage.reserved += separator + box.heightOf(line, end);
        m_notesLastPage = std::max(m_notesLastPage, page);
        line = end;
        if (line < box.lines.size()) {
            continued = true;
            ++page;
        }
    }
    return page;
}

KalahariTextDocumentLayout::PageNotes& KalahariTextDocumentLayout::pageNotesOf(int page) const {
    const auto index = static_cast<size_t>(page);
    if (index >= m_pageNotes.size()) {
        m_pageNotes.resize(index + 1);
    }
    return m_pageNotes[index];
}

qreal KalahariTextDocumentLayout::placeEndnotes(qreal top) const {
    m_endnoteLines.clear();
    m_endnotesTop = -1.0;
    const std::vector<size_t> endnotes = shownEndnotes();
    if (endnotes.empty()) {
        return top;
    }
    // The line above them with their first line, each line of them as a line of the text
    const qreal separator = noteSeparatorRoom();
    qreal y = top + endnotesGap();
    const NoteBox& first = noteBox(endnotes.front());
    const qreal firstLine = first.lines.empty() ? 0.0 : first.lines.front().height;
    y = flowLineTop(y, separator + firstLine);
    m_endnotesTop = y;
    y += separator;
    bool firstPlaced = false;
    for (const size_t index : endnotes) {
        const NoteBox& box = noteBox(index);
        for (size_t line = 0; line < box.lines.size(); ++line) {
            const qreal height = box.lines[line].height;
            const qreal placed = firstPlaced ? flowLineTop(y, height) : y;
            firstPlaced = true;
            m_endnoteLines.push_back({.note = index, .line = line, .top = placed});
            y = placed + box.advance(line);
        }
    }
    return y;
}

}  // namespace kalahari::editor
