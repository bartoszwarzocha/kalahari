// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_checking.cpp
/// @brief BookEditor: what the spelling and grammar checks found - the search for the next
///        issue, the context menu of a misspelled word, the list of the text's issues - and
///        the word read aloud

#include "kalahari/editor/detail/book_editor_checking_internal.h"
#include <kalahari/core/book_dictionary.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/grammar_check_service.h>
#include <kalahari/editor/grammar_error.h>
#include <kalahari/editor/paragraph_data.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/spell_check_service.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_issue.h>

#include <QAction>
#include <QFont>
#include <QFontMetrics>
#include <QLocale>
#include <QMenu>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextOption>
#include <QTimer>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief The issue of @p issues at @p offset (its end included), or nullptr
const TextHighlight* issueAt(const std::vector<TextHighlight>& issues, int offset)
{
    const auto found = std::ranges::find_if(issues, [offset](const TextHighlight& issue) {
        return offset >= issue.start && offset <= issue.start + issue.length;
    });
    return found != issues.end() ? &*found : nullptr;
}

/// @brief How many words the context menu offers in place of a misspelled one
constexpr int MAX_SUGGESTIONS = 5;

/// @brief How many paragraphs a search of the next issue sends at a time (the one it waits
///        for and those after it)
constexpr int ISSUE_SEARCH_AHEAD = static_cast<int>(checking::MAX_GRAMMAR_REQUESTS);

/// @brief The kind of issue a spelling wave marks
TextIssueKind spellingKindOf(const TextHighlight& wave) {
    return wave.kind == HighlightKind::BookRule ? TextIssueKind::BookRule : TextIssueKind::Spelling;
}

}  // anonymous namespace

namespace checking {

QStringList textLines(const QString& text, const QFont& font, int width) {
    QStringList lines;
    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        lines.append(text.mid(line.textStart(), line.textLength()).trimmed());
    }
    layout.endLayout();
    return lines;
}

QString menuText(QString text) {
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

void addNoteLines(const NotePlace& place, int number, std::vector<NoteLine>& lines) {
    int start = 0;
    int line = 0;
    for (QString& text : noteText(place.note.content).split(QLatin1Char('\n'))) {
        const int length = static_cast<int>(text.size());
        lines.push_back({.id = place.note.id,
                         .number = number,
                         .line = line++,
                         .start = start,
                         .text = std::move(text)});
        start += length + 1;
    }
}

std::vector<NoteLine> noteLinesOf(const QTextBlock& block) {
    std::vector<NoteLine> lines;
    for (const NotePlace& place : notesIn(block)) {
        addNoteLines(place, place.position - block.position(), lines);
    }
    return lines;
}

const NoteLine* noteLineAt(const std::vector<NoteLine>& lines, int position) {
    for (const NoteLine& line : lines) {
        if (position >= line.start && position <= line.start + line.text.size()) {
            return &line;
        }
    }
    return nullptr;
}

}  // namespace checking

using checking::addNoteLines;
using checking::GRAMMAR_MESSAGE_CHARS;
using checking::menuText;
using checking::noteLineAt;
using checking::NoteLine;
using checking::noteLinesOf;
using checking::textLines;

// =============================================================================
// The search for the next issue
// =============================================================================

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
    const bool afterSelection = m_issueSearch.afterSelection;
    const CursorPosition from = m_issueSearch.from;

    // An issue's place in the order of its paragraph: its start; one of a note's text right
    // after the note's number, in the order of the note's text
    using Place = std::pair<int, int>;
    const auto ownPlace = [](int start) { return Place{2 * start, 0}; };
    const auto notePlace = [](int number, int start) { return Place{(2 * number) + 1, start}; };
    const Place fromPlace = m_issueSearch.fromNote
                                ? notePlace(from.offset, m_issueSearch.fromNote->start)
                                : ownPlace(from.offset);
    struct Candidate {
        Place place;
        NoteRange range;  ///< Its id empty: in the paragraph's own text
    };

    // Round the text from the paragraph of the cursor back to it, checking the spelling of
    // the paragraphs not checked yet on the way, and waiting for their grammar
    bool wavesChanged = false;
    const int count = m_textBuffer->blockCount();
    QTextBlock block = m_textBuffer->findBlockByNumber(m_issueSearch.paragraph);
    for (int& visited = m_issueSearch.visited; visited <= count; ++visited) {
        if (!block.isValid()) {
            block = m_textBuffer->begin();
        }
        const ParagraphData* known = ParagraphData::find(block);
        if (spelling && (known == nullptr || !known->spelling.current)) {
            wavesChanged = checkSpelling(block) || wavesChanged;
        }

        // A paragraph whose grammar is not known is sent with a few after it; the search
        // waits for its answer while the server is asked
        if (m_grammarCheckService != nullptr && m_grammarCheckService->isActive() &&
            !isGrammarKnown(block)) {
            const int number = block.blockNumber();
            for (int ahead = number; ahead < std::min(count, number + ISSUE_SEARCH_AHEAD);
                 ++ahead) {
                if (!sendGrammarCheck(ahead)) {
                    break;
                }
            }
            if (!isGrammarKnown(block) && !m_grammarRequests.empty()) {
                m_issueSearch.paragraph = number;
                if (wavesChanged) {
                    update();
                }
                return IssueSearch::Searching;
            }
        }

        // The first one wanted: the paragraph of the cursor after it first, before it when
        // back at it; the misspelled words before the grammar issues at the same place. After
        // the cursor: the issues it is in or right after, those of the notes whose numbers
        // follow it
        std::optional<Candidate> first;
        const auto consider = [&first, visited, count](Candidate candidate, bool after) {
            bool wanted = true;
            if (visited == 0) {
                wanted = after;
            } else if (visited == count) {
                wanted = !after;
            }
            if (wanted && (!first || candidate.place < first->place)) {
                first = std::move(candidate);
            }
        };
        const auto considerOwn = [&](const std::vector<TextHighlight>& issues) {
            for (const TextHighlight& issue : issues) {
                const Place place = ownPlace(issue.start);
                consider({place, {QString(), issue.start, issue.length}},
                         afterSelection ? place > fromPlace
                                        : issue.start + issue.length >= from.offset);
            }
        };
        const auto considerNote = [&](const NoteLine& line, const NoteCheck* check) {
            if (check == nullptr) {
                return;
            }
            for (const TextHighlight& issue : check->issues) {
                const int start = line.start + issue.start;
                const Place place = notePlace(line.number, start);
                consider({place, {line.id, start, issue.length}},
                         afterSelection ? place > fromPlace : line.number >= from.offset);
            }
        };
        if (const ParagraphData* paragraphData = ParagraphData::find(block)) {
            if (spelling) {
                considerOwn(paragraphData->spelling.issues);
            }
            if (const auto* grammarIssues = paragraphData->grammar.issuesFor(block.text())) {
                considerOwn(*grammarIssues);
            }
            if (!paragraphData->noteSpelling.empty() || !paragraphData->noteGrammar.empty()) {
                for (const NoteLine& line : noteLinesOf(block)) {
                    if (spelling) {
                        considerNote(line, NoteCheck::find(paragraphData->noteSpelling, line.id,
                                                           line.line, line.text));
                    }
                    considerNote(line, NoteCheck::find(paragraphData->noteGrammar, line.id,
                                                       line.line, line.text));
                }
            }
        }
        if (first) {
            if (first->range.id.isEmpty()) {
                const int paragraph = block.blockNumber();
                const NoteRange& range = first->range;
                selectRange({paragraph, range.start}, {paragraph, range.start + range.length});
            } else {
                selectNoteRange(first->range);
            }
            return IssueSearch::Found;
        }
        block = block.next();
    }
    if (wavesChanged) {
        update();
    }
    return IssueSearch::NotFound;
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

// =============================================================================
// The context menu of a misspelled word
// =============================================================================

std::tuple<QString, int, int> BookEditor::getMisspelledWordAt(int paraIndex, int offset,
                                                              HighlightKind* kind) const
{
    const QTextBlock block = m_textBuffer ? m_textBuffer->findBlockByNumber(paraIndex)
                                          : QTextBlock();
    const ParagraphData* paragraphData = ParagraphData::find(block);
    const QString text = block.text();
    const auto* issues = paragraphData != nullptr ? paragraphData->spelling.issuesFor(text)
                                                  : nullptr;
    const TextHighlight* issue = issues != nullptr ? issueAt(*issues, offset) : nullptr;
    if (issue == nullptr) {
        return {QString(), 0, 0};
    }
    if (kind != nullptr) {
        *kind = issue->kind;
    }
    return {text.mid(issue->start, issue->length), issue->start, issue->start + issue->length};
}

std::tuple<QString, int, int> BookEditor::getMisspelledNoteWordAt(const NoteRange& place,
                                                                  HighlightKind* kind) const
{
    const std::optional<NotePlace> note = noteOf(place.id);
    if (!note) {
        return {};
    }
    const ParagraphData* paragraphData =
        ParagraphData::find(m_textBuffer->findBlock(note->position));
    if (paragraphData == nullptr || paragraphData->noteSpelling.empty()) {
        return {QString(), 0, 0};
    }
    std::vector<NoteLine> lines;
    addNoteLines(*note, 0, lines);
    const NoteLine* line = noteLineAt(lines, place.start);
    const NoteCheck* check =
        line != nullptr
            ? NoteCheck::find(paragraphData->noteSpelling, line->id, line->line, line->text)
            : nullptr;
    if (check == nullptr) {
        return {QString(), 0, 0};
    }
    const TextHighlight* issue = issueAt(check->issues, place.start - line->start);
    if (issue == nullptr) {
        return {QString(), 0, 0};
    }
    if (kind != nullptr) {
        *kind = issue->kind;
    }
    const int start = line->start + issue->start;
    return {line->text.mid(issue->start, issue->length), start, start + issue->length};
}

void BookEditor::addSpellingActions(QMenu& menu, const QString& word,
                                    const std::function<void(const QString&)>& replace)
{
    // The words to put in its place, in bold as in other word processors, in the submenu
    // Suggestions on top of the menu (user's tests of 16.11 and 22.11): the menu opens at once
    // and stays as it opened. The dictionary takes up to a few seconds for some words (names
    // above all), so they are found on a thread of their own; until they are, the submenu has
    // only Loading..., which cannot be chosen, and they take its place in the submenu as soon
    // as they are found, also while it is open. A name of the book written small is known at
    // once: it is in the submenu from the start. The words get free access keys as the submenu
    // shows (gui::WidgetKeys); the other items have their own.
    const QString name =
        m_bookDictionary != nullptr ? m_bookDictionary->nameSpelling(word) : QString();
    const QPointer<BookEditor> editor(this);
    const QPointer<QMenu> shown(&menu);
    //: The submenu on top of the menu of a misspelled word, with the words to put in its
    //: place. In Polish: &Podpowiedzi
    QMenu* words = menu.addMenu(tr("&Suggestions"));
    const QPointer<QMenu> wordsMenu(words);
    const auto wordAction = [editor, replace](QMenu& target, const QString& suggestion) {
        auto* action = new QAction(menuText(suggestion), &target);
        QFont bold = action->font();
        bold.setBold(true);
        action->setFont(bold);
        editor->disableWhileReadOnly(action);  // a read-only text keeps its words
        connect(action, &QAction::triggered, editor.data(),
                [replace, suggestion]() { replace(suggestion); });
        return action;
    };
    if (!name.isEmpty()) {
        words->addAction(wordAction(*words, name));
    }
    //: The only item of the submenu Suggestions of a misspelled word while the dictionary
    //: looks for the words to put in its place; it cannot be chosen. In Polish: Wczytywanie…
    QAction* loading = words->addAction(tr("Loading..."));
    loading->setEnabled(false);
    const auto fill = [editor, shown, wordsMenu, loading, name, wordAction](QStringList found) {
        if (editor.isNull() || wordsMenu.isNull()) {
            return;
        }
        found.removeAll(name);
        const int room = MAX_SUGGESTIONS - (name.isEmpty() ? 0 : 1);
        while (found.size() > room) {
            found.removeLast();
        }
        for (const QString& suggestion : std::as_const(found)) {
            wordsMenu->insertAction(loading, wordAction(*wordsMenu, suggestion));
        }
        if (found.isEmpty() && name.isEmpty()) {
            //: The only item of the submenu Suggestions when the dictionary has no word like
            //: the misspelled one. In Polish: (Brak podpowiedzi)
            loading->setText(tr("(No suggestions)"));
        } else {
            wordsMenu->removeAction(loading);
            loading->deleteLater();
        }
        // Open while they came, they get their access keys as they come in it (the program
        // gives them as a menu shows and as an open menu gets items)
        if (!shown.isNull()) {
            shown->setProperty(SUGGESTIONS_PENDING_PROPERTY, false);
        }
    };
    if (m_spellCheckService == nullptr) {
        fill({});
    } else if (const std::optional<QStringList> known =
                   m_spellCheckService->knownSuggestions(word, MAX_SUGGESTIONS)) {
        fill(*known);
    } else {
        menu.setProperty(SUGGESTIONS_PENDING_PROPERTY, true);
        m_spellCheckService->findSuggestions(word, MAX_SUGGESTIONS, words, fill);
    }
    menu.addSeparator();

    // The word is right from now on: in every document (Ignore All until the application
    // closes, Add to Your Words for good), or in the book (Add to Book Dictionary, in its
    // chapters). Greyed out in a read-only text as well
    QAction* ignore = menu.addAction(tr("&Ignore All"));
    disableWhileReadOnly(ignore);
    connect(ignore, &QAction::triggered, this, [this, word]() {
        if (m_spellCheckService != nullptr) {
            m_spellCheckService->ignoreWord(word);
        }
    });
    if (m_bookDictionary != nullptr && m_bookDictionaryEditable) {
        //: In Polish: Dodaj do &słownika książki
        QAction* book = menu.addAction(tr("Add to &Book Dictionary"));
        book->setToolTip(tr("The word is right in this book only"));
        disableWhileReadOnly(book);
        connect(book, &QAction::triggered, this,
                [this, word]() { emit addToBookDictionaryAsked(word); });
    }
    //: The user's own dictionary, which every book has. In Polish: &Dodaj do Twoich słów
    //: (wszystkie książki)
    QAction* add = menu.addAction(tr("Add to Your &Words (All Books)"));
    disableWhileReadOnly(add);
    connect(add, &QAction::triggered, this, [this, word]() {
        if (m_spellCheckService != nullptr) {
            m_spellCheckService->addToUserDictionary(word);
        }
    });
    // The word as a name of the book, with its forms: the window of the name opens with it
    if (m_bookDictionary != nullptr && m_bookDictionaryEditable) {
        //: Opens the window of a new name of the book's dictionary, with the word in it. In
        //: Polish: Dodaj &imię lub nazwę…
        QAction* addName = menu.addAction(tr("Add Nam&e..."));
        addName->setToolTip(tr("The word is a name of the book: right in all its forms"));
        disableWhileReadOnly(addName);
        connect(addName, &QAction::triggered, this, [this, word]() { emit addNameAsked(word); });
    }
    // The word as the name of a new card, which takes its forms to the book's dictionary; the
    // commands of the cards follow it (addCardMenus())
    menu.addSeparator();
    addCreateCardMenu(menu, word);
}

std::optional<core::RuleDeviation> BookEditor::bookRuleDeviation(const QString& text) const
{
    if (m_bookDictionary == nullptr) {
        return std::nullopt;
    }
    for (const core::RuleDeviation& deviation : m_bookDictionary->deviations(text)) {
        if (deviation.start == 0 && deviation.length == text.size()) {
            return deviation;
        }
    }
    return std::nullopt;
}

void BookEditor::addBookRuleActions(QMenu& menu, const core::RuleDeviation& deviation,
                                    const std::function<void(const QString&)>& replace)
{
    // The rule's form, in bold as the words for a misspelled one; then the rule and the
    // author's note on it, lines that only tell
    QAction* fix = menu.addAction(menuText(deviation.right));
    QFont bold = fix->font();
    bold.setBold(true);
    fix->setFont(bold);
    disableWhileReadOnly(fix);
    connect(fix, &QAction::triggered, this,
            [replace, right = deviation.right]() { replace(right); });
    const core::SpellingRule* rule = m_bookDictionary != nullptr
                                         ? m_bookDictionary->findRule(deviation.ruleId)
                                         : nullptr;
    if (rule != nullptr) {
        //: %1 is the right spelling in quotes, as the rule has it: Book rule: write "Smok"
        menu.addAction(menuText(tr("Book rule: write %1").arg(QLocale().quoteString(rule->right))))
            ->setEnabled(false);
        if (!rule->note.trimmed().isEmpty()) {
            const QFontMetrics metrics(menu.font());
            for (const QString& line :
                 textLines(rule->note.simplified(), menu.font(),
                           metrics.averageCharWidth() * GRAMMAR_MESSAGE_CHARS)) {
                menu.addAction(menuText(line))->setEnabled(false);
            }
        }
    }
    menu.addSeparator();

    // Not marked until the application closes, or the rule is gone
    QAction* ignore = menu.addAction(tr("&Ignore All"));
    disableWhileReadOnly(ignore);
    connect(ignore, &QAction::triggered, this, [this, text = deviation.text]() {
        if (m_spellCheckService != nullptr) {
            m_spellCheckService->ignoreWord(text);
        }
    });
    if (m_bookDictionaryEditable && rule != nullptr) {
        //: Opens the window of the spelling rule of the book. In Polish: Zmień z&asadę…
        QAction* edit = menu.addAction(tr("&Edit Rule..."));
        disableWhileReadOnly(edit);
        connect(edit, &QAction::triggered, this,
                [this, ruleId = rule->id]() { emit editBookRuleAsked(ruleId); });
        QAction* remove = menu.addAction(tr("&Remove Rule"));
        remove->setToolTip(tr("The book's dictionary no longer has this rule"));
        disableWhileReadOnly(remove);
        connect(remove, &QAction::triggered, this,
                [this, ruleId = rule->id]() { emit removeBookRuleAsked(ruleId); });
    }
    menu.addSeparator();
}

void BookEditor::replaceWord(int paraIndex, int startOffset, int endOffset, const QString& replacement)
{
    if (!m_textBuffer || paraIndex >= m_textBuffer->blockCount()) {
        return;
    }

    // Select the word to replace
    SelectionRange range;
    range.start = CursorPosition{paraIndex, startOffset};
    range.end = CursorPosition{paraIndex, endOffset};
    m_selection = range;

    // Replace the word, as one undo step; its annotations stay
    if (replacement.isEmpty()) {
        deleteSelectedText();
    } else {
        insertText(replacement);
    }
}

// =============================================================================
// Issues
// =============================================================================

void BookEditor::describeSpellingIssue(TextIssue& issue) const
{
    if (issue.kind != TextIssueKind::BookRule) {
        return;
    }
    const std::optional<core::RuleDeviation> deviation = bookRuleDeviation(issue.text);
    if (!deviation) {
        return;
    }
    const core::SpellingRule* rule = m_bookDictionary->findRule(deviation->ruleId);
    if (rule == nullptr) {
        return;
    }
    //: %1 is the right spelling in quotes, as the rule has it: Write "Smok"
    issue.message = tr("Write %1").arg(QLocale().quoteString(rule->right));
    issue.shortMessage = tr("Book rule");
    issue.ruleId = rule->id;
    issue.ruleDescription = rule->note.simplified();
    issue.suggestions = {deviation->right};
}

std::vector<TextIssue> BookEditor::textIssues() const
{
    std::vector<TextIssue> issues;
    if (!m_textBuffer) {
        return issues;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        const ParagraphData* paragraphData = ParagraphData::find(block);
        if (paragraphData == nullptr ||
            (paragraphData->spelling.issues.empty() && paragraphData->grammar.issues.empty() &&
             paragraphData->noteSpelling.empty() && paragraphData->noteGrammar.empty())) {
            continue;
        }

        // Those the waves show: made for the paragraph's text as it is
        const QString text = block.text();
        const int paragraph = block.blockNumber();
        const auto first = static_cast<std::ptrdiff_t>(issues.size());
        const auto add = [&issues, &text, paragraph](TextIssueKind kind,
                                                     const TextHighlight& range) -> TextIssue& {
            TextIssue& issue = issues.emplace_back();
            issue.kind = kind;
            issue.paragraph = paragraph;
            issue.start = range.start;
            issue.length = range.length;
            issue.text = text.mid(range.start, range.length);
            return issue;
        };
        if (const auto* words = paragraphData->spelling.issuesFor(text)) {
            for (const TextHighlight& word : *words) {
                describeSpellingIssue(add(spellingKindOf(word), word));
            }
        }
        if (const auto* grammar = paragraphData->grammar.issuesFor(text)) {
            const std::size_t count = std::min(grammar->size(), paragraphData->grammarErrors.size());
            for (std::size_t i = 0; i < count; ++i) {
                const GrammarError& error = paragraphData->grammarErrors[i];
                TextIssue& issue = add(TextIssueKind::Grammar, (*grammar)[i]);
                issue.message = error.message;
                issue.shortMessage = error.shortMessage;
                issue.ruleId = error.ruleId;
                issue.ruleDescription = error.ruleDescription;
                issue.suggestions = error.suggestions;
            }
        }

        // Those of the texts of its notes, their paragraphs one after another
        if (!paragraphData->noteSpelling.empty() || !paragraphData->noteGrammar.empty()) {
            for (const NoteLine& line : noteLinesOf(block)) {
                const auto addInNote = [&](TextIssueKind kind,
                                           const TextHighlight& range) -> TextIssue& {
                    TextIssue& issue = issues.emplace_back();
                    issue.kind = kind;
                    issue.paragraph = paragraph;
                    issue.start = line.start + range.start;
                    issue.length = range.length;
                    issue.text = line.text.mid(range.start, range.length);
                    issue.noteId = line.id;
                    issue.numberOffset = line.number;
                    return issue;
                };
                if (const NoteCheck* words = NoteCheck::find(paragraphData->noteSpelling,
                                                             line.id, line.line, line.text)) {
                    for (const TextHighlight& word : words->issues) {
                        describeSpellingIssue(addInNote(spellingKindOf(word), word));
                    }
                }
                if (const NoteCheck* grammar = NoteCheck::find(paragraphData->noteGrammar,
                                                               line.id, line.line, line.text)) {
                    const std::size_t count =
                        std::min(grammar->issues.size(), grammar->errors.size());
                    for (std::size_t i = 0; i < count; ++i) {
                        const GrammarError& error = grammar->errors[i];
                        TextIssue& issue = addInNote(TextIssueKind::Grammar, grammar->issues[i]);
                        issue.message = error.message;
                        issue.shortMessage = error.shortMessage;
                        issue.ruleId = error.ruleId;
                        issue.ruleDescription = error.ruleDescription;
                        issue.suggestions = error.suggestions;
                    }
                }
            }
        }

        // In the order of the paragraph; at one place the word (put in first) before the
        // grammar issue; those of a note's text right after its number, in the note's order
        const auto place = [](const TextIssue& issue) {
            return issue.inNote() ? std::pair{(2 * issue.numberOffset) + 1, issue.start}
                                  : std::pair{2 * issue.start, 0};
        };
        std::stable_sort(issues.begin() + first, issues.end(),
                         [&place](const TextIssue& a, const TextIssue& b) {
                             return place(a) < place(b);
                         });
    }
    return issues;
}

BookEditor::CheckProgress BookEditor::checkProgress() const
{
    CheckProgress progress;
    if (!m_textBuffer) {
        return progress;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        if (block.length() <= 1 || block.text().trimmed().isEmpty() ||
            !isCheckedParagraph(block)) {
            continue;  // nothing to check
        }
        ++progress.paragraphs;
        if (const ParagraphData* paragraphData = ParagraphData::find(block)) {
            progress.spellingChecked += paragraphData->spelling.current ? 1 : 0;
            progress.grammarChecked += isGrammarKnown(block) ? 1 : 0;  // its notes' too
        }
    }
    return progress;
}

bool BookEditor::selectIssue(const TextIssue& issue)
{
    if (!isIssueAt(issue)) {
        return false;
    }
    if (issue.inNote()) {
        return selectNoteRange({issue.noteId, issue.start, issue.length});
    }
    selectRange({issue.paragraph, issue.start}, {issue.paragraph, issue.start + issue.length});
    return true;
}

bool BookEditor::replaceIssue(const TextIssue& issue, const QString& replacement)
{
    if (refusesChange() || !isIssueAt(issue)) {
        return false;
    }
    if (issue.inNote()) {
        return replaceInNote({issue.noteId, issue.start, issue.length}, replacement);
    }
    replaceWord(issue.paragraph, issue.start, issue.start + issue.length, replacement);
    return true;
}

bool BookEditor::isIssueAt(const TextIssue& issue) const
{
    if (!m_textBuffer || issue.length <= 0 || issue.start < 0) {
        return false;
    }
    if (issue.inNote()) {
        const std::optional<NotePlace> note = noteOf(issue.noteId);
        const QString text = note ? noteText(note->note.content) : QString();
        return issue.start + issue.length <= text.size() &&
               QStringView(text).mid(issue.start, issue.length) == issue.text;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(issue.paragraph);
    return block.isValid() && issue.start + issue.length <= block.length() - 1 &&
           QStringView(block.text()).mid(issue.start, issue.length) == issue.text;
}

void BookEditor::selectRange(const CursorPosition& start, const CursorPosition& end)
{
    clearSelection();
    setCursorPosition(end);
    m_selectionAnchor = start;
    setSelection({start, end});
    ensureCursorVisible();
    update();
}

void BookEditor::noteIssuesChanged()
{
    m_noteIssueMarksStale = true;
    if (m_issuesTimer == nullptr) {
        m_issuesTimer = new QTimer(this);
        m_issuesTimer->setSingleShot(true);
        m_issuesTimer->setInterval(0);
        connect(m_issuesTimer, &QTimer::timeout, this, &BookEditor::issuesChanged);
    }
    if (!m_issuesTimer->isActive()) {
        m_issuesTimer->start();
    }
}

void BookEditor::updateNoteIssueMarks()
{
    if (!m_noteIssueMarksStale) {
        return;
    }
    m_noteIssueMarksStale = false;
    m_noteIssueMarks.clear();
    if (!m_textBuffer) {
        return;
    }
    for (QTextBlock block = m_textBuffer->begin(); block.isValid(); block = block.next()) {
        const ParagraphData* paragraphData = ParagraphData::find(block);
        if (paragraphData == nullptr ||
            (paragraphData->noteSpelling.empty() && paragraphData->noteGrammar.empty())) {
            continue;
        }
        for (const NoteLine& line : noteLinesOf(block)) {
            for (const std::vector<NoteCheck>* checks :
                 {&paragraphData->noteSpelling, &paragraphData->noteGrammar}) {
                if (const NoteCheck* check =
                        NoteCheck::find(*checks, line.id, line.line, line.text)) {
                    std::vector<TextHighlight>& marks = m_noteIssueMarks[line.id];
                    for (const TextHighlight& issue : check->issues) {
                        marks.push_back({line.start + issue.start, issue.length, issue.kind});
                    }
                }
            }
        }
    }
}

// =============================================================================
// Reading aloud
// =============================================================================

void BookEditor::setSpokenWord(int paragraph, int offset, int length)
{
    if (m_renderPipeline) {
        m_renderPipeline->setSpokenWord(paragraph, offset, length);
    }
}

void BookEditor::setRepetitionMarks(const std::vector<RepetitionMark>& marks,
                                    RepetitionMarkStyle style)
{
    m_repetitionMarks = marks;
    if (m_renderPipeline) {
        m_renderPipeline->setRepetitionMarks(marks, style);
    }
    update();
}

}  // namespace kalahari::editor
