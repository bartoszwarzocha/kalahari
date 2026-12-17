// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_standalone_files.cpp
/// @brief The files outside the book in a book window: why one does not open, a recent file
/// opened again, and a file added to the book with what it says of itself

#include "kalahari_tests/gui/document_window.h"
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/recent_books_manager.h>
#include <kalahari/gui/dialogs/add_to_book_dialog.h>
#include <kalahari/gui/document_coordinator.h>
#include <kalahari/gui/panels/editor_panel.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>

namespace core = kalahari::core;
namespace gui = kalahari::gui;
namespace test = kalahari::test;

namespace {

/// @brief Write @p bytes to the file @p path
void writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(bytes) == bytes.size());
}

}  // namespace

TEST_CASE("Files outside the book: a missing file, a file of another kind and a damaged "
          "document say why they do not open",
          "[gui][standalone][documents]") {
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QDir folder(files.path());
    test::Window window;
    QStringList said;

    SECTION("A file that is not there") {
        const QString path = folder.filePath(QStringLiteral("gone.txt"));
        CHECK(test::accepting([&]() { window.documents.openStandaloneFile(path); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("File Not Found")));
        CHECK(said.first().contains(QStringLiteral("does not exist")));
    }

    SECTION("A file of a kind the program does not open") {
        const QString path = folder.filePath(QStringLiteral("picture.png"));
        writeFile(path, "not a text");
        CHECK(test::accepting([&]() { window.documents.openStandaloneFile(path); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("Unsupported File")));
        CHECK(said.first().contains(QStringLiteral("Kalahari cannot open 'picture.png'.")));
    }

    SECTION("A Kalahari document that cannot be read") {
        const QString path = folder.filePath(QStringLiteral("broken.kchapter"));
        writeFile(path, "{ not json");
        CHECK(test::accepting([&]() { window.documents.openStandaloneFile(path); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("Open Error")));
        CHECK(said.first().contains(
            QStringLiteral("It is not a Kalahari document, or it cannot be read.")));
    }

    CHECK(window.tabs->count() == 0);
    CHECK(window.documents.standaloneFilePaths().isEmpty());
}

TEST_CASE("Files outside the book: Recent Books opens a file outside a book in a tab, and "
          "forgets one that is gone",
          "[gui][standalone][documents]") {
    const test::RecentBooks recent;
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QDir folder(files.path());
    test::Window window;

    const QString notes = folder.filePath(QStringLiteral("notes.txt"));
    writeFile(notes, "Ideas");
    CHECK(test::accepting([&]() { window.documents.onOpenRecentFile(notes); }) == 0);
    REQUIRE(window.tabs->count() == 1);
    CHECK(window.editor(0)->property("standaloneFilePath").toString() == notes);

    const QString gone = folder.filePath(QStringLiteral("Gone.klh"));
    core::RecentBooksManager::getInstance().addRecentFile(gone);
    QStringList said;
    CHECK(test::accepting([&]() { window.documents.onOpenRecentFile(gone); }, &said) == 1);
    REQUIRE(said.size() == 1);
    CHECK(said.first().contains(QStringLiteral("File Not Found")));
    CHECK_FALSE(core::RecentBooksManager::getInstance().getRecentFiles().contains(gone));

    // The Navigator forgets a file that the writer takes off its list; its tab stays open
    window.documents.removeStandaloneFile(notes);
    CHECK(window.documents.standaloneFilePaths().isEmpty());
    CHECK(window.tabs->count() == 1);
}

TEST_CASE("Files outside the book: Add to Book needs an open book and a file, and a Kalahari "
          "document comes with its title",
          "[gui][standalone][documents]") {
    const test::RecentBooks recent;
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString path = QDir(files.path()).filePath(QStringLiteral("storm.kchapter"));
    core::ChapterDocument chapter;
    chapter.setTitle(QStringLiteral("The Great Storm"));
    chapter.setKml(QStringLiteral("<kml><p>Thunder.</p></kml>"));
    REQUIRE(chapter.save(path));
    QStringList said;

    SECTION("Without a book there is no book to add the file to") {
        test::Window window;
        CHECK(test::accepting([&]() { window.documents.addToProject(path); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("Open or create a book first.")));
    }

    SECTION("With a book open") {
        const test::OpenNovel novel(QStringLiteral("Desert"));
        test::Window window;
        const qsizetype elements = novel.pm.project()->elementsIn(core::BookPlace::Main).size();

        // Without a file nothing is added, and nothing asks
        CHECK(test::accepting([&]() { window.documents.addToProject(QString()); }) == 0);

        // The window proposes the title of the document; Cancel adds nothing
        QString proposed;
        QTimer::singleShot(0, [&proposed]() {
            auto* dialog =
                qobject_cast<gui::dialogs::AddToBookDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            proposed = dialog->title();
            dialog->reject();
        });
        window.documents.addToProject(path);
        CHECK(proposed == QStringLiteral("The Great Storm"));
        CHECK(novel.pm.project()->elementsIn(core::BookPlace::Main).size() == elements);

        // Accepted, the document is an element of the book under its title
        CHECK(test::accepting([&]() { window.documents.addToProject(path); }) == 1);
        const QList<core::ProjectElement>& main =
            novel.pm.project()->elementsIn(core::BookPlace::Main);
        REQUIRE(main.size() == elements + 1);
        CHECK(main.last().title == QStringLiteral("The Great Storm"));
    }
}
