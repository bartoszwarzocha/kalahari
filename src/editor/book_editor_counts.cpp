// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_counts.cpp
/// @brief BookEditor: the word, character and paragraph counts of the text and the selection

#include <kalahari/editor/book_editor.h>

#include <kalahari/core/text_statistics.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_source_adapter.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>

namespace kalahari::editor {

namespace {

/// @brief Add the counts @p part to @p total
void addCounts(core::TextCounts& total, const core::TextCounts& part) {
    total.words += part.words;
    total.characters += part.characters;
    total.nonSpaceCharacters += part.nonSpaceCharacters;
    total.paragraphs += part.paragraphs;
    total.dashes += part.dashes;
    total.noteWords += part.noteWords;
    total.noteDashes += part.noteDashes;
}

/// @brief The counts of a paragraph with the texts of its notes (core::addNoteCounts()),
///        counted when its cached counts are stale
const core::TextCounts& paragraphCounts(const QTextBlock& block,
                                        const core::WordCountRules& rules) {
    ParagraphData* data = ParagraphData::of(block);
    if (!data->countsValid) {
        data->counts = core::countText(block.text(), rules);
        for (const NotePlace& place : notesIn(block)) {
            core::addNoteCounts(data->counts, notePlainText(place.note.content), rules);
        }
        data->countsValid = true;
    }
    return data->counts;
}

/// @brief Word, character and paragraph counts of the whole document, from the paragraphs'
///        counts
///
/// Document statistics are sums of per-paragraph counts, so after an edit only the
/// paragraphs it touched are counted again. A word never goes on past the end of its
/// paragraph, so the sums are the counts of the whole text.
core::TextCounts countDocument(const QTextDocument* doc, const core::WordCountRules& rules) {
    core::TextCounts total;
    for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
        addCounts(total, paragraphCounts(block, rules));
    }
    return total;
}

/// @brief The counts of the part of a paragraph from @p start to @p end with the texts of
///        the notes whose numbers are in it
core::TextCounts partCounts(const QTextBlock& block, int start, int end,
                            const core::WordCountRules& rules)
{
    const QString text = block.text();
    core::TextCounts counts = core::countText(QStringView(text).mid(start, end - start), rules);
    for (const NotePlace& place : notesIn(block)) {
        const int offset = place.position - block.position();
        if (offset >= start && offset < end) {
            core::addNoteCounts(counts, notePlainText(place.note.content), rules);
        }
    }
    return counts;
}

}  // namespace

size_t BookEditor::characterCount() const
{
    return static_cast<size_t>(textCounts().characters);
}

size_t BookEditor::wordCount() const
{
    return static_cast<size_t>(textCounts().words);
}

size_t BookEditor::characterCountNoSpaces() const
{
    return static_cast<size_t>(textCounts().nonSpaceCharacters);
}

core::TextCounts BookEditor::textCounts() const
{
    return m_textBuffer ? countDocument(m_textBuffer.get(), m_wordCountRules) : core::TextCounts{};
}

core::TextCounts BookEditor::selectionCounts() const
{
    core::TextCounts total;
    if (!m_textBuffer || m_selection.isEmpty()) {
        return total;
    }

    // The paragraphs selected whole have their cached counts; the first and the last one
    // may be selected in part
    const SelectionRange range = m_selection.normalized();
    int number = range.start.paragraph;
    for (QTextBlock block = m_textBuffer->findBlockByNumber(number);
         block.isValid() && number <= range.end.paragraph; block = block.next(), ++number) {
        const int length = block.length() - 1;  // without the paragraph's end
        const int start =
            number == range.start.paragraph ? std::clamp(range.start.offset, 0, length) : 0;
        const int end =
            number == range.end.paragraph ? std::clamp(range.end.offset, 0, length) : length;
        if (start == 0 && end == length) {
            addCounts(total, paragraphCounts(block, m_wordCountRules));
        } else if (end > start) {
            addCounts(total, partCounts(block, start, end, m_wordCountRules));
        }
    }
    return total;
}

void BookEditor::setWordCountRules(const core::WordCountRules& rules)
{
    if (rules == m_wordCountRules) {
        return;
    }
    m_wordCountRules = rules;

    // Every paragraph is counted again, by the new rules, when the counts are asked for
    if (m_textBuffer) {
        for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
            if (ParagraphData* paragraph = ParagraphData::find(block)) {
                paragraph->countsValid = false;
            }
        }
    }
    update();  // the word count of Distraction-Free writing
    refreshFieldWords();
    emit countsChanged();
}

}  // namespace kalahari::editor
