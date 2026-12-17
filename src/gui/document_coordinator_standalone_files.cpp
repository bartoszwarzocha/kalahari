// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_standalone_files.cpp
/// @brief DocumentCoordinator: the files outside the book, opened in tabs of their own and listed
///        in the Navigator

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/standalone_file.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QChar>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QVariant>

#include <utility>

namespace kalahari::gui {

using documents::EXPLANATION_MS;
using documents::EditorKind;
using documents::SHORT_MESSAGE_MS;
using documents::editorsOfKind;
using documents::listKeyOf;
using documents::setStandaloneFile;
using documents::standaloneIconId;

void DocumentCoordinator::onOpenStandaloneFile() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Open Standalone File");

    // Show file dialog with supported file types: a .kchapter file holds a text of any kind
    // (a chapter, a story, a poem), so it is a Kalahari document
    const QString filename = QFileDialog::getOpenFileName(
        m_mainWindow,
        tr("Open File"),
        ProgramFolders::windowFolder(ProgramFolders::Operation::OpenFile),
        tr("Kalahari Documents and Text Files (*.kchapter *.txt);;"
           "Kalahari Documents (*.kchapter);;Text Files (*.txt);;All Files (*)")
    );

    if (filename.isEmpty()) {
        logger.info("Open standalone file cancelled by user");
        return;
    }
    ProgramFolders::remember(ProgramFolders::Operation::OpenFile,
                             QFileInfo(filename).absolutePath());

    openStandaloneFile(filename);
}

void DocumentCoordinator::openStandaloneFile(const QString& path) {
    auto& logger = core::Logger::getInstance();
    logger.info("Opening standalone file: {}", path.toStdString());

    // A file open in a tab is shown there, not opened twice
    if (EditorPanel* openEditor = findStandaloneEditor(path)) {
        DocumentWindows::of(*m_centralTabs).showPage(openEditor);
        return;
    }

    // The file of an element of the open book opens as that element, in its tab
    auto& pm = m_book;
    if (const core::ProjectElement* element = pm.elementWithFile(path);
        element != nullptr && m_navigatorCoordinator != nullptr &&
        core::ProjectManager::formOf(*element) == core::ElementForm::Text) {
        const QString elementId = element->id;
        const QString title = element->title;
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"), wordsOf(m_book, *element)}};
        m_navigatorCoordinator->onElementSelected(elementId, title);
        m_navigatorPanel->revealElement(elementId);
        //: %1: the title of the element. In Polish: Ten plik należy do otwartej książki:
        //: to {kind} „%1”.
        m_statusBar->showMessage(
            core::fillWords(tr("This file belongs to the open book: it is the {kind} \"%1\"."),
                            nouns)
                .arg(title),
            EXPLANATION_MS);
        logger.info("The file is the element {} of the open book", elementId.toStdString());
        return;
    }

    // Check if file exists
    const QFileInfo fileInfo(path);
    if (!fileInfo.exists()) {
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("File Not Found"),
            tr("The file '%1' does not exist.").arg(QDir::toNativeSeparators(path)));
        logger.error("Standalone file not found: {}", path.toStdString());
        return;
    }

    // Read the file in its own format
    const core::StandaloneFile::Type type = core::StandaloneFile::typeOf(path);
    if (type == core::StandaloneFile::Type::Unsupported) {
        dialogs::MessageDialog::information(
            m_mainWindow, tr("Unsupported File"),
            tr("Kalahari cannot open '%1'.\n\nIt opens Kalahari documents (*.kchapter) and text "
               "files (*.txt).")
                .arg(fileInfo.fileName()));
        logger.warn("Unsupported standalone file: {}", path.toStdString());
        return;
    }
    QString content;
    QString error;
    const auto file = core::StandaloneFile::open(path, content, &error);
    if (!file) {
        dialogs::MessageDialog::error(
            m_mainWindow, tr("Open Error"),
            tr("Failed to open file: %1\n\n%2").arg(
                QDir::toNativeSeparators(path),
                type == core::StandaloneFile::Type::Chapter
                    ? tr("It is not a Kalahari document, or it cannot be read.")
                    : error));
        logger.error("Failed to open standalone file: {}", path.toStdString());
        return;
    }

    // A new tab with the icon of the type of the file
    const QString tabTitle = fileInfo.fileName();
    EditorPanel* newEditor = addFileTab(*file, path, standaloneIconId(path), tabTitle);

    // Set content; its images name their files in the file's folder
    newEditor->setImagesFolder(fileInfo.absolutePath());
    const bool complete = newEditor->setContent(content);

    // Add to standalone files list
    if (!m_standaloneFilePaths.contains(path)) {
        m_standaloneFilePaths.append(path);
    }

    // Add to Navigator "Other Files" section
    m_navigatorPanel->addStandaloneFile(path);

    // Show info bar for standalone files with context-aware message
    updateStandaloneInfoBar();

    // Connected AFTER setContent() above so merely opening a file does not mark it
    // dirty (same rationale as the project-chapter path in NavigatorCoordinator).
    trackStandaloneChanges(newEditor);

    logger.info("Standalone file opened: {}", path.toStdString());
    m_statusBar->showMessage(tr("Opened: %1").arg(tabTitle), SHORT_MESSAGE_MS);

    if (!complete) {
        EditorPanel::warnDamagedChapter(m_mainWindow, tabTitle);
    }
}

EditorPanel* DocumentCoordinator::addFileTab(const core::StandaloneFile& file,
                                             const QString& path, const QString& iconId,
                                             const QString& title) {
    auto* editor = new EditorPanel(m_book, m_commands, m_mainWindow);
    // What the tab shows, before the tab comes: the tab in front decides what Save and Save As
    // do
    setStandaloneFile(editor, file);
    editor->setProperty("standaloneFilePath", path);
    editor->setProperty("isStandaloneFile", true);
    // Whether the tab shows changes, seeded clean; trackStandaloneChanges() keeps it as the
    // editor says (the questions ask the editor itself)
    editor->setProperty("dirty", false);
    const int tabIndex =
        m_centralTabs->addTab(editor, core::ArtProvider::getInstance().getIcon(iconId), title);
    editor->setProperty("tabIconId", iconId);
    m_centralTabs->setCurrentIndex(tabIndex);
    return editor;
}

EditorPanel* DocumentCoordinator::findStandaloneEditor(const QString& path) const {
    if (path.isEmpty()) {
        return nullptr;
    }
    const QFileInfo fileInfo(path);
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor == nullptr || !editor->property("isStandaloneFile").toBool()) {
            continue;
        }
        // A new file that has no file yet by its key in the Navigator
        const QString filePath = editor->property("standaloneFilePath").toString();
        if (filePath.isEmpty() ? editor->property("newFileKey").toString() == path
                               : QFileInfo(filePath) == fileInfo) {
            return editor;
        }
    }
    return nullptr;
}

void DocumentCoordinator::trackStandaloneChanges(EditorPanel* editor) {
    // The tab and the file in the Navigator show a "*" while the text differs from the saved
    // text: a letter typed and deleted again, or an edit undone, leaves none
    connect(editor, &EditorPanel::modifiedChanged, this, [this, editor](bool modified) {
        editor->setProperty("dirty", modified);
        m_navigatorPanel->setFileModified(listKeyOf(editor), modified);
        // The tab is in the book window or in a window of its own
        const QString name = DocumentWindows::tabName(editor);
        if (!modified) {
            DocumentWindows::setTabText(editor, name);
        } else if (DocumentWindows::tabsOf(editor) != nullptr) {
            DocumentWindows::setTabText(editor, QLatin1Char('*') + name);
        }
    });
}

void DocumentCoordinator::relistStandaloneFiles() {
    for (const QString& path : std::as_const(m_standaloneFilePaths)) {
        m_navigatorPanel->addStandaloneFile(path);
    }
    for (const EditorPanel* editor :
         editorsOfKind(m_book, *m_centralTabs, EditorKind::StandaloneFile)) {
        if (editor->property("standaloneFilePath").toString().isEmpty()) {
            m_navigatorPanel->addNewFile(editor->property("newFileKey").toString(),
                                         editor->property("newFileName").toString());
        }
    }
}

void DocumentCoordinator::removeStandaloneFile(const QString& path) {
    // Only the list entry goes: a tab with the file stays open
    m_navigatorPanel->removeStandaloneFile(path);
    m_standaloneFilePaths.removeAll(path);
}

} // namespace kalahari::gui
