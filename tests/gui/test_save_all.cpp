// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_save_all.cpp
/// @brief "Save All" saves the book and every open file outside it; closing the book asks only
/// about the changes of the book; a book of a newer version of Kalahari has its own window, and
/// one of an older version is converted when the writer agrees; a plain text file asks before it
/// loses the formatting or the annotations of its text, and its tab loses them too

#include "kalahari_tests/core/other_program.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"
#include <kalahari_tests/own_file_dialogs.h>
#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/book_project.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/standalone_file.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/gui/dialogs/message_dialog.h>
#include <kalahari/gui/panels/editor_panel.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QChar>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>

#include <cmath>

namespace kalahari {

using gui::dialogs::MessageDialog;
using test::accepting;
using test::answering;
using test::OpenNovel;
using test::RecentBooks;
using test::Window;

namespace {

/// Write @p text to a new file @p path
void writeText(const QString& path, const QByteArray& text) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    REQUIRE(file.write(text) == text.size());
}

/// The text of the file @p path
QByteArray readText(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

} // namespace

TEST_CASE("Save All: the book and every open file outside it are saved", "[gui][save]") {
    OpenNovel novel(QStringLiteral("Save Test"));
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString notes = QDir(files.path()).filePath(QStringLiteral("notes.txt"));
    const QString ideas = QDir(files.path()).filePath(QStringLiteral("ideas.txt"));
    writeText(notes, "Notes");
    writeText(ideas, "Ideas");

    Window window;
    window.writeChapter(novel.chapterId, QStringLiteral("The storm came at night."));
    gui::EditorPanel* notesTab = window.writeFile(notes, QStringLiteral("Notes of the night"));
    window.documents.openStandaloneFile(ideas);  // open, and not changed

    CHECK(accepting([&] { window.documents.onSaveAll(); }) == 0);
    CHECK(window.statusBar.currentMessage() == QStringLiteral("All changes saved"));
    CHECK(novel.chapterFile().contains("The storm came at night."));
    CHECK_FALSE(window.navigator.isChapterDirty(novel.chapterId));
    CHECK(readText(notes) == "Notes of the night");
    CHECK_FALSE(notesTab->property("dirty").toBool());
    CHECK(readText(ideas) == "Ideas");
    CHECK(window.documents.unsavedDocumentNames().isEmpty());

    // Nothing left to save: the status bar says so
    window.statusBar.clearMessage();
    window.documents.onSaveAll();
    CHECK(window.statusBar.currentMessage() ==
          QStringLiteral("Nothing to save: all changes are saved"));

    // Without a book, the files outside it are saved too
    novel.pm.closeProject(false);
    test::write(*notesTab, QStringLiteral("Notes of the morning"));
    window.documents.onSaveAll();
    CHECK(readText(notes) == "Notes of the morning");
    CHECK(window.statusBar.currentMessage() == QStringLiteral("All changes saved"));
}

TEST_CASE("Save All: a file that cannot be saved does not stop the others", "[gui][save]") {
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QDir root(files.path());
    REQUIRE(root.mkdir(QStringLiteral("gone")));
    const QString lost = root.filePath(QStringLiteral("gone/lost.txt"));
    const QString kept = root.filePath(QStringLiteral("kept.txt"));
    writeText(lost, "Lost");
    writeText(kept, "Kept");

    Window window;
    gui::EditorPanel* lostTab = window.writeFile(lost, QStringLiteral("Lost text"));
    gui::EditorPanel* keptTab = window.writeFile(kept, QStringLiteral("Kept text"));

    // The folder of the first file is gone: its window says so, and the second file is saved
    REQUIRE(QDir(root.filePath(QStringLiteral("gone"))).removeRecursively());
    QStringList said;
    CHECK(accepting([&] { window.documents.onSaveAll(); }, &said) == 1);
    INFO(said.join(QLatin1Char('\n')).toStdString());
    CHECK(lostTab->property("dirty").toBool());
    CHECK(readText(kept) == "Kept text");
    CHECK_FALSE(keptTab->property("dirty").toBool());
    CHECK(window.statusBar.currentMessage() != QStringLiteral("All changes saved"));
}

TEST_CASE("Opening another book asks only about the changes of the open book",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    const QTemporaryDir otherFolder;
    REQUIRE(otherFolder.isValid());
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    REQUIRE(pm.createProject({.parentDir = otherFolder.path(),
                              .title = QStringLiteral("Other Book"),
                              .author = QStringLiteral("Author"), .language = QStringLiteral("en"),
                              .createSubfolder = false,
                              .typeId = QStringLiteral("kalahari.novel")}));
    const QString otherBook = pm.getManifestPath();
    pm.closeProject(false);

    OpenNovel novel(QStringLiteral("Open Book"));
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString notes = QDir(files.path()).filePath(QStringLiteral("notes.txt"));
    writeText(notes, "Notes");

    // The book has no changes; a file outside it has
    Window window;
    gui::EditorPanel* notesTab = window.writeFile(notes, QStringLiteral("Notes of the night"));

    // The question is whether to close the book, not whether to save it, and the file stays
    // open with its changes
    QStringList said;
    CHECK(accepting([&] { window.documents.onOpenRecentFile(otherBook); }, &said) == 1);
    INFO(said.join(QLatin1Char('\n')).toStdString());
    REQUIRE(said.size() == 1);
    CHECK(said.first().startsWith(QStringLiteral("Close Book? ")));
    CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(otherBook));
    CHECK(window.tabs->indexOf(notesTab) >= 0);
    CHECK(notesTab->property("dirty").toBool());
    CHECK(readText(notes) == "Notes");
}

TEST_CASE("Opening another book over a changed one: Cancel keeps the open book with its changes; "
          "Open Book chooses the book in a window",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    const QTemporaryDir otherFolder;
    REQUIRE(otherFolder.isValid());
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    REQUIRE(pm.createProject({.parentDir = otherFolder.path(),
                              .title = QStringLiteral("Other Book"),
                              .author = QStringLiteral("Author"), .language = QStringLiteral("en"),
                              .createSubfolder = false,
                              .typeId = QStringLiteral("kalahari.novel")}));
    const QString otherBook = pm.getManifestPath();
    pm.closeProject(false);

    const OpenNovel novel(QStringLiteral("Open Book"));
    Window window;
    window.writeChapter(novel.chapterId, QStringLiteral("Changed"));
    const QString openBook = pm.getManifestPath();
    const QString chapterFile = pm.filePathOf(*pm.findElement(novel.chapterId));

    // The question about the changes, cancelled: nothing changes
    QStringList said;
    CHECK(answering([&] { window.documents.onOpenRecentFile(otherBook); },
                    MessageDialog::Answer::Cancel, said) == 1);
    REQUIRE(said.size() == 1);
    CHECK(said.first().contains(QStringLiteral("before opening the selected book?")));
    CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(openBook));
    CHECK(window.navigator.isChapterDirty(novel.chapterId));

    // File > Open Book: the book chosen in the window opens, after the changes are saved
    const test::OwnFileDialogs own;
    said.clear();
    answering([&] { window.documents.onOpenDocument(); }, MessageDialog::Answer::Accept, said,
              otherBook);
    REQUIRE_FALSE(said.isEmpty());
    CHECK(said.first() == QStringLiteral("Open Book"));
    CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(otherBook));
    CHECK(readText(chapterFile).contains("Changed"));
}

TEST_CASE("Save: with a book open Save saves the book; without a book and a text it says why",
          "[gui][save]") {
    SECTION("No book, no text: Save and Save Book say why there is nothing to save") {
        Window window;
        window.documents.onSaveDocument();
        CHECK_FALSE(window.statusBar.currentMessage().isEmpty());
        window.documents.onSaveBook();
        CHECK(window.statusBar.currentMessage() == QStringLiteral("No project open"));
    }

    SECTION("A book is saved by Save, with the changes of its chapter") {
        const OpenNovel novel(QStringLiteral("Saved Book"));
        Window window;
        window.writeChapter(novel.chapterId, QStringLiteral("Written"));
        window.documents.onSaveDocument();
        CHECK_FALSE(window.navigator.isChapterDirty(novel.chapterId));
        CHECK(QString::fromUtf8(novel.chapterFile()).contains(QStringLiteral("Written")));
    }
}

TEST_CASE("Opening a book of a newer version of Kalahari says so, and the open book stays open",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString future = QDir(files.path()).filePath(QStringLiteral("Future.klh"));
    writeText(future, QByteArray(R"({ "format": )") +
                          QByteArray::number(core::BookProject::FORMAT + 1) +
                          QByteArray(R"(, "id": "p" })"));
    const QString broken = QDir(files.path()).filePath(QStringLiteral("Broken.klh"));
    writeText(broken, R"({ "format": 2, )");

    const QString newerTitle = QStringLiteral("Book of a Newer Version ");
    const QString newerText = QStringLiteral("This book was saved in a newer version of Kalahari. "
                                             "Update the program to open it.");

    SECTION("Without an open book") {
        if (pm.isProjectOpen()) {
            pm.closeProject(false);
        }
        Window window;
        QStringList said;
        CHECK(accepting([&] { window.documents.onOpenRecentFile(future); }, &said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(newerTitle));
        CHECK(said.first().contains(newerText));
        CHECK_FALSE(pm.isProjectOpen());

        // A damaged book is an error of opening, not a book of a newer version
        said.clear();
        CHECK(accepting([&] { window.documents.onOpenRecentFile(broken); }, &said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(QStringLiteral("Book Cannot Be Read ")));
        CHECK(said.first().contains(QStringLiteral(
            R"(The book file "Broken.klh" is damaged or incomplete, so the program cannot read )"
            "it.")));
        CHECK_FALSE(said.first().contains(newerText));
    }

    SECTION("With an open book") {
        OpenNovel novel(QStringLiteral("Open Book"));
        const QString open = pm.getManifestPath();
        Window window;

        // The window comes before the question about closing the open book, which stays open
        QStringList said;
        CHECK(accepting([&] { window.documents.onOpenRecentFile(future); }, &said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(newerTitle));
        CHECK(said.first().contains(newerText));
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(open));
    }
}

TEST_CASE("Opening a file that is not a book, or a book whose database cannot be opened, says "
          "why",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    if (pm.isProjectOpen()) {
        pm.closeProject(false);
    }
    Window window;
    QStringList said;

    SECTION("File > Open Book with a file of another kind") {
        const QTemporaryDir files;
        REQUIRE(files.isValid());
        const QString notes = QDir(files.path()).filePath(QStringLiteral("notes.txt"));
        writeText(notes, "Not a book");
        const test::OwnFileDialogs own;
        answering([&] { window.documents.onOpenDocument(); }, MessageDialog::Answer::Accept, said,
                  notes);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 2);
        CHECK(said.at(1).startsWith(QStringLiteral("Not a Book ")));
        CHECK(said.at(1).contains(
            QStringLiteral(R"("notes.txt" is not a Kalahari book. A book file has the extension )"
                           ".klh.")));
    }

    SECTION("A book whose database is not a file") {
        const QTemporaryDir files;
        REQUIRE(files.isValid());
        core::ProjectManager::loadBookTypes(
            {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
        REQUIRE(pm.createProject({.parentDir = files.path(), .title = QStringLiteral("No Database"),
                                  .author = QStringLiteral("Author"),
                                  .language = QStringLiteral("en"), .createSubfolder = false,
                                  .typeId = QStringLiteral("kalahari.novel")}));
        const QString manifest = pm.getManifestPath();
        REQUIRE(pm.closeProject(false));
        const QDir folder = QFileInfo(manifest).absoluteDir();
        for (const QString& name : folder.entryList({QStringLiteral("project.db*")})) {
            REQUIRE(QFile::remove(folder.filePath(name)));
        }
        REQUIRE(folder.mkdir(QStringLiteral("project.db")));

        CHECK(accepting([&] { window.documents.onOpenRecentFile(manifest); }, &said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(QStringLiteral("Book Cannot Be Opened ")));
        CHECK(said.first().contains(QStringLiteral("The database of the book cannot be opened")));
        CHECK_FALSE(pm.isProjectOpen());
    }
}

TEST_CASE("Opening a book of an older version converts it when the writer agrees",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QDir folder(files.path());
    const QString old = folder.filePath(QStringLiteral("Old Novel.klh"));
    const QString copy = folder.filePath(QStringLiteral("Old Novel.format1.klh.bak"));
    const QByteArray oldFile = R"({"document": {"title": "Old Novel", "language": "en"},
        "structure": {
            "body": [{"id": "p1", "title": "Part One", "chapters": [
                {"id": "c1", "title": "Chapter One", "file": "content/chapter_001.kchapter"}]}],
            "backmatter": [{"id": "s1", "title": "Sources", "file": "content/sources.kchapter",
                            "type": "bibliography"}]}})";
    writeText(old, oldFile);

    const QString questionTitle = QStringLiteral("Book of an Older Version ");
    const QString question = QStringLiteral("Convert the book to the new format?");

    SECTION("Cancel: the book stays as it was") {
        if (pm.isProjectOpen()) {
            pm.closeProject(false);
        }
        Window window;
        QStringList said;
        CHECK(answering([&] { window.documents.onOpenRecentFile(old); },
                        MessageDialog::Answer::Cancel, said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(questionTitle));
        CHECK(said.first().contains(question));
        CHECK(readText(old) == oldFile);
        CHECK_FALSE(QFileInfo::exists(copy));
        CHECK_FALSE(pm.isProjectOpen());
    }

    SECTION("Convert, without an open book: the book opens, its old file beside it") {
        if (pm.isProjectOpen()) {
            pm.closeProject(false);
        }
        Window window;
        QStringList said;
        CHECK(answering([&] { window.documents.onOpenRecentFile(old); },
                        MessageDialog::Answer::Accept, said) == 2);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 2);
        CHECK(said.at(0).startsWith(questionTitle));
        CHECK(said.at(0).contains(question));
        CHECK(said.at(1).startsWith(QStringLiteral("Book in the New Format ")));
        CHECK(said.at(1).contains(QDir::toNativeSeparators(copy)));
        CHECK(said.at(1).contains(QStringLiteral("Other Files:\nSources")));
        CHECK(readText(copy) == oldFile);

        // It opens once the windows are closed
        QCoreApplication::processEvents();
        REQUIRE(pm.isProjectOpen());
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(old));
        CHECK(pm.book()->title == QStringLiteral("Old Novel"));
        pm.closeProject(false);
    }

    SECTION("Convert, with an open book: the open book is asked about, as for any book") {
        OpenNovel novel(QStringLiteral("Open Book"));
        const QString open = pm.getManifestPath();
        Window window;
        QStringList said;
        CHECK(answering([&] { window.documents.onOpenRecentFile(old); },
                        MessageDialog::Answer::Accept, said) == 2);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(open));
        CHECK(QFileInfo::exists(copy));

        said.clear();
        CHECK(answering([&] { QCoreApplication::processEvents(); },
                        MessageDialog::Answer::Accept, said) == 1);
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(QStringLiteral("Close Book? ")));
        REQUIRE(pm.isProjectOpen());
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(old));
    }
}

// ----------------------------------------------------------------------------
// Plain text files
// ----------------------------------------------------------------------------

TEST_CASE("Save: a plain text file with formatting asks first, as it keeps the text only",
          "[gui][save]") {
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString notes = QDir(files.path()).filePath(QStringLiteral("notes.txt"));
    writeText(notes, "Notes");

    Window window;
    gui::EditorPanel* tab = window.writeFile(notes, QStringLiteral("Notes of the night"));
    QStringList said;

    SECTION("Its text alone is saved without a question") {
        CHECK(answering([&] { window.documents.onSaveDocument(); },
                        MessageDialog::Answer::Cancel, said) == 0);
        CHECK(readText(notes) == "Notes of the night");
        CHECK_FALSE(tab->property("dirty").toBool());
    }

    SECTION("Bold text: the question says what the file loses") {
        tab->getBookEditor()->selectAll();
        tab->getBookEditor()->toggleBold();

        // Cancel: nothing is written, and the changes wait in the tab
        CHECK(answering([&] { window.documents.onSaveDocument(); },
                        MessageDialog::Answer::Cancel, said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().contains(QStringLiteral("Save as Plain Text?")));
        CHECK(said.first().contains(QStringLiteral(
            "A plain text file (.txt) keeps only the text, so the formatting (such as bold) "
            R"(will not be saved in "notes.txt".)")));
        CHECK(said.first().contains(QStringLiteral(
            R"(To keep everything, choose Cancel, then File > Save As... and the type "Kalahari )"
            R"txt(Documents (*.kchapter)".)txt")));
        CHECK(readText(notes) == "Notes");
        CHECK(tab->property("dirty").toBool());

        // Save as Text: the text is written without its formatting, which the tab loses too
        CHECK(answering([&] { window.documents.onSaveDocument(); },
                        MessageDialog::Answer::Accept, said) == 1);
        CHECK(readText(notes) == "Notes of the night");
        CHECK_FALSE(tab->property("dirty").toBool());
        CHECK(tab->getText() == QStringLiteral("Notes of the night"));
        CHECK_FALSE(core::StandaloneFile::lostAsText(tab->getContent()).formatting);

        // Undo brings the formatting back, as a change not saved
        tab->getBookEditor()->undo();
        CHECK(core::StandaloneFile::lostAsText(tab->getContent()).formatting);
        CHECK(tab->isModified());
    }

    SECTION("A line break: the tab shows the lines of the file, the cursor stays in its place") {
        editor::BookEditor* bookEditor = tab->getBookEditor();
        bookEditor->replaceWithKml(QStringLiteral("<kml><p>Notes of<br/>the night</p></kml>"));
        bookEditor->setCursorPosition({.paragraph = 0, .offset = 11});  // "th|e night"
        CHECK(answering([&] { window.documents.onSaveDocument(); },
                        MessageDialog::Answer::Accept, said) == 1);
        CHECK(readText(notes) == "Notes of\nthe night");
        CHECK(bookEditor->textDocument()->blockCount() == 2);
        CHECK(bookEditor->cursorPosition() == editor::CursorPosition{1, 2});
        CHECK_FALSE(tab->property("dirty").toBool());
    }

    SECTION("A long text: the view stays at its text, away from the cursor") {
        // Regression: the tab went to the cursor when it lost the formatting, though the text
        // and the cursor stayed
        editor::BookEditor* bookEditor = tab->getBookEditor();
        test::resizeWidget(*bookEditor, QSize(600, 400));
        // The background pass done: the positions of the text are exact, not estimated, and
        // scroll anchoring keeps the text at the top of the view while it corrects them
        const auto layOutAll = [bookEditor]() {
            qobject_cast<editor::KalahariTextDocumentLayout*>(
                bookEditor->textDocument()->documentLayout())
                ->layoutPendingBlocks();
        };
        QStringList lines;
        for (int i = 0; i < 199; ++i) {
            lines << QStringLiteral("Line %1 of the notes.").arg(i);
        }
        lines << QStringLiteral("<b>The last line.</b>");
        bookEditor->replaceWithKml(test::kmlOf(lines));
        layOutAll();
        bookEditor->moveCursorToDocEnd();
        bookEditor->setScrollOffset(1000.0);  // the wheel, up into the text
        const double scroll = bookEditor->scrollOffset();
        REQUIRE(scroll > 0.0);
        const editor::CursorPosition cursor = bookEditor->cursorPosition();

        CHECK(answering([&] { window.documents.onSaveDocument(); },
                        MessageDialog::Answer::Accept, said) == 1);
        CHECK_FALSE(core::StandaloneFile::lostAsText(tab->getContent()).formatting);
        CHECK(bookEditor->cursorPosition() == cursor);
        layOutAll();
        CHECK(std::abs(bookEditor->scrollOffset() - scroll) < 0.5);
    }
}

TEST_CASE("Save As: a chapter with annotations saved as a plain text file asks first",
          "[gui][save]") {
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QDir folder(files.path());
    const QString chapterPath = folder.filePath(QStringLiteral("storm.kchapter"));
    const QString textPath = folder.filePath(QStringLiteral("storm.txt"));
    core::ChapterDocument chapter;
    chapter.setTitle(QStringLiteral("Storm"));
    chapter.setKml(QStringLiteral(
        R"(<kml><annotations><annotation id="c1" kind="comment">Which day?</annotation>)"
        R"(</annotations><p>They met on <anchor ref="c1">Tuesday</anchor>.</p></kml>)"));
    REQUIRE(chapter.save(chapterPath));

    Window window;
    window.documents.openStandaloneFile(chapterPath);
    gui::EditorPanel* tab = window.editor(window.tabs->currentIndex());
    REQUIRE(tab->property("standaloneFilePath").toString() == chapterPath);

    // Cancel: no file is written, and the tab keeps its chapter
    const test::OwnFileDialogs own;
    QStringList said;
    CHECK(answering([&] { window.documents.onSaveAsDocument(); },
                    MessageDialog::Answer::Cancel, said, textPath) == 2);
    INFO(said.join(QLatin1Char('\n')).toStdString());
    REQUIRE(said.size() == 2);
    CHECK(said.at(0) == QStringLiteral("Save File As"));
    CHECK(said.at(1).contains(QStringLiteral(
        "A plain text file (.txt) keeps only the text, so the annotations will not be saved in "
        R"("storm.txt".)")));
    CHECK_FALSE(QFileInfo::exists(textPath));
    CHECK(tab->property("standaloneFilePath").toString() == chapterPath);

    // Save as Text: the text without the annotation, and the tab takes the text file, without
    // the annotation too
    said.clear();
    CHECK(answering([&] { window.documents.onSaveAsDocument(); },
                    MessageDialog::Answer::Accept, said, textPath) == 2);
    CHECK(readText(textPath) == "They met on Tuesday.");
    CHECK(tab->property("standaloneFilePath").toString() == textPath);
    CHECK(tab->getText() == QStringLiteral("They met on Tuesday."));
    CHECK_FALSE(core::StandaloneFile::lostAsText(tab->getContent()).annotations);
    CHECK_FALSE(tab->property("dirty").toBool());
}

TEST_CASE("Opening a book that another Kalahari program has open says so, with Try Again",
          "[gui][save]") {
    const RecentBooks recent;
    auto& pm = test::book();
    const QTemporaryDir otherFolder;
    REQUIRE(otherFolder.isValid());
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    REQUIRE(pm.createProject({.parentDir = otherFolder.path(), .title = QStringLiteral("Storm"),
                              .author = QStringLiteral("Author"), .language = QStringLiteral("en"),
                              .createSubfolder = false,
                              .typeId = QStringLiteral("kalahari.novel")}));
    const QString storm = pm.getManifestPath();
    pm.closeProject(false);
    test::OtherProgram other;
    REQUIRE(other.pid() != 0);
    REQUIRE(test::lockBook(QFileInfo(storm).absolutePath(), other.pid()));

    const QString title = QStringLiteral("Book Already Open ");
    const QString text = QStringLiteral(R"(The book "Storm" is already open in another window )"
                                        "of Kalahari. Close it there and click Try Again.");

    SECTION("Close: the open book stays open") {
        OpenNovel novel(QStringLiteral("Open Book"));
        const QString open = pm.getManifestPath();
        Window window;
        QStringList said;
        CHECK(answering([&] { window.documents.onOpenRecentFile(storm); },
                        MessageDialog::Answer::Cancel, said) == 1);
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(title));
        CHECK(said.first().contains(text));
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(open));
    }

    SECTION("Try Again, after the book is closed in the other program: it opens") {
        if (pm.isProjectOpen()) {
            pm.closeProject(false);
        }
        Window window;
        QStringList said;
        QTimer timer;
        timer.setInterval(10);
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            auto* message = qobject_cast<MessageDialog*>(test::shownDialog());
            if (!message || message->property("handled").toBool()) {
                return;
            }
            message->setProperty("handled", true);
            said << test::textsOf(*message);
            // Try Again once; a window after it would only be closed
            other.stop();
            QMetaObject::invokeMethod(said.size() == 1 ? message->acceptButton()
                                                       : message->cancelButton(),
                                      "click", Qt::QueuedConnection);
        });
        timer.start();
        window.documents.onOpenRecentFile(storm);

        // Tried again once the window is closed
        QCoreApplication::processEvents();
        timer.stop();
        INFO(said.join(QLatin1Char('\n')).toStdString());
        REQUIRE(said.size() == 1);
        CHECK(said.first().startsWith(title));
        CHECK(pm.isProjectOpen());
        CHECK(QFileInfo(pm.getManifestPath()) == QFileInfo(storm));
        pm.closeProject(false);
    }
}

}  // namespace kalahari
