// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_search.cpp
/// @brief BookEditor: find and replace

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/find_replace_bar.h>
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/search_forms.h>
#include <kalahari/editor/text_footnotes.h>

#include <QScrollBar>
#include <QTextBlock>

#include <cstddef>
#include <memory>
#include <optional>

namespace kalahari::editor {

// =============================================================================
// Find/Replace (Phase 9.4-9.6)
// =============================================================================

void BookEditor::setupFindReplace()
{
    m_searchEngine = std::make_unique<SearchEngine>(this);
    m_searchEngine->setDocument(m_textBuffer.get());

    // Phase 12.3: Connect search engine to pipeline
    if (m_renderPipeline) {
        m_renderPipeline->setSearchEngine(m_searchEngine.get());
    }

    // Create FindReplaceBar (will be shown when needed), with an arrow pointer over its
    // buttons instead of the editor's I-beam
    m_findReplaceBar = new FindReplaceBar(this);
    m_findReplaceBar->setCursor(Qt::ArrowCursor);
    m_findReplaceBar->setSearchEngine(m_searchEngine.get());
    m_findReplaceBar->setFormsOf([this](const QString& text) {
        return formsToFind(text, m_bookDictionary, m_spellCheckService);
    });
    // Find/Replace performs its edits directly on the document, which QTextDocument's
    // native undo records
    m_findReplaceBar->hide();

    connect(m_findReplaceBar, &FindReplaceBar::navigateToMatch,
            this, &BookEditor::onNavigateToMatch);
    connect(m_findReplaceBar, &FindReplaceBar::textReplaced,
            this, &BookEditor::onTextReplaced);
    connect(m_findReplaceBar, &FindReplaceBar::closed,
            this, &BookEditor::hideFindReplace);
    connect(m_findReplaceBar, &FindReplaceBar::textFocusRequested,
            this, [this]() { setFocus(); });
    connect(m_findReplaceBar, &FindReplaceBar::colorSettingsRequested,
            this, &BookEditor::searchColorsRequested);
    connect(m_searchEngine.get(), &SearchEngine::matchesChanged,
            this, [this]() { update(); });  // Repaint on match change
    connect(m_searchEngine.get(), &SearchEngine::aboutToReplaceAll, this, [this](int count) {
        emit aboutToReplaceAll(m_searchEngine->searchText(), m_searchEngine->replaceText(), count);
    });

    recordReplacementCursors(*m_searchEngine);
    syncSearchOrigin();
}

void BookEditor::recordReplacementCursors(SearchEngine& engine)
{
    // Undoing a replacement brings back the cursor and selection it was made with, redoing
    // it the cursor at the end of the replaced text: after undoing Replace All QTextDocument
    // would put the cursor at the start of the text. Of the step's undo items, the first is
    // undone last and the last redone last.
    connect(&engine, &SearchEngine::replacementStepBegun, this, [this, &engine]() {
        engine.document()->appendUndoItem(new CallbackUndoItem(
            [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
                m_stepCursor = state;
            }));
    });
    connect(&engine, &SearchEngine::replacementStepEnding, this, [this, &engine]() {
        engine.document()->appendUndoItem(new CallbackUndoItem(
            [this, state = StepCursor{.cursor = replacedTextEnd(engine.replacementEnd()),
                                      .selection = {}}] { m_stepCursor = state; }));
    });
}

SearchEngine* BookEditor::searchEngine() const
{
    return m_searchEngine.get();
}

void BookEditor::syncSearchOrigin()
{
    // The text of a note shown selected while its number is selected
    if (m_noteSelection && !isNoteNumberSelected(m_noteSelection->id)) {
        m_noteSelection.reset();
        update();
    }
    if (!m_searchEngine || !m_textBuffer) {
        return;
    }

    // Find Next goes on from the selection, or from the cursor without one; a selected
    // match is the current one
    const SelectionRange range = hasSelection() ? m_selection.normalized()
                                                : SelectionRange{.start = m_cursorPosition,
                                                                 .end = m_cursorPosition};
    m_searchEngine->setOrigin(
        static_cast<size_t>(editor::calculateAbsolutePosition(m_textBuffer.get(), range.start)),
        static_cast<size_t>(editor::calculateAbsolutePosition(m_textBuffer.get(), range.end)),
        m_noteSelection);
}

QString BookEditor::searchTextFromSelection() const
{
    // The search goes paragraph by paragraph: text across paragraphs would never be found.
    // A line break would show in the field as a space, which it does not find. A note's
    // number selected for a range of its text (a match): that text.
    QString text;
    if (m_noteSelection) {
        if (const std::optional<NotePlace> place = noteOf(m_noteSelection->id)) {
            text = noteText(place->note.content)
                       .mid(m_noteSelection->start, m_noteSelection->length);
        }
    } else if (hasSelection() && m_selection.start.paragraph == m_selection.end.paragraph) {
        text = selectedText();
    }
    return text.contains(QChar::LineSeparator) ? QString() : text;
}

void BookEditor::takeSearchTextFromSelection()
{
    if (const QString text = searchTextFromSelection(); !text.isEmpty()) {
        m_findReplaceBar->setSearchText(text);
    }
}

void BookEditor::showFind()
{
    if (m_findReplaceBar == nullptr) {
        setupFindReplace();
    }

    takeSearchTextFromSelection();
    openFindBar(false);
    m_findReplaceBar->focusSearchInput();
}

void BookEditor::showFindReplace()
{
    if (m_findReplaceBar == nullptr) {
        setupFindReplace();
    }

    // A read-only text is only searched
    takeSearchTextFromSelection();
    openFindBar(!m_readOnly);
    m_findReplaceBar->focusSearchInput();
}

void BookEditor::openFindBar(bool replace)
{
    if (replace) {
        m_findReplaceBar->showFindReplace();
    } else {
        m_findReplaceBar->showFind();
    }
    placeFindReplaceBar();
    m_findReplaceBar->show();
}

bool BookEditor::resumeSearch()
{
    if (m_searchEngine && m_searchEngine->isActive()) {
        return true;
    }

    // Without a search term, open the bar to type one
    if (m_findReplaceBar == nullptr || m_findReplaceBar->searchText().isEmpty()) {
        showFind();
        return false;
    }

    // The bar was closed (Esc): it shows again, in its mode and with its text, and the keys
    // stay in the text, as F3 goes on in Word, the browsers and the code editors
    openFindBar(m_findReplaceBar->isReplaceMode());
    return m_searchEngine->isActive();
}

void BookEditor::placeFindReplaceBar()
{
    const int scrollBarWidth = m_verticalScrollBar != nullptr
                                   ? m_verticalScrollBar->sizeHint().width()
                                   : 0;
    const int barWidth = qMax(0, width() - scrollBarWidth);
    const int barHeight = m_findReplaceBar->hasHeightForWidth()
                              ? m_findReplaceBar->heightForWidth(barWidth)
                              : m_findReplaceBar->sizeHint().height();
    m_findReplaceBar->setGeometry(0, 0, barWidth, barHeight);
    setTopBarHeight(barHeight);
}

int BookEditor::findReplaceBarHeight() const
{
    return m_findReplaceBar != nullptr && !m_findReplaceBar->isHidden() ? m_findReplaceBar->height()
                                                                        : 0;
}

void BookEditor::setTopBarHeight(int height)
{
    if (!m_renderPipeline || !m_viewportManager) {
        return;
    }
    m_renderPipeline->setConfigTopBarHeight(height);
    updateScrollBarRange();
    setScrollOffset(scrollOffset());  // within the new scroll range
}

void BookEditor::findNext()
{
    if (!resumeSearch()) {
        return;
    }
    auto match = m_searchEngine->nextMatch();
    if (match.isValid()) {
        onNavigateToMatch(match);
    }
}

void BookEditor::findPrevious()
{
    if (!resumeSearch()) {
        return;
    }
    auto match = m_searchEngine->previousMatch();
    if (match.isValid()) {
        onNavigateToMatch(match);
    }
}

void BookEditor::hideFindReplace()
{
    if (m_findReplaceBar != nullptr) {
        m_findReplaceBar->hide();
    }
    setTopBarHeight(0);
    if (m_searchEngine) {
        m_searchEngine->clear();
    }
    update();  // Clear highlights
    setFocus();
}

void BookEditor::onNavigateToMatch(const SearchMatch& match)
{
    // In a note's text: the note's number selected, the match in its text
    if (match.inNote()) {
        selectNoteRange({.id = match.noteId,
                         .start = match.noteOffset,
                         .length = static_cast<int>(match.length)});
        return;
    }

    // Move cursor to match position
    const CursorPosition newPos{.paragraph = match.paragraph, .offset = match.paragraphOffset};
    setCursorPosition(newPos);

    // Select the match
    const CursorPosition endPos{.paragraph = match.paragraph,
                                .offset = match.paragraphOffset + static_cast<int>(match.length)};
    const SelectionRange newSelection{.start = newPos, .end = endPos};
    setSelection(newSelection);

    ensureCursorVisible();
    update();
}

bool BookEditor::goToSearchMatch(const SearchMatch& match)
{
    if (!m_textBuffer || !match.isValid()) {
        return false;
    }
    // The match where it was found: the same text there
    const auto length = static_cast<int>(match.length);
    if (match.inNote()) {
        const std::optional<NotePlace> place = findNote(*m_textBuffer, match.noteId);
        if (!place ||
            noteText(place->note.content).mid(match.noteOffset, length) != match.matchedText) {
            return false;
        }
    } else {
        const QTextBlock block = m_textBuffer->findBlockByNumber(match.paragraph);
        if (!block.isValid() ||
            block.text().mid(match.paragraphOffset, length) != match.matchedText) {
            return false;
        }
    }
    onNavigateToMatch(match);
    return true;
}

int BookEditor::replaceAllInText(const QString& searchText, const QString& replaceText,
                                 const SearchOptions& options)
{
    if (m_readOnly || !m_textBuffer || searchText.isEmpty()) {
        return 0;
    }
    SearchEngine engine;
    engine.setDocument(m_textBuffer.get());
    engine.setSearchText(searchText);
    engine.setReplaceText(replaceText);
    engine.setOptions(options);
    connect(&engine, &SearchEngine::aboutToReplaceAll, this,
            [this, &searchText, &replaceText](int count) {
                emit aboutToReplaceAll(searchText, replaceText, count);
            });
    recordReplacementCursors(engine);
    const int count = engine.replaceAll();
    if (count > 0) {
        finishReplacement(engine.replacementEnd());
    }
    return count;
}

CursorPosition BookEditor::replacedTextEnd(int end) const
{
    const QTextBlock block =
        end >= 0 && m_textBuffer ? m_textBuffer->findBlock(end) : QTextBlock();
    return block.isValid()
               ? CursorPosition{.paragraph = block.blockNumber(), .offset = end - block.position()}
               : m_cursorPosition;
}

void BookEditor::onTextReplaced()
{
    finishReplacement(m_searchEngine ? m_searchEngine->replacementEnd() : -1);
}

void BookEditor::finishReplacement(int end)
{
    // The cursor goes to the end of the replaced text, after Replace All to the end of the
    // last replacement: where it stood, at the end of the match, the replacement may be
    // longer or shorter, and the cursor would land inside a word
    clearSelection();
    m_cursorPosition = validateCursorPosition(replacedTextEnd(end));

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    emit cursorPositionChanged(m_cursorPosition);
}

}  // namespace kalahari::editor
