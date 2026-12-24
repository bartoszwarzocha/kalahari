// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_pdf_export.cpp
/// @brief The writer's book goes to a PDF file as the window of the export sets it: the
///        formatting of the letters, the bookmarks, the pages in pairs, the comments, the
///        links and the standard of each purpose, the shades of gray, the properties of the
///        file, the page numbers, the running heads, each text from a new page, the font of
///        the text, the notes, the text chosen and the Polish letters
///
/// The sources of the tasks: "mock-up" – the mock-up of the export of PDF, EPUB and printing:
/// the window of the export (part 1), what goes to the file (part 3) and how the files look
/// (part 4); "test list" – the combined test list of 20.11, part 44 (what to check). Each task
/// starts in a book window of its own with the sample book, its chapter with every kind of
/// element in front, and exports into a folder of its own. The PDF file is read as a reader
/// of PDF shows it (PdfFile, PDFium), not by the program.

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/pdf_file.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/writer_task.h"
#include "kalahari_tests/program/writers_folder.h"
#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QImage>
#include <QLatin1StringView>
#include <QList>
#include <QRadioButton>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>

namespace {

using kalahari::editor::PdfPurpose;
using kalahari::editor::RunningHead;
using kalahari::gui::dialogs::ExportBookDialog;
using kalahari::test::BookWindow;
using kalahari::test::PdfAnnotation;
using kalahari::test::PdfAnnotationKind;
using kalahari::test::PdfBookmark;
using kalahari::test::PdfFile;
using kalahari::test::PdfLetter;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::TaskCheck;
using kalahari::test::WriterTask;
using kalahari::test::WritersFolder;

namespace rich = kalahari::test::rich;

/// The command of the export of a PDF file, as its menu item runs it
constexpr const char* EXPORT_PDF = "file.export.pdf";

/// The file of the export, as a finding names it
constexpr QLatin1StringView PDF_FILE("PDF file");

/// Qt 6.8, the first that writes the standard of a print shop (PDF/X-4), the shades of gray
/// and the author of a PDF file: in a program of an older one the window of the export turns
/// those options off
constexpr int QT_6_8 = 0x060800;

/// The page of the book of the mock-up, A5 (Settings > Editor > Pages and Margins): the
/// chapter with every kind of element takes a few, with running heads on both sides
constexpr const char* PAGE_SIZE = "editor.page.size";
constexpr const char* BOOK_PAGE = "A5";

/// Where a line under letters and a line through them are, in parts of the height of the
/// letters over their baseline
constexpr double UNDER_FROM = -0.5;
constexpr double UNDER_TO = 0.15;
constexpr double THROUGH_FROM = 0.2;
constexpr double THROUGH_TO = 0.8;

/// The colour, the size and the spacing of letters, in points, the chapter gives "styled",
/// and how far the spacing measured may be from it
constexpr QLatin1StringView STYLED_COLOR("#aa0000");
constexpr double STYLED_SIZE = 14;
constexpr double STYLED_SPACING = 1;
constexpr double SPACING_ROOM = 0.25;

/// The most of the height of the capitals of their size small capitals have: they are about
/// as high as the small letters, some 0.7 of the capitals
constexpr double SMALL_CAPITALS = 0.85;

/// How far apart the baselines of the letters of one line may be, in points
constexpr double SAME_LINE = 1;

/// The width of a picture of a page, in pixels, and how far apart the red, the green and the
/// blue of a pixel of gray may be
constexpr int PICTURE_WIDTH = 300;
constexpr int GRAY_ROOM = 12;

/// Words with every Polish letter, which the writer writes
constexpr QStringView POLISH(u"Zażółć gęślą jaźń, ŻÓŁĆ GĘŚLĄ JAŹŃ.");

/// What a reader of PDF shows of the file
using PdfLook = std::function<void(const PdfFile& pdf)>;

/// The writer's choices in the window of the export, made by @p choose
ProgramTour::Preparing choosing(std::function<void(ExportBookDialog& window)> choose) {
    return ProgramTour::inWindow<ExportBookDialog>(std::move(choose));
}

/// The book of @p book exported to a PDF file as the writer exports it, the writer's
/// @p choices made in its window: @p look reads the file
void exportPdf(TaskCheck& check, const BookWindow& book, const ProgramTour::Preparing& choices,
               const PdfLook& look) {
    WritersFolder folder;
    if (folder.exportBook(check, book, EXPORT_PDF, choices)) {
        look(PdfFile(folder.file()));
    }
}

/// The sample book exported to a PDF file in a book window of its own, as exportPdf() does
void inPdf(TaskCheck& check, const ProgramTour::Preparing& choices, const PdfLook& look) {
    const BookWindow book;
    exportPdf(check, book, choices, look);
}

/// The text of every page of @p pdf, its lines and pages in one line of words
QString wholeText(const PdfFile& pdf) {
    QString text;
    for (int page = 0; page < pdf.pageCount(); ++page) {
        text += pdf.text(page) + u' ';
    }
    return text.simplified();
}

/// The page of @p pdf with the letters @p text; -1 without one
int pageOf(const PdfFile& pdf, const QString& text) {
    const QList<PdfLetter> letters = pdf.lettersOf(text);
    return letters.isEmpty() ? -1 : letters.constFirst().page;
}

/// The letters of the line at the top of page @p page of @p pdf (@p top), or at its bottom,
/// without the spaces
QString lineAt(const PdfFile& pdf, int page, bool top) {
    const QList<PdfLetter> letters = pdf.letters(page);
    if (letters.isEmpty()) {
        return {};
    }
    const auto lower = [](const PdfLetter& one, const PdfLetter& other) {
        return one.baseline < other.baseline;
    };
    const double edge = top ? std::ranges::max(letters, lower).baseline
                            : std::ranges::min(letters, lower).baseline;
    QString line;
    for (const PdfLetter& each : letters) {
        if (std::abs(each.baseline - edge) < SAME_LINE) {
            line += each.letter;
        }
    }
    return line;
}

/// Whether @p line is @p text, without its spaces, as a reader finds it (case aside)
bool sameLine(const QString& line, const QString& text) {
    return line.compare(QString(text).remove(u' '), Qt::CaseInsensitive) == 0;
}

/// Whether @p letters are there and each is drawn as @p drawn says
bool allOf(const QList<PdfLetter>& letters, const std::function<bool(const PdfLetter&)>& drawn) {
    return !letters.isEmpty() && std::ranges::all_of(letters, drawn);
}

/// The mean room between the letters of @p letters (of one line) beyond the widths of their
/// font, in points: their spacing of letters; 0 for fewer than two
double spacingOf(const QList<PdfLetter>& letters) {
    if (letters.size() < 2) {
        return 0;
    }
    double room = 0;
    for (qsizetype index = 1; index < letters.size(); ++index) {
        const PdfLetter& before = letters.at(index - 1);
        room += letters.at(index).start - before.start - before.advance;
    }
    return room / static_cast<double>(letters.size() - 1);
}

/// How @p letters are drawn, for a finding: the font, the size, the colour, the baseline and
/// the height of the first, and the spacing of them all
QString drawnAs(const QList<PdfLetter>& letters) {
    if (letters.isEmpty()) {
        return QStringLiteral("no such letters");
    }
    const PdfLetter& first = letters.constFirst();
    return QStringLiteral("%1, %2 pt, %3, baseline %4, height %5, spacing %6 pt")
        .arg(first.font)
        .arg(first.size)
        .arg(first.color.name())
        .arg(first.baseline)
        .arg(first.box.height())
        .arg(spacingOf(letters));
}

/// Whether letters are drawn as a formatting of letters is: @p letters of @p pdf, beside
/// @p plain, a letter of their line without formatting
using Drawn = bool (*)(const PdfFile& pdf, const QList<PdfLetter>& letters,
                       const PdfLetter& plain);

bool drawnBold(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters, const PdfLetter& plain) {
    return !plain.bold && allOf(letters, [](const PdfLetter& each) { return each.bold; });
}

bool drawnSlanted(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters,
                  const PdfLetter& plain) {
    return !plain.slanted && allOf(letters, [](const PdfLetter& each) { return each.slanted; });
}

bool underlined(const PdfFile& pdf, const QList<PdfLetter>& letters, const PdfLetter& /*plain*/) {
    return pdf.lined(letters, UNDER_FROM, UNDER_TO);
}

bool struckThrough(const PdfFile& pdf, const QList<PdfLetter>& letters,
                   const PdfLetter& /*plain*/) {
    return pdf.lined(letters, THROUGH_FROM, THROUGH_TO);
}

bool lowered(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters, const PdfLetter& plain) {
    return allOf(letters, [&plain](const PdfLetter& each) {
        return each.size < plain.size && each.baseline < plain.baseline;
    });
}

bool raised(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters, const PdfLetter& plain) {
    return allOf(letters, [&plain](const PdfLetter& each) {
        return each.size < plain.size && each.baseline > plain.baseline;
    });
}

bool inItsColor(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters,
                const PdfLetter& /*plain*/) {
    return allOf(letters, [](const PdfLetter& each) { return each.color.name() == STYLED_COLOR; });
}

bool spaced(const PdfFile& pdf, const QList<PdfLetter>& letters, const PdfLetter& /*plain*/) {
    // The letters of the paragraph before any formatting show what the measure gives unspaced
    const double unspaced = spacingOf(pdf.lettersOf(rich::FORMATTED));
    return letters.size() > 1 &&
           std::abs(spacingOf(letters) - unspaced - STYLED_SPACING) <= SPACING_ROOM;
}

bool onItsBackground(const PdfFile& pdf, const QList<PdfLetter>& letters,
                     const PdfLetter& plain) {
    return pdf.behind(letters).name() == rich::MARKED_BACKGROUND &&
           pdf.behind({plain}).name() != rich::MARKED_BACKGROUND;
}

bool smallCapitals(const PdfFile& /*pdf*/, const QList<PdfLetter>& letters,
                   const PdfLetter& plain) {
    // The plain letter is a capital: the capitals of the size of the letters are as much
    // higher as their size is greater
    const double capitals = plain.box.height() * STYLED_SIZE / plain.size;
    return allOf(letters, [capitals](const PdfLetter& each) {
        return each.box.height() < SMALL_CAPITALS * capitals;
    });
}

/// A formatting of letters of the chapter with every kind of element, as a reader of PDF
/// draws it
struct PdfMark {
    QLatin1StringView text;   ///< The letters
    QLatin1StringView after;  ///< The letters right before them
    QLatin1StringView name;   ///< The formatting, for a finding
    Drawn drawn = nullptr;    ///< Whether the letters are drawn so
};

/// The formatting the chapter gives its letters (export_samples.h richKml())
constexpr std::array PDF_MARKS = {
    PdfMark{.text = QLatin1StringView("bold"), .after = QLatin1StringView("Plain "),
            .name = QLatin1StringView("bold"), .drawn = drawnBold},
    PdfMark{.text = QLatin1StringView("italic"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("slanted"), .drawn = drawnSlanted},
    PdfMark{.text = QLatin1StringView("under"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("underlined"), .drawn = underlined},
    PdfMark{.text = QLatin1StringView("strike"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("struck through"), .drawn = struckThrough},
    PdfMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("H"),
            .name = QLatin1StringView("a subscript"), .drawn = lowered},
    PdfMark{.text = QLatin1StringView("2"), .after = QLatin1StringView("x"),
            .name = QLatin1StringView("a superscript"), .drawn = raised},
    PdfMark{.text = QLatin1StringView("marked"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("on its background"), .drawn = onItsBackground},
    PdfMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("in its colour"), .drawn = inItsColor},
    PdfMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("with its spacing of letters"), .drawn = spaced},
    PdfMark{.text = QLatin1StringView("styled"), .after = QLatin1StringView(", "),
            .name = QLatin1StringView("in small capitals"), .drawn = smallCapitals},
};

/// The letters of the chapter in the PDF file with the formatting the writer gave them
void formattingInPdf(TaskCheck& check) {
    inPdf(check, {}, [&check](const PdfFile& pdf) {
        // The capital the paragraph starts with, without formatting
        const QList<PdfLetter> start = pdf.lettersOf(rich::FORMATTED);
        check.expect(!start.isEmpty(), PDF_FILE, QStringLiteral("the paragraph of formatting"),
                     QStringLiteral("not in the file"));
        if (start.isEmpty()) {
            return;
        }
        for (const PdfMark& mark : PDF_MARKS) {
            const QList<PdfLetter> letters = pdf.lettersOf(mark.text, mark.after);
            check.expect(mark.drawn(pdf, letters, start.constFirst()), PDF_FILE,
                         QStringLiteral(R"("%1" %2)").arg(mark.text, mark.name),
                         drawnAs(letters) + QStringLiteral(", on ") +
                             pdf.behind(letters).name() + QStringLiteral("; plain: ") +
                             drawnAs(start));
        }
    });
}

/// The level of the bookmark of @p bookmarks titled @p title; -1 without one
int levelOf(const QList<PdfBookmark>& bookmarks, const QString& title) {
    const auto found = std::ranges::find_if(
        bookmarks, [&title](const PdfBookmark& each) { return each.title == title; });
    return found == bookmarks.cend() ? -1 : found->level;
}

/// The bookmarks of @p bookmarks with their levels, for a finding
QString bookmarksOf(const QList<PdfBookmark>& bookmarks) {
    QStringList all;
    for (const PdfBookmark& each : bookmarks) {
        all << QStringLiteral("%1 (%2)").arg(each.title).arg(each.level);
    }
    return all.isEmpty() ? QStringLiteral("none") : all.join(QStringLiteral(" | "));
}

/// The bookmarks of the part, of its chapter with every kind of element, of the heading of
/// that chapter and of the chapter after the part: each under the one it belongs to
void bookmarksInPdf(TaskCheck& check) {
    const auto bookmarks = [](ExportBookDialog& window) {
        window.bookmarksBox()->setChecked(true);
    };
    inPdf(check, choosing(bookmarks), [&check](const PdfFile& pdf) {
        const QList<PdfBookmark> all = pdf.bookmarks();
        const int part = levelOf(all, SampleBook::PART_TITLE);
        const int chapter = levelOf(all, SampleBook::richChapterTitle());
        const int section = levelOf(all, rich::SECTION_HEADING);
        const int after = levelOf(all, SampleBook::plainChapterTitle());
        const QString found = bookmarksOf(all);
        check.expect(part >= 0, PDF_FILE, QStringLiteral("the bookmark of the part"), found);
        check.expect(part >= 0 && chapter == part + 1, PDF_FILE,
                     QStringLiteral("the bookmark of its chapter under it"), found);
        check.expect(chapter >= 0 && section == chapter + 1, PDF_FILE,
                     QStringLiteral("the bookmark of the heading under its chapter"), found);
        check.expect(part >= 0 && after == part, PDF_FILE,
                     QStringLiteral("the bookmark of the chapter after the part beside it"),
                     found);
    });
}

/// The bookmarks of the dedication, before the part, and of the afterword, after the chapter
/// after the part: at the top, beside the part
void bookmarksBesideParts(TaskCheck& check) {
    const auto bookmarks = [](ExportBookDialog& window) {
        window.bookmarksBox()->setChecked(true);
    };
    inPdf(check, choosing(bookmarks), [&check](const PdfFile& pdf) {
        const QList<PdfBookmark> all = pdf.bookmarks();
        const QString found = bookmarksOf(all);
        const auto at = [&all](const QString& title) {
            return std::ranges::find(all, title, &PdfBookmark::title) - all.cbegin();
        };
        const qsizetype part = at(SampleBook::PART_TITLE);
        const qsizetype dedication = at(SampleBook::DEDICATION_TITLE);
        const qsizetype afterword = at(SampleBook::AFTERWORD_TITLE);
        const qsizetype after = at(SampleBook::plainChapterTitle());
        check.expect(dedication < part && part < all.size() &&
                         levelOf(all, SampleBook::DEDICATION_TITLE) == 0,
                     PDF_FILE, QStringLiteral("the bookmark of the dedication at the top, "
                                              "before the part"),
                     found);
        check.expect(afterword < all.size() && afterword > after &&
                         levelOf(all, SampleBook::AFTERWORD_TITLE) == 0,
                     PDF_FILE, QStringLiteral("the bookmark of the afterword at the top, after "
                                              "the chapters"),
                     found);
    });
}

/// Every letter of the book in the PDF file in a font that is in the file
void fontsInFile(TaskCheck& check) {
    inPdf(check, {}, [&check](const PdfFile& pdf) {
        QStringList outside;
        for (int page = 0; page < pdf.pageCount(); ++page) {
            for (const PdfLetter& each : pdf.letters(page)) {
                if (!each.embedded && !outside.contains(each.font)) {
                    outside << each.font;
                }
            }
        }
        check.expect(pdf.pageCount() > 0 && outside.isEmpty(), PDF_FILE,
                     QStringLiteral("the fonts of the letters in the file"),
                     QStringLiteral("not in it: ") + outside.join(QStringLiteral(", ")));
    });
}

/// Without bookmarks chosen the file has none
void noBookmarks(TaskCheck& check) {
    const auto noMarks = [](ExportBookDialog& window) {
        window.bookmarksBox()->setChecked(false);
    };
    inPdf(check, choosing(noMarks), [&check](const PdfFile& pdf) {
        check.expect(pdf.bookmarks().isEmpty(), PDF_FILE, QStringLiteral("the bookmarks"),
                     bookmarksOf(pdf.bookmarks()));
    });
}

/// With the pages in pairs chosen (@p pairs) a reader shows the first page alone and then the
/// left and the right page side by side (/PageLayout /TwoPageRight or /TwoColumnRight of the
/// catalog of the file); without them it does not
void pagesInPairs(TaskCheck& check, bool pairs) {
    const auto choose = [pairs](ExportBookDialog& window) {
        window.facingPagesBox()->setChecked(pairs);
    };
    inPdf(check, choosing(choose), [&check, pairs](const PdfFile& pdf) {
        static const QRegularExpression layout(
            QStringLiteral(R"(/PageLayout\s*/Two(Page|Column)Right)"));
        const QString catalog = QString::fromLatin1(pdf.catalog()).simplified();
        check.expect(layout.match(catalog).hasMatch() == pairs, PDF_FILE,
                     QStringLiteral("the pages in pairs, the first alone"), catalog);
    });
}

/// The annotations of @p pdf of the kind @p kind
QList<PdfAnnotation> annotationsOf(const PdfFile& pdf, PdfAnnotationKind kind) {
    QList<PdfAnnotation> found = pdf.annotations();
    found.removeIf([kind](const PdfAnnotation& each) { return each.kind != kind; });
    return found;
}

/// The comments of @p pdf as "author: text"
QStringList commentsOf(const PdfFile& pdf) {
    QStringList comments;
    for (const PdfAnnotation& each : annotationsOf(pdf, PdfAnnotationKind::Comment)) {
        comments << each.author + QStringLiteral(": ") + each.text;
    }
    return comments;
}

/// The links of @p pdf, for a finding: the address or the page each goes to
QString linksOf(const PdfFile& pdf) {
    QStringList links;
    for (const PdfAnnotation& each : annotationsOf(pdf, PdfAnnotationKind::Link)) {
        links << (each.address.isEmpty() ? QStringLiteral("page %1").arg(each.target + 1)
                                         : each.address);
    }
    return links.isEmpty() ? QStringLiteral("none") : links.join(QStringLiteral(" | "));
}

/// The annotations of the chapter with Annotations as PDF Comments chosen (@p comments): the
/// comments of the file with their authors, beside the text; without it no comments
void commentsInPdf(TaskCheck& check, bool comments) {
    const auto choose = [comments](ExportBookDialog& window) {
        window.pdfCommentsBox()->setChecked(comments);
    };
    inPdf(check, choosing(choose), [&check, comments](const PdfFile& pdf) {
        const QStringList found = commentsOf(pdf);
        const QString expected =
            QString(rich::COMMENT_AUTHOR) + QStringLiteral(": ") + rich::COMMENT.toString();
        check.expect(comments ? found.contains(expected) : found.isEmpty(), PDF_FILE,
                     QStringLiteral("the comments"),
                     found.isEmpty() ? QStringLiteral("none") : found.join(QStringLiteral(" | ")));
    });
}

/// The link of the chapter to its address and its cross-reference to the page of its
/// figure, links of @p pdf
void linksIn(TaskCheck& check, const PdfFile& pdf) {
    const QList<PdfAnnotation> links = annotationsOf(pdf, PdfAnnotationKind::Link);
    const int figure = pageOf(pdf, rich::CAPTION);
    check.expect(std::ranges::any_of(links,
                                     [](const PdfAnnotation& each) {
                                         return each.address == rich::ADDRESS;
                                     }),
                 PDF_FILE, QStringLiteral("the link to its address"), linksOf(pdf));
    check.expect(figure >= 0 && std::ranges::any_of(links,
                                                    [figure](const PdfAnnotation& each) {
                                                        return each.target == figure;
                                                    }),
                 PDF_FILE, QStringLiteral("the cross-reference to page %1, of the figure")
                               .arg(figure + 1),
                 linksOf(pdf));
}

/// The purpose @p purpose chosen in the window of the export
ProgramTour::Preparing forPurpose(PdfPurpose purpose) {
    return choosing([purpose](ExportBookDialog& window) {
        window.purposeButton(purpose)->click();
    });
}

/// A PDF file for reading: its links work
void forReading(TaskCheck& check) {
    inPdf(check, forPurpose(PdfPurpose::Reading),
          [&check](const PdfFile& pdf) { linksIn(check, pdf); });
}

/// A PDF file for an archive: PDF/A-1b, as the data of the file (XMP) say, its links working
void forArchive(TaskCheck& check) {
    inPdf(check, forPurpose(PdfPurpose::Archive), [&check](const PdfFile& pdf) {
        static const QRegularExpression part(QStringLiteral(R"(pdfaid:part\W+1\b)"));
        static const QRegularExpression level(QStringLiteral(R"(pdfaid:conformance\W+B\b)"));
        const QString data = pdf.xmp();
        check.expect(part.match(data).hasMatch() && level.match(data).hasMatch(), PDF_FILE,
                     QStringLiteral("PDF/A-1b in the data of the file"),
                     data.isEmpty() ? QStringLiteral("no data") : data.simplified());
        linksIn(check, pdf);
    });
}

/// A PDF file for a print shop: PDF/X-4, as the data of the file say, without links and
/// without comments, though the writer chose them
void forPrintShop(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) {
        window.pdfCommentsBox()->setChecked(true);
        window.purposeButton(PdfPurpose::PrintShop)->click();
    };
    inPdf(check, choosing(choose), [&check](const PdfFile& pdf) {
        static const QRegularExpression standard(
            QStringLiteral(R"(GTS_PDFXVersion\W+PDF/X-4)"));
        const QString data = pdf.xmp();
        check.expect(standard.match(data).hasMatch(), PDF_FILE,
                     QStringLiteral("PDF/X-4 in the data of the file"),
                     data.isEmpty() ? QStringLiteral("no data") : data.simplified());
        check.expect(annotationsOf(pdf, PdfAnnotationKind::Link).isEmpty(), PDF_FILE,
                     QStringLiteral("the links"), linksOf(pdf));
        check.expect(commentsOf(pdf).isEmpty(), PDF_FILE, QStringLiteral("the comments"),
                     commentsOf(pdf).join(QStringLiteral(" | ")));
    });
}

/// The pixels of @p picture in colour, and those drawn (not white)
struct Pixels {
    int colored = 0;  ///< In colour
    int drawn = 0;    ///< Not white
};

/// The pixels of @p picture
Pixels pixelsOf(const QImage& picture) {
    Pixels pixels;
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x) {
            const QColor color = picture.pixelColor(x, y);
            const int most = std::max({color.red(), color.green(), color.blue()});
            const int least = std::min({color.red(), color.green(), color.blue()});
            pixels.colored += most - least > GRAY_ROOM ? 1 : 0;
            pixels.drawn += least < 255 - GRAY_ROOM ? 1 : 0;
        }
    }
    return pixels;
}

/// The page of the picture of the chapter (a red square) in colour, and in shades of gray
/// with them chosen: drawn, without colour
void inShadesOfGray(TaskCheck& check) {
    const BookWindow book;
    const auto gray = [](bool shades) {
        return choosing([shades](ExportBookDialog& window) {
            window.grayscaleBox()->setChecked(shades);
        });
    };
    exportPdf(check, book, gray(false), [&check, &book, &gray](const PdfFile& colored) {
        const int page = pageOf(colored, rich::CAPTION);
        check.expect(page >= 0 && pixelsOf(colored.picture(page, PICTURE_WIDTH)).colored > 0,
                     PDF_FILE, QStringLiteral("the red square in colour"),
                     QStringLiteral("no colour on page %1").arg(page + 1));
        exportPdf(check, book, gray(true), [&check, page](const PdfFile& grayed) {
            const Pixels pixels = pixelsOf(grayed.picture(std::max(page, 0), PICTURE_WIDTH));
            check.expect(pixels.drawn > 0 && pixels.colored == 0, PDF_FILE,
                         QStringLiteral("the page of the red square in shades of gray"),
                         QStringLiteral("%1 pixels in colour, %2 drawn")
                             .arg(pixels.colored)
                             .arg(pixels.drawn));
        });
    });
}

/// The title and the language of the book the properties of the PDF file
void propertiesInPdf(TaskCheck& check) {
    const BookWindow book;
    const kalahari::core::ProjectBook& project = *book.window().book().book();
    exportPdf(check, book, {}, [&check, &project](const PdfFile& pdf) {
        check.compare(PDF_FILE, QStringLiteral("the title"), project.title,
                      pdf.property("Title"));
        check.expect(pdf.language().startsWith(project.language, Qt::CaseInsensitive),
                     PDF_FILE, QStringLiteral("the language ") + project.language,
                     pdf.language());
    });
}

/// The author of the book a property of the PDF file
void authorInPdf(TaskCheck& check) {
    const BookWindow book;
    const kalahari::core::ProjectBook& project = *book.window().book().book();
    exportPdf(check, book, {}, [&check, &project](const PdfFile& pdf) {
        check.compare(PDF_FILE, QStringLiteral("the author"), project.author,
                      pdf.property("Author"));
    });
}

/// With page numbers chosen (@p numbers) the pages of the chapters have their numbers at their
/// bottom; without them they have none
void pageNumbers(TaskCheck& check, bool numbers) {
    const auto choose = [numbers](ExportBookDialog& window) {
        window.pageNumbersBox()->setChecked(numbers);
    };
    inPdf(check, choosing(choose), [&check, numbers](const PdfFile& pdf) {
        for (const QString& title :
             {SampleBook::richChapterTitle(), SampleBook::plainChapterTitle()}) {
            const int page = pageOf(pdf, title);
            const QString bottom = page < 0 ? QString() : lineAt(pdf, page, false);
            check.expect(page >= 0 && (bottom == QString::number(page + 1)) == numbers,
                         PDF_FILE, QStringLiteral("the number at the bottom of the page of ") +
                                       title,
                         page < 0 ? QStringLiteral("no such page") : bottom);
        }
    });
}

/// The running head @p head chosen in the window of the export
void chooseHead(const ExportBookDialog& window, RunningHead head) {
    QComboBox* heads = window.runningHeadBox();
    heads->setCurrentIndex(heads->findData(static_cast<int>(head)));
}

/// With each text from a new page chosen and no running head, the first line of the
/// dedication and the titles of the chapters are at the top of their pages
void textsFromNewPages(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) {
        window.newPageBox()->setChecked(true);
        chooseHead(window, RunningHead::None);
    };
    inPdf(check, choosing(choose), [&check](const PdfFile& pdf) {
        for (const QString& first : {QString(SampleBook::DEDICATION),
                                     SampleBook::richChapterTitle(),
                                     SampleBook::plainChapterTitle()}) {
            const int page = pageOf(pdf, first);
            const QString top = page < 0 ? QString() : lineAt(pdf, page, true);
            check.expect(page >= 0 && sameLine(top, first), PDF_FILE,
                         QStringLiteral("the top of the page of ") + first,
                         page < 0 ? QStringLiteral("no such page") : top);
        }
    });
}

/// Without each text from a new page the chapter after the part goes on on the page of the
/// text before it
void textsOnTheSamePage(TaskCheck& check) {
    const auto choose = [](ExportBookDialog& window) {
        window.newPageBox()->setChecked(false);
        chooseHead(window, RunningHead::None);
    };
    inPdf(check, choosing(choose), [&check](const PdfFile& pdf) {
        const QString title = SampleBook::plainChapterTitle();
        const int page = pageOf(pdf, title);
        const QString top = page < 0 ? QString() : lineAt(pdf, page, true);
        check.expect(page >= 0 && !sameLine(top, title), PDF_FILE,
                     QStringLiteral("the text before ") + title,
                     page < 0 ? QStringLiteral("no such page")
                              : QStringLiteral("none: the page starts with it"));
    });
}

/// The lines of page @p page of @p with that the same page of @p without has not: what an
/// option of @p with adds there
QStringList addedLines(const PdfFile& with, const PdfFile& without, int page) {
    QStringList lines = with.text(page).split(u'\n', Qt::SkipEmptyParts);
    for (const QString& line : without.text(page).split(u'\n', Qt::SkipEmptyParts)) {
        lines.removeOne(line);
    }
    return lines;
}

/// The running heads of a choice of the window: of the left pages and of the right ones
struct Heads {
    RunningHead head;  ///< The choice
    QString left;      ///< The running head of the left pages
    QString right;     ///< The running head of the right pages
};

/// The running head of page @p page (from 0: page 1 is a right one) of @p heads
const QString& headOf(const Heads& heads, int page) {
    return page % 2 == 0 ? heads.right : heads.left;
}

/// The chapter in front exported on the pages of the book (A5) with running heads @p heads,
/// and without them: its first page without one, each other page with the one of its side
void runningHeads(TaskCheck& check,
                  const std::function<Heads(const kalahari::core::ProjectBook& project)>& of) {
    const kalahari::test::ChangedSetting<std::string> page(PAGE_SIZE, BOOK_PAGE);
    const BookWindow book;
    const Heads heads = of(*book.window().book().book());
    const auto front = [](RunningHead head) {
        return choosing([head](ExportBookDialog& window) {
            window.frontButton()->click();
            chooseHead(window, head);
        });
    };
    exportPdf(check, book, front(RunningHead::None),
              [&check, &book, &heads, &front](const PdfFile& without) {
        exportPdf(check, book, front(heads.head), [&check, &heads, &without](const PdfFile& with) {
            check.expect(with.pageCount() == without.pageCount() && with.pageCount() > 2,
                         PDF_FILE, QStringLiteral("pages of the chapter on both sides"),
                         QStringLiteral("%1 pages, %2 without the running heads")
                             .arg(with.pageCount())
                             .arg(without.pageCount()));
            const int first = pageOf(without, SampleBook::richChapterTitle());
            for (int index = 0; index < std::min(with.pageCount(), without.pageCount());
                 ++index) {
                const QString expected = index <= first ? QString() : headOf(heads, index);
                const QString added = addedLines(with, without, index).join(u'|');
                check.expect(added.compare(expected, Qt::CaseInsensitive) == 0, PDF_FILE,
                             QStringLiteral("the running head of page %1: %2")
                                 .arg(index + 1)
                                 .arg(expected.isEmpty() ? QStringLiteral("none") : expected),
                             added.isEmpty() ? QStringLiteral("none") : added);
            }
        });
    });
}

/// The book exported on the pages of the book (A5) with the author and the title as running
/// heads, and without them: the title page and the first pages of the texts without one
void noHeadsOnFirstPages(TaskCheck& check) {
    const kalahari::test::ChangedSetting<std::string> page(PAGE_SIZE, BOOK_PAGE);
    const BookWindow book;
    const QString title = book.window().book().book()->title;
    const auto heads = [](RunningHead head) {
        return choosing([head](ExportBookDialog& window) { chooseHead(window, head); });
    };
    exportPdf(check, book, heads(RunningHead::None),
              [&check, &book, &heads, &title](const PdfFile& without) {
        exportPdf(check, book, heads(RunningHead::AuthorAndTitle),
                  [&check, &title, &without](const PdfFile& with) {
            for (const QString& first :
                 {title, QString(SampleBook::DEDICATION), QString(SampleBook::PART_TITLE),
                  SampleBook::richChapterTitle(), SampleBook::plainChapterTitle()}) {
                const int index = pageOf(without, first);
                const QStringList added =
                    index < 0 ? QStringList() : addedLines(with, without, index);
                check.expect(index >= 0 && added.isEmpty(), PDF_FILE,
                             QStringLiteral("no running head on the page of ") + first,
                             index < 0 ? QStringLiteral("no such page")
                                       : added.join(QStringLiteral(" | ")));
            }
        });
    });
}

/// A font of @p fonts (the list of the window) the computer has, other than the font of
/// @p letters: its family; empty without one
QString otherFont(const QComboBox& fonts, const QList<PdfLetter>& letters) {
    const QString drawn = letters.isEmpty() ? QString() : letters.constFirst().font;
    const QStringList families = QFontDatabase::families();
    for (int index = 1; index < fonts.count(); ++index) {
        const QString family = fonts.itemData(index).toString();
        const QString name = PdfFile::fontName(family);
        if (families.contains(family) && !name.isEmpty() && !drawn.contains(name)) {
            return family;
        }
    }
    return {};
}

/// Another font of the text chosen in the window: the letters of the text in it
void fontOfText(TaskCheck& check) {
    const BookWindow book;
    const QString paragraph = SampleBook::PLAIN_PARAGRAPHS[0];
    exportPdf(check, book, {}, [&check, &book, &paragraph](const PdfFile& before) {
        QString family;
        const auto choose = [&family, &before, &paragraph](ExportBookDialog& window) {
            family = otherFont(*window.fontBox(), before.lettersOf(paragraph));
            window.fontBox()->setCurrentIndex(window.fontBox()->findData(family));
        };
        const auto look = [&check, &family, &paragraph](const PdfFile& pdf) {
            const QList<PdfLetter> letters = pdf.lettersOf(paragraph);
            const QString name = PdfFile::fontName(family);
            check.expect(!family.isEmpty() &&
                             allOf(letters,
                                   [&name](const PdfLetter& each) {
                                       return each.font.contains(name);
                                   }),
                         PDF_FILE, QStringLiteral("the font %1 (%2)").arg(family, name),
                         drawnAs(letters));
        };
        exportPdf(check, book, choosing(choose), look);
    });
}

/// Whether @p later is drawn after @p earlier, as the pages are read
bool readAfter(const PdfLetter& later, const PdfLetter& earlier) {
    return later.page > earlier.page ||
           (later.page == earlier.page && later.baseline < earlier.baseline);
}

/// The footnote of the chapter at the bottom of the page of its mark, under the text, only
/// the page number lower
void footnoteAtBottom(TaskCheck& check) {
    inPdf(check, {}, [&check](const PdfFile& pdf) {
        const QList<PdfLetter> mark = pdf.lettersOf(rich::NOTED);
        const QList<PdfLetter> note = pdf.lettersOf(rich::FOOTNOTE);
        const bool samePage = !mark.isEmpty() && !note.isEmpty() &&
                              mark.constFirst().page == note.constFirst().page;
        check.expect(samePage, PDF_FILE, QStringLiteral("the footnote on the page of its mark"),
                     drawnAs(note));
        if (!samePage) {
            return;
        }
        const double baseline = note.constFirst().baseline;
        const QList<PdfLetter> page = pdf.letters(note.constFirst().page);
        const bool lowest = std::ranges::none_of(page, [baseline](const PdfLetter& each) {
            return each.baseline < baseline - SAME_LINE && !each.letter.isDigit();
        });
        check.expect(lowest, PDF_FILE, QStringLiteral("the footnote at the bottom of the page"),
                     QStringLiteral("text under it: ") +
                         lineAt(pdf, note.constFirst().page, false));
    });
}

/// The endnote of the chapter after its text
void endnoteAfterText(TaskCheck& check) {
    inPdf(check, {}, [&check](const PdfFile& pdf) {
        const QList<PdfLetter> last = pdf.lettersOf(rich::BEFORE_LINE);
        const QList<PdfLetter> note = pdf.lettersOf(rich::ENDNOTE);
        check.expect(!last.isEmpty() && !note.isEmpty() &&
                         readAfter(note.constFirst(), last.constFirst()),
                     PDF_FILE, QStringLiteral("the endnote after the text"),
                     drawnAs(note) + QStringLiteral(" on page %1")
                                         .arg(note.isEmpty() ? 0 : note.constFirst().page + 1));
    });
}

/// The text in front chosen in the window of the export: the PDF file has its paragraphs and
/// none of the other texts
void textInFront(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    const auto front = [](ExportBookDialog& window) { window.frontButton()->click(); };
    exportPdf(check, book, choosing(front), [&check](const PdfFile& pdf) {
        const QString text = wholeText(pdf);
        QStringList missing;
        for (const QLatin1StringView paragraph : SampleBook::PLAIN_PARAGRAPHS) {
            if (!text.contains(paragraph)) {
                missing << paragraph;
            }
        }
        check.expect(missing.isEmpty(), PDF_FILE, QStringLiteral("the text in front"),
                     QStringLiteral("without: ") + missing.join(QStringLiteral(" | ")));
        QStringList others;
        for (const QLatin1StringView first :
             {SampleBook::DEDICATION, rich::QUOTE, SampleBook::AFTERWORD}) {
            if (text.contains(first)) {
                others << first;
            }
        }
        check.expect(others.isEmpty(), PDF_FILE, QStringLiteral("the other texts"),
                     QStringLiteral("with: ") + others.join(QStringLiteral(" | ")));
    });
}

/// The Polish letters the writer writes, not saved yet, in the PDF file as written
void polishLetters(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    check.write(QStringLiteral("{Enter}") + POLISH.toString());
    exportPdf(check, book, {}, [&check](const PdfFile& pdf) {
        check.expect(wholeText(pdf).contains(POLISH), PDF_FILE,
                     QStringLiteral("the Polish letters ") + POLISH.toString(),
                     QStringLiteral("not in the file"));
    });
}

/// The tasks of the PDF file
QList<WriterTask> pdfTasks() {
    const QString window = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 1 "
                                          "(the window of the export)");
    const QString file = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 3 "
                                        "(what goes to the file)");
    const QString picture = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 4 "
                                           "(the PDF file in a reader: its bookmarks)");
    const QString list = QStringLiteral("test list of 20.11, part 44 (what to check)");
    return {
        {.name = QStringLiteral("In a PDF file the letters keep their formatting: bold, "
                                "italic, underlined, struck through, the indices, their "
                                "background, their colour, small capitals and their spacing"),
         .source = file,
         .run = formattingInPdf},
        {.name = QStringLiteral("In a PDF file every letter is in a font that is in the file"),
         .source = QStringLiteral("mock-up: Export of PDF, EPUB and Printing, part 1 (the "
                                  "tab PDF: the fonts are in the file, so it looks the same "
                                  "everywhere)"),
         .run = fontsInFile},
        {.name = QStringLiteral("The bookmarks of a PDF file have the titles of the parts, the "
                                "chapters and the headings, each under the one it belongs to"),
         .source = picture,
         .run = bookmarksInPdf},
        {.name = QStringLiteral("The bookmarks of a PDF file lead also to the dedication and "
                                "the afterword, at the top beside the parts"),
         .source = picture,
         .run = bookmarksBesideParts},
        {.name = QStringLiteral("Without bookmarks chosen a PDF file has none"),
         .source = window,
         .run = noBookmarks},
        {.name = QStringLiteral("With the pages in pairs a reader shows the first page alone, "
                                "then the left and the right one side by side"),
         .source = window,
         .run = [](TaskCheck& check) { pagesInPairs(check, true); }},
        {.name = QStringLiteral("Without the pages in pairs a reader shows the pages one by "
                                "one"),
         .source = window,
         .run = [](TaskCheck& check) { pagesInPairs(check, false); }},
        {.name = QStringLiteral("With Annotations as PDF Comments the annotations are comments "
                                "of the PDF file, with their authors"),
         .source = window,
         .run = [](TaskCheck& check) { commentsInPdf(check, true); }},
        {.name = QStringLiteral("Without Annotations as PDF Comments the PDF file has no "
                                "comments"),
         .source = window,
         .run = [](TaskCheck& check) { commentsInPdf(check, false); }},
        {.name = QStringLiteral("In a PDF file for reading the links and the cross-references "
                                "work"),
         .source = file,
         .run = forReading},
        {.name = QStringLiteral("A PDF file for an archive is PDF/A-1b, its links working"),
         .source = window + QStringLiteral("; ") + file,
         .run = forArchive},
        {.name = QStringLiteral("A PDF file for a print shop is PDF/X-4, without links and "
                                "comments"),
         .source = window + QStringLiteral("; ") + file,
         .run = forPrintShop,
         .needsQt = QT_6_8},
        {.name = QStringLiteral("In shades of gray a PDF file has no colour"),
         .source = window,
         .run = inShadesOfGray,
         .needsQt = QT_6_8},
        {.name = QStringLiteral("The title and the language of the book are the properties of "
                                "the PDF file"),
         .source = window,
         .run = propertiesInPdf},
        {.name = QStringLiteral("The author of the book is a property of the PDF file"),
         .source = window,
         .run = authorInPdf,
         .needsQt = QT_6_8},
        {.name = QStringLiteral("With page numbers the pages of the chapters have their numbers "
                                "at the bottom"),
         .source = window,
         .run = [](TaskCheck& check) { pageNumbers(check, true); }},
        {.name = QStringLiteral("Without page numbers the pages have none"),
         .source = window,
         .run = [](TaskCheck& check) { pageNumbers(check, false); }},
        {.name = QStringLiteral("With each text from a new page each text starts at the top of "
                                "a page"),
         .source = window,
         .run = textsFromNewPages},
        {.name = QStringLiteral("Without each text from a new page a text goes on on the page "
                                "of the text before it"),
         .source = window,
         .run = textsOnTheSamePage},
        {.name = QStringLiteral("The running head Author on the left, book title on the right "
                                "is at the top of the pages of a chapter after its first"),
         .source = window + QStringLiteral("; ") + list,
         .run = [](TaskCheck& check) {
             runningHeads(check, [](const kalahari::core::ProjectBook& project) {
                 return Heads{.head = RunningHead::AuthorAndTitle,
                              .left = project.author,
                              .right = project.title};
             });
         }},
        {.name = QStringLiteral("The running head Book title on the left, chapter on the right "
                                "is at the top of the pages of a chapter after its first"),
         .source = window + QStringLiteral("; ") + list,
         .run = [](TaskCheck& check) {
             runningHeads(check, [](const kalahari::core::ProjectBook& project) {
                 return Heads{.head = RunningHead::TitleAndChapter,
                              .left = project.title,
                              .right = SampleBook::richChapterTitle()};
             });
         }},
        {.name = QStringLiteral("The running head Chapter title on both pages is at the top of "
                                "the pages of a chapter after its first"),
         .source = window + QStringLiteral("; ") + list,
         .run = [](TaskCheck& check) {
             runningHeads(check, [](const kalahari::core::ProjectBook& /*project*/) {
                 return Heads{.head = RunningHead::Chapter,
                              .left = SampleBook::richChapterTitle(),
                              .right = SampleBook::richChapterTitle()};
             });
         }},
        {.name = QStringLiteral("The title page and the first pages of the texts have no "
                                "running head"),
         .source = window,
         .run = noHeadsOnFirstPages},
        {.name = QStringLiteral("The font of the text chosen in the window is the font of the "
                                "text of the PDF file"),
         .source = window,
         .run = fontOfText},
        {.name = QStringLiteral("In a PDF file a footnote is at the bottom of the page of its "
                                "mark"),
         .source = file,
         .run = footnoteAtBottom},
        {.name = QStringLiteral("In a PDF file an endnote is after the text"),
         .source = file,
         .run = endnoteAfterText},
        {.name = QStringLiteral("The PDF file of the text in front has its text and no other"),
         .source = window + QStringLiteral("; ") + list,
         .run = textInFront},
        {.name = QStringLiteral("The Polish letters the writer writes are in the PDF file, "
                                "though the text is not saved"),
         .source = window + QStringLiteral("; ") + list,
         .run = polishLetters},
    };
}

}  // namespace

TEST_CASE("The writer's book goes to a PDF file as the window of the export sets it",
          "[program][pdf-export]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("pdf_export"));
    kalahari::test::doTasks(tour, pdfTasks());
    tour.report();
}
