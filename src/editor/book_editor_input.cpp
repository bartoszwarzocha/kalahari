// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_input.cpp
/// @brief BookEditor: keyboard, input method and mouse events

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/annotation_cards.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QApplication>
#include <QCursor>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QTextTable>
#include <QTimer>

#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::editor {

namespace {

/// @brief Whether a key types: a character (also with AltGr), Backspace or Delete. A
///        character as keyPressEvent() types it (typesText())
bool isTypingKey(const QKeyEvent* event) {
    if (event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete) {
        return true;
    }
    return typesText(event->key(), event->modifiers(), isMacOS()) && !event->text().isEmpty() &&
           event->text().at(0).isPrint();
}

}  // namespace

void BookEditor::keyPressEvent(QKeyEvent* event)
{
    // Esc lets go of the edge of columns being dragged: the columns stay as they were
    if (m_columnDrag && event->key() == Qt::Key_Escape) {
        m_columnDrag.reset();
        update();
        event->accept();
        return;
    }

    // An image being cropped in the text takes the keys: Enter crops it, Esc leaves it as it
    // was, the others wait until it is done
    if (imageCropping() != nullptr) {
        const int key = event->key();
        if (key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter) {
            finishImageCrop(key != Qt::Key_Escape);
            updatePointerShape(mapFromGlobal(QCursor::pos()), event->modifiers());
        }
        event->accept();
        return;
    }

    // Esc on the selected image goes back to the text, the cursor after the image; Ctrl+]
    // and Ctrl+[ make it larger and smaller
    if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier &&
        leaveSelectedImage()) {
        event->accept();
        return;
    }
    if (const std::optional<bool> larger = imageResizeKey(*event)) {
        if (const std::optional<int> image = selectedImage(); image && !refusesChange()) {
            resizeImageByStep(*image, *larger);
        }
        event->accept();
        return;
    }

    // Ctrl pressed over a link: the hand of Ctrl+click at once, as the mouse stays
    if (event->key() == Qt::Key_Control && underMouse()) {
        updatePointerShape(mapFromGlobal(QCursor::pos()), event->modifiers());
    }

    // The word being typed gets no spelling wave until the cursor leaves it
    const QScopedValueRollback<bool> typing(m_spellTypingEdit, isTypingKey(event));
    // What the keys of the text change is the writer's own writing (isWriting())
    const HandWriting writing(*this);

    // The keys of the text, those of the system the program runs on
    bool handled = false;
    const TextKey textKey = textKeyFor(event->key(), event->modifiers(), isMacOS());
    if (textKey.action != TextKeyAction::None) {
        performTextKey(textKey.action, textKey.extendSelection);
        handled = true;
    }

    // Type the character of the key (if not already handled), unless its modifiers give a
    // command or make it the access key of a menu item (typesText())
    if (!handled && typesText(event->key(), event->modifiers(), isMacOS()) &&
        !event->text().isEmpty()) {
        QString text = event->text();
        // Only handle printable characters
        if (!text.isEmpty() && text.at(0).isPrint()) {
            // Caps Lock: a letter typed small with Shift, or a capital without it, shows
            // it on (autocorrect changes a word typed with it on by mistake)
            if (const QChar first = text.at(0);
                text.size() == 1 && first.isUpper() != first.isLower()) {
                m_capsLockOn = first.isUpper() != event->modifiers().testFlag(Qt::ShiftModifier);
            }
            typeText(text);
            handled = true;
        }
    }

    if (handled) {
        if (m_spellTypingEdit) {
            noteSpellingTyping();
        }
        event->accept();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void BookEditor::keyReleaseEvent(QKeyEvent* event)
{
    // Ctrl let go over a link: the I-beam again
    if (event->key() == Qt::Key_Control && underMouse()) {
        updatePointerShape(mapFromGlobal(QCursor::pos()), event->modifiers());
    }
    QWidget::keyReleaseEvent(event);
}

void BookEditor::inputMethodEvent(QInputMethodEvent* event)
{
    if (!m_textBuffer || m_readOnly) {
        event->ignore();
        return;
    }

    // Composed text is typed too (see keyPressEvent())
    const QScopedValueRollback<bool> typing(
        m_spellTypingEdit, !event->commitString().isEmpty() || !event->preeditString().isEmpty() ||
                               m_hasComposition);
    const HandWriting writing(*this);

    // Phase 11: Use QTextCursor for IME operations
    if (!m_textBuffer) return;

    // Handle committed text (final input)
    const QString& commitString = event->commitString();
    if (!commitString.isEmpty()) {
        // If we had composition, it's been replaced by commit
        if (m_hasComposition) {
            // The preedit text is already in the document, delete it first
            if (!m_preeditString.isEmpty()) {
                QTextBlock block = m_textBuffer->findBlockByNumber(m_preeditStart.paragraph);
                if (block.isValid()) {
                    QTextCursor cursor(m_textBuffer.get());
                    int startPos = block.position() + m_preeditStart.offset;
                    cursor.setPosition(startPos);
                    cursor.setPosition(startPos + m_preeditString.length(), QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                }
                setCursorPosition(m_preeditStart);
            }
            m_preeditString.clear();
            m_hasComposition = false;
        }

        // Insert committed text (this handles selection deletion too)
        typeText(commitString);
    }

    // Handle preedit text (composition in progress)
    const QString& preeditString = event->preeditString();
    if (m_hasComposition) {
        // Remove old preedit text
        if (!m_preeditString.isEmpty()) {
            QTextBlock block = m_textBuffer->findBlockByNumber(m_preeditStart.paragraph);
            if (block.isValid()) {
                QTextCursor cursor(m_textBuffer.get());
                int startPos = block.position() + m_preeditStart.offset;
                cursor.setPosition(startPos);
                cursor.setPosition(startPos + m_preeditString.length(), QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
            }
            setCursorPosition(m_preeditStart);
        }
    }

    if (!preeditString.isEmpty()) {
        // Store composition state
        m_preeditStart = m_cursorPosition;
        m_preeditString = preeditString;
        m_hasComposition = true;

        // Insert preedit text using QTextCursor, with the format typed text gets
        QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
        if (block.isValid()) {
            QTextCursor cursor(m_textBuffer.get());
            cursor.setPosition(block.position() + m_cursorPosition.offset);
            cursor.insertText(preeditString, typingFormat());
        }

        // Move cursor to end of preedit
        CursorPosition newPos = m_cursorPosition;
        newPos.offset += preeditString.length();
        setCursorPosition(newPos);
    } else {
        // No preedit, clear composition state
        m_preeditString.clear();
        m_hasComposition = false;
    }

    if (m_spellTypingEdit) {
        noteSpellingTyping();
    }
    event->accept();
    update();
}

QVariant BookEditor::inputMethodQuery(Qt::InputMethodQuery query) const
{
    switch (query) {
        case Qt::ImEnabled:
            return !m_readOnly;

        case Qt::ImCursorRectangle: {
            // Cursor rectangle for IME positioning, from the pipeline that paints the cursor
            const QRectF rect = m_renderPipeline ? m_renderPipeline->cursorRect() : QRectF();
            if (rect.isEmpty()) {
                // Default position at top-left with some offset
                return QRectF(10, 10, 2, 20);
            }
            return rect;
        }

        case Qt::ImFont:
            return font();

        case Qt::ImCursorPosition:
            return m_cursorPosition.offset;

        case Qt::ImSurroundingText: {
            // Phase 11: Return text of current paragraph using QTextBlock
            if (m_textBuffer) {
                QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
                if (block.isValid()) {
                    return block.text();
                }
            }
            return QString();
        }

        case Qt::ImCurrentSelection: {
            if (hasSelection()) {
                return selectedText();
            }
            return QString();
        }

        case Qt::ImAnchorPosition:
            return m_selectionAnchor.offset;

        case Qt::ImHints:
            return static_cast<int>(Qt::ImhMultiLine);

        default:
            break;
    }

    return QWidget::inputMethodQuery(query);
}

// =============================================================================
// Mouse Event Handlers (Phase 3.9/3.10/3.11)
// =============================================================================

void BookEditor::mousePressEvent(QMouseEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }

    // An image being cropped in the text: a mark is dragged, a press on its picture changes
    // nothing; a press elsewhere crops it and does what it does
    if (pressImageCrop(event->position())) {
        setFocus();
        m_clickCount = 0;
        updatePointerShape(event->position(), event->modifiers());
        event->accept();
        return;
    }

    // A click on an annotation's card does what its part does; one on an annotation's mark
    // collapses or expands its card, or opens the annotation without cards; one on the mark
    // beside a paragraph chooses a material. The cursor stays.
    if (!(event->modifiers() & Qt::ShiftModifier)) {
        if (pressAnnotationCard(event->position())) {
            event->accept();
            return;
        }
        if (const std::optional<ParagraphMark> marked = paragraphMarkAt(event->position())) {
            openParagraphMark(*marked, event->globalPosition().toPoint());
            event->accept();
            return;
        }
        // A click on a note's text writes it in its frame; on an endnote of another text (at
        // the end of the book), in that text
        if (const QString note = noteTextAt(event->position()); !note.isEmpty()) {
            if (!m_readOnly) {
                emit noteEditRequested(note);
            }
            event->accept();
            return;
        }
        if (const auto endnote = bookEndnoteAt(event->position())) {
            emit bookEndnoteOpenAsked(endnote->first, endnote->second);
            event->accept();
            return;
        }
        const std::optional<AnnotationMark> mark =
            m_renderPipeline ? m_renderPipeline->annotationMarkDetailsAt(event->position())
                             : std::nullopt;
        if (mark) {
            // In a cell of a table an annotation has no card (AnnotationCards)
            if (m_annotationCards.hasCard(mark->kind) &&
                tableOf(annotationCardBlock(mark->id)) == nullptr) {
                setAnnotationCollapsed(mark->id, !m_annotationCards.isCollapsed(mark->id));
            } else {
                emit annotationMarkClicked(mark->id);
            }
            event->accept();
            return;
        }
    }

    // Ctrl+click on a link (Cmd+click on macOS) opens it, as in Word; the cursor stays
    if ((event->modifiers() & Qt::ControlModifier) && !(event->modifiers() & Qt::ShiftModifier)) {
        if (const std::optional<TextLink> link = linkAt(event->position())) {
            emit linkOpenAsked(link->address);
            event->accept();
            return;
        }
        // A cross-reference, a row of a list of figures: to the caption's image
        if (const std::optional<CaptionLink> target = captionLinkAt(event->position())) {
            followCaptionLink(*target);
            event->accept();
            return;
        }
    }

    // Set focus on click
    setFocus();

    QPointF clickPos = event->position();

    // The edge between two columns of a table: dragged, it sets their widths. A handle of
    // the selected image: dragged, it resizes the image; a click on an image selects it
    if (!(event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))) {
        if (std::optional<ColumnEdge> edge = columnEdgeAt(clickPos)) {
            m_columnDrag = edge;
            dragColumnEdge(clickPos);
            event->accept();
            return;
        }
        if (pressImage(clickPos)) {
            m_clickCount = 0;
            event->accept();
            return;
        }
    }

    // Check for multi-click (double/triple)
    bool isMultiClick = false;
    if (m_clickTimer != nullptr && m_clickTimer->isActive()) {
        // Check distance from last click
        qreal distance = (clickPos - m_lastClickPos).manhattanLength();
        if (distance <= MULTI_CLICK_DISTANCE) {
            ++m_clickCount;
            isMultiClick = true;
        } else {
            m_clickCount = 1;
        }
    } else {
        m_clickCount = 1;
    }

    m_lastClickPos = clickPos;

    // Start/restart click timer
    if (m_clickTimer == nullptr) {
        m_clickTimer = new QTimer(this);
        m_clickTimer->setSingleShot(true);
        connect(m_clickTimer, &QTimer::timeout, this, [this]() {
            m_clickCount = 0;
        });
    }
    m_clickTimer->start(MULTI_CLICK_INTERVAL);

    // Convert click to cursor position
    CursorPosition clickPosition = positionFromPoint(clickPos);

    if (m_clickCount == 3) {
        // Triple click - select paragraph
        m_cursorPosition = clickPosition;
        selectParagraphAtCursor();
    } else if (m_clickCount == 2 || isMultiClick) {
        // Double click - select word (handled in mouseDoubleClickEvent)
        // But we still need to set position for the case when double-click
        // is detected through our click counting
        m_cursorPosition = clickPosition;
        selectWordAtCursor();
    } else if (!(event->modifiers() & Qt::ShiftModifier) && isOverSelectedText(clickPos)) {
        // A press on the selected text drags it once the mouse moves far enough; released
        // without moving, it places the cursor (mouseReleaseEvent())
        m_textDragPending = true;
        m_textDragStartPos = clickPos;
    } else {
        // Single click - position cursor
        if (event->modifiers() & Qt::ShiftModifier) {
            // Shift+click extends selection
            extendSelection(clickPosition);
            update();
        } else {
            // Normal click clears selection and positions cursor
            clearSelection();
            m_selectionAnchor = clickPosition;
            setCursorPosition(clickPosition);
        }

        // Start drag selection
        m_isDragging = true;
    }

    event->accept();
}

void BookEditor::mouseMoveEvent(QMouseEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    // In Distraction-Free, the texts at the edges come back when the mouse nears an edge
    if (m_distractionFree) {
        // Check if mouse is near edges for fade trigger
        QPointF pos = event->position();
        qreal edgeThreshold = 50.0;  // Pixels from edge
        bool nearEdge = (pos.y() < edgeThreshold ||
                         pos.y() > height() - edgeThreshold ||
                         pos.x() < edgeThreshold ||
                         pos.x() > width() - edgeThreshold);

        if (nearEdge && m_appearance.distractionFree.fadeOnMouseMove) {
            // With mouse tracking this runs on every move: repaint only to show faded UI
            const bool wasFaded = m_uiOpacity < 1.0;
            m_uiOpacity = 1.0;
            startUiFade();
            if (wasFaded) {
                update();
            }
        }
    }

    const QPointF pos = event->position();
    if (!(event->buttons() & Qt::LeftButton)) {
        updatePointerShape(pos, event->modifiers());
        QWidget::mouseMoveEvent(event);
        return;
    }

    if (m_columnDrag) {
        dragColumnEdge(pos);
        event->accept();
        return;
    }
    if (imageCropping() != nullptr) {
        dragImageCrop(pos);
        event->accept();
        return;
    }
    if (m_imageResize) {
        dragImageHandle(pos);
        event->accept();
        return;
    }

    if (m_textDragPending) {
        if ((pos - m_textDragStartPos).manhattanLength() >= QApplication::startDragDistance()) {
            m_textDragPending = false;
            m_imagePressed = false;
            startTextDrag();
        }
        event->accept();
        return;
    }

    if (!m_isDragging) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // The selection follows the mouse; past the top or bottom edge the view scrolls
    extendMouseSelection(pos);
    ensureCursorVisible();
    updateAutoScroll(pos, false);

    event->accept();
}

void BookEditor::updatePointerShape(const QPointF& pos, Qt::KeyboardModifiers modifiers)
{
    // A hand over an annotation's mark, which opens it, over the mark beside a paragraph, over
    // the buttons of a card and with Ctrl over a link, which Ctrl+click opens; an arrow over a
    // card and over the selected text, which can be dragged; an I-beam elsewhere
    Qt::CursorShape shape = Qt::IBeamCursor;
    if (const std::optional<Qt::CursorShape> cropping = imageCropPointerAt(pos)) {
        shape = *cropping;  // an image being cropped: its marks are dragged
    } else if (hoverAnnotationCard(pos)) {
        // Its text is written in place: an I-beam over it (an arrow in a read-only text)
        const std::optional<AnnotationCardPart>& part = m_annotationCards.hoveredPart();
        if (part == AnnotationCardPart::Text) {
            shape = m_readOnly ? Qt::ArrowCursor : Qt::IBeamCursor;
        } else {
            shape = part == AnnotationCardPart::Card ? Qt::ArrowCursor : Qt::PointingHandCursor;
        }
    } else if (!annotationMarkAt(pos).isEmpty() || paragraphMarkAt(pos) ||
               ((modifiers & Qt::ControlModifier) &&
                (linkAt(pos).has_value() || captionLinkAt(pos).has_value()))) {
        shape = Qt::PointingHandCursor;
    } else if (!(modifiers & (Qt::ShiftModifier | Qt::ControlModifier)) &&
               columnEdgeAt(pos).has_value()) {
        shape = Qt::SplitHCursor;  // the edge between two columns, which can be dragged
    } else if (const std::optional<ImageCorner> corner =
                   !(modifiers & (Qt::ShiftModifier | Qt::ControlModifier)) ? imageHandleAt(pos)
                                                                            : std::nullopt) {
        // A handle of the selected image, which resizes it from the corner across
        shape = *corner == ImageCorner::TopLeft || *corner == ImageCorner::BottomRight
                    ? Qt::SizeFDiagCursor
                    : Qt::SizeBDiagCursor;
    } else if (imagePositionAt(pos).has_value() || isOverSelectedText(pos)) {
        shape = Qt::ArrowCursor;  // an image, which a click selects, or the selected text
    }
    if (cursor().shape() != shape) {
        setCursor(shape);
    }
}

void BookEditor::mouseReleaseEvent(QMouseEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    if (event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    stopAutoScroll();
    m_isDragging = false;
    if (imageCropping() != nullptr && m_imageCropping) {
        // The mark let go: the image is cropped only when it is done (Enter, a click outside)
        m_imageCropping->sides = 0;
        updatePointerShape(event->position(), event->modifiers());
        event->accept();
        return;
    }
    if (m_columnDrag) {
        // The edge where it was let go: the widths of the two columns, one step of Undo
        const int column = m_columnDrag->column;
        QTextTable* table = columnDragTable();
        m_columnDrag.reset();
        if (table) {
            setColumnEdge(*table, column, m_columnDragX);
        }
        updatePointerShape(event->position(), event->modifiers());
        update();
        event->accept();
        return;
    }
    if (m_imageResize) {
        finishImageResize();
        updatePointerShape(event->position(), event->modifiers());
        event->accept();
        return;
    }
    if (m_imagePressed) {
        // A click on an image without dragging it: it stays selected
        m_imagePressed = false;
        m_textDragPending = false;
        event->accept();
        return;
    }
    if (m_textDragPending) {
        // A click on the selected text without dragging places the cursor there
        m_textDragPending = false;
        clearSelection();
        const CursorPosition position = positionFromPoint(event->position());
        m_selectionAnchor = position;
        setCursorPosition(position);
    }
    event->accept();
}

void BookEditor::mouseDoubleClickEvent(QMouseEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    if (event->button() != Qt::LeftButton) {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }

    // On an image being cropped (the first click left it so): nothing more
    if (imageCropping() != nullptr) {
        event->accept();
        return;
    }

    // A double click on a card edits its annotation; on its buttons it does no more than
    // the first click
    if (const std::optional<AnnotationCardHit> card = annotationCardAt(event->position())) {
        if ((card->part == AnnotationCardPart::Card || card->part == AnnotationCardPart::Text) &&
            card->id == m_pressedCard) {
            emit annotationEditRequested(card->id);
        }
        m_pressedCard.clear();
        event->accept();
        return;
    }

    // A double click on an image: its properties, as in Word; it stays selected
    if (const std::optional<int> image = imagePositionAt(event->position())) {
        selectImage(*image);
        if (!m_readOnly) {
            emit imagePropertiesAsked(*image, 0);
        }
        event->accept();
        return;
    }

    // A double click on a field: its window, as in LibreOffice
    if (const std::optional<int> field = fieldAt(event->position()); field && textFieldAt(*field)) {
        if (!m_readOnly) {
            emit fieldEditRequested(*field);
        }
        event->accept();
        return;
    }

    // A double click on a note's number writes its text in its frame (or on its text, which
    // the first click opened)
    if (const std::optional<NotePlace> note = noteAt(event->position())) {
        if (!m_readOnly) {
            emit noteEditRequested(note->note.id);
        }
        event->accept();
        return;
    }

    // Position cursor at double-click location
    CursorPosition clickPosition = positionFromPoint(event->position());
    m_cursorPosition = clickPosition;

    // Select word at cursor
    selectWordAtCursor();

    // Update click count for triple-click detection
    m_clickCount = 2;
    m_lastClickPos = event->position();
    if (m_clickTimer != nullptr) {
        m_clickTimer->start(MULTI_CLICK_INTERVAL);
    }

    event->accept();
}

}  // namespace kalahari::editor
