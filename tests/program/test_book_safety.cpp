// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_safety.cpp
/// @brief The writer's book is safe: books of other versions, the same book twice, closing
///        with changes not saved, deleting from the book and saving keep the writer's text, as
///        the plan of the program says
///
/// The sources of the tasks: "plan" – an item done in the detailed plan of the phases with
/// its change; "design" – Keyboard Shortcuts of the design of the window
/// (project_docs/08_gui_design.md). Each task starts in a book window of its own with the
/// sample book; the books and files of other versions are in a folder of the task.

#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/writer_task.h"

#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLatin1StringView>
#include <QList>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>

namespace {

using kalahari::editor::BookEditor;
using kalahari::test::Answer;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BookWindow;
using kalahari::test::paragraphsOf;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::ShownWindow;
using kalahari::test::TaskCheck;
using kalahari::test::TaskKeys;
using kalahari::test::TEXT_WINDOW;
using kalahari::test::WriterTask;
using kalahari::gui::MainWindow;

/// The text the writer adds at the end of the plain chapter
constexpr QLatin1StringView ADDED(" Then the wind.");

/// The title of the chapter of the book of the first format
constexpr QLatin1StringView OLD_CHAPTER("Chapter 1");

/// The text of the chapter of the book of the first format
constexpr QLatin1StringView OLD_TEXT("The first sentence.");

/// The bytes of the file @p path, which is there
QByteArray bytesOf(const QString& path) {
    QFile file(path);
    INFO("The file " << path.toStdString());
    REQUIRE(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

/// The file @p path written with @p bytes
void writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    INFO("The file " << path.toStdString());
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    REQUIRE(file.write(bytes) == bytes.size());
}

/// A folder of the task, the writer's: the books and files of other versions
class TaskFolder {
public:
    TaskFolder() { REQUIRE(m_folder.isValid()); }

    /// @brief The path of @p name in the folder
    [[nodiscard]] QString path(const QString& name) const { return m_folder.filePath(name); }

    /// @brief A book of the first format of Kalahari, a chapter of OLD_CHAPTER with OLD_TEXT
    /// @return Its file
    [[nodiscard]] QString oldBook() const {
        const QString manifest = path(QStringLiteral("Old Novel.klh"));
        writeFile(manifest, R"({
            "document": {"id": "old-1", "title": "Old Novel", "author": "Anna", "language": "en"},
            "structure": {"body": [{"id": "p1", "title": "Part One", "chapters": [
                {"id": "c1", "title": "Chapter 1", "file": "content/chapter_001.kchapter"}]}]}
        })");
        REQUIRE(QDir(m_folder.path()).mkpath(QStringLiteral("content")));
        kalahari::core::ChapterDocument chapter;
        chapter.setKml(QStringLiteral("<kml><p>%1</p></kml>").arg(OLD_TEXT));
        REQUIRE(chapter.save(path(QStringLiteral("content/chapter_001.kchapter"))));
        return manifest;
    }

private:
    QTemporaryDir m_folder;
};

/// The answers of the questions of the program @p answer while it is there, then Accept again
class Answering {
public:
    Answering(ProgramTour& tour, Answer answer) : m_tour(tour) { m_tour.answerWith(answer); }
    ~Answering() { m_tour.answerWith(Answer::Accept); }
    Answering(const Answering&) = delete;
    Answering& operator=(const Answering&) = delete;
    Answering(Answering&&) = delete;
    Answering& operator=(Answering&&) = delete;

private:
    ProgramTour& m_tour;
};

/// The titles of @p shown, for a finding
QString titlesOf(const QList<ShownWindow>& shown) {
    QStringList titles;
    for (const ShownWindow& window : shown) {
        titles << (window.title.isEmpty() ? window.className : window.title);
    }
    return titles.isEmpty() ? QStringLiteral("no window") : titles.join(QStringLiteral(", "));
}

/// Whether one of @p shown is titled with @p title in it
bool showed(const QList<ShownWindow>& shown, const QString& title) {
    return std::ranges::any_of(shown, [&title](const ShownWindow& window) {
        return window.title.contains(title, Qt::CaseInsensitive);
    });
}

/// Ctrl+O, and the book @p manifest chosen in the window of the system
QList<ShownWindow> openBook(TaskCheck& check, const QString& manifest) {
    return check.write(QStringLiteral("{Ctrl+O}"), ProgramTour::choosingFile(manifest));
}

/// The plain chapter of the book of @p book, the text added at its end
void addText(TaskCheck& check, const BookWindow& book) {
    book.goOnWriting();
    check.write(QString(ADDED));
}

/// Whether the book of @p book is open
bool bookOpen(const BookWindow& book) {
    return book.window().book().isProjectOpen();
}

/// The paragraphs of the plain chapter of the book of @p book, opened again from File > Recent
/// Books
QString plainAfterOpening(const BookWindow& book) {
    book.openAgain();
    return paragraphsOf(book.goOnWriting());
}

/// The book of the first format: Convert, then the book open with its chapter and its text,
/// its old file beside it as it was
void convertOldBook(TaskCheck& check) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+F4}"));
    const TaskFolder folder;
    const QString manifest = folder.oldBook();
    const QByteArray old = bytesOf(manifest);
    const QList<ShownWindow> shown = openBook(check, manifest);
    check.expect(showed(shown, QStringLiteral("format")), BOOK_WINDOW,
                 QStringLiteral("the question about the new format"), titlesOf(shown));
    check.expect(bookOpen(book), BOOK_WINDOW, QStringLiteral("the book converted"),
                 QStringLiteral("not open"));
    if (bookOpen(book)) {
        book.chooseInNavigator(QString(OLD_CHAPTER));
        check.write(QStringLiteral("{Return}"));
        check.compare(TEXT_WINDOW, QStringLiteral("the text of its chapter"), QString(OLD_TEXT),
                      paragraphsOf(book.text()));
    }
    const QStringList copies = QDir(QFileInfo(manifest).absolutePath()).entryList(QDir::Files);
    const bool kept = std::ranges::any_of(copies, [&folder, &old](const QString& name) {
        return name != QStringLiteral("Old Novel.klh") && bytesOf(folder.path(name)) == old;
    });
    check.expect(kept, BOOK_WINDOW, QStringLiteral("the old file beside it, as it was"),
                 copies.join(QStringLiteral(", ")));
}

/// The book of the first format: Cancel leaves everything as it was
void keepOldBook(TaskCheck& check) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+F4}"));
    const TaskFolder folder;
    const QString manifest = folder.oldBook();
    const QByteArray old = bytesOf(manifest);
    {
        const Answering cancel(check.tour(), Answer::Close);
        openBook(check, manifest);
    }
    check.expect(!bookOpen(book), BOOK_WINDOW, QStringLiteral("the book after Cancel"),
                 QStringLiteral("open"));
    check.expect(bytesOf(manifest) == old, BOOK_WINDOW, QStringLiteral("its file after Cancel"),
                 QStringLiteral("changed"));
}

/// A book of a newer version: the window that says so, no book open
void newerBook(TaskCheck& check) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+F4}"));
    const TaskFolder folder;
    const QString manifest = folder.path(QStringLiteral("Future.klh"));
    writeFile(manifest, R"({"format": 99, "title": "Future"})");
    const QList<ShownWindow> shown = openBook(check, manifest);
    check.expect(showed(shown, QStringLiteral("Newer Version")), BOOK_WINDOW,
                 QStringLiteral("the window of a book of a newer version"), titlesOf(shown));
    check.expect(!bookOpen(book), BOOK_WINDOW, QStringLiteral("the book of a newer version"),
                 QStringLiteral("open"));
}

/// The book open in its window opened from another one (Window > New Window): no new window,
/// its window in front, its info bar says it is open
void sameBookTwice(TaskCheck& check) {
    const BookWindow book;
    const QPointer<MainWindow> other(book.window().openNewWindow());
    REQUIRE_FALSE(other.isNull());
    kalahari::test::focus(*other);
    const auto windows = MainWindow::windows().size();
    openBook(check, book.book().file());
    check.compare(BOOK_WINDOW, QStringLiteral("the book windows"), QString::number(windows),
                  QString::number(MainWindow::windows().size()));
    check.expect(QApplication::activeWindow() == &book.window(), BOOK_WINDOW,
                 QStringLiteral("the window of the book"), QStringLiteral("not in front"));
    const QString title = book.window().book().book()->title;
    const QStringList notices = book.notices();
    const bool said = std::ranges::any_of(
        notices, [&title](const QString& notice) { return notice.contains(title); });
    check.expect(said, BOOK_WINDOW, QStringLiteral("the info bar"),
                 notices.join(QStringLiteral(" | ")));
    if (!other.isNull()) {
        other->close();
    }
}

/// The book whose type the program does not have: open, but the keys change nothing
void bookWithoutType(TaskCheck& check) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+F4}"));
    const QString manifest = book.book().file();
    QJsonObject json = QJsonDocument::fromJson(bytesOf(manifest)).object();
    QJsonObject type = json.value(QStringLiteral("type")).toObject();
    type.insert(QStringLiteral("id"), QStringLiteral("example.not_installed"));
    json.insert(QStringLiteral("type"), type);
    writeFile(manifest, QJsonDocument(json).toJson());
    const QList<ShownWindow> shown = openBook(check, manifest);
    check.expect(bookOpen(book), BOOK_WINDOW, QStringLiteral("the book without its type"),
                 QStringLiteral("not open: ") + titlesOf(shown));
    if (bookOpen(book)) {
        const BookEditor& text = book.goOnWriting();
        const QString before = paragraphsOf(text);
        check.write(QString(ADDED));
        check.compare(TEXT_WINDOW, QStringLiteral("the text after the keys"), before,
                      paragraphsOf(text));
    }
}

/// Delete on a chapter in the Navigator, the window of deleting done as it comes: the chapter
/// gone from the book, its file still in the folder of the book
void deleteChapter(TaskCheck& check) {
    const BookWindow book;
    const SampleBook::Text& last = book.book().texts().constLast();
    const kalahari::core::ProjectManager& pm = book.window().book();
    const kalahari::core::ProjectElement* element = pm.findElement(last.id);
    REQUIRE(element != nullptr);
    const QString file = pm.filePathOf(*element);
    book.chooseInNavigator(last.title);
    const QList<ShownWindow> shown = check.write(QStringLiteral("{Delete}"));
    check.expect(showed(shown, QStringLiteral("Delete")), BOOK_WINDOW,
                 QStringLiteral("the window of deleting"), titlesOf(shown));
    check.expect(pm.findElement(last.id) == nullptr, BOOK_WINDOW,
                 QStringLiteral("the chapter deleted"), QStringLiteral("still in the book"));
    check.expect(QFileInfo::exists(file), BOOK_WINDOW, QStringLiteral("the file of the chapter"),
                 QStringLiteral("gone: ") + file);
}

/// Ctrl+F4 with the text changed, the question answered @p answer: the book open or closed,
/// the text added or not when it is opened again
void closeWithChanges(TaskCheck& check, Answer answer, bool stays, bool saved) {
    const BookWindow book;
    addText(check, book);
    const QString changed = paragraphsOf(book.text());
    QList<ShownWindow> shown;
    {
        const Answering answering(check.tour(), answer);
        shown = check.write(QStringLiteral("{Ctrl+F4}"));
    }
    check.expect(showed(shown, QStringLiteral("Save")), BOOK_WINDOW,
                 QStringLiteral("the question about the changes"), titlesOf(shown));
    check.expect(bookOpen(book) == stays, BOOK_WINDOW, QStringLiteral("the book after it"),
                 bookOpen(book) ? QStringLiteral("open") : QStringLiteral("closed"));
    if (stays) {
        check.compare(TEXT_WINDOW, QStringLiteral("the text"), changed, paragraphsOf(book.text()));
        return;
    }
    const QString opened = plainAfterOpening(book);
    check.expect(opened.endsWith(ADDED) == saved, TEXT_WINDOW,
                 QStringLiteral("the text opened again"), opened);
}

/// A letter typed and deleted: Ctrl+F4 closes the book without a question
void closeWithoutChanges(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    check.write(QStringLiteral("x{Backspace}"));
    const QList<ShownWindow> shown = check.write(QStringLiteral("{Ctrl+F4}"));
    check.expect(shown.isEmpty(), BOOK_WINDOW, QStringLiteral("a question"), titlesOf(shown));
    check.expect(!bookOpen(book), BOOK_WINDOW, QStringLiteral("the book"),
                 QStringLiteral("open"));
}

/// A file of text ending with a new line: open without an empty paragraph at its end, saved
/// back as it was
void textFile(TaskCheck& check) {
    const BookWindow book;
    const TaskFolder folder;
    const QString path = folder.path(QStringLiteral("notes.txt"));
    const QByteArray bytes("Line one.\nLine two.\n");
    writeFile(path, bytes);
    check.write(QStringLiteral("{Ctrl+Shift+O}"), ProgramTour::choosingFile(path));
    check.compare(TEXT_WINDOW, QStringLiteral("the paragraphs of the file"),
                  QStringLiteral("Line one. | Line two."), paragraphsOf(book.text()));
    // Saved changed, then saved as it was opened
    check.write(QStringLiteral("{Ctrl+End}x{Ctrl+S}{Backspace}{Ctrl+S}"));
    check.expect(bytesOf(path) == bytes, BOOK_WINDOW, QStringLiteral("the file saved"),
                 QString::fromUtf8(bytesOf(path).toPercentEncoding(" .")));
}

/// Ctrl+S: the file of the chapter has the text added, and nothing else is left beside it
void safeSave(TaskCheck& check) {
    const BookWindow book;
    const SampleBook& sample = book.book();
    const auto plain = std::ranges::find_if(sample.texts(), [](const SampleBook::Text& text) {
        return text.title == SampleBook::plainChapterTitle();
    });
    REQUIRE(plain != sample.texts().cend());
    const kalahari::core::ProjectElement* element = book.window().book().findElement(plain->id);
    REQUIRE(element != nullptr);
    const QFileInfo file(book.window().book().filePathOf(*element));
    const QStringList before = file.dir().entryList(QDir::Files);
    addText(check, book);
    check.write(QStringLiteral("{Ctrl+S}"));
    check.expect(bytesOf(file.filePath()).contains(QByteArray(ADDED.data()).trimmed()),
                 BOOK_WINDOW, QStringLiteral("the file of the chapter"),
                 QStringLiteral("without the text added"));
    check.compare(BOOK_WINDOW, QStringLiteral("the files beside it"),
                  before.join(QStringLiteral(", ")),
                  file.dir().entryList(QDir::Files).join(QStringLiteral(", ")));
}

/// The tasks of the books of other versions and of the same book twice
QList<WriterTask> openingTasks() {
    return {
        {.name = QStringLiteral("A book of the first format converted on the question opens with "
                                "its chapter and text, its old file beside it as it was"),
         .source = QStringLiteral("plan: PR #87; design: Keyboard Shortcuts (File > Open Book)"),
         .run = convertOldBook},
        {.name = QStringLiteral("Cancel on the question about a book of the first format leaves "
                                "everything as it was"),
         .source = QStringLiteral("plan: PR #87"),
         .run = keepOldBook},
        {.name = QStringLiteral("A book of a newer version shows the window that says so"),
         .source = QStringLiteral("plan: PR #61"),
         .run = newerBook},
        {.name = QStringLiteral("The book open in a window opened from another one brings its "
                                "window, and its info bar says it is open"),
         .source = QStringLiteral("plan: PR #135"),
         .run = sameBookTwice},
        {.name = QStringLiteral("A book whose type the program does not have opens only to read"),
         .source = QStringLiteral("plan: PR #89"),
         .run = bookWithoutType},
    };
}

/// The tasks of closing, deleting and saving
QList<WriterTask> keepingTasks() {
    return {
        {.name = QStringLiteral("Delete on a chapter in the Navigator takes it from the book, its "
                                "file stays in the folder of the book"),
         .source = QStringLiteral("plan: PR #61; design: Keys Outside the Menus (Navigator)"),
         .run = deleteChapter,
         .keys = TaskKeys::WindowsAndLinux},
        {.name = QStringLiteral("Closing the book with changes asks; Cancel keeps the book open "
                                "with its text"),
         .source = QStringLiteral("plan: PR #61 and PR #20; design: File > Close Book"),
         .run = [](TaskCheck& check) { closeWithChanges(check, Answer::Close, true, false); }},
        {.name = QStringLiteral("Don't Save on that question closes the book without the "
                                "changes"),
         .source = QStringLiteral("plan: PR #61 and PR #20"),
         .run =
             [](TaskCheck& check) { closeWithChanges(check, Answer::Alternative, false, false); }},
        {.name = QStringLiteral("Save on that question saves the changes, then closes the book"),
         .source = QStringLiteral("plan: PR #61 and PR #20"),
         .run = [](TaskCheck& check) { closeWithChanges(check, Answer::Accept, false, true); }},
        {.name = QStringLiteral("A letter typed and deleted: closing the book asks nothing"),
         .source = QStringLiteral("plan: PR #61"),
         .run = closeWithoutChanges},
        {.name = QStringLiteral("A file of text ending with a new line opens without an empty "
                                "paragraph, and is saved back as it was"),
         .source = QStringLiteral("plan: PR #80; design: File > Open > Open File"),
         .run = textFile},
        {.name = QStringLiteral("Saving a chapter leaves its new text in its file and nothing "
                                "else beside it"),
         .source = QStringLiteral("plan: PR #81"),
         .run = safeSave},
    };
}

}  // namespace

TEST_CASE("The writer's book is safe", "[program][book-safety]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("book_safety"));
    QList<WriterTask> tasks = openingTasks();
    tasks << keepingTasks();
    kalahari::test::doTasks(tour, tasks);
    tour.report();
}
