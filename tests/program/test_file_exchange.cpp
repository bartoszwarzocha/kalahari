// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_file_exchange.cpp
/// @brief The writer's book goes to other programs as the writer wrote it: the headings,
///        styles, breaks and formatting of the text in Word, its links, notes, comments and
///        properties, the texts the writer chose, the choices of the export kept, the
///        headings, formatting, notes and images of Markdown, and the project archive, as
///        the plan of the program and the mock-up of the export say
///
/// The sources of the tasks: "plan" – an item done in the detailed plan of the phases with
/// its change; "CommonMark" – the specification of Markdown (headings of "#"); "mock-up" –
/// the mock-up of the export of the book (DOCX and Markdown), its table of what goes to the
/// file. Each task
/// starts in a book window of its own with the sample book, its chapter with every kind of
/// element in front, and exports into a folder of its own. The Word document is read as Word
/// reads it (WordDocument), not by the program's import. Each word of the texts going to each
/// format and coming back is the test of the text kept (test_text_kept.cpp).

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/word_document.h"
#include "kalahari_tests/program/writer_task.h"
#include "kalahari_tests/program/writers_folder.h"
#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/dialogs/archive_dialogs.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/document_coordinator.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLatin1StringView>
#include <QList>
#include <QRadioButton>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>

namespace {

using kalahari::gui::dialogs::ExportArchiveDialog;
using kalahari::gui::dialogs::ExportBookDialog;
using kalahari::gui::dialogs::ImportArchiveDialog;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BookWindow;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::TaskCheck;
using kalahari::test::WordDocument;
using kalahari::test::WordComment;
using kalahari::test::WordParagraph;
using kalahari::test::WordRun;
using kalahari::test::WriterTask;
using kalahari::test::WritersFolder;

namespace rich = kalahari::test::rich;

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
constexpr QLatin1StringView IMPORT_WINDOW("kalahari::gui::dialogs::ImportArchiveDialog");

/// Word's own style of quotations, which Word names in its language ("Cytat" in Polish)
constexpr QLatin1StringView WORD_QUOTE("Quote");

/// The highest level of Word's headings the export gives (Heading 1-3)
constexpr int DEEPEST_HEADING = 3;

/// The formatting of letters of that chapter as Word has it: the letters, those right before
/// them, the element of the properties of their run (WordRun::marks) and its value; no value:
/// a switch on
struct WordMark {
    QLatin1StringView text;   ///< The letters
    QLatin1StringView after;  ///< The letters right before them
    QLatin1StringView mark;   ///< The element of their properties
    QLatin1StringView value;  ///< Its value; empty: a switch on
};

/// The formatting the chapter gives its letters, in Word: bold, italic, underlined, struck
/// through, subscript, superscript, the background of "marked" (shading, docs/kml_format.md),
/// and the font (Georgia), the size (14 points: 28 halves), the colour (#aa0000), the small
/// capitals and the spacing of "styled"
constexpr std::array WORD_MARKS = {
    WordMark{.text = QLatin1StringView("bold"), .after = QLatin1StringView("Plain "),
             .mark = QLatin1StringView("b"), .value = QLatin1StringView()},
    WordMark{.text = QLatin1StringView("italic"), .after = QLatin1StringView(", "),
             .mark = QLatin1StringView("i"), .value = QLatin1StringView()},
    WordMark{.text = QLatin1StringView("under"), .after = QLatin1StringView(", "),
             .mark = QLatin1StringView("u"), .value = QLatin1StringView()},
    WordMark{.text = QLatin1StringView("strike"), .after = QLatin1StringView(", "),
             .mark = QLatin1StringView("strike"), .value = QLatin1StringView()},
    WordMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("H"),
             .mark = QLatin1StringView("vertAlign"), .value = QLatin1StringView("subscript")},
    WordMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("x"),
             .mark = QLatin1StringView("vertAlign"), .value = QLatin1StringView("superscript")},
    WordMark{.text = QLatin1StringView("marked"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("shd"), .value = QLatin1StringView("FFFF00")},
    WordMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("rFonts"), .value = QLatin1StringView("Georgia")},
    WordMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("sz"), .value = QLatin1StringView("28")},
    WordMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("color"), .value = QLatin1StringView("AA0000")},
    WordMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("smallCaps"), .value = QLatin1StringView()},
    WordMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(),
             .mark = QLatin1StringView("spacing"), .value = QLatin1StringView()},
};

/// The formatting of letters of that chapter as GitHub's Markdown has it, in its first
/// paragraph and its link
constexpr std::array MARKDOWN_MARKS = {
    QLatin1StringView("**bold**"),       QLatin1StringView("*italic*"),
    QLatin1StringView("<u>under</u>"),   QLatin1StringView("~~strike~~"),
    QLatin1StringView("H<sub>2</sub>O"), QLatin1StringView("x<sup>2</sup>"),
    QLatin1StringView("[link](https://example.com/a?b=1&c=2)"),
};

/// Whether @p text has a letter
bool hasLetters(const QString& text) {
    return std::ranges::any_of(text, [](QChar each) { return each.isLetter(); });
}

/// The sample book exported to a Word document as the writer exports it; @p look reads it
void inWord(TaskCheck& check, const std::function<void(const WordDocument& word)>& look) {
    WritersFolder folder;
    const BookWindow book;
    if (folder.exportBook(check, book, EXPORT_DOCX)) {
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
        const int section = levelOf(word, QString(rich::SECTION_HEADING));
        check.expect(chapter > 0 && section == chapter + 1, WORD_FILE,
                     QStringLiteral("the heading of the section"),
                     nameOfLevel(section) + QStringLiteral(" under ") + nameOfLevel(chapter));
    });
}

/// The quote in Word's own style of quotations
void quoteInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const qsizetype index = word.find(QString(rich::QUOTE));
        check.compare(WORD_FILE, QStringLiteral("the style of the quote"), QString(WORD_QUOTE),
                      index < 0 ? QStringLiteral("no quote")
                                : word.styleName(word.paragraphs().at(index).style));
    });
}

/// The page break of the chapter between the paragraph before it and the text after it
void pageBreakInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const QString text = word.text();
        const qsizetype before = text.indexOf(rich::BEFORE_PAGE_BREAK);
        // From the end of that paragraph to the next text: the ends of the paragraphs, with
        // the page break among them
        qsizetype next = before < 0 ? text.size() : before + rich::BEFORE_PAGE_BREAK.size();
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
        // The paragraph of the notes ends the first scene, the quote starts the second
        const qsizetype before = word.find(QString(rich::NOTED));
        const qsizetype after = word.find(QString(rich::QUOTE));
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
        const qsizetype before = word.find(QString(rich::BEFORE_LINE));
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
    const ProgramTour::Preparing front = ProgramTour::inWindow<ExportBookDialog>(
        [](const ExportBookDialog& exporting) { exporting.frontButton()->click(); });
    if (!folder.exportBook(check, book, EXPORT_DOCX, front)) {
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
    for (const QLatin1StringView first :
         {SampleBook::DEDICATION, rich::QUOTE, SampleBook::AFTERWORD}) {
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
    const ProgramTour::Preparing choose =
        ProgramTour::inWindow<ExportBookDialog>([&chosen](const ExportBookDialog& exporting) {
            exporting.commentsBox()->click();
            chosen = exporting.commentsBox()->isChecked();
        });
    if (!folder.exportBook(check, book, EXPORT_DOCX, choose)) {
        return;
    }
    std::optional<bool> shown;
    const ProgramTour::Preparing look =
        ProgramTour::inWindow<ExportBookDialog>([&shown](const ExportBookDialog& exporting) {
            shown = exporting.commentsBox()->isChecked();
        });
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
    if (!folder.exportBook(check, book, EXPORT_MARKDOWN)) {
        return;
    }
    QFile file(folder.file());
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    const int chapter = markdownLevel(lines, SampleBook::richChapterTitle());
    const int section = markdownLevel(lines, QString(rich::SECTION_HEADING));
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
    const ProgramTour::Preparing look = ProgramTour::inWindow<ExportArchiveDialog>(
        [&backups](const ExportArchiveDialog& archiving) {
            backups = archiving.backupsBox()->isChecked();
        });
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
    if (!folder.exportBook(check, book, EXPORT_ARCHIVE)) {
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

/// The project archive of the last export of @p folder as a newer version of Kalahari writes
/// it: the book in it of the next format (core::BookProject::FORMAT + 1)
void fromNewerVersion(const WritersFolder& folder) {
    const QHash<QString, QByteArray> entries = kalahari::test::zipEntries(folder.file());
    const QStringList names = entries.keys();
    const auto manifest = std::ranges::find_if(
        names, [](const QString& name) { return name.endsWith(QStringLiteral(".klh")); });
    REQUIRE(manifest != names.cend());
    QJsonObject book = QJsonDocument::fromJson(entries.value(*manifest)).object();
    book.insert(QStringLiteral("format"), kalahari::core::BookProject::FORMAT + 1);
    kalahari::test::writeZip(folder.file(), {{manifest->toUtf8(), QJsonDocument(book).toJson()}},
                             kalahari::test::ZipWriting::Into);
}

/// A project archive of a book of a newer version of Kalahari: the window of its import says
/// so, and the book does not come from it
void newerArchive(TaskCheck& check) {
    // A book imported would open in the window of the sample book, as the writer can set it
    const kalahari::test::ChangedSetting<std::string> sameWindow(
        kalahari::gui::DocumentCoordinator::OTHER_BOOK_KEY, "this");
    WritersFolder folder;
    const BookWindow book;
    const kalahari::core::ProjectManager& opened = book.window().book();
    const QFileInfo file(opened.getManifestPath());
    if (!folder.exportBook(check, book, EXPORT_ARCHIVE)) {
        return;
    }
    fromNewerVersion(folder);
    QString note;
    folder.run(check.tour(), book, QString::fromLatin1(IMPORT_ARCHIVE), IMPORT_ARCHIVE, {},
               ProgramTour::inWindow<ImportArchiveDialog>(
                   [&note](const ImportArchiveDialog& importing) {
                       note = importing.archiveNote();
                   }));
    check.expect(note.contains(QStringLiteral("newer version"), Qt::CaseInsensitive),
                 IMPORT_WINDOW, QStringLiteral("the note of the archive"),
                 note.isEmpty() ? QStringLiteral("none") : note);
    const bool same =
        opened.project() != nullptr && QFileInfo(opened.getManifestPath()) == file;
    check.expect(same, BOOK_WINDOW, QStringLiteral("the book of the window"),
                 QStringLiteral("the book of the archive"));
}

/// Whether @p mark of @p run is as @p expected says: its value, or a switch on
bool hasMark(const WordRun& run, const WordMark& expected) {
    if (!run.marks.contains(expected.mark)) {
        return false;
    }
    const QString value = run.marks.value(expected.mark);
    if (!expected.value.isEmpty()) {
        return value.compare(expected.value, Qt::CaseInsensitive) == 0;
    }
    return value != u"0" && value != u"false" && value != u"off" && value != u"none";
}

/// The letters of the chapter in Word with the formatting the writer gave them
void formattingInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        for (const WordMark& expected : WORD_MARKS) {
            const WordRun* run =
                word.run(QString(rich::FORMATTED), QString(expected.text),
                         QString(expected.after));
            const QString found = run == nullptr
                                      ? QStringLiteral("no such letters")
                                      : QStringList(run->marks.keys()).join(u' ');
            check.expect(run != nullptr && hasMark(*run, expected), WORD_FILE,
                         QStringLiteral(R"(%1 of "%2")").arg(expected.mark, expected.text),
                         found);
        }
    });
}

/// The link of the chapter a link of Word to its address
void linkInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        const WordRun* run = word.run(QString(rich::LINKED), QStringLiteral("link"));
        check.compare(WORD_FILE, QStringLiteral("the address of the link"),
                      QString(rich::ADDRESS),
                      run == nullptr ? QStringLiteral("no such letters") : run->link);
    });
}

/// Whether a run of the paragraph of @p word that starts with @p paragraph has @p reference
bool hasReference(const WordDocument& word, const QString& paragraph, const QString& reference) {
    const qsizetype index = word.find(paragraph);
    return index >= 0 && std::ranges::any_of(word.paragraphs().at(index).runs,
                                             [&reference](const WordRun& run) {
                                                 return run.marks.contains(reference);
                                             });
}

/// The footnote and the endnote of the chapter notes of Word: a reference in the text, the
/// text in the notes of the document
void notesInWord(TaskCheck& check) {
    inWord(check, [&check](const WordDocument& word) {
        QStringList notes;
        for (const WordParagraph& paragraph : word.notes()) {
            notes << paragraph.text.trimmed();
        }
        for (const auto& [reference, text] :
             {std::pair(QStringLiteral("footnoteReference"), QString(rich::FOOTNOTE)),
              std::pair(QStringLiteral("endnoteReference"), QString(rich::ENDNOTE))}) {
            check.expect(hasReference(word, QString(rich::NOTED), reference), WORD_FILE,
                         QStringLiteral("the ") + reference, QStringLiteral("none in the text"));
            check.expect(notes.contains(text), WORD_FILE, QStringLiteral("the note ") + text,
                         QStringLiteral("notes: ") + notes.join(QStringLiteral(" | ")));
        }
    });
}

/// The annotations of the chapter in Word, with Annotations as Word Comments chosen
/// (@p comments) or not: the comments of the document with their authors, or none
void commentsInWord(TaskCheck& check, bool comments) {
    WritersFolder folder;
    const BookWindow book;
    const ProgramTour::Preparing choose =
        ProgramTour::inWindow<ExportBookDialog>([comments](const ExportBookDialog& exporting) {
            exporting.commentsBox()->setChecked(comments);
        });
    if (!folder.exportBook(check, book, EXPORT_DOCX, choose)) {
        return;
    }
    const WordDocument word(folder.file());
    QStringList found;
    for (const WordComment& comment : word.comments()) {
        found << comment.author + QStringLiteral(": ") + comment.text;
    }
    const QString expected =
        QString(rich::COMMENT_AUTHOR) + QStringLiteral(": ") + rich::COMMENT.toString();
    check.expect(found.contains(expected) == comments, WORD_FILE, QStringLiteral("the comments"),
                 found.isEmpty() ? QStringLiteral("none") : found.join(QStringLiteral(" | ")));
}

/// The title, the author and the language of the book the properties of the Word document
/// and the language in which Word checks its spelling
void propertiesInWord(TaskCheck& check) {
    WritersFolder folder;
    const BookWindow book;
    const kalahari::core::ProjectBook& project = *book.window().book().book();
    if (!folder.exportBook(check, book, EXPORT_DOCX)) {
        return;
    }
    const WordDocument word(folder.file());
    check.compare(WORD_FILE, QStringLiteral("the title"), project.title,
                  word.property(QStringLiteral("title")));
    check.compare(WORD_FILE, QStringLiteral("the author"), project.author,
                  word.property(QStringLiteral("creator")));
    check.expect(word.language().startsWith(project.language, Qt::CaseInsensitive), WORD_FILE,
                 QStringLiteral("the language of the spelling of ") + project.language,
                 word.language());
}

/// The sample book exported to Markdown as the writer exports it; @p look reads its text
/// and the folder of the file
void inMarkdown(TaskCheck& check,
                const std::function<void(const QString& text, const QDir& folder)>& look) {
    WritersFolder folder;
    const BookWindow book;
    if (!folder.exportBook(check, book, EXPORT_MARKDOWN)) {
        return;
    }
    QFile file(folder.file());
    REQUIRE(file.open(QIODevice::ReadOnly));
    look(QString::fromUtf8(file.readAll()), QFileInfo(folder.file()).absoluteDir());
}

/// The letters of the chapter in Markdown with the formatting the writer gave them, as
/// GitHub's Markdown writes it
void formattingInMarkdown(TaskCheck& check) {
    inMarkdown(check, [&check](const QString& text, const QDir& /*folder*/) {
        for (const QLatin1StringView mark : MARKDOWN_MARKS) {
            check.expect(text.contains(mark), MARKDOWN_FILE, QString(mark),
                         QStringLiteral("not in the file"));
        }
    });
}

/// The footnote of the chapter in Markdown: its mark in the text ("[^1]"), its text after the
/// end of the text
void notesInMarkdown(TaskCheck& check) {
    inMarkdown(check, [&check](const QString& text, const QDir& /*folder*/) {
        static const QRegularExpression mark(QStringLiteral(R"(Note here\[\^([^\]]+)\])"));
        const QRegularExpressionMatch reference = mark.match(text);
        check.expect(reference.hasMatch(), MARKDOWN_FILE, QStringLiteral("the mark of the note"),
                     QStringLiteral(R"(none after "Note here")"));
        if (!reference.hasMatch()) {
            return;
        }
        const qsizetype note = text.indexOf(QStringLiteral("\n[^") + reference.captured(1) +
                                            QStringLiteral("]: "));
        const qsizetype end = text.lastIndexOf(SampleBook::PLAIN_PARAGRAPHS.back());
        check.expect(note > end && text.indexOf(u"first", note) > note, MARKDOWN_FILE,
                     QStringLiteral("the text of the note"),
                     note < 0 ? QStringLiteral("none") : text.mid(note, 40));
    });
}

/// The image of the chapter in Markdown: its alternative text and the path of its file,
/// which is beside the Markdown file
void imageInMarkdown(TaskCheck& check) {
    inMarkdown(check, [&check](const QString& text, const QDir& folder) {
        static const QRegularExpression image(QStringLiteral(R"(!\[Red square\]\(<?([^>)]+)>?\))"));
        const QRegularExpressionMatch match = image.match(text);
        check.expect(match.hasMatch(), MARKDOWN_FILE, QStringLiteral("the image Red square"),
                     QStringLiteral("not in the file"));
        if (match.hasMatch()) {
            check.expect(QFileInfo::exists(folder.filePath(match.captured(1))), MARKDOWN_FILE,
                         QStringLiteral("the file of the image"), match.captured(1));
        }
    });
}

/// The tasks of the files of other programs
QList<WriterTask> exchangeTasks() {
    const QString word = QStringLiteral("plan: PR #132 (DOCX)");
    const QString mockUp = QStringLiteral("mock-up: Export of the Book, part 2 (what goes to "
                                          "the file)");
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
        {.name = QStringLiteral("In Word the letters keep their formatting: bold, italic, "
                                "underlined, struck through, the indices, and their own "
                                "background, font, size, colour, small capitals and spacing"),
         .source = mockUp,
         .run = formattingInWord},
        {.name = QStringLiteral("In Word a link goes to its address"),
         .source = mockUp,
         .run = linkInWord},
        {.name = QStringLiteral("In Word the footnotes and the endnotes are notes of Word"),
         .source = mockUp,
         .run = notesInWord},
        {.name = QStringLiteral("With Annotations as Word Comments the annotations are comments "
                                "of Word, with their authors"),
         .source = mockUp,
         .run = [](TaskCheck& check) { commentsInWord(check, true); }},
        {.name = QStringLiteral("Without Annotations as Word Comments the Word document has no "
                                "annotations"),
         .source = mockUp,
         .run = [](TaskCheck& check) { commentsInWord(check, false); }},
        {.name = QStringLiteral("In Word the title, the author and the language of the book are "
                                "the properties of the document and its language of spelling"),
         .source = mockUp,
         .run = propertiesInWord},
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
        {.name = QStringLiteral("In Markdown the letters keep their formatting as GitHub's "
                                "Markdown writes it, a link as [text](address)"),
         .source = mockUp,
         .run = formattingInMarkdown},
        {.name = QStringLiteral("In Markdown a footnote is a mark in the text, its text after "
                                "the text"),
         .source = mockUp,
         .run = notesInMarkdown},
        {.name = QStringLiteral("In Markdown an image has its alternative text, its file beside "
                                "the Markdown file"),
         .source = mockUp,
         .run = imageInMarkdown},
        {.name = QStringLiteral("Include database backups is off in the window of the export of "
                                "a project archive"),
         .source = QStringLiteral("plan: PR #61"),
         .run = archiveWithoutBackups},
        {.name = QStringLiteral("A book imported from a project archive keeps its id"),
         .source = QStringLiteral("plan: PR #61"),
         .run = archiveKeepsId},
        {.name = QStringLiteral("The window of the import of a project archive of a newer "
                                "version of Kalahari says so, and the book does not come"),
         .source = QStringLiteral("plan: PR #61 (the window of the import of such an archive "
                                  "says what the window Book of a Newer Version says)"),
         .run = newerArchive},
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
