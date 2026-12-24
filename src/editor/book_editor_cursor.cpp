// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_cursor.cpp
/// @brief BookEditor: the moves of the cursor and the selection (Page Up and Page Down:
///        book_editor_page_keys.cpp)

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/text_tables.h>

#include <QAbstractTextDocumentLayout>
#include <QTextBoundaryFinder>
#include <QTextLine>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::editor {

namespace {

/// @brief The offset one character before or after an offset of a paragraph's text: a
///        letter goes with its marks, a surrogate pair whole
int characterBoundary(const QString& text, int offset, bool forward) {
    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    finder.setPosition(offset);
    const qsizetype boundary = forward ? finder.toNextBoundary() : finder.toPreviousBoundary();
    if (boundary < 0) {
        return std::clamp(offset + (forward ? 1 : -1), 0, static_cast<int>(text.size()));
    }
    return static_cast<int>(boundary);
}

/// @brief The text of a range of cells: a line of each row, its cells separated by tabs, the
///        paragraphs of a cell by spaces
QString cellRangeText(const TableCellRange& cells)
{
    QStringList rows;
    for (int row = cells.firstRow; row <= cells.lastRow; ++row) {
        QStringList texts;
        for (int column = cells.firstColumn; column <= cells.lastColumn; ++column) {
            // A cell spanning several is in the row and column where it starts
            if (const QTextTableCell cell = cells.table->cellAt(row, column);
                cell.row() == row && cell.column() == column) {
                texts << cellText(cell, QLatin1Char(' '));
            }
        }
        rows << texts.join(QLatin1Char('\t'));
    }
    return rows.join(QChar(QChar::ParagraphSeparator));
}

/// @brief The characters around an offset of a text that are letters and digits (@p word),
///        or that are not
/// @return The start and the end of them
std::pair<int, int> runAround(const QString& text, int offset, bool word)
{
    int start = offset;
    int end = offset;
    while (start > 0 && text.at(start - 1).isLetterOrNumber() == word) {
        --start;
    }
    while (end < text.length() && text.at(end).isLetterOrNumber() == word) {
        ++end;
    }
    return {start, end};
}

}  // namespace

// =============================================================================
// Cursor Navigation (Phase 3.6/3.7/3.8)
// =============================================================================

void BookEditor::moveCursorLeft()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Invalidate preferred X position (horizontal movement resets it)
    m_preferredCursorXValid = false;

    CursorPosition newPos = m_cursorPosition;

    if (newPos.offset > 0) {
        newPos.offset = characterBoundary(
            m_textBuffer->findBlockByNumber(newPos.paragraph).text(), newPos.offset, false);
    } else if (newPos.paragraph > 0) {
        --newPos.paragraph;
        newPos.offset = paragraphLength(m_textBuffer.get(), newPos.paragraph);
    }
    // else: already at document start, do nothing

    setCursorPosition(newPos);
    // NOTE: ensureCursorVisible() is already called inside setCursorPosition()
}

void BookEditor::moveCursorRight()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Invalidate preferred X position (horizontal movement resets it)
    m_preferredCursorXValid = false;

    CursorPosition newPos = m_cursorPosition;
    const int paraLen = paragraphLength(m_textBuffer.get(), newPos.paragraph);

    if (newPos.offset < paraLen) {
        newPos.offset = characterBoundary(
            m_textBuffer->findBlockByNumber(newPos.paragraph).text(), newPos.offset, true);
    } else if (newPos.paragraph + 1 < m_textBuffer->blockCount()) {
        ++newPos.paragraph;
        newPos.offset = 0;
    }
    // else: already at document end, do nothing

    setCursorPosition(newPos);
    // NOTE: ensureCursorVisible() is already called inside setCursorPosition()
}

void BookEditor::moveCursorUp()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return;
    }

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return;
    }

    // Find current line within this paragraph
    const int currentLine = layout->lineForTextPosition(m_cursorPosition.offset).lineNumber();

    // Remember preferred X position for vertical navigation (it holds while the cursor stays
    // where the last vertical move put it: typing or a click drops it)
    if (!m_preferredCursorXValid || m_preferredCursorXPosition != m_cursorPosition) {
        const QTextLine line = layout->lineAt(currentLine);
        m_preferredCursorX = line.cursorToX(m_cursorPosition.offset);
        m_preferredCursorXValid = true;
    }

    CursorPosition newPos = m_cursorPosition;

    if (currentLine > 0) {
        // Move to previous line within same paragraph
        const QTextLine prevLine = layout->lineAt(currentLine - 1);
        newPos.offset = prevLine.xToCursor(m_preferredCursorX);
    } else if (newPos.paragraph > 0) {
        // Move to last line of previous paragraph; in a table and at its edges the paragraph
        // above, in the cell above
        newPos.paragraph = verticalNeighbourInTable(block, true, m_preferredCursorX)
                               .value_or(newPos.paragraph - 1);
        QTextLayout* prevLayout = KalahariTextDocumentLayout::blockLayout(
            m_textBuffer->findBlockByNumber(newPos.paragraph));
        if (prevLayout != nullptr && prevLayout->lineCount() > 0) {
            const QTextLine lastLine = prevLayout->lineAt(prevLayout->lineCount() - 1);
            newPos.offset = lastLine.xToCursor(m_preferredCursorX);
        } else {
            newPos.offset = paragraphLength(m_textBuffer.get(), newPos.paragraph);
        }
    } else {
        // At first line of first paragraph: move to start
        newPos.offset = 0;
        m_preferredCursorXValid = false;
    }

    setCursorPosition(newPos);
    m_preferredCursorXPosition = m_cursorPosition;
    // NOTE: ensureCursorVisible() is already called inside setCursorPosition()
}

void BookEditor::moveCursorDown()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return;
    }

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return;
    }

    // Find current line within this paragraph
    const int currentLine = layout->lineForTextPosition(m_cursorPosition.offset).lineNumber();

    // Remember preferred X position for vertical navigation (it holds while the cursor stays
    // where the last vertical move put it: typing or a click drops it)
    if (!m_preferredCursorXValid || m_preferredCursorXPosition != m_cursorPosition) {
        const QTextLine line = layout->lineAt(currentLine);
        m_preferredCursorX = line.cursorToX(m_cursorPosition.offset);
        m_preferredCursorXValid = true;
    }

    CursorPosition newPos = m_cursorPosition;

    if (currentLine < layout->lineCount() - 1) {
        // Move to next line within same paragraph
        const QTextLine nextLine = layout->lineAt(currentLine + 1);
        newPos.offset = nextLine.xToCursor(m_preferredCursorX);
    } else if (newPos.paragraph + 1 < m_textBuffer->blockCount()) {
        // Move to first line of next paragraph; in a table and at its edges the paragraph
        // below, in the cell below
        newPos.paragraph = verticalNeighbourInTable(block, false, m_preferredCursorX)
                               .value_or(newPos.paragraph + 1);
        QTextLayout* nextLayout = KalahariTextDocumentLayout::blockLayout(
            m_textBuffer->findBlockByNumber(newPos.paragraph));
        if (nextLayout != nullptr && nextLayout->lineCount() > 0) {
            const QTextLine firstLine = nextLayout->lineAt(0);
            newPos.offset = firstLine.xToCursor(m_preferredCursorX);
        } else {
            newPos.offset = 0;
        }
    } else {
        // At last line of last paragraph: move to end
        newPos.offset = paragraphLength(m_textBuffer.get(), newPos.paragraph);
        m_preferredCursorXValid = false;
    }

    setCursorPosition(newPos);
    m_preferredCursorXPosition = m_cursorPosition;
    // NOTE: ensureCursorVisible() is already called inside setCursorPosition()
}

void BookEditor::moveCursorWordLeft()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    m_preferredCursorXValid = false;
    setCursorPosition(textKeyTarget(TextKeyAction::WordLeft, m_cursorPosition));
}

void BookEditor::moveCursorWordRight()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    m_preferredCursorXValid = false;
    setCursorPosition(textKeyTarget(TextKeyAction::WordRight, m_cursorPosition));
}

void BookEditor::moveCursorToLineStart()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    m_preferredCursorXValid = false;
    setCursorPosition(lineStartOf(m_cursorPosition));
}

void BookEditor::moveCursorToLineEnd()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }
    m_preferredCursorXValid = false;
    setCursorPosition(lineEndOf(m_cursorPosition));
}

void BookEditor::moveCursorToDocStart()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Invalidate preferred X position
    m_preferredCursorXValid = false;

    setCursorPosition({.paragraph = 0, .offset = 0});

    // Scroll to top (typewriter scrolling has put the first line at its height instead)
    if (!m_appearance.typewriter.enabled) {
        setScrollOffset(0.0);
    }
}

void BookEditor::moveCursorToDocEnd()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Invalidate preferred X position
    m_preferredCursorXValid = false;

    const int lastPara = m_textBuffer->blockCount() - 1;
    const QTextBlock lastBlock = m_textBuffer->lastBlock();
    int lastOffset = lastBlock.isValid() ? lastBlock.length() - 1 : 0;
    if (lastOffset < 0) {
        lastOffset = 0;
    }

    setCursorPosition({.paragraph = lastPara, .offset = lastOffset});

    // Scroll to the end of the text, not into the blank paper below it (typewriter
    // scrolling has put the last line at its height instead)
    if (!m_appearance.typewriter.enabled) {
        setScrollOffset(textEndScrollPosition());
    }
}

qreal BookEditor::textEndScrollPosition() const
{
    if (!m_textBuffer || !m_viewportManager) {
        return 0.0;
    }
    // The scroll range ends at the bottom of the page the text ends on: back from there by
    // the blank paper below the text (estimated heights above the last block do not change
    // the difference)
    const QAbstractTextDocumentLayout* layout = m_textBuffer->documentLayout();
    const qreal textBottom = layout->blockBoundingRect(m_textBuffer->lastBlock()).bottom();
    const qreal blank = std::max(0.0, layout->documentSize().height() - textBottom);
    const qreal maxScroll = m_viewportManager->maxScrollPosition();
    return std::clamp(maxScroll - blank, 0.0, maxScroll);
}

// =============================================================================
// Selection (Phase 3.10/3.12)
// =============================================================================

SelectionRange BookEditor::selection() const
{
    return m_selection;
}

void BookEditor::setSelection(const SelectionRange& range)
{
    SelectionRange normalized = range.normalized();

    const bool hasContent = m_textBuffer && m_textBuffer->blockCount() > 0;

    if (hasContent) {
        // Clamp start and end to valid positions
        normalized.start = validateCursorPosition(normalized.start);
        normalized.end = validateCursorPosition(normalized.end);
    } else {
        normalized = {};
    }

    if (m_selection.start != normalized.start || m_selection.end != normalized.end) {
        m_selection = normalized;

        // Update paragraph layouts with selection ranges
        updateSelectionInLayouts();

        emit selectionChanged();
        syncPipelineCursor();  // Phase 14: lightweight cursor/selection only
        update();
    }
}

void BookEditor::clearSelection()
{
    if (!m_selection.isEmpty()) {
        m_selection = {};

        // Clear selection in layouts
        updateSelectionInLayouts();

        emit selectionChanged();
        syncPipelineCursor();  // Phase 14: lightweight cursor/selection only
        update();
    }
}

bool BookEditor::hasSelection() const
{
    return !m_selection.isEmpty();
}

QString BookEditor::selectedText() const
{
    if (m_selection.isEmpty() || !m_textBuffer) {
        return {};
    }
    if (const std::optional<TableCellRange> cells = selectedCellRange()) {
        return cellRangeText(*cells);
    }

    const SelectionRange sel = m_selection.normalized();
    QString result;
    for (int paraIdx = sel.start.paragraph; paraIdx <= sel.end.paragraph; ++paraIdx) {
        const QTextBlock block = m_textBuffer->findBlockByNumber(paraIdx);
        if (!block.isValid()) {
            continue;
        }
        const QString text = block.text();
        const qsizetype startOffset = (paraIdx == sel.start.paragraph) ? sel.start.offset : 0;
        const qsizetype endOffset =
            (paraIdx == sel.end.paragraph) ? sel.end.offset : text.length();
        result += text.mid(startOffset, endOffset - startOffset);

        // Add paragraph separator for multi-paragraph selection
        if (paraIdx < sel.end.paragraph) {
            result += QChar::ParagraphSeparator;
        }
    }
    return result;
}

void BookEditor::selectAll()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // O(1) operation - just set start and end positions
    SelectionRange range;
    range.start = {.paragraph = 0, .offset = 0};

    const int lastPara = m_textBuffer->blockCount() - 1;
    range.end = {.paragraph = lastPara, .offset = paragraphLength(m_textBuffer.get(), lastPara)};

    m_selectionAnchor = range.start;
    m_cursorPosition = range.end;
    setSelection(range);

    update();
}

void BookEditor::selectWord()
{
    selectWordAtCursor();
    syncPipelineCursor();
    ensureCursorVisible();
    emit cursorPositionChanged(m_cursorPosition);
    update();
}

void BookEditor::selectParagraph()
{
    selectParagraphAtCursor();
    syncPipelineCursor();
    ensureCursorVisible();
    emit cursorPositionChanged(m_cursorPosition);
    update();
}

CursorPosition BookEditor::validateCursorPosition(const CursorPosition& position) const
{
    CursorPosition result = position;

    if (m_textBuffer && m_textBuffer->blockCount() > 0) {
        const int maxParagraph = m_textBuffer->blockCount() - 1;
        result.paragraph = qBound(0, result.paragraph, maxParagraph);

        const int maxOffset = paragraphLength(m_textBuffer.get(), result.paragraph);
        result.offset = qBound(0, result.offset, maxOffset);
        return result;
    }

    return {.paragraph = 0, .offset = 0};
}

// =============================================================================
// Private Methods (Phase 3.9/3.10/3.11/3.12)
// =============================================================================

QPointF BookEditor::documentPointAt(const QPointF& widgetPos) const
{
    const QPointF point = m_renderPipeline->widgetToDocument(widgetPos);
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    return layout != nullptr ? layout->fromRepeatedHeader(point) : point;
}

CursorPosition BookEditor::positionFromPoint(const QPointF& widgetPos) const
{
    // Phase 11.6: Position calculation using QTextDocument layout
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return {.paragraph = 0, .offset = 0};
    }

    QTextDocument* doc = m_textBuffer.get();
    if (doc == nullptr) {
        return {.paragraph = 0, .offset = 0};
    }

    const QPointF docPoint = documentPointAt(widgetPos);
    const double docY = std::max(0.0, docPoint.y());
    const double localX = std::max(0.0, docPoint.x());

    // The document layout's hit test: block from the cached positions, line from the
    // line boxes (a click between lines lands on the nearest one), offset within the line
    const int position = doc->documentLayout()->hitTest(QPointF(localX, docY), Qt::FuzzyHit);
    const QTextBlock block = doc->findBlock(std::max(0, position));
    if (!block.isValid()) {
        return {.paragraph = 0, .offset = 0};
    }
    return {.paragraph = block.blockNumber(), .offset = std::max(0, position - block.position())};
}

void BookEditor::selectWordAtCursor()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    auto [wordStart, wordEnd] = findWordBoundaries(m_cursorPosition.paragraph, m_cursorPosition.offset);

    SelectionRange range;
    range.start = {.paragraph = m_cursorPosition.paragraph, .offset = wordStart};
    range.end = {.paragraph = m_cursorPosition.paragraph, .offset = wordEnd};

    m_selectionAnchor = range.start;
    m_cursorPosition = range.end;

    setSelection(range);
}

void BookEditor::selectParagraphAtCursor()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    // Phase 11: Use QTextBlock
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return;
    }

    SelectionRange range;
    range.start = {.paragraph = m_cursorPosition.paragraph, .offset = 0};
    int charCount = block.length() - 1;
    if (charCount < 0) {
        charCount = 0;
    }
    range.end = {.paragraph = m_cursorPosition.paragraph, .offset = charCount};

    m_selectionAnchor = range.start;
    m_cursorPosition = range.end;

    setSelection(range);
}

std::pair<int, int> BookEditor::findWordBoundaries(int paraIndex, int offset) const
{
    if (!m_textBuffer) {
        return {0, 0};
    }
    const QTextBlock block = m_textBuffer->findBlockByNumber(paraIndex);
    const QString text = block.isValid() ? block.text() : QString();
    if (text.isEmpty()) {
        return {0, 0};
    }

    // At the end of the text, its last word
    offset = qBound(0, offset, static_cast<int>(text.length()));
    if (offset == text.length()) {
        --offset;
    }
    // Between words (on a space, a punctuation mark), the spaces and marks there
    const std::pair<int, int> word = runAround(text, offset, true);
    return word.first != word.second ? word : runAround(text, offset, false);
}

void BookEditor::extendSelection(const CursorPosition& newCursor)
{
    // Create selection from anchor to new cursor
    SelectionRange range;
    range.start = m_selectionAnchor;
    range.end = newCursor;

    m_cursorPosition = newCursor;
    setSelection(range);
}

void BookEditor::updateSelectionInLayouts()
{
    // Phase 11: Selection is stored in m_selection and drawn by drawSelection/RenderPipeline
    // No need to update individual paragraph layouts - they use QTextLayout from QTextDocument
    // Just trigger a repaint
    update();
}

}  // namespace kalahari::editor
