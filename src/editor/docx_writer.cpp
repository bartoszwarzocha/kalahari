// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer.cpp
/// @brief Export of a book to a Word document (WordprocessingML, ECMA-376): the order of the
///        work – the texts read, each item written as a section of the body, the package made
///
/// Each item of the export is a section of the document: a section starts it on a new page
/// (with mirror margins on the page the item starts on: a right, a left or the next one) or
/// goes on after the item before, and it numbers the item's notes as the book does. The
/// paragraph styles of the book are the document's: Normal, Heading 1-3, Quote, Caption and
/// the footnotes' style are Word's own (Word shows their names in its language), the others
/// have their names in the program's language. The lists are Word's lists, the notes Word's
/// footnotes and endnotes, the annotations, when the export takes them, Word's comments.

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_tables.h>

#include <QByteArray>
#include <QLatin1String>
#include <QString>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextTable>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace exporting::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The progress of the export in percent: reading the texts, then writing them, then done
constexpr size_t READING_SHARE = 10;
constexpr size_t WRITING_SHARE = 80;
constexpr int DONE = 100;

/// Whether the title of an item goes to the file as its first heading: the book's titles go
/// as headings, and the item has one, has a text (not the table of contents) and the text
/// does not start with its own heading
bool titleWritten(const BookExport& book, const ExportItem& item, const QTextDocument& text) {
    if (!book.titleHeadings || item.title.trimmed().isEmpty() ||
        item.kind == ExportItemKind::Contents) {
        return false;
    }
    return item.kind != ExportItemKind::Text || !startsWithHeading(text, book.styles);
}

}  // namespace

DocxWriter::DocxWriter(const BookExport& book, ExportProgress progress)
    : m_book(book),
      m_progress(std::move(progress)),
      m_textWidth(book.page.textWidthPoints()),
      m_textHeight(book.page.textHeightPoints()) {
    m_images.setFolder(book.imagesFolder);
    m_images.setOutsideFiles(book.pictures);
    mapStyles();
}

std::vector<std::pair<QString, QByteArray>> DocxWriter::build(ExportResult* result) {
    readTexts();
    collectHeadings();
    if (m_book.page.pageNumbers) {
        m_footerRelationship =
            m_documentRels.add(officeRelationship("footer"_L1), QStringLiteral("footer1.xml"));
    }
    if (m_book.runningHead != RunningHead::None) {
        prepareHeaders();
    }
    const size_t count = m_book.items.size();
    for (size_t index = 0; index < count; ++index) {
        writeItem(index);
        reportProgress(static_cast<int>(READING_SHARE + (WRITING_SHARE * (index + 1) / count)));
    }
    if (count == 0) {
        appendParagraph(QString(), QString(), true);  // a document has a paragraph
    }
    if (result != nullptr) {
        result->images = m_imagesWritten;
        result->missingImages = m_missingImages;
    }
    return packageFiles();
}

void DocxWriter::reportProgress(int percent) const {
    if (m_progress) {
        m_progress(std::clamp(percent, 0, DONE));
    }
}

void DocxWriter::readTexts() {
    // The texts read, the titles decided, the captions of the file (where the cross-references
    // go) counted
    const size_t count = m_book.items.size();
    for (size_t index = 0; index < count; ++index) {
        const ExportItem& item = m_book.items.at(index);
        const ExportText& text = *m_texts.emplace_back(
            std::make_unique<ExportText>(item, exportFieldContext(m_book, item)));
        m_withTitle.push_back(titleWritten(m_book, item, text.document()));
        for (const BookCaption& caption : text.captions().own()) {
            m_captionIds.insert(caption.id);
        }
        reportProgress(static_cast<int>(READING_SHARE * (index + 1) / count));
    }
}

void DocxWriter::writeItem(size_t index) {
    const ExportItem& item = m_book.items.at(index);
    m_footnotesBefore.push_back(m_footnotesWritten);
    m_endnotesBefore.push_back(m_endnotesWritten);
    if (item.kind == ExportItemKind::Contents) {
        writeContents(item);
    } else {
        if (m_withTitle.at(index)) {
            const QString bookmark = m_headingBookmarks.value(qMakePair(static_cast<int>(index), -1));
            appendParagraph(valueElement("pStyle", wordStyleOf(titleStyleOf(item, m_book.styles))),
                            bookmarked(bookmark, textRun(item.title.simplified(), QString())),
                            true);
        }
        if (item.kind == ExportItemKind::Text) {
            writeText(*m_texts.at(index), index);
        }
    }
    if (!m_lastIsParagraph || m_lastParagraphProperties < 0) {
        appendParagraph(QString(), QString(), true);  // a section ends with a paragraph
    }
    m_pageBreakPending = false;  // a page break at the end of a text: the next item's section
    m_footnotesIn.push_back(m_footnotesWritten - m_footnotesBefore.back());
    m_endnotesIn.push_back(m_endnotesWritten - m_endnotesBefore.back());
    endSection(index);
}

void DocxWriter::writeText(const ExportText& text, size_t item) {
    const QTextDocument& document = text.document();
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (QTextTable* table = tableOf(block)) {
            writeTable(text, item, *table);
            block = document.findBlock(table->lastPosition());  // its last paragraph
            continue;
        }
        writeBlock(text, item, block, m_textWidth, true);
    }
}

void DocxWriter::writeBlock(const ExportText& text, size_t item, const QTextBlock& block,
                            double lineWidth, bool topLevel) {
    if (const TextObject object = blockObject(block); object != TextObject::None) {
        writeObject(object, text, topLevel);
    } else {
        writeParagraph(text, item, block, lineWidth, topLevel);
    }
}

}  // namespace exporting::docx

bool exportDocx(const BookExport& book, const QString& path, const ExportProgress& progress,
                ExportResult* result, ExportProblem* problem) {
    ExportProblem ignored;
    ExportProblem* reported = problem != nullptr ? problem : &ignored;
    *reported = ExportProblem();
    ExportResult written;
    exporting::docx::DocxWriter writer(book, progress);
    const QByteArray data = exporting::zipped(writer.build(&written), reported);
    if (data.isEmpty() || !exporting::writeExportFile(path, data, reported)) {
        return false;
    }
    written.file = path;
    if (result != nullptr) {
        *result = written;
    }
    if (progress) {
        progress(exporting::docx::DONE);
    }
    return true;
}

}  // namespace kalahari::editor
