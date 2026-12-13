// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_caret.cpp
/// @brief BookEditor: the cursor's place and its blinking, and the view kept on the cursor
///        (scrolled to it, centred on it, moved by its height)

#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_tables.h>
#include <kalahari/editor/view_modes.h>

#include <QTextLine>
#include <QTimer>

#include <algorithm>
#include <functional>

namespace kalahari::editor {

namespace {

// Room kept between the cursor and the edges of the view when the view scrolls to the
// cursor (view pixels)
constexpr qreal CURSOR_SCROLL_MARGIN = 30.0;

/// @brief The shortest interval of the cursor's blinking (ms)
constexpr int MIN_CURSOR_BLINK_MS = 100;

/// @brief A scroll position found again until the blocks above a paragraph that come into
///        view are laid out: with estimated heights the position could change
/// @param layout The text's layout (nullptr: the position as it is)
/// @param scrollFor The scroll position, from the layout as it is
/// @param viewTop Where the view's top is from the scroll position (document units)
/// @param paragraph The paragraph whose place the position is for
qreal laidOutScroll(KalahariTextDocumentLayout* layout, const std::function<qreal()>& scrollFor,
                    qreal viewTop, int paragraph) {
    qreal scroll = scrollFor();
    while (layout != nullptr &&
           layout->ensureLaidOut(layout->blockNumberAtY(scroll + viewTop), paragraph - 1)) {
        scroll = scrollFor();
    }
    return scroll;
}

}  // namespace

CursorPosition BookEditor::cursorPosition() const
{
    return m_cursorPosition;
}

void BookEditor::setCursorPosition(const CursorPosition& position)
{
    const CursorPosition validatedPos = validateCursorPosition(position);
    if (m_cursorPosition == validatedPos) {
        // Position unchanged but still reset cursor blink to visible state
        // This ensures cursor is always visible after a click, even in same position
        resetCursorBlink();
        return;
    }
    // A cursor moved does not go back to a height of scrollCursorLineTo()
    m_cursorLineHeightOnFirstShow = -1.0;

    // Track old position for focus mode optimization
    const CursorPosition oldPos = m_cursorPosition;
    m_cursorPosition = validatedPos;

    ensureCursorVisible();
    emit cursorPositionChanged(m_cursorPosition);

    // The card gone to keeps its outline while the cursor is in its fragment
    if (!m_annotationCards.selected().isEmpty()) {
        const int at = calculateAbsolutePosition(m_cursorPosition);
        if (m_selectedCard.isNull() || at < m_selectedCard.selectionStart() ||
            at > m_selectedCard.selectionEnd()) {
            m_annotationCards.setSelected(QString());
            m_selectedCard = QTextCursor();
            update();
        }
    }

    // Phase 11.11: Optimized cursor sync - only update cursor, not full state
    syncPipelineCursor();

    // Targeted repaint for cursor movement
    if (m_renderPipeline) {
        // Focus: the paragraph left is dimmed, the one entered is not
        if (m_appearance.focusMode.enabled && oldPos.paragraph != validatedPos.paragraph) {
            update();
        } else {
            // Just cursor moved within same paragraph or no focus mode
            updateCursorArea();
        }
    } else {
        update();
    }
}

bool BookEditor::isCursorVisible() const
{
    return m_cursorVisible;
}

void BookEditor::setCursorBlinkingEnabled(bool enabled)
{
    if (m_cursorBlinkingEnabled == enabled) {
        return;
    }

    m_cursorBlinkingEnabled = enabled;

    if (enabled) {
        // Start blinking
        if (m_cursorBlinkTimer != nullptr && hasFocus()) {
            m_cursorBlinkTimer->start(m_cursorBlinkInterval);
        }
    } else {
        // Stop blinking and keep cursor visible
        if (m_cursorBlinkTimer != nullptr) {
            m_cursorBlinkTimer->stop();
        }
        if (!m_cursorVisible) {
            m_cursorVisible = true;
            if (m_renderPipeline) {
                m_renderPipeline->setCursorBlinkState(true);
            }
            updateCursorArea();
        }
    }
}

bool BookEditor::isCursorBlinkingEnabled() const
{
    return m_cursorBlinkingEnabled;
}

int BookEditor::cursorBlinkInterval() const
{
    return m_cursorBlinkInterval;
}

void BookEditor::setCursorBlinkInterval(int interval)
{
    m_cursorBlinkInterval = qMax(MIN_CURSOR_BLINK_MS, interval);

    if (m_cursorBlinkTimer != nullptr && m_cursorBlinkingEnabled) {
        m_cursorBlinkTimer->setInterval(m_cursorBlinkInterval);
    }
}

void BookEditor::resetCursorBlink()
{
    // Reset blink state to visible and restart timer
    // Used when cursor position is set to same location (click on same spot)
    m_cursorVisible = true;

    if (m_cursorBlinkTimer != nullptr && m_cursorBlinkingEnabled && hasFocus()) {
        m_cursorBlinkTimer->start(m_cursorBlinkInterval);
    }

    // Sync to RenderPipeline (the cursor is drawn only while the editor has focus)
    if (m_renderPipeline) {
        m_renderPipeline->setCursorVisible(hasFocus() && !selectedImage());
        m_renderPipeline->setCursorBlinkState(true);
    }

    updateCursorArea();
}

void BookEditor::updateCursorArea()
{
    // The pipeline paints the cursor, so it also says where
    const QRectF cursorRect = m_renderPipeline ? m_renderPipeline->cursorPaintRect() : QRectF();
    if (cursorRect.isEmpty()) {
        update();
    } else {
        // Small margin for antialiasing
        update(cursorRect.toAlignedRect().adjusted(-2, -2, 2, 2));
    }
}

void BookEditor::ensureCursorVisible()
{
    // Reset blink state to visible
    m_cursorVisible = true;

    // Restart blink timer if blinking is enabled
    if (m_cursorBlinkTimer != nullptr && m_cursorBlinkingEnabled && hasFocus()) {
        m_cursorBlinkTimer->start(m_cursorBlinkInterval);
    }

    // Sync to RenderPipeline (Phase 12 fix)
    if (m_renderPipeline) {
        m_renderPipeline->setCursorVisible(hasFocus() && !selectedImage());  // While focused
        m_renderPipeline->setCursorBlinkState(true);
    }

    // Typewriter scrolling keeps the cursor line at the focus height, except where the mouse
    // put the cursor: a click or a drag selection leaves the view where it is
    if (m_appearance.typewriter.enabled && !m_pointerMovesCursor) {
        updateTypewriterScroll();
    } else {
        scrollToCursorLine();
    }
    scrollSidewaysToCursor();
}

void BookEditor::scrollToCursorLine()
{
    // Scroll viewport to make cursor visible (only when line is partially clipped)
    if (!m_textBuffer || !m_viewportManager) {
        return;
    }

    // Get current cursor line info
    const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
    if (!block.isValid()) {
        return;
    }

    // On pages, estimated heights above the line shift it to another page when they are laid
    // out (a paint does that): the blocks down to it are laid out first, so the line is
    // where it will stay, and so is the text at the top of the view kept in place
    auto* kalahariLayout = qobject_cast<KalahariTextDocumentLayout*>(m_textBuffer->documentLayout());
    if ((kalahariLayout != nullptr) && m_viewMode == ViewMode::Page) {
        kalahariLayout->ensureLaidOut(0, block.blockNumber());
    }

    QTextLayout* layout = KalahariTextDocumentLayout::blockLayout(block);
    if (layout == nullptr || layout->lineCount() == 0) {
        return;
    }

    // Find the line containing cursor offset (O(log n) using Qt's binary search)
    QTextLine cursorLine = layout->lineForTextPosition(m_cursorPosition.offset);
    if (!cursorLine.isValid()) {
        // Fallback: cursor at end of block, use last line
        cursorLine = layout->lineAt(layout->lineCount() - 1);
    }

    // Cursor line position in document coordinates: the whole line box, with the line
    // spacing around the glyphs (scrolling up to the first line shows the document top)
    const QRectF lineBox = KalahariTextDocumentLayout::blockLineBox(block, cursorLine);
    const auto lineTop = [&] {
        return m_textBuffer->documentLayout()->blockBoundingRect(block).y() + lineBox.top();
    };

    // The band of the view the line must be within: the view without a margin at its top
    // and bottom edges, and below the find/replace bar over its top (a match found is not
    // under the bar), as document y relative to the scroll position (the scroll position
    // is drawn at the view's top inset, and the zoom scales by the view scale)
    const qreal scrollY = m_viewportManager->scrollPosition();
    const qreal scale = m_viewportManager->viewScale();
    const qreal inset = m_viewportManager->viewTopInset();
    const qreal bandTop = (CURSOR_SCROLL_MARGIN + findReplaceBarHeight() - inset) / scale;
    const qreal bandBottom =
        (static_cast<qreal>(height()) - CURSOR_SCROLL_MARGIN - inset) / scale;

    // Scroll only if line is NOT fully visible
    if (lineTop() < scrollY + bandTop) {
        // Line is clipped at top - scroll up to show full line; the first line shows the top
        // of the page too, as the last one shows its bottom (the scroll range ends there)
        const bool firstLine = block.blockNumber() == 0 && cursorLine.lineNumber() == 0;
        setScrollOffset(firstLine ? 0.0 : lineTop() - bandTop);
    } else if (lineTop() + lineBox.height() > scrollY + bandBottom) {
        // Line is clipped at bottom - scroll down to show full line. The blocks above it
        // that come into view are laid out first: with estimated heights the line could
        // end up short of the bottom edge or past it.
        const qreal newScroll = laidOutScroll(
            kalahariLayout, [&] { return lineTop() + lineBox.height() - bandBottom; },
            std::min<qreal>(bandTop, 0.0), block.blockNumber());
        setScrollOffset(qMax(0.0, newScroll));
    }
    // If line is fully visible, don't scroll
}

qreal BookEditor::cursorLineViewHeight() const
{
    if (!m_viewportManager || height() <= 0) {
        return 0.0;
    }
    // The scroll position is drawn at the view's top inset, and the zoom scales by the view
    // scale
    const qreal top = ((getCursorDocumentY() - m_viewportManager->scrollPosition()) *
                       m_viewportManager->viewScale()) +
                      m_viewportManager->viewTopInset();
    return top / static_cast<qreal>(height());
}

void BookEditor::scrollCursorLineTo(qreal heightInView)
{
    if (!m_textBuffer || !m_viewportManager || height() <= 0) {
        return;
    }
    // Until the first paint a new size of the view puts the line there again
    m_cursorLineHeightOnFirstShow = heightInView;
    if (m_appearance.typewriter.enabled) {
        updateTypewriterScroll(false);
        return;
    }

    // The top of the line goes to the height, not nearer the top edge of the view than
    // scrolling to the cursor goes. The blocks above the line that come into view are laid
    // out first: with estimated heights the line could end up above or below the height.
    const qreal scale = m_viewportManager->viewScale();
    const qreal inset = m_viewportManager->viewTopInset();
    const qreal top =
        std::max(heightInView * static_cast<qreal>(height()), CURSOR_SCROLL_MARGIN);
    auto* layout = qobject_cast<KalahariTextDocumentLayout*>(m_textBuffer->documentLayout());
    const qreal newScroll = laidOutScroll(
        layout, [&] { return getCursorDocumentY() - ((top - inset) / scale); }, -(inset / scale),
        m_cursorPosition.paragraph);
    setScrollOffset(std::max(0.0, newScroll));

    // A line too near the bottom edge, or below it, comes fully into the view
    scrollToCursorLine();
}

void BookEditor::applyFirstShowCursorLine()
{
    if (m_cursorLineHeightOnFirstShow >= 0.0) {
        scrollCursorLineTo(m_cursorLineHeightOnFirstShow);
    }
}

void BookEditor::scrollSidewaysToCursor()
{
    // A page wider than the view (a narrow window, a high zoom) scrolls sideways to the
    // cursor, keeping it off the view's edges - only into the view where the mouse put it
    if (!m_renderPipeline || m_renderPipeline->maxScrollX() <= 0.0) {
        return;
    }
    const QRectF caret = m_renderPipeline->caretRect(m_cursorPosition);
    if (caret.isNull()) {
        return;
    }
    const RenderContext& ctx = m_renderPipeline->context();
    const qreal viewWidth = std::max(0.0, ctx.viewportSize.width() - ctx.scrollBarWidth);
    const qreal margin =
        m_pointerMovesCursor ? 0.0 : std::min(CURSOR_SCROLL_MARGIN, viewWidth / 4.0);
    if (caret.left() < margin) {
        setHorizontalScrollOffset(ctx.scrollX + caret.left() - margin);
    } else if (caret.right() > viewWidth - margin) {
        setHorizontalScrollOffset(ctx.scrollX + caret.right() - (viewWidth - margin));
    }
}

void BookEditor::onCursorBlinkTimeout()
{
    m_cursorVisible = !m_cursorVisible;

    // Sync to RenderPipeline (Phase 12 fix)
    if (m_renderPipeline) {
        m_renderPipeline->setCursorBlinkState(m_cursorVisible);
    }

    // Only repaint the cursor area instead of the entire widget
    updateCursorArea();
}

void BookEditor::setupCursorBlinkTimer()
{
    m_cursorBlinkTimer = new QTimer(this);

    connect(m_cursorBlinkTimer, &QTimer::timeout,
            this, &BookEditor::onCursorBlinkTimeout);

    // The timer runs only while the editor has focus (see focusInEvent/focusOutEvent)
}

double BookEditor::viewHeightBelowBar() const
{
    if (!m_viewportManager) {
        return 0.0;
    }
    const double topBar = m_renderPipeline ? m_renderPipeline->context().topBarHeight : 0.0;
    return m_viewportManager->visibleDocumentHeight() - (topBar / m_viewportManager->viewScale());
}

void BookEditor::scrollByViewHeight(double direction)
{
    if (!m_viewportManager) {
        return;
    }
    // No line goes by unseen under the find/replace bar
    scrollTo(scrollOffset() + (direction * std::max(0.0, viewHeightBelowBar())), false);
}

void BookEditor::centerCursorInView()
{
    if (!m_textBuffer || !m_viewportManager || !m_renderPipeline) {
        return;
    }
    const QRectF caret = m_renderPipeline->caretRect(m_cursorPosition);
    if (caret.isNull()) {
        return;
    }
    // In document units: where the cursor's line is and where the middle of the view below
    // the find/replace bar is
    const double topBar = m_renderPipeline->context().topBarHeight;
    const double caretMiddle = m_renderPipeline->widgetToDocument(caret.center()).y();
    const double viewMiddle = m_renderPipeline->widgetToDocument(QPointF(0.0, topBar)).y() +
                              (viewHeightBelowBar() / 2.0);
    scrollTo(scrollOffset() + caretMiddle - viewMiddle, false);
}

}  // namespace kalahari::editor
