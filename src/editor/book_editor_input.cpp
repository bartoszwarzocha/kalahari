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
#include <QRectF>
#include <QScopedValueRollback>
#include <QTextTable>
#include <QTimer>

#include <memory>
#include <optional>
#include <utility>

namespace kalahari::editor {

namespace {

/// @brief Where an input method puts its window before the cursor is painted: a cursor near
///        the top left corner
constexpr QRectF FIRST_CURSOR_RECT{10, 10, 2, 20};

/// @brief Whether a key types its character (also with AltGr): one that can be printed,
///        unless its modifiers give a command or make it the access key of a menu item
///        (typesText())
bool typesCharacter(const QKeyEvent& event)
{
    return typesText(event.key(), event.modifiers(), isMacOS()) && !event.text().isEmpty() &&
           event.text().at(0).isPrint();
}

/// @brief Whether a key types: a character (typesCharacter()), Backspace or Delete
bool isTypingKey(const QKeyEvent& event)
{
    return event.key() == Qt::Key_Backspace || event.key() == Qt::Key_Delete ||
           typesCharacter(event);
}

/// @brief The pointer over a part of an annotation's card: an I-beam over its text, written
///        in place (an arrow in a read-only text), an arrow over the card, a hand over its
///        buttons
Qt::CursorShape cardPointerShape(const std::optional<AnnotationCardPart>& part, bool readOnly)
{
    if (part == AnnotationCardPart::Text) {
        return readOnly ? Qt::ArrowCursor : Qt::IBeamCursor;
    }
    return part == AnnotationCardPart::Card ? Qt::ArrowCursor : Qt::PointingHandCursor;
}

}  // namespace

void BookEditor::keyPressEvent(QKeyEvent* event)
{
    if (takeObjectKey(*event)) {
        event->accept();
        return;
    }

    // Ctrl pressed over a link: the hand of Ctrl+click at once, as the mouse stays
    if (event->key() == Qt::Key_Control && underMouse()) {
        updatePointerShape(mapFromGlobal(QCursor::pos()), event->modifiers());
    }

    // The word being typed gets no spelling wave until the cursor leaves it
    const QScopedValueRollback<bool> typing(m_spellTypingEdit, isTypingKey(*event));
    // What the keys of the text change is the writer's own writing (isWriting())
    const HandWriting writing(*this);

    // The keys of the text, those of the system the program runs on; else the character of
    // the key
    bool handled = true;
    if (const TextKey textKey = textKeyFor(event->key(), event->modifiers(), isMacOS());
        textKey.action != TextKeyAction::None) {
        performTextKey(textKey.action, textKey.extendSelection);
    } else {
        handled = typeKeyCharacter(*event);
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

bool BookEditor::takeTabKey(QKeyEvent* event)
{
    // Tab and Shift+Tab in a table go to the next or the previous cell; at the start of a
    // list item, or with a selection of items, they take them a level down or up
    const bool tab = event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab;
    const Qt::KeyboardModifiers others =
        event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (tab && others == Qt::NoModifier) {
        const bool back =
            event->key() == Qt::Key_Backtab || event->modifiers().testFlag(Qt::ShiftModifier);
        if (moveToCell(back)) {
            event->accept();
            return true;
        }
        if (tabChangesListLevel()) {
            changeIndent(back ? -1 : 1, false);
            event->accept();
            return true;
        }
    }
    // Tab types a tab character, as in word processors: QWidget::event() would go to the next
    // field. Shift+Tab still goes to the field before, and so does Tab in a read-only text, as
    // in any field. A Tab a field of the editor's own bars left over is not the text's
    if (hasFocus() && !m_readOnly &&
        textKeyFor(event->key(), event->modifiers(), isMacOS()).action == TextKeyAction::Tab) {
        keyPressEvent(event);
        return true;
    }
    return false;
}

bool BookEditor::overridesShortcut(const QKeyEvent& event) const
{
    if (textKeyFor(event.key(), event.modifiers(), isMacOS()).action != TextKeyAction::None) {
        return true;
    }
    // Esc lets go of an image being cropped or selected, Ctrl+] and Ctrl+[ resize the selected
    // one (keyPressEvent())
    const bool escape = event.key() == Qt::Key_Escape && event.modifiers() == Qt::NoModifier;
    const bool imageKey = escape || imageResizeKey(event).has_value();
    return imageKey && (imageCropping() != nullptr || selectedImage().has_value());
}

bool BookEditor::takeObjectKey(const QKeyEvent& event)
{
    // Esc lets go of the edge of columns being dragged: the columns stay as they were
    if (m_columnDrag && event.key() == Qt::Key_Escape) {
        m_columnDrag.reset();
        update();
        return true;
    }

    // An image being cropped in the text takes the keys: Enter crops it, Esc leaves it as it
    // was, the others wait until it is done
    if (imageCropping() != nullptr) {
        const int key = event.key();
        if (key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter) {
            finishImageCrop(key != Qt::Key_Escape);
            updatePointerShape(mapFromGlobal(QCursor::pos()), event.modifiers());
        }
        return true;
    }

    // Esc on the selected image goes back to the text, the cursor after the image; Ctrl+]
    // and Ctrl+[ make it larger and smaller
    if (event.key() == Qt::Key_Escape && event.modifiers() == Qt::NoModifier &&
        leaveSelectedImage()) {
        return true;
    }
    const std::optional<bool> larger = imageResizeKey(event);
    if (!larger) {
        return false;
    }
    if (const std::optional<int> image = selectedImage(); image && !refusesChange()) {
        resizeImageByStep(*image, *larger);
    }
    return true;
}

bool BookEditor::typeKeyCharacter(const QKeyEvent& event)
{
    if (!typesCharacter(event)) {
        return false;
    }
    const QString text = event.text();
    // Caps Lock: a letter typed small with Shift, or a capital without it, shows it on
    // (autocorrect changes a word typed with it on by mistake)
    if (const QChar first = text.at(0); text.size() == 1 && first.isUpper() != first.isLower()) {
        m_capsLockOn = first.isUpper() != event.modifiers().testFlag(Qt::ShiftModifier);
    }
    typeText(text);
    return true;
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

    // The text composed so far leaves the document: the text committed (final input, which
    // also takes the place of a selection) or the text being composed now takes its place
    removePreeditText();
    if (const QString& commitString = event->commitString(); !commitString.isEmpty()) {
        typeText(commitString);
    }
    insertPreeditText(event->preeditString());

    if (m_spellTypingEdit) {
        noteSpellingTyping();
    }
    event->accept();
    update();
}

void BookEditor::removePreeditText()
{
    if (!m_hasComposition) {
        return;
    }
    if (!m_preeditString.isEmpty()) {
        if (const QTextBlock block = m_textBuffer->findBlockByNumber(m_preeditStart.paragraph);
            block.isValid()) {
            QTextCursor cursor(m_textBuffer.get());
            const int start = block.position() + m_preeditStart.offset;
            cursor.setPosition(start);
            cursor.setPosition(start + static_cast<int>(m_preeditString.length()),
                               QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
        }
        setCursorPosition(m_preeditStart);
    }
    m_preeditString.clear();
    m_hasComposition = false;
}

void BookEditor::insertPreeditText(const QString& preedit)
{
    if (preedit.isEmpty()) {
        return;
    }
    m_preeditStart = m_cursorPosition;
    m_preeditString = preedit;
    m_hasComposition = true;

    // With the format typed text gets, the cursor after it
    if (const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
        block.isValid()) {
        QTextCursor cursor(m_textBuffer.get());
        cursor.setPosition(block.position() + m_cursorPosition.offset);
        cursor.insertText(preedit, typingFormat());
    }
    CursorPosition end = m_cursorPosition;
    end.offset += static_cast<int>(preedit.length());
    setCursorPosition(end);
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
                return FIRST_CURSOR_RECT;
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
                const QTextBlock block = m_textBuffer->findBlockByNumber(m_cursorPosition.paragraph);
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
    const QPointF pos = event->position();
    const Qt::KeyboardModifiers modifiers = event->modifiers();

    // An image being cropped in the text: a mark is dragged, a press on its picture changes
    // nothing; a press elsewhere crops it and does what it does
    if (pressImageCrop(pos)) {
        setFocus();
        m_clickCount = 0;
        updatePointerShape(pos, modifiers);
        event->accept();
        return;
    }

    // What a click opens, the cursor staying: a mark or a card; with Ctrl (Cmd on macOS) a
    // link or a cross-reference
    if (!modifiers.testFlag(Qt::ShiftModifier) &&
        (pressMark(*event) || (modifiers.testFlag(Qt::ControlModifier) && pressLink(pos)))) {
        event->accept();
        return;
    }

    setFocus();

    // The edge between two columns of a table: dragged, it sets their widths. A handle of
    // the selected image: dragged, it resizes the image; a click on an image selects it
    if (!(modifiers & (Qt::ShiftModifier | Qt::ControlModifier))) {
        if (pressColumnEdge(pos)) {
            event->accept();
            return;
        }
        if (pressImage(pos)) {
            m_clickCount = 0;
            event->accept();
            return;
        }
    }

    const bool multiClick = countClick(pos);
    placeClick(*event, multiClick);
    event->accept();
}

bool BookEditor::pressMark(const QMouseEvent& event)
{
    // A click on an annotation's card does what its part does; one on an annotation's mark
    // collapses or expands its card, or opens the annotation without cards; one on the mark
    // beside a paragraph chooses a material
    const QPointF pos = event.position();
    if (pressAnnotationCard(pos)) {
        return true;
    }
    if (const std::optional<ParagraphMark> marked = paragraphMarkAt(pos)) {
        openParagraphMark(*marked, event.globalPosition().toPoint());
        return true;
    }
    // A click on a note's text writes it in its frame; on an endnote of another text (at the
    // end of the book), in that text
    if (const QString note = noteTextAt(pos); !note.isEmpty()) {
        if (!m_readOnly) {
            emit noteEditRequested(note);
        }
        return true;
    }
    if (const auto endnote = bookEndnoteAt(pos)) {
        emit bookEndnoteOpenAsked(endnote->first, endnote->second);
        return true;
    }
    const std::optional<AnnotationMark> mark =
        m_renderPipeline ? m_renderPipeline->annotationMarkDetailsAt(pos) : std::nullopt;
    if (!mark) {
        return false;
    }
    // In a cell of a table an annotation has no card (AnnotationCards)
    if (m_annotationCards.hasCard(mark->kind) && tableOf(annotationCardBlock(mark->id)) == nullptr) {
        setAnnotationCollapsed(mark->id, !m_annotationCards.isCollapsed(mark->id));
    } else {
        emit annotationMarkClicked(mark->id);
    }
    return true;
}

bool BookEditor::pressLink(const QPointF& pos)
{
    // A link opens, as in Word
    if (const std::optional<TextLink> link = linkAt(pos)) {
        emit linkOpenAsked(link->address);
        return true;
    }
    // A cross-reference, a row of a list of figures: to the caption's image
    if (const std::optional<CaptionLink> target = captionLinkAt(pos)) {
        followCaptionLink(*target);
        return true;
    }
    return false;
}

bool BookEditor::pressColumnEdge(const QPointF& pos)
{
    const std::optional<ColumnEdge> edge = columnEdgeAt(pos);
    if (!edge) {
        return false;
    }
    m_columnDrag = edge;
    dragColumnEdge(pos);
    return true;
}

bool BookEditor::countClick(const QPointF& pos)
{
    // A click soon after the last one, near it: a double or triple click
    const bool multiClick = m_clickTimer != nullptr && m_clickTimer->isActive() &&
                            (pos - m_lastClickPos).manhattanLength() <= MULTI_CLICK_DISTANCE;
    m_clickCount = multiClick ? m_clickCount + 1 : 1;
    m_lastClickPos = pos;

    if (m_clickTimer == nullptr) {
        m_clickTimer = new QTimer(this);
        m_clickTimer->setSingleShot(true);
        connect(m_clickTimer, &QTimer::timeout, this, [this]() { m_clickCount = 0; });
    }
    m_clickTimer->start(MULTI_CLICK_INTERVAL);
    return multiClick;
}

void BookEditor::placeClick(const QMouseEvent& event, bool multiClick)
{
    const QPointF pos = event.position();
    const bool shift = event.modifiers().testFlag(Qt::ShiftModifier);
    const CursorPosition clickPosition = positionFromPoint(pos);
    if (m_clickCount == 3) {
        // Triple click - select paragraph
        m_cursorPosition = clickPosition;
        selectParagraphAtCursor();
    } else if (m_clickCount == 2 || multiClick) {
        // Double click - select word (handled in mouseDoubleClickEvent), also when our
        // click counting finds it
        m_cursorPosition = clickPosition;
        selectWordAtCursor();
    } else if (!shift && isOverSelectedText(pos)) {
        // A press on the selected text drags it once the mouse moves far enough; released
        // without moving, it places the cursor (mouseReleaseEvent())
        m_textDragPending = true;
        m_textDragStartPos = pos;
    } else {
        if (shift) {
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
}

void BookEditor::mouseMoveEvent(QMouseEvent* event)
{
    // The mouse places the cursor: typewriter scrolling leaves the view where it is
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);

    const QPointF pos = event->position();
    revealUiNearEdge(pos);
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

void BookEditor::revealUiNearEdge(const QPointF& pos)
{
    if (!m_distractionFree || !m_appearance.distractionFree.fadeOnMouseMove) {
        return;
    }
    constexpr qreal edge = 50.0;  // pixels from an edge
    if (pos.y() < edge || pos.y() > height() - edge || pos.x() < edge ||
        pos.x() > width() - edge) {
        // With mouse tracking this runs on every move: repaint only to show faded UI
        const bool wasFaded = m_uiOpacity < 1.0;
        m_uiOpacity = 1.0;
        startUiFade();
        if (wasFaded) {
            update();
        }
    }
}

void BookEditor::updatePointerShape(const QPointF& pos, Qt::KeyboardModifiers modifiers)
{
    if (const Qt::CursorShape shape = pointerShapeAt(pos, modifiers); cursor().shape() != shape) {
        setCursor(shape);
    }
}

Qt::CursorShape BookEditor::pointerShapeAt(const QPointF& pos, Qt::KeyboardModifiers modifiers)
{
    // A hand over an annotation's mark, which opens it, over the mark beside a paragraph, over
    // the buttons of a card and with Ctrl over a link, which Ctrl+click opens; an arrow over a
    // card and over the selected text, which can be dragged; an I-beam elsewhere
    if (const std::optional<Qt::CursorShape> cropping = imageCropPointerAt(pos)) {
        return *cropping;  // an image being cropped: its marks are dragged
    }
    if (hoverAnnotationCard(pos)) {
        return cardPointerShape(m_annotationCards.hoveredPart(), m_readOnly);
    }
    if (!annotationMarkAt(pos).isEmpty() || paragraphMarkAt(pos) ||
        (modifiers.testFlag(Qt::ControlModifier) && (linkAt(pos) || captionLinkAt(pos)))) {
        return Qt::PointingHandCursor;
    }
    if (!(modifiers & (Qt::ShiftModifier | Qt::ControlModifier))) {
        if (const std::optional<Qt::CursorShape> size = sizePointerAt(pos)) {
            return *size;
        }
    }
    if (imagePositionAt(pos) || isOverSelectedText(pos)) {
        return Qt::ArrowCursor;  // an image, which a click selects, or the selected text
    }
    return Qt::IBeamCursor;
}

std::optional<Qt::CursorShape> BookEditor::sizePointerAt(const QPointF& pos) const
{
    if (columnEdgeAt(pos)) {
        return Qt::SplitHCursor;  // the edge between two columns, which can be dragged
    }
    // A handle of the selected image, which resizes it from the corner across
    if (const std::optional<ImageCorner> corner = imageHandleAt(pos)) {
        return *corner == ImageCorner::TopLeft || *corner == ImageCorner::BottomRight
                   ? Qt::SizeFDiagCursor
                   : Qt::SizeBDiagCursor;
    }
    return std::nullopt;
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
        m_imageCropping->sides = 0U;
        updatePointerShape(event->position(), event->modifiers());
        event->accept();
        return;
    }
    if (m_columnDrag) {
        // The edge where it was let go: the widths of the two columns, one step of Undo
        const int column = m_columnDrag->column;
        QTextTable* table = columnDragTable();
        m_columnDrag.reset();
        if (table != nullptr) {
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
    const QPointF pos = event->position();
    if (imageCropping() != nullptr || doubleClickCard(pos) || doubleClickObject(pos)) {
        event->accept();
        return;
    }

    // The word at the place is selected; a third click selects the paragraph
    m_cursorPosition = positionFromPoint(pos);
    selectWordAtCursor();
    m_clickCount = 2;
    m_lastClickPos = pos;
    if (m_clickTimer != nullptr) {
        m_clickTimer->start(MULTI_CLICK_INTERVAL);
    }

    event->accept();
}

bool BookEditor::doubleClickCard(const QPointF& pos)
{
    // A double click on a card edits its annotation; on its buttons it does no more than the
    // first click
    const std::optional<AnnotationCardHit> card = annotationCardAt(pos);
    if (!card) {
        return false;
    }
    if ((card->part == AnnotationCardPart::Card || card->part == AnnotationCardPart::Text) &&
        card->id == m_pressedCard) {
        emit annotationEditRequested(card->id);
    }
    m_pressedCard.clear();
    return true;
}

bool BookEditor::doubleClickObject(const QPointF& pos)
{
    // A double click on an image: its properties, as in Word; it stays selected
    if (const std::optional<int> image = imagePositionAt(pos)) {
        selectImage(*image);
        if (!m_readOnly) {
            emit imagePropertiesAsked(*image, 0);
        }
        return true;
    }
    // On a field: its window, as in LibreOffice
    if (const std::optional<int> field = fieldAt(pos); field && textFieldAt(*field)) {
        if (!m_readOnly) {
            emit fieldEditRequested(*field);
        }
        return true;
    }
    // On a note's number it writes its text in its frame (or on its text, which the first
    // click opened)
    if (const std::optional<NotePlace> note = noteAt(pos)) {
        if (!m_readOnly) {
            emit noteEditRequested(note->note.id);
        }
        return true;
    }
    return false;
}

}  // namespace kalahari::editor
