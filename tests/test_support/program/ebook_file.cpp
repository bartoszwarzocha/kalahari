// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file ebook_file.cpp
/// @brief An e-book (EPUB) as a reader of e-books reads it

#include "kalahari_tests/program/ebook_file.h"

#include "kalahari_tests/test_support/export_samples.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QByteArray>
#include <QDir>
#include <QHash>
#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QXmlStreamAttribute>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

namespace kalahari::test {

namespace {

/// The namespace of the data of a package (Dublin Core)
constexpr QLatin1StringView DUBLIN_CORE("http://purl.org/dc/elements/1.1/");

/// The element where @p reader is, with its attributes by their names
EbookElement elementAt(const QXmlStreamReader& reader) {
    EbookElement element{.name = reader.name().toString(), .attributes = {}};
    for (const QXmlStreamAttribute& attribute : reader.attributes()) {
        element.attributes.insert(attribute.qualifiedName().toString(),
                                  attribute.value().toString());
    }
    return element;
}

/// The path in the e-book of @p href of a file in @p folder
QString pathOf(const QString& folder, const QString& href) {
    return QDir::cleanPath(folder + href.section(u'#', 0, 0));
}

/// The contents of the navigation document @p xml: the links of its table of contents, each
/// as deep as its list
QList<EbookEntry> tableOfContents(const QByteArray& xml) {
    QList<EbookEntry> entries;
    QXmlStreamReader reader(xml);
    bool inTable = false;  // In the nav of the table of contents
    int lists = 0;         // The lists around the link
    while (!reader.atEnd()) {
        reader.readNext();
        const QStringView name = reader.name();
        const bool element = reader.isStartElement() || reader.isEndElement();
        if (reader.isStartElement() && name == u"nav") {
            inTable = elementAt(reader).attributes.value(QStringLiteral("epub:type")) ==
                      u"toc";
        } else if (reader.isEndElement() && name == u"nav") {
            inTable = false;
        } else if (!inTable || !element) {
            continue;
        } else if (name == u"ol") {
            lists += reader.isStartElement() ? 1 : -1;
        } else if (reader.isStartElement() && name == u"a") {
            entries.append({.title = reader.readElementText(
                                QXmlStreamReader::IncludeChildElements),
                            .level = lists - 1});
        }
    }
    return entries;
}

}  // namespace

EbookFile::EbookFile(const QString& path) : m_files(zipEntries(path)) {
    QXmlStreamReader container(m_files.value(QStringLiteral("META-INF/container.xml")));
    QString package;
    while (!container.atEnd() && package.isEmpty()) {
        container.readNext();
        if (container.isStartElement() && container.name() == u"rootfile") {
            package = container.attributes().value(QLatin1StringView("full-path")).toString();
        }
    }
    INFO("The package of the e-book " << path.toStdString());
    REQUIRE(m_files.contains(package));
    readPackage(package);
}

void EbookFile::readPackage(const QString& path) {
    const QString folder = path.left(path.lastIndexOf(u'/') + 1);
    QHash<QString, QString> paths;  // The paths of the files by their ids
    QXmlStreamReader reader(m_files.value(path));
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        const QXmlStreamAttributes attributes = reader.attributes();
        if (reader.namespaceUri() == DUBLIN_CORE) {
            m_data[reader.name().toString()] << reader.readElementText();
        } else if (reader.name() == u"item") {
            const QString id = attributes.value(QLatin1StringView("id")).toString();
            paths.insert(id,
                         pathOf(folder, attributes.value(QLatin1StringView("href")).toString()));
            m_items.append(
                {.id = id,
                 .path = paths.value(id),
                 .mediaType = attributes.value(QLatin1StringView("media-type")).toString(),
                 .properties = attributes.value(QLatin1StringView("properties")).toString()});
        } else if (reader.name() == u"itemref") {
            m_pages << paths.value(attributes.value(QLatin1StringView("idref")).toString());
        }
    }
}

qsizetype EbookFile::pageWith(const QString& text) const {
    for (qsizetype page = 0; page < m_pages.size(); ++page) {
        const QList<EbookRun> all = runs(page);
        QString read;
        for (const EbookRun& each : all) {
            read += each.text;
        }
        if (read.contains(text)) {
            return page;
        }
    }
    return -1;
}

QList<EbookRun> EbookFile::runs(qsizetype page) const {
    QList<EbookRun> runs;
    QList<EbookElement> around;
    QXmlStreamReader reader(m_files.value(m_pages.value(page)));
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            around.append(elementAt(reader));
        } else if (reader.isEndElement() && !around.isEmpty()) {
            around.removeLast();
        } else if (reader.isCharacters() && !reader.isWhitespace()) {
            runs.append({.text = reader.text().toString(), .elements = around});
        }
    }
    return runs;
}

EbookRun EbookFile::run(qsizetype page, const QString& text, const QString& after) const {
    QString read;  // The letters of the runs before
    for (const EbookRun& each : runs(page)) {
        if (each.text == text && read.endsWith(after)) {
            return each;
        }
        read += each.text;
    }
    return {};
}

QList<EbookElement> EbookFile::elements(qsizetype page, QStringView name) const {
    QList<EbookElement> found;
    QXmlStreamReader reader(m_files.value(m_pages.value(page)));
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == name) {
            found.append(elementAt(reader));
        }
    }
    return found;
}

QString EbookFile::styles() const {
    QString styles;
    for (const EbookItem& item : m_items) {
        if (item.mediaType == u"text/css") {
            styles += QString::fromUtf8(m_files.value(item.path)) + u'\n';
        }
    }
    return styles;
}

QList<EbookEntry> EbookFile::contents() const {
    return tableOfContents(fileFor(u"nav"));
}

QList<EbookEntry> EbookFile::olderContents() const {
    QByteArray ncx;
    for (const EbookItem& item : m_items) {
        if (item.mediaType == u"application/x-dtbncx+xml") {
            ncx = m_files.value(item.path);
        }
    }
    QList<EbookEntry> entries;
    QXmlStreamReader reader(ncx);
    int depth = 0;  // The points of the map around the label
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.name() == u"navPoint") {
            depth += reader.isStartElement() ? 1 : -1;
        } else if (reader.isStartElement() && reader.name() == u"navLabel") {
            entries.append({.title = reader.readElementText(
                                QXmlStreamReader::IncludeChildElements),
                            .level = depth - 1});
        }
    }
    return entries;
}

QByteArray EbookFile::fileFor(QStringView properties) const {
    for (const EbookItem& item : m_items) {
        if (item.properties.split(u' ').contains(properties)) {
            return m_files.value(item.path);
        }
    }
    return {};
}

}  // namespace kalahari::test
