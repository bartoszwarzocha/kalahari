// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_spelling.cpp
/// @brief BookEditor: the spelling check - the paragraphs checked in turns while the writer
///        types, their waves (the book's dictionary and rules too) and the waves moved with edits

#include "kalahari/editor/detail/book_editor_checking_internal.h"
#include <kalahari/core/book_dictionary.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/grammar_check_service.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/spell_check_service.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>

#include <QElapsedTimer>
#include <QShowEvent>
#include <QString>
#include <QStringView>
#include <QTextBlock>
#include <QTimer>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <utility>
#include <vector>

namespace kalahari::editor {

using checking::noteLinesOf;
using checking::NoteLine;
using checking::TextEdit;

namespace {

/// @brief How long a turn of the spelling check runs at most (ns): typing stays smooth
constexpr qint64 SPELL_TURN_NS = 8'000'000;

/// @brief How long after an edit the paragraphs it changed are checked (ms)
constexpr int SPELL_EDIT_DELAY_MS = 150;

/// @brief Whether the character at @p i of a text goes on a word from the side of @p step:
///        a letter, a digit or an accent, or an apostrophe or a hyphen with a letter after it
bool continuesWord(const QString& text, qsizetype i, int step) {
    if (i < 0 || i >= text.size()) {
        return false;
    }
    const QChar c = text[i];
    if (c.isLetterOrNumber() || c.isMark() || c == QLatin1Char('_')) {
        return true;
    }
    const bool joiner = c == QLatin1Char('\'') || c == QChar(0x2019) || c == QLatin1Char('-') ||
                        c == QChar(0x2010) || c == QChar(0x2011);
    const qsizetype next = i + step;
    return joiner && next >= 0 && next < text.size() && text[next].isLetter();
}

/// @brief Whether a wave found in @p oldText marks the same word at @p start of @p newText,
///        not joined to other letters
bool sameWordAt(const QString& oldText, const TextHighlight& issue, const QString& newText,
                int start) {
    return start >= 0 && start + issue.length <= newText.size() &&
           QStringView(newText).mid(start, issue.length) ==
               QStringView(oldText).mid(issue.start, issue.length) &&
           !continuesWord(newText, start - 1, -1) &&
           !continuesWord(newText, start + issue.length, 1);
}

/// @brief The spelling waves of a paragraph's text after an edit made in it, moved with that
///        text to the paragraph holding the end of the edit: none when the edit removed the
///        paragraph's end. A wave goes only with its word as it was.
/// @param old The paragraph's text before the edit, @p issues its waves
/// @param removedEnd Where the text the edit removed ends in @p old
/// @param lastText The text of the paragraph holding the end of the edit, after it
std::vector<TextHighlight> wavesAfterEdit(const QString& old,
                                          const std::vector<TextHighlight>& issues,
                                          int removedEnd, const QString& lastText) {
    std::vector<TextHighlight> waves;
    if (removedEnd > old.size()) {
        return waves;
    }
    const int shift = static_cast<int>(lastText.size() - old.size());
    for (const TextHighlight& issue : issues) {
        const TextHighlight moved{
            .start = issue.start + shift, .length = issue.length, .kind = issue.kind};
        if (issue.start >= removedEnd && sameWordAt(old, issue, lastText, moved.start)) {
            waves.push_back(moved);
        }
    }
    return waves;
}

/// @brief Move the spelling waves of a paragraph with an edit made in it
///
/// The waves before the edit stay where they are. Those after it go with the text after
/// it, which ends the last paragraph of the edit (the same one, when the edit put in no new
/// paragraph). A wave goes only with its word as it was.
/// @param first The paragraph (with waves for its text before the edit)
/// @param offset Where the edit starts in it
/// @param charsRemoved How much text the edit removed
/// @param last The paragraph holding the end of the edit
void moveSpellingWaves(const QTextBlock& first, int offset, int charsRemoved,
                       const QTextBlock& last) {
    ParagraphCheck& check = ParagraphData::find(first)->spelling;
    const QString old = std::exchange(check.text, QString());
    const std::vector<TextHighlight> issues = std::exchange(check.issues, {});
    const QString text = first.text();
    const QString lastText = last == first ? text : last.text();

    for (const TextHighlight& issue : issues) {
        if (issue.start + issue.length <= offset && sameWordAt(old, issue, text, issue.start)) {
            check.issues.push_back(issue);
        }
    }
    std::vector<TextHighlight> lastWaves =
        wavesAfterEdit(old, issues, offset + charsRemoved, lastText);
    if (last == first) {
        std::ranges::move(lastWaves, std::back_inserter(check.issues));
    } else if (!lastWaves.empty()) {
        ParagraphCheck& lastCheck = ParagraphData::of(last)->spelling;
        if (lastCheck.issuesFor(lastText) == nullptr) {
            lastCheck.issues = std::move(lastWaves);
            lastCheck.text = lastText;
            lastCheck.current = false;
        }
    }
    if (!check.issues.empty()) {
        check.text = text;
    }
}

/// @brief How the book's dictionary checks a text
struct BookChecking {
    const core::BookDictionary* dictionary = nullptr;  ///< Its words are right; nullptr: none
    bool rules = true;  ///< The places breaking its rules are marked
};

/// @brief The spelling issues of a text (one paragraph): its misspelled words, but those the
///        book's dictionary takes for right, and the places breaking a spelling rule of the
///        book, but those ignored (Ignore All); a place breaking a rule is marked in place of
///        the misspellings it covers. In the order of the text.
/// @param book The book's dictionary, and whether the places breaking its rules are marked
std::vector<TextHighlight> spellingIssuesOf(const SpellCheckService& service,
                                            const BookChecking& book, const QString& text) {
    std::vector<TextHighlight> issues;
    QList<core::RuleDeviation> deviations;
    SpellCheckService::WordFilter alsoRight;
    if (const core::BookDictionary* dictionary = book.dictionary; dictionary != nullptr) {
        alsoRight = [dictionary](const QString& word) { return dictionary->isRight(word); };
        if (book.rules) {
            deviations = dictionary->deviations(text);
        }
        deviations.removeIf([&service](const core::RuleDeviation& deviation) {
            return service.isIgnored(deviation.text);
        });
    }
    for (const SpellErrorInfo& error : service.checkParagraph(text, alsoRight)) {
        const bool covered =
            std::ranges::any_of(deviations, [&error](const core::RuleDeviation& deviation) {
                return error.startPos < deviation.start + deviation.length &&
                       deviation.start < error.startPos + error.length;
            });
        if (!covered) {
            issues.push_back({.start = error.startPos,
                              .length = error.length,
                              .kind = HighlightKind::Spelling});
        }
    }
    for (const core::RuleDeviation& deviation : std::as_const(deviations)) {
        issues.push_back({.start = static_cast<int>(deviation.start),
                          .length = static_cast<int>(deviation.length),
                          .kind = HighlightKind::BookRule});
    }
    std::ranges::stable_sort(issues, std::ranges::less{}, &TextHighlight::start);
    return issues;
}

/// @brief Whether a paragraph's data holds a result of a check for every paragraph of the
///        texts of its notes
bool notesChecked(const std::vector<NoteCheck>& checks, const std::vector<NoteLine>& lines) {
    return std::ranges::all_of(lines, [&checks](const NoteLine& line) {
        return NoteCheck::find(checks, line.id, line.line, line.text) != nullptr;
    });
}

/// @brief Whether new results of the notes' texts change their waves
bool noteWavesChanged(const std::vector<NoteCheck>& before, const std::vector<NoteCheck>& after) {
    return std::ranges::any_of(after, [&before](const NoteCheck& check) {
        const NoteCheck* old = NoteCheck::find(before, check.id, check.line, check.text);
        return old != nullptr ? old->issues != check.issues : !check.issues.empty();
    });
}

/// @brief Make a paragraph an edit went through due for the spelling check, but one with
///        waves for its text (only its format changed): they stay. The waves of the paragraph
///        the edit starts in go with the text (moveSpellingWaves()), those of the others go.
void spellingDueAfterEdit(const QTextBlock& block, ParagraphCheck& check, const TextEdit& edit) {
    if (!check.issues.empty() && check.text == block.text()) {
        return;
    }
    check.current = false;
    if (block.contains(edit.from) && !check.issues.empty()) {
        moveSpellingWaves(block, edit.from - block.position(), edit.charsRemoved, edit.last);
    } else {
        check.issues.clear();
        check.text.clear();
    }
}

/// @brief Check the spelling of the paragraphs of the texts of a paragraph's notes
/// @param book The book's dictionary (spellingIssuesOf())
/// @param checks The paragraph's results (ParagraphData::noteSpelling): replaced by these
/// @param keep Results still for a paragraph's text are kept, not made again
/// @return Whether their waves changed
bool checkNoteSpelling(const SpellCheckService& service, const BookChecking& book,
                       const QTextBlock& block, std::vector<NoteCheck>& checks, bool keep) {
    std::vector<NoteCheck> notes;
    for (NoteLine& line : noteLinesOf(block)) {
        if (const NoteCheck* known = NoteCheck::find(checks, line.id, line.line, line.text);
            keep && known != nullptr) {
            notes.push_back(*known);
            continue;
        }
        NoteCheck& note = notes.emplace_back();
        note.issues = spellingIssuesOf(service, book, line.text);
        note.id = std::move(line.id);
        note.line = line.line;
        note.text = std::move(line.text);
    }
    const bool changed = noteWavesChanged(checks, notes);
    checks = std::move(notes);
    return changed;
}

/// @brief The notes of a paragraph given a new text (the format of their number changed):
///        their paragraphs that changed are checked at once, so the words of the others keep
///        their waves and the list of the issues goes on from them (a fix chosen); with the
///        check off, the paragraph is due
void checkEditedNotes(const SpellCheckService& service, const BookChecking& book,
                      const QTextBlock& block, ParagraphData& paragraphData) {
    if (notesChecked(paragraphData.noteSpelling, noteLinesOf(block))) {
        return;
    }
    if (service.isActive()) {
        checkNoteSpelling(service, book, block, paragraphData.noteSpelling, true);
    } else {
        paragraphData.spelling.current = false;
    }
}

}  // namespace

void BookEditor::setSpellCheckService(SpellCheckService* service)
{
    if (m_spellCheckService == service) {
        return;
    }
    if (m_spellCheckService != nullptr) {
        disconnect(m_spellCheckService, nullptr, this, nullptr);
    }
    m_spellCheckService = service;
    if (m_spellCheckService != nullptr) {
        connect(m_spellCheckService, &SpellCheckService::wordsChanged, this,
                &BookEditor::onSpellingWordsChanged);
        connect(m_spellCheckService, &QObject::destroyed, this,
                &BookEditor::onSpellCheckServiceDestroyed);
        connect(this, &BookEditor::cursorPositionChanged, this,
                &BookEditor::onSpellingCursorMoved, Qt::UniqueConnection);
    }
    onSpellingWordsChanged();
}

SpellCheckService* BookEditor::spellCheckService() const
{
    return m_spellCheckService;
}

void BookEditor::setBookDictionary(const core::BookDictionary* dictionary, bool editable)
{
    m_bookDictionaryEditable = editable;
    if (m_bookDictionary == dictionary) {
        return;
    }
    m_bookDictionary = dictionary;
    requestSpellCheck();
}

void BookEditor::setBookRulesMarked(bool marked)
{
    if (m_bookRulesMarked == marked) {
        return;
    }
    m_bookRulesMarked = marked;
    requestSpellCheck();
}

void BookEditor::requestSpellCheck()
{
    if (!m_textBuffer || m_spellCheckService == nullptr || !m_spellCheckService->isActive()) {
        return;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (ParagraphData* paragraphData = ParagraphData::find(block)) {
            paragraphData->spelling.current = false;
        }
    }
    noteIssuesChanged();
    scheduleSpellCheck(0);
}

bool BookEditor::isSpellCheckPending() const
{
    return m_spellTimer != nullptr && m_spellTimer->isActive();
}

void BookEditor::onSpellingWordsChanged()
{
    if (m_spellCheckService == nullptr || !m_spellCheckService->isActive()) {
        clearSpelling();
        return;
    }
    requestSpellCheck();
}

void BookEditor::onSpellCheckServiceDestroyed()
{
    m_spellCheckService = nullptr;
    clearSpelling();
}

void BookEditor::clearSpelling()
{
    if (m_spellTimer != nullptr) {
        m_spellTimer->stop();
    }
    m_spellTyping = -1;
    if (!m_textBuffer) {
        return;
    }
    bool hadWaves = false;
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (ParagraphData* paragraphData = ParagraphData::find(block)) {
            hadWaves = hadWaves || !paragraphData->spelling.issues.empty() ||
                       !paragraphData->noteSpelling.empty();
            paragraphData->spelling = ParagraphCheck{};
            paragraphData->noteSpelling.clear();
        }
    }
    noteIssuesChanged();
    if (hadWaves) {
        update();
    }
}

void BookEditor::scheduleSpellCheck(int delayMs)
{
    if (m_spellTimer == nullptr) {
        m_spellTimer = new QTimer(this);
        m_spellTimer->setSingleShot(true);
        connect(m_spellTimer, &QTimer::timeout, this, &BookEditor::runSpellCheck);
    }
    // A turn due sooner stays
    if (!m_spellTimer->isActive() || m_spellTimer->remainingTime() > delayMs) {
        m_spellTimer->start(delayMs);
    }
}

void BookEditor::runSpellCheck()
{
    if (!m_textBuffer || m_spellCheckService == nullptr || !m_spellCheckService->isActive() ||
        !isVisible()) {
        return;  // a hidden editor goes on when it is shown (showEvent())
    }

    QElapsedTimer clock;
    clock.start();
    const auto turnIsOver = [&clock]() { return clock.nsecsElapsed() >= SPELL_TURN_NS; };

    // The paragraphs in view first
    const std::pair<size_t, size_t> inView =
        m_viewportManager ? m_viewportManager->visibleRange() : std::pair<size_t, size_t>{0, 0};
    for (QTextBlock block = m_textBuffer->findBlockByNumber(static_cast<int>(inView.first));
         block.isValid() && std::cmp_less_equal(block.blockNumber(), inView.second);
         block = block.next()) {
        if (checkSpellingIfDue(block, inView) && turnIsOver()) {
            scheduleSpellCheck(0);
            return;
        }
    }

    // Then the others, round the text from where the last turn stopped (past the last
    // paragraph: from the first)
    QTextBlock block = m_textBuffer->findBlockByNumber(m_spellNext);
    for (int visited = 0; visited < m_textBuffer->blockCount(); ++visited) {
        if (!block.isValid()) {
            block = m_textBuffer->begin();
        }
        if (checkSpellingIfDue(block, inView) && turnIsOver()) {
            m_spellNext = block.blockNumber() + 1;
            scheduleSpellCheck(0);
            return;
        }
        block = block.next();
    }
    m_spellNext = 0;
}

bool BookEditor::checkSpellingIfDue(const QTextBlock& block, std::pair<size_t, size_t> inView)
{
    if (const ParagraphData* paragraphData = ParagraphData::find(block);
        paragraphData != nullptr && paragraphData->spelling.current) {
        return false;
    }
    const auto number = static_cast<size_t>(block.blockNumber());
    if (checkSpelling(block) && number >= inView.first && number <= inView.second) {
        update();  // its waves in view changed (the paint waits for the event loop)
    }
    return true;
}

bool BookEditor::isCheckedParagraph(const QTextBlock& block) const
{
    return blockObject(block) == TextObject::None &&
           m_paragraphStyles.isChecked(paragraphStyleOf(block.blockFormat()));
}

void BookEditor::checkParagraphsAgain(const std::vector<QTextBlock>& blocks)
{
    bool hadWaves = false;
    for (const QTextBlock& block : blocks) {
        if (ParagraphData* paragraphData = ParagraphData::find(block)) {
            hadWaves = hadWaves || !paragraphData->spelling.issues.empty() ||
                       !paragraphData->grammar.issues.empty() ||
                       !paragraphData->noteSpelling.empty() ||
                       !paragraphData->noteGrammar.empty();
            paragraphData->spelling = ParagraphCheck{};
            paragraphData->grammar = ParagraphCheck{};
            paragraphData->grammarErrors.clear();
            paragraphData->noteSpelling.clear();
            paragraphData->noteGrammar.clear();
        }
    }
    noteIssuesChanged();
    if (m_spellCheckService != nullptr) {
        scheduleSpellCheck(0);
    }
    if (m_grammarCheckService != nullptr) {
        scheduleGrammarCheck(0);
    }
    if (hadWaves) {
        update();
    }
}

bool BookEditor::checkSpelling(const QTextBlock& block)
{
    // A paragraph in a style without checking (Code) has no misspellings
    const QString text = isCheckedParagraph(block) ? block.text() : QString();

    // The word being typed gets its wave when the cursor leaves it
    const int typed = m_spellTyping >= 0 && block.contains(m_spellTyping)
                          ? m_spellTyping - block.position()
                          : -1;
    const BookChecking book{.dictionary = m_bookDictionary, .rules = m_bookRulesMarked};
    std::vector<TextHighlight> issues = spellingIssuesOf(*m_spellCheckService, book, text);
    std::erase_if(issues, [typed](const TextHighlight& issue) {
        return typed > issue.start && typed <= issue.start + issue.length;
    });

    ParagraphData* paragraphData = ParagraphData::of(block);
    ParagraphCheck& check = paragraphData->spelling;
    const std::vector<TextHighlight>* before = check.issuesFor(text);
    bool changed = before != nullptr ? *before != issues : !issues.empty();
    check.issues = std::move(issues);
    check.text = check.issues.empty() ? QString() : text;
    check.current = true;

    // The texts of its notes, a paragraph at a time, also in a paragraph not checked: they
    // are written in their frame, so no word of them is being typed
    changed = checkNoteSpelling(*m_spellCheckService, book, block, paragraphData->noteSpelling,
                                false) ||
              changed;
    noteIssuesChanged();  // one more paragraph checked, at least
    return changed;
}

void BookEditor::adjustSpellingToEdit(int from, int charsRemoved, int charsAdded)
{
    if (!m_textBuffer || m_spellCheckService == nullptr) {
        return;
    }
    const QTextBlock first = m_textBuffer->findBlock(from);
    const QTextBlock last = m_textBuffer->findBlock(from + charsAdded);
    if (!first.isValid()) {
        return;
    }

    // An edit not made by typing (a paste, undo, a replacement) ends the typing
    if (!m_spellTypingEdit && m_spellTyping >= 0) {
        endSpellingTyping();
    }

    const BookChecking book{.dictionary = m_bookDictionary, .rules = m_bookRulesMarked};
    for (QTextBlock block = first; block.isValid(); block = block.next()) {
        // None: a new paragraph, due
        if (ParagraphData* paragraphData = ParagraphData::find(block); paragraphData != nullptr) {
            spellingDueAfterEdit(block, paragraphData->spelling, {.from = from,
                                                                  .charsRemoved = charsRemoved,
                                                                  .last = last});
            checkEditedNotes(*m_spellCheckService, book, block, *paragraphData);
        }
        if (block == last) {
            break;
        }
    }
    noteIssuesChanged();  // the waves moved with the text, or went
    scheduleSpellCheck(SPELL_EDIT_DELAY_MS);
}

void BookEditor::onSpellingCursorMoved()
{
    if (m_spellTypingEdit || m_spellTyping < 0 || !m_textBuffer) {
        return;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid() || block.position() + m_cursorPosition.offset != m_spellTyping) {
        endSpellingTyping();
    }
}

void BookEditor::noteSpellingTyping()
{
    if (!m_textBuffer || m_spellCheckService == nullptr) {
        return;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    m_spellTyping = block.isValid() ? block.position() + m_cursorPosition.offset : -1;
}

void BookEditor::endSpellingTyping()
{
    const QTextBlock typed = m_textBuffer ? m_textBuffer->findBlock(m_spellTyping) : QTextBlock();
    m_spellTyping = -1;
    if (ParagraphData* paragraphData = ParagraphData::find(typed)) {
        paragraphData->spelling.current = false;
        noteIssuesChanged();
    }
    if (m_spellCheckService != nullptr && m_spellCheckService->isActive()) {
        scheduleSpellCheck(0);
    }
}

void BookEditor::checkSpellingAtCursor()
{
    if (!m_textBuffer || m_spellCheckService == nullptr || !m_spellCheckService->isActive()) {
        return;
    }
    if (m_spellTyping >= 0) {
        endSpellingTyping();
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const ParagraphData* known = ParagraphData::find(block);
    if (block.isValid() && (known == nullptr || !known->spelling.current) &&
        checkSpelling(block)) {
        update();
    }
}

void BookEditor::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_spellCheckService != nullptr && m_spellCheckService->isActive()) {
        scheduleSpellCheck(0);
    }
    if (m_grammarCheckService != nullptr && m_grammarCheckService->isActive()) {
        scheduleGrammarCheck(0);
    }
}

}  // namespace kalahari::editor
