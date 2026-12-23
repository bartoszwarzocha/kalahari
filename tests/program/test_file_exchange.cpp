// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_file_exchange.cpp
/// @brief The writer's book goes to other programs as the writer wrote it: the headings,
///        styles and breaks of the text in Word, the texts the writer chose, the choices of
///        the export kept, the headings of Markdown, and the project archive, as the plan of
///        the program says
///
/// The sources of the tasks: "plan" – an item done in the detailed plan of the phases with
/// its change; "CommonMark" – the specification of Markdown (headings of "#"). Each task
/// starts in a book window of its own with the sample book, its chapter with every kind of
/// element in front, and exports into a folder of its own. The Word document is read as Word
/// reads it (WordDocument), not by the program's import. Each word of the texts going to each
/// format and coming back is the test of the text kept (test_text_kept.cpp).

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/program/word_document.h"
#include "kalahari_tests/program/writer_task.h"
#include "kalahari_tests/program/writers_folder.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/dialogs/archive_dialogs.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/document_coordinator.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QLatin1StringView>
#include <QList>
#include <QRadioButton>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>

namespace {

using kalahari::gui::dialogs::ExportArchiveDialog;
using kalahari::gui::dialogs::ExportBookDialog;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BookWindow;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::ShownWindow;
using kalahari::test::TaskCheck;
using kalahari::test::titlesOf;
using kalahari::test::WordDocument;
using kalahari::test::WordParagraph;
using kalahari::test::WriterTask;
using kalahari::test::WritersFolder;

/// The commands of the export and of the import, as their menu items run them
constexpr const char* EXPORT_DOCX = "file.export.docx";
constexpr const char* EXPORT_MARKDOWN = "file.export.markdown";
constexpr const char* EXPORT_ARCHIVE = "file.export.archive";
constexpr const char* IMPORT_ARCHIVE = "file.import.archive";

/// The files of the export and the windows of the export, as a finding names them
constexpr QLatin1StringView WORD_FILE("Word document");
constexpr QLatin1StringView MARKDOWN_FILE("Markdown file");
constexpr QLatin1StringView EXPORT_WINDOW("kalahari::gui::dialogs::ExportBookDialog");
constexpr QLatin1StringView ARCHIVE_WINDOW("kalahari::gui::dialogs::ExportArchiveDialog");

/// What the chapter with every kind of element has (richKml()): the heading of its section,
/// its quote, and the starts of the paragraphs before its scene break, its page break and
/// its horizontal line
constexpr QLatin1StringView SECTION_HEADING("Section");
constexpr QLatin1StringView QUOTE("A quote.");
constexpr QLatin1StringView BEFORE_SCENE_BREAK("Note here");
constexpr QLatin1StringView BEFORE_PAGE_BREAK("After the table.");
constexpr QLatin1StringView BEFORE_LINE("See figure");

/// The first paragraphs of the other texts of the sample book: the dedication and the
/// afterword
constexpr QLatin1StringView DEDICATION("For my sister.");
constexpr QLatin1StringView AFTERWORD("This story began on a journey.");

/// Word's own style of quotations, which Word names in its language ("Cytat" in Polish)
constexpr QLatin1StringView WORD_QUOTE("Quote");

/// The highest level of Word's headings the export gives (Heading 1-3)
constexpr int DEEPEST_HEADING = 3;

/// Whether @p text has a letter
bool hasLetters(const QString& text) {
    return std::ranges::any_of(text, [](QChar each) { return each.isLetter(); });
}

/// The book of @p book exported by @p command into @p folder as the writer exports it, the
/// writer's @p choices made in its window: whether it wrote its file, a finding when not
bool exportedTo(TaskCheck& check, const BookWindow& book, WritersFolder& folder,
                const char* command, const ProgramTour::Preparing& choices = {}) {
    const QList<ShownWindow> shown =
        folder.run(check.tour(), book, QString::fromLatin1(command), command, choices);
    check.expect(folder.exported(), BOOK_WINDOW, QStringLiteral("the file of the export"),
                 QStringLiteral("not written; ") + titlesOf(shown));
    return folder.exported();
}

/// The sample book exported to a Word document as the writer exports it; @p look reads it
void inWord(TaskCheck& check, const std::function<void(const WordDocument& word)>& look) {
    WritersFolder folder;
    const BookWindow book;
    if (exportedTo(check, book, folder, EXPORT_DOCX)) {
        look(WordDocument(folder.file()));
    }
}

/// The level of the heading of the paragraph of @p word that starts with @p text: 0 for
/// one of the text, -1 without one
int levelOf(const WordDocument& word, const QString& text) {
    const qsizetype index = word.find(text);
    return index < 0 ? -1 : word.headingLevel(word.paragraphs().at(index).style);
}

/// A level of a heading, for a finding
QString nameOfLevel(int level) {
    if (level < 0) {
        return QStringLiteral("not there");
    }
    return level == 0 ? QStringLiteral("not a heading") : QStringLiteral("heading %1").arg(level);
}

/// The titles of the chapters, one in a part and one not, headings of Word, and the heading
/// of a section of a chapter one level under its title
void headingsInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        for (const QString& title :
             {SampleBook::richChapterTitle(), SampleBook::plainChapterTitle()}) {
            const int level = levelOf(word, title);
            check.expect(level >= 1 && level <= DEEPEST_HEADING, WORD_FILE,
                         QStringLiteral("the title ") + title, nameOfLevel(level));
        }
        const int chapter = levelOf(word, SampleBook::richChapterTitle());
        const int section = levelOf(word, QString(SECTION_HEADING));
        check.expect(chapter > 0 && section == chapter + 1, WORD_FILE,
                     QStringLiteral("the heading of the section"),
                     nameOfLevel(section) + QStringLiteral(" under ") + nameOfLevel(chapter));
    });
}

/// The quote in Word's own style of quotations
void quoteInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const qsizetype index = word.find(QString(QUOTE));
        check.compare(WORD_FILE, QStringLiteral("the style of the quote"), QString(WORD_QUOTE),
                      index < 0 ? QStringLiteral("no quote")
                                : word.styleName(word.paragraphs().at(index).style));
    });
}

/// The page break of the chapter between the paragraph before it and the text after it
void pageBreakInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const QString text = word.text();
        const qsizetype before = text.indexOf(BEFORE_PAGE_BREAK);
        // From the end of that paragraph to the next text: the ends of the paragraphs, with
        // the page break among them
        qsizetype next = before < 0 ? text.size() : before + BEFORE_PAGE_BREAK.size();
        const qsizetype from = next;
        while (next < text.size() && (text.at(next) == u'\n' || text.at(next) == u'\f')) {
            ++next;
        }
        check.expect(before >= 0 && text.mid(from, next - from).contains(u'\f'), WORD_FILE,
                     QStringLiteral("the page break after the table"),
                     before < 0 ? QStringLiteral("no table")
                                : QStringLiteral("none before: ") + text.mid(next, 20));
    });
}

/// The scene break of the chapter a paragraph of its own between the scenes, without the
/// letters of the text: its sign, a line or an empty line, as the look of the book has it
void sceneBreakInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const qsizetype before = word.find(QString(BEFORE_SCENE_BREAK));
        const qsizetype after = word.find(QString(QUOTE));
        QStringList between;
        for (qsizetype index = before + 1; before >= 0 && index < after; ++index) {
            between << word.paragraphs().at(index).text;
        }
        check.expect(between.size() == 1 && !hasLetters(between.constFirst()), WORD_FILE,
                     QStringLiteral("the scene break"),
                     QStringLiteral("%1 paragraphs between the scenes: %2")
                         .arg(between.size())
                         .arg(between.join(QStringLiteral(" | "))));
    });
}

/// The horizontal line of the chapter a line in Word, after the paragraph before it
void lineInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const qsizetype before = word.find(QString(BEFORE_LINE));
        const QList<WordParagraph>& paragraphs = word.paragraphs();
        const bool line =
            before >= 0 && std::any_of(paragraphs.cbegin() + before + 1, paragraphs.cend(),
                                       [](const WordParagraph& paragraph) {
                                           return paragraph.line && !hasLetters(paragraph.text);
                                       });
        check.expect(line, WORD_FILE, QStringLiteral("the horizontal line"),
                     before < 0 ? QStringLiteral("no paragraph before it")
                                : QStringLiteral("no line"));
    });
}

/// The text in front chosen in the window of the export: the document has its paragraphs
/// and none of the other texts
void textInFront(TaskCheck& check) {
    WritersFolder folder;
    const BookWindow book;
    book.goOnWriting();
    const auto front = [](QWidget& window) {
        if (const auto* exporting = qobject_cast<ExportBookDialog*>(&window)) {
            exporting->frontButton()->click();
        }
    };
    if (!exportedTo(check, book, folder, EXPORT_DOCX, front)) {
        return;
    }
    const WordDocument word(folder.file());
    QStringList missing;
    for (const QLatin1StringView paragraph : SampleBook::PLAIN_PARAGRAPHS) {
        if (word.find(QString(paragraph)) < 0) {
            missing << paragraph;
        }
    }
    check.expect(missing.isEmpty(), WORD_FILE, QStringLiteral("the text in front"),
                 QStringLiteral("without: ") + missing.join(QStringLiteral(" | ")));
    QStringList others;
    for (const QLatin1StringView first : {DEDICATION, QUOTE, AFTERWORD}) {
        if (word.find(QString(first)) >= 0) {
            others << first;
        }
    }
    check.expect(others.isEmpty(), WORD_FILE, QStringLiteral("the other texts"),
                 QStringLiteral("with: ") + others.join(QStringLiteral(" | ")));
}

/// "on" or "off", of a check box; "no window" without one
QString stateOf(const std::optional<bool>& checked) {
    if (!checked) {
        return QStringLiteral("no window");
    }
    return *checked ? QStringLiteral("on") : QStringLiteral("off");
}

/// The annotations as the comments of Word switched in the window of the export: the next
/// window of the export has them as the writer chose
void choicesKept(TaskCheck& check) {
    WritersFolder folder;
    const BookWindow book;
    std::optional<bool> chosen;
    const auto choose = [&chosen](QWidget& window) {
        if (const auto* exporting = qobject_cast<ExportBookDialog*>(&window)) {
            exporting->commentsBox()->click();
            chosen = exporting->commentsBox()->isChecked();
        }
    };
    if (!exportedTo(check, book, folder, EXPORT_DOCX, choose)) {
        return;
    }
    std::optional<bool> shown;
    const auto look = [&shown](QWidget& window) {
        if (const auto* exporting = qobject_cast<ExportBookDialog*>(&window)) {
            shown = exporting->commentsBox()->isChecked();
        }
    };
    folder.run(check.tour(), book, QStringLiteral("the next export"), EXPORT_DOCX, look);
    check.compare(EXPORT_WINDOW, QStringLiteral("the comments of Word in the next export"),
                  stateOf(chosen), stateOf(shown));
}

/// The level of the heading of Markdown ("## Section": 2) of the line of @p lines that is
/// @p title after its "#"; 0 for a line of the text, -1 without one
int markdownLevel(const QStringList& lines, const QString& title) {
    for (const QString& line : lines) {
        const qsizetype level = std::ranges::find_if_not(line, [](QChar each) {
                                    return each == u'#';
                                }) - line.cbegin();
        if (QStringView(line).mid(level).trimmed() == title) {
            return static_cast<int>(level);
        }
    }
    return -1;
}

/// The title of a chapter a heading of Markdown, the heading of its section one level under
void markdownHeadings(TaskCheck& check) {
    WritersFolder folder;
    const BookWindow book;
    if (!exportedTo(check, book, folder, EXPORT_MARKDOWN)) {
        return;
    }
    QFile file(folder.file());
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    const int chapter = markdownLevel(lines, SampleBook::richChapterTitle());
    const int section = markdownLevel(lines, QString(SECTION_HEADING));
    check.expect(chapter > 0, MARKDOWN_FILE, QStringLiteral("the title of the chapter"),
                 nameOfLevel(chapter));
    check.expect(chapter > 0 && section == chapter + 1, MARKDOWN_FILE,
                 QStringLiteral("the heading of the section"),
                 nameOfLevel(section) + QStringLiteral(" under ") + nameOfLevel(chapter));
}

/// The window of the export of a project archive: Include database backups off
void archiveWithoutBackups(TaskCheck& check) {
    WritersFolder folder;
    const BookWindow book;
    std::optional<bool> backups;
    const auto look = [&backups](QWidget& window) {
        if (const auto* archiving = qobject_cast<ExportArchiveDialog*>(&window)) {
            backups = archiving->backupsBox()->isChecked();
        }
    };
    folder.run(check.tour(), book, QString::fromLatin1(EXPORT_ARCHIVE), EXPORT_ARCHIVE, look);
    check.compare(ARCHIVE_WINDOW, QStringLiteral("Include database backups"),
                  QStringLiteral("off"), stateOf(backups));
}

/// A project archive imported: the book opened from it has the id of the book of the
/// archive
void archiveKeepsId(TaskCheck& check) {
    // The book of the import opens in the window of the sample book, as the writer can set
    // it: the task reads it there
    const kalahari::test::ChangedSetting<std::string> sameWindow(
        kalahari::gui::DocumentCoordinator::OTHER_BOOK_KEY, "this");
    WritersFolder folder;
    const BookWindow book;
    const kalahari::core::ProjectManager& opened = book.window().book();
    const QString id = opened.project()->id;
    const QFileInfo file(opened.getManifestPath());
    if (!exportedTo(check, book, folder, EXPORT_ARCHIVE)) {
        return;
    }
    folder.run(check.tour(), book, QString::fromLatin1(IMPORT_ARCHIVE), IMPORT_ARCHIVE);
    const bool imported = opened.project() != nullptr &&
                          QFileInfo(opened.getManifestPath()) != file;
    check.expect(imported, BOOK_WINDOW, QStringLiteral("the book of the archive"),
                 QStringLiteral("not opened"));
    if (imported) {
        check.compare(BOOK_WINDOW, QStringLiteral("the id of the book"), id,
                      opened.project()->id);
    }
}

/// The tasks of the files of other programs
QList<WriterTask> exchangeTasks() {
    const QString word = QStringLiteral("plan: PR #132 (DOCX)");
    return {
        {.name = QStringLiteral("In Word the titles of the chapters are Word's headings, a "
                                "section one level under its chapter"),
         .source = word,
         .run = headingsInWord},
        {.name = QStringLiteral("In Word a quote has Word's own style of quotations"),
         .source = word,
         .run = quoteInWord},
        {.name = QStringLiteral("In Word the page break of a chapter stays"),
         .source = word,
         .run = pageBreakInWord},
        {.name = QStringLiteral("In Word the scene break of a chapter stays, a paragraph of its "
                                "own"),
         .source = word,
         .run = sceneBreakInWord},
        {.name = QStringLiteral("In Word the horizontal line of a chapter stays"),
         .source = word,
         .run = lineInWord},
        {.name = QStringLiteral("The export of the text in front has its text and no other"),
         .source = QStringLiteral("plan: PR #132"),
         .run = textInFront},
        {.name = QStringLiteral("The next export has the choices of the last one"),
         .source = QStringLiteral("plan: PR #132"),
         .run = choicesKept},
        {.name = QStringLiteral("In Markdown the title of a chapter is a heading, a section one "
                                "level under it"),
         .source = QStringLiteral("plan: PR #132 (Markdown); CommonMark: headings"),
         .run = markdownHeadings},
        {.name = QStringLiteral("Include database backups is off in the window of the export of "
                                "a project archive"),
         .source = QStringLiteral("plan: PR #61"),
         .run = archiveWithoutBackups},
        {.name = QStringLiteral("A book imported from a project archive keeps its id"),
         .source = QStringLiteral("plan: PR #61"),
         .run = archiveKeepsId},
    };
}

}  // namespace

TEST_CASE("The writer's book goes to other programs as the writer wrote it",
          "[program][file-exchange]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("file_exchange"));
    kalahari::test::doTasks(tour, exchangeTasks());
    tour.report();
}
