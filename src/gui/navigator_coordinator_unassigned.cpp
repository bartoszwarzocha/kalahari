// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_unassigned.cpp
/// @brief NavigatorCoordinator: the files of "Unassigned Files" – shown read-only, added to the
///        book, deleted

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/chapter_document.h"
#include "kalahari/core/file_trash.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/delete_dialogs.h"
#include "kalahari/gui/dialogs/file_preview_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <optional>

namespace kalahari::gui {

namespace {

/// Absolute path of @p file, relative to the folder of the open project
QString projectFilePath(const core::ProjectManager& book, const QString& file) {
    return QDir::cleanPath(QDir(book.getProjectPath()).filePath(file));
}

/// The file @p path of "Unassigned Files", read; when it cannot be, the writer is told in a
/// window with @p title
std::optional<core::ChapterDocument> readFile(QWidget* window, const QString& title,
                                              const QString& path) {
    std::optional<core::ChapterDocument> chapter = core::ChapterDocument::load(path);
    if (!chapter) {
        dialogs::MessageDialog::warning(window, title,
                                        NavigatorCoordinator::tr("The file could not be read:\n%1")
                                            .arg(QDir::toNativeSeparators(path)));
    }
    return chapter;
}

/// What the status bar says after the files @p paths were deleted, @p deleted of them; to the
/// system's Trash when @p inTrash
QString deletedMessage(const QStringList& paths, qsizetype deleted, bool inTrash) {
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("bin"), dialogs::trashWords()}};
    if (paths.size() == 1) {
        //: In Polish: Przeniesiono plik do Kosza: %1
        return (inTrash ? core::fillWords(NavigatorCoordinator::tr("File moved to the {bin}: %1"),
                                          nouns)
                        : NavigatorCoordinator::tr("File deleted: %1"))
            .arg(QFileInfo(paths.first()).fileName());
    }
    //: In Polish: Przeniesiono pliki do Kosza: %1
    return (inTrash
                ? core::fillWords(NavigatorCoordinator::tr("Files moved to the {bin}: %1"), nouns)
                : NavigatorCoordinator::tr("Files deleted: %1"))
        .arg(deleted);
}

}  // namespace

void NavigatorCoordinator::onRequestPreviewUnassigned(const QString& file) {
    const auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    if (!pm.isProjectOpen()) {
        return;
    }

    const QString path = projectFilePath(pm, file);
    const std::optional<core::ChapterDocument> chapter = readFile(window, tr("Preview"), path);
    if (!chapter) {
        refreshNavigator();  // The Navigator shows the files there are
        return;
    }
    dialogs::FilePreviewDialog dialog(*chapter, path, pm.getProjectPath(), window);
    dialog.exec();
    switch (dialog.choice()) {
    case dialogs::FilePreviewDialog::Choice::AddToBook:
        onRequestAddUnassigned(file);
        break;
    case dialogs::FilePreviewDialog::Choice::Delete:
        onRequestDeleteUnassigned(file);
        break;
    case dialogs::FilePreviewDialog::Choice::Close:
        break;
    }
}

void NavigatorCoordinator::onRequestAddUnassigned(const QString& file) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());
    if (!pm.isProjectOpen()) {
        return;
    }

    // The element takes the title, the status and the notes of the file
    const QString path = projectFilePath(pm, file);
    const std::optional<core::ChapterDocument> chapter =
        readFile(window, tr("Add to Book"), path);
    if (!chapter) {
        refreshNavigator();
        return;
    }
    const dialogs::AddToBookDialog::Book book = dialogs::AddToBookDialog::openBook(pm, path);
    if (book.choices.isEmpty()) {
        dialogs::MessageDialog::warning(window, tr("Add to Book"),
                                        tr("No element of this book can have a text."));
        return;
    }
    dialogs::AddToBookDialog dialog(
        {.path = path, .title = chapter->title(), .status = chapter->status(), .inBook = true},
        book, core::ProjectManager::installedBookTypes(), window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const core::ElementPlace at = dialog.place();
    const QString title = dialog.title();
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(dialog.kind())}};
    const QString elementId =
        pm.addUnassignedFile(file, dialog.kind(), title, at.place, at.groupId, at.index);
    if (elementId.isEmpty()) {
        logger.error("NavigatorCoordinator: Failed to add '{}' to the book", file.toStdString());
        //: In Polish: Nie udało się dodać {kind:genitive}
        dialogs::MessageDialog::warning(window, core::fillWords(tr("Add {Kind} Failed"), nouns),
                                        tr("The file could not be added to the book. The "
                                           "program's log has the details."));
        refreshNavigator();
        return;
    }
    logger.info("NavigatorCoordinator: Added '{}' to the book as '{}' (id={})",
                file.toStdString(), title.toStdString(), elementId.toStdString());

    // The new element is shown, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    //: In Polish: Dodano {kind:accusative} do książki: %1
    m_statusBar->showMessage(
        core::fillWords(tr("{Kind} added to the book: %1"), nouns).arg(title), STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onRequestDeleteUnassigned(const QString& file) {
    const auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        return;
    }
    QList<core::UnassignedFile> files = pm.unassignedFiles();
    files.removeIf([&file](const core::UnassignedFile& each) { return each.file != file; });
    deleteUnassigned(files);
}

void NavigatorCoordinator::onRequestDeleteAllUnassigned() {
    if (const auto& pm = m_book; pm.isProjectOpen()) {
        deleteUnassigned(pm.unassignedFiles());
    }
}

void NavigatorCoordinator::deleteUnassigned(const QList<core::UnassignedFile>& files) {
    // Files that are gone already: the Navigator shows the files there are
    if (files.isEmpty()) {
        refreshNavigator();
        return;
    }

    const auto& pm = m_book;
    QStringList paths;
    for (const core::UnassignedFile& file : files) {
        paths << projectFilePath(pm, file.file);
    }
    const bool trash = std::ranges::all_of(
        paths, [](const QString& path) { return core::canMoveToTrash(path); });
    dialogs::DeleteFilesDialog dialog(files, pm.getProjectPath(), trash,
                                      qobject_cast<QWidget*>(parent()));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    bool forGood = false;
    const QStringList kept = deleteFiles(paths, trash, &forGood);
    refreshNavigator();

    // What happened to them, as the window said it would
    if (const qsizetype deleted = paths.size() - kept.size(); deleted > 0) {
        m_statusBar->showMessage(deletedMessage(paths, deleted, trash && !forGood),
                                 STATUS_MESSAGE_MS);
    }
}

} // namespace kalahari::gui
