// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_contents.cpp
/// @brief Export to a Word document: the table of contents and the list of figures – the
///        headings of the file with the bookmarks their lines go to, Word's field of the table
///        of contents and the lines of the list of figures linked to their captions

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_tables.h>

#include <QChar>
#include <QString>
#include <QTextBlock>
#include <QTextDocument>

#include <algorithm>
#include <cstddef>

namespace kalahari::editor::exporting::docx {

namespace {

/// The longest name of a bookmark Word takes
constexpr qsizetype MAX_BOOKMARK_NAME = 40;

/// A line of a table of contents or figures: a link to the bookmark it goes to
QString contentsLink(const QString& bookmark, const QString& text) {
    return QStringLiteral("<w:hyperlink") + attribute("w:anchor", bookmark) +
           QStringLiteral(" w:history=\"1\">") + textRun(text, QString()) +
           QStringLiteral("</w:hyperlink>");
}

}  // namespace

QString captionBookmark(const QString& id) {
    QString name = QStringLiteral("_KalC_");
    for (const QChar ch : id) {
        name += core::isAsciiLetterOrNumber(ch) ? ch : QChar(u'_');
    }
    return name.left(MAX_BOOKMARK_NAME);
}

void DocxWriter::collectHeadings() {
    // The headings of the file, in its order: the titles and the headings of the texts
    for (size_t index = 0; index < m_book.items.size(); ++index) {
        const ExportItem& item = m_book.items.at(index);
        if (item.kind == ExportItemKind::Contents) {
            continue;
        }
        if (m_withTitle.at(index)) {
            const int level = headingLevelOfStyle(m_book.styles, titleStyleOf(item, m_book.styles));
            addHeading(std::max(1, level), item.title.simplified(), index, -1);
        }
        collectTextHeadings(*m_texts.at(index), index);
    }
}

void DocxWriter::collectTextHeadings(const ExportText& text, size_t item) {
    for (QTextBlock block = text.document().begin(); block.isValid(); block = block.next()) {
        if (tableOf(block) != nullptr || blockObject(block) != TextObject::None) {
            continue;
        }
        const int level = headingLevelOfStyle(m_book.styles, shownStyleOf(m_book.styles, block));
        if (level <= 0) {
            continue;
        }
        if (const QString heading = plainTextOf(block, text); !heading.isEmpty()) {
            addHeading(level, heading, item, block.blockNumber());
        }
    }
}

void DocxWriter::addHeading(int level, const QString& text, size_t item, int block) {
    const QString bookmark = QStringLiteral("_KalH%1").arg(m_headings.size() + 1);
    m_headings.push_back({.level = level, .text = text, .bookmark = bookmark});
    m_headingBookmarks.insert(qMakePair(static_cast<int>(item), block), bookmark);
}

void DocxWriter::writeContents(const ExportItem& item) {
    if (!item.title.trimmed().isEmpty()) {
        appendParagraph(valueElement("pStyle", QStringLiteral("TOCHeading")),
                        textRun(item.title.simplified(), QString()), true);
    }
    // Word's field of the table of contents, filled with the headings until Word updates it
    // (it asks to when the file opens: settings.xml updateFields)
    const QString begin = QStringLiteral(
        "<w:r><w:fldChar w:fldCharType=\"begin\"/></w:r>"
        "<w:r><w:instrText xml:space=\"preserve\"> TOC \\o \"1-3\" \\h \\z \\u </w:instrText></w:r>"
        "<w:r><w:fldChar w:fldCharType=\"separate\"/></w:r>");
    const QString end = QStringLiteral("<w:r><w:fldChar w:fldCharType=\"end\"/></w:r>");
    if (m_headings.empty()) {
        appendParagraph(valueElement("pStyle", QStringLiteral("TOC1")), begin + end, true);
        return;
    }
    for (size_t i = 0; i < m_headings.size(); ++i) {
        const Heading& heading = m_headings.at(i);
        const QString content = (i == 0 ? begin : QString()) +
                                contentsLink(heading.bookmark, heading.text) +
                                (i + 1 == m_headings.size() ? end : QString());
        const int level = std::clamp(heading.level, 1, HEADING_LEVELS);
        appendParagraph(valueElement("pStyle", QStringLiteral("TOC%1").arg(level)), content, true);
    }
}

void DocxWriter::writeFigureList(const ExportText& text, bool topLevel) {
    for (const FigureListRow& row : text.captions().figureList()) {
        const QString content = m_captionIds.contains(row.id)
                                    ? contentsLink(captionBookmark(row.id), row.text)
                                    : textRun(row.text, QString());
        appendParagraph(valueElement("pStyle", QStringLiteral("TableofFigures")), content,
                        topLevel);
    }
}

QString DocxWriter::bookmarked(const QString& name, const QString& content) {
    const int id = m_nextBookmark++;
    return QStringLiteral("<w:bookmarkStart w:id=\"%1\"").arg(id) + attribute("w:name", name) +
           QStringLiteral("/>") + content + QStringLiteral("<w:bookmarkEnd w:id=\"%1\"/>").arg(id);
}

}  // namespace kalahari::editor::exporting::docx
