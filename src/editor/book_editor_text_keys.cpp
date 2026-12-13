// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_text_keys.cpp
/// @brief BookEditor: the keys of the text (text_keys.h) - what each does, and where the
///        moves by words, lines and paragraphs take the cursor

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/text_tables.h>

#include <QTextLine>

#include <algorithm>

namespace kalahari::editor {

namespace {

/// @brief A character words are made of: a letter or a digit, with its marks
bool isWordCharacter(QChar ch) {
    return ch.isLetterOrNumber() || ch.isMark();
}

/// @brief A line break in a paragraph (Shift+Enter): moves by words stop at it as at the
///        end of a paragraph
bool isLineBreak(QChar ch) {
    return ch == QChar::LineSeparator;
}


/// @brief The text of paragraph @p paragraph of a document
QString paragraphTextOf(const QTextDocument& doc, int paragraph) {
    return doc.findBlockByNumber(paragraph).text();
}

/// @brief The last paragraph of a document
int lastParagraphOf(const QTextDocument& doc) {
    return doc.blockCount() - 1;
}

/// @brief Where a move by a word to the left goes: back over the spaces and punctuation, then
///        over the word; at the start of a paragraph to the end of the one before, at the start
///        of a line after a line break to the end of the line before
CursorPosition wordLeftOf(const QTextDocument& doc, const CursorPosition& position) {
    if (position.offset == 0) {
        return position.paragraph == 0
                   ? position
                   : CursorPosition{.paragraph = position.paragraph - 1,
                                    .offset = static_cast<int>(
                                        paragraphTextOf(doc, position.paragraph - 1).size())};
    }
    const QString text = paragraphTextOf(doc, position.paragraph);
    int offset = position.offset;
    if (isLineBreak(text.at(offset - 1))) {
        return {.paragraph = position.paragraph, .offset = offset - 1};
    }
    while (offset > 0 && !isWordCharacter(text.at(offset - 1)) &&
           !isLineBreak(text.at(offset - 1))) {
        --offset;
    }
    while (offset > 0 && isWordCharacter(text.at(offset - 1))) {
        --offset;
    }
    return {.paragraph = position.paragraph, .offset = offset};
}

/// @brief Where a move by a word to the right goes: over the rest of the word, then over the
///        spaces and punctuation; at the end of a paragraph to the start of the next one, at the
///        end of a line before a line break to the start of the line after it
CursorPosition wordRightOf(const QTextDocument& doc, const CursorPosition& position) {
    const QString text = paragraphTextOf(doc, position.paragraph);
    const auto length = static_cast<int>(text.size());
    if (position.offset >= length) {
        return position.paragraph < lastParagraphOf(doc)
                   ? CursorPosition{.paragraph = position.paragraph + 1, .offset = 0}
                   : position;
    }
    int offset = position.offset;
    if (isLineBreak(text.at(offset))) {
        return {.paragraph = position.paragraph, .offset = offset + 1};
    }
    while (offset < length && isWordCharacter(text.at(offset))) {
        ++offset;
    }
    while (offset < length && !isWordCharacter(text.at(offset)) && !isLineBreak(text.at(offset))) {
        ++offset;
    }
    return {.paragraph = position.paragraph, .offset = offset};
}

/// @brief Where a move back to the start of a word goes: back over what is not a word,
///        paragraph breaks too, then over the word
CursorPosition wordStartBefore(const QTextDocument& doc, const CursorPosition& position) {
    CursorPosition to = position;
    QString paragraphText = paragraphTextOf(doc, to.paragraph);
    while (to.offset == 0 || !isWordCharacter(paragraphText.at(to.offset - 1))) {
        if (to.offset > 0) {
            --to.offset;
        } else if (to.paragraph > 0) {
            --to.paragraph;
            paragraphText = paragraphTextOf(doc, to.paragraph);
            to.offset = static_cast<int>(paragraphText.size());
        } else {
            return to;  // The start of the text
        }
    }
    while (to.offset > 0 && isWordCharacter(paragraphText.at(to.offset - 1))) {
        --to.offset;
    }
    return to;
}

/// @brief Where a move on to the end of a word goes: over what is not a word, paragraph
///        breaks too, then over the word
CursorPosition wordEndAfter(const QTextDocument& doc, const CursorPosition& position) {
    CursorPosition to = position;
    QString paragraphText = paragraphTextOf(doc, to.paragraph);
    while (to.offset >= paragraphText.size() || !isWordCharacter(paragraphText.at(to.offset))) {
        if (to.offset < paragraphText.size()) {
            ++to.offset;
        } else if (to.paragraph < lastParagraphOf(doc)) {
            ++to.paragraph;
            paragraphText = paragraphTextOf(doc, to.paragraph);
            to.offset = 0;
        } else {
            return to;  // The end of the text
        }
    }
    while (to.offset < paragraphText.size() && isWordCharacter(paragraphText.at(to.offset))) {
        ++to.offset;
    }
    return to;
}

/// @brief Where a move up by a paragraph goes: the start of the paragraph, or of the one
///        before when the cursor is at its start
CursorPosition paragraphUpOf(const CursorPosition& position) {
    if (position.offset > 0) {
        return {.paragraph = position.paragraph, .offset = 0};
    }
    return position.paragraph > 0 ? CursorPosition{.paragraph = position.paragraph - 1, .offset = 0}
                                  : position;
}

/// @brief Where a move down by a paragraph goes: the start of the next paragraph, or the end
///        of the last one
CursorPosition paragraphDownOf(const QTextDocument& doc, const CursorPosition& position) {
    if (position.paragraph < lastParagraphOf(doc)) {
        return {.paragraph = position.paragraph + 1, .offset = 0};
    }
    return {.paragraph = position.paragraph,
            .offset = static_cast<int>(paragraphTextOf(doc, position.paragraph).size())};
}

/// @brief Where a move on to the end of a paragraph goes: the end of the paragraph, or of the
///        next one when the cursor is at its end
CursorPosition paragraphEndAfter(const QTextDocument& doc, const CursorPosition& position) {
    const auto length = static_cast<int>(paragraphTextOf(doc, position.paragraph).size());
    if (position.offset < length) {
        return {.paragraph = position.paragraph, .offset = length};
    }
    if (position.paragraph < lastParagraphOf(doc)) {
        return {.paragraph = position.paragraph + 1,
                .offset = static_cast<int>(paragraphTextOf(doc, position.paragraph + 1).size())};
    }
    return position;
}

}  // namespace

void BookEditor::performTextKey(TextKeyAction action, bool select)
{
    if (!editByTextKey(action)) {
        moveByTextKey(action, select);
    }
}

bool BookEditor::editByTextKey(TextKeyAction action)
{
    using Action = TextKeyAction;

    // What changes the text or only the view
    switch (action) {
    case Action::None:
        return true;
    case Action::ScrollPageUp:
        scrollByViewHeight(-1.0);
        return true;
    case Action::ScrollPageDown:
        scrollByViewHeight(1.0);
        return true;
    case Action::ScrollToStart:
        scrollTo(0.0, false);
        return true;
    case Action::ScrollToEnd:
        // To the end of the text, not into the blank paper below it (as Ctrl+End)
        if (m_viewportManager) {
            scrollTo(textEndScrollPosition(), false);
        }
        return true;
    case Action::CenterCursor:
        centerCursorInView();
        return true;
    case Action::DeleteBackward:
        deleteBackward();
        return true;
    case Action::DeleteForward:
        deleteForward();
        return true;
    case Action::DeleteDiacritic:
        deleteDiacritic();
        return true;
    case Action::DeleteWordBackward:
        deleteTo(textKeyTarget(Action::WordLeft, m_cursorPosition));
        return true;
    case Action::DeleteWordForward:
        deleteTo(textKeyTarget(Action::WordRight, m_cursorPosition));
        return true;
    case Action::DeleteToWordStart:
        deleteTo(textKeyTarget(Action::WordStartBackward, m_cursorPosition));
        return true;
    case Action::DeleteToWordEnd:
        deleteTo(textKeyTarget(Action::WordEndForward, m_cursorPosition));
        return true;
    case Action::DeleteToLineStart:
        deleteToLineStart();
        return true;
    case Action::KillToParagraphEnd:
        killToParagraphEnd();
        return true;
    case Action::NewParagraph:
        insertNewline();
        return true;
    case Action::NewLine:
        insertLineBreak();
        return true;
    case Action::OpenLine:
        // The paragraph break goes after the cursor
        insertNewline();
        moveCursorLeft();
        return true;
    case Action::Tab:
        typeText(QStringLiteral("\t"));
        return true;
    case Action::Transpose:
        transposeCharacters();
        return true;
    case Action::Yank:
        yank();
        return true;
    case Action::MoveUp:
    case Action::MoveDown:
        moveParagraphsOrRows(action == Action::MoveDown);
        return true;
    case Action::Undo:
        undoCommand();
        return true;
    case Action::Redo:
        redoCommand();
        return true;
    case Action::Cut:
        cut();
        return true;
    case Action::Copy:
        copy();
        return true;
    case Action::Paste:
        paste();
        return true;
    case Action::ContextMenu:
        showContextMenuAtCursor();
        return true;
    default:
        return false;  // A move of the cursor
    }
}

void BookEditor::deleteToLineStart()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    // At the start of a line: the character before it, as Backspace
    if (!hasSelection() && lineStartOf(m_cursorPosition) == m_cursorPosition) {
        deleteBackward();
    } else {
        deleteTo(lineStartOf(m_cursorPosition));
    }
}

void BookEditor::moveByTextKey(TextKeyAction action, bool select)
{
    using Action = TextKeyAction;

    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Left and Right take the cursor to the start (end) of the selection, which goes
    if (!select && hasSelection() &&
        (action == Action::CharacterLeft || action == Action::CharacterRight)) {
        const SelectionRange selection = m_selection.normalized();
        m_preferredCursorXValid = false;
        setCursorPosition(action == Action::CharacterLeft ? selection.start : selection.end);
        clearSelection();
        return;
    }

    if (select && m_selection.isEmpty()) {
        m_selectionAnchor = m_cursorPosition;
    }
    switch (action) {
    case Action::CharacterLeft:
        moveCursorLeft();
        break;
    case Action::CharacterRight:
        moveCursorRight();
        break;
    case Action::LineUp:
        moveCursorUp();
        break;
    case Action::LineDown:
        moveCursorDown();
        break;
    case Action::DocumentStart:
        moveCursorToDocStart();
        break;
    case Action::DocumentEnd:
        moveCursorToDocEnd();
        break;
    case Action::PageUp:
        moveCursorPageUp();
        break;
    case Action::PageDown:
        moveCursorPageDown();
        break;
    default:
        m_preferredCursorXValid = false;
        setCursorPosition(textKeyTarget(action, m_cursorPosition));
        break;
    }
    if (select) {
        extendSelection(m_cursorPosition);
    } else {
        clearSelection();
    }
}

CursorPosition BookEditor::textKeyTarget(TextKeyAction action, const CursorPosition& from) const
{
    using Action = TextKeyAction;
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return from;
    }
    const QTextDocument& doc = *m_textBuffer;
    const CursorPosition position = validateCursorPosition(from);
    const int length = paragraphLength(m_textBuffer.get(), position.paragraph);

    switch (action) {
    case Action::WordLeft:
        return wordLeftOf(doc, position);
    case Action::WordRight:
        return wordRightOf(doc, position);
    case Action::WordStartBackward:
        return wordStartBefore(doc, position);
    case Action::WordEndForward:
        return wordEndAfter(doc, position);
    case Action::LineStart:
        return lineStartOf(position);
    case Action::LineEnd:
        return lineEndOf(position);
    case Action::ParagraphStart:
        return {.paragraph = position.paragraph, .offset = 0};
    case Action::ParagraphEnd:
        return {.paragraph = position.paragraph, .offset = length};
    case Action::ParagraphUp:
        return paragraphUpOf(position);
    case Action::ParagraphDown:
        return paragraphDownOf(doc, position);
    case Action::ParagraphEndForward:
        return paragraphEndAfter(doc, position);
    default:
        return position;
    }
}

CursorPosition BookEditor::lineStartOf(const CursorPosition& position) const
{
    const QTextBlock block = m_textBuffer->findBlockByNumber(position.paragraph);
    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return {.paragraph = position.paragraph, .offset = 0};
    }
    const QTextLine line = layout->lineForTextPosition(position.offset);
    return {.paragraph = position.paragraph, .offset = line.isValid() ? line.textStart() : 0};
}

CursorPosition BookEditor::lineEndOf(const CursorPosition& position) const
{
    const QTextBlock block = m_textBuffer->findBlockByNumber(position.paragraph);
    const int length = std::max(0, block.length() - 1);
    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return {.paragraph = position.paragraph, .offset = length};
    }
    const QTextLine line = layout->lineForTextPosition(position.offset);
    if (!line.isValid() || line.lineNumber() == layout->lineCount() - 1) {
        return {.paragraph = position.paragraph, .offset = length};
    }
    // The end of a wrapped line is the start of the next one: the cursor stays on the line
    // before the space the line breaks at, as in QTextCursor
    int end = line.textStart() + line.textLength();
    if (end > line.textStart() && block.text().at(end - 1).isSpace()) {
        --end;
    }
    return {.paragraph = position.paragraph, .offset = end};
}

}  // namespace kalahari::editor
