// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_grammar.cpp
/// @brief BookEditor: the grammar check - the paragraphs sent to it, the issues it found, their
///        waves moved with edits, and the context menu of a grammar issue

#include "kalahari/editor/detail/book_editor_checking_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/grammar_check_service.h>
#include <kalahari/editor/grammar_error.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/spell_check_service.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/viewport_manager.h>

#include <QAction>
#include <QFont>
#include <QFontMetrics>
#include <QMenu>
#include <QString>
#include <QTextBlock>
#include <QTimer>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace kalahari::editor {

using checking::GRAMMAR_MESSAGE_CHARS;
using checking::MAX_GRAMMAR_REQUESTS;
using checking::menuText;
using checking::noteLineAt;
using checking::NoteLine;
using checking::noteLinesOf;
using checking::TextEdit;
using checking::textLines;

namespace {

/// @brief How long after the last edit the paragraphs are sent to the grammar check (ms):
///        not while the writer is typing
constexpr int GRAMMAR_EDIT_DELAY_MS = 1000;

/// @brief How long after the view moved the paragraphs in it are sent (ms)
constexpr int GRAMMAR_VIEW_DELAY_MS = 250;

/// @brief How many paragraphs before and after the view are checked with it
constexpr int GRAMMAR_PARAGRAPHS_BEFORE_VIEW = 5;
constexpr int GRAMMAR_PARAGRAPHS_AFTER_VIEW = 20;

/// @brief Move the grammar waves of a paragraph with an edit made in it
///
/// The waves before the edit stay where they are, those after it go with the text after
/// it (see moveSpellingWaves()). A wave the edit touches goes: its issue may be gone.
/// @param first The paragraph (with waves for its text before the edit)
/// @param offset Where the edit starts in it
/// @param charsRemoved How much text the edit removed
/// @param last The paragraph holding the end of the edit
void moveGrammarWaves(const QTextBlock& first, int offset, int charsRemoved,
                      const QTextBlock& last) {
    ParagraphData* paragraphData = ParagraphData::find(first);
    ParagraphCheck& check = paragraphData->grammar;
    const QString old = std::exchange(check.text, QString());
    const std::vector<TextHighlight> issues = std::exchange(check.issues, {});
    const std::vector<GrammarError> errors = std::exchange(paragraphData->grammarErrors, {});
    const QString text = first.text();
    const QString lastText = last == first ? text : last.text();

    const int removedEnd = offset + charsRemoved;
    const bool endKept = removedEnd <= old.size();
    const int shift = static_cast<int>(lastText.size() - old.size());

    std::vector<TextHighlight> lastWaves;
    std::vector<GrammarError> lastErrors;
    for (std::size_t i = 0; i < issues.size() && i < errors.size(); ++i) {
        const TextHighlight& issue = issues[i];
        if (issue.start + issue.length < offset) {
            check.issues.push_back(issue);
            paragraphData->grammarErrors.push_back(errors[i]);
        } else if (issue.start > removedEnd && endKept) {
            const TextHighlight moved{
                .start = issue.start + shift, .length = issue.length, .kind = issue.kind};
            GrammarError error = errors[i];
            error.startPos = moved.start;
            if (last == first) {
                check.issues.push_back(moved);
                paragraphData->grammarErrors.push_back(std::move(error));
            } else {
                lastWaves.push_back(moved);
                lastErrors.push_back(std::move(error));
            }
        }
    }
    if (!check.issues.empty()) {
        check.text = text;
    }
    if (!lastWaves.empty()) {
        ParagraphData* lastData = ParagraphData::of(last);
        if (lastData->grammar.issuesFor(lastText) == nullptr) {
            lastData->grammar.issues = std::move(lastWaves);
            lastData->grammar.text = lastText;
            lastData->grammar.current = false;
            lastData->grammarErrors = std::move(lastErrors);
        }
    }
}

/// @brief Make a paragraph an edit went through due for the grammar check, but one with
///        waves for its text (only its format changed): they stay. The waves of the paragraph
///        the edit starts in go with the text (moveGrammarWaves()), those of the others go.
void grammarDueAfterEdit(const QTextBlock& block, ParagraphData& paragraphData,
                         const TextEdit& edit) {
    ParagraphCheck& check = paragraphData.grammar;
    if (!check.issues.empty() && check.text == block.text()) {
        return;
    }
    check.current = false;
    if (block.contains(edit.from) && !check.issues.empty()) {
        moveGrammarWaves(block, edit.from - block.position(), edit.charsRemoved, edit.last);
    } else {
        check.issues.clear();
        check.text.clear();
        paragraphData.grammarErrors.clear();
    }
}

/// @brief Drop the grammar results of the paragraphs of a paragraph's notes whose text
///        changed, or which are gone: they are sent again (BookEditor::sendGrammarCheck())
/// @param checks The paragraph's results (ParagraphData::noteGrammar)
void dropChangedNoteGrammar(const QTextBlock& block, std::vector<NoteCheck>& checks) {
    if (checks.empty()) {
        return;
    }
    const std::vector<NoteLine> lines = noteLinesOf(block);
    std::erase_if(checks, [&lines](const NoteCheck& note) {
        return std::ranges::none_of(lines, [&note](const NoteLine& line) {
            return line.line == note.line && line.id == note.id && line.text == note.text;
        });
    });
}

/// @brief Whether the grammar of a paragraph of a note's text is known: checked, or nothing
///        to check
bool isNoteGrammarKnown(const ParagraphData* paragraphData, const NoteLine& line) {
    if (line.text.trimmed().isEmpty()) {
        return true;
    }
    const NoteCheck* check =
        paragraphData != nullptr
            ? NoteCheck::find(paragraphData->noteGrammar, line.id, line.line, line.text)
            : nullptr;
    return check != nullptr && check->current;
}

/// @brief The ellipsis, which ends a sentence as a full stop does
constexpr char16_t ELLIPSIS = 0x2026;

/// @brief Whether the sentence holding a place of a text is unfinished: no end of a
///        sentence follows it
bool sentenceUnfinished(const QString& text, int from) {
    for (qsizetype i = from; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') ||
            c == QChar(ELLIPSIS)) {
            return false;
        }
    }
    return true;
}

/// @brief The grammar issues found in a text, but those that apply only to a finished
///        sentence while their sentence is unfinished: their waves, and what each is
std::pair<std::vector<TextHighlight>, std::vector<GrammarError>> grammarIssuesOf(
    const QString& text, const QList<GrammarError>& errors) {
    std::vector<TextHighlight> issues;
    std::vector<GrammarError> kept;
    for (const GrammarError& error : errors) {
        if (error.ignoreForIncompleteSentence &&
            sentenceUnfinished(text, error.startPos + error.length)) {
            continue;
        }
        issues.push_back({.start = error.startPos,
                          .length = error.length,
                          .kind = HighlightKind::Grammar});
        kept.push_back(error);
    }
    return {std::move(issues), std::move(kept)};
}

/// @brief Drop the grammar issues of a rule: their waves and what each is (@p errors, of the
///        waves of the same places)
/// @return Whether any went
bool dropRuleIssues(std::vector<TextHighlight>& waves, std::vector<GrammarError>& errors,
                    const QString& ruleId) {
    std::vector<TextHighlight> issues;
    std::vector<GrammarError> kept;
    const std::size_t count = std::min(errors.size(), waves.size());
    for (std::size_t i = 0; i < count; ++i) {
        if (errors[i].ruleId != ruleId) {
            issues.push_back(waves[i]);
            kept.push_back(errors[i]);
        }
    }
    if (kept.size() == errors.size()) {
        return false;
    }
    waves = std::move(issues);
    errors = std::move(kept);
    return true;
}

/// @brief Keep the grammar issues found in a paragraph (grammarIssuesOf())
/// @return Whether its waves changed
bool keepGrammarIssues(const QTextBlock& block, const QList<GrammarError>& errors) {
    ParagraphData* paragraphData = ParagraphData::of(block);
    const QString text = block.text();
    auto [issues, kept] = grammarIssuesOf(text, errors);
    const std::vector<TextHighlight>* before = paragraphData->grammar.issuesFor(text);
    const bool changed = before != nullptr ? *before != issues : !issues.empty();
    paragraphData->grammar.issues = std::move(issues);
    paragraphData->grammar.text = paragraphData->grammar.issues.empty() ? QString() : text;
    paragraphData->grammar.current = true;
    paragraphData->grammarErrors = std::move(kept);
    return changed;
}

/// @brief Keep the grammar issues found in a paragraph of a note's text (grammarIssuesOf()),
///        in place of the paragraph's results before
/// @return Whether its waves changed
bool keepNoteGrammarIssues(const QTextBlock& block, const NoteLine& line,
                           const QList<GrammarError>& errors) {
    std::vector<NoteCheck>& checks = ParagraphData::of(block)->noteGrammar;
    NoteCheck check;
    check.id = line.id;
    check.line = line.line;
    check.text = line.text;
    std::tie(check.issues, check.errors) = grammarIssuesOf(line.text, errors);
    const NoteCheck* before = NoteCheck::find(checks, line.id, line.line, line.text);
    const bool changed = before != nullptr ? before->issues != check.issues
                                           : !check.issues.empty();
    std::erase_if(checks, [&line](const NoteCheck& old) {
        return old.line == line.line && old.id == line.id;
    });
    checks.push_back(std::move(check));
    return changed;
}

}  // namespace

void BookEditor::setGrammarCheckService(GrammarCheckService* service)
{
    if (m_grammarCheckService == service) {
        return;
    }
    if (m_grammarCheckService != nullptr) {
        dropGrammarRequests();
        disconnect(m_grammarCheckService, nullptr, this, nullptr);
    }
    m_grammarCheckService = service;
    if (m_grammarCheckService != nullptr) {
        connect(m_grammarCheckService, &GrammarCheckService::textChecked, this,
                &BookEditor::onGrammarChecked);
        connect(m_grammarCheckService, &GrammarCheckService::textNotChecked, this,
                &BookEditor::onGrammarNotChecked);
        connect(m_grammarCheckService, &GrammarCheckService::checkingChanged, this,
                &BookEditor::onGrammarCheckingChanged);
        connect(m_grammarCheckService, &GrammarCheckService::available, this,
                [this]() { scheduleGrammarCheck(0); });
        connect(m_grammarCheckService, &GrammarCheckService::ruleIgnored, this,
                &BookEditor::onGrammarRuleIgnored);
        connect(m_grammarCheckService, &QObject::destroyed, this,
                &BookEditor::onGrammarCheckServiceDestroyed);
        if (m_viewportManager) {
            connect(m_viewportManager.get(), &ViewportManager::viewportChanged, this,
                    &BookEditor::onGrammarViewChanged, Qt::UniqueConnection);
        }
    }
    onGrammarCheckingChanged();
}

GrammarCheckService* BookEditor::grammarCheckService() const
{
    return m_grammarCheckService;
}

void BookEditor::requestGrammarCheck()
{
    if (!m_textBuffer || m_grammarCheckService == nullptr ||
        !m_grammarCheckService->isActive()) {
        return;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (ParagraphData* paragraphData = ParagraphData::find(block)) {
            paragraphData->grammar.current = false;
            for (NoteCheck& note : paragraphData->noteGrammar) {
                note.current = false;
            }
        }
    }
    noteIssuesChanged();
    scheduleGrammarCheck(0);
}

bool BookEditor::isGrammarCheckPending() const
{
    return (m_grammarTimer != nullptr && m_grammarTimer->isActive()) ||
           !m_grammarRequests.empty();
}

void BookEditor::setWholeTextGrammar(bool whole)
{
    if (m_wholeTextGrammar == whole) {
        return;
    }
    m_wholeTextGrammar = whole;
    if (whole && m_grammarCheckService != nullptr && m_grammarCheckService->isActive()) {
        scheduleGrammarCheck(0);
    }
}

void BookEditor::scheduleGrammarCheck(int delayMs)
{
    if (m_grammarTimer == nullptr) {
        m_grammarTimer = new QTimer(this);
        m_grammarTimer->setSingleShot(true);
        connect(m_grammarTimer, &QTimer::timeout, this, &BookEditor::runGrammarCheck);
    }
    // A turn due sooner stays
    if (!m_grammarTimer->isActive() || m_grammarTimer->remainingTime() > delayMs) {
        m_grammarTimer->start(delayMs);
    }
}

void BookEditor::runGrammarCheck()
{
    if (!m_textBuffer || m_grammarCheckService == nullptr ||
        !m_grammarCheckService->isActive() || !isVisible()) {
        return;  // shown: showEvent(); the server back: GrammarCheckService::available()
    }

    // Not while the writer is typing; the clock is read once, so the rest is never below zero
    if (m_grammarEditClock.isValid()) {
        const qint64 rest = GRAMMAR_EDIT_DELAY_MS - m_grammarEditClock.elapsed();
        if (rest > 0) {
            scheduleGrammarCheck(static_cast<int>(rest));
            return;
        }
    }

    // The paragraphs in view, then those after them and before them
    const auto [firstInView, lastInView] =
        m_viewportManager ? m_viewportManager->visibleRange() : std::pair<size_t, size_t>{0, 0};
    const int last = m_textBuffer->blockCount() - 1;
    const int viewFirst = std::min(static_cast<int>(firstInView), last);
    const int viewLast = std::min(static_cast<int>(lastInView), last);
    const int afterView = std::min(last, viewLast + GRAMMAR_PARAGRAPHS_AFTER_VIEW);
    const int beforeView = std::max(0, viewFirst - GRAMMAR_PARAGRAPHS_BEFORE_VIEW);
    const bool aroundViewSent = sendGrammarChecks(viewFirst, viewLast, 1) &&
                                sendGrammarChecks(viewLast + 1, afterView, 1) &&
                                sendGrammarChecks(viewFirst - 1, beforeView, -1);

    // The whole text, for a list of all its issues: on to its end, then from its start
    if (aroundViewSent && m_wholeTextGrammar && sendGrammarChecks(afterView + 1, last, 1)) {
        sendGrammarChecks(0, beforeView - 1, 1);
    }
}

bool BookEditor::sendGrammarChecks(int from, int to, int step)
{
    for (int number = from; step > 0 ? number <= to : number >= to; number += step) {
        if (!sendGrammarCheck(number)) {
            return false;
        }
    }
    return true;
}

bool BookEditor::sendGrammarCheck(int paragraph)
{
    if (m_grammarRequests.size() >= MAX_GRAMMAR_REQUESTS) {
        return false;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(paragraph);
    if (!block.isValid()) {
        return true;
    }
    const ParagraphData* paragraphData = ParagraphData::find(block);
    if ((paragraphData == nullptr || !paragraphData->grammar.current) &&
        !isGrammarBeingChecked(block, QString(), 0)) {
        const QString text = block.text();
        if (text.trimmed().isEmpty() || !isCheckedParagraph(block)) {
            keepGrammarIssues(block, {});  // nothing to check
            noteIssuesChanged();
        } else {
            const quint64 request = m_grammarCheckService->check(text);
            if (request == 0) {
                return false;
            }
            m_grammarRequests.emplace(request, GrammarRequest{.place = QTextCursor(block),
                                                              .text = text,
                                                              .noteId = QString(),
                                                              .noteLine = 0});
        }
    }
    return sendNoteGrammarChecks(block);
}

bool BookEditor::sendNoteGrammarChecks(const QTextBlock& block)
{
    // The texts of its notes, a paragraph at a time as those of the text; also in a paragraph
    // not checked (Code), as their spelling
    const ParagraphData* paragraphData = ParagraphData::find(block);
    for (NoteLine& line : noteLinesOf(block)) {
        if (isNoteGrammarKnown(paragraphData, line) ||
            isGrammarBeingChecked(block, line.id, line.line)) {
            continue;
        }
        if (m_grammarRequests.size() >= MAX_GRAMMAR_REQUESTS) {
            return false;
        }
        const quint64 request = m_grammarCheckService->check(line.text);
        if (request == 0) {
            return false;
        }
        m_grammarRequests.emplace(request, GrammarRequest{.place = QTextCursor(block),
                                                          .text = std::move(line.text),
                                                          .noteId = std::move(line.id),
                                                          .noteLine = line.line});
    }
    return true;
}

bool BookEditor::isGrammarBeingChecked(const QTextBlock& block, const QString& noteId,
                                       int line) const
{
    return std::ranges::any_of(m_grammarRequests, [&block, &noteId, line](const auto& request) {
        const GrammarRequest& sent = request.second;
        return sent.place.block() == block && sent.noteLine == line && sent.noteId == noteId;
    });
}

bool BookEditor::isGrammarKnown(const QTextBlock& block) const
{
    const ParagraphData* paragraphData = ParagraphData::find(block);
    if ((paragraphData == nullptr || !paragraphData->grammar.current) &&
        !block.text().trimmed().isEmpty() && isCheckedParagraph(block)) {
        return false;
    }
    const std::vector<NoteLine> lines = noteLinesOf(block);
    return std::ranges::all_of(lines, [paragraphData](const NoteLine& line) {
        return isNoteGrammarKnown(paragraphData, line);
    });
}

void BookEditor::onGrammarChecked(quint64 request, const QList<GrammarError>& errors)
{
    const auto found = m_grammarRequests.find(request);
    if (found == m_grammarRequests.end()) {
        return;  // another editor's request, or one dropped
    }
    const GrammarRequest sent = std::move(found->second);
    m_grammarRequests.erase(found);

    // The issues apply while the paragraph has the text sent; a paragraph of a note's text,
    // while it has
    const QTextBlock block = sent.place.block();
    if (!block.isValid()) {
        // The paragraph is gone
    } else if (sent.noteId.isEmpty()) {
        if (block.text() == sent.text) {
            if (keepGrammarIssues(block, errors)) {
                update();
            }
            noteIssuesChanged();  // its grammar is known now
        }
    } else {
        const std::vector<NoteLine> lines = noteLinesOf(block);
        const auto line = std::ranges::find_if(lines, [&sent](const NoteLine& at) {
            return at.line == sent.noteLine && at.id == sent.noteId && at.text == sent.text;
        });
        if (line != lines.end()) {
            if (keepNoteGrammarIssues(block, *line, errors)) {
                update();
            }
            noteIssuesChanged();
        }
    }
    resumeIssueSearch();
    scheduleGrammarCheck(0);
}

void BookEditor::onGrammarNotChecked(quint64 request)
{
    if (m_grammarRequests.erase(request) > 0) {
        resumeIssueSearch();  // on with the issues found so far
    }
}

void BookEditor::onGrammarCheckingChanged()
{
    endIssueSearch(IssueSearch::Cancelled);
    m_grammarRequests.clear();  // the checking dropped them
    clearGrammar();
    if (m_grammarCheckService != nullptr && m_grammarCheckService->isActive()) {
        scheduleGrammarCheck(0);
    }
}

void BookEditor::onGrammarRuleIgnored(const QString& ruleId)
{
    if (!m_textBuffer) {
        return;
    }
    bool changed = false;
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        ParagraphData* paragraphData = ParagraphData::find(block);
        if (paragraphData == nullptr) {
            continue;
        }
        for (NoteCheck& note : paragraphData->noteGrammar) {
            changed = dropRuleIssues(note.issues, note.errors, ruleId) || changed;
        }
        if (dropRuleIssues(paragraphData->grammar.issues, paragraphData->grammarErrors, ruleId)) {
            changed = true;
            if (paragraphData->grammar.issues.empty()) {
                paragraphData->grammar.text.clear();
            }
        }
    }
    if (changed) {
        noteIssuesChanged();
        update();
    }
}

void BookEditor::onGrammarCheckServiceDestroyed()
{
    endIssueSearch(IssueSearch::Cancelled);
    m_grammarCheckService = nullptr;
    m_grammarRequests.clear();
    clearGrammar();
}

void BookEditor::onGrammarViewChanged()
{
    if (m_grammarCheckService != nullptr && m_grammarCheckService->isActive()) {
        scheduleGrammarCheck(GRAMMAR_VIEW_DELAY_MS);
    }
}

void BookEditor::adjustGrammarToEdit(int from, int charsRemoved, int charsAdded)
{
    endIssueSearch(IssueSearch::Cancelled);  // the places it went through changed
    if (!m_textBuffer || m_grammarCheckService == nullptr) {
        return;
    }
    const QTextBlock first = m_textBuffer->findBlock(from);
    const QTextBlock last = m_textBuffer->findBlock(from + charsAdded);
    if (!first.isValid()) {
        return;
    }

    // The answers for the paragraphs edited would not apply
    cancelGrammarRequests(first.blockNumber(),
                          last.isValid() ? last.blockNumber() : first.blockNumber());

    for (QTextBlock block = first; block.isValid(); block = block.next()) {
        if (ParagraphData* paragraphData = ParagraphData::find(block); paragraphData != nullptr) {
            grammarDueAfterEdit(block, *paragraphData,
                                {.from = from, .charsRemoved = charsRemoved, .last = last});
            dropChangedNoteGrammar(block, paragraphData->noteGrammar);
        }
        if (block == last) {
            break;
        }
    }

    noteIssuesChanged();  // the waves moved with the text, or went

    // The paragraphs go when the writer stops typing; at once after an edit not made by typing
    // (a fix chosen, undo, a paste): its issues are known again without a wait
    if (m_spellTypingEdit) {
        m_grammarEditClock.restart();
        scheduleGrammarCheck(GRAMMAR_EDIT_DELAY_MS);
    } else {
        m_grammarEditClock.invalidate();
        scheduleGrammarCheck(0);
    }
}

void BookEditor::cancelGrammarRequests(int firstParagraph, int lastParagraph)
{
    for (auto request = m_grammarRequests.begin(); request != m_grammarRequests.end();) {
        const int number = request->second.place.block().blockNumber();
        if (number >= firstParagraph && number <= lastParagraph) {
            m_grammarCheckService->cancel(request->first);
            request = m_grammarRequests.erase(request);
        } else {
            ++request;
        }
    }
}

void BookEditor::dropGrammarRequests()
{
    const auto requests = std::exchange(m_grammarRequests, {});
    if (m_grammarCheckService != nullptr) {
        for (const auto& [request, sent] : requests) {
            m_grammarCheckService->cancel(request);
        }
    }
}

void BookEditor::clearGrammar()
{
    if (m_grammarTimer != nullptr) {
        m_grammarTimer->stop();
    }
    dropGrammarRequests();
    if (!m_textBuffer) {
        return;
    }
    bool hadWaves = false;
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (ParagraphData* paragraphData = ParagraphData::find(block)) {
            hadWaves = hadWaves || !paragraphData->grammar.issues.empty() ||
                       !paragraphData->noteGrammar.empty();
            paragraphData->grammar = ParagraphCheck{};
            paragraphData->grammarErrors.clear();
            paragraphData->noteGrammar.clear();
        }
    }
    noteIssuesChanged();
    if (hadWaves) {
        update();
    }
}

std::optional<GrammarError> BookEditor::getGrammarErrorAt(int paraIndex, int offset) const
{
    const QTextBlock block = m_textBuffer ? m_textBuffer->findBlockByNumber(paraIndex)
                                          : QTextBlock();
    const ParagraphData* paragraphData = ParagraphData::find(block);
    if (paragraphData == nullptr || paragraphData->grammar.issuesFor(block.text()) == nullptr) {
        return std::nullopt;
    }
    // Issues can lie in one another: the one selected (Next Spelling or Grammar Issue
    // selects one) before the others there
    const SelectionRange selected = m_selection.normalized();
    std::optional<GrammarError> found;
    for (const GrammarError& error : paragraphData->grammarErrors) {
        if (offset < error.startPos || offset > error.startPos + error.length) {
            continue;
        }
        if (hasSelection() &&
            selected.start == CursorPosition{.paragraph = paraIndex, .offset = error.startPos} &&
            selected.end ==
                CursorPosition{.paragraph = paraIndex, .offset = error.startPos + error.length}) {
            return error;
        }
        if (!found.has_value()) {
            found = error;
        }
    }
    return found;
}

std::optional<GrammarError> BookEditor::getNoteGrammarErrorAt(const NoteRange& place) const
{
    const std::optional<NotePlace> note = noteOf(place.id);
    if (!note) {
        return {};
    }
    const ParagraphData* paragraphData =
        ParagraphData::find(m_textBuffer->findBlock(note->position));
    if (paragraphData == nullptr || paragraphData->noteGrammar.empty()) {
        return std::nullopt;
    }
    std::vector<NoteLine> lines;
    addNoteLines(*note, 0, lines);
    const NoteLine* line = noteLineAt(lines, place.start);
    const NoteCheck* check =
        line != nullptr
            ? NoteCheck::find(paragraphData->noteGrammar, line->id, line->line, line->text)
            : nullptr;
    if (check == nullptr) {
        return std::nullopt;
    }
    // As in the text: the issue selected first, where they lie in one another
    const int offset = place.start - line->start;
    std::optional<GrammarError> found;
    for (const GrammarError& error : check->errors) {
        if (offset < error.startPos || offset > error.startPos + error.length) {
            continue;
        }
        GrammarError inNote = error;
        inNote.startPos += line->start;
        if (m_noteSelection ==
            NoteRange{.id = place.id, .start = inNote.startPos, .length = inNote.length}) {
            return inNote;
        }
        if (!found.has_value()) {
            found = std::move(inNote);
        }
    }
    return found;
}

void BookEditor::addGrammarActions(QMenu& menu, const GrammarError& error,
                                   const std::function<void(const QString&)>& replace)
{
    // What is wrong, whole, in lines as wide as the menu allows: read also from the
    // keyboard, which has no tool tip
    const QString message =
        (error.message.isEmpty() ? error.shortMessage : error.message).simplified();
    const QFontMetrics metrics(menu.font());
    for (const QString& line :
         textLines(message, menu.font(), metrics.averageCharWidth() * GRAMMAR_MESSAGE_CHARS)) {
        QAction* what = menu.addAction(menuText(line));
        what->setEnabled(false);
    }

    // What to put in its place, in bold as the words for a misspelled one
    for (const QString& suggestion : error.suggestions) {
        QAction* action = menu.addAction(menuText(suggestion));
        QFont bold = action->font();
        bold.setBold(true);
        action->setFont(bold);
        disableWhileReadOnly(action);  // a read-only text keeps its words
        connect(action, &QAction::triggered, this,
                [replace, suggestion]() { replace(suggestion); });
    }
    menu.addSeparator();

    // The rule is not reported again, in any book (the Settings dialog can bring it back).
    // Greyed out in a read-only text as well
    QAction* ignore = menu.addAction(tr("&Ignore This Rule"));
    disableWhileReadOnly(ignore);
    connect(ignore, &QAction::triggered, this,
            [this, ruleId = error.ruleId, description = error.ruleDescription]() {
                if (m_grammarCheckService != nullptr) {
                    m_grammarCheckService->ignoreRule(ruleId, description);
                }
            });
    menu.addSeparator();
}

}  // namespace kalahari::editor
