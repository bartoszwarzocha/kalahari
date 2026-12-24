// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_export.cpp
/// @brief Export of a book to DOCX and Markdown: the parts of the Word document, its styles,
///        lists, notes, comments, tables and images, and the Markdown file with its images
///
/// With the environment variable KALAHARI_EXPORT_SAMPLES set to a folder, the files of the
/// first test are copied there, to be opened in Word or LibreOffice.

#include "kalahari_tests/test_support/export_samples.h"
#include <kalahari/core/page_start.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/text_fields.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include <vector>

namespace kalahari::editor {

using test::bookOf;
using test::count;
using test::keepSample;
using test::sampleBook;
using test::textItem;
using test::wellFormed;
using test::writeRedSquare;
using test::zipEntries;

TEST_CASE("DOCX: a package Word reads, with the book's structure", "[export][docx]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.annotationsAsComments = true;
    const QString path = folder.filePath(QStringLiteral("Wiatr nad oazą.docx"));

    std::vector<int> progress;
    ExportResult result;
    ExportProblem problem;
    REQUIRE(exportDocx(book, path, [&progress](int value) { progress.push_back(value); }, &result, &problem));
    keepSample(path);
    CHECK(problem.kind == ExportProblem::Kind::None);
    CHECK(result.file == path);
    CHECK(result.images == 2);
    CHECK(result.missingImages == 1);
    REQUIRE_FALSE(progress.empty());
    CHECK(progress.back() == 100);

    const QHash<QString, QByteArray> entries = zipEntries(path);
    for (const char* part : {"[Content_Types].xml", "_rels/.rels", "docProps/core.xml", "docProps/app.xml",
                             "word/document.xml", "word/_rels/document.xml.rels", "word/styles.xml",
                             "word/settings.xml", "word/footnotes.xml", "word/endnotes.xml", "word/numbering.xml",
                             "word/comments.xml", "word/commentsExtended.xml", "word/footer1.xml"}) {
        INFO(part);
        REQUIRE(entries.contains(QString::fromLatin1(part)));
        CHECK(wellFormed(entries.value(QString::fromLatin1(part))));
    }
    const QString document = QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")));
    const QString styles = QString::fromUtf8(entries.value(QStringLiteral("word/styles.xml")));

    SECTION("The titles of the Navigator are headings; a text with its own heading keeps it") {
        CHECK(document.contains(QStringLiteral("<w:pStyle w:val=\"PartTitle\"/>")));
        CHECK(count(document, QStringLiteral("<w:pStyle w:val=\"ChapterTitle\"/>")) == 1);
        CHECK(document.contains(QStringLiteral("Rozdział 1. Studnia")));
        CHECK_FALSE(document.contains(QStringLiteral(">Rozdział 2<")));
        CHECK(document.contains(QStringLiteral("Its own heading")));
        CHECK(document.contains(QStringLiteral("<w:pStyle w:val=\"Heading2\"/>")));
    }

    SECTION("The book's styles: Word's own names for Normal, the headings, Quote and Caption") {
        CHECK(styles.contains(QStringLiteral("w:styleId=\"Normal\"><w:name w:val=\"Normal\"/>")));
        CHECK(styles.contains(QStringLiteral("w:styleId=\"Heading1\"><w:name w:val=\"heading 1\"/>")));
        CHECK(styles.contains(QStringLiteral("w:styleId=\"Quote\"><w:name w:val=\"Quote\"/>")));
        CHECK(styles.contains(QStringLiteral("w:styleId=\"Caption\"><w:name w:val=\"caption\"/>")));
        CHECK(styles.contains(QStringLiteral("w:styleId=\"Dialogue\"><w:name w:val=\"Dialog\"/><w:basedOn w:val=\"Normal\"/>")));
        CHECK(styles.contains(QStringLiteral("w:styleId=\"ChapterTitle\"><w:name w:val=\"Tytuł rozdziału\"/><w:basedOn w:val=\"Heading1\"/>")));
        // Normal: the export's font in the defaults, the book's size, spacing and indent
        CHECK(styles.contains(QStringLiteral("<w:rFonts w:ascii=\"Literata\"")));
        CHECK(styles.contains(QStringLiteral("<w:lang w:val=\"pl-PL\"")));
        CHECK(styles.contains(QStringLiteral("<w:spacing w:line=\"360\" w:lineRule=\"auto\"/><w:ind w:firstLine=\"360\"/><w:jc w:val=\"both\"/>")));
        // Code: its own font, not checked
        CHECK(styles.contains(QStringLiteral("<w:rFonts w:ascii=\"Courier New\"")));
        CHECK(styles.contains(QStringLiteral("<w:noProof/>")));
        CHECK(styles.contains(QStringLiteral("<w:outlineLvl w:val=\"0\"/>")));
    }

    SECTION("The formatting of the text") {
        CHECK(document.contains(QStringLiteral("<w:b/><w:bCs/>")));
        CHECK(document.contains(QStringLiteral("<w:vertAlign w:val=\"subscript\"/>")));
        CHECK(document.contains(QStringLiteral("<w:vertAlign w:val=\"superscript\"/>")));
        CHECK(document.contains(QStringLiteral("<w:smallCaps/>")));
        CHECK(document.contains(QStringLiteral("<w:color w:val=\"AA0000\"/><w:spacing w:val=\"20\"/><w:sz w:val=\"28\"/>")));
        CHECK(document.contains(QStringLiteral("A line</w:t><w:br/>")));
        // A line ended by a line break is not justified, as in the editor
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml")))
                  .contains(QStringLiteral("<w:compat><w:doNotExpandShiftReturn/>")));
        CHECK(document.contains(QStringLiteral("*stars* &amp; [brackets]")));
    }

    SECTION("Links: Word's links to pages, any other address only text") {
        const QString rels = QString::fromUtf8(entries.value(QStringLiteral("word/_rels/document.xml.rels")));
        CHECK(rels.contains(QStringLiteral("Target=\"https://example.com/a?b=1&amp;c=2\" TargetMode=\"External\"")));
        CHECK_FALSE(rels.contains(QStringLiteral("javascript")));
        CHECK(document.contains(QStringLiteral("<w:rStyle w:val=\"Hyperlink\"/>")));
    }

    SECTION("Notes: Word's footnotes and endnotes, numbered anew in the second chapter") {
        const QString footnotes = QString::fromUtf8(entries.value(QStringLiteral("word/footnotes.xml")));
        const QString endnotes = QString::fromUtf8(entries.value(QStringLiteral("word/endnotes.xml")));
        CHECK(document.contains(QStringLiteral("<w:footnoteReference w:id=")));
        CHECK(document.contains(QStringLiteral("<w:endnoteReference w:id=")));
        CHECK(footnotes.contains(QStringLiteral("first</w:t>")));
        CHECK(footnotes.contains(QStringLiteral("Second note.")));
        CHECK(endnotes.contains(QStringLiteral("The end note.")));
        // The second chapter starts its footnotes at 1 again: its section restarts them
        CHECK(document.contains(QStringLiteral("<w:footnotePr><w:numFmt w:val=\"decimal\"/><w:numStart w:val=\"1\"/>"
                                               "<w:numRestart w:val=\"eachSect\"/></w:footnotePr>")));
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml")))
                  .contains(QStringLiteral("<w:pos w:val=\"sectEnd\"/>")));
    }

    SECTION("Lists: Word's lists with the item's own number") {
        const QString numbering = QString::fromUtf8(entries.value(QStringLiteral("word/numbering.xml")));
        CHECK(numbering.contains(QStringLiteral("<w:numFmt w:val=\"lowerLetter\"/>")));
        CHECK(numbering.contains(QStringLiteral("<w:numFmt w:val=\"bullet\"/>")));
        CHECK(numbering.contains(QStringLiteral("<w:startOverride w:val=\"7\"/>")));
        CHECK(count(document, QStringLiteral("<w:numPr>")) == 5);
    }

    SECTION("A table: its columns, merged cells, header row and background") {
        CHECK(document.contains(QStringLiteral("<w:tblHeader/>")));
        CHECK(document.contains(QStringLiteral("<w:gridSpan w:val=\"2\"/>")));
        CHECK(document.contains(QStringLiteral("w:fill=\"FFF2CC\"")));
        CHECK(count(document, QStringLiteral("<w:gridCol ")) == 2);
    }

    SECTION("Images: the file as it is, a cropped and framed one drawn, a missing one left out") {
        int media = 0;
        for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
            media += it.key().startsWith(QLatin1String("word/media/")) ? 1 : 0;
        }
        CHECK(media == 2);
        QFile red(folder.filePath(QStringLiteral("images/red.png")));
        REQUIRE(red.open(QIODevice::ReadOnly));
        CHECK(entries.value(QStringLiteral("word/media/image1.png")) == red.readAll());
        CHECK(document.contains(QStringLiteral("descr=\"Red square\"")));
        CHECK(count(document, QStringLiteral("<w:drawing>")) == 2);
    }

    SECTION("Captions, cross-references and the list of figures: the program's text") {
        CHECK(document.contains(QStringLiteral("w:name=\"_KalC_c1\"")));
        CHECK(document.contains(QStringLiteral("<w:hyperlink w:anchor=\"_KalC_c1\">")));
        CHECK(document.contains(QStringLiteral("<w:pStyle w:val=\"TableofFigures\"/>")));
        CHECK(document.contains(QStringLiteral("Figure 1. Red")));
    }

    SECTION("Comments: the annotations with their authors, a TODO done is resolved") {
        const QString comments = QString::fromUtf8(entries.value(QStringLiteral("word/comments.xml")));
        CHECK(comments.contains(QStringLiteral("w:author=\"Anna Nowak\" w:date=\"2026-10-08T12:00:00Z\" w:initials=\"AN\"")));
        CHECK(comments.contains(QStringLiteral("Sprawdź datę.")));
        CHECK(comments.contains(QStringLiteral("Zadanie: Opisz pogodę.")));
        CHECK(count(document, QStringLiteral("<w:commentRangeStart ")) == 2);
        CHECK(count(document, QStringLiteral("<w:commentRangeEnd ")) == 2);
        CHECK(count(document, QStringLiteral("<w:commentReference ")) == 2);
        const QString extended = QString::fromUtf8(entries.value(QStringLiteral("word/commentsExtended.xml")));
        CHECK(extended.contains(QStringLiteral("w15:done=\"1\"")));
    }

    SECTION("The table of contents: Word's field, filled with the headings") {
        CHECK(document.contains(QStringLiteral("TOC \\o \"1-3\" \\h \\z \\u")));
        CHECK(document.contains(QStringLiteral("<w:pStyle w:val=\"TOCHeading\"/>")));
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml"))).contains(QStringLiteral("<w:updateFields")));
        CHECK(document.contains(QStringLiteral("<w:hyperlink w:anchor=\"_KalH1\"")));
    }

    SECTION("Sections: each item from a new page, the page of the settings, page numbers") {
        CHECK(count(document, QStringLiteral("<w:sectPr>")) == 4);
        CHECK(count(document, QStringLiteral("<w:type w:val=\"nextPage\"/>")) == 3);
        CHECK(document.contains(QStringLiteral("<w:pgSz w:w=\"11906\" w:h=\"16838\"/>")));
        CHECK(count(document, QStringLiteral("<w:footerReference ")) == 4);
        CHECK(document.contains(QStringLiteral("<w:pageBreakBefore/>")));
    }

    SECTION("The book's title, author and language in the properties of the document") {
        const QString core = QString::fromUtf8(entries.value(QStringLiteral("docProps/core.xml")));
        CHECK(core.contains(QStringLiteral("<dc:title>Wiatr nad oazą</dc:title>")));
        CHECK(core.contains(QStringLiteral("<dc:creator>Anna Nowak</dc:creator>")));
        CHECK(core.contains(QStringLiteral("<dc:language>pl-PL</dc:language>")));
    }
}

TEST_CASE("DOCX: an image the text flows around is anchored to its paragraph",
          "[export][docx][images]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><p><img src=\"images/red.png\" alt=\"Left\" wrap=\"left\"/></p>"
        "<p>Beside the image.</p>"
        "<p align=\"center\"><img src=\"images/red.png\" alt=\"Above\" wrap=\"top-bottom\"/></p>"
        "<p>Text <img src=\"images/red.png\" alt=\"In its line\" wrap=\"right\"/> around.</p>"
        "</kml>");
    const QString path = folder.filePath(QStringLiteral("wrap.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    keepSample(path);
    const QHash<QString, QByteArray> entries = zipEntries(path);
    const QByteArray xml = entries.value(QStringLiteral("word/document.xml"));
    CHECK(wellFormed(xml));
    const QString document = QString::fromUtf8(xml);
    CHECK(count(document, QStringLiteral("<wp:anchor ")) == 2);
    CHECK(count(document, QStringLiteral("<wp:wrapSquare wrapText=\"right\"/>")) == 1);
    CHECK(count(document, QStringLiteral("<wp:wrapTopAndBottom/>")) == 1);
    CHECK(document.contains(QStringLiteral("<wp:align>left</wp:align>")));
    CHECK(document.contains(QStringLiteral("<wp:align>center</wp:align>")));
    // An image with text in its paragraph stays in its line
    CHECK(count(document, QStringLiteral("<wp:inline ")) == 1);
    // The room of an image beside the text: below it and beside it (8.5 pt in EMU)
    CHECK(document.contains(QStringLiteral("distB=\"76200\" distL=\"107950\" distR=\"107950\"")));
}

TEST_CASE("DOCX: the texts of an image for readers, an ornament marked decorative, its picture "
          "in the size of its drawing",
          "[export][docx][images]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><p><img src=\"images/red.png\" alt=\"Map\" description=\"Of the oasis and its wells\"/></p>"
        "<p><img src=\"images/red.png\" alt=\"\" decorative=\"true\"/></p></kml>");
    const QString path = folder.filePath(QStringLiteral("texts.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    keepSample(path);
    const QByteArray xml = zipEntries(path).value(QStringLiteral("word/document.xml"));
    CHECK(wellFormed(xml));
    const QString document = QString::fromUtf8(xml);
    // The alternative text and the description, each on a line of its own
    CHECK(document.contains(QStringLiteral("descr=\"Map&#10;Of the oasis and its wells\"")));
    CHECK(count(document, QStringLiteral("<adec:decorative ")) == 1);
    CHECK(count(document, QStringLiteral("descr=")) == 1);
    // The picture stretched to the size of its drawing
    const QRegularExpression sizes(QStringLiteral(
        "<wp:extent cx=\"(\\d+)\" cy=\"(\\d+)\"/>.*?<a:ext cx=\"(\\d+)\" cy=\"(\\d+)\"/>"));
    int drawings = 0;
    for (QRegularExpressionMatchIterator it = sizes.globalMatch(document); it.hasNext(); ++drawings) {
        const QRegularExpressionMatch match = it.next();
        CHECK(match.captured(1) == match.captured(3));
        CHECK(match.captured(2) == match.captured(4));
    }
    CHECK(drawings == 2);
}

TEST_CASE("DOCX: a table after a page break starts the next page, not one after it",
          "[export][docx][tables]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><p>Before.</p><page-break/>"
        "<table><tr><td><p>A</p></td></tr></table>"
        "<p>After.</p></kml>");
    const QString path = folder.filePath(QStringLiteral("break.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    const QString document =
        QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
    // A paragraph with the page break right before the table, without a break before it too
    CHECK(document.contains(QStringLiteral("<w:r><w:br w:type=\"page\"/></w:r></w:p><w:tbl>")));
    CHECK(count(document, QStringLiteral("<w:br w:type=\"page\"/>")) == 1);
    CHECK_FALSE(document.contains(QStringLiteral("<w:pageBreakBefore/>")));
}

TEST_CASE("DOCX: the room around an image is in the spacing of its paragraph and its caption",
          "[export][docx][images]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><p>Before.</p>"
        "<p><img src=\"images/red.png\" alt=\"Alone\" space-above=\"12pt\" space-below=\"9pt\"/></p>"
        "<p>Between.</p>"
        "<p><img src=\"images/red.png\" alt=\"With a caption\" space-above=\"10pt\" space-below=\"20pt\"/></p>"
        "<p style=\"caption\">The well</p>"
        "<p>After.</p></kml>");
    const QString path = folder.filePath(QStringLiteral("space.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    const QString document =
        QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
    // Twips: the image alone 12 and 9 pt over its style's nothing; with a caption below it the
    // room above on the image, the room below under the caption (over the style's own)
    CHECK(document.contains(QStringLiteral("<w:spacing w:before=\"240\" w:after=\"180\"/>")));
    CHECK(document.contains(QStringLiteral("<w:spacing w:before=\"200\"/>")));
    CHECK(count(document, QStringLiteral("w:after=\"")) >= 2);
}

TEST_CASE("DOCX: the room around a table is in the spacing of the paragraphs next to it",
          "[export][docx][tables]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><p>Before.</p>"
        "<table space-above=\"12pt\" space-below=\"9pt\"><tr><td><p>A</p></td></tr></table>"
        "<p>Between.</p>"
        "<p style=\"caption\" caption=\"above\">The wells</p>"
        "<table space-above=\"10pt\" space-below=\"0pt\"><tr><td><p>B</p></td></tr></table>"
        "<p>After.</p></kml>");
    const QString path = folder.filePath(QStringLiteral("tables.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    const QString document =
        QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
    // Twips: 12 pt after the paragraph before the first table, 9 pt before the one after it;
    // above the second table its caption takes the room above it
    CHECK(document.contains(QStringLiteral("w:after=\"240\"")));
    CHECK(document.contains(QStringLiteral("w:before=\"180\"")));
    CHECK(document.contains(QStringLiteral("w:before=\"200\"")));
}

TEST_CASE("DOCX: the tab guides of a text are the tab stops of its paragraphs",
          "[export][docx][tabguides]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    book.items.resize(3);  // the contents, the part and the first chapter
    book.items.back().kml = QStringLiteral(
        "<kml><tab-guides><guide at=\"40\"/><guide at=\"100\"/></tab-guides>"
        "<p>Guided\tJohn</p><table><tr><td><p>Celled\tSmith</p></td></tr></table></kml>");
    const QString path = folder.filePath(QStringLiteral("tabs.docx"));
    REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
    const QByteArray xml = zipEntries(path).value(QStringLiteral("word/document.xml"));
    CHECK(wellFormed(xml));
    const QString document = QString::fromUtf8(xml);

    // 40 mm and 100 mm from the left margin: 2268 and 5669 twentieths of a point
    const QString tabs = QStringLiteral("<w:tabs><w:tab w:val=\"left\" w:pos=\"2268\"/>"
                                        "<w:tab w:val=\"left\" w:pos=\"5669\"/></w:tabs>");
    const qsizetype guided = document.indexOf(QStringLiteral("Guided"));
    REQUIRE(guided >= 0);
    CHECK(document.lastIndexOf(tabs, guided) >
          document.lastIndexOf(QStringLiteral("<w:p>"), guided));
    // A cell has its own edges
    const qsizetype celled = document.indexOf(QStringLiteral("Celled"));
    REQUIRE(celled >= 0);
    CHECK(document.lastIndexOf(QStringLiteral("<w:tabs>"), celled) <
          document.lastIndexOf(QStringLiteral("<w:p>"), celled));
    // The other texts have none: its paragraph and the one after its table only
    CHECK(count(document, QStringLiteral("<w:tabs>")) <= 2);
}

TEST_CASE("DOCX: the options of the export", "[export][docx]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path());
    BookExport book = sampleBook(folder.path());
    const QString path = folder.filePath(QStringLiteral("book.docx"));

    SECTION("Without the comments, no comments part") {
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-1.docx"));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        CHECK_FALSE(entries.contains(QStringLiteral("word/comments.xml")));
        CHECK_FALSE(QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")))
                        .contains(QStringLiteral("commentRangeStart")));
    }

    SECTION("Without the titles, the texts go without the Navigator's titles") {
        book.titleHeadings = false;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-2.docx"));
        const QString document = QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
        CHECK_FALSE(document.contains(QStringLiteral("Rozdział 1. Studnia")));
        CHECK_FALSE(document.contains(QStringLiteral("PartTitle\"/>")));
        CHECK(document.contains(QStringLiteral("Spis treści")));  // the title of the contents stays
    }

    SECTION("Texts one after another, mirror margins, no page numbers") {
        book.textsOnNewPage = false;
        book.page.mirrored = true;
        book.page.pageNumbers = false;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-3.docx"));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        const QString document = QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")));
        CHECK(count(document, QStringLiteral("<w:type w:val=\"continuous\"/>")) == 4);
        CHECK_FALSE(document.contains(QStringLiteral("footerReference")));
        CHECK_FALSE(entries.contains(QStringLiteral("word/footer1.xml")));
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml"))).contains(QStringLiteral("<w:mirrorMargins/>")));
        // The inner margin at the binding: 30 mm
        CHECK(document.contains(QStringLiteral("w:left=\"1701\"")));
    }

    SECTION("Mirror margins: a text starts on a right page, or on a left one of its own") {
        book.page.mirrored = true;
        book.items[3].start = kalahari::core::PageStart::Left;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-4.docx"));
        const QString document =
            QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
        CHECK(count(document, QStringLiteral("<w:type w:val=\"oddPage\"/>")) == 2);
        CHECK(count(document, QStringLiteral("<w:type w:val=\"evenPage\"/>")) == 1);
    }

    SECTION("Mirror margins: a text that starts on the next page, left or right") {
        book.page.mirrored = true;
        book.items[3].start = kalahari::core::PageStart::Next;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        const QString document = QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
        CHECK(count(document, QStringLiteral("<w:type w:val=\"oddPage\"/>")) == 2);
        CHECK(count(document, QStringLiteral("<w:type w:val=\"evenPage\"/>")) == 0);
        CHECK(count(document, QStringLiteral("<w:type w:val=\"nextPage\"/>")) == 1);
    }

    SECTION("Notes numbered through the book: the second chapter goes on") {
        book.items[3].footnotes.footnotesBefore = 1;
        book.endnotesAtBookEnd = true;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-5.docx"));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        const QString document = QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")));
        CHECK(count(document, QStringLiteral("<w:numRestart w:val=\"eachSect\"/>")) == 0);
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml"))).contains(QStringLiteral("<w:pos w:val=\"docEnd\"/>")));
    }

    SECTION("Only some texts: the numbers of their notes are the book's") {
        book.items.erase(book.items.begin(), book.items.begin() + 3);  // only the second chapter
        book.items[0].footnotes.footnotesBefore = 4;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-6.docx"));
        const QString document = QString::fromUtf8(zipEntries(path).value(QStringLiteral("word/document.xml")));
        CHECK(document.contains(QStringLiteral("<w:numStart w:val=\"5\"/><w:numRestart w:val=\"eachSect\"/>")));
    }

    SECTION("Running heads: the author on the left pages, the title on the right ones, none on a "
            "text's first page or a part's") {
        book.runningHead = RunningHead::AuthorAndTitle;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        keepSample(path, QStringLiteral("options-7.docx"));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        const QString document =
            QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")));
        const QString settings =
            QString::fromUtf8(entries.value(QStringLiteral("word/settings.xml")));
        const QString types =
            QString::fromUtf8(entries.value(QStringLiteral("[Content_Types].xml")));
        const QString relationships =
            QString::fromUtf8(entries.value(QStringLiteral("word/_rels/document.xml.rels")));
        CHECK(settings.contains(
            QStringLiteral("<w:defaultTabStop w:val=\"708\"/><w:evenAndOddHeaders/>")));
        // The empty header, the book's title and its author
        REQUIRE(entries.contains(QStringLiteral("word/header1.xml")));
        REQUIRE(entries.contains(QStringLiteral("word/header2.xml")));
        REQUIRE(entries.contains(QStringLiteral("word/header3.xml")));
        CHECK_FALSE(entries.contains(QStringLiteral("word/header4.xml")));
        CHECK(wellFormed(entries.value(QStringLiteral("word/header2.xml"))));
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/header2.xml")))
                  .contains(QStringLiteral(">Wiatr nad oazą<")));
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/header3.xml")))
                  .contains(QStringLiteral(">Anna Nowak<")));
        CHECK_FALSE(QString::fromUtf8(entries.value(QStringLiteral("word/header1.xml")))
                        .contains(QStringLiteral("<w:t")));
        CHECK(count(types, QStringLiteral("header+xml")) == 3);
        CHECK(count(relationships, QStringLiteral("relationships/header\"")) == 3);
        // Each section its own: three kinds of headers, the footer on every kind of page
        CHECK(count(document, QStringLiteral("<w:headerReference ")) == 12);
        CHECK(count(document, QStringLiteral("<w:footerReference ")) == 12);
        CHECK(count(document, QStringLiteral("<w:titlePg/>")) == 4);
        // The part (the second section, after the contents): the empty header on its pages
        static const QRegularExpression sectionProperties(
            QStringLiteral("<w:sectPr>(.*?)</w:sectPr>"),
            QRegularExpression::DotMatchesEverythingOption);
        QRegularExpressionMatchIterator sections = sectionProperties.globalMatch(document);
        REQUIRE(sections.hasNext());
        sections.next();
        REQUIRE(sections.hasNext());
        const QString part = sections.next().captured(1);
        CHECK_FALSE(
            part.contains(QStringLiteral("<w:headerReference w:type=\"even\" r:id=\"") +
                          relationships.section(QStringLiteral("Target=\"header3.xml\""), 0, 0)
                              .section(QStringLiteral("Id=\""), -1)
                              .section(QLatin1Char('"'), 0, 0)));
        CHECK(count(part, QStringLiteral("<w:headerReference w:type=\"default\" r:id=\"") +
                              relationships.section(QStringLiteral("Target=\"header1.xml\""), 0, 0)
                                  .section(QStringLiteral("Id=\""), -1)
                                  .section(QLatin1Char('"'), 0, 0) +
                              QLatin1Char('"')) == 1);
        CHECK(QString::fromUtf8(entries.value(QStringLiteral("word/styles.xml")))
                  .contains(QStringLiteral("w:styleId=\"Header\"><w:name w:val=\"header\"/>")));

        book.runningHead = RunningHead::Chapter;
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        const QHash<QString, QByteArray> chapter = zipEntries(path);
        CHECK_FALSE(QString::fromUtf8(chapter.value(QStringLiteral("word/settings.xml")))
                        .contains(QStringLiteral("evenAndOddHeaders")));
        CHECK(count(QString::fromUtf8(chapter.value(QStringLiteral("word/document.xml"))),
                    QStringLiteral("<w:headerReference ")) == 8);
        CHECK(QString::fromUtf8(chapter.value(QStringLiteral("word/header2.xml")))
                  .contains(QStringLiteral(">Spis treści<")));
    }

    SECTION("A folder that cannot be written: a problem of writing") {
        ExportProblem problem;
        CHECK_FALSE(exportDocx(book, folder.filePath(QStringLiteral("missing/folder/book.docx")), {}, nullptr, &problem));
        CHECK(problem.kind == ExportProblem::Kind::CannotWrite);
        CHECK_FALSE(problem.lines.isEmpty());
    }
}

TEST_CASE("Markdown: a file GitHub shows, and that reads as text", "[export][markdown]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path() + QStringLiteral("/book"));
    const BookExport book = sampleBook(folder.path() + QStringLiteral("/book"));
    const QString path = folder.filePath(QStringLiteral("Wiatr nad oazą.md"));
    const QString imagesName = markdownImagesFolderName(QStringLiteral("Wiatr nad oazą"), QStringLiteral("obrazy"));
    CHECK(imagesName == QStringLiteral("Wiatr nad oazą – obrazy"));

    ExportResult result;
    REQUIRE(exportMarkdown(book, path, imagesName, {}, &result, nullptr));
    keepSample(path);
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QString markdown = QString::fromUtf8(file.readAll());

    SECTION("Headings: the titles and the headings of the texts") {
        CHECK(markdown.contains(QStringLiteral("# Część pierwsza\n")));
        CHECK(markdown.contains(QStringLiteral("# Rozdział 1. Studnia\n")));
        CHECK(markdown.contains(QStringLiteral("## Section\n")));
        CHECK(markdown.contains(QStringLiteral("# Its own heading\n")));
        CHECK_FALSE(markdown.contains(QStringLiteral("# Rozdział 2\n")));
    }

    SECTION("The table of contents: the headings with their anchors") {
        CHECK(markdown.contains(QStringLiteral("- [Rozdział 1. Studnia](#rozdział-1-studnia)")));
        CHECK(markdown.contains(QStringLiteral("  - [Section](#section)")));
        CHECK_FALSE(markdown.contains(QStringLiteral("[Spis treści]")));
    }

    SECTION("The formatting of the text, the characters of Markdown escaped") {
        CHECK(markdown.contains(QStringLiteral("**bold**")));
        CHECK(markdown.contains(QStringLiteral("*italic*")));
        CHECK(markdown.contains(QStringLiteral("<u>under</u>")));
        CHECK(markdown.contains(QStringLiteral("~~strike~~")));
        CHECK(markdown.contains(QStringLiteral("H<sub>2</sub>O")));
        CHECK(markdown.contains(QStringLiteral("\\*stars\\* & \\[brackets\\]")));
        CHECK(markdown.contains(QStringLiteral("A line\\\nbreak")));
        CHECK(markdown.contains(QStringLiteral("[link](https://example.com/a?b=1&c=2)")));
        CHECK(markdown.contains(QStringLiteral(" and not a link.")));
    }

    SECTION("Quotes, code, lists and tables") {
        CHECK(markdown.contains(QStringLiteral("> A quote.")));
        CHECK(markdown.contains(QStringLiteral("```\nint x = 1;\nreturn x;\n```")));
        // Markdown numbers a list on from its first number: the item of its own number starts
        // another list
        CHECK(markdown.contains(QStringLiteral("1. One\n2. Two\n   1. Two a\n\n<!-- -->\n\n7. Seven")));
        CHECK(markdown.contains(QStringLiteral("- Bullet")));
        CHECK(markdown.contains(QStringLiteral("| Who | Role |\n| --- | --- |\n| Both |  |")));
    }

    SECTION("Notes at the end of the file, the labels unique in it") {
        CHECK(markdown.contains(QStringLiteral("Note here[^3-1] and an endnote[^3-i].")));
        CHECK(markdown.contains(QStringLiteral("[^3-1]: The **first** note.")));
        CHECK(markdown.contains(QStringLiteral("[^4-1]: Second note.")));
    }

    SECTION("Images: copied to their folder, a drawn one for a cropped image") {
        CHECK(result.images == 2);
        CHECK(result.missingImages == 1);
        CHECK(result.imagesFolder == folder.filePath(imagesName));
        CHECK(markdown.contains(QStringLiteral("![Red square](<Wiatr nad oazą – obrazy/red.png>)")));
        CHECK(markdown.contains(QStringLiteral("![Framed](<Wiatr nad oazą – obrazy/red-2.png>)")));
        CHECK(QFileInfo::exists(folder.filePath(imagesName + QStringLiteral("/red.png"))));
        CHECK(QFileInfo::exists(folder.filePath(imagesName + QStringLiteral("/red-2.png"))));
    }

    SECTION("Scene breaks, lines, captions and the list of figures") {
        CHECK(markdown.contains(QStringLiteral("\\*\u2003\\*\u2003\\*")));
        CHECK(markdown.contains(QStringLiteral("\n---\n")));
        CHECK(markdown.contains(QStringLiteral("Figure 1. Red")));
        CHECK(markdown.contains(QStringLiteral("- Figure 1. Red")));
    }
}

TEST_CASE("Markdown: images named in the book's folder without a copy", "[export][markdown]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    writeRedSquare(folder.path() + QStringLiteral("/book"));
    BookExport book = sampleBook(folder.path() + QStringLiteral("/book"));
    book.copyImages = false;
    const QString path = folder.filePath(QStringLiteral("out/book.md"));
    QDir().mkpath(folder.filePath(QStringLiteral("out")));
    ExportResult result;
    REQUIRE(exportMarkdown(book, path, QStringLiteral("book – images"), {}, &result, nullptr));
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QString markdown = QString::fromUtf8(file.readAll());
    CHECK(markdown.contains(QStringLiteral("![Red square](../book/images/red.png)")));
    CHECK(result.imagesFolder.isEmpty());
    CHECK_FALSE(QFileInfo::exists(folder.filePath(QStringLiteral("out/book – images"))));
}

TEST_CASE("Markdown: a line that starts like Markdown stays text", "[export][markdown]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const BookExport book = bookOf({textItem(
        QStringLiteral("starts"), QStringLiteral("Starts"),
        QStringLiteral("<kml><p>    # not a heading</p><p>- not an item</p><p>12. not a number</p>"
                       "<p>3) nor this</p><p>A line<br/>\t+ and its next one</p></kml>"))});
    const QString path = folder.filePath(QStringLiteral("starts.md"));
    REQUIRE(exportMarkdown(book, path, QStringLiteral("starts – images"), {}, nullptr, nullptr));
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const QString markdown = QString::fromUtf8(file.readAll());
    INFO(markdown.toStdString());

    // The spaces at the start of a line go: four of them would make it code
    CHECK(markdown.contains(QStringLiteral("\n\\# not a heading\n")));
    CHECK(markdown.contains(QStringLiteral("\n\\- not an item\n")));
    CHECK(markdown.contains(QStringLiteral("\n12\\. not a number\n")));
    CHECK(markdown.contains(QStringLiteral("\n3\\) nor this\n")));
    CHECK(markdown.contains(QStringLiteral("A line\\\n\\+ and its next one")));
}

TEST_CASE("Export: multilevel lists and the book's own fields in DOCX, EPUB and Markdown",
          "[export][lists][fields]") {
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const TextField narrator{.type = FieldType::Custom, .format = QString(),
                             .key = QStringLiteral("field-1"), .name = QStringLiteral("Narrator")};
    const TextField gone{.type = FieldType::Custom, .format = QString(),
                         .key = QStringLiteral("field-9"), .name = QStringLiteral("Publisher")};
    BookExport book = bookOf({textItem(
        QStringLiteral("rules"), QStringLiteral("Rules"),
        QStringLiteral("<kml><ol prefix=\"§ \"><li>One<ol show-levels=\"1\"><li>One one<ol "
                       "show-levels=\"2\" suffix=\")\"><li>Deep</li></ol></li></ol></li></ol>"
                       "<ul type=\"dash\"><li>Dash</li></ul><p>Told by ") +
            textFieldKml(narrator) + QStringLiteral(" for ") + textFieldKml(gone) +
            QStringLiteral(".</p></kml>"))});
    book.customFields.insert(QStringLiteral("field-1"),
                             CustomFieldValue{.name = QStringLiteral("Narrator"),
                                              .value = QStringLiteral("Hilary")});

    SECTION("DOCX: Word's text of each level, the values of the fields") {
        const QString path = folder.filePath(QStringLiteral("rules.docx"));
        REQUIRE(exportDocx(book, path, {}, nullptr, nullptr));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        const QString numbering = QString::fromUtf8(entries.value(QStringLiteral("word/numbering.xml")));
        CHECK(numbering.contains(QStringLiteral("<w:lvlText w:val=\"§ %1.\"/>")));
        CHECK(numbering.contains(QStringLiteral("<w:lvlText w:val=\"%1.%2.\"/>")));
        CHECK(numbering.contains(QStringLiteral("<w:lvlText w:val=\"%1.%2.%3)\"/>")));
        const QString document = QString::fromUtf8(entries.value(QStringLiteral("word/document.xml")));
        CHECK(document.contains(QStringLiteral("Hilary")));
        CHECK(document.contains(QStringLiteral("[Publisher]")));
    }

    SECTION("EPUB: the marks written out where HTML has none of its own") {
        const QString path = folder.filePath(QStringLiteral("rules.epub"));
        REQUIRE(exportEpub(book, path, {}, nullptr, nullptr));
        const QHash<QString, QByteArray> entries = zipEntries(path);
        QString chapter;
        for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
            if (it.key().startsWith(QStringLiteral("OEBPS/text/")) &&
                it.value().contains("One one")) {
                chapter = QString::fromUtf8(it.value());
            }
        }
        REQUIRE_FALSE(chapter.isEmpty());
        CHECK(chapter.contains(QStringLiteral("<ol class=\"marks\">")));
        CHECK(chapter.contains(QStringLiteral("<span class=\"list-mark\">§ 1.</span> One")));
        CHECK(chapter.contains(QStringLiteral("<span class=\"list-mark\">1.1.</span> One one")));
        CHECK(chapter.contains(QStringLiteral("<span class=\"list-mark\">1.1.1)</span> Deep")));
        CHECK(chapter.contains(QStringLiteral("<ul class=\"marks\">")));
        CHECK(chapter.contains(QStringLiteral("Told by Hilary for [Publisher].")));
    }

    SECTION("Markdown: the values of the fields") {
        const QString path = folder.filePath(QStringLiteral("rules.md"));
        REQUIRE(exportMarkdown(book, path, QStringLiteral("rules – images"), {}, nullptr, nullptr));
        QFile file(path);
        REQUIRE(file.open(QIODevice::ReadOnly));
        const QString markdown = QString::fromUtf8(file.readAll());
        CHECK(markdown.contains(QStringLiteral("Told by Hilary for \\[Publisher\\].")));
    }
}

}  // namespace kalahari::editor
