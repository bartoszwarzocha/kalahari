// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_add_to_book.cpp
/// @brief DocumentCoordinator: Add to Book - a file outside the book, or a new file, made an
///        element of the open book

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/chapter_document.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"

#include <QHash>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>

#include <optional>

namespace kalahari::gui {

using documents::EXPLANATION_MS;
using documents::EditorKind;
using documents::LONG_MESSAGE_MS;
using documents::editorKind;
using documents::standaloneFileOf;

namespace {

/// Says that the open book has no element that can have a text, over @p parent
void warnNoTextElement(QWidget* parent) {
    dialogs::MessageDialog::warning(
        parent, DocumentCoordinator::tr("Add to Book"),
        DocumentCoordinator::tr("No element of this book can have a text."));
}

/// Says that the file could not be added to the book as an element of @p kind, over @p parent
void warnNotAdded(QWidget* parent, const core::KindWords& kind) {
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), kind}};
    //: In Polish: Nie udało się dodać {kind:genitive}
    dialogs::MessageDialog::warning(
        parent, core::fillWords(DocumentCoordinator::tr("Add {Kind} Failed"), nouns),
        DocumentCoordinator::tr(
            "The file could not be added to the book. The program's log has the details."));
}

}  // namespace

void DocumentCoordinator::onAddToProject() {
    // The info bar shows the file of the current tab. A new file that has no file yet goes
    // into the book at once, asked nothing: the command says where it goes, and Save and
    // Save As keep a file of its own, in the folder the writer chooses.
    const QString path = m_standaloneInfoBar->filePath();
    EditorPanel* editor = getCurrentEditor();
    const auto& pm = m_book;
    if (pm.isProjectOpen() && pm.isReadOnly()) {
        m_statusBar->showMessage(readOnlyReason(), EXPLANATION_MS);
        return;
    }
    if (path.isEmpty() && editor != nullptr
        && editorKind(m_book, editor) == EditorKind::StandaloneFile && pm.isProjectOpen()) {
        addNewFileToProject(editor);
        return;
    }
    addToProject(path);
}

void DocumentCoordinator::addNewFileToProject(EditorPanel* editor) {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Add to Book, a new file");
    auto& pm = m_book;

    // The main text kind of the book, at the place of its kind and with the title of a new
    // element of it, as the Add to Book window proposes them
    const dialogs::AddToBookDialog::Book book =
        dialogs::AddToBookDialog::openBook(m_book, QString());
    if (book.choices.isEmpty()) {
        warnNoTextElement(m_mainWindow);
        return;
    }
    const dialogs::NewElementChoice& choice = book.choices.at(book.current);
    const QString title = pm.defaultTitle(choice.kind);
    const QString elementId =
        pm.addElement(choice.kind, title, choice.place.place, choice.place.groupId,
                      choice.place.index, {.text = editor->getContent()});
    if (elementId.isEmpty()) {
        warnNotAdded(m_mainWindow, wordsOf(choice.kind));
        logger.error("Add to Book: Failed to add a new file");
        return;
    }

    // The element takes the place of the file's tab, with its text
    showAddedElement(elementId, title, wordsOf(choice.kind), editor);
    logger.info("Add to Book: Added a new file as {}", elementId.toStdString());
}

void DocumentCoordinator::addToProject(const QString& filePath) {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Add to Book");

    auto& pm = m_book;

    // A book must be open
    if (!pm.isProjectOpen()) {
        dialogs::MessageDialog::information(
            m_mainWindow, tr("No Book Open"),
            tr("Open or create a book first.\n\n"
               "Use File > New Book... or File > Open Book... to start."));
        logger.info("Add to Book: No book open");
        return;
    }
    // A book open read-only takes no file
    if (pm.isReadOnly()) {
        m_statusBar->showMessage(readOnlyReason(), EXPLANATION_MS);
        logger.info("Add to Book: the book is open read-only");
        return;
    }

    if (filePath.isEmpty()) {
        logger.warn("Add to Book: No file path");
        return;
    }

    // A new file that has no file yet, by its key in the Navigator, goes in at once
    if (EditorPanel* newFile = findStandaloneEditor(filePath);
        newFile != nullptr && standaloneFileOf(newFile).path().isEmpty()) {
        addNewFileToProject(newFile);
        return;
    }

    // The book gets the file with the changes made in its tab
    EditorPanel* fileEditor = findStandaloneEditor(filePath);
    if (fileEditor != nullptr && isEditorDirty(fileEditor) && !saveEditor(fileEditor)) {
        return;
    }

    // A chapter keeps its title, its status and its notes; a text file gets its name as the
    // title
    dialogs::AddToBookDialog::File file{.path = filePath, .title = {}, .status = {}};
    if (core::StandaloneFile::typeOf(filePath) == core::StandaloneFile::Type::Chapter) {
        if (const std::optional<core::ChapterDocument> chapter =
                core::ChapterDocument::load(filePath)) {
            file.title = chapter->title();
            file.status = chapter->status();
        }
    }
    const dialogs::AddToBookDialog::Book book =
        dialogs::AddToBookDialog::openBook(m_book, filePath);
    if (book.choices.isEmpty()) {
        warnNoTextElement(m_mainWindow);
        return;
    }
    dialogs::AddToBookDialog dialog(file, book, core::ProjectManager::installedBookTypes(),
                                    m_mainWindow);
    if (dialog.exec() != QDialog::Accepted) {
        logger.info("Add to Book: User cancelled");
        return;
    }

    // ProjectManager copies or moves the file to the book's folder and saves the book at once
    const core::ElementPlace at = dialog.place();
    const QString title = dialog.title();
    const QString elementId = pm.addFile(filePath, dialog.copy(), dialog.kind(), title, at.place,
                                         at.groupId, at.index);
    if (elementId.isEmpty()) {
        warnNotAdded(m_mainWindow, wordsOf(dialog.kind()));
        logger.error("Add to Book: Failed to add file");
        return;
    }

    // The file leaves "Files Outside the Book", the navigator shows the new element, and the
    // element takes the place of its tab
    m_navigatorPanel->removeStandaloneFile(filePath);
    m_standaloneFilePaths.removeAll(filePath);
    showAddedElement(elementId, title, wordsOf(dialog.kind()), fileEditor);
    logger.info("Add to Book: Added {} as {}", filePath.toStdString(), elementId.toStdString());
}

void DocumentCoordinator::showAddedElement(const QString& elementId, const QString& title,
                                           const core::KindWords& kind, EditorPanel* fileTab) {
    if (m_navigatorCoordinator != nullptr) {
        m_navigatorCoordinator->refreshNavigator();
    }
    m_navigatorPanel->revealElement(elementId);
    if (fileTab != nullptr) {
        DocumentWindows::removePage(fileTab);
        fileTab->deleteLater();
        if (m_navigatorCoordinator != nullptr) {
            m_navigatorCoordinator->onElementSelected(elementId, title);
        }
    }
    updateStandaloneInfoBar();

    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), kind}};
    //: In Polish: Dodano {kind:accusative} do książki: %1
    m_statusBar->showMessage(
        core::fillWords(tr("{Kind} added to the book: %1"), nouns).arg(title), LONG_MESSAGE_MS);
}

} // namespace kalahari::gui
