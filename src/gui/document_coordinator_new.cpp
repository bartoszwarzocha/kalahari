// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_new.cpp
/// @brief DocumentCoordinator: a new file, outside the book or as its element, and a new book

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/new_item_dialog.h"
#include "kalahari/gui/dialogs/user_project_dialog.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/program_folders.h"

#include <QFileInfo>
#include <QMainWindow>
#include <QStatusBar>
#include <QString>

#include <memory>

namespace kalahari::gui {

using documents::LONG_MESSAGE_MS;
using documents::SHORT_MESSAGE_MS;

namespace {

/// How long the status bar says where a book created without opening is: the only sign of it
constexpr int CREATED_WITHOUT_OPENING_MS = 8000;

}  // namespace

void DocumentCoordinator::onNewDocument() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: New File");

    //: The tab of a new file outside a book, before it is saved; %1: its number. In Polish:
    //: Bez tytułu %1
    const QString untitled = tr("Untitled %1").arg(m_newFiles + 1);

    // With a book open, the new file is an element of the book, of the kind and at the place
    // the writer chooses in the New File window, or an empty text file, with the book or
    // outside it. A book open read-only takes none: the file is outside it, as without a book
    const auto& projects = m_book;
    if (projects.canChange()) {
        if (m_navigatorCoordinator != nullptr) {
            using Made = NavigatorCoordinator::NewFile::Made;
            const NavigatorCoordinator::NewFile file =
                m_navigatorCoordinator->onRequestNewFile(untitled);
            if (file.made == Made::BookFile || file.made == Made::OutsideFile) {
                ++m_newFiles;
            }
            if (file.made == Made::OutsideFile) {
                openNewFile(file.title);
            }
        }
        return;
    }

    // Without a book, an empty file outside one
    ++m_newFiles;
    openNewFile(untitled);
}

void DocumentCoordinator::openNewFile(const QString& title) {
    EditorPanel* newEditor =
        addFileTab(core::StandaloneFile(), QString(), QStringLiteral("template.chapter"), title);
    newEditor->setContent(QString());

    // The Navigator lists it at once with the files outside the book, by the name of its tab,
    // until its first save gives it a file; it leaves the list with its tab
    const QString key = QStringLiteral("untitled:%1").arg(++m_newFileKeys);
    newEditor->setProperty("newFileKey", key);
    newEditor->setProperty("newFileName", title);
    m_navigatorPanel->addNewFile(key, title);
    NavigatorPanel* navigator = m_navigatorPanel;
    connect(newEditor, &QObject::destroyed, navigator,
            [navigator, key]() { navigator->removeStandaloneFile(key); });

    trackStandaloneChanges(newEditor);
    updateStandaloneInfoBar();

    core::Logger::getInstance().info("New file outside a book: {}", title.toStdString());
    m_statusBar->showMessage(tr("New file created"), SHORT_MESSAGE_MS);
}

void DocumentCoordinator::onNewProject() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: New Project (OpenSpec #00033)");

    // When a book is open, the window that creates the new book asks whether the new book
    // takes its place or is created without opening; Cancel returns to that window
    const dialogs::NewBookQuestion question = [this](QWidget* window, const QString& title) {
        return askAboutNewBook(window, title);
    };

    // The New Book window and, for a user project, the window of its kinds, whose Back
    // returns to the New Book window; both keep what the writer chose in them
    dialogs::NewItemDialog dialog(dialogs::NewItemMode::Project, m_mainWindow);
    dialog.setOpeningQuestion(question);
    std::unique_ptr<dialogs::UserProjectDialog> kindsDialog;
    dialogs::NewItemResult result;
    core::NewProject request;
    bool open = true;
    while (true) {
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        result = dialog.result();
        request = core::NewProject{};
        request.parentDir = result.location;
        request.title = result.title;
        request.author = result.author;
        request.language = result.language;
        request.createSubfolder = result.createSubfolder;
        request.typeId =
            dialogs::TemplateRegistry::getInstance().getTemplate(result.templateId).typeId;
        request.sections = result.sections;
        if (!dialogs::NewItemDialog::isUserProject(result.templateId)) {
            open = result.open;
            break;
        }
        if (!kindsDialog) {
            kindsDialog = std::make_unique<dialogs::UserProjectDialog>(
                core::ProjectManager::installedBookTypes(), m_mainWindow);
            kindsDialog->setOpeningQuestion(question);
        }
        kindsDialog->setBook(result.title, result.language, result.sections);
        const int answer = kindsDialog->exec();
        if (answer == QDialog::Accepted) {
            request.palette = kindsDialog->choice();
            open = kindsDialog->opens();
            break;
        }
        if (answer != dialogs::UserProjectDialog::BACK) {
            return;
        }
    }

    QStringList problems;
    if (open ? createAndOpenBook(request, &problems)
             : createBookWithoutOpening(request, &problems)) {
        return;
    }
    logger.error("Failed to create project: {}", request.title.toStdString());
    showNewBookFailure(request, result.templateId, problems);
}

dialogs::NewBookOpening DocumentCoordinator::askAboutNewBook(QWidget* window,
                                                             const QString& title) {
    // Cancel returns to the window that asks: the New Book window, or the window of the
    // kinds of a user project
    const bool fromKinds = qobject_cast<dialogs::UserProjectDialog*>(window) != nullptr;
    const OpenBookChoice choice = askAboutOpenBook(
        window,
        //: %1: the title of the new book. In Polish: Nowa książka „%1” może zastąpić
        //: otwartą albo powstać bez otwierania.
        tr("The new book \"%1\" can take the place of the open one or be created without "
           "opening.")
            .arg(title),
        fromKinds
            //: In Polish: Książkę utworzoną bez otwierania znajdziesz na Pulpicie
            //: programu i w menu Plik > Ostatnie książki. „Anuluj” wraca do okna „Nowa
            //: książka – projekt użytkownika” z zaznaczonymi rodzajami.
            ? tr("A book created without opening is on the Dashboard and in File > Recent "
                 "Books. Cancel returns to the New Book – User Project window with the "
                 "kinds you checked.")
            //: In Polish: Książkę utworzoną bez otwierania znajdziesz na Pulpicie
            //: programu i w menu Plik > Ostatnie książki. „Anuluj” wraca do okna „Nowa
            //: książka” z wpisanymi danymi.
            : tr("A book created without opening is on the Dashboard and in File > Recent "
                 "Books. Cancel returns to the New Book window with your data."),
        //: In Polish: Zamknij i otwórz nową
        tr("Close and Open New"),
        //: In Polish: Utwórz bez otwierania
        tr("Create Without Opening"),
        tr("Do you want to save changes to '%1' before creating the new book?"));
    switch (choice) {
        case OpenBookChoice::Close:
            return dialogs::NewBookOpening::Open;
        case OpenBookChoice::KeepOpen:
            return dialogs::NewBookOpening::DontOpen;
        case OpenBookChoice::Cancel:
            break;
    }
    return dialogs::NewBookOpening::Cancel;
}

bool DocumentCoordinator::createBookWithoutOpening(const core::NewProject& request,
                                                   QStringList* problems) {
    // The open book stays open; the new one is on the Dashboard and in Recent Books
    const QString manifest = core::ProjectManager::createProjectWithoutOpening(request, problems);
    if (manifest.isEmpty()) {
        return false;
    }
    // The next new book starts in the folder this one was created in
    const QString projectFolder = QFileInfo(manifest).absolutePath();
    ProgramFolders::remember(ProgramFolders::Operation::NewBook,
                             QFileInfo(projectFolder).absolutePath());
    core::RecentBooksManager::getInstance().addRecentFile(manifest);
    core::Logger::getInstance().info("Project created without opening: {} in {}",
                                     request.title.toStdString(), projectFolder.toStdString());
    //: %1: the title of the new book. In Polish: Utworzono książkę „%1” bez otwierania.
    //: Znajdziesz ją na Pulpicie programu i w menu Plik > Ostatnie książki.
    m_statusBar->showMessage(tr("Book \"%1\" created without opening. It is on the "
                                "Dashboard and in File > Recent Books.")
                                 .arg(request.title),
                             CREATED_WITHOUT_OPENING_MS);
    return true;
}

bool DocumentCoordinator::createAndOpenBook(const core::NewProject& request,
                                            QStringList* problems) {
    // ProjectManager closes the open book, creates the new one and opens it, and
    // onProjectOpened() shows it
    if (!m_book.createProject(request, problems)) {
        return false;
    }
    // The next new book starts in the folder this one was created in
    ProgramFolders::remember(ProgramFolders::Operation::NewBook,
                             QFileInfo(m_book.getProjectPath()).absolutePath());

    m_updateWindowTitle();
    core::Logger::getInstance().info("Project created: {} in {}", request.title.toStdString(),
                                     request.parentDir.toStdString());
    m_statusBar->showMessage(tr("Book created: %1").arg(request.title), LONG_MESSAGE_MS);
    emit documentOpened();

    // The writer can start writing at once
    openFirstText();
    return true;
}

void DocumentCoordinator::showNewBookFailure(const core::NewProject& request,
                                             const QString& templateId,
                                             const QStringList& problems) {
    // Why the book cannot be created: a type that is not installed is named, the rest is in
    // the details
    QString text = tr("Could not create the book '%1'.").arg(request.title);
    if (!request.typeId.isEmpty()
        && core::ProjectManager::installedBookTypes().package(request.typeId) == nullptr) {
        //: %1: the title of the new book; %2: its type, e.g. Novel. In Polish: Nie można
        //: utworzyć książki „%1”: typ książki „%2” nie jest zainstalowany.
        text = tr("The book \"%1\" cannot be created: the book type \"%2\" is not "
                  "installed.")
                   .arg(request.title,
                        dialogs::TemplateRegistry::getInstance().getTemplate(templateId).name);
    }
    dialogs::MessageDialog::error(m_mainWindow, tr("New Book"), text, problems.join(u'\n'));
}

} // namespace kalahari::gui
