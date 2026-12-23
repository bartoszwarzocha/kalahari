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
#include <QHash>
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
#include <span>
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

/// @brief The kind of issue a spelling wave marks
TextIssueKind spellingKindOf(const TextHighlight& wave) {
    return wave.kind == HighlightKind::BookRule ? TextIssueKind::BookRule : TextIssueKind::Spelling;
}

/// @brief Put the words found in place of the item Loading... of the submenu Suggestions of
///        a misspelled word: the name of the book @p name, when the word is one written small,
///        and the others up to MAX_SUGGESTIONS; (No suggestions) without any
/// @param wordAction The item of a word
void fillSuggestions(QMenu& words, QAction* loading, const QString& name, QStringList found,
                     const std::function<QAction*(QMenu&, const QString&)>& wordAction)
{
    found.removeAll(name);
    const int room = MAX_SUGGESTIONS - (name.isEmpty() ? 0 : 1);
    while (found.size() > room) {
        found.removeLast();
    }
    for (const QString& suggestion : std::as_const(found)) {
        words.insertAction(loading, wordAction(words, suggestion));
    }
    if (found.isEmpty() && name.isEmpty()) {
        //: The only item of the submenu Suggestions when the dictionary has no word like
        //: the misspelled one. In Polish: (Brak podpowiedzi)
        loading->setText(BookEditor::tr("(No suggestions)"));
    } else {
        words.removeAction(loading);
        loading->deleteLater();
    }
}

/// @brief An issue of a range of a text: of the paragraph's own text, or of a line of a
///        note's text
/// @param where The issue's paragraph; in a note's text its note, the place of its number,
///        and the start of the line in the note's text
TextIssue issueOf(const TextIssue& where, const QString& text, TextIssueKind kind,
                  const TextHighlight& range)
{
    TextIssue issue = where;
    issue.kind = kind;
    issue.start = where.start + range.start;
    issue.length = range.length;
    issue.text = text.mid(range.start, range.length);
    return issue;
}

/// @brief A grammar issue with what its error says: its messages, its rule and the words to
///        put in its place
TextIssue withError(TextIssue issue, const GrammarError& error)
{
    issue.message = error.message;
    issue.shortMessage = error.shortMessage;
    issue.ruleId = error.ruleId;
    issue.ruleDescription = error.ruleDescription;
    issue.suggestions = error.suggestions;
    return issue;
}

/// @brief Sort the issues of a paragraph in its order; at one place the word (put in first)
///        before the grammar issue; those of a note's text right after its number, in the
///        note's order
void sortByPlace(std::span<TextIssue> issues)
{
    const auto place = [](const TextIssue& issue) {
        return issue.inNote() ? std::pair{(2 * issue.numberOffset) + 1, issue.start}
                              : std::pair{2 * issue.start, 0};
    };
    std::ranges::stable_sort(issues, std::less{}, place);
}

/// @brief Add the marks of the issues of a line of a note's text, its spelling and its
///        grammar, to the marks of the issues of the notes' texts
void addNoteIssueMarks(const checking::NoteLine& line, const ParagraphData& paragraphData,
                       QHash<QString, std::vector<TextHighlight>>& marks)
{
    for (const std::vector<NoteCheck>* checks :
         {&paragraphData.noteSpelling, &paragraphData.noteGrammar}) {
        if (const NoteCheck* check = NoteCheck::find(*checks, line.id, line.line, line.text)) {
            std::vector<TextHighlight>& lineMarks = marks[line.id];
            for (const TextHighlight& issue : check->issues) {
                lineMarks.push_back({.start = line.start + issue.start,
                                     .length = issue.length,
                                     .kind = issue.kind});
            }
        }
    }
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
    addSuggestionsMenu(menu, word, replace);
    menu.addSeparator();
    addDictionaryActions(menu, word);
    // The word as the name of a new card, which takes its forms to the book's dictionary; the
    // commands of the cards follow it (addCardMenus())
    menu.addSeparator();
    addCreateCardMenu(menu, word);
}

void BookEditor::addSuggestionsMenu(QMenu& menu, const QString& word,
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
        fillSuggestions(*wordsMenu, loading, name, std::move(found), wordAction);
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
}

void BookEditor::addDictionaryActions(QMenu& menu, const QString& word)
{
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
    range.start = CursorPosition{.paragraph = paraIndex, .offset = startOffset};
    range.end = CursorPosition{.paragraph = paraIndex, .offset = endOffset};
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
        if (const ParagraphData* paragraphData = ParagraphData::find(block)) {
            const std::size_t first = issues.size();
            addOwnIssues(block, *paragraphData, issues);
            addNoteIssues(block, *paragraphData, issues);
            sortByPlace(std::span(issues).subspan(first));
        }
    }
    return issues;
}

void BookEditor::addOwnIssues(const QTextBlock& block, const ParagraphData& paragraphData,
                              std::vector<TextIssue>& issues) const
{
    // Those the waves show: made for the paragraph's text as it is
    const QString text = block.text();
    TextIssue where;
    where.paragraph = block.blockNumber();
    if (const auto* words = paragraphData.spelling.issuesFor(text)) {
        for (const TextHighlight& word : *words) {
            TextIssue& issue = issues.emplace_back(issueOf(where, text, spellingKindOf(word), word));
            describeSpellingIssue(issue);
        }
    }
    if (const auto* grammar = paragraphData.grammar.issuesFor(text)) {
        const std::size_t count = std::min(grammar->size(), paragraphData.grammarErrors.size());
        for (std::size_t i = 0; i < count; ++i) {
            issues.push_back(withError(issueOf(where, text, TextIssueKind::Grammar, (*grammar)[i]),
                                       paragraphData.grammarErrors[i]));
        }
    }
}

void BookEditor::addNoteIssues(const QTextBlock& block, const ParagraphData& paragraphData,
                               std::vector<TextIssue>& issues) const
{
    // Those of the texts of its notes, their paragraphs one after another
    if (paragraphData.noteSpelling.empty() && paragraphData.noteGrammar.empty()) {
        return;
    }
    for (const NoteLine& line : noteLinesOf(block)) {
        TextIssue where;
        where.paragraph = block.blockNumber();
        where.start = line.start;
        where.noteId = line.id;
        where.numberOffset = line.number;
        if (const NoteCheck* words =
                NoteCheck::find(paragraphData.noteSpelling, line.id, line.line, line.text)) {
            for (const TextHighlight& word : words->issues) {
                TextIssue& issue =
                    issues.emplace_back(issueOf(where, line.text, spellingKindOf(word), word));
                describeSpellingIssue(issue);
            }
        }
        if (const NoteCheck* grammar =
                NoteCheck::find(paragraphData.noteGrammar, line.id, line.line, line.text)) {
            const std::size_t count = std::min(grammar->issues.size(), grammar->errors.size());
            for (std::size_t i = 0; i < count; ++i) {
                issues.push_back(
                    withError(issueOf(where, line.text, TextIssueKind::Grammar, grammar->issues[i]),
                              grammar->errors[i]));
            }
        }
    }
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
        return selectNoteRange({.id = issue.noteId, .start = issue.start, .length = issue.length});
    }
    selectRange({.paragraph = issue.paragraph, .offset = issue.start},
                {.paragraph = issue.paragraph, .offset = issue.start + issue.length});
    return true;
}

bool BookEditor::replaceIssue(const TextIssue& issue, const QString& replacement)
{
    if (refusesChange() || !isIssueAt(issue)) {
        return false;
    }
    if (issue.inNote()) {
        return replaceInNote({.id = issue.noteId, .start = issue.start, .length = issue.length},
                             replacement);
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
    setSelection({.start = start, .end = end});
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
            addNoteIssueMarks(line, *paragraphData, m_noteIssueMarks);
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
