// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_page_keys.cpp
/// @brief BookEditor: Page Up and Page Down – the cursor by one view height, in Page mode by
///        one page

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/editor/viewport_manager.h>

#include <QAbstractTextDocumentLayout>
#include <QPointF>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextLine>

#include <algorithm>
#include <optional>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief A line of the text: its paragraph (block) and its line in the paragraph's layout
struct Line {
    int block = 0;
    int index = 0;

    bool operator==(const Line&) const = default;
};

/// @brief The laid-out lines of a text, walked up and down. Their tops are measured in the
///        document: laying a block out (top()) moves the lines after it.
class TextLines {
public:
    explicit TextLines(const QTextDocument& document) : m_document(&document) {}

    /// @brief The line's layout line (invalid while its block is not laid out)
    [[nodiscard]] QTextLine textLine(const Line& line) const
    {
        QTextLayout* layout = layoutOf(line.block);
        return layout != nullptr && line.index < layout->lineCount() ? layout->lineAt(line.index)
                                                                     : QTextLine();
    }

    /// @brief The top of a line in the document; lays the line's block out first
    [[nodiscard]] double top(const Line& line) const
    {
        const QTextLine text = textLine(line);
        const QTextBlock block = m_document->findBlockByNumber(line.block);
        return m_document->documentLayout()->blockBoundingRect(block).top() +
               (text.isValid() ? text.y() : 0.0);
    }

    /// @brief The line below (way 1) or above (way -1) a line
    /// @return false at the end (start) of the text
    bool step(Line& line, double way) const { return way > 0 ? down(line) : up(line); }

private:
    [[nodiscard]] QTextLayout* layoutOf(int block) const
    {
        return KalahariTextDocumentLayout::blockLayout(m_document->findBlockByNumber(block));
    }

    bool down(Line& line) const
    {
        if (QTextLayout* layout = layoutOf(line.block);
            layout != nullptr && line.index + 1 < layout->lineCount()) {
            ++line.index;
            return true;
        }
        if (line.block + 1 < m_document->blockCount()) {
            line = {.block = line.block + 1, .index = 0};
            return true;
        }
        return false;
    }

    bool up(Line& line) const
    {
        if (line.index > 0) {
            --line.index;
            return true;
        }
        if (line.block > 0) {
            QTextLayout* layout = layoutOf(line.block - 1);
            line = {.block = line.block - 1,
                    .index = layout != nullptr ? std::max(0, layout->lineCount() - 1) : 0};
            return true;
        }
        return false;
    }

    const QTextDocument* m_document;  ///< Not null: the text whose lines they are
};

}  // namespace

/// @brief One press of Page Up or Page Down: the cursor keeps its row in the view (how far
///        below the top of the view its line starts), as in word processors; Page mode keeps
///        its line on the page. A press right after presses the other way takes the cursor
///        back where each of them found it.
class BookEditor::PageKeyMove {
public:
    /// @param direction 1 down, -1 up
    /// @param viewHeight The height of the view below the find/replace bar
    PageKeyMove(BookEditor& editor, double direction, double viewHeight)
        : m_editor(&editor),
          m_pipeline(editor.m_renderPipeline.get()),
          m_lines(*editor.m_textBuffer),
          m_direction(direction),
          m_viewHeight(viewHeight),
          m_topBar(m_pipeline->context().topBarHeight),
          m_caretHeight(m_pipeline->caretRect(editor.m_cursorPosition).height() /
                        editor.m_viewportManager->viewScale())
    {
    }

    /// @brief Move the cursor
    void run()
    {
        // Another move of the cursor ends the run of presses
        if (m_editor->m_pageMoveCursor != m_editor->m_cursorPosition) {
            m_editor->m_pageMoves.clear();
        }
        if (goBack()) {
            return;
        }

        const CursorPosition cursor = m_editor->m_cursorPosition;
        QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(
            m_editor->m_textBuffer->findBlockByNumber(cursor.paragraph));
        if (layout == nullptr || layout->lineCount() == 0) {
            return;
        }
        const QTextLine cursorLine = layout->lineForTextPosition(cursor.offset);
        const Line start{.block = cursor.paragraph,
                         .index = cursorLine.isValid() ? cursorLine.lineNumber() : layout->lineCount() - 1};
        // The column the vertical moves keep, or the cursor's
        const double x =
            m_editor->m_preferredCursorXValid && m_editor->m_preferredCursorXPosition == cursor
                ? m_editor->m_preferredCursorX
                : m_lines.textLine(start).cursorToX(cursor.offset);

        const double pitch = m_pipeline->context().computed.pagePitch;
        if (m_editor->m_viewMode == ViewMode::Page && pitch > 0.0) {
            movePage(start, x, pitch);
        } else {
            moveView(start, x);
        }
    }

private:
    /// @brief The top of the view below the bar, in the document
    [[nodiscard]] double viewTop() const
    {
        return m_pipeline->widgetToDocument(QPointF(0.0, m_topBar)).y();
    }

    /// @brief The top of the line of a cursor position, in the document
    [[nodiscard]] double caretTop(const CursorPosition& position) const
    {
        return m_pipeline->widgetToDocument(m_pipeline->caretRect(position).topLeft()).y();
    }

    /// @brief The cursor's row; a cursor out of view is taken at the nearest edge
    [[nodiscard]] double cursorRow() const
    {
        return std::clamp(caretTop(m_editor->m_cursorPosition) - viewTop(), 0.0,
                          std::max(0.0, m_viewHeight - m_caretHeight));
    }

    /// @brief The cursor at a position, its line in a row of the view
    void placeInRow(const CursorPosition& position, double row)
    {
        m_editor->setScrollOffset(m_editor->scrollOffset() + caretTop(position) - row - viewTop());
        m_editor->setCursorPosition(position);
    }

    /// @brief A press right after presses the other way takes the cursor back where the last
    ///        of them found it, in the same row, so that Page Down and then Page Up bring back
    ///        the same character in the same row
    /// @return Whether it went back
    bool goBack()
    {
        std::vector<PageMove>& moves = m_editor->m_pageMoves;
        if (moves.empty() || m_editor->m_pageMovesDirection != -m_direction) {
            return false;
        }
        const PageMove back = moves.back();
        moves.pop_back();
        QTextDocument* document = m_editor->m_textBuffer.get();
        if (back.cursor.paragraph >= document->blockCount() ||
            back.cursor.offset > paragraphLength(document, back.cursor.paragraph)) {
            moves.clear();  // the text changed under it
            return false;
        }
        placeInRow(back.cursor, back.row);
        m_editor->m_pageMoveCursor = m_editor->m_cursorPosition;
        m_editor->m_preferredCursorXPosition = m_editor->m_cursorPosition;
        return true;
    }

    /// @brief By one view height: the line the cursor goes to is as far as one view height,
    ///        but no farther than the first line not fully in view at the bottom (top) of the
    ///        view comes fully into view at the top (bottom), so that no line is skipped.
    ///        Lines between the pages count as nothing.
    void moveView(const Line& start, double x)
    {
        const double row = cursorRow();
        Line target = start;
        double targetDistance = 0.0;
        std::optional<double> limit;  // Known once that line is reached
        std::optional<Line> nearest;  // The first line on the way
        for (Line line = start; m_lines.step(line, m_direction);) {
            const double top = m_lines.top(line);  // Lays the line's block out first
            const double distance = m_direction * (top - m_lines.top(start));
            nearest = nearest.value_or(line);
            if (!limit) {
                limit = limitAt(distance, m_lines.textLine(line).height(), row);
            }
            if (limit && distance > *limit) {
                // Up, the lines that come into view above the target are laid out before the
                // view goes there (laid out, they would move it)
                if (m_direction < 0 && distance <= targetDistance + row) {
                    continue;
                }
                break;
            }
            target = line;
            targetDistance = distance;
        }
        // A view lower than two lines still moves by one
        if (target == start && nearest) {
            target = *nearest;
        }
        if (const std::optional<CursorPosition> to = positionOn(target, x)) {
            moveCursor(*to, row,
                       PageMove{.cursor = m_editor->m_cursorPosition, .row = row, .pageLine = 0}, x);
        }
    }

    /// @brief How far from the cursor's line the move goes at most, known at the first line
    ///        not fully in view at the bottom (top) of the view: none before it
    /// @param distance How far the line is from the cursor's line
    /// @param height The line's height
    /// @param row The cursor's row
    [[nodiscard]] std::optional<double> limitAt(double distance, double height, double row) const
    {
        if (m_direction > 0 && distance + height > m_viewHeight - row) {
            return distance + row;
        }
        if (m_direction < 0 && distance > row) {
            return m_viewHeight - row - (height - distance);
        }
        return std::nullopt;
    }

    /// @brief By one page: the next (previous) page is shown where this one was, the cursor
    ///        on the same line of it, counted from the top of the page (the lines of two pages
    ///        do not line up where their paragraphs differ). The text down to the cursor and
    ///        as far as that view is laid out first: estimated heights above a page shift its
    ///        text, and laying a block out breaks the pages below it anew.
    void movePage(const Line& start, double x, double pitch)
    {
        if (auto* layout = layoutOf(m_editor->m_textBuffer.get())) {
            layout->ensureLaidOut(0, m_editor->m_cursorPosition.paragraph);
        }
        Line ahead = start;
        while (m_lines.step(ahead, m_direction) &&
               m_direction * (m_lines.top(ahead) - m_lines.top(start)) <= pitch + m_viewHeight) {
            // top() has laid the line's block out
        }

        // The presses this way keep the line the first of them started from: a page with
        // fewer lines takes the cursor to its last line, the next page back to that line
        const int pageLine = lineOnPage(start);
        const std::vector<PageMove>& moves = m_editor->m_pageMoves;
        const Line target = pageTarget(start, moves.empty() ? pageLine : moves.front().pageLine);

        const double row = cursorRow();
        const double newViewTop = caretTop(m_editor->m_cursorPosition) - row + (m_direction * pitch);
        if (const std::optional<CursorPosition> to = positionOn(target, x)) {
            moveCursor(*to, caretTop(*to) - newViewTop,
                       PageMove{.cursor = m_editor->m_cursorPosition,
                                .row = row,
                                .pageLine = pageLine},
                       x);
        }
    }

    /// @brief The page a line is on
    [[nodiscard]] int pageOf(const Line& line) const
    {
        return m_pipeline->pageAtDocumentY(m_lines.top(line));
    }

    /// @brief A line's line on its page, from 0
    [[nodiscard]] int lineOnPage(const Line& start) const
    {
        const int page = pageOf(start);
        int lines = 0;
        for (Line line = start; m_lines.step(line, -1.0) && pageOf(line) == page;) {
            ++lines;
        }
        return lines;
    }

    /// @brief The line the cursor goes to by one page: the goal line of the next (previous)
    ///        page, its last line on a page with fewer; the end (start) of the text without
    ///        one
    [[nodiscard]] Line pageTarget(const Line& start, int goalLine) const
    {
        const int page = pageOf(start);
        Line target = start;
        bool otherPage = false;
        while (!otherPage && m_lines.step(target, m_direction)) {
            otherPage = pageOf(target) != page;
        }
        if (!otherPage) {
            return target;
        }
        const int targetPage = pageOf(target);
        if (m_direction < 0) {
            // The walk up came to the page's last line: its first line
            for (Line above = target; m_lines.step(above, -1.0) && pageOf(above) == targetPage;) {
                target = above;
            }
        }
        for (int i = 0; i < goalLine; ++i) {
            Line below = target;
            if (!m_lines.step(below, 1.0) || pageOf(below) != targetPage) {
                break;
            }
            target = below;
        }
        return target;
    }

    /// @brief The position on a line at the column x; none when it is the cursor's (at the
    ///        start or the end of the text)
    [[nodiscard]] std::optional<CursorPosition> positionOn(const Line& target, double x) const
    {
        const QTextLine line = m_lines.textLine(target);
        const CursorPosition to{.paragraph = target.block, .offset = line.isValid() ? line.xToCursor(x) : 0};
        if (to == m_editor->m_cursorPosition) {
            return std::nullopt;
        }
        return to;
    }

    /// @brief The cursor goes to a position, its line in a row of the view; the move is kept
    ///        for a press the other way, and the column for the vertical moves
    void moveCursor(const CursorPosition& to, double row, const PageMove& move, double x)
    {
        if (m_editor->m_pageMoves.empty()) {
            m_editor->m_pageMovesDirection = m_direction;
        }
        m_editor->m_pageMoves.push_back(move);
        placeInRow(to, row);
        m_editor->m_pageMoveCursor = m_editor->m_cursorPosition;
        m_editor->m_preferredCursorX = x;
        m_editor->m_preferredCursorXValid = true;
        m_editor->m_preferredCursorXPosition = m_editor->m_cursorPosition;
    }

    BookEditor* m_editor;                    ///< Not null: the editor whose cursor moves
    const EditorRenderPipeline* m_pipeline;  ///< Not null: the drawing of its view
    TextLines m_lines;     ///< The lines of the editor's text
    double m_direction;    ///< 1 down, -1 up
    double m_viewHeight;   ///< The height of the view below the find/replace bar
    double m_topBar;       ///< The height of the bars over the text
    double m_caretHeight;  ///< The height of the cursor, in the units of the document
};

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
    const double viewHeight = viewHeightBelowBar();
    if (viewHeight <= 0.0) {
        return;
    }
    m_renderPipeline->ensureVisibleLaidOut();
    PageKeyMove(*this, direction, viewHeight).run();
}

}  // namespace kalahari::editor
