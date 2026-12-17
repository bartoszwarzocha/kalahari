// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_books.cpp
/// @brief DocumentCoordinator: opening a book, here or in another window, and closing it, with the
///        questions about the open book

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/open_book_dialog.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>

#include <ranges>
#include <string>

namespace kalahari::gui {

using documents::SHORT_MESSAGE_MS;

QString DocumentCoordinator::openBookTitle() const {
    const QString title = m_book.book() != nullptr ? m_book.book()->title : QString();
    return title.isEmpty() ? QFileInfo(m_book.getProjectPath()).fileName() : title;
}

bool DocumentCoordinator::agreeToCloseBook(const QString& saveQuestion,
                                           const QString& closeQuestion) {
    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        return true;
    }
    const QString bookName = openBookTitle();

    // The check keeps an annotation being written first. Files open outside the book stay
    // open with their changes, so only the changes of the book are asked about.
    if (m_hasUnsavedChanges() && bookHasUnsavedChanges()) {
        // Dirty: offer to save before switching
        const auto reply = dialogs::MessageDialog::ask(m_mainWindow, tr("Unsaved Changes"),
                                                       saveQuestion.arg(bookName), tr("&Save"),
                                                       tr("Do&n't Save"));
        if (reply == dialogs::MessageDialog::Answer::Cancel) {
            return false;
        }
        if (reply == dialogs::MessageDialog::Answer::Accept) {
            onSaveBook();
            return !bookHasUnsavedChanges();  // a failed save stops the command
        }
        return true;  // Don't Save: the changes go with the book
    }

    // Clean: plain confirmation to avoid an accidental project switch, unless the writer has
    // just chosen it. ProjectManager closes the book, and its projectAboutToClose() prepares
    // the services for that.
    if (closeQuestion.isEmpty()) {
        return true;
    }
    return dialogs::MessageDialog::confirm(m_mainWindow, tr("Close Book?"),
                                           closeQuestion.arg(bookName), tr("&Close Book"));
}

DocumentCoordinator::OpenBookChoice DocumentCoordinator::askAboutOpenBook(
    QWidget* parent, const QString& description, const QString& note, const QString& closeText,
    const QString& keepText, const QString& saveQuestion) {
    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        return OpenBookChoice::Close;
    }
    const QString bookName = openBookTitle();

    //: The heading of the question; %1: the title of the open book. In Polish: Zamknąć „%1”?
    const QString heading = tr("Close \"%1\"?").arg(bookName);
    dialogs::MessageDialog question(dialogs::MessageDialog::Kind::Question, heading, note, parent);
    question.setHeading(heading, description);
    question.setWindowTitle(tr("Close Book?"));
    question.setQuestionButtons(closeText);
    question.setAlternativeText(keepText);
    question.exec();
    switch (question.answer()) {
        case dialogs::MessageDialog::Answer::Accept:
            break;
        case dialogs::MessageDialog::Answer::Alternative:
            return OpenBookChoice::KeepOpen;
        case dialogs::MessageDialog::Answer::Cancel:
            return OpenBookChoice::Cancel;
    }

    return saveBookBeforeClosing(parent, saveQuestion) ? OpenBookChoice::Close
                                                       : OpenBookChoice::Cancel;
}

bool DocumentCoordinator::saveBookBeforeClosing(QWidget* parent, const QString& saveQuestion) {
    // The open book closes: its changes are saved first, or not, as the writer says. The
    // standalone files stay open without the book, with their changes.
    if (!m_book.isProjectOpen() || !bookHasUnsavedChanges()) {
        return true;
    }
    const auto reply = dialogs::MessageDialog::ask(parent, tr("Unsaved Changes"),
                                                   saveQuestion.arg(openBookTitle()),
                                                   tr("&Save"), tr("Do&n't Save"));
    if (reply == dialogs::MessageDialog::Answer::Cancel) {
        return false;
    }
    if (reply == dialogs::MessageDialog::Answer::Accept && !saveBook()) {
        dialogs::MessageDialog::warning(
            parent, tr("Save Warning"),
            tr("Some changes in the book could not be saved. Check the log for details."));
        return false;  // a failed save stops the command
    }
    return true;
}

DocumentCoordinator::Place DocumentCoordinator::placeForBook(const QString& name,
                                                             QWidget* parent) {
    if (!m_otherWindows.openInNewWindow) {
        return Place::ThisWindow;
    }
    auto& settings = core::SettingsManager::getInstance();
    const auto where = settings.get<std::string>(OTHER_BOOK_KEY, "ask");
    if (where == "new") {
        return Place::NewWindow;
    }
    if (where == "this") {
        return Place::ThisWindow;
    }
    dialogs::OpenBookDialog question(openBookTitle(), name,
                                     parent != nullptr ? parent : m_mainWindow);
    question.exec();
    const dialogs::OpenBookDialog::Choice choice = question.choice();
    if (choice == dialogs::OpenBookDialog::Choice::Cancel) {
        return Place::Cancel;
    }
    const bool newWindow = choice == dialogs::OpenBookDialog::Choice::NewWindow;
    // Remembered: the next book goes there without the question
    if (question.remembersChoice()) {
        settings.set<std::string>(OTHER_BOOK_KEY, newWindow ? "new" : "this");
    }
    return newWindow ? Place::NewWindow : Place::ThisWindowAsked;
}

void DocumentCoordinator::openBook(const QString& manifest) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    // The book of this window is not opened again. The MANIFEST (.klh) path is compared, not
    // getProjectPath() (the project directory), which would never match the .klh file.
    if (pm.isProjectOpen() && QFileInfo(pm.getManifestPath()) == QFileInfo(manifest)) {
        logger.debug("Project is already open, ignoring: {}", manifest.toStdString());
        return;
    }
    // Nor in another window: that window comes to the front, saying so
    if (m_otherWindows.showBook && m_otherWindows.showBook(manifest)) {
        logger.info("The book is open in another window: {}", manifest.toStdString());
        return;
    }

    if (pm.isProjectOpen() && !opensHere(manifest)) {
        return;
    }

    QStringList problems;
    if (pm.openProject(manifest, &problems)) {
        // ProjectManager emits projectOpened, which triggers onProjectOpened(); the book is
        // remembered as the one opened last
        logger.info("Opened .klh file as project: {}", manifest.toStdString());
        core::RecentBooksManager::getInstance().addRecentFile(manifest);
        return;
    }

    // The book cannot be opened: the message says why. It stays in the recent books, as it
    // may be readable later.
    logger.error("Failed to open .klh file as project: {}", manifest.toStdString());
    showOpenError(manifest, problems, pm.lastOpenFailure());
}

bool DocumentCoordinator::opensHere(const QString& manifest) {
    auto& logger = core::Logger::getInstance();
    // A book that cannot be opened is reported before anything is done for it: before the
    // open book is closed, or a window is made
    if (reportOpenFailure(manifest)) {
        return false;
    }
    const Place place = placeForBook(QFileInfo(manifest).completeBaseName());
    if (place == Place::Cancel) {
        logger.debug("User cancelled opening new project");
        return false;
    }
    if (place == Place::NewWindow) {
        logger.info("Opening the book in a new window: {}", manifest.toStdString());
        m_otherWindows.openInNewWindow(manifest);
        return false;
    }
    // In place of the open book: its unsaved changes are handled before it closes, and the
    // writer who has not just chosen it is asked whether to close it
    if (!agreeToCloseBook(
            tr("Do you want to save changes to '%1' before opening the selected book?"),
            place == Place::ThisWindowAsked
                ? QString()
                : tr("Do you want to close '%1' and open the selected book?"))) {
        logger.debug("User cancelled opening new project");
        return false;
    }
    return true;
}

bool DocumentCoordinator::reportOpenFailure(const QString& path) {
    QStringList problems;
    const core::OpenFailure failure = core::ProjectManager::openFailure(path, &problems);
    if (failure == core::OpenFailure::None) {
        return false;
    }
    showOpenError(path, problems, failure);
    return true;
}

void DocumentCoordinator::openFirstText() {
    const core::ProjectBook* book = m_book.book();
    if (book == nullptr || m_navigatorCoordinator == nullptr) {
        return;
    }

    // The first text of the body, also inside a part: the elements in their order, each
    // before those inside it
    QList<const core::ProjectElement*> elements;
    for (const core::ProjectElement& element : std::views::reverse(book->mainElements)) {
        elements.append(&element);
    }
    while (!elements.isEmpty()) {
        const core::ProjectElement* element = elements.takeLast();
        if (core::ProjectManager::formOf(*element) == core::ElementForm::Text) {
            m_navigatorCoordinator->onElementSelected(element->id, element->title);
            return;
        }
        for (const core::ProjectElement& inside : std::views::reverse(element->elements)) {
            elements.append(&inside);
        }
    }
}

void DocumentCoordinator::onOpenDocument() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Open Document");

    // Use ProjectManager for opening projects
    const QString filename = QFileDialog::getOpenFileName(
        m_mainWindow,
        tr("Open Book"),
        ProgramFolders::windowFolder(ProgramFolders::Operation::OpenBook),
        tr("Kalahari Books (*.klh)")
    );

    if (filename.isEmpty()) {
        logger.info("Open cancelled by user");
        return;
    }
    // The next window starts in the folder that holds the folder of this book, with the
    // folders of the other books
    ProgramFolders::remember(ProgramFolders::Operation::OpenBook,
                             QFileInfo(QFileInfo(filename).absolutePath()).absolutePath());

    // Here, in place of the open book, or in another window
    openBook(filename);
}

void DocumentCoordinator::onOpenRecentFile(const QString& filePath) {
    auto& logger = core::Logger::getInstance();
    logger.info("Opening recent file: {}", filePath.toStdString());

    // Check if file still exists
    if (!QFileInfo::exists(filePath)) {
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("File Not Found"),
            tr("The file '%1' no longer exists.").arg(QDir::toNativeSeparators(filePath)));

        // Remove from recent files
        core::RecentBooksManager::getInstance().removeRecentFile(filePath);
        return;
    }

    // Another file opens outside a book, in a tab of its own, with nothing else changed
    if (!filePath.endsWith(".klh", Qt::CaseInsensitive)) {
        openStandaloneFile(filePath);
        return;
    }

    // A book: the files open outside a book stay open with their changes. It opens here, in
    // place of the open book, or in another window.
    openBook(filePath);
}

void DocumentCoordinator::onCloseDocument() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Close Book");

    auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        //: In Polish: Żadna książka nie jest otwarta
        m_statusBar->showMessage(tr("No book is open"), SHORT_MESSAGE_MS);
        return;
    }

    // Only the book closes: the files open outside it stay open with their changes, so only
    // the changes of the book are asked about; what could not be saved keeps the book open,
    // and was reported
    //: %1: the title of the book. In Polish: Czy zapisać zmiany w „%1” przed zamknięciem
    //: książki?
    if (!agreeToCloseBook(tr("Do you want to save changes to '%1' before closing the book?"),
                          QString())) {
        return;
    }

    // Prepare services for close BEFORE the database is destroyed. The book is not saved
    // again: what was to be saved is saved. onProjectClosed() closes the book's tabs.
    prepareForProjectClose();
    pm.closeProject(false);
    m_updateWindowTitle();
    logger.info("Book closed");
}

} // namespace kalahari::gui
