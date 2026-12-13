// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_autocorrect.cpp
/// @brief BookEditor: the automatic corrections of the text typed (Tools > AutoCorrect
///        Options...)

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/shared_history.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>


#include <functional>
#include <memory>
#include <optional>

namespace kalahari::editor {

AutoCorrectOptions BookEditor::autoCorrectForText() const
{
    AutoCorrectOptions options = m_autoCorrect;
    if (options.sentenceCapitals && !options.languageAbbreviations.empty()) {
        const QString list = abbreviationsLanguage(
            m_textLanguage ? m_textLanguage() : QString(), options.languageAbbreviations);
        if (!list.isEmpty()) {
            options.abbreviations = options.languageAbbreviations.at(list);
        }
    }
    return options;
}

void BookEditor::autoCorrectTyped()
{
    if (!m_textBuffer || hasSelection()) {
        return;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid() || !isCheckedParagraph(block)) {
        return;  // code, and other text whose spelling is not checked, stays as typed
    }
    if (autoCorrectList(block)) {
        return;  // "* " or "1. " starting the paragraph made it a list item
    }
    const std::optional<AutoCorrection> change = autoCorrection(
        block.text().left(m_cursorPosition.offset), autoCorrectForText(),
        [this]() {
            return QuoteMarks::forLanguage(m_textLanguage ? m_textLanguage() : QString());
        },
        m_capsLockOn);
    if (change) {
        applyAutoCorrection(block, *change, m_cursorPosition);
    } else if (m_cursorPosition.offset > 0 &&
               block.text().at(m_cursorPosition.offset - 1).isSpace()) {
        autoLinkTyped(block, m_cursorPosition.offset - 1);  // the address before the space
    }
}

void BookEditor::autoCorrectEndedParagraph(int paragraph, bool atEnd)
{
    if (!m_textBuffer || hasSelection()) {
        return;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(paragraph);
    if (!block.isValid() || !isCheckedParagraph(block)) {
        return;
    }
    const QString text = block.text();

    // "***" or "---" alone in the paragraph: the object, in the paragraph's place, with the
    // cursor in the new paragraph after it (not in a cell, which holds only text)
    const TextObject object = atEnd && tableOf(block) == nullptr
                                  ? paragraphObjectShortcut(text, m_autoCorrect)
                                  : TextObject::None;
    if (object == TextObject::None) {
        if (const std::optional<AutoCorrection> change =
                autoCorrectionAtParagraphEnd(text, autoCorrectForText(), m_capsLockOn)) {
            applyAutoCorrection(block, *change, m_cursorPosition);
        } else {
            autoLinkTyped(block, static_cast<int>(text.size()));
        }
        return;
    }
    const CursorPosition cursorAt = m_cursorPosition;
    QTextCursor cursor(block);
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = cursorAt, .selection = {}}] {
            m_stepCursor = state;
        }));
    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    removeKeepingAnnotations(cursor);
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), objectCharFormat(object));
    cursor.setBlockFormat(objectBlockFormat());
    cursor.setBlockCharFormat(QTextCharFormat());
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = cursorAt, .selection = {}}] {
            m_stepCursor = state;
        }));
    cursor.endEditBlock();
    m_learnableChange.reset();

    finishEdit(createCursor(m_textBuffer.get(), cursorAt));
}

void BookEditor::applyAutoCorrection(const QTextBlock& block, const AutoCorrection& change,
                                     const CursorPosition& typed)
{
    const int from = block.position() + change.start;
    const int to = block.position() + change.end;
    const int length = static_cast<int>(change.text.size());
    CursorPosition changed = typed;
    if (block.blockNumber() == typed.paragraph) {
        changed.offset += length - (change.end - change.start);
    }

    // The new characters take the format of the first one they replace, with the fragments
    // of annotations it is in; an annotation on a replaced character stays on its place
    QTextCursor first(m_textBuffer.get());
    first.setPosition(from + 1);
    QTextCharFormat format = first.charFormat();
    AnnotationList fragments = annotationsOf(format);
    fragments.removeIf([](const Annotation& annotation) { return annotation.point; });
    setAnnotations(format, fragments);

    // An undo step of its own, apart from the text typed before and after it: undone, it
    // brings back the typed characters with the cursor after them (its first undo item,
    // undone last); redone, the change with the cursor after it (its last item)
    QTextCursor cursor(m_textBuffer.get());
    cursor.setPosition(from);
    cursor.beginEditBlock();
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = typed, .selection = {}}] { m_stepCursor = state; }));
    cursor.insertText(change.text, format);
    cursor.setPosition(to + length, QTextCursor::KeepAnchor);
    removeKeepingAnnotations(cursor);
    m_textBuffer->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = changed, .selection = {}}] {
            m_stepCursor = state;
        }));
    cursor.endEditBlock();

    // Undone right after, the change may give an exception list a word (undo())
    m_learnableChange.reset();
    if (change.learns != LearnedException::None) {
        m_learnableChange = LearnableChange{.list = change.learns,
                                            .exception = change.exception,
                                            .undoSteps = m_textBuffer->availableUndoSteps()};
    }

    finishEdit(createCursor(m_textBuffer.get(), changed));
    if (change.capsLock) {
        emit capsLockCorrected();
    }
}

}  // namespace kalahari::editor
