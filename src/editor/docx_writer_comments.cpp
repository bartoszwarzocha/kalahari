// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_comments.cpp
/// @brief Export to a Word document: the annotations as Word's comments – where they start and
///        end in the text, their authors, dates and texts, and whether they are done

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/annotation.h>

#include <QLatin1Char>
#include <QString>
#include <QStringList>

namespace kalahari::editor::exporting::docx {

namespace {

/// The ids of the last paragraphs of the comments (commentsExtended.xml) start here
constexpr int COMMENT_PARAGRAPH_BASE = 0x10000000;
constexpr int PARAGRAPH_ID_DIGITS = 8;

/// The most initials of an author Word keeps
constexpr qsizetype MAX_INITIALS = 9;

/// The id of the last paragraph of a comment, for its state in commentsExtended.xml
QString commentParagraphId(int comment) {
    return QStringLiteral("%1")
        .arg(COMMENT_PARAGRAPH_BASE + comment, PARAGRAPH_ID_DIGITS, core::HEXADECIMAL_BASE,
             QLatin1Char('0'))
        .toUpper();
}

/// The initials of an author: the first letter of each word
QString initialsOf(const QString& author) {
    QString initials;
    for (const QString& word : author.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        initials += word.at(0).toUpper();
    }
    return initials.left(MAX_INITIALS);
}

/// The paragraphs of a comment: a line of its text each, the mark of the comment first, the
/// last with its id
QString commentParagraphs(int id, const QString& text) {
    const QStringList lines = text.split(QLatin1Char('\n'));
    QString xml;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const bool last = i + 1 == lines.size();
        xml += QStringLiteral("<w:p") +
               (last ? attribute("w14:paraId", commentParagraphId(id)) +
                           QStringLiteral(" w14:textId=\"77777777\"")
                     : QString()) +
               QStringLiteral("><w:pPr><w:pStyle w:val=\"CommentText\"/></w:pPr>");
        if (i == 0) {
            xml += QStringLiteral("<w:r><w:rPr><w:rStyle w:val=\"CommentReference\"/></w:rPr>"
                                  "<w:annotationRef/></w:r>");
        }
        xml += textRun(lines.at(i), QString()) + QStringLiteral("</w:p>");
    }
    return xml;
}

}  // namespace

QString DocxWriter::commentEvents(const ExportText& text, int upTo, Part part) {
    if (!m_book.annotationsAsComments || part != Part::Document) {
        return {};
    }
    // The comments that start by @p upTo, then the ends of those that end by it (an annotation
    // on a place: both at once)
    QString markup;
    for (const AnnotationPlace& place : text.annotations()) {
        if (place.start <= upTo && !m_commentIds.contains(place.annotation.id)) {
            const int id = static_cast<int>(m_comments.size());
            m_commentIds.insert(place.annotation.id, id);
            m_comments.push_back({.id = id, .annotation = place.annotation});
            markup += QStringLiteral("<w:commentRangeStart w:id=\"%1\"/>").arg(id);
        }
    }
    for (const AnnotationPlace& place : text.annotations()) {
        const QString& key = place.annotation.id;
        if (place.end <= upTo && m_commentIds.contains(key) && !m_commentsEnded.contains(key)) {
            m_commentsEnded.insert(key);
            markup += QStringLiteral("<w:commentRangeEnd w:id=\"%1\"/><w:r><w:rPr>"
                                     "<w:rStyle w:val=\"CommentReference\"/></w:rPr>"
                                     "<w:commentReference w:id=\"%1\"/></w:r>")
                          .arg(m_commentIds.value(key));
        }
    }
    return markup;
}

QString DocxWriter::commentsXml() const {
    QString xml = XML_HEAD + QStringLiteral("<w:comments") + W_NAMESPACES +
                  QStringLiteral(" xmlns:w14=\"http://schemas.microsoft.com/office/word/2010/wordml\""
                                 " xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\""
                                 " mc:Ignorable=\"w14\">");
    for (const WordComment& comment : m_comments) {
        xml += commentXml(comment);
    }
    return xml + QStringLiteral("</w:comments>");
}

QString DocxWriter::commentXml(const WordComment& comment) const {
    const Annotation& annotation = comment.annotation;
    QString xml = QStringLiteral("<w:comment w:id=\"%1\"").arg(comment.id) +
                  attribute("w:author", annotation.author.isEmpty() ? QStringLiteral("Kalahari")
                                                                    : annotation.author);
    if (annotation.created.isValid()) {
        xml += attribute("w:date", annotation.created.toUTC().toString(Qt::ISODate));
    }
    if (const QString initials = initialsOf(annotation.author); !initials.isEmpty()) {
        xml += attribute("w:initials", initials);
    }
    // The text after the name of the kind of the annotation, when the export has one
    const QString label = m_book.annotationLabels.value(annotation.kind);
    const QString text = label.isEmpty() ? annotation.text : label + QStringLiteral(": ") + annotation.text;
    return xml + QStringLiteral(">") + commentParagraphs(comment.id, text) +
           QStringLiteral("</w:comment>");
}

QString DocxWriter::commentsExtendedXml() const {
    QString xml = XML_HEAD +
                  QStringLiteral("<w15:commentsEx xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\""
                                 " xmlns:w15=\"http://schemas.microsoft.com/office/word/2012/wordml\" mc:Ignorable=\"w15\">");
    for (const WordComment& comment : m_comments) {
        xml += QStringLiteral("<w15:commentEx w15:paraId=\"%1\" w15:done=\"%2\"/>")
                   .arg(commentParagraphId(comment.id),
                        comment.annotation.done ? QStringLiteral("1") : QStringLiteral("0"));
    }
    return xml + QStringLiteral("</w15:commentsEx>");
}

}  // namespace kalahari::editor::exporting::docx
