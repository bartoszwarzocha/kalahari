// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_archives.cpp
/// @brief DocumentCoordinator: the book exported to a project archive, and a book imported from one

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/archive_problem.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QFileInfo>
#include <QMainWindow>
#include <QString>

namespace kalahari::gui {

namespace {

/// Imports @p archive into @p folder: its book opens in place of the book of @p book when
/// @p open, else it is only unpacked; opened or not, the book is on the Dashboard and in Recent
/// Books
/// @return The book's .klh file; empty when it could not be imported (@p problem says why)
QString importArchive(core::ProjectManager& book, const QString& archive, const QString& folder,
                      bool open, const dialogs::ArchiveDialog::Progress& progress,
                      core::ArchiveProblem* problem) {
    auto& logger = core::Logger::getInstance();
    QString manifest;
    if (open) {
        // ProjectManager closes the open book, and onProjectOpened() shows this one
        if (book.importArchive(archive, folder, progress, problem)) {
            manifest = book.getManifestPath();
        }
    } else {
        manifest = core::ProjectManager::unpackArchive(archive, folder, progress, problem);
    }
    if (manifest.isEmpty()) {
        logger.error("Failed to import project archive");
        return manifest;
    }
    core::RecentBooksManager::getInstance().addRecentFile(manifest);
    logger.info("Project imported from: {}", archive.toStdString());
    return manifest;
}

}  // namespace

void DocumentCoordinator::onExportArchive() {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        dialogs::MessageDialog::information(m_mainWindow, tr("No Book Open"),
                                            tr("Please open a book first before exporting."));
        return;
    }

    // One window: the archive, the files that are not ready, the progress and the result
    dialogs::ExportArchiveDialog::Book book = dialogs::ExportArchiveDialog::openBook(m_book);
    book.unsavedChanges = bookHasUnsavedChanges();
    dialogs::ExportArchiveDialog dialog(
        book, ProgramFolders::startFolder(ProgramFolders::Operation::ExportArchive),
        [this, &pm, &logger](const QString& path, bool withBackups, bool withVersions,
                             const dialogs::ArchiveDialog::Progress& progress,
                             core::ArchiveProblem* problem) {
            ProgramFolders::remember(ProgramFolders::Operation::ExportArchive,
                                     QFileInfo(path).absolutePath());
            // The archive has the book as the writer sees it
            if (bookHasUnsavedChanges() && !saveBook()) {
                problem->kind = core::ArchiveProblem::Kind::ChangesNotSaved;
                return false;
            }
            if (!pm.exportArchive(path, progress, problem, withBackups, withVersions)) {
                logger.error("Failed to export project archive");
                return false;
            }
            logger.info("Project exported to: {}", path.toStdString());
            return true;
        },
        m_mainWindow);
    dialog.exec();
}

void DocumentCoordinator::onImportArchive() {
    auto& pm = m_book;

    // One window: the archive and its book, the folder, the progress and the result. The book
    // of the archive is not the open one: the window names its type and kinds after its copies
    // of the packages in the archive, and after the installed packages.
    // A book opened in a new window is imported without opening in this one first
    bool openInNewWindow = false;
    QString imported;
    dialogs::ImportArchiveDialog dialog(
        core::ProjectManager::installedBookTypes(),
        ProgramFolders::startFolder(ProgramFolders::Operation::ImportDestination),
        [&pm, &imported](const QString& archive, const QString& folder, bool open,
                         const dialogs::ArchiveDialog::Progress& progress,
                         core::ArchiveProblem* problem) {
            ProgramFolders::remember(ProgramFolders::Operation::ImportDestination, folder);
            const QString manifest = importArchive(pm, archive, folder, open, progress, problem);
            if (manifest.isEmpty()) {
                return false;
            }
            imported = manifest;
            return true;
        },
        m_mainWindow);
    dialog.setOpeningQuestion([this, &dialog, &openInNewWindow](const QString& title) {
        // With other windows: in a new one, or in place of the open book, as the settings or
        // the writer say; in place of it as the settings say, the question below
        if (!m_book.isProjectOpen()) {
            return dialogs::ImportArchiveDialog::Opening::Open;
        }
        const QString saveQuestion =
            tr("Do you want to save changes to '%1' before importing the archive?");
        switch (placeForBook(title, &dialog)) {
            case Place::NewWindow:
                openInNewWindow = true;
                return dialogs::ImportArchiveDialog::Opening::DontOpen;
            case Place::ThisWindowAsked:
                return saveBookBeforeClosing(&dialog, saveQuestion)
                           ? dialogs::ImportArchiveDialog::Opening::Open
                           : dialogs::ImportArchiveDialog::Opening::Cancel;
            case Place::Cancel:
                return dialogs::ImportArchiveDialog::Opening::Cancel;
            case Place::ThisWindow:
                break;
        }
        const OpenBookChoice choice = askAboutOpenBook(
            &dialog,
            //: %1: the title of the book in the archive. In Polish: Książka „%1” z archiwum może
            //: zastąpić otwartą albo zostać zaimportowana bez otwierania.
            tr("The book \"%1\" from the archive can take the place of the open one or be "
               "imported without opening.")
                .arg(title),
            //: In Polish: Książkę zaimportowaną bez otwierania znajdziesz na Pulpicie programu
            //: i w menu Plik > Ostatnie książki. „Anuluj” wraca do okna „Importuj archiwum
            //: projektu” z wpisanymi danymi.
            tr("A book imported without opening is on the Dashboard and in File > Recent Books. "
               "Cancel returns to the Import Project Archive window with your choices."),
            //: In Polish: Zamknij i otwórz zaimportowaną
            tr("Close and Open Imported"),
            //: In Polish: Importuj bez otwierania
            tr("Import Without Opening"), saveQuestion);
        switch (choice) {
            case OpenBookChoice::Close:
                return dialogs::ImportArchiveDialog::Opening::Open;
            case OpenBookChoice::KeepOpen:
                return dialogs::ImportArchiveDialog::Opening::DontOpen;
            case OpenBookChoice::Cancel:
                break;
        }
        return dialogs::ImportArchiveDialog::Opening::Cancel;
    });
    dialog.exec();
    if (openInNewWindow && !imported.isEmpty() && m_otherWindows.openInNewWindow) {
        m_otherWindows.openInNewWindow(imported);
    }
}

} // namespace kalahari::gui
