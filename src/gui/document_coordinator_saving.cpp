// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_saving.cpp
/// @brief DocumentCoordinator: Save, Save As, Save All and saving the book, why they have nothing
///        to save, and the unsaved changes of the tabs

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QHash>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>

#include <vector>

namespace kalahari::gui {

using documents::EXPLANATION_MS;
using documents::EditorKind;
using documents::LONG_MESSAGE_MS;
using documents::SHORT_MESSAGE_MS;
using documents::editorKind;
using documents::editorsOfKind;
using documents::listKeyOf;
using documents::standaloneFileOf;

namespace {

/// Those of @p editors whose texts differ from their saved texts
/// (DocumentCoordinator::isEditorDirty())
QList<EditorPanel*> unsaved(const DocumentCoordinator& coordinator, QList<EditorPanel*> editors) {
    editors.removeIf(
        [&coordinator](const EditorPanel* editor) { return !coordinator.isEditorDirty(editor); });
    return editors;
}

}  // namespace

void DocumentCoordinator::onSaveDocument() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Save Document");

    // A file opened outside the project is saved on its own, also with a project open
    EditorPanel* editor = getCurrentEditor();
    if (editor != nullptr && editorKind(m_book, editor) == EditorKind::StandaloneFile) {
        saveEditor(editor);
        return;
    }

    // Check if we're in project mode - delegate to Save All for project saves
    auto& pm = m_book;
    if (pm.isProjectOpen()) {
        // In project mode, Ctrl+S saves the manifest (including metadata like notes)
        // and any dirty chapter content
        onSaveBook();
        return;
    }

    // Its command is greyed out then, with this reason (whyNotSave())
    logger.debug("No editor tab active - cannot save");
    m_statusBar->showMessage(whyNotSave(), SHORT_MESSAGE_MS);
}

void DocumentCoordinator::onSaveAsDocument() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Save As Document");

    // Its command is greyed out without a file outside the book in front, with the reason
    // (whyNotSaveAs()); a chapter of the book has its file in the book: Save writes it
    const QString reason = whyNotSaveAs();
    if (!reason.isEmpty()) {
        m_statusBar->showMessage(reason, EXPLANATION_MS);
        logger.debug("Save As: {}", reason.toStdString());
        return;
    }
    saveStandaloneFileAs(getCurrentEditor());
}

QString DocumentCoordinator::whyNotSave() const {
    const EditorPanel* editor = getCurrentEditor();
    if ((editor != nullptr && editorKind(m_book, editor) == EditorKind::StandaloneFile)
        || m_book.isProjectOpen()) {
        return {};
    }
    return tr("No document to save");
}

QString DocumentCoordinator::whyNotSaveAs() const {
    // Get current editor (returns nullptr if Dashboard is active)
    const EditorPanel* editor = getCurrentEditor();
    if (editor == nullptr || editorKind(m_book, editor) == EditorKind::Opening) {
        return tr("No document to save");
    }
    if (editorKind(m_book, editor) == EditorKind::StandaloneFile) {
        return {};
    }

    // A chapter of the book has its file in the book: Save writes it with the book
    const QString elementId = editor->property("elementId").toString();
    const core::ProjectElement* element = m_book.findElement(elementId);
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"),
         element != nullptr ? wordsOf(m_book, *element) : mainWords(m_book)}};
    //: %1: the title of the element. In Polish: {Kind} „%1” {kind:s=zapisuje|p=zapisują} się
    //: razem z książką: użyj polecenia „Zapisz”.
    return core::fillWords(tr("{Kind} \"%1\" {kind:s=is|p=are} saved with the book: use Save."),
                           nouns)
        .arg(element != nullptr ? element->title : QString());
}

QString DocumentCoordinator::whyNotSaveAll() const {
    // The book, and the files outside it also in the tabs behind the one in front
    if (m_book.isProjectOpen() ||
        !editorsOfKind(m_book, *m_centralTabs, EditorKind::StandaloneFile).isEmpty()) {
        return {};
    }
    return tr("No document to save");
}

bool DocumentCoordinator::isEditorDirty(const EditorPanel* editor) const {
    if (editor == nullptr) {
        return false;
    }
    switch (editorKind(m_book, editor)) {
    case EditorKind::ProjectChapter:
    case EditorKind::StandaloneFile:
        // Its text differs from the saved text: typed and deleted again, it does not
        return editor->isModified();
    case EditorKind::Opening:
        return false;
    }
    return false;
}

bool DocumentCoordinator::saveEditor(EditorPanel* editor) {
    if (editor == nullptr) {
        return true;
    }
    switch (editorKind(m_book, editor)) {
    case EditorKind::ProjectChapter:
        // Chapters are saved with the project; onSaveBook() clears a chapter's flag only
        // once its content is written
        onSaveBook();
        return !isEditorDirty(editor);
    case EditorKind::StandaloneFile: {
        // A new file has no file yet: the writer chooses where it goes
        const QString path = standaloneFileOf(editor).path();
        return path.isEmpty() ? saveStandaloneFileAs(editor) : writeStandaloneFile(editor, path);
    }
    case EditorKind::Opening:
        return true;  // nothing to save
    }
    return false;
}

void DocumentCoordinator::discardEditorChanges(EditorPanel* editor) {
    if (editor == nullptr) {
        return;
    }
    switch (editorKind(m_book, editor)) {
    case EditorKind::ProjectChapter:
        if (m_navigatorCoordinator != nullptr) {
            m_navigatorCoordinator->discardChapterChanges(editor->property("elementId").toString());
        }
        break;
    case EditorKind::StandaloneFile:
        // The file stays in the Navigator as it is on the disk
        editor->setProperty("dirty", false);
        m_navigatorPanel->setFileModified(listKeyOf(editor), false);
        break;
    case EditorKind::Opening:
        break;
    }
}

bool DocumentCoordinator::saveAllChanges() {
    if (m_book.isProjectOpen()) {
        // Every dirty chapter and the project structure, in one save; it says what it could
        // not write
        onSaveBook();
    }

    // Then every other tab that still has unsaved changes
    for (EditorPanel* editor : unsavedFiles()) {
        if (!saveEditor(editor)) {
            return false;
        }
    }
    return !m_hasUnsavedChanges();
}

QStringList DocumentCoordinator::unsavedDocumentNames() const {
    QStringList names;

    // Chapters and structure are saved together, as the book
    const core::ProjectBook* book = m_book.book();
    if (book != nullptr && bookHasUnsavedChanges()) {
        names << book->title;
    }
    for (const EditorPanel* editor : unsavedFiles()) {
        names << DocumentWindows::tabName(editor);
    }

    names.removeDuplicates();
    return names;
}

void DocumentCoordinator::onSaveAll() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Save All");

    // Its command is greyed out then, with this reason (whyNotSaveAll())
    if (const QString reason = whyNotSaveAll(); !reason.isEmpty()) {
        m_statusBar->showMessage(reason, EXPLANATION_MS);
        return;
    }

    // What has unsaved changes now: the book, and the open files outside it
    const bool bookChanged = bookHasUnsavedChanges();
    const QList<EditorPanel*> files = unsavedFiles();
    if (!bookChanged && files.isEmpty()) {
        m_statusBar->showMessage(tr("Nothing to save: all changes are saved"), LONG_MESSAGE_MS);
        return;
    }

    // Each save reports what it could not write, and that does not stop the others. Saving
    // closes no tab.
    bool saved = true;
    if (bookChanged) {
        onSaveBook();
        saved = !bookHasUnsavedChanges();
    }
    for (EditorPanel* editor : files) {
        if (!saveEditor(editor)) {
            saved = false;
        }
    }
    if (saved) {
        m_statusBar->showMessage(tr("All changes saved"), LONG_MESSAGE_MS);
    }
}

void DocumentCoordinator::onSaveBook() {
    auto& logger = core::Logger::getInstance();
    logger.info("Saving the book");

    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        logger.debug("No project open - nothing to save");
        m_statusBar->showMessage(tr("No project open"), SHORT_MESSAGE_MS);
        return;
    }

    if (!saveBook()) {
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("Save Warning"),
            tr("Some changes in the book could not be saved. Check the log for details."));
    }
}

bool DocumentCoordinator::bookHasUnsavedChanges() const {
    // The texts of its open elements that differ from their saved texts, the texts not open
    // changed and not saved yet (Replace All in Book), and its data
    return m_book.isProjectOpen() &&
           (!unsavedChapters().isEmpty() || m_book.isDirty() ||
            !m_book.getDirtyElements().empty());
}

QList<EditorPanel*> DocumentCoordinator::unsavedChapters() const {
    return unsaved(*this, editorsOfKind(m_book, *m_centralTabs, EditorKind::ProjectChapter));
}

QList<EditorPanel*> DocumentCoordinator::unsavedFiles() const {
    return unsaved(*this, editorsOfKind(m_book, *m_centralTabs, EditorKind::StandaloneFile));
}

bool DocumentCoordinator::saveBook() {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    // First, give ProjectManager the texts of the chapters whose tabs have changes
    const QList<EditorPanel*> changed = unsavedChapters();
    for (const EditorPanel* editor : changed) {
        const QString elemId = editor->property("elementId").toString();
        pm.setChapterContent(elemId, editor->getContent());
        logger.debug("Updated content cache for: {}", elemId.toStdString());
    }

    // Save all dirty elements via ProjectManager, also the texts not open
    const std::vector<QString> unsaved = pm.getDirtyElements();
    const bool success = pm.saveAllDirty();

    // Also save the .klh file to persist the changes of the book's data (title, author...)
    const bool manifestSaved = pm.saveManifest();

    if (success && manifestSaved) {
        // The tabs no longer show changes: their texts are the saved texts now
        for (EditorPanel* editor : changed) {
            m_navigatorCoordinator->setChapterDirty(editor->property("elementId").toString(),
                                                    false);
            editor->setUnmodified();
            DocumentWindows::setTabText(editor, DocumentWindows::tabName(editor));
        }

        // The texts not open are the saved texts too
        for (const QString& elementId : unsaved) {
            m_navigatorCoordinator->setChapterDirty(elementId, false);
        }

        // Clear all modified indicators in NavigatorPanel (OpenSpec #00042 Phase 7.5)
        m_navigatorPanel->clearAllModifiedIndicators();

        pm.setDirty(false);
        logger.info("All chapters and manifest saved successfully");
        m_statusBar->showMessage(tr("Book saved"), SHORT_MESSAGE_MS);
        return true;
    }
    logger.error("Failed to save some chapters");
    m_statusBar->showMessage(tr("Some changes could not be saved"), LONG_MESSAGE_MS);
    return false;
}

} // namespace kalahari::gui
