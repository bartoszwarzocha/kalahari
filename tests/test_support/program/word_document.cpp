// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file word_document.cpp
/// @brief A Word document as Word reads it

#include "kalahari_tests/program/word_document.h"

#include "kalahari_tests/test_support/export_samples.h"

#include <QByteArray>
#include <QLatin1StringView>
#include <QSet>
#include <QStringView>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

namespace kalahari::test {

namespace {

/// The namespace of the elements of Word
constexpr QLatin1StringView WORD("http://schemas.openxmlformats.org/wordprocessingml/2006/main");

/// The namespace of the references of a part of a document to its other parts (r:id)
constexpr QLatin1StringView PARTS(
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships");

/// The kind of the references of the body that go to an address (word/_rels/document.xml.rels)
constexpr QLatin1StringView LINK_REFERENCE(
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink");

/// A page break in the text of a paragraph
constexpr QChar PAGE_BREAK(u'\f');

/// The outline level of Word's body text: no heading
constexpr int BODY_TEXT_LEVEL = 9;

/// The name of Word's own headings before their level: "heading 1"
constexpr QLatin1StringView HEADING_NAME("heading ");

/// Whether the element where @p reader is is w:@p name
bool isWord(const QXmlStreamReader& reader, QStringView name) {
    return reader.namespaceUri() == WORD && reader.name() == name;
}

/// The value of the attribute w:@p name of the element where @p reader is
QString attributeOf(const QXmlStreamReader& reader,
                    QLatin1StringView name = QLatin1StringView("val")) {
    return reader.attributes().value(WORD, name).toString();
}

/// Whether a switch of Word (w:pageBreakBefore) is on: without a value, or with one other
/// than "0", "false" and "off"
bool switchedOn(const QXmlStreamReader& reader) {
    const QString value = attributeOf(reader);
    return value != u"0" && value != u"false" && value != u"off";
}

/// The level of Word's own heading @p name ("heading 2": 2); 0 for another name
int levelOfName(const QString& name) {
    if (!name.startsWith(HEADING_NAME, Qt::CaseInsensitive)) {
        return 0;
    }
    bool number = false;
    const int level = QStringView(name).mid(HEADING_NAME.size()).toInt(&number);
    return number && level >= 1 && level <= BODY_TEXT_LEVEL ? level : 0;
}

/// The properties of a paragraph (w:pPr), where @p reader is, given to @p paragraph: its
/// style, its page break and its line
void readParagraphProperties(QXmlStreamReader& reader, WordParagraph& paragraph) {
    while (reader.readNextStartElement()) {
        if (isWord(reader, u"pStyle")) {
            paragraph.style = attributeOf(reader);
        } else if (isWord(reader, u"pageBreakBefore") && switchedOn(reader)) {
            paragraph.text.prepend(PAGE_BREAK);
        } else if (isWord(reader, u"pBdr")) {
            paragraph.line = true;
        }
        reader.skipCurrentElement();
    }
}

/// The attribute of the value of the property of a run where @p reader is: of w:rFonts the
/// font of the Latin letters, of w:shd the colour that fills it, of the others w:val
QLatin1StringView valueOfProperty(const QXmlStreamReader& reader) {
    if (isWord(reader, u"rFonts")) {
        return QLatin1StringView("ascii");
    }
    if (isWord(reader, u"shd")) {
        return QLatin1StringView("fill");
    }
    return QLatin1StringView("val");
}

/// The properties of a run (w:rPr), where @p reader is, given to @p run: each element by name
/// with its value (valueOfProperty())
void readRunProperties(QXmlStreamReader& reader, WordRun& run) {
    while (reader.readNextStartElement()) {
        run.marks.insert(reader.name().toString(), attributeOf(reader, valueOfProperty(reader)));
        reader.skipCurrentElement();
    }
}

/// @p text added to @p paragraph and to its last run
void addText(WordParagraph& paragraph, const QString& text) {
    paragraph.text += text;
    if (!paragraph.runs.isEmpty()) {
        paragraph.runs.last().text += text;
    }
}

/// The text of the element of a run where @p reader is (w:t, w:tab, w:br) given to
/// @p paragraph
void readText(QXmlStreamReader& reader, WordParagraph& paragraph) {
    if (isWord(reader, u"t")) {
        addText(paragraph, reader.readElementText());
    } else if (isWord(reader, u"tab")) {
        addText(paragraph, QStringLiteral("\t"));
    } else if (isWord(reader, u"br")) {
        const bool page = attributeOf(reader, QLatin1StringView("type")) == u"page";
        addText(paragraph, page ? QString(PAGE_BREAK) : QStringLiteral("\n"));
    }
}

/// The element of a run where @p reader is given to @p run: its formatting or its reference to
/// a note; false for any other element
bool readInRun(QXmlStreamReader& reader, WordRun& run) {
    if (isWord(reader, u"rPr")) {
        readRunProperties(reader, run);
        return true;
    }
    if (isWord(reader, u"footnoteReference") || isWord(reader, u"endnoteReference")) {
        run.marks.insert(reader.name().toString(), attributeOf(reader, QLatin1StringView("id")));
        return true;
    }
    return false;
}

/// The element of a paragraph where @p reader is given to @p paragraph: its properties, its
/// runs, their formatting, their references to notes and their text; a new run goes to
/// @p link
void readInParagraph(QXmlStreamReader& reader, WordParagraph& paragraph, const QString& link) {
    if (isWord(reader, u"pPr")) {
        readParagraphProperties(reader, paragraph);
    } else if (isWord(reader, u"r")) {
        paragraph.runs.append(WordRun{.text = QString(), .marks = {}, .link = link});
    } else if (paragraph.runs.isEmpty() || !readInRun(reader, paragraph.runs.last())) {
        readText(reader, paragraph);
    }
}

/// The paragraphs of a part of a Word document (its body, its notes) as Word reads them, the
/// addresses of its links by the ids of their references
class PartReader {
public:
    PartReader(const QByteArray& xml, const QHash<QString, QString>& links)
        : m_reader(xml), m_links(links) {}

    /// The paragraphs of the part, in their order, those of the tables too
    QList<WordParagraph> read() {
        while (!m_reader.atEnd()) {
            m_reader.readNext();
            if (m_reader.isStartElement()) {
                start();
            } else if (m_reader.isEndElement()) {
                end();
            }
        }
        return m_paragraphs;
    }

private:
    /// The element that starts where the reader is
    void start() {
        if (isWord(m_reader, u"p")) {
            m_open.append(m_paragraphs.size());
            m_paragraphs.append(WordParagraph{});
        } else if (isWord(m_reader, u"hyperlink")) {
            m_link = m_links.value(
                m_reader.attributes().value(PARTS, QLatin1StringView("id")).toString());
        } else if (!m_open.isEmpty()) {
            readInParagraph(m_reader, m_paragraphs[m_open.constLast()], m_link);
        }
    }

    /// The element that ends where the reader is
    void end() {
        if (isWord(m_reader, u"p") && !m_open.isEmpty()) {
            m_open.removeLast();
        } else if (isWord(m_reader, u"hyperlink")) {
            m_link.clear();
        }
    }

    QXmlStreamReader m_reader;
    QHash<QString, QString> m_links;  ///< The addresses of the links by their ids
    QList<WordParagraph> m_paragraphs;
    /// The paragraphs being read, the innermost last: a text box has its own in a paragraph
    QList<qsizetype> m_open;
    QString m_link;  ///< The address of the link being read; empty: none
};

/// The addresses of the links of the body by the ids of their references (@p xml:
/// word/_rels/document.xml.rels)
QHash<QString, QString> linksOf(const QByteArray& xml) {
    QHash<QString, QString> links;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        const QXmlStreamAttributes attributes = reader.attributes();
        if (reader.isStartElement() &&
            attributes.value(QLatin1StringView("Type")) == LINK_REFERENCE) {
            links.insert(attributes.value(QLatin1StringView("Id")).toString(),
                         attributes.value(QLatin1StringView("Target")).toString());
        }
    }
    return links;
}

}  // namespace

WordDocument::WordDocument(const QString& path) {
    const QHash<QString, QByteArray> entries = zipEntries(path);
    m_paragraphs =
        PartReader(entries.value(QStringLiteral("word/document.xml")),
                   linksOf(entries.value(QStringLiteral("word/_rels/document.xml.rels"))))
            .read();
    for (const QString& notes :
         {QStringLiteral("word/footnotes.xml"), QStringLiteral("word/endnotes.xml")}) {
        m_notes << PartReader(entries.value(notes), {}).read();
    }
    readStyles(entries.value(QStringLiteral("word/styles.xml")));
    readComments(entries.value(QStringLiteral("word/comments.xml")));
    readProperties(entries.value(QStringLiteral("docProps/core.xml")));
}

qsizetype WordDocument::find(const QString& text) const {
    for (qsizetype index = 0; index < m_paragraphs.size(); ++index) {
        if (QString(m_paragraphs.at(index).text).remove(PAGE_BREAK).startsWith(text)) {
            return index;
        }
    }
    return -1;
}

QString WordDocument::text() const {
    QString text;
    for (const WordParagraph& paragraph : m_paragraphs) {
        text += paragraph.text + u'\n';
    }
    return text;
}

int WordDocument::headingLevel(const QString& id) const {
    // A style based on itself, as in a damaged document, ends the walk
    QSet<QString> seen;
    for (QString at = id; m_styles.contains(at) && !seen.contains(at);
         at = m_styles.value(at).basedOn) {
        seen.insert(at);
        const Style style = m_styles.value(at);
        if (style.outlineLevel >= 0) {
            return style.outlineLevel < BODY_TEXT_LEVEL ? style.outlineLevel + 1 : 0;
        }
        if (const int level = levelOfName(style.name); level > 0) {
            return level;
        }
    }
    return 0;
}

QString WordDocument::styleName(const QString& id) const {
    return m_styles.value(id).name;
}

const WordRun* WordDocument::run(const QString& paragraph, const QString& text,
                                 const QString& after) const {
    const qsizetype index = find(paragraph);
    if (index < 0) {
        return nullptr;
    }
    QString read;  // The letters of the runs before
    for (const WordRun& each : m_paragraphs.at(index).runs) {
        if (each.text == text && read.endsWith(after)) {
            return &each;
        }
        read += each.text;
    }
    return nullptr;
}

void WordDocument::readStyles(const QByteArray& xml) {
    QXmlStreamReader reader(xml);
    QString id;  // The style being read
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && isWord(reader, u"style")) {
            id.clear();
        } else if (reader.isStartElement() && isWord(reader, u"style")) {
            id = attributeOf(reader, QLatin1StringView("styleId"));
            m_styles.insert(id, {});
        } else if (reader.isStartElement() && !id.isEmpty()) {
            readStyleElement(reader, m_styles[id]);
        } else if (reader.isStartElement() && isWord(reader, u"lang") && m_language.isEmpty()) {
            // Outside the styles: the default formatting of the document
            m_language = attributeOf(reader);
        }
    }
}

void WordDocument::readComments(const QByteArray& xml) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        if (isWord(reader, u"comment")) {
            m_comments.append(
                {.author = attributeOf(reader, QLatin1StringView("author")), .text = QString()});
        } else if (m_comments.isEmpty()) {
            continue;
        } else if (isWord(reader, u"t")) {
            m_comments.last().text += reader.readElementText();
        } else if (isWord(reader, u"p") && !m_comments.last().text.isEmpty()) {
            m_comments.last().text += u'\n';
        }
    }
}

void WordDocument::readProperties(const QByteArray& xml) {
    QXmlStreamReader reader(xml);
    // The properties are the elements in the root one (cp:coreProperties)
    if (!reader.readNextStartElement()) {
        return;
    }
    while (reader.readNextStartElement()) {
        m_properties.insert(reader.name().toString(), reader.readElementText());
    }
}

void WordDocument::readStyleElement(const QXmlStreamReader& reader, Style& style) {
    if (isWord(reader, u"name")) {
        style.name = attributeOf(reader);
    } else if (isWord(reader, u"basedOn")) {
        style.basedOn = attributeOf(reader);
    } else if (isWord(reader, u"outlineLvl")) {
        style.outlineLevel = attributeOf(reader).toInt();
    }
}

}  // namespace kalahari::test
