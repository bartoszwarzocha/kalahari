// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_issue_search.cpp
/// @brief BookEditor: the search for the next misspelled word or grammar issue

#include "kalahari/editor/detail/book_editor_checking_internal.h"
#include "kalahari/editor/editor_types.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/grammar_check_service.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/spell_check_service.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>

#include <QString>
#include <QTextBlock>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using checking::NoteLine;
using checking::noteLinesOf;

namespace {

/// @brief How many paragraphs a search of the next issue sends at a time (the one it waits
///        for and those after it)
constexpr int ISSUE_SEARCH_AHEAD = static_cast<int>(checking::MAX_GRAMMAR_REQUESTS);

/// @brief An issue's place in the order of its paragraph: its start; one of a note's text
///        right after the note's number, in the order of the note's text
using Place = std::pair<int, int>;

/// @brief The place of an issue of a paragraph's own text
Place ownPlace(int start)
{
    return {2 * start, 0};
}

/// @brief The place of an issue of a note's text, after the note's number
Place notePlace(int number, int start)
{
    return {(2 * number) + 1, start};
}

/// @brief The first issue of a paragraph the search for the next one wants: in the
///        paragraph of the cursor those after it first, those before it when back at it; the
///        misspelled words before the grammar issues at the same place
///
/// After the cursor: the issues it is in or right after, those of the notes whose numbers
/// follow it. After a selection: those that start after its start.
class FirstIssue {
public:
    /// @param from Where the search started: the cursor or the selection's start
    /// @param fromNote The range of a note's text selected with its number when it started
    /// @param afterSelection Whether it started with a selection
    /// @param visited How many paragraphs it went through: 0 in the paragraph of the cursor,
    ///        @p count when back at it
    FirstIssue(const CursorPosition& from, const std::optional<NoteRange>& fromNote,
               bool afterSelection, int visited, int count)
        : m_from(from)
        , m_fromPlace(fromNote ? notePlace(from.offset, fromNote->start) : ownPlace(from.offset))
        , m_afterSelection(afterSelection)
        , m_visited(visited)
        , m_count(count)
    {
    }

    /// @brief Consider the issues of the paragraph's own text
    void considerOwn(const std::vector<TextHighlight>& issues)
    {
        for (const TextHighlight& issue : issues) {
            const Place place = ownPlace(issue.start);
            consider(place, {.id = QString(), .start = issue.start, .length = issue.length},
                     m_afterSelection ? place > m_fromPlace
                                      : issue.start + issue.length >= m_from.offset);
        }
    }

    /// @brief Consider the issues of a line of a note's text (none without its check)
    void considerNote(const NoteLine& line, const NoteCheck* check)
    {
        if (check == nullptr) {
            return;
        }
        for (const TextHighlight& issue : check->issues) {
            const int start = line.start + issue.start;
            const Place place = notePlace(line.number, start);
            consider(place, {.id = line.id, .start = start, .length = issue.length},
                     m_afterSelection ? place > m_fromPlace : line.number >= m_from.offset);
        }
    }

    /// @brief The range of the first issue wanted; its id empty: in the paragraph's own text
    [[nodiscard]] std::optional<NoteRange> range() const
    {
        return m_first ? std::optional<NoteRange>(m_first->second) : std::nullopt;
    }

private:
    /// @brief Consider an issue at a place, after the place the search started or not
    void consider(const Place& place, NoteRange range, bool after)
    {
        if ((m_visited == 0 && !after) || (m_visited == m_count && after)) {
            return;
        }
        if (!m_first || place < m_first->first) {
            m_first = std::make_pair(place, std::move(range));
        }
    }

    CursorPosition m_from;
    Place m_fromPlace;
    bool m_afterSelection;
    int m_visited;
    int m_count;
    std::optional<std::pair<Place, NoteRange>> m_first;
};

}  // namespace

BookEditor::IssueSearch BookEditor::goToNextIssue()
{
    if (m_issueSearch.active) {
        endIssueSearch(IssueSearch::Cancelled);  // this one instead
    }
    const bool spelling = m_spellCheckService != nullptr && m_spellCheckService->isActive();
    if (!m_textBuffer || (!spelling && m_grammarCheckService == nullptr)) {
        return IssueSearch::NotFound;
    }

    // The writer has stopped typing: the word typed last counts too
    if (spelling && m_spellTyping >= 0) {
        endSpellingTyping();
    }

    // With a selection (the issue gone to before), those that start after its start, so an
    // issue in a longer one is not passed over; else from the cursor: the issue the cursor
    // is in, or right after, comes first
    m_issueSearch = IssueSearchState{};
    m_issueSearch.afterSelection = hasSelection();
    m_issueSearch.from =
        m_issueSearch.afterSelection ? m_selection.normalized().start : m_cursorPosition;
    m_issueSearch.paragraph = m_issueSearch.from.paragraph;
    m_issueSearch.cursor = m_cursorPosition;
    m_issueSearch.selection = m_selection;
    if (m_issueSearch.afterSelection) {
        m_issueSearch.fromNote = m_noteSelection;
    }
    const IssueSearch result = continueIssueSearch();
    m_issueSearch.active = result == IssueSearch::Searching;
    return result;
}

BookEditor::IssueSearch BookEditor::continueIssueSearch()
{
    const bool spelling = m_spellCheckService != nullptr && m_spellCheckService->isActive();

    // Round the text from the paragraph of the cursor back to it, checking the spelling of
    // the paragraphs not checked yet on the way, and waiting for their grammar
    bool wavesChanged = false;
    IssueSearch result = IssueSearch::NotFound;
    const int count = m_textBuffer->blockCount();
    QTextBlock block = m_textBuffer->findBlockByNumber(m_issueSearch.paragraph);
    for (int& visited = m_issueSearch.visited; visited <= count; ++visited) {
        if (!block.isValid()) {
            block = m_textBuffer->begin();
        }
        wavesChanged = (spelling && checkUncheckedSpelling(block)) || wavesChanged;
        if (waitsForGrammar(block)) {
            m_issueSearch.paragraph = block.blockNumber();
            result = IssueSearch::Searching;
            break;
        }
        if (selectFirstIssueIn(block, spelling)) {
            return IssueSearch::Found;
        }
        block = block.next();
    }
    if (wavesChanged) {
        update();
    }
    return result;
}

bool BookEditor::checkUncheckedSpelling(const QTextBlock& block)
{
    const ParagraphData* known = ParagraphData::find(block);
    return (known == nullptr || !known->spelling.current) && checkSpelling(block);
}

bool BookEditor::waitsForGrammar(const QTextBlock& block)
{
    if (m_grammarCheckService == nullptr || !m_grammarCheckService->isActive() ||
        isGrammarKnown(block)) {
        return false;
    }
    const int number = block.blockNumber();
    const int end = std::min(m_textBuffer->blockCount(), number + ISSUE_SEARCH_AHEAD);
    for (int ahead = number; ahead < end; ++ahead) {
        if (!sendGrammarCheck(ahead)) {
            break;
        }
    }
    return !isGrammarKnown(block) && !m_grammarRequests.empty();
}

bool BookEditor::selectFirstIssueIn(const QTextBlock& block, bool spelling)
{
    const ParagraphData* checks = ParagraphData::find(block);
    if (checks == nullptr) {
        return false;
    }
    FirstIssue first(m_issueSearch.from, m_issueSearch.fromNote, m_issueSearch.afterSelection,
                     m_issueSearch.visited, m_textBuffer->blockCount());
    if (spelling) {
        first.considerOwn(checks->spelling.issues);
    }
    if (const auto* grammarIssues = checks->grammar.issuesFor(block.text())) {
        first.considerOwn(*grammarIssues);
    }
    if (!checks->noteSpelling.empty() || !checks->noteGrammar.empty()) {
        for (const NoteLine& line : noteLinesOf(block)) {
            if (spelling) {
                first.considerNote(line, NoteCheck::find(checks->noteSpelling, line.id, line.line,
                                                         line.text));
            }
            first.considerNote(
                line, NoteCheck::find(checks->noteGrammar, line.id, line.line, line.text));
        }
    }
    const std::optional<NoteRange> range = first.range();
    if (!range) {
        return false;
    }
    if (range->id.isEmpty()) {
        const int paragraph = block.blockNumber();
        selectRange({.paragraph = paragraph, .offset = range->start}, {.paragraph = paragraph, .offset = range->start + range->length});
    } else {
        selectNoteRange(*range);
    }
    return true;
}

void BookEditor::resumeIssueSearch()
{
    if (!m_issueSearch.active || !m_textBuffer) {
        return;
    }
    // The writer went elsewhere meanwhile
    const SelectionRange& before = m_issueSearch.selection;
    if (m_cursorPosition != m_issueSearch.cursor || m_selection.start != before.start ||
        m_selection.end != before.end) {
        endIssueSearch(IssueSearch::Cancelled);
        return;
    }
    const IssueSearch result = continueIssueSearch();
    if (result != IssueSearch::Searching) {
        endIssueSearch(result);
    }
}

void BookEditor::endIssueSearch(IssueSearch result)
{
    if (m_issueSearch.active) {
        m_issueSearch.active = false;
        emit issueSearchFinished(result);
    }
}

}  // namespace kalahari::editor
