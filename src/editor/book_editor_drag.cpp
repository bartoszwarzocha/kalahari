// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_drag.cpp
/// @brief BookEditor: text dragged and dropped, and the view scrolled on its own while the
///        mouse selects or drags text past its edge

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/annotation_cards.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QAbstractTextDocumentLayout>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QScopedValueRollback>
#include <QTimer>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <ranges>
#include <vector>

namespace kalahari::editor {

namespace {

// Automatic scrolling while selecting with the mouse or dragging text: one step per
// interval, longer the further the mouse is past the edge (or into the edge band, for
// dragged text)
constexpr int AUTO_SCROLL_INTERVAL = 25;           // ms
constexpr qreal AUTO_SCROLL_DROP_BAND = 24.0;      // px at the top and bottom edges
constexpr qreal AUTO_SCROLL_MIN_STEP = 2.0;        // px
constexpr qreal AUTO_SCROLL_MAX_STEP = 60.0;       // px

}  // namespace

void BookEditor::dragEnterEvent(QDragEnterEvent* event)
{
    if (!m_textBuffer || m_readOnly || !canInsertFromMimeData(event->mimeData())) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void BookEditor::dragMoveEvent(QDragMoveEvent* event)
{
    if (!m_textBuffer || m_readOnly || !canInsertFromMimeData(event->mimeData())) {
        event->ignore();
        return;
    }

    const QPointF pos = event->position();
    updateAutoScroll(pos, true);

    // The selected text is not moved onto itself
    const CursorPosition position = positionFromPoint(pos);
    if (event->source() == this && event->proposedAction() == Qt::MoveAction &&
        isInSelection(position)) {
        m_renderPipeline->setDropCaret(std::nullopt);
        event->ignore();
        return;
    }

    m_renderPipeline->setDropCaret(position);
    event->acceptProposedAction();
}

void BookEditor::dragLeaveEvent(QDragLeaveEvent* event)
{
    stopAutoScroll();
    m_renderPipeline->setDropCaret(std::nullopt);
    event->accept();
}

void BookEditor::dropEvent(QDropEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    stopAutoScroll();
    m_renderPipeline->setDropCaret(std::nullopt);

    const bool moveSelection = event->source() == this && event->dropAction() == Qt::MoveAction;
    if (!dropMimeData(event->mimeData(), positionFromPoint(event->position()), moveSelection)) {
        event->ignore();
        return;
    }
    setFocus();
    event->accept();
}

bool BookEditor::isOverSelectedText(const QPointF& widgetPos) const
{
    if (!hasSelection() || !m_textBuffer) {
        return false;
    }

    // The character under the point: the layout's exact hit, which misses the space around
    // the text and the gaps between pages
    const int hit = m_textBuffer->documentLayout()->hitTest(documentPointAt(widgetPos),
                                                            Qt::ExactHit);
    if (hit < 0) {
        return false;
    }
    const QTextBlock block = m_textBuffer->findBlock(hit);
    const CursorPosition position{.paragraph = block.blockNumber(),
                                  .offset = hit - block.position()};

    const SelectionRange sel = m_selection.normalized();
    return sel.start <= position && position < sel.end;
}

bool BookEditor::isInSelection(const CursorPosition& position) const
{
    const SelectionRange sel = m_selection.normalized();
    return hasSelection() && sel.start <= position && position <= sel.end;
}

void BookEditor::startTextDrag()
{
    std::unique_ptr<QMimeData> mimeData = createMimeDataFromSelection();
    if (!mimeData) {
        return;
    }

    // Stay at the dragged text if the drop target edits the document before it (two places:
    // a selection of the document's cursor would take a table it goes into whole)
    const SelectionRange sel = m_selection.normalized();
    QTextCursor dragged = createCursor(m_textBuffer.get(), sel.start);
    const QTextCursor draggedEnd = createCursor(m_textBuffer.get(), sel.end);

    auto* drag = new QDrag(this);  // Qt deletes it once the drag is over
    drag->setMimeData(mimeData.release());
    m_draggingText = true;
    // A read-only text is only copied
    const Qt::DropAction action =
        m_readOnly ? drag->exec(Qt::CopyAction, Qt::CopyAction)
                   : drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::MoveAction);
    m_draggingText = false;
    stopAutoScroll();

    // Moved to another widget or program: the text leaves the editor (dropMimeData()
    // moves it within the editor). The editor's own find bar only takes a copy.
    const auto* target = qobject_cast<QWidget*>(drag->target());
    const bool movedAway = !m_readOnly && action == Qt::MoveAction && target != this &&
                           (target == nullptr || !isAncestorOf(target));
    if (movedAway && dragged.position() < draggedEnd.position()) {
        // Selected cells are cleared, the cells staying
        const std::optional<TableCellRange> cells =
            selectedCells(*m_textBuffer, dragged.position(), draggedEnd.position());
        clearSelection();
        if (cells) {
            dragged.beginEditBlock();
            const std::vector<QTextTableCell> cleared = startingCellsOf(*cells);
            for (const QTextTableCell& cell : std::views::reverse(cleared)) {
                clearCell(dragged, cell);
            }
            dragged.endEditBlock();
            dragged.setPosition(cells->table->cellAt(cells->firstRow, cells->firstColumn).firstPosition());
        } else {
            removeKeepingTables(dragged, dragged.position(), draggedEnd.position(), false);
        }
        finishEdit(dragged);
    }
}

void BookEditor::extendMouseSelection(const QPointF& widgetPos)
{
    // Past the top or bottom edge, the selection ends in the first or last visible line;
    // automatic scrolling brings the next lines in
    const double y = std::clamp(widgetPos.y(), 0.0, std::max(0.0, height() - 1.0));
    const CursorPosition position = positionFromPoint(QPointF(widgetPos.x(), y));

    m_cursorPosition = position;
    setSelection({.start = m_selectionAnchor, .end = position});
    syncPipelineCursor();
    update();
}

void BookEditor::updateAutoScroll(const QPointF& widgetPos, bool forDrop)
{
    m_autoScrollPos = widgetPos;
    m_autoScrollForDrop = forDrop;
    if (autoScrollStep() == 0.0) {
        stopAutoScroll();
        return;
    }

    if (m_autoScrollTimer == nullptr) {
        m_autoScrollTimer = new QTimer(this);
        m_autoScrollTimer->setInterval(AUTO_SCROLL_INTERVAL);
        connect(m_autoScrollTimer, &QTimer::timeout, this, &BookEditor::onAutoScrollTimeout);
    }
    if (!m_autoScrollTimer->isActive()) {
        m_autoScrollTimer->start();
    }
}

void BookEditor::stopAutoScroll()
{
    if (m_autoScrollTimer != nullptr) {
        m_autoScrollTimer->stop();
    }
}

double BookEditor::autoScrollStep() const
{
    // Dragged text scrolls the view in a band along the top and bottom edges, a mouse
    // selection past them
    const double band = m_autoScrollForDrop ? AUTO_SCROLL_DROP_BAND : 0.0;
    const double y = m_autoScrollPos.y();
    double distance = 0.0;
    if (y < band) {
        distance = y - band;
    } else if (y > height() - band) {
        distance = y - (height() - band);
    }
    if (distance == 0.0) {
        return 0.0;
    }
    const double step =
        std::clamp(std::abs(distance) / 2.0, AUTO_SCROLL_MIN_STEP, AUTO_SCROLL_MAX_STEP);
    return distance < 0.0 ? -step : step;
}

void BookEditor::onAutoScrollTimeout()
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    // The step is in view pixels (page mode zooms the document)
    const double scale = m_viewportManager ? m_viewportManager->viewScale() : 1.0;
    const double step = autoScrollStep() / scale;
    const qreal before = scrollOffset();
    if (step != 0.0) {
        scrollBy(step, false);
    }
    if (scrollOffset() == before) {
        stopAutoScroll();  // the mouse is back inside, or the view is at the end
        return;
    }

    // The text under the mouse has moved: the selection or the drop caret follows it
    if (m_autoScrollForDrop) {
        const CursorPosition position = positionFromPoint(m_autoScrollPos);
        if (m_draggingText && isInSelection(position)) {
            m_renderPipeline->setDropCaret(std::nullopt);
        } else {
            m_renderPipeline->setDropCaret(position);
        }
    } else if (m_isDragging) {
        extendMouseSelection(m_autoScrollPos);
    }
}

}  // namespace kalahari::editor
