// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_editing.cpp
/// @brief BookEditor: typing and deleting, undo and redo, the clipboard

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/find_replace_bar.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/shared_history.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QAction>
#include <QScopedValueRollback>
#include <QTextBoundaryFinder>
#include <QTextDocumentFragment>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::editor {

/// @brief Get paragraph text
/// @param doc QTextDocument pointer
/// @param index Block/paragraph index
/// @return Text content of the paragraph
inline QString paragraphText(QTextDocument* doc, int index) {
    if (doc == nullptr) {
        return {};
    }
    const QTextBlock block = doc->findBlockByNumber(index);
    return block.isValid() ? block.text() : QString();
}

namespace {

/// @brief The text the last Control+K presses in a row deleted (macOS), for Control+Y: one
///        for all the editors, as on macOS
QString& killedText() {
    static QString text;
    return text;
}

/// @brief Enter at an object: before it an empty paragraph goes before it, and the cursor
///        stays at the object; after it a new paragraph follows it
void insertParagraphAtObject(QTextCursor& cursor) {
    const bool beforeObject = cursor.atBlockStart();
    leaveObject(cursor);
    if (beforeObject) {
        cursor.movePosition(QTextCursor::NextBlock);
    }
}

/// @brief Enter in a paragraph's text. At the end of a paragraph the new one is in the style
///        that follows its style (a heading is followed by the text); a paragraph split in two
///        keeps its style. A list item is followed by the next item, which does not keep its
///        number of its own; the new paragraph does not start a new page.
void splitParagraph(QTextCursor& cursor, const ParagraphStyleSet& styles) {
    const bool atParagraphEnd = cursor.atBlockEnd();
    const QString style = paragraphStyleOf(cursor.blockFormat());
    const std::optional<ListItem> item = listItemOf(cursor.blockFormat());
    insertParagraphKeepingAnnotations(cursor);
    QTextBlockFormat format = cursor.blockFormat();
    if (const QString next = styles.nextStyleOf(style); atParagraphEnd && next != style) {
        format = paragraphBlockFormat();
        setParagraphStyle(format, next);
        if (item) {
            setListItem(format, *item);
        }
    }
    format.clearProperty(LIST_VALUE_PROPERTY);
    format.clearProperty(PARAGRAPH_PAGE_BREAK_BEFORE_PROPERTY);
    if (format != cursor.blockFormat()) {
        cursor.setBlockFormat(format);
    }
}

/// @brief Delete or Backspace at a paragraph, in an object or next to one
class KeyAtObject {
public:
    KeyAtObject(const QTextBlock& block, int offset, bool backward)
        : m_block(block),
          m_inObject(blockObject(block) != TextObject::None),
          m_emptyParagraph(!m_inObject && block.length() == 1),
          m_atBreak(backward ? offset == 0 : offset >= block.length() - 1),
          m_neighbour(backward ? block.previous() : block.next()),
          m_besideObject(m_atBreak && blockObject(m_neighbour) != TextObject::None) {}

    /// @brief The block over the paragraph break in the key's direction
    [[nodiscard]] const QTextBlock& neighbour() const { return m_neighbour; }

    /// @brief An object and text do not join: the key goes over the break to the text
    [[nodiscard]] bool goesOverBreak() const {
        return m_inObject && m_atBreak && !m_besideObject && m_neighbour.length() > 1;
    }

    /// @brief The block the key removes: the empty paragraph (not the object next to it), the
    ///        object, the object next to the cursor or an empty paragraph next to the object;
    ///        none when the key does nothing of this kind
    [[nodiscard]] QTextBlock removed() const {
        if ((m_emptyParagraph && m_besideObject) || (m_inObject && !m_atBreak)) {
            return m_block;
        }
        if (m_besideObject || (m_inObject && m_atBreak && m_neighbour.length() == 1)) {
            return m_neighbour;
        }
        return {};
    }

    /// @brief The key removes the empty paragraph the cursor is in
    [[nodiscard]] bool removesOwnParagraph() const {
        return m_emptyParagraph && removed() == m_block;
    }

private:
    QTextBlock m_block;     ///< The paragraph of the cursor
    bool m_inObject;        ///< It is an object
    bool m_emptyParagraph;  ///< It is an empty paragraph
    bool m_atBreak;         ///< The paragraph break is next to the cursor in the key's direction
    QTextBlock m_neighbour;  ///< The block over that break
    bool m_besideObject;     ///< That block is an object
};

}  // anonymous namespace

// =============================================================================
// Text Input (Phase 4.1 - 4.4)
// =============================================================================

void BookEditor::insertText(const QString& text)
{
    if (refusesChange()) {
        return;
    }
    if (text.isEmpty()) {
        return;
    }

    ensureDocument();

    // Direct QTextCursor edit - recorded by QTextDocument's native undo: the replaced
    // selection with the text as one step, typed text with the text typed before it
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    const QTextCharFormat pending = pendingFormat();
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    // The text of a command (a field, a date, a quotation) is a step of its own, apart from
    // the text typed right before it, and the text typed after a command's: the Undo and Redo
    // of each are writing or not, as it was (test of 22.11). Typed right after a paste, it
    // stays in the paste's step, which counts the words typed in it apart.
    const bool ownStep = m_undoLevel > 0 &&
                         m_handWriting != m_writingLevels.contains(m_undoLevel) &&
                         !(m_handWriting && m_pasteLevels.contains(m_undoLevel));
    if (ownStep) {
        cursor.beginEditBlock();
    }
    insertKeepingAnnotations(cursor, text, pending);
    if (ownStep) {
        cursor.endEditBlock();
    }

    // Mirror the resulting QTextCursor into the editor's cursor model.
    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    emit paragraphModified(m_cursorPosition.paragraph);
}

void BookEditor::typeText(const QString& text)
{
    if (refusesChange()) {
        return;
    }
    const HandWriting writing(*this);  // with its autocorrections
    qsizetype typed = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (startsAutoCorrection(text.at(i))) {
            insertText(text.mid(typed, i + 1 - typed));
            autoCorrectTyped();
            typed = i + 1;
        }
    }
    if (typed < text.size()) {
        insertText(text.mid(typed));
    }
}

void BookEditor::setAutoCorrect(const AutoCorrectOptions& options)
{
    m_autoCorrect = options;
}

void BookEditor::setTextLanguage(std::function<QString()> language)
{
    m_textLanguage = std::move(language);
}

bool BookEditor::refusesChange()
{
    if (m_readOnly) {
        emit changeRefused();
    }
    return m_readOnly;
}

void BookEditor::setReadOnly(bool readOnly)
{
    if (m_readOnly == readOnly) {
        return;
    }
    m_readOnly = readOnly;
    // Nothing is composed in a read-only text, and Find and Replace only finds in it
    setAttribute(Qt::WA_InputMethodEnabled, !readOnly);
    if (readOnly && m_findReplaceBar != nullptr && !m_findReplaceBar->isHidden()) {
        m_findReplaceBar->showFind();
    }
}

void BookEditor::setReadOnlyReason(const QString& reason)
{
    m_readOnlyReason = reason;
}

void BookEditor::disableWhileReadOnly(QAction* action) const
{
    action->setEnabled(!m_readOnly);
    if (m_readOnly && !m_readOnlyReason.isEmpty()) {
        action->setToolTip(m_readOnlyReason);
        action->setStatusTip(m_readOnlyReason);
    }
}

bool BookEditor::deleteSelectedText()
{
    if (refusesChange()) {
        return false;
    }
    // An image goes with its caption
    if (const std::optional<int> image = selectedImage(); image && removeImageWithCaption(*image)) {
        return true;
    }
    // The writer's own deleting (Edit > Delete)
    const HandWriting writing(*this);
    return removeSelection(true);
}

bool BookEditor::removeSelection(bool keepAnnotations)
{
    if (!hasSelection()) {
        return false;
    }

    ensureDocument();
    if (clearSelectedCells(keepAnnotations)) {
        return true;  // selected cells lose their text, the cells staying
    }

    const SelectionRange sel = m_selection.normalized();

    // Direct QTextCursor delete — recorded by QTextDocument's native undo. Of a table it goes
    // into or out of only the text goes.
    QTextCursor cursor(m_textBuffer.get());
    removeKeepingTables(cursor, calculateAbsolutePosition(sel.start),
                        calculateAbsolutePosition(sel.end), keepAnnotations);

    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();
    clearSelection();

    // The view follows the cursor, as after typing: it stays where the selection started,
    // which can be far above the view (all the text selected and deleted)
    ensureCursorVisible();
    update();
    emit contentChanged();
    return true;
}

QString BookEditor::kmlFrom(const CursorPosition& at) const
{
    if (!m_textBuffer) {
        return {};
    }
    const int from = calculateAbsolutePosition(at);
    const int to = m_textBuffer->characterCount() - 1;  // before the end of the last paragraph
    return from < to ? KmlSerializer().toKml(m_textBuffer.get(), from, to) : QString();
}

bool BookEditor::removeTextFrom(const CursorPosition& at)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    ensureDocument();
    int from = calculateAbsolutePosition(at);
    const int to = m_textBuffer->characterCount() - 1;
    if (from >= to) {
        return false;
    }

    // At the start of a paragraph the end of a paragraph of text before it goes too: the text
    // ends with that paragraph, in its format. Before a table, an object or in a cell an empty
    // paragraph stays, as the document needs one there.
    const QTextBlock block = m_textBuffer->findBlock(from);
    const QTextBlock before = block.previous();
    if (from == block.position() && before.isValid() && blockObject(before) == TextObject::None
        && QTextCursor(before).currentTable() == nullptr
        && QTextCursor(block).currentTable() == nullptr) {
        from = before.position() + before.length() - 1;
    }

    // The text goes to another text: its words are not deleted
    emit movingStarted();
    QTextCursor cursor(m_textBuffer.get());
    clearSelection();
    removeKeepingTables(cursor, from, to, false);
    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();
    ensureCursorVisible();
    update();
    emit contentChanged();
    emit movingFinished();
    emit cursorPositionChanged(m_cursorPosition);
    return true;
}

bool BookEditor::takeSelection(bool moved)
{
    if (refusesChange() || !hasSelection() || !m_textBuffer) {
        return false;
    }
    // With the annotations, as Cut takes them: they go with the text. Not moved, the words
    // are deleted as Cut deletes them.
    if (moved) {
        emit movingStarted();
    }
    const QScopedValueRollback<bool> writing(m_handWriting, m_handWriting || !moved);
    const bool taken = removeSelection(false);
    if (moved) {
        if (taken) {
            m_movedLevels.insert(m_undoLevel);
        }
        emit movingFinished();
    }
    if (taken) {
        emit cursorPositionChanged(m_cursorPosition);
    }
    return taken;
}

SceneBreakAttributes BookEditor::sceneAttributes(int scene) const
{
    if (!m_textBuffer) {
        return {};
    }
    const QTextBlock block = sceneBreakBlock(*m_textBuffer, scene);
    return block.isValid() ? sceneBreakAttributes(block.begin().fragment().charFormat())
                           : SceneBreakAttributes();
}

bool BookEditor::setSceneAttributes(int scene, const SceneBreakAttributes& attributes)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    const QTextBlock block = sceneBreakBlock(*m_textBuffer, scene);
    if (!block.isValid()) {
        return false;
    }
    QTextCharFormat format = block.begin().fragment().charFormat();
    if (sceneBreakAttributes(format) == attributes) {
        return true;
    }
    setSceneBreakAttributes(format, attributes);
    QTextCursor cursor(m_textBuffer.get());
    cursor.setPosition(block.position());
    cursor.setPosition(block.position() + 1, QTextCursor::KeepAnchor);
    cursor.setCharFormat(format);
    update();
    emit contentChanged();
    return true;
}

bool BookEditor::goToScene(int scene)
{
    ensureDocument();
    if (!m_textBuffer || scene < 0) {
        return false;
    }
    int paragraph = 0;
    if (scene > 0) {
        const QTextBlock block = sceneBreakBlock(*m_textBuffer, scene);
        if (!block.isValid()) {
            return false;
        }
        paragraph = block.next().isValid() ? block.blockNumber() + 1 : block.blockNumber();
    }
    setCursorPosition({.paragraph = paragraph, .offset = 0});
    centerCursorInView();
    return true;
}

void BookEditor::insertNewline()
{
    if (refusesChange()) {
        return;
    }
    ensureDocument();
    if (endListAtEmptyItem()) {
        return;  // an empty list item goes a level up, or out of its list
    }

    // Split the paragraph via a direct QTextCursor insertBlock() — recorded by
    // QTextDocument's native undo, together with the replaced selection as one step.
    // The new paragraph inherits the current block format (zero margins + alignment), so
    // it keeps the same layout.
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    const QTextCharFormat pending = pendingFormat();
    // Autocorrect looks at the paragraph Enter ends, when it ends one typed in: not at an
    // object, nor in the place of a selection
    const bool corrects = !hasSelection() && !isAtObject(cursor);
    const int ended = m_cursorPosition.paragraph;
    const bool endedAtEnd = cursor.atBlockEnd();
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    cursor.beginEditBlock();
    removeKeepingAnnotations(cursor);
    if (isAtObject(cursor)) {
        insertParagraphAtObject(cursor);
    } else {
        splitParagraph(cursor, m_paragraphStyles);
    }
    cursor.endEditBlock();

    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    emit paragraphInserted(m_cursorPosition.paragraph);

    if (corrects) {
        autoCorrectEndedParagraph(ended, endedAtEnd);
    }
    if (!pending.isEmpty()) {
        setPendingFormat(pending);  // the text typed in the new paragraph gets it
    }
}

void BookEditor::insertLineBreak()
{
    if (refusesChange()) {
        return;
    }
    ensureDocument();

    // Next to an object there is no paragraph to break: a new one starts, as with Enter
    if (!hasSelection() && isAtObject(createCursor(m_textBuffer.get(), m_cursorPosition))) {
        insertNewline();
        return;
    }

    // A character of the paragraph, typed as text: it takes the format of the place and
    // the one given for the text typed next, which the text after it keeps. Its own edit
    // block parts it from the text typed before it in the undo history.
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    const QTextCharFormat pending = pendingFormat();
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    cursor.beginEditBlock();
    insertKeepingAnnotations(cursor, QString(QChar(QChar::LineSeparator)), pending);
    cursor.endEditBlock();
    finishEdit(cursor);
    autoCorrectTyped();  // the break ends a word, as a space does
}

void BookEditor::insertCharacters(const QString& characters)
{
    if (refusesChange() || characters.isEmpty()) {
        return;
    }
    ensureDocument();

    // As typed text, in an edit block of its own, which parts it from the text typed before
    // it in the undo history; autocorrect does not look at it. A character chosen is the
    // writer's own writing, as one typed.
    const HandWriting writing(*this);
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    const QTextCharFormat pending = pendingFormat();
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    cursor.beginEditBlock();
    insertKeepingAnnotations(cursor, characters, pending);
    cursor.endEditBlock();
    finishEdit(cursor);
}

void BookEditor::deleteBackward()
{
    if (refusesChange()) {
        return;
    }
    ensureDocument();

    if (hasSelection()) {
        deleteSelectedText();
        return;
    }
    if (removeListMarkAtCursor()) {
        return;  // at the start of a list item its number goes, then the item leaves its list
    }
    // An image right before the cursor goes with its caption
    if (m_cursorPosition.offset > 0 &&
        removeImageWithCaption(calculateAbsolutePosition(m_cursorPosition) - 1)) {
        return;
    }

    // If at start of document, nothing to delete
    if (m_cursorPosition.paragraph == 0 && m_cursorPosition.offset == 0) {
        return;
    }
    if (deleteAtTableEdge(true) || deleteAtObject(true)) {
        return;
    }

    const int oldPara = m_cursorPosition.paragraph;
    const bool wasAtBlockStart = (m_cursorPosition.offset == 0);

    // Removes the previous character, OR merges with the previous paragraph when at the
    // start of a block. Recorded by QTextDocument's native undo.
    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    deleteCharacterKeepingAnnotations(cursor, true);

    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    if (wasAtBlockStart) {
        emit paragraphRemoved(oldPara);
    } else {
        emit paragraphModified(m_cursorPosition.paragraph);
    }
}

void BookEditor::deleteForward()
{
    if (refusesChange()) {
        return;
    }
    ensureDocument();

    if (hasSelection()) {
        deleteSelectedText();
        return;
    }

    if (deleteAtTableEdge(false) || deleteAtObject(false)) {
        return;
    }

    const qsizetype paraLen =
        paragraphText(m_textBuffer.get(), m_cursorPosition.paragraph).length();
    // An image right after the cursor goes with its caption
    if (m_cursorPosition.offset < paraLen &&
        removeImageWithCaption(calculateAbsolutePosition(m_cursorPosition))) {
        return;
    }
    const bool atBlockEnd = (m_cursorPosition.offset >= paraLen);
    const bool hasNextBlock = (m_cursorPosition.paragraph + 1 < m_textBuffer->blockCount());

    if (!atBlockEnd || hasNextBlock) {
        // Removes the character at the cursor, OR merges with the next paragraph at the
        // end of a block. Recorded by QTextDocument's native undo.
        QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
        deleteCharacterKeepingAnnotations(cursor, false);

        m_cursorPosition.paragraph = cursor.blockNumber();
        m_cursorPosition.offset = cursor.positionInBlock();

        syncPipelineCursor();
        update();
        emit contentChanged();
        if (atBlockEnd) {
            emit paragraphRemoved(m_cursorPosition.paragraph + 1);
        } else {
            emit paragraphModified(m_cursorPosition.paragraph);
        }
    }
}

bool BookEditor::deleteAtObject(bool backward)
{
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return false;
    }
    const KeyAtObject key(block, m_cursorPosition.offset, backward);
    if (key.goesOverBreak()) {
        const QTextBlock& text = key.neighbour();
        setCursorPosition(
            {.paragraph = text.blockNumber(), .offset = backward ? text.length() - 1 : 0});
        return true;
    }
    const QTextBlock removed = key.removed();
    if (!removed.isValid()) {
        return false;
    }

    // One undo step; the cursor stays at the text on its side of the removed block
    const int position = block.position() + m_cursorPosition.offset;
    const int removedNumber = removed.blockNumber();
    const bool removedAfter = removed.position() > block.position();
    const bool removedOwnParagraph = key.removesOwnParagraph();
    QTextCursor cursor(m_textBuffer.get());
    removeBlock(cursor, removed);
    if (removedAfter) {
        cursor.setPosition(position);
    } else if (removedOwnParagraph && backward) {
        cursor.setPosition(position - 1);  // after the object before it
    }
    finishEdit(cursor);
    emit paragraphRemoved(removedNumber);
    return true;
}

void BookEditor::deleteTo(const CursorPosition& position)
{
    if (refusesChange()) {
        return;
    }
    if (hasSelection()) {
        deleteSelectedText();
        return;
    }
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    const CursorPosition target = validateCursorPosition(position);
    if (target == m_cursorPosition) {
        return;
    }

    // One step of QTextDocument's native undo; at a table only the text of cells goes
    const int paragraphs = m_textBuffer->blockCount();
    QTextCursor cursor(m_textBuffer.get());
    removeKeepingTables(cursor, calculateAbsolutePosition(std::min(target, m_cursorPosition)),
                        calculateAbsolutePosition(std::max(target, m_cursorPosition)));

    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    // The paragraphs joined to the cursor's one go, as with Backspace and Delete
    for (int removed = paragraphs - m_textBuffer->blockCount(); removed > 0; --removed) {
        emit paragraphRemoved(m_cursorPosition.paragraph + 1);
    }
    emit paragraphModified(m_cursorPosition.paragraph);
}

void BookEditor::deleteDiacritic()
{
    if (refusesChange()) {
        return;
    }
    if (hasSelection() || !m_textBuffer || m_cursorPosition.offset == 0) {
        deleteBackward();  // The selection, or the paragraph break before the cursor
        return;
    }

    // The character before the cursor, with its marks, written as a letter and its marks
    const QString text = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph).text();
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.setPosition(m_cursorPosition.offset);
    const qsizetype start = finder.toPreviousBoundary();
    if (start < 0) {
        deleteBackward();
        return;
    }
    QString character = text.mid(start, m_cursorPosition.offset - start)
                            .normalized(QString::NormalizationForm_D);
    if (character.size() < 2 || !character.back().isMark()) {
        deleteBackward();  // No mark: the character goes
        return;
    }
    character.chop(1);

    // The character keeps its format and annotations: one step of the native undo
    QTextCursor cursor = createCursor(m_textBuffer.get(),
                                      {.paragraph = m_cursorPosition.paragraph,
                                       .offset = static_cast<int>(start)},
                                      m_cursorPosition);
    const QTextCharFormat format = cursor.charFormat();
    cursor.insertText(character.normalized(QString::NormalizationForm_C), format);
    finishEdit(cursor);
}

void BookEditor::killToParagraphEnd()
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // The selection; or to the end of the paragraph, or the paragraph break at its end
    const bool selected = hasSelection();
    CursorPosition from = m_cursorPosition;
    CursorPosition to = m_cursorPosition;
    if (selected) {
        const SelectionRange selection = m_selection.normalized();
        from = selection.start;
        to = selection.end;
    } else if (const int length = paragraphLength(m_textBuffer.get(), from.paragraph);
               from.offset < length) {
        to.offset = length;
    } else if (from.paragraph + 1 < m_textBuffer->blockCount()) {
        to = {.paragraph = from.paragraph + 1, .offset = 0};
    } else {
        return;  // The end of the text
    }

    QString text = createCursor(m_textBuffer.get(), from, to).selectedText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const bool inARow = !selected && m_killCursor == m_cursorPosition &&
                        m_killRevision == m_textBuffer->revision();
    killedText() = inARow ? killedText() + text : text;

    if (selected) {
        deleteSelectedText();
    } else {
        deleteTo(to);
    }
    m_killCursor = m_cursorPosition;
    m_killRevision = m_textBuffer->revision();
}

void BookEditor::yank()
{
    if (refusesChange()) {
        return;
    }
    if (killedText().isEmpty()) {
        return;
    }
    ensureDocument();

    QTextCursor cursor = createCursor(m_textBuffer.get(), m_cursorPosition);
    if (hasSelection()) {
        cursor = selectionToReplace();
        clearSelection();
    }
    cursor.beginEditBlock();  // One undo step, apart from the typing before it
    insertKeepingAnnotations(cursor, killedText());
    cursor.endEditBlock();
    finishEdit(cursor);
}

void BookEditor::transposeCharacters()
{
    if (refusesChange()) {
        return;
    }
    if (!m_textBuffer || hasSelection()) {
        return;
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    const QString text = block.text();
    const int length = static_cast<int>(text.size());
    if (m_cursorPosition.offset == 0 || length < 2) {
        return;
    }

    // The characters on both sides of the cursor; at the end of the paragraph the two
    // before it
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    const auto boundary = [&finder](int offset, bool forward) {
        finder.setPosition(offset);
        const qsizetype next = forward ? finder.toNextBoundary() : finder.toPreviousBoundary();
        return static_cast<int>(next);
    };
    const int middle = m_cursorPosition.offset < length ? m_cursorPosition.offset
                                                        : boundary(length, false);
    const int first = boundary(middle, false);
    const int last = boundary(middle, true);
    if (first < 0 || last < 0 || first >= middle || last <= middle) {
        return;
    }

    // The second goes before the first, each with its format; the cursor goes past both
    QTextDocument* doc = m_textBuffer.get();
    const int base = block.position();
    QTextCursor second(doc);
    second.setPosition(base + middle);
    second.setPosition(base + last, QTextCursor::KeepAnchor);
    const QTextDocumentFragment moved = second.selection();
    second.beginEditBlock();
    second.removeSelectedText();
    QTextCursor before(doc);
    before.setPosition(base + first);
    before.insertFragment(moved);
    second.endEditBlock();

    QTextCursor after(doc);
    after.setPosition(base + last);
    finishEdit(after);
}

void BookEditor::finishEdit(const QTextCursor& cursor)
{
    m_cursorPosition.paragraph = cursor.blockNumber();
    m_cursorPosition.offset = cursor.positionInBlock();

    ensureCursorVisible();
    syncPipelineCursor();
    update();
    emit contentChanged();
    emit paragraphModified(m_cursorPosition.paragraph);
}

}  // namespace kalahari::editor
