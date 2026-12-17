// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_archives.cpp
/// @brief File > Export Project Archive and File > Import Project Archive in a book window:
/// the archive of the open book, and the book of an archive with the question about the open
/// book

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/project_manager.h>
#include <kalahari/core/recent_books_manager.h>
#include <kalahari/gui/dialogs/archive_dialogs.h>
#include <kalahari/gui/dialogs/message_dialog.h>
#include <kalahari/gui/document_coordinator.h>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPushButton>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>
#include <string>

namespace core = kalahari::core;
namespace gui = kalahari::gui;
namespace test = kalahari::test;
using gui::dialogs::ArchiveDialog;
using gui::dialogs::ExportArchiveDialog;
using gui::dialogs::ImportArchiveDialog;
using gui::dialogs::MessageDialog;

namespace {

/// @brief The button of @p question that gives @p answer
QAbstractButton* buttonOf(const MessageDialog& question, MessageDialog::Answer answer) {
    switch (answer) {
        case MessageDialog::Answer::Accept:
            return question.acceptButton();
        case MessageDialog::Answer::Alternative:
            return question.alternativeButton();
        case MessageDialog::Answer::Cancel:
            break;
    }
    return question.cancelButton();
}

/// @brief One step of the window of an archive: at first it gets the archive @p archive (an
/// import) or the folder @p folder (an export) and runs with its button; it closes after its
/// work, or after its question was cancelled (@p cancelled), as it then did nothing
void stepArchiveWindow(ArchiveDialog& window, const QString& archive, const QString& folder,
                       bool cancelled) {
    if (!window.property("started").toBool()) {
        window.setProperty("started", true);
        if (auto* import = qobject_cast<ImportArchiveDialog*>(&window)) {
            import->setArchive(archive);
            import->setFolder(folder);
        } else if (auto* exporting = qobject_cast<ExportArchiveDialog*>(&window)) {
            exporting->setFolder(folder);
        }
        QMetaObject::invokeMethod(&window, "accept", Qt::QueuedConnection);
    } else if (window.isDone() || cancelled) {
        window.setProperty("handled", true);
        QMetaObject::invokeMethod(&window, window.isDone() ? "accept" : "reject",
                                  Qt::QueuedConnection);
    }
}

/// @brief Run @p command, which shows the window of an archive (stepArchiveWindow()), and
/// answer its questions with @p answer; the texts of the questions go to @p said
void runArchiveWindow(const std::function<void()>& command, const QString& archive,
                      const QString& folder, MessageDialog::Answer answer, QStringList& said) {
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (modal == nullptr || modal->property("handled").toBool()) {
            return;  // a window answered closes in its loop
        }
        if (auto* question = qobject_cast<MessageDialog*>(modal)) {
            question->setProperty("handled", true);
            said << test::textsOf(*question);
            QMetaObject::invokeMethod(buttonOf(*question, answer), "click", Qt::QueuedConnection);
        } else if (auto* window = qobject_cast<ArchiveDialog*>(modal)) {
            const bool cancelled = !said.isEmpty() && answer == MessageDialog::Answer::Cancel;
            stepArchiveWindow(*window, archive, folder, cancelled);
        }
    });
    timer.start();
    command();
}

/// @brief The archive of a new novel "Travels" in @p dir; no book is open after it
QString travelsArchive(const QTemporaryDir& dir) {
    auto& pm = test::book();
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    const QString place = QDir(dir.path()).filePath(QStringLiteral("Original"));
    REQUIRE(QDir().mkpath(place));
    REQUIRE(pm.createProject({.parentDir = place, .title = QStringLiteral("Travels"),
                              .author = QStringLiteral("Anna"), .language = QStringLiteral("en"),
                              .typeId = QStringLiteral("kalahari.novel")}));
    const QString archive = QDir(dir.path()).filePath(QStringLiteral("Travels.klh.zip"));
    REQUIRE(pm.exportArchive(archive));
    REQUIRE(pm.closeProject(false));
    return archive;
}

/// @brief The title of the open book; empty without one
QString openTitle() {
    const auto& pm = test::book();
    return pm.isProjectOpen() && pm.book() != nullptr ? pm.book()->title : QString();
}

}  // namespace

TEST_CASE("Book archives: Export Project Archive saves the open book first, and says when no "
          "book is open",
          "[gui][archive][documents]") {
    const test::RecentBooks recent;
    QStringList said;

    SECTION("Without a book there is nothing to export") {
        test::Window window;
        CHECK(test::accepting([&]() { window.documents.onExportArchive(); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("Please open a book first before exporting.")));
    }

    SECTION("The archive of the book, with the changes of its chapter saved before") {
        const test::OpenNovel novel(QStringLiteral("Desert"));
        test::Window window;
        window.writeChapter(novel.chapterId, QStringLiteral("Sand everywhere."));
        const QString folder = QDir(novel.dir.path()).filePath(QStringLiteral("Archives"));
        runArchiveWindow([&]() { window.documents.onExportArchive(); }, QString(), folder,
                         MessageDialog::Answer::Accept, said);
        CHECK(QFileInfo::exists(QDir(folder).filePath(QStringLiteral("Desert.klh.zip"))));
        CHECK(window.documents.unsavedDocumentNames().isEmpty());
        CHECK(QString::fromUtf8(novel.chapterFile()).contains(QStringLiteral("Sand everywhere.")));
    }
}

TEST_CASE("Book archives: Import Project Archive opens the book, or asks about the open book",
          "[gui][archive][documents]") {
    const test::RecentBooks recent;
    const QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString archive = travelsArchive(dir);
    const QString place = QDir(dir.path()).filePath(QStringLiteral("Imported"));
    REQUIRE(QDir().mkpath(place));
    const QString imported =
        QDir(place).filePath(QStringLiteral("Travels/Travels.klh"));
    QStringList said;

    SECTION("Without a book open the imported book opens, and is in Recent Books") {
        test::Window window;
        runArchiveWindow([&]() { window.documents.onImportArchive(); }, archive, place,
                         MessageDialog::Answer::Accept, said);
        CHECK(said.isEmpty());
        CHECK(openTitle() == QStringLiteral("Travels"));
        CHECK(core::RecentBooksManager::getInstance().getRecentFiles().contains(imported));
        REQUIRE(test::book().closeProject(false));
    }

    SECTION("With a book open") {
        const test::OpenNovel novel(QStringLiteral("Desert"));
        test::Window window;

        SECTION("Close and Open Imported puts the imported book in its place") {
            runArchiveWindow([&]() { window.documents.onImportArchive(); }, archive, place,
                             MessageDialog::Answer::Accept, said);
            REQUIRE(said.size() == 1);
            CHECK(said.first().contains(QStringLiteral(
                "The book \"Travels\" from the archive can take the place of the open one")));
            CHECK(openTitle() == QStringLiteral("Travels"));
        }

        SECTION("Import Without Opening keeps the open book; the imported one is in Recent "
                "Books") {
            runArchiveWindow([&]() { window.documents.onImportArchive(); }, archive, place,
                             MessageDialog::Answer::Alternative, said);
            CHECK(said.size() == 1);
            CHECK(openTitle() == QStringLiteral("Desert"));
            CHECK(QFileInfo::exists(imported));
            CHECK(core::RecentBooksManager::getInstance().getRecentFiles().contains(imported));
        }

        SECTION("Cancel imports nothing") {
            runArchiveWindow([&]() { window.documents.onImportArchive(); }, archive, place,
                             MessageDialog::Answer::Cancel, said);
            CHECK(said.size() == 1);
            CHECK(openTitle() == QStringLiteral("Desert"));
            CHECK_FALSE(QFileInfo::exists(imported));
        }

        SECTION("As the settings say, the imported book opens in a new window") {
            const test::ChangedSetting<std::string> where(
                gui::DocumentCoordinator::OTHER_BOOK_KEY, "new");
            QStringList newWindows;
            window.documents.setOtherWindows(
                {.showBook = [](const QString&) { return false; },
                 .openInNewWindow = [&newWindows](const QString& manifest) {
                     newWindows << manifest;
                 }});
            runArchiveWindow([&]() { window.documents.onImportArchive(); }, archive, place,
                             MessageDialog::Answer::Accept, said);
            CHECK(said.isEmpty());
            CHECK(openTitle() == QStringLiteral("Desert"));
            CHECK(newWindows == QStringList{imported});
        }
    }
}
