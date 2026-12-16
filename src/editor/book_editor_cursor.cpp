// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_cursor.cpp
/// @brief BookEditor: the moves of the cursor (Page Up/Down included) and the selection

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/text_tables.h>
#include <kalahari/editor/view_modes.h>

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
    int paraLen = paragraphLength(m_textBuffer.get(), newPos.paragraph);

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

    QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) return;

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (!layout || layout->lineCount() == 0) return;

    // Find current line within this paragraph
    int currentLine = layout->lineForTextPosition(m_cursorPosition.offset).lineNumber();

    // Remember preferred X position for vertical navigation (it holds while the cursor stays
    // where the last vertical move put it: typing or a click drops it)
    if (!m_preferredCursorXValid || m_preferredCursorXPosition != m_cursorPosition) {
        QTextLine line = layout->lineAt(currentLine);
        m_preferredCursorX = line.cursorToX(m_cursorPosition.offset);
        m_preferredCursorXValid = true;
    }

    CursorPosition newPos = m_cursorPosition;

    if (currentLine > 0) {
        // Move to previous line within same paragraph
        QTextLine prevLine = layout->lineAt(currentLine - 1);
        newPos.offset = prevLine.xToCursor(m_preferredCursorX);
    } else if (newPos.paragraph > 0) {
        // Move to last line of previous paragraph; in a table and at its edges the paragraph
        // above, in the cell above
        newPos.paragraph = verticalNeighbourInTable(block, true, m_preferredCursorX)
                               .value_or(newPos.paragraph - 1);
        QTextLayout* prevLayout = KalahariTextDocumentLayout::blockLayout(
            m_textBuffer->findBlockByNumber(newPos.paragraph));
        if (prevLayout && prevLayout->lineCount() > 0) {
            QTextLine lastLine = prevLayout->lineAt(prevLayout->lineCount() - 1);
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

    QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) return;

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (!layout || layout->lineCount() == 0) return;

    // Find current line within this paragraph
    int currentLine = layout->lineForTextPosition(m_cursorPosition.offset).lineNumber();

    // Remember preferred X position for vertical navigation (it holds while the cursor stays
    // where the last vertical move put it: typing or a click drops it)
    if (!m_preferredCursorXValid || m_preferredCursorXPosition != m_cursorPosition) {
        QTextLine line = layout->lineAt(currentLine);
        m_preferredCursorX = line.cursorToX(m_cursorPosition.offset);
        m_preferredCursorXValid = true;
    }

    CursorPosition newPos = m_cursorPosition;

    if (currentLine < layout->lineCount() - 1) {
        // Move to next line within same paragraph
        QTextLine nextLine = layout->lineAt(currentLine + 1);
        newPos.offset = nextLine.xToCursor(m_preferredCursorX);
    } else if (newPos.paragraph + 1 < m_textBuffer->blockCount()) {
        // Move to first line of next paragraph; in a table and at its edges the paragraph
        // below, in the cell below
        newPos.paragraph = verticalNeighbourInTable(block, false, m_preferredCursorX)
                               .value_or(newPos.paragraph + 1);
        QTextLayout* nextLayout = KalahariTextDocumentLayout::blockLayout(
            m_textBuffer->findBlockByNumber(newPos.paragraph));
        if (nextLayout && nextLayout->lineCount() > 0) {
            QTextLine firstLine = nextLayout->lineAt(0);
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

    setCursorPosition({0, 0});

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

    int lastPara = m_textBuffer->blockCount() - 1;
    QTextBlock lastBlock = m_textBuffer->lastBlock();
    int lastOffset = lastBlock.isValid() ? lastBlock.length() - 1 : 0;
    if (lastOffset < 0) lastOffset = 0;

    setCursorPosition({lastPara, lastOffset});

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

void BookEditor::moveCursorPageUp()
{
    moveCursorByViewHeight(-1.0);
}

void BookEditor::moveCursorPageDown()
{
    moveCursorByViewHeight(1.0);
}

void BookEditor::moveCursorByViewHeight(double direction)
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0 || !m_viewportManager ||
        !m_renderPipeline) {
        return;
    }
    // The view below the find/replace bar over its top
    const double topBar = m_renderPipeline->context().topBarHeight;
    const double viewHeight = viewHeightBelowBar();
    if (viewHeight <= 0.0) {
        return;
    }
    m_renderPipeline->ensureVisibleLaidOut();

    QTextDocument* doc = m_textBuffer.get();
    const auto viewTop = [this, topBar] {
        return m_renderPipeline->widgetToDocument(QPointF(0.0, topBar)).y();
    };
    const auto caretTop = [this](const CursorPosition& position) {
        return m_renderPipeline->widgetToDocument(m_renderPipeline->caretRect(position).topLeft())
            .y();
    };
    // The cursor at a position, its line in a row of the view
    const auto placeInRow = [&](const CursorPosition& position, double row) {
        setScrollOffset(scrollOffset() + caretTop(position) - row - viewTop());
        setCursorPosition(position);
    };

    // The cursor's row: how far below the top of the view its line starts (a cursor out of
    // view is taken at the nearest edge). The move keeps it, as in word processors.
    const double caretHeight =
        m_renderPipeline->caretRect(m_cursorPosition).height() / m_viewportManager->viewScale();
    const double row = std::clamp(caretTop(m_cursorPosition) - viewTop(), 0.0,
                                  std::max(0.0, viewHeight - caretHeight));

    // A press right after presses the other way takes the cursor back where each of them
    // found it, so that Page Down and then Page Up bring back the same character in the
    // same row (another move of the cursor ends the run)
    if (m_pageMoveCursor != m_cursorPosition) {
        m_pageMoves.clear();
    }
    if (!m_pageMoves.empty() && m_pageMovesDirection == -direction) {
        const PageMove back = m_pageMoves.back();
        m_pageMoves.pop_back();
        if (back.cursor.paragraph < doc->blockCount() &&
            back.cursor.offset <= paragraphLength(doc, back.cursor.paragraph)) {
            placeInRow(back.cursor, back.row);
            m_pageMoveCursor = m_cursorPosition;
            m_preferredCursorXPosition = m_cursorPosition;
            return;
        }
        m_pageMoves.clear();
    }

    // The lines from the cursor's line on, the way of the move. Their tops are measured from
    // the cursor's line: laying a block out moves the lines after it, that line among them.
    struct Line {
        int block = 0;
        int index = 0;
    };
    const auto textLine = [doc](const Line& line) {
        QTextLayout* layout =
            KalahariTextDocumentLayout::blockLayout(doc->findBlockByNumber(line.block));
        return layout && line.index < layout->lineCount() ? layout->lineAt(line.index)
                                                          : QTextLine();
    };
    const auto lineTop = [doc, &textLine](const Line& line) {
        const QTextLine text = textLine(line);
        return doc->documentLayout()->blockBoundingRect(doc->findBlockByNumber(line.block)).top() +
               (text.isValid() ? text.y() : 0.0);
    };
    // The line below (way 1) or above (way -1) a line; false at the end (start) of the text
    const auto step = [doc](Line& line, double way) {
        if (way > 0) {
            QTextLayout* layout =
                KalahariTextDocumentLayout::blockLayout(doc->findBlockByNumber(line.block));
            if (layout && line.index + 1 < layout->lineCount()) {
                ++line.index;
            } else if (line.block + 1 < doc->blockCount()) {
                line = {line.block + 1, 0};
            } else {
                return false;
            }
        } else if (line.index > 0) {
            --line.index;
        } else if (line.block > 0) {
            QTextLayout* layout =
                KalahariTextDocumentLayout::blockLayout(doc->findBlockByNumber(line.block - 1));
            line = {line.block - 1, layout ? std::max(0, layout->lineCount() - 1) : 0};
        } else {
            return false;
        }
        return true;
    };
    const auto next = [&step, direction](Line& line) { return step(line, direction); };

    QTextLayout* cursorLayout = KalahariTextDocumentLayout::blockLayout(
        doc->findBlockByNumber(m_cursorPosition.paragraph));
    if (!cursorLayout || cursorLayout->lineCount() == 0) {
        return;
    }
    const QTextLine cursorLine = cursorLayout->lineForTextPosition(m_cursorPosition.offset);
    const Line start{m_cursorPosition.paragraph,
                     cursorLine.isValid() ? cursorLine.lineNumber()
                                          : cursorLayout->lineCount() - 1};
    // The column the vertical moves keep, or the cursor's
    const double x = m_preferredCursorXValid && m_preferredCursorXPosition == m_cursorPosition
        ? m_preferredCursorX
        : textLine(start).cursorToX(m_cursorPosition.offset);

    const double pitch = m_renderPipeline->context().computed.pagePitch;
    if (m_viewMode == ViewMode::Page && pitch > 0.0) {
        // Page mode moves by one page: the next (previous) page is shown where this one
        // was, the cursor on the same line of it, counted from the top of the page (the
        // lines of two pages do not line up where their paragraphs differ). The text down
        // to the cursor and as far as that view is laid out first: estimated heights above
        // a page shift its text, and laying a block out breaks the pages below it anew.
        if (auto* layout = qobject_cast<KalahariTextDocumentLayout*>(doc->documentLayout())) {
            layout->ensureLaidOut(0, m_cursorPosition.paragraph);
        }
        Line ahead = start;
        while (next(ahead) &&
               direction * (lineTop(ahead) - lineTop(start)) <= pitch + viewHeight) {
            // lineTop() has laid the line's block out
        }
        const auto pageOf = [&](const Line& line) {
            return m_renderPipeline->pageAtDocumentY(lineTop(line));
        };

        // The cursor's line on its page. The presses this way keep the line the first of
        // them started from: a page with fewer lines takes the cursor to its last line,
        // the next page back to that line.
        const int page = pageOf(start);
        int pageLine = 0;
        for (Line line = start; step(line, -1.0) && pageOf(line) == page;) {
            ++pageLine;
        }
        const int goalLine = m_pageMoves.empty() ? pageLine : m_pageMoves.front().pageLine;

        // The first line on the next (previous) page, the end (start) of the text without
        // one; down from it to the goal line
        Line target = start;
        bool otherPage = false;
        while (!otherPage && next(target)) {
            otherPage = pageOf(target) != page;
        }
        if (otherPage) {
            const int targetPage = pageOf(target);
            if (direction < 0) {
                // The walk up came to the page's last line: its first line
                for (Line above = target; step(above, -1.0) && pageOf(above) == targetPage;) {
                    target = above;
                }
            }
            for (int i = 0; i < goalLine; ++i) {
                Line below = target;
                if (!step(below, 1.0) || pageOf(below) != targetPage) {
                    break;
                }
                target = below;
            }
        }

        const double cursorTop = caretTop(m_cursorPosition);
        const double cursorRow = std::clamp(cursorTop - viewTop(), 0.0,
                                            std::max(0.0, viewHeight - caretHeight));
        const double newViewTop = cursorTop - cursorRow + direction * pitch;
        const QTextLine targetLine = textLine(target);
        const CursorPosition to{target.block, targetLine.isValid() ? targetLine.xToCursor(x) : 0};
        if (to == m_cursorPosition) {
            return;  // At the start or the end of the text
        }
        if (m_pageMoves.empty()) {
            m_pageMovesDirection = direction;
        }
        m_pageMoves.push_back({m_cursorPosition, cursorRow, pageLine});
        placeInRow(to, caretTop(to) - newViewTop);
        m_pageMoveCursor = m_cursorPosition;
        m_preferredCursorX = x;
        m_preferredCursorXValid = true;
        m_preferredCursorXPosition = m_cursorPosition;
        return;
    }

    // The line the cursor goes to: as far as one view height, but no farther than the first
    // line not fully in view at the bottom (top) of the view comes fully into view at the
    // top (bottom), so that no line is skipped. Lines between the pages count as nothing.
    Line target = start;
    double targetDistance = 0.0;
    std::optional<double> limit;  // Known once that line is reached
    std::optional<Line> nearest;
    for (Line line = start; next(line);) {
        const double top = lineTop(line);  // Lays the line's block out first
        const double distance = direction * (top - lineTop(start));
        const double height = textLine(line).height();
        if (!nearest) {
            nearest = line;
        }
        if (!limit) {
            if (direction > 0 && distance + height > viewHeight - row) {
                limit = distance + row;
            } else if (direction < 0 && distance > row) {
                limit = viewHeight - row - (height - distance);
            }
        }
        if (limit && distance > *limit) {
            // Up, the lines that come into view above the target are laid out before the
            // view goes there (laid out, they would move it)
            if (direction < 0 && distance <= targetDistance + row) {
                continue;
            }
            break;
        }
        target = line;
        targetDistance = distance;
    }
    // A view lower than two lines still moves by one
    if (target.block == start.block && target.index == start.index && nearest) {
        target = *nearest;
    }

    const QTextLine targetLine = textLine(target);
    const CursorPosition to{target.block, targetLine.isValid() ? targetLine.xToCursor(x) : 0};
    if (to == m_cursorPosition) {
        return;  // At the start or the end of the text
    }
    if (m_pageMoves.empty()) {
        m_pageMovesDirection = direction;
    }
    m_pageMoves.push_back({m_cursorPosition, row});
    placeInRow(to, row);
    m_pageMoveCursor = m_cursorPosition;
    m_preferredCursorX = x;
    m_preferredCursorXValid = true;
    m_preferredCursorXPosition = m_cursorPosition;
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
    if (m_selection.isEmpty()) {
        return QString();
    }

    // Selected cells: a line of each row, its cells separated by tabs
    if (const std::optional<TableCellRange> cells = selectedCellRange()) {
        QStringList rows;
        for (int row = cells->firstRow; row <= cells->lastRow; ++row) {
            QStringList texts;
            for (int column = cells->firstColumn; column <= cells->lastColumn; ++column) {
                const QTextTableCell cell = cells->table->cellAt(row, column);
                if (cell.row() != row || cell.column() != column) {
                    continue;
                }
                QStringList paragraphs;
                for (const CopiedParagraph& paragraph : cellParagraphs(cell)) {
                    paragraphs << paragraph.text();
                }
                texts << paragraphs.join(QLatin1Char(' '));
            }
            rows << texts.join(QLatin1Char('\t'));
        }
        return rows.join(QChar(QChar::ParagraphSeparator));
    }

    SelectionRange sel = m_selection.normalized();
    QString result;

    if (m_textBuffer) {
        for (int paraIdx = sel.start.paragraph; paraIdx <= sel.end.paragraph; ++paraIdx) {
            QTextBlock block = m_textBuffer->findBlockByNumber(paraIdx);
            if (!block.isValid()) {
                continue;
            }

            QString text = block.text();
            int startOffset = (paraIdx == sel.start.paragraph) ? sel.start.offset : 0;
            int endOffset = (paraIdx == sel.end.paragraph) ? sel.end.offset : text.length();

            result += text.mid(startOffset, endOffset - startOffset);

            // Add paragraph separator for multi-paragraph selection
            if (paraIdx < sel.end.paragraph) {
                result += QChar::ParagraphSeparator;
            }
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
    range.start = {0, 0};

    int lastPara = m_textBuffer->blockCount() - 1;
    range.end = {lastPara, paragraphLength(m_textBuffer.get(), lastPara)};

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
        int maxParagraph = m_textBuffer->blockCount() - 1;
        result.paragraph = qBound(0, result.paragraph, maxParagraph);

        int maxOffset = paragraphLength(m_textBuffer.get(), result.paragraph);
        result.offset = qBound(0, result.offset, maxOffset);
        return result;
    }

    return {0, 0};
}

// =============================================================================
// Private Methods (Phase 3.9/3.10/3.11/3.12)
// =============================================================================

CursorPosition BookEditor::positionFromPoint(const QPointF& widgetPos) const
{
    // Phase 11.6: Position calculation using QTextDocument layout
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return {0, 0};
    }

    QTextDocument* doc = m_textBuffer.get();
    if (!doc) {
        return {0, 0};
    }

    // The document point under the widget point, through the same mapping as the painting
    // (the layout has the lines on their pages in page mode); a point in a copy of a table's
    // header rows is in the header itself
    const QPointF viewPoint = m_renderPipeline->widgetToDocument(widgetPos);
    const auto* layout = qobject_cast<const KalahariTextDocumentLayout*>(doc->documentLayout());
    const QPointF docPoint = layout != nullptr ? layout->fromRepeatedHeader(viewPoint) : viewPoint;
    const double docY = std::max(0.0, docPoint.y());
    const double localX = std::max(0.0, docPoint.x());

    // The document layout's hit test: block from the cached positions, line from the
    // line boxes (a click between lines lands on the nearest one), offset within the line
    const int position = doc->documentLayout()->hitTest(QPointF(localX, docY), Qt::FuzzyHit);
    const QTextBlock block = doc->findBlock(std::max(0, position));
    if (!block.isValid()) {
        return {0, 0};
    }
    return {block.blockNumber(), std::max(0, position - block.position())};
}

void BookEditor::selectWordAtCursor()
{
    if (!m_textBuffer || m_textBuffer->blockCount() == 0) {
        return;
    }

    auto [wordStart, wordEnd] = findWordBoundaries(m_cursorPosition.paragraph, m_cursorPosition.offset);

    SelectionRange range;
    range.start = {m_cursorPosition.paragraph, wordStart};
    range.end = {m_cursorPosition.paragraph, wordEnd};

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
    QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return;
    }

    SelectionRange range;
    range.start = {m_cursorPosition.paragraph, 0};
    int charCount = block.length() - 1;
    if (charCount < 0) charCount = 0;
    range.end = {m_cursorPosition.paragraph, charCount};

    m_selectionAnchor = range.start;
    m_cursorPosition = range.end;

    setSelection(range);
}

std::pair<int, int> BookEditor::findWordBoundaries(int paraIndex, int offset) const
{
    if (!m_textBuffer) {
        return {0, 0};
    }

    // Phase 11: Use QTextBlock
    QTextBlock block = m_textBuffer->findBlockByNumber(paraIndex);
    if (!block.isValid()) {
        return {0, 0};
    }

    QString text = block.text();
    if (text.isEmpty()) {
        return {0, 0};
    }

    // Clamp offset
    offset = qBound(0, offset, text.length());

    // If at end of text, select last word if exists
    if (offset == text.length() && offset > 0) {
        --offset;
    }

    // Find word boundaries
    int start = offset;
    int end = offset;

    // Move start back to beginning of word
    while (start > 0 && text.at(start - 1).isLetterOrNumber()) {
        --start;
    }

    // Move end forward to end of word
    while (end < text.length() && text.at(end).isLetterOrNumber()) {
        ++end;
    }

    // If we didn't find a word (e.g., clicked on whitespace), select the whitespace
    if (start == end) {
        // Try selecting whitespace/punctuation
        while (start > 0 && !text.at(start - 1).isLetterOrNumber()) {
            --start;
        }
        while (end < text.length() && !text.at(end).isLetterOrNumber()) {
            ++end;
        }
    }

    return {start, end};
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
