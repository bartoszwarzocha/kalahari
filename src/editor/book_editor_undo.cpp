// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_undo.cpp
/// @brief BookEditor: undo and redo - the steps of the text, the levels of the history shared
///        with the chapter's other editors

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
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

#include <QScopedValueRollback>

#include <algorithm>
#include <memory>
#include <optional>

namespace kalahari::editor {

void BookEditor::undoMovedText()
{
    // The text comes back from another text: its words are not written
    emit movingStarted();
    undo();
    emit movingFinished();
}

bool BookEditor::canUndo() const
{
    return !m_readOnly && m_textBuffer && m_textBuffer->isUndoAvailable();
}

bool BookEditor::canRedo() const
{
    return !m_readOnly && m_textBuffer && m_textBuffer->isRedoAvailable();
}

bool BookEditor::canUndoCommand() const
{
    return canUndo() ||
           (!m_readOnly && m_sharedHistory != nullptr && m_sharedHistory->undoesFor(*this));
}

bool BookEditor::canRedoCommand() const
{
    return canRedo() ||
           (!m_readOnly && m_sharedHistory != nullptr && m_sharedHistory->redoesFor(*this));
}

void BookEditor::undoCommand()
{
    // Replace All in Book, its last step: undone in every text it changed (user's test of
    // 16.11)
    if (!m_readOnly && m_sharedHistory != nullptr && m_sharedHistory->undoesFor(*this)) {
        m_sharedHistory->undoFor(*this);
        return;
    }
    undo();
}

void BookEditor::redoCommand()
{
    if (!m_readOnly && m_sharedHistory != nullptr && m_sharedHistory->redoesFor(*this)) {
        m_sharedHistory->redoFor(*this);
        return;
    }
    redo();
}

void BookEditor::undo()
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer || !m_textBuffer->isUndoAvailable()) {
        return;
    }

    // QTextDocument's native undo is the single source of truth for BOTH text and
    // formatting. undo(&cursor) also positions the cursor at the change — mirror it
    // into the editor's own cursor model. A format given for the text typed next goes.
    // A change of autocorrect undone right after it: nothing was done since (no new undo
    // step, nothing undone before)
    std::optional<LearnableChange> learned;
    if (m_learnableChange &&
        m_textBuffer->availableUndoSteps() == m_learnableChange->undoSteps &&
        m_textBuffer->availableRedoSteps() == 0) {
        learned = m_learnableChange;
    }
    m_learnableChange.reset();

    m_stepCursor.reset();
    m_pendingFormat = QTextCharFormat();
    const int level = m_undoLevel;
    const LevelKind kind = announceLevel(level);
    // Undoing the writer's own writing is writing, undoing anything else is not
    const QScopedValueRollback<bool> writing(m_handWriting, kind.writing);
    QTextCursor cursor(m_textBuffer.get());
    m_textBuffer->undo(&cursor);
    m_undoLevel = std::max(0, level - 1);
    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();
    clearSelection();
    restoreStepCursor();

    syncPipelineCursor();
    ensureCursorVisible();
    update();
    emit contentChanged();
    finishLevel(level, kind);
    emit cursorPositionChanged(m_cursorPosition);
    if (learned) {
        emit autoCorrectionUndone(learned->list, learned->exception);
    }
}

void BookEditor::redo()
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer || !m_textBuffer->isRedoAvailable()) {
        return;
    }

    m_stepCursor.reset();
    m_pendingFormat = QTextCharFormat();  // as undo() does
    const int level = m_undoLevel + 1;
    const LevelKind kind = announceLevel(level);
    const QScopedValueRollback<bool> writing(m_handWriting, kind.writing);  // as undo()
    QTextCursor cursor(m_textBuffer.get());
    m_textBuffer->redo(&cursor);
    m_undoLevel = level;
    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();
    clearSelection();
    restoreStepCursor();

    syncPipelineCursor();
    ensureCursorVisible();
    update();
    emit contentChanged();
    finishLevel(level, kind);
    emit cursorPositionChanged(m_cursorPosition);
}

void BookEditor::restoreStepCursor()
{
    // A step that changed no text has one cursor and selection for both sides of it; a
    // replacement recorded its own for each side
    if (m_stepCursor) {
        m_cursorPosition = validateCursorPosition(m_stepCursor->cursor);
        setSelection(m_stepCursor->selection);
        m_stepCursor.reset();
    }
}

BookEditor::LevelKind BookEditor::announceLevel(int level)
{
    const LevelKind kind{.pasting = m_pasteLevels.contains(level),
                         .moving = m_movedLevels.contains(level),
                         .writing = m_writingLevels.contains(level)};
    if (kind.pasting) {
        emit pastingStarted();
    }
    if (kind.moving) {
        emit movingStarted();
    }
    return kind;
}

void BookEditor::finishLevel(int level, LevelKind kind)
{
    if (kind.pasting) {
        emit pastingFinished(level, true);
    }
    if (kind.moving) {
        emit movingFinished();
    }
}

void BookEditor::undoWithoutRedo()
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer || !m_textBuffer->isUndoAvailable()) {
        return;
    }
    undo();
    m_textBuffer->clearUndoRedoStacks(QTextDocument::RedoStack);
    m_pasteLevels.removeIf([this](int paste) { return paste > m_undoLevel; });
    m_movedLevels.removeIf([this](int moved) { return moved > m_undoLevel; });
    m_writingLevels.removeIf([this](int writing) { return writing > m_undoLevel; });
}

void BookEditor::clearUndoStack()
{
    if (m_textBuffer) {
        // QTextDocument would take the start of the new history for the saved content: it is
        // told whether the content is the saved one (setModified() does nothing when the
        // document already says so, hence the opposite first)
        const bool modified = isModified();
        m_textBuffer->clearUndoRedoStacks();
        m_undoLevel = 0;
        m_pasteLevels.clear();
        m_movedLevels.clear();
        m_writingLevels.clear();
        m_learnableChange.reset();  // no longer undone
        m_textBuffer->setModified(!modified);
        m_textBuffer->setModified(modified);
    }
}

}  // namespace kalahari::editor
