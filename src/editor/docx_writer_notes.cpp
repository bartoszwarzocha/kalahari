// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_notes.cpp
/// @brief Export to a Word document: the footnotes and endnotes – their numbers in the text,
///        their paragraphs in the formats and links of their runs, and their parts

#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_link.h>

#include <QLatin1String>
#include <QString>
#include <QTextCharFormat>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace kalahari::editor::exporting::docx {

namespace {

/// The names of the elements and styles of a kind of note
struct NoteNames {
    QLatin1StringView root;       ///< The element of its part
    QLatin1StringView element;    ///< The element of a note
    QLatin1StringView reference;  ///< The element of its number in the text
    QLatin1StringView style;      ///< The style of its paragraphs
    QLatin1StringView mark;       ///< Its number at its start
    QLatin1StringView markStyle;  ///< The style of its numbers
};

constexpr NoteNames FOOTNOTE{.root = QLatin1StringView("w:footnotes"),
                             .element = QLatin1StringView("w:footnote"),
                             .reference = QLatin1StringView("footnoteReference"),
                             .style = QLatin1StringView("FootnoteText"),
                             .mark = QLatin1StringView("<w:footnoteRef/>"),
                             .markStyle = QLatin1StringView("FootnoteReference")};

constexpr NoteNames ENDNOTE{.root = QLatin1StringView("w:endnotes"),
                            .element = QLatin1StringView("w:endnote"),
                            .reference = QLatin1StringView("endnoteReference"),
                            .style = QLatin1StringView("EndnoteText"),
                            .mark = QLatin1StringView("<w:endnoteRef/>"),
                            .markStyle = QLatin1StringView("EndnoteReference")};

const NoteNames& namesOf(bool endnote) {
    return endnote ? ENDNOTE : FOOTNOTE;
}

/// A run in the style of the numbers of notes
QString markRun(const NoteNames& names, const QString& content) {
    return QStringLiteral("<w:r><w:rPr>") + valueElement("rStyle", names.markStyle) +
           QStringLiteral("</w:rPr>") + content + QStringLiteral("</w:r>");
}

}  // namespace

QString noteFormatValue(NoteNumberFormat format) {
    switch (format) {
        case NoteNumberFormat::Decimal: return QStringLiteral("decimal");
        case NoteNumberFormat::LowerAlpha: return QStringLiteral("lowerLetter");
        case NoteNumberFormat::UpperAlpha: return QStringLiteral("upperLetter");
        case NoteNumberFormat::LowerRoman: return QStringLiteral("lowerRoman");
        case NoteNumberFormat::UpperRoman: return QStringLiteral("upperRoman");
        case NoteNumberFormat::Symbols: return QStringLiteral("chicago");  // *, †, ‡, §, **
    }
    return QStringLiteral("decimal");
}

QString DocxWriter::noteReference(const Footnote& note) {
    const bool endnote = note.kind == NoteKind::Endnote;
    const int id = m_nextNote++;
    if (endnote) {
        m_endnotes << noteXml(note, id, true);
        ++m_endnotesWritten;
    } else {
        m_footnotes << noteXml(note, id, false);
        ++m_footnotesWritten;
    }
    const NoteNames& names = namesOf(endnote);
    return markRun(names, QStringLiteral("<w:") + names.reference +
                              QStringLiteral(" w:id=\"%1\"/>").arg(id));
}

QString DocxWriter::noteXml(const Footnote& note, int id, bool endnote) {
    const NoteNames& names = namesOf(endnote);
    const Part part = endnote ? Part::Endnotes : Part::Footnotes;
    QString xml = QStringLiteral("<") + names.element + QStringLiteral(" w:id=\"%1\">").arg(id);
    // The number of the note starts its first paragraph
    QString number = markRun(names, names.mark) +
                     QStringLiteral("<w:r><w:t xml:space=\"preserve\"> </w:t></w:r>");
    for (const NoteParagraph& paragraph : noteParagraphs(note.content)) {
        xml += QStringLiteral("<w:p><w:pPr>") + valueElement("pStyle", names.style) +
               QStringLiteral("</w:pPr>") + number + noteRuns(paragraph, part) +
               QStringLiteral("</w:p>");
        number.clear();
    }
    return xml + QStringLiteral("</") + names.element + QStringLiteral(">");
}

QString DocxWriter::noteRuns(const NoteParagraph& paragraph, Part part) {
    // The text in the formats of its runs; the rest plain
    std::vector<FormatRun> runs = paragraph.formats;
    std::ranges::sort(runs, {}, &FormatRun::start);
    const auto length = static_cast<size_t>(paragraph.text.size());
    const auto text = [&paragraph](size_t from, size_t to) {
        return to > from ? paragraph.text.mid(static_cast<qsizetype>(from),
                                              static_cast<qsizetype>(to - from))
                         : QString();
    };
    QString content;
    size_t at = 0;
    for (const FormatRun& run : runs) {
        const size_t start = std::min(run.start, length);
        if (start < at) {
            continue;  // over the run before it
        }
        const size_t end = std::min(run.end, length);
        content += linkedRun(text(at, start), QTextCharFormat(), part) +
                   linkedRun(text(start, end), run.format, part);
        at = end;
    }
    return content + linkedRun(text(at, length), QTextCharFormat(), part);
}

QString DocxWriter::linkedRun(const QString& text, const QTextCharFormat& format, Part part) {
    if (text.isEmpty()) {
        return {};
    }
    const QString address = linkAddressOf(format);
    if (!isOpenableLinkAddress(address)) {
        return textRun(text, runProperties(format));
    }
    return hyperlinkStart(address, part) + textRun(text, runProperties(format, HYPERLINK_STYLE)) +
           QStringLiteral("</w:hyperlink>");
}

QString DocxWriter::notesXml(bool endnotes) const {
    const NoteNames& names = namesOf(endnotes);
    QString xml = XML_HEAD + QStringLiteral("<") + names.root + W_NAMESPACES + QStringLiteral(">");
    xml += QStringLiteral("<%1 w:type=\"separator\" w:id=\"-1\"><w:p><w:pPr><w:spacing w:after=\"0\" "
                          "w:line=\"240\" w:lineRule=\"auto\"/><w:ind w:firstLine=\"0\"/></w:pPr><w:r>"
                          "<w:separator/></w:r></w:p></%1>")
               .arg(names.element);
    xml += QStringLiteral("<%1 w:type=\"continuationSeparator\" w:id=\"0\"><w:p><w:pPr><w:spacing "
                          "w:after=\"0\" w:line=\"240\" w:lineRule=\"auto\"/><w:ind w:firstLine=\"0\"/>"
                          "</w:pPr><w:r><w:continuationSeparator/></w:r></w:p></%1>")
               .arg(names.element);
    for (const QString& note : endnotes ? m_endnotes : m_footnotes) {
        xml += note;
    }
    return xml + QStringLiteral("</") + names.root + QStringLiteral(">");
}

}  // namespace kalahari::editor::exporting::docx
