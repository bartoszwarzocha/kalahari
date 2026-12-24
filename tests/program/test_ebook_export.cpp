// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_ebook_export.cpp
/// @brief The writer's book goes to an e-book (EPUB) as the window of the export sets it: the
///        formatting of the letters, the links, the notes, the contents of the readers, the
///        look of the book's styles and the simple one, the font in the file, the cover, the
///        data of the book, its ISBN and its publisher, the images, each text on a page of its
///        own, the annotations left out, the text chosen and the Polish letters
///
/// The sources of the tasks: "mock-up" – the mock-up of the export of PDF, EPUB and printing:
/// the window of the export (part 1) and what goes to the file (part 3); "test list" – the
/// combined test list of 20.11, part 44 (what to check). Each task starts in a book window of
/// its own with the sample book, its chapter with every kind of element in front, and exports
/// into a folder of its own. The e-book is read as a reader of e-books reads it (EbookFile),
/// not by the program.

#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/ebook_file.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/writer_task.h"
#include "kalahari_tests/program/writers_folder.h"
#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLatin1StringView>
#include <QLineEdit>
#include <QList>
#include <QRadioButton>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QRegularExpressionMatchIterator>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QWidget>

#include <algorithm>
#include <array>
#include <functional>
#include <initializer_list>
#include <utility>

namespace {

using kalahari::gui::dialogs::ExportBookDialog;
using kalahari::test::BookWindow;
using kalahari::test::EbookElement;
using kalahari::test::EbookEntry;
using kalahari::test::EbookFile;
using kalahari::test::EbookItem;
using kalahari::test::EbookRun;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::TaskCheck;
using kalahari::test::WriterTask;
using kalahari::test::WritersFolder;

namespace rich = kalahari::test::rich;

/// The command of the export of an e-book, as its menu item runs it
constexpr const char* EXPORT_EPUB = "file.export.epub";

/// The file of the export and the window of the export, as a finding names them
constexpr QLatin1StringView EBOOK_FILE("EPUB file");
constexpr QLatin1StringView EXPORT_WINDOW("kalahari::gui::dialogs::ExportBookDialog");

/// An ISBN and its number in the identifier of an e-book (urn:isbn:), and a publisher
constexpr QLatin1StringView ISBN("978-0-306-40615-7");
constexpr QLatin1StringView ISBN_NUMBER("9780306406157");
constexpr QLatin1StringView PUBLISHER("Dunes");

/// That ISBN with a wrong check digit (its last digit, ISO 2108), and its number
constexpr QLatin1StringView WRONG_ISBN("978-0-306-40615-8");
constexpr QLatin1StringView WRONG_ISBN_NUMBER("9780306406158");

/// The tab of the cover and the data of an e-book and its button of another picture, as the
/// writer reads them, with "&" before the access key
constexpr QLatin1StringView COVER_TAB("Cover an&d Data");
constexpr QLatin1StringView OTHER_PICTURE("Other &Picture...");

/// The red of the red square (export_samples.h writeRedSquare())
constexpr int RED = 200;

/// Words with every Polish letter, which the writer writes
constexpr QStringView POLISH(u"Zażółć gęślą jaźń, ŻÓŁĆ GĘŚLĄ JAŹŃ.");

/// The families of fonts of CSS that name no font: the reader chooses it
constexpr std::array GENERIC_FONTS = {
    QLatin1StringView("serif"),   QLatin1StringView("sans-serif"),
    QLatin1StringView("monospace"), QLatin1StringView("cursive"),
    QLatin1StringView("fantasy"), QLatin1StringView("system-ui"),
};

/// What a reader of e-books shows of the file
using EbookLook = std::function<void(const EbookFile& ebook)>;

/// The writer's choices in the window of the export, made by @p choose
ProgramTour::Preparing choosing(std::function<void(ExportBookDialog& window)> choose) {
    return ProgramTour::inWindow<ExportBookDialog>(std::move(choose));
}

/// The book of @p book exported to an e-book as the writer exports it, the writer's
/// @p choices made in its window, then @p look in it: @p read reads the file
void exportEbook(TaskCheck& check, const BookWindow& book, const ProgramTour::Preparing& choices,
                 const EbookLook& read, const ProgramTour::Preparing& look = {}) {
    WritersFolder folder;
    if (folder.exportBook(check, book, EXPORT_EPUB, choices, look)) {
        read(EbookFile(folder.file()));
    }
}

/// The sample book exported to an e-book in a book window of its own, as exportEbook() does
void inEbook(TaskCheck& check, const ProgramTour::Preparing& choices, const EbookLook& read) {
    const BookWindow book;
    exportEbook(check, book, choices, read);
}

/// The letters of the pages of @p ebook, one after another
QString wholeText(const EbookFile& ebook) {
    QString text;
    for (qsizetype page = 0; page < ebook.pages().size(); ++page) {
        for (const EbookRun& run : ebook.runs(page)) {
            text += run.text;
        }
        text += u' ';
    }
    return text.simplified();
}

/// The elements around @p run, for a finding
QString elementsOf(const EbookRun& run) {
    if (run.text.isEmpty()) {
        return QStringLiteral("no such letters");
    }
    QStringList names;
    for (const EbookElement& element : run.elements) {
        const QString style = element.attributes.value(QStringLiteral("style"));
        names << (style.isEmpty() ? element.name : element.name + u'[' + style + u']');
    }
    return names.join(QStringLiteral(" > "));
}

/// A formatting of letters of the chapter with every kind of element, as an e-book has it:
/// an element around them, or a declaration of the style of one
struct EbookMark {
    QLatin1StringView text;      ///< The letters
    QLatin1StringView after;     ///< The letters right before them
    QLatin1StringView name;      ///< The formatting, for a finding
    QLatin1StringView elements;  ///< The elements that give it ("b|strong"); empty: none
    QLatin1StringView style;     ///< The declaration of a style that gives it, a pattern
};

/// The formatting the chapter gives its letters (export_samples.h richKml())
constexpr std::array EBOOK_MARKS = {
    EbookMark{.text = QLatin1StringView("bold"), .after = QLatin1StringView("Plain "),
              .name = QLatin1StringView("bold"), .elements = QLatin1StringView("b|strong"),
              .style = QLatin1StringView(R"(font-weight\s*:\s*(bold|[6-9]00))")},
    EbookMark{.text = QLatin1StringView("italic"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("italic"), .elements = QLatin1StringView("i|em"),
              .style = QLatin1StringView(R"(font-style\s*:\s*italic)")},
    EbookMark{.text = QLatin1StringView("under"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("underlined"), .elements = QLatin1StringView("u"),
              .style = QLatin1StringView(R"(text-decoration[^;]*underline)")},
    EbookMark{.text = QLatin1StringView("strike"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("struck through"),
              .elements = QLatin1StringView("s|del|strike"),
              .style = QLatin1StringView(R"(text-decoration[^;]*line-through)")},
    EbookMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("H"),
              .name = QLatin1StringView("a subscript"), .elements = QLatin1StringView("sub"),
              .style = QLatin1StringView(R"(vertical-align\s*:\s*sub)")},
    EbookMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("x"),
              .name = QLatin1StringView("a superscript"), .elements = QLatin1StringView("sup"),
              .style = QLatin1StringView(R"(vertical-align\s*:\s*super)")},
    EbookMark{.text = QLatin1StringView("marked"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("on its background"), .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(background(-color)?\s*:\s*#ffff00)")},
    EbookMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("in its colour"), .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(color\s*:\s*#aa0000)")},
    EbookMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("in its font"), .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(font-family\s*:[^;]*Georgia)")},
    EbookMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("in its size, relative to the reader's"),
              .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(font-size\s*:\s*[\d.]+\s*(em|rem|%))")},
    EbookMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("in small capitals"), .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(font-variant\s*:\s*small-caps)")},
    EbookMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
              .name = QLatin1StringView("with its spacing of letters"),
              .elements = QLatin1StringView(),
              .style = QLatin1StringView(R"(letter-spacing\s*:\s*[\d.]+)")},
};

/// Whether an element around @p run gives it the formatting @p mark
bool formattedAs(const EbookRun& run, const EbookMark& mark) {
    const QStringList names = QString(mark.elements).split(u'|', Qt::SkipEmptyParts);
    const QRegularExpression style(QString(mark.style), QRegularExpression::CaseInsensitiveOption);
    return std::ranges::any_of(run.elements, [&names, &style](const EbookElement& element) {
        return names.contains(element.name) ||
               style.match(element.attributes.value(QStringLiteral("style"))).hasMatch();
    });
}

/// The letters of the chapter in the e-book with the formatting the writer gave them
void formattingInEbook(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        const qsizetype page = ebook.pageWith(rich::FORMATTED);
        for (const EbookMark& mark : EBOOK_MARKS) {
            const EbookRun run = ebook.run(page, QString(mark.text), QString(mark.after));
            check.expect(formattedAs(run, mark), EBOOK_FILE,
                         QStringLiteral(R"("%1" %2)").arg(mark.text, mark.name), elementsOf(run));
        }
    });
}

/// The element @p name around @p run; null without one
const EbookElement* around(const EbookRun& run, const QString& name) {
    const auto found = std::ranges::find_if(
        run.elements, [&name](const EbookElement& element) { return element.name == name; });
    return found == run.elements.cend() ? nullptr : &*found;
}

/// The link of the chapter a link of the e-book to its address
void linkInEbook(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        const EbookRun run =
            ebook.run(ebook.pageWith(rich::LINKED), QStringLiteral("link"), QStringLiteral("a "));
        const EbookElement* link = around(run, QStringLiteral("a"));
        check.compare(EBOOK_FILE, QStringLiteral("the address of the link"), QString(rich::ADDRESS),
                      link == nullptr ? elementsOf(run)
                                      : link->attributes.value(QStringLiteral("href")));
    });
}

/// The id the reference to a note of page @p page of @p ebook right after the letters
/// @p after goes to (epub:type="noteref"); empty without one
QString noteAfter(const EbookFile& ebook, qsizetype page, const QString& after) {
    QString read;  // The letters of the runs before
    for (const EbookRun& run : ebook.runs(page)) {
        const EbookElement* link = around(run, QStringLiteral("a"));
        if (link != nullptr && read.endsWith(after) &&
            link->attributes.value(QStringLiteral("epub:type")).contains(u"noteref")) {
            return link->attributes.value(QStringLiteral("href")).section(u'#', 1);
        }
        read += run.text;
    }
    return {};
}

/// The text of page @p page of @p ebook in a note of the id @p id (epub:type "footnote",
/// "endnote" or "rearnote" around it, for the window of a note of a reader)
QString noteText(const EbookFile& ebook, qsizetype page, const QString& id) {
    QString text;
    for (const EbookRun& run : ebook.runs(page)) {
        const bool inNote = std::ranges::any_of(run.elements, [&id](const EbookElement& each) {
            return each.attributes.value(QStringLiteral("id")) == id;
        });
        const bool forReaders = std::ranges::any_of(run.elements, [](const EbookElement& each) {
            const QString type = each.attributes.value(QStringLiteral("epub:type"));
            return type == u"footnote" || type == u"endnote" || type == u"rearnote";
        });
        if (inNote && forReaders) {
            text += run.text;
        }
    }
    return text.simplified();
}

/// The footnote and the endnote of the chapter notes of the e-book: a reference in the text,
/// its text at the end of the chapter, as a note a reader shows in a window
void notesInEbook(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        const qsizetype page = ebook.pageWith(rich::NOTED);
        for (const auto& [after, text] :
             {std::pair(QString(rich::NOTED), QString(rich::FOOTNOTE)),
              std::pair(QStringLiteral("and an endnote"), QString(rich::ENDNOTE))}) {
            const QString id = noteAfter(ebook, page, after);
            check.expect(!id.isEmpty(), EBOOK_FILE,
                         QStringLiteral(R"(the reference to the note after "%1")").arg(after),
                         QStringLiteral("none"));
            const QString found = id.isEmpty() ? QString() : noteText(ebook, page, id);
            check.expect(found.contains(text), EBOOK_FILE,
                         QStringLiteral("the note ") + text + QStringLiteral(" at its chapter"),
                         found.isEmpty() ? QStringLiteral("none") : found);
        }
    });
}

/// The level of the entry of @p entries titled @p title; -1 without one
int levelOf(const QList<EbookEntry>& entries, const QString& title) {
    const auto found = std::ranges::find_if(
        entries, [&title](const EbookEntry& each) { return each.title == title; });
    return found == entries.cend() ? -1 : found->level;
}

/// The entries of @p entries with their levels, for a finding
QString entriesOf(const QList<EbookEntry>& entries) {
    QStringList all;
    for (const EbookEntry& each : entries) {
        all << QStringLiteral("%1 (%2)").arg(each.title).arg(each.level);
    }
    return all.isEmpty() ? QStringLiteral("none") : all.join(QStringLiteral(" | "));
}

/// The contents of the readers of EPUB 3 and of the older ones, though the book has no
/// element of its contents: the titles of the chapters, the heading of a chapter under it
void contentsInEbook(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        for (const auto& [readers, entries] :
             {std::pair(QStringLiteral("of EPUB 3"), ebook.contents()),
              std::pair(QStringLiteral("of the older readers"), ebook.olderContents())}) {
            const int chapter = levelOf(entries, SampleBook::richChapterTitle());
            const int section = levelOf(entries, QString(rich::SECTION_HEADING));
            const QString found = entriesOf(entries);
            check.expect(chapter >= 0 && levelOf(entries, SampleBook::plainChapterTitle()) >= 0,
                         EBOOK_FILE, QStringLiteral("the chapters in the contents ") + readers,
                         found);
            check.expect(chapter >= 0 && section == chapter + 1, EBOOK_FILE,
                         QStringLiteral("the heading under its chapter in the contents ") +
                             readers,
                         found);
        }
    });
}

/// What the styles of an e-book set of the letters and of the paragraphs
struct StylesOf {
    bool namedFont = false;     ///< A font by its name (not one the reader chooses)
    bool absoluteSize = false;  ///< A size of the letters in points, pixels or lengths
    bool relativeSize = false;  ///< A size of the letters relative to the reader's
    bool indents = false;       ///< Indents or margins of the paragraphs
};

/// Whether @p family is a family of CSS that names no font
bool isGeneric(const QString& family) {
    return std::ranges::any_of(GENERIC_FONTS, [&family](QLatin1StringView generic) {
        return family.compare(generic, Qt::CaseInsensitive) == 0;
    });
}

/// What @p styles (CSS) set
StylesOf stylesOf(const QString& styles) {
    static const QRegularExpression family(QStringLiteral(R"(font-family\s*:\s*([^;}]+))"));
    static const QRegularExpression absolute(
        QStringLiteral(R"(font-size\s*:\s*[\d.]+\s*(pt|px|pc|cm|mm|in)\b)"));
    static const QRegularExpression relative(
        QStringLiteral(R"(font-size\s*:\s*[\d.]+\s*(em|rem|%))"));
    static const QRegularExpression indents(QStringLiteral(R"((text-indent|margin[a-z-]*)\s*:)"));
    StylesOf found{.namedFont = false,
                   .absoluteSize = absolute.match(styles).hasMatch(),
                   .relativeSize = relative.match(styles).hasMatch(),
                   .indents = indents.match(styles).hasMatch()};
    for (QRegularExpressionMatchIterator it = family.globalMatch(styles); it.hasNext();) {
        // The first family of the list: the one the reader takes when it has it
        const QString first =
            it.next().captured(1).section(u',', 0, 0).trimmed().remove(u'"').remove(u'\'');
        found.namedFont = found.namedFont || !isGeneric(first);
    }
    return found;
}

/// What @p found sets, for a finding
QString settingsOf(const StylesOf& found) {
    return QStringLiteral("named font %1, absolute sizes %2, relative sizes %3, indents %4")
        .arg(found.namedFont)
        .arg(found.absoluteSize)
        .arg(found.relativeSize)
        .arg(found.indents);
}

/// The look of the book's styles: its font, sizes of letters relative to the reader's,
/// indents and spaces
void lookOfBookStyles(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) { window.bookStylesButton()->click(); };
    inEbook(check, choosing(choose), [&check](const EbookFile& ebook) {
        const StylesOf found = stylesOf(ebook.styles());
        check.expect(found.namedFont && found.relativeSize && !found.absoluteSize &&
                         found.indents,
                     EBOOK_FILE, QStringLiteral("the styles of the book in relative units"),
                     settingsOf(found));
    });
}

/// The simple look: the reader chooses the font and the size of the letters, the indents and
/// the spaces stay
void simpleLook(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) { window.simpleLookButton()->click(); };
    inEbook(check, choosing(choose), [&check](const EbookFile& ebook) {
        const StylesOf found = stylesOf(ebook.styles());
        check.expect(!found.namedFont && !found.absoluteSize && found.indents, EBOOK_FILE,
                     QStringLiteral("the simple styles, without font and size"),
                     settingsOf(found));
    });
}

/// The files of fonts of @p ebook
QStringList fontsOf(const EbookFile& ebook) {
    QStringList fonts;
    for (const EbookItem& item : ebook.items()) {
        if (item.mediaType.startsWith(u"font/") || item.mediaType.contains(u"font") ||
            item.mediaType.contains(u"opentype")) {
            fonts << item.path;
        }
    }
    return fonts;
}

/// The font of the text embedded with it chosen: in the file, or the window says why it is
/// not (its licence does not allow it, or the computer has not got it)
void fontEmbedded(TaskCheck& check) {
    const BookWindow book;
    QString result;
    const auto embed = [](ExportBookDialog& window) { window.embedFontBox()->setChecked(true); };
    // The writer exports, then reads the window
    const ProgramTour::Preparing read = choosing([&result](ExportBookDialog& window) {
        ProgramTour::accepting()(window);
        result = window.resultText();
    });
    exportEbook(check, book, choosing(embed), [&check, &result](const EbookFile& ebook) {
        const QStringList fonts = fontsOf(ebook);
        const bool said = result.contains(QStringLiteral("font"), Qt::CaseInsensitive);
        check.expect(fonts.isEmpty() == said, EBOOK_FILE, QStringLiteral("the font of the text"),
                     QStringLiteral("files of fonts: %1; the window: %2")
                         .arg(fonts.join(QStringLiteral(", ")), result));
    }, read);
}

/// Without the font embedded the file has no font
void fontNotEmbedded(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) { window.embedFontBox()->setChecked(false); };
    inEbook(check, choosing(choose), [&check](const EbookFile& ebook) {
        check.expect(fontsOf(ebook).isEmpty(), EBOOK_FILE, QStringLiteral("the files of fonts"),
                     fontsOf(ebook).join(QStringLiteral(", ")));
    });
}

/// The item of @p ebook that is its cover; null without one
const EbookItem* coverOf(const EbookFile& ebook) {
    const auto found = std::ranges::find_if(ebook.items(), [](const EbookItem& item) {
        return item.properties.split(u' ').contains(QStringLiteral("cover-image"));
    });
    return found == ebook.items().cend() ? nullptr : &*found;
}

/// No cover chosen: the e-book has none
void noCover(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) {
        QComboBox* covers = window.coverBox();
        covers->setCurrentIndex(
            covers->findData(static_cast<int>(ExportBookDialog::Cover::None)));
    };
    inEbook(check, choosing(choose), [&check](const EbookFile& ebook) {
        const EbookItem* cover = coverOf(ebook);
        check.expect(cover == nullptr, EBOOK_FILE, QStringLiteral("the cover"),
                     cover == nullptr ? QString() : cover->path);
    });
}

/// Another picture chosen as the cover with Other Picture...: the e-book has it as its cover
void otherPictureCover(TaskCheck& check) {
    const BookWindow book;
    const QString picture =
        QDir(book.window().book().imagesBaseFolder()).filePath(QStringLiteral("images/red.png"));
    // The button of the tab in the window of the export, the picture in the window of the
    // system that opens it
    const ProgramTour::Preparing other = choosing([](ExportBookDialog& window) {
        ProgramTour::pressing({COVER_TAB, OTHER_PICTURE})(window);
    });
    const ProgramTour::Preparing file = ProgramTour::choosingFile(picture);
    const auto choose = [&other, &file](QWidget& window) {
        other(window);
        file(window);
    };
    exportEbook(check, book, choose, [&check](const EbookFile& ebook) {
        const EbookItem* cover = coverOf(ebook);
        const QImage image =
            cover == nullptr ? QImage() : QImage::fromData(ebook.file(cover->path));
        const bool red = !image.isNull() &&
                         image.pixelColor(image.width() / 2, image.height() / 2).red() == RED;
        check.expect(red, EBOOK_FILE, QStringLiteral("the red square as the cover"),
                     cover == nullptr ? QStringLiteral("no cover") : cover->path);
    });
}

/// The title, the author and the language of the book the data of the e-book
void dataOfBook(TaskCheck& check) {
    const BookWindow book;
    const kalahari::core::ProjectBook& project = *book.window().book().book();
    exportEbook(check, book, {}, [&check, &project](const EbookFile& ebook) {
        for (const auto& [name, value] :
             {std::pair(QStringLiteral("title"), project.title),
              std::pair(QStringLiteral("creator"), project.author)}) {
            check.compare(EBOOK_FILE, QStringLiteral("its ") + name, value,
                          ebook.data(name).join(QStringLiteral(" | ")));
        }
        const QString language = ebook.data(QStringLiteral("language")).join(u'|');
        check.expect(language.startsWith(project.language, Qt::CaseInsensitive), EBOOK_FILE,
                     QStringLiteral("its language ") + project.language, language);
    });
}

/// An ISBN and a publisher typed in the window: the identifier and the publisher of the
/// e-book, and the next window shows them again
void isbnAndPublisher(TaskCheck& check) {
    const BookWindow book;
    const auto type = [](ExportBookDialog& window) {
        window.isbnField()->setText(ISBN);
        window.publisherField()->setText(PUBLISHER);
    };
    exportEbook(check, book, choosing(type), [&check, &book](const EbookFile& ebook) {
        const QString identifier = ebook.data(QStringLiteral("identifier")).join(u'|');
        check.expect(identifier.contains(ISBN_NUMBER), EBOOK_FILE,
                     QStringLiteral("the identifier of the ISBN"), identifier);
        check.compare(EBOOK_FILE, QStringLiteral("the publisher"), QString(PUBLISHER),
                      ebook.data(QStringLiteral("publisher")).join(u'|'));
        QString shown;
        const auto read = [&shown](ExportBookDialog& window) {
            shown = window.isbnField()->text() + QStringLiteral(", ") +
                    window.publisherField()->text();
        };
        exportEbook(check, book, choosing(read), [](const EbookFile& /*next*/) {});
        check.compare(EXPORT_WINDOW, QStringLiteral("the ISBN and the publisher kept"),
                      QString(ISBN) + QStringLiteral(", ") + PUBLISHER, shown);
    });
}

/// Without an ISBN two e-books of the book have the same identifier, of the book
void lastingIdentifier(TaskCheck& check) {
    const BookWindow book;
    const auto none = [](ExportBookDialog& window) { window.isbnField()->clear(); };
    exportEbook(check, book, choosing(none), [&check, &book, &none](const EbookFile& first) {
        const QString identifier = first.data(QStringLiteral("identifier")).join(u'|');
        exportEbook(check, book, choosing(none), [&check, &identifier](const EbookFile& next) {
            check.expect(!identifier.isEmpty(), EBOOK_FILE, QStringLiteral("the identifier"),
                         QStringLiteral("none"));
            check.compare(EBOOK_FILE, QStringLiteral("the identifier of the next e-book"),
                          identifier, next.data(QStringLiteral("identifier")).join(u'|'));
        });
    });
}

/// An ISBN with a wrong check digit typed in the window: the window says so, in place of what
/// it says of a right ISBN, and no e-book gets it as its identifier
void wrongIsbn(TaskCheck& check) {
    const BookWindow book;
    QString right;
    QString wrong;
    const auto type = [&right, &wrong](ExportBookDialog& window) {
        // The writer reads what the window says on its tab of the data
        ProgramTour::pressing({COVER_TAB})(window);
        window.isbnField()->setText(ISBN);
        right = window.bookDataNote();
        window.isbnField()->setText(WRONG_ISBN);
        wrong = window.bookDataNote();
    };
    WritersFolder folder;
    folder.run(check.tour(), book, QStringLiteral("a wrong ISBN"), EXPORT_EPUB, choosing(type));
    check.expect(wrong != right && wrong.contains(QStringLiteral("ISBN")), EXPORT_WINDOW,
                 QStringLiteral("what the window says of the wrong ISBN"), wrong);
    if (folder.exported()) {
        const QString identifier =
            EbookFile(folder.file()).data(QStringLiteral("identifier")).join(u'|');
        check.expect(!identifier.contains(WRONG_ISBN_NUMBER), EBOOK_FILE,
                     QStringLiteral("the identifier"), identifier);
    }
}

/// The chapters of the part under the part in the contents of the readers of EPUB 3 and of
/// the older ones, the chapter after the part beside it
void partInContents(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        for (const auto& [readers, entries] :
             {std::pair(QStringLiteral("of EPUB 3"), ebook.contents()),
              std::pair(QStringLiteral("of the older readers"), ebook.olderContents())}) {
            const int part = levelOf(entries, SampleBook::PART_TITLE);
            const int chapter = levelOf(entries, SampleBook::richChapterTitle());
            const int after = levelOf(entries, SampleBook::plainChapterTitle());
            const QString found = entriesOf(entries);
            check.expect(part >= 0 && chapter == part + 1, EBOOK_FILE,
                         QStringLiteral("the chapter of the part under it in the contents ") +
                             readers,
                         found);
            check.expect(part >= 0 && after == part, EBOOK_FILE,
                         QStringLiteral("the chapter after the part beside it in the "
                                        "contents ") +
                             readers,
                         found);
        }
    });
}

/// The image of the chapter in the e-book: its alternative text, its picture in the file
void imageInEbook(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        const qsizetype page = ebook.pageWith(rich::CAPTION);
        const QList<EbookElement> images = ebook.elements(page, u"img");
        const auto image = std::ranges::find_if(images, [](const EbookElement& each) {
            return each.attributes.value(QStringLiteral("alt")) == rich::IMAGE_TEXT;
        });
        check.expect(image != images.cend(), EBOOK_FILE,
                     QStringLiteral("the image ") + rich::IMAGE_TEXT, QStringLiteral("none"));
        if (image == images.cend()) {
            return;
        }
        const QString path = QDir::cleanPath(QFileInfo(ebook.pages().value(page)).path() + u'/' +
                                             image->attributes.value(QStringLiteral("src")));
        check.expect(!QImage::fromData(ebook.file(path)).isNull(), EBOOK_FILE,
                     QStringLiteral("the picture of the image in the file"), path);
    });
}

/// Each text on a page of its own in the order of reading
void eachTextOnItsPage(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        QList<qsizetype> pages;
        QStringList found;
        for (const QString& first :
             {QString(SampleBook::DEDICATION), SampleBook::richChapterTitle(),
              SampleBook::plainChapterTitle(), QString(SampleBook::AFTERWORD)}) {
            const qsizetype page = ebook.pageWith(first);
            found << QStringLiteral("%1: %2").arg(first).arg(page);
            if (page >= 0 && !pages.contains(page)) {
                pages << page;
            }
        }
        check.expect(pages.size() == found.size(), EBOOK_FILE,
                     QStringLiteral("a page of each text"), found.join(QStringLiteral(" | ")));
    });
}

/// The annotations of the chapter left out of the e-book: it has no comments
void noAnnotations(TaskCheck& check) {
    inEbook(check, {}, [&check](const EbookFile& ebook) {
        check.expect(!wholeText(ebook).contains(rich::COMMENT), EBOOK_FILE,
                     QStringLiteral("the annotation ") + rich::COMMENT.toString(),
                     QStringLiteral("in the text"));
    });
}

/// The text in front chosen in the window of the export: the e-book has its paragraphs and
/// none of the other texts
void textInFront(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    const auto front = [](ExportBookDialog& window) { window.frontButton()->click(); };
    exportEbook(check, book, choosing(front), [&check](const EbookFile& ebook) {
        const QString text = wholeText(ebook);
        QStringList missing;
        for (const QLatin1StringView paragraph : SampleBook::PLAIN_PARAGRAPHS) {
            if (!text.contains(paragraph)) {
                missing << paragraph;
            }
        }
        check.expect(missing.isEmpty(), EBOOK_FILE, QStringLiteral("the text in front"),
                     QStringLiteral("without: ") + missing.join(QStringLiteral(" | ")));
        QStringList others;
        for (const QLatin1StringView first :
             {SampleBook::DEDICATION, rich::QUOTE, SampleBook::AFTERWORD}) {
            if (text.contains(first)) {
                others << first;
            }
        }
        check.expect(others.isEmpty(), EBOOK_FILE, QStringLiteral("the other texts"),
                     QStringLiteral("with: ") + others.join(QStringLiteral(" | ")));
    });
}

/// The Polish letters the writer writes, not saved yet, in the e-book as written
void polishLetters(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    check.write(QStringLiteral("{Enter}") + POLISH.toString());
    exportEbook(check, book, {}, [&check](const EbookFile& ebook) {
        check.expect(wholeText(ebook).contains(POLISH), EBOOK_FILE,
                     QStringLiteral("the Polish letters ") + POLISH.toString(),
                     QStringLiteral("not in the file"));
    });
}

/// The tasks of the e-book
QList<WriterTask> ebookTasks() {
    const QString window = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 1 "
                                          "(the window of the export)");
    const QString file = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 3 "
                                        "(what goes to the file)");
    const QString list = QStringLiteral("test list of 20.11, part 44 (what to check)");
    return {
        {.name = QStringLiteral("In an e-book the letters keep their formatting: bold, italic, "
                                "underlined, struck through, the indices, their background, "
                                "font, size, colour, small capitals and spacing"),
         .source = file,
         .run = formattingInEbook},
        {.name = QStringLiteral("In an e-book a link goes to its address"),
         .source = file,
         .run = linkInEbook},
        {.name = QStringLiteral("In an e-book a footnote and an endnote are a reference in the "
                                "text and a note at the end of the chapter"),
         .source = file,
         .run = notesInEbook},
        {.name = QStringLiteral("An e-book has the contents of the readers, though the book has "
                                "none"),
         .source = window + QStringLiteral("; ") + file,
         .run = contentsInEbook},
        {.name = QStringLiteral("In the contents of an e-book the chapters of a part are under "
                                "the part"),
         .source = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 3 (the "
                                  "titles of the parts and the chapters go alike to the "
                                  "bookmarks of a PDF and to the contents of an e-reader) and "
                                  "part 4 (the bookmarks: the chapters under their part)"),
         .run = partInContents},
        {.name = QStringLiteral("The look of the book's styles has its font and its sizes "
                                "relative to the reader's"),
         .source = window + QStringLiteral("; ") + file,
         .run = lookOfBookStyles},
        {.name = QStringLiteral("The simple look leaves the font and the size to the reader, "
                                "the indents and the spaces stay"),
         .source = window + QStringLiteral("; ") + file,
         .run = simpleLook},
        {.name = QStringLiteral("With the font embedded the e-book has it, or the window says "
                                "why not"),
         .source = window,
         .run = fontEmbedded},
        {.name = QStringLiteral("Without the font embedded the e-book has no font"),
         .source = window,
         .run = fontNotEmbedded},
        {.name = QStringLiteral("Without a cover the e-book has none"),
         .source = window + QStringLiteral("; ") + list,
         .run = noCover},
        {.name = QStringLiteral("Another picture chosen with Other Picture... is the cover of "
                                "the e-book"),
         .source = window + QStringLiteral("; ") + list,
         .run = otherPictureCover},
        {.name = QStringLiteral("The title, the author and the language of the book are the "
                                "data of the e-book"),
         .source = window + QStringLiteral("; ") + file,
         .run = dataOfBook},
        {.name = QStringLiteral("The ISBN and the publisher are in the e-book, and the book "
                                "keeps them for the next export"),
         .source = window + QStringLiteral("; ") + list,
         .run = isbnAndPublisher},
        {.name = QStringLiteral("Without an ISBN the e-books of the book have its lasting "
                                "identifier"),
         .source = window,
         .run = lastingIdentifier},
        {.name = QStringLiteral("An ISBN with a wrong check digit: the window says so, and no "
                                "e-book gets it"),
         .source = QStringLiteral("ISO 2108: the check digit of an ISBN; RFC 3187: urn:isbn "
                                  "names an ISBN; test list of 20.11, part 34: a window "
                                  "describes a wrong number in words"),
         .run = wrongIsbn},
        {.name = QStringLiteral("In an e-book an image has its alternative text and its "
                                "picture in the file"),
         .source = window + QStringLiteral("; ") + file,
         .run = imageInEbook},
        {.name = QStringLiteral("In an e-book each text starts on a page of its own"),
         .source = window + QStringLiteral("; ") + file,
         .run = eachTextOnItsPage},
        {.name = QStringLiteral("An e-book has no annotations"),
         .source = window + QStringLiteral("; ") + file,
         .run = noAnnotations},
        {.name = QStringLiteral("The e-book of the text in front has its text and no other"),
         .source = window + QStringLiteral("; ") + list,
         .run = textInFront},
        {.name = QStringLiteral("The Polish letters the writer writes are in the e-book, "
                                "though the text is not saved"),
         .source = window + QStringLiteral("; ") + list,
         .run = polishLetters},
    };
}

}  // namespace

TEST_CASE("The writer's book goes to an e-book as the window of the export sets it",
          "[program][ebook-export]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("ebook_export"));
    kalahari::test::doTasks(tour, ebookTasks());
    tour.report();
}
