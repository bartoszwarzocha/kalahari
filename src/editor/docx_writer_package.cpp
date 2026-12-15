// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_package.cpp
/// @brief Export to a Word document: its package – the relationships of its parts, the
///        settings of the document, the types of its parts, its properties and its files in
///        their order

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/text_footnotes.h>

#include <QByteArray>
#include <QDateTime>
#include <QLatin1String>
#include <QPair>
#include <QString>

#include <algorithm>
#include <utility>
#include <vector>

namespace kalahari::editor::exporting::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The namespace of the types of the relationships between the parts of Office documents
constexpr QLatin1StringView OFFICE_RELATIONSHIPS{
    "http://schemas.openxmlformats.org/officeDocument/2006/relationships/"};

/// The start of the content types of the parts of WordprocessingML
constexpr QLatin1StringView WORDPROCESSINGML{
    "application/vnd.openxmlformats-officedocument.wordprocessingml."};

/// The settings of the notes of the document: the formats of their numbers (the first item's)
/// and where the endnotes go, with the separators of the notes from the text
QString notesSettings(const BookExport& book) {
    static const FootnoteContext noNotes;  // of an empty book
    const FootnoteContext& notes = book.items.empty() ? noNotes : book.items.front().footnotes;
    return QStringLiteral("<w:footnotePr>") +
           valueElement("numFmt", noteFormatValue(notes.footnoteFormat)) +
           QStringLiteral("<w:footnote w:id=\"-1\"/><w:footnote w:id=\"0\"/></w:footnotePr>"
                          "<w:endnotePr>") +
           valueElement("pos", book.endnotesAtBookEnd ? QStringLiteral("docEnd")
                                                      : QStringLiteral("sectEnd")) +
           valueElement("numFmt", noteFormatValue(notes.endnoteFormat)) +
           QStringLiteral("<w:endnote w:id=\"-1\"/><w:endnote w:id=\"0\"/></w:endnotePr>");
}

/// The content type of a part of the package
QString contentOverride(const QString& part, const QString& type) {
    return QStringLiteral("<Override") + attribute("PartName", part) +
           attribute("ContentType", type) + QStringLiteral("/>");
}

/// The relationships of the package: its document and its properties
QString packageRelationships() {
    Relationships package;
    package.add(officeRelationship("officeDocument"_L1), QStringLiteral("word/document.xml"));
    package.add(QStringLiteral("http://schemas.openxmlformats.org/package/2006/relationships/"
                               "metadata/core-properties"),
                QStringLiteral("docProps/core.xml"));
    package.add(officeRelationship("extended-properties"_L1), QStringLiteral("docProps/app.xml"));
    return package.xml();
}

/// The properties of the document: the book's title, author and language, and when the file
/// was made
QString coreProperties(const BookExport& book) {
    QString core = XML_HEAD + QStringLiteral(
        "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\""
        " xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\""
        " xmlns:dcmitype=\"http://purl.org/dc/dcmitype/\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\">");
    const auto element = [&core](const char* name, const QString& value) {
        if (!value.isEmpty()) {
            core += QStringLiteral("<%1>").arg(QLatin1String(name)) + xmlEscaped(value) +
                    QStringLiteral("</%1>").arg(QLatin1String(name));
        }
    };
    element("dc:title", book.title);
    element("dc:creator", book.author);
    element("dc:language", wordLanguage(book.language));
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    return core + QStringLiteral("<dcterms:created xsi:type=\"dcterms:W3CDTF\">") + now +
           QStringLiteral("</dcterms:created><dcterms:modified xsi:type=\"dcterms:W3CDTF\">") +
           now + QStringLiteral("</dcterms:modified></cp:coreProperties>");
}

/// The properties of the program that made the document
QString appProperties() {
    return XML_HEAD + QStringLiteral(
        "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
        "<Application>Kalahari</Application></Properties>");
}

}  // namespace

QString officeRelationship(QLatin1StringView name) {
    return QString(OFFICE_RELATIONSHIPS) + name;
}

QString Relationships::add(const QString& type, const QString& target, bool external) {
    const QPair<QString, QString> key(type, target);
    if (const auto found = ids.constFind(key); found != ids.constEnd()) {
        return found.value();
    }
    const QString id = QStringLiteral("rId%1").arg(next++);
    entries << QStringLiteral("<Relationship") + attribute("Id", id) + attribute("Type", type) +
                   attribute("Target", target) +
                   (external ? QStringLiteral(" TargetMode=\"External\"") : QString()) +
                   QStringLiteral("/>");
    ids.insert(key, id);
    return id;
}

QString Relationships::xml() const {
    return XML_HEAD +
           QStringLiteral("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">") +
           entries.join(QString()) + QStringLiteral("</Relationships>");
}

Relationships& DocxWriter::relationshipsOf(Part part) {
    switch (part) {
        case Part::Footnotes: return m_footnoteRels;
        case Part::Endnotes: return m_endnoteRels;
        case Part::Comments: return m_commentRels;
        case Part::Document: break;
    }
    return m_documentRels;
}

QString DocxWriter::settingsXml() const {
    QString xml = XML_HEAD + QStringLiteral("<w:settings") + W_NAMESPACES + QStringLiteral(">");
    if (m_book.page.mirrored) {
        xml += QStringLiteral("<w:mirrorMargins/>");
    }
    xml += QStringLiteral("<w:defaultTabStop w:val=\"708\"/>");
    if (evenAndOddHeaders()) {
        xml += QStringLiteral("<w:evenAndOddHeaders/>");
    }
    // Word fills the table of contents when the file opens
    if (std::ranges::any_of(m_book.items, [](const ExportItem& item) {
            return item.kind == ExportItemKind::Contents;
        })) {
        xml += QStringLiteral("<w:updateFields w:val=\"true\"/>");
    }
    // A line ended by a line break is not justified, as in the editor
    xml += notesSettings(m_book) +
           QStringLiteral("<w:compat><w:doNotExpandShiftReturn/><w:compatSetting "
                          "w:name=\"compatibilityMode\" w:uri=\"http://schemas.microsoft.com/office/word\" "
                          "w:val=\"15\"/></w:compat>");
    if (const QString language = wordLanguage(m_book.language); !language.isEmpty()) {
        xml += QStringLiteral("<w:themeFontLang") + attribute("w:val", language) + QStringLiteral("/>");
    }
    return xml + QStringLiteral("</w:settings>");
}

QString DocxWriter::contentTypesXml() const {
    QString types = XML_HEAD + QStringLiteral(
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>");
    for (const QString& extension : m_extensions) {
        types += QStringLiteral("<Default") + attribute("Extension", extension) +
                 attribute("ContentType", QStringLiteral("image/") + extension) + QStringLiteral("/>");
    }
    const auto wordPart = [&types](const QString& name, const char* type) {
        types += contentOverride(QStringLiteral("/word/") + name, QString(WORDPROCESSINGML) + QLatin1String(type));
    };
    wordPart(QStringLiteral("document.xml"), "document.main+xml");
    wordPart(QStringLiteral("styles.xml"), "styles+xml");
    wordPart(QStringLiteral("settings.xml"), "settings+xml");
    wordPart(QStringLiteral("footnotes.xml"), "footnotes+xml");
    wordPart(QStringLiteral("endnotes.xml"), "endnotes+xml");
    if (!m_abstractNums.empty()) {
        wordPart(QStringLiteral("numbering.xml"), "numbering+xml");
    }
    if (!m_comments.empty()) {
        wordPart(QStringLiteral("comments.xml"), "comments+xml");
        wordPart(QStringLiteral("commentsExtended.xml"), "commentsExtended+xml");
    }
    if (!m_footerRelationship.isEmpty()) {
        wordPart(QStringLiteral("footer1.xml"), "footer+xml");
    }
    for (const auto& header : m_headerParts) {
        wordPart(header.first, "header+xml");
    }
    types += contentOverride(QStringLiteral("/docProps/core.xml"),
                             QStringLiteral("application/vnd.openxmlformats-package.core-properties+xml"));
    types += contentOverride(QStringLiteral("/docProps/app.xml"),
                             QStringLiteral("application/vnd.openxmlformats-officedocument.extended-properties+xml"));
    return types + QStringLiteral("</Types>");
}

std::vector<std::pair<QString, QByteArray>> DocxWriter::packageFiles() {
    // The last section's properties end the body
    const QString document = XML_HEAD + QStringLiteral("<w:document") + W_NAMESPACES +
                             QStringLiteral("><w:body>") + m_body +
                             sectionProperties(m_book.items.empty() ? 0 : m_book.items.size() - 1) +
                             QStringLiteral("</w:body></w:document>");
    const bool lists = !m_abstractNums.empty();
    const bool comments = !m_comments.empty();
    for (const QLatin1StringView part : {"styles"_L1, "settings"_L1, "footnotes"_L1, "endnotes"_L1}) {
        m_documentRels.add(officeRelationship(part), part + QStringLiteral(".xml"));
    }
    if (lists) {
        m_documentRels.add(officeRelationship("numbering"_L1), QStringLiteral("numbering.xml"));
    }
    if (comments) {
        m_documentRels.add(officeRelationship("comments"_L1), QStringLiteral("comments.xml"));
        m_documentRels.add(
            QStringLiteral("http://schemas.microsoft.com/office/2011/relationships/commentsExtended"),
            QStringLiteral("commentsExtended.xml"));
    }

    std::vector<std::pair<QString, QByteArray>> files;
    const auto add = [&files](const QString& name, const QString& xml) {
        files.emplace_back(name, xml.toUtf8());
    };
    add(QStringLiteral("[Content_Types].xml"), contentTypesXml());
    add(QStringLiteral("_rels/.rels"), packageRelationships());
    add(QStringLiteral("docProps/core.xml"), coreProperties(m_book));
    add(QStringLiteral("docProps/app.xml"), appProperties());
    add(QStringLiteral("word/document.xml"), document);
    add(QStringLiteral("word/_rels/document.xml.rels"), m_documentRels.xml());
    add(QStringLiteral("word/styles.xml"), stylesXml());
    add(QStringLiteral("word/settings.xml"), settingsXml());
    add(QStringLiteral("word/footnotes.xml"), notesXml(false));
    add(QStringLiteral("word/endnotes.xml"), notesXml(true));
    if (!m_footnoteRels.entries.isEmpty()) {
        add(QStringLiteral("word/_rels/footnotes.xml.rels"), m_footnoteRels.xml());
    }
    if (!m_endnoteRels.entries.isEmpty()) {
        add(QStringLiteral("word/_rels/endnotes.xml.rels"), m_endnoteRels.xml());
    }
    if (lists) {
        add(QStringLiteral("word/numbering.xml"), numberingXml());
    }
    if (comments) {
        add(QStringLiteral("word/comments.xml"), commentsXml());
        add(QStringLiteral("word/commentsExtended.xml"), commentsExtendedXml());
        if (!m_commentRels.entries.isEmpty()) {
            add(QStringLiteral("word/_rels/comments.xml.rels"), m_commentRels.xml());
        }
    }
    if (!m_footerRelationship.isEmpty()) {
        add(QStringLiteral("word/footer1.xml"), footerXml());
    }
    for (const auto& [name, header] : m_headerParts) {
        add(QStringLiteral("word/") + name, header);
    }
    for (auto& media : m_media) {
        files.push_back(std::move(media));
    }
    return files;
}

}  // namespace kalahari::editor::exporting::docx
