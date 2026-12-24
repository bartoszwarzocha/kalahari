// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_notes.cpp
/// @brief BookEditor: footnotes and endnotes - inserting them, their text, their place

#include "kalahari/editor/detail/book_editor_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/buffer_commands.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QMenu>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The room kept between a note scrolled into view and the view's edges, in pixels
constexpr qreal NOTE_SCROLL_MARGIN = 30.0;

}  // namespace

QString BookEditor::insertNote(NoteKind kind)
{
    if (refusesChange()) {
        return {};
    }
    ensureDocument();
    QTextDocument* document = m_textBuffer.get();

    // After the selection, which stays text (as in Word): one undo step that brings the
    // selection back
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    int position = calculateAbsolutePosition(m_cursorPosition);
    if (hasSelection()) {
        position = calculateAbsolutePosition(m_selection.normalized().end);
        clearSelection();
    }
    QTextCursor step(document);
    step.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor cursor(document);
    cursor.setPosition(position);
    leaveObject(cursor);  // never in the block of a line or a break

    Footnote note;
    note.id = newFootnoteId(noteIds(*document));
    note.kind = kind;
    QTextCharFormat format = insertionFormat(cursor);
    setFootnote(format, note);
    cursor.insertText(QString(QChar::ObjectReplacementCharacter), format);
    const CursorPosition after = absoluteToCursorPosition(document, cursor.position());
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = after, .selection = {}}] { m_stepCursor = state; }));
    step.endEditBlock();
    m_learnableChange.reset();
    m_insertedNote = InsertedNote{.id = note.id, .undoSteps = document->availableUndoSteps()};

    m_selectionAnchor = after;
    finishEdit(cursor);
    return note.id;
}

std::optional<NotePlace> BookEditor::noteOf(const QString& id) const
{
    if (!m_textBuffer || id.isEmpty()) {
        return std::nullopt;
    }
    return findNote(*m_textBuffer, id);
}

QString BookEditor::noteTitle(NoteKind kind, const QString& number)
{
    //: The note in its frame, its tooltip and its menu; %1 is its number. In Polish: Przypis
    //: końcowy %1
    return kind == NoteKind::Endnote ? tr("Endnote %1").arg(number)
                                     //: In Polish: Przypis dolny %1
                                     : tr("Footnote %1").arg(number);
}

std::optional<NoteRange> BookEditor::notePlaceAt(const QPointF& widgetPos) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return std::nullopt;
    }
    return layout->notePositionAt(documentPointAt(widgetPos));
}

QString BookEditor::noteTextAt(const QPointF& widgetPos) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return {};
    }
    const std::optional<KalahariTextDocumentLayout::NoteArea> area =
        layout->noteAreaAt(documentPointAt(widgetPos));
    return area && area->elementId.isEmpty() ? area->id : QString();
}

std::optional<std::pair<QString, QString>> BookEditor::bookEndnoteAt(
    const QPointF& widgetPos) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return std::nullopt;
    }
    const std::optional<KalahariTextDocumentLayout::NoteArea> area =
        layout->noteAreaAt(documentPointAt(widgetPos));
    if (!area || area->elementId.isEmpty()) {
        return std::nullopt;
    }
    return std::pair{area->elementId, area->id};
}

void BookEditor::setFootnoteContext(const FootnoteContext& context)
{
    if (context == m_footnoteContext) {
        return;
    }
    m_footnoteContext = context;
    if (KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get())) {
        layout->setFootnoteContext(context);
    }
    update();  // the numbers, and the endnotes after the last paragraph
}

const FootnoteContext& BookEditor::footnoteContext() const
{
    return m_footnoteContext;
}

std::vector<Footnote> BookEditor::noteList() const
{
    std::vector<Footnote> notes;
    if (const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get())) {
        for (const NotePlace& place : layout->footnoteNumbers().notes()) {
            notes.push_back(place.note);
        }
    }
    return notes;
}

void BookEditor::checkNotesSoon()
{
    // Once after the edits of a step (an undo step of many changes is one check)
    if (m_notesCheckPending) {
        return;
    }
    m_notesCheckPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_notesCheckPending = false;
        std::vector<Footnote> notes = noteList();
        if (notes != m_shownNotes) {
            m_shownNotes = std::move(notes);
            emit notesChanged();
        }
    });
}

void BookEditor::addNoteActions(QMenu& menu, const NotePlace& note)
{
    const QString id = note.note.id;
    const bool endnote = note.note.kind == NoteKind::Endnote;
    QAction* edit = menu.addAction(
        //: The context menu of a note's number. In Polish: &Edytuj przypis
        endnote ? tr("&Edit Endnote")
                //: In Polish: &Edytuj przypis
                : tr("&Edit Footnote"),
        this, [this, id]() { emit noteEditRequested(id); });
    disableWhileReadOnly(edit);
    QAction* convert = menu.addAction(
        //: In Polish: &Zamień na przypis dolny
        endnote ? tr("Con&vert to Footnote")
                //: In Polish: &Zamień na przypis końcowy
                : tr("Con&vert to Endnote"),
        this, [this, id, endnote]() {
            setNoteKind(id, endnote ? NoteKind::Footnote : NoteKind::Endnote);
        });
    disableWhileReadOnly(convert);
    QAction* remove = menu.addAction(
        //: In Polish: &Usuń przypis
        endnote ? tr("Delete Endn&ote")
                //: In Polish: &Usuń przypis
                : tr("Delete F&ootnote"),
        this, [this, id]() { removeNote(id); });
    disableWhileReadOnly(remove);
}

QString BookEditor::noteNumber(const QString& id) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    return layout != nullptr ? layout->footnoteNumbers().numberOf(id) : QString();
}

std::optional<NotePlace> BookEditor::noteAtCursor() const
{
    if (!m_textBuffer) {
        return std::nullopt;
    }
    // The number selected alone, or the one just before the cursor
    int position = calculateAbsolutePosition(m_cursorPosition) - 1;
    if (hasSelection()) {
        const SelectionRange range = m_selection.normalized();
        const int from = calculateAbsolutePosition(range.start);
        if (calculateAbsolutePosition(range.end) != from + 1) {
            return std::nullopt;
        }
        position = from;
    }
    if (position < 0) {
        return std::nullopt;
    }
    QTextCursor cursor(m_textBuffer.get());
    cursor.setPosition(position + 1);
    const std::optional<Footnote> note = footnoteOf(cursor.charFormat());
    if (!note || m_textBuffer->characterAt(position) != QChar::ObjectReplacementCharacter) {
        return std::nullopt;
    }
    return NotePlace{.position = position, .note = *note};
}

std::optional<NotePlace> BookEditor::noteAt(const QPointF& widgetPos) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return std::nullopt;
    }
    const QPointF point = documentPointAt(widgetPos);

    // Its text: under its paragraph, at the bottom of a page, after the last paragraph
    const std::optional<KalahariTextDocumentLayout::NoteArea> area = layout->noteAreaAt(point);
    if (area) {
        // Not of another text's endnote: the ids of texts may meet
        return area->elementId.isEmpty() ? noteOf(area->id) : std::nullopt;
    }

    // Its number: the character under the point (the layout's exact hit)
    const int hit = m_textBuffer->documentLayout()->hitTest(point, Qt::ExactHit);
    if (hit < 0) {
        return std::nullopt;
    }
    if (const NotePlace* place = layout->footnoteNumbers().noteAt(hit)) {
        return *place;
    }
    return std::nullopt;
}

bool BookEditor::setNoteContent(const QString& id, const QString& content, bool joinInsertion)
{
    if (m_readOnly || !m_textBuffer) {
        return false;
    }
    const std::optional<NotePlace> place = findNote(*m_textBuffer, id);
    if (!place) {
        return false;
    }
    if (place->note.content == content) {
        return true;
    }
    QTextDocument* document = m_textBuffer.get();

    // A part of the step of its insertion while nothing was done since; else a step of its own
    const bool join = joinInsertion && m_insertedNote && m_insertedNote->id == id &&
                      m_insertedNote->undoSteps == document->availableUndoSteps() &&
                      document->availableRedoSteps() == 0;
    QTextCursor step(document);
    if (join) {
        step.joinPreviousEditBlock();
    } else {
        step.beginEditBlock();
        document->appendUndoItem(new CallbackUndoItem(
            [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
                m_stepCursor = state;
            }));
    }
    setNoteContentAt(*document, place->position, content);
    step.endEditBlock();
    if (m_insertedNote && m_insertedNote->id == id) {
        m_insertedNote.reset();  // written: no longer new, a change of it is a step of its own
    }
    m_learnableChange.reset();

    update();
    emit contentChanged();
    return true;
}

void BookEditor::cancelNewNote(const QString& id)
{
    takeOutNewNote(id, false);
}

void BookEditor::undoNewNote(const QString& id)
{
    takeOutNewNote(id, true);
}

void BookEditor::takeOutNewNote(const QString& id, bool redoable)
{
    if (!m_textBuffer || !findNote(*m_textBuffer, id)) {
        m_insertedNote.reset();
        return;
    }
    const bool undoable = m_insertedNote && m_insertedNote->id == id &&
                          m_insertedNote->undoSteps == m_textBuffer->availableUndoSteps() &&
                          m_textBuffer->availableRedoSteps() == 0;
    m_insertedNote.reset();
    if (!undoable) {
        removeNote(id);
    } else if (redoable) {
        undo();
    } else {
        undoWithoutRedo();
    }
}

bool BookEditor::setNoteKind(const QString& id, NoteKind kind)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    const std::optional<NotePlace> place = findNote(*m_textBuffer, id);
    if (!place) {
        return false;
    }
    if (place->note.kind == kind) {
        return true;
    }
    QTextDocument* document = m_textBuffer.get();
    QTextCursor step(document);
    step.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = m_cursorPosition, .selection = m_selection}] {
            m_stepCursor = state;
        }));
    QTextCursor cursor(document);
    cursor.setPosition(place->position);
    cursor.setPosition(place->position + 1, QTextCursor::KeepAnchor);
    QTextCharFormat format = cursor.charFormat();
    Footnote note = place->note;
    note.kind = kind;
    setFootnote(format, note);
    cursor.setCharFormat(format);
    step.endEditBlock();
    m_learnableChange.reset();

    update();
    emit contentChanged();
    return true;
}

bool BookEditor::removeNote(const QString& id)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    const std::optional<NotePlace> place = findNote(*m_textBuffer, id);
    if (!place) {
        return false;
    }
    QTextDocument* document = m_textBuffer.get();

    // The cursor where the number was, the selection gone; undone, both come back
    const StepCursor before{.cursor = m_cursorPosition, .selection = m_selection};
    clearSelection();
    QTextCursor step(document);
    step.beginEditBlock();
    document->appendUndoItem(new CallbackUndoItem([this, before] { m_stepCursor = before; }));
    QTextCursor cursor(document);
    cursor.setPosition(place->position);
    cursor.setPosition(place->position + 1, QTextCursor::KeepAnchor);
    cursor.removeSelectedText();
    const CursorPosition after = absoluteToCursorPosition(document, cursor.position());
    document->appendUndoItem(new CallbackUndoItem(
        [this, state = StepCursor{.cursor = after, .selection = {}}] { m_stepCursor = state; }));
    step.endEditBlock();
    m_learnableChange.reset();

    m_selectionAnchor = after;
    finishEdit(cursor);
    return true;
}

void BookEditor::renewPastedNoteIds(int from, int to)
{
    if (!m_textBuffer || from >= to) {
        return;
    }
    // The ids of the notes outside the pasted part; a pasted one of these gets one of its own
    QTextDocument* document = m_textBuffer.get();
    QSet<QString> taken;
    std::vector<NotePlace> pasted;
    for (const NotePlace& place : notesIn(*document)) {
        if (place.position >= from && place.position < to) {
            pasted.push_back(place);
        } else {
            taken.insert(place.note.id);
        }
    }
    QTextCursor cursor(document);
    bool joined = false;
    for (NotePlace& place : pasted) {
        if (!place.note.id.isEmpty() && !taken.contains(place.note.id)) {
            taken.insert(place.note.id);
            continue;
        }
        place.note.id = newFootnoteId(taken);
        taken.insert(place.note.id);
        if (!joined) {
            cursor.joinPreviousEditBlock();  // the paste's undo step
            joined = true;
        }
        cursor.setPosition(place.position);
        cursor.setPosition(place.position + 1, QTextCursor::KeepAnchor);
        QTextCharFormat format = cursor.charFormat();
        setFootnote(format, place.note);
        cursor.setCharFormat(format);
    }
    if (joined) {
        cursor.endEditBlock();
    }
}

QRectF BookEditor::noteRect(const QString& id) const
{
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || !m_renderPipeline) {
        return {};
    }
    const std::optional<QRectF> rect = layout->noteRect(id);
    if (!rect) {
        return {};
    }
    return {m_renderPipeline->documentToWidget(rect->topLeft()),
            m_renderPipeline->documentToWidget(rect->bottomRight())};
}

void BookEditor::setNoteFrameRoom(const QString& id, qreal height) {
    KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr) {
        return;
    }
    const double scale = m_renderPipeline ? m_renderPipeline->context().computed.viewScale : 1.0;
    layout->setNoteRoom(id, height > 0.0 && scale > 0.0 ? height / scale : 0.0);
    if (m_renderPipeline) {
        m_renderPipeline->markAllDirty();
    }
    update();
}

void BookEditor::scrollToNote(const QString& id)
{
    scrollToShow(noteRect(id));
}

void BookEditor::scrollToShow(const QRectF& rect)
{
    if (rect.isEmpty() || !m_viewportManager || height() <= 0) {
        return;
    }

    // Its bottom comes into view, then its top; the cursor's line stays in view when both fit
    const qreal topEdge = NOTE_SCROLL_MARGIN + findReplaceBarHeight();
    const qreal bottomEdge = height() - NOTE_SCROLL_MARGIN;
    qreal delta = std::max<qreal>(0.0, rect.bottom() - bottomEdge);
    delta = std::min(delta, rect.top() - topEdge);
    if (delta > 0.0 && m_renderPipeline) {
        const QRectF caret = m_renderPipeline->cursorRect();
        if (!caret.isEmpty() && rect.bottom() - caret.top() <= bottomEdge - topEdge) {
            delta = std::max<qreal>(0.0, std::min(delta, caret.top() - topEdge));
        }
    }
    if (std::abs(delta) >= 1.0) {
        setScrollOffset(scrollOffset() + (delta / m_viewportManager->viewScale()));
    }
}

bool BookEditor::goToNote(const QString& id)
{
    const std::optional<NotePlace> place = noteOf(id);
    if (!place) {
        return false;
    }
    clearSelection();
    const CursorPosition after = absoluteToCursorPosition(m_textBuffer.get(), place->position + 1);
    m_selectionAnchor = after;
    setCursorPosition(after);
    ensureCursorVisible();
    update();
    return true;
}

bool BookEditor::selectNoteRange(const NoteRange& range)
{
    const std::optional<NotePlace> place = noteOf(range.id);
    if (!place) {
        return false;
    }
    selectRange(calculateCursorPosition(place->position),
                calculateCursorPosition(place->position + 1));
    m_noteSelection = range;
    syncSearchOrigin();

    // The range in view, with the number when both fit
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout != nullptr && m_renderPipeline) {
        if (const std::optional<QRectF> rect = layout->noteRangeRect(range)) {
            scrollToShow(QRectF(m_renderPipeline->documentToWidget(rect->topLeft()),
                                m_renderPipeline->documentToWidget(rect->bottomRight())));
        }
    }
    update();
    return true;
}

bool BookEditor::isNoteNumberSelected(const QString& id) const
{
    if (!m_textBuffer || !hasSelection()) {
        return false;
    }
    const SelectionRange range = m_selection.normalized();
    if (range.start.paragraph != range.end.paragraph ||
        range.end.offset != range.start.offset + 1) {
        return false;
    }
    const std::optional<Footnote> note =
        noteAtPosition(*m_textBuffer, calculateAbsolutePosition(range.start));
    return note && note->id == id;
}

bool BookEditor::replaceInNote(const NoteRange& range, const QString& text)
{
    if (refusesChange() || !m_textBuffer) {
        return false;
    }
    const std::optional<NotePlace> place = findNote(*m_textBuffer, range.id);
    if (!place || range.start < 0 || range.length < 0 ||
        range.start + range.length > noteText(place->note.content).size()) {
        return false;
    }
    if (m_noteSelection && m_noteSelection->id == range.id) {
        m_noteSelection.reset();  // its text changes
    }
    return setNoteContent(range.id, replacedNoteContent(place->note.content,
                                                        {{range.start, range.length}}, text));
}

void BookEditor::updateNoteMarks()
{
    m_noteMarks.clear();
    const KalahariTextDocumentLayout* layout = layoutOf(m_textBuffer.get());
    if (layout == nullptr || layout->footnoteNumbers().notes().empty()) {
        return;
    }

    // The misspelled words and grammar issues of their texts, gathered when they change
    updateNoteIssueMarks();
    m_noteMarks = m_noteIssueMarks;

    // The matches of the search in their texts
    if (m_searchEngine && m_searchEngine->isActive()) {
        const std::vector<SearchMatch>& matches = m_searchEngine->matches();
        const int current = m_searchEngine->currentMatchIndex();
        for (size_t i = 0; i < matches.size(); ++i) {
            const SearchMatch& match = matches[i];
            if (match.inNote()) {
                m_noteMarks[match.noteId].push_back({.start = match.noteOffset,
                                                     .length = static_cast<int>(match.length),
                                                     .kind = std::cmp_equal(i, current)
                                                                 ? HighlightKind::CurrentSearchMatch
                                                                 : HighlightKind::SearchMatch});
            }
        }
    }
}

QFont BookEditor::noteFrameFont() const
{
    QFont font = m_textBuffer ? m_textBuffer->defaultFont() : m_appearance.typography.textFont;
    const double scale = m_renderPipeline ? m_renderPipeline->context().computed.viewScale : 1.0;
    if (font.pixelSize() > 0) {
        font.setPixelSize(std::max(1, static_cast<int>(std::lround(font.pixelSize() * scale))));
    } else if (font.pointSizeF() > 0.0) {
        font.setPointSizeF(font.pointSizeF() * scale);
    }
    return font;
}

}  // namespace kalahari::editor
