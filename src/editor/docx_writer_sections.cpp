// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_sections.cpp
/// @brief Export to a Word document: the sections of the items – where each starts, its page
///        and margins, the numbers of its notes – and the running heads and the footer with
///        the page numbers of their pages

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/core/page_start.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/text_footnotes.h>

#include <QLatin1String>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor::exporting::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The header and the footer are at most so far from the edge of the page (millimetres): half
/// an inch, Word's own
constexpr double MAX_HEADER_DISTANCE = 12.5;

/// The type of a section that starts on a new page: with mirror margins on the page the item
/// starts on, a right page odd in Word and a left one even
QString newPageSectionType(bool mirrored, core::PageStart start) {
    if (!mirrored || start == core::PageStart::Next) {
        return QStringLiteral("nextPage");
    }
    return start == core::PageStart::Left ? QStringLiteral("evenPage")
                                          : QStringLiteral("oddPage");
}

/// A count of an item; 0 for an item past them (an empty book)
int countAt(const std::vector<int>& counts, size_t index) {
    return index < counts.size() ? counts.at(index) : 0;
}

/// The numbers of a section's notes of a kind as the book numbers them: on from those before
/// in the file, or from the item's own first number (a section without notes of the kind
/// goes on)
/// @param before The notes of the kind before the item in the book
/// @param written The notes of the kind written before the item
/// @param in The notes of the kind in the item
QString notesProperties(const char* element, int before, int written, int in,
                        NoteNumberFormat format) {
    QString properties = QStringLiteral("<w:") + QLatin1String(element) + QStringLiteral(">") +
                         valueElement("numFmt", noteFormatValue(format));
    if (before == written || in == 0) {
        properties += valueElement("numRestart", QStringLiteral("continuous"));
    } else {
        properties += valueElement("numStart", number(before + 1)) +
                      valueElement("numRestart", QStringLiteral("eachSect"));
    }
    return properties + QStringLiteral("</w:") + QLatin1String(element) + QStringLiteral(">");
}

/// The size of the pages and their margins
QString pageProperties(const ExportPage& page) {
    const double left = page.mirrored ? page.inner : page.left;
    const double right = page.mirrored ? page.outer : page.right;
    return QStringLiteral("<w:pgSz") + attribute("w:w", number(millimetreTwips(page.width))) +
           attribute("w:h", number(millimetreTwips(page.height))) + QStringLiteral("/><w:pgMar") +
           attribute("w:top", number(millimetreTwips(page.top))) +
           attribute("w:right", number(millimetreTwips(right))) +
           attribute("w:bottom", number(millimetreTwips(page.bottom))) +
           attribute("w:left", number(millimetreTwips(left))) +
           attribute("w:header", number(millimetreTwips(std::min(page.top, MAX_HEADER_DISTANCE)))) +
           attribute("w:footer",
                     number(millimetreTwips(std::min(page.bottom, MAX_HEADER_DISTANCE)))) +
           QStringLiteral(" w:gutter=\"0\"/><w:cols w:space=\"708\"/>");
}

/// A reference of a section to its header or footer of a kind of page
QString partReference(const char* element, const char* type, const QString& relationship) {
    return QStringLiteral("<w:") + QLatin1String(element) +
           attribute("w:type", QString::fromLatin1(type)) + attribute("r:id", relationship) +
           QStringLiteral("/>");
}

/// The texts of the running heads of an item: on its right pages and on its left ones
std::pair<QString, QString> runningHeadTexts(const BookExport& book, const ExportItem& item) {
    switch (book.runningHead) {
        case RunningHead::None: break;
        case RunningHead::AuthorAndTitle: return {book.title, book.author};
        case RunningHead::TitleAndChapter: return {item.title, book.title};
        case RunningHead::Chapter: return {item.title, item.title};
    }
    return {};
}

}  // namespace

QString footerXml() {
    return XML_HEAD + QStringLiteral("<w:ftr") + W_NAMESPACES +
           QStringLiteral("><w:p><w:pPr><w:pStyle w:val=\"Footer\"/><w:jc w:val=\"center\"/></w:pPr>"
                          "<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r>"
                          "<w:r><w:instrText xml:space=\"preserve\"> PAGE </w:instrText></w:r>"
                          "<w:r><w:fldChar w:fldCharType=\"separate\"/></w:r><w:r><w:t>1</w:t></w:r>"
                          "<w:r><w:fldChar w:fldCharType=\"end\"/></w:r></w:p></w:ftr>");
}

void DocxWriter::prepareHeaders() {
    // The running heads of the texts with titles (not of a part, not of a title page), as the
    // pages of a PDF have them
    m_emptyHeader = headerRelationship(QString());
    for (const ExportItem& item : m_book.items) {
        const bool text = item.kind != ExportItemKind::Group && !item.title.trimmed().isEmpty();
        const auto [right, left] =
            text ? runningHeadTexts(m_book, item) : std::pair<QString, QString>();
        // In this order: the order of the arguments of a call is not defined
        const QString rightHeader = headerRelationship(right);
        const QString leftHeader = headerRelationship(left);
        m_itemHeaders.emplace_back(rightHeader, leftHeader);
    }
}

QString DocxWriter::headerRelationship(const QString& text) {
    const QString shown = text.simplified();
    if (const auto found = m_headerOfText.constFind(shown); found != m_headerOfText.constEnd()) {
        return found.value();
    }
    const QString name = QStringLiteral("header%1.xml").arg(m_headerParts.size() + 1);
    const QString relationship = m_documentRels.add(officeRelationship("header"_L1), name);
    m_headerParts.emplace_back(
        name, XML_HEAD + QStringLiteral("<w:hdr") + W_NAMESPACES +
                  QStringLiteral("><w:p><w:pPr><w:pStyle w:val=\"Header\"/></w:pPr>") +
                  (shown.isEmpty() ? QString() : textRun(shown, QString())) +
                  QStringLiteral("</w:p></w:hdr>"));
    m_headerOfText.insert(shown, relationship);
    return relationship;
}

bool DocxWriter::evenAndOddHeaders() const {
    return m_book.runningHead == RunningHead::AuthorAndTitle ||
           m_book.runningHead == RunningHead::TitleAndChapter;
}

void DocxWriter::endSection(size_t index) {
    if (index + 1 == m_book.items.size()) {
        return;  // the last section's properties end the body
    }
    m_body.insert(m_lastParagraphProperties, sectionProperties(index));
    m_lastIsParagraph = false;
    m_lastParagraphProperties = -1;
}

QString DocxWriter::sectionProperties(size_t index) const {
    static const ExportItem noItem;  // of the only section of an empty book
    const ExportItem& item = index < m_book.items.size() ? m_book.items.at(index) : noItem;
    const FootnoteContext& notes = item.footnotes;
    QString xml = QStringLiteral("<w:sectPr>") + headerReferences(index) +
                  notesProperties("footnotePr", notes.footnotesBefore,
                                  countAt(m_footnotesBefore, index), countAt(m_footnotesIn, index),
                                  notes.footnoteFormat) +
                  notesProperties("endnotePr", notes.endnotesBefore,
                                  countAt(m_endnotesBefore, index), countAt(m_endnotesIn, index),
                                  notes.endnoteFormat);
    const bool newPage = index > 0 && m_book.textsOnNewPage;
    xml += valueElement("type", newPage ? newPageSectionType(m_book.page.mirrored, item.start)
                                        : QStringLiteral("continuous")) +
           pageProperties(m_book.page);
    if (index < m_itemHeaders.size()) {
        xml += QStringLiteral("<w:titlePg/>");  // the first page of a text without its head
    }
    return xml + QStringLiteral("</w:sectPr>");
}

QString DocxWriter::headerReferences(size_t index) const {
    // The running heads, each kind of page its own (a section without them would take those
    // of the section before); the first page of a text without one, with its number
    const bool heads = index < m_itemHeaders.size();
    const bool evenAndOdd = heads && evenAndOddHeaders();
    QString xml;
    if (heads) {
        xml += partReference("headerReference", "default", m_itemHeaders.at(index).first);
        if (evenAndOdd) {
            xml += partReference("headerReference", "even", m_itemHeaders.at(index).second);
        }
        xml += partReference("headerReference", "first", m_emptyHeader);
    }
    if (!m_footerRelationship.isEmpty()) {
        xml += partReference("footerReference", "default", m_footerRelationship);
        if (evenAndOdd) {
            xml += partReference("footerReference", "even", m_footerRelationship);
        }
        if (heads) {
            xml += partReference("footerReference", "first", m_footerRelationship);
        }
    }
    return xml;
}

}  // namespace kalahari::editor::exporting::docx
