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
#include <QXmlStreamReader>

namespace kalahari::test {

namespace {

/// The namespace of the elements of Word
constexpr QLatin1StringView WORD("http://schemas.openxmlformats.org/wordprocessingml/2006/main");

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
void readProperties(QXmlStreamReader& reader, WordParagraph& paragraph) {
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

/// The element of a paragraph where @p reader is given to @p paragraph: its properties and
/// the text of its runs
void readInParagraph(QXmlStreamReader& reader, WordParagraph& paragraph) {
    if (isWord(reader, u"pPr")) {
        readProperties(reader, paragraph);
    } else if (isWord(reader, u"t")) {
        paragraph.text += reader.readElementText();
    } else if (isWord(reader, u"tab")) {
        paragraph.text += u'\t';
    } else if (isWord(reader, u"br")) {
        const bool page = attributeOf(reader, QLatin1StringView("type")) == u"page";
        paragraph.text += page ? PAGE_BREAK : QChar(u'\n');
    }
}

}  // namespace

WordDocument::WordDocument(const QString& path) {
    const QHash<QString, QByteArray> entries = zipEntries(path);
    readBody(entries.value(QStringLiteral("word/document.xml")));
    readStyles(entries.value(QStringLiteral("word/styles.xml")));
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

void WordDocument::readBody(const QByteArray& xml) {
    QXmlStreamReader reader(xml);
    // The paragraphs being read, the innermost last: a text box has its own in a paragraph
    QList<qsizetype> open;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && isWord(reader, u"p")) {
            open.append(m_paragraphs.size());
            m_paragraphs.append(WordParagraph{});
        } else if (reader.isEndElement() && isWord(reader, u"p") && !open.isEmpty()) {
            open.removeLast();
        } else if (reader.isStartElement() && !open.isEmpty()) {
            readInParagraph(reader, m_paragraphs[open.constLast()]);
        }
    }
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
        }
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
