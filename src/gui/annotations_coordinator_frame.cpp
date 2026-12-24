// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotations_coordinator_frame.cpp
/// @brief The frame an annotation's text is written in: opened over its fragment or its card,
///        in the colors of the paper, and its text kept or dropped

#include "kalahari/gui/annotations_coordinator.h"

#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/panels/annotation_entry.h"
#include "kalahari/gui/panels/annotation_frame.h"
#include "kalahari/gui/panels/annotations_panel.h"
#include "kalahari/gui/panels/editor_panel.h"

#include <QApplication>
#include <QColor>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QWidget>

#include <optional>

namespace kalahari::gui {

namespace {

/// @brief Put the editor's cursor on a place of its document, with nothing selected
void placeCursor(editor::BookEditor& editor, int position) {
    const QTextDocument* document = editor.textDocument();
    if (document == nullptr) {
        return;
    }
    const QTextBlock block = document->findBlock(position);
    editor.clearSelection();
    editor.setCursorPosition(
        {.paragraph = block.blockNumber(), .offset = position - block.position()});
}

}  // namespace

void AnnotationsCoordinator::onMarkClicked(const QString& annotationId) {
    if (sender() == currentEditor()) {
        editAnnotation(elementIdOf(currentEditorPanel()), annotationId, false);
    }
}

void AnnotationsCoordinator::openFrame(const Writing& writing, const QString& text) {
    m_writing = writing;
    auto* frame = new AnnotationFrame(m_commands, writing.editor);
    m_frame = frame;
    frame->setKind(writing.kind);
    frame->setAuthor(writing.author);
    frame->setText(text);
    connect(frame, &AnnotationFrame::saveRequested, this, &AnnotationsCoordinator::saveWriting);
    connect(frame, &AnnotationFrame::cancelRequested, this, &AnnotationsCoordinator::cancelWriting);
    connect(frame, &AnnotationFrame::closeRequested, this, [this]() { finishWriting(); });

    // A closed tab takes the frame with its editor: nothing is left to write
    connect(frame, &QObject::destroyed, this, [this]() {
        m_frame = nullptr;
        m_writing.reset();
    });

    // In the colors of the paper, also when the paper or the theme changes
    connect(writing.editor, &editor::BookEditor::appearanceChanged, frame,
            [this]() { colorFrame(); });
    auto& themes = core::ThemeManager::getInstance();
    connect(&themes, &core::ThemeManager::themeChanged, frame, [this]() { colorFrame(); });
    connect(&themes, &core::ThemeManager::editorColorsChanged, frame, [this]() { colorFrame(); });
    colorFrame();

    // With the cards under the paragraphs, the text of the annotation's card, written in
    // place: the card is as high as the text (a new one's card comes among the cards of its
    // paragraph, with its author); one line until the frame knows its text's height
    if (writing.editor->showsAnnotationCard(writing.kind) && !writing.range.isNull()) {
        writing.editor->setAnnotationCardWriting(
            writing.annotationId, writing.kind, writing.range.selectionStart(),
            writing.range.selectionEnd(), writing.editor->annotationCardLineHeight(),
            writing.author);
    }
    connect(frame, &AnnotationFrame::cardHeightNeeded, writing.editor,
            &editor::BookEditor::setAnnotationCardWritingHeight);

    // At the end of its fragment, or on its place, as the text moves; or over its card
    frame->setPlacement([this]() {
        AnnotationFrame::Placement placement;
        if (m_writing && !m_writing->range.isNull()) {
            const QTextCursor& range = m_writing->range;
            editor::BookEditor* editor = m_writing->editor;
            placement.place = editor->placeRect(range.selectionEnd(), range.hasSelection());
            placement.column = editor->textColumnRect(placement.place.center().y());
            if (editor->showsAnnotationCard(m_writing->kind)) {
                placement.card = editor->annotationCardRect(m_writing->annotationId);
                placement.cardText = editor->annotationCardWritingTextRect();
                placement.cardFont = editor->annotationCardTextFont();
                placement.cardLineHeight = editor->annotationCardLineHeight();
            }
        }
        return placement;
    });
    frame->show();
    frame->raise();
    frame->startTyping();

    if (!writing.annotationId.isEmpty()) {
        m_panel->selectAnnotation(annotationKey(writing.elementId, writing.annotationId));
    }
}

void AnnotationsCoordinator::saveWriting() {
    if (!m_writing || m_frame == nullptr || !m_frame->canSave()) {
        return;
    }
    const QString text = m_frame->text();
    const Writing writing = *m_writing;
    const QString annotationId = writing.annotationId.isEmpty() ? addWritten(writing, text)
                                                                : changeWritten(writing, text);
    closeFrame();
    refresh();
    if (!annotationId.isEmpty()) {
        m_panel->selectAnnotation(annotationKey(writing.elementId, annotationId));
    }
}

QString AnnotationsCoordinator::addWritten(const Writing& writing, const QString& text) {
    // On the text it was written for (or its place, when it went meanwhile)
    editor::BookEditor& editor = *writing.editor;
    const QTextCursor& range = writing.range;
    if (range.isNull() || range.document() != editor.textDocument()) {
        return {};
    }
    const QTextCursor selection = editor.selectionCursor();
    const bool selectionStays = range.hasSelection() &&
                                selection.selectionStart() == range.selectionStart() &&
                                selection.selectionEnd() == range.selectionEnd();
    const QString annotationId = editor
                                     .addAnnotation(range.selectionStart(), range.selectionEnd(),
                                                    writing.kind, text, writing.author)
                                     .id;

    // The writer goes on after the fragment: typing does not replace it
    if (selectionStays) {
        placeCursor(editor, range.selectionEnd());
    }

    // Its card shows what was written
    if (!annotationId.isEmpty()) {
        editor.setAnnotationCollapsed(annotationId, false);
    }
    return annotationId;
}

QString AnnotationsCoordinator::changeWritten(const Writing& writing, const QString& text) {
    const std::optional<editor::AnnotationPlace> place =
        placeOf(*writing.editor, writing.annotationId);
    if (!place) {
        return {};
    }
    if (place->annotation.text != text) {
        editor::Annotation changed = place->annotation;
        changed.text = text;
        writing.editor->updateAnnotation(changed);  // one step
    }
    return writing.annotationId;
}

void AnnotationsCoordinator::cancelWriting() {
    closeFrame();
}

void AnnotationsCoordinator::finishWriting(const editor::BookEditor* editor) {
    if (!m_writing || (editor != nullptr && m_writing->editor != editor)) {
        return;
    }
    if (m_frame != nullptr && m_frame->canSave()) {
        saveWriting();
    } else {
        cancelWriting();
    }
}

void AnnotationsCoordinator::closeFrame() {
    AnnotationFrame* frame = m_frame;
    const std::optional<Writing> writing = m_writing;
    m_frame = nullptr;
    m_writing.reset();
    if (frame == nullptr) {
        return;
    }
    frame->disconnect(this);  // its going tells nothing any more
    if (writing && writing->editor != nullptr) {
        frame->disconnect(writing->editor);
        writing->editor->clearAnnotationCardWriting();  // its card shows the annotation again
    }

    // The keys go back where the writing came from, before the frame goes
    const QWidget* focus = QApplication::focusWidget();
    if (writing && focus != nullptr && (focus == frame || frame->isAncestorOf(focus))) {
        const QString key = annotationKey(writing->elementId, writing->annotationId);
        if (writing->fromPanel && m_panel->isVisible()) {
            m_panel->focusList(key);
        } else {
            writing->editor->setFocus(Qt::OtherFocusReason);
        }
    }
    frame->hide();
    frame->deleteLater();
}

void AnnotationsCoordinator::colorFrame() {
    if (m_frame == nullptr || !m_writing) {
        return;
    }

    // The kind's color on this paper: the one its marks have
    const editor::EditorAppearance& appearance = m_writing->editor->appearance();
    const editor::EditorColorMode mode = appearance.colorMode;
    const QColor paper = appearance.colors.background(mode);
    const QColor text = appearance.colors.textColor(mode);
    const editor::EditorColors::AnnotationColors& kinds = appearance.colors.annotations(mode);
    QColor kind;
    switch (m_writing->kind) {
    case editor::AnnotationKind::Comment:
        kind = kinds.comment;
        break;
    case editor::AnnotationKind::Todo:
        kind = kinds.todo;
        break;
    case editor::AnnotationKind::Note:
        kind = kinds.note;
        break;
    }
    if (!kind.isValid()) {
        const auto& themes = core::ThemeManager::getInstance();
        kind = shownColor(themes.editorColor(editor::annotationColorKey(m_writing->kind), text),
                          paper, core::ThemeManager::optimizesEditorColors());
    }
    m_frame->setColors(annotationCardColors(kind, paper, text));
}

}  // namespace kalahari::gui
