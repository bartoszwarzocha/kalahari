// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file epub_writer_package.cpp
/// @brief Export to an EPUB e-book: its tables of contents, its cover and its package – the
///        description of the publication – and the files of its archive in their order

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/epub_writer_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QBuffer>
#include <QDateTime>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QUuid>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor::exporting::epub {

namespace {

/// The share of the texts in the progress of the work, in percent
constexpr int TEXTS_SHARE = 90;

}  // namespace

QString EpubWriter::contentsList() const {
    // The headings as lists in lists, by their levels
    if (m_headings.empty()) {
        const QString first = m_documents.empty() ? QString() : m_documents.front().second;
        return QStringLiteral("<ol>\n<li><a") + attribute("href", href(first)) + QLatin1Char('>') +
               xmlEscaped(m_title) + QStringLiteral("</a></li>\n</ol>\n");
    }
    QString out = QStringLiteral("<ol>\n");
    std::vector<int> open;  // the levels of the lists open, the outer one first
    for (const NavHeading& heading : m_headings) {
        const int level = std::clamp(heading.level, 1, HEADING_LEVELS);
        while (open.size() > 1 && open.back() > level) {
            out += QStringLiteral("</li>\n</ol>\n");
            open.pop_back();
        }
        if (!open.empty() && open.back() >= level) {
            out += QStringLiteral("</li>\n");
        } else if (!open.empty()) {
            out += QStringLiteral("\n<ol>\n");
            open.push_back(level);
        } else {
            open.push_back(level);
        }
        out += QStringLiteral("<li><a") + attribute("href", href(heading.target)) +
               QLatin1Char('>') + xmlEscaped(heading.text) + QStringLiteral("</a>");
    }
    while (open.size() > 1) {
        out += QStringLiteral("</li>\n</ol>\n");
        open.pop_back();
    }
    return out + QStringLiteral("</li>\n</ol>\n");
}

QString EpubWriter::navDocument() const {
    QString body;
    QString title = m_title;
    if (m_contentsItem >= 0) {
        const ExportItem& item = m_book.items[static_cast<size_t>(m_contentsItem)];
        title = item.title.simplified();
        body += QStringLiteral("<nav epub:type=\"toc\" role=\"doc-toc\" id=\"toc\">\n");
        if (!title.isEmpty() && m_book.titleHeadings) {
            body += QStringLiteral("<h1") +
                    attribute("class",
                              xmlName(QStringLiteral("s-"), titleStyleOf(item, m_book.styles))) +
                    QLatin1Char('>') + xmlEscaped(title) + QStringLiteral("</h1>\n");
        }
        if (title.isEmpty()) {
            title = m_title;
        }
    } else {
        // Not in the reading order: only the reader's own table of contents
        body += QStringLiteral("<nav epub:type=\"toc\" role=\"doc-toc\" id=\"toc\">\n<h1>") +
                xmlEscaped(m_title) + QStringLiteral("</h1>\n");
    }
    body += contentsList() + QStringLiteral("</nav>\n");

    // The places a reader opens: the cover, the table of contents, the start of the text
    QString landmarks;
    if (!m_coverFile.isEmpty()) {
        landmarks += QStringLiteral("<li><a epub:type=\"cover\"") + attribute("href", m_coverFile) +
                     QLatin1Char('>') + xmlEscaped(m_title) + QStringLiteral("</a></li>\n");
    }
    if (m_contentsItem >= 0) {
        landmarks += QStringLiteral("<li><a epub:type=\"toc\" href=\"#toc\">") + xmlEscaped(title) +
                     QStringLiteral("</a></li>\n");
    }
    const auto start = std::ranges::find_if(m_headings, [](const NavHeading& heading) {
        return heading.target.startsWith(QLatin1String("text/"));
    });
    if (start != m_headings.cend()) {
        landmarks += QStringLiteral("<li><a epub:type=\"bodymatter\"") +
                     attribute("href", start->target) + QLatin1Char('>') + xmlEscaped(start->text) +
                     QStringLiteral("</a></li>\n");
    }
    if (!landmarks.isEmpty()) {
        body += QStringLiteral(
                    "<nav epub:type=\"landmarks\" id=\"landmarks\" hidden=\"hidden\">\n<ol>\n") +
                landmarks + QStringLiteral("</ol>\n</nav>\n");
    }
    return document(title, body, QStringLiteral("nav.xhtml"));
}

QString EpubWriter::ncx() const {
    QString points;
    std::vector<int> open;  // the levels of the points open
    int order = 0;
    int depth = 0;
    for (const NavHeading& heading : m_headings) {
        const int level = std::clamp(heading.level, 1, HEADING_LEVELS);
        while (!open.empty() && open.back() >= level) {
            points += QStringLiteral("</navPoint>\n");
            open.pop_back();
        }
        open.push_back(level);
        depth = std::max(depth, static_cast<int>(open.size()));
        ++order;
        points +=
            QStringLiteral("<navPoint id=\"np%1\" playOrder=\"%1\"><navLabel><text>").arg(order) +
            xmlEscaped(heading.text) + QStringLiteral("</text></navLabel><content") +
            attribute("src", heading.target) + QStringLiteral("/>\n");
    }
    while (!open.empty()) {
        points += QStringLiteral("</navPoint>\n");
        open.pop_back();
    }
    if (points.isEmpty() && !m_documents.empty()) {
        points = QStringLiteral("<navPoint id=\"np1\" playOrder=\"1\"><navLabel><text>") +
                 xmlEscaped(m_title) + QStringLiteral("</text></navLabel><content") +
                 attribute("src", m_documents.front().second) + QStringLiteral("/></navPoint>\n");
        depth = 1;
    }
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\"") +
           attribute("xml:lang", languageTag(m_book.language)) +
           QStringLiteral(">\n<head>\n<meta name=\"dtb:uid\"") +
           attribute("content", identifier()) + QStringLiteral("/>\n<meta name=\"dtb:depth\"") +
           attribute("content", QString::number(std::max(1, depth))) +
           QStringLiteral(
               "/>\n<meta name=\"dtb:totalPageCount\" content=\"0\"/>\n"
               "<meta name=\"dtb:maxPageNumber\" content=\"0\"/>\n</head>\n<docTitle><text>") +
           xmlEscaped(m_title) + QStringLiteral("</text></docTitle>\n<navMap>\n") + points +
           QStringLiteral("</navMap>\n</ncx>\n");
}

QString EpubWriter::identifier() const {
    if (isIsbn(m_book.epub.isbn)) {
        QString isbn;
        for (const QChar ch : m_book.epub.isbn) {
            if (ch.isDigit() || ch == u'X' || ch == u'x') {
                isbn += ch.toUpper();
            }
        }
        return QStringLiteral("urn:isbn:") + isbn;
    }
    QString own = m_book.epub.identifier.trimmed();
    if (const QUuid uuid(own); !uuid.isNull()) {
        return QStringLiteral("urn:uuid:") + uuid.toString(QUuid::WithoutBraces);
    }
    if (!own.isEmpty()) {
        return own;
    }
    // Without one: the same for the same title and author
    static const QUuid urlNamespace(QStringLiteral("{6ba7b811-9dad-11d1-80b4-00c04fd430c8}"));
    return QStringLiteral("urn:uuid:") +
           QUuid::createUuidV5(urlNamespace, m_title + QLatin1Char('\n') + m_book.author)
               .toString(QUuid::WithoutBraces);
}

void EpubWriter::addCover() {
    const QString path = m_book.epub.coverImage;
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    QByteArray data = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    QBuffer buffer(&data);
    const QImageReader reader(&buffer);
    QByteArray format = reader.format().toLower();
    const QImage image = QImage::fromData(data);
    if (image.isNull()) {
        m_coverMissing = true;
        return;
    }
    if (format != "jpeg" && format != "png" && format != "gif") {
        // Not a picture every reader shows: as PNG
        data.clear();
        QBuffer png(&data);
        png.open(QIODevice::WriteOnly);
        image.save(&png, "PNG");
        format = "png";
    }
    const QString extension =
        format == "jpeg" ? QStringLiteral("jpg") : QString::fromLatin1(format);
    const QString picture = QStringLiteral("images/cover.") + extension;
    m_files.emplace_back(picture, data);
    m_resources.push_back({.id = QStringLiteral("cover-image"),
                           .href = picture,
                           .mediaType = QStringLiteral("image/") + QString::fromLatin1(format),
                           .properties = QStringLiteral("cover-image")});
    m_coverFile = QStringLiteral("text/cover.xhtml");
    const QString body = QStringLiteral("<section epub:type=\"cover\" class=\"cover\">\n<img") +
                         attribute("src", QStringLiteral("../") + picture) +
                         attribute("alt", m_title) +
                         QStringLiteral(" role=\"doc-cover\"/>\n</section>\n");
    m_files.emplace_back(m_coverFile, document(m_title, body, m_coverFile).toUtf8());
    m_documents.emplace_back(QStringLiteral("cover"), m_coverFile);
}

QString EpubWriter::packageMetadata() const {
    QString metadata = QStringLiteral("<dc:identifier id=\"book-id\">") + xmlEscaped(identifier()) +
                       QStringLiteral("</dc:identifier>\n<dc:title>") + xmlEscaped(m_title) +
                       QStringLiteral("</dc:title>\n");
    if (!m_book.author.trimmed().isEmpty()) {
        metadata += QStringLiteral("<dc:creator>") + xmlEscaped(m_book.author.simplified()) +
                    QStringLiteral("</dc:creator>\n");
    }
    metadata += QStringLiteral("<dc:language>") + languageTag(m_book.language) +
                QStringLiteral("</dc:language>\n");
    if (!m_book.epub.description.trimmed().isEmpty()) {
        metadata += QStringLiteral("<dc:description>") +
                    xmlEscaped(m_book.epub.description.trimmed()) +
                    QStringLiteral("</dc:description>\n");
    }
    if (!m_book.epub.publisher.trimmed().isEmpty()) {
        metadata += QStringLiteral("<dc:publisher>") +
                    xmlEscaped(m_book.epub.publisher.simplified()) +
                    QStringLiteral("</dc:publisher>\n");
    }
    const QDateTime modified =
        m_book.epub.modified.isValid() ? m_book.epub.modified : QDateTime::currentDateTimeUtc();
    metadata += QStringLiteral("<meta property=\"dcterms:modified\">") +
                modified.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ssZ")) +
                QStringLiteral("</meta>\n");
    if (!m_coverFile.isEmpty()) {
        metadata += QStringLiteral("<meta name=\"cover\" content=\"cover-image\"/>\n");
    }
    return metadata + accessibilityMetadata();
}

QString EpubWriter::accessibilityMetadata() const {
    // What the book offers a reader who does not see, or does not see well
    QString metadata;
    const bool pictures = m_imagesWritten > 0 || !m_coverFile.isEmpty();
    const auto meta = [&metadata](const char* property, const QString& value) {
        metadata += QStringLiteral("<meta property=\"schema:") + QLatin1String(property) +
                    QStringLiteral("\">") + value + QStringLiteral("</meta>\n");
    };
    meta("accessMode", QStringLiteral("textual"));
    if (pictures) {
        meta("accessMode", QStringLiteral("visual"));
    }
    meta("accessModeSufficient",
         m_imagesWithoutText ? QStringLiteral("textual,visual") : QStringLiteral("textual"));
    meta("accessibilityFeature", QStringLiteral("structuralNavigation"));
    meta("accessibilityFeature", QStringLiteral("tableOfContents"));
    meta("accessibilityFeature", QStringLiteral("readingOrder"));
    if (m_imagesWritten > 0 && !m_imagesWithoutText) {
        meta("accessibilityFeature", QStringLiteral("alternativeText"));
    }
    meta("accessibilityHazard", QStringLiteral("none"));
    return metadata;
}

QString EpubWriter::packageManifest() const {
    QString manifest = QStringLiteral(
        "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" "
        "properties=\"nav\"/>\n"
        "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>\n"
        "<item id=\"css\" href=\"styles/book.css\" media-type=\"text/css\"/>\n");
    for (const auto& [id, file] : m_documents) {
        if (id != QLatin1String("nav")) {
            manifest += QStringLiteral("<item") + attribute("id", id) + attribute("href", file) +
                        QStringLiteral(" media-type=\"application/xhtml+xml\"/>\n");
        }
    }
    for (const Resource& resource : m_resources) {
        manifest += QStringLiteral("<item") + attribute("id", resource.id) +
                    attribute("href", resource.href) + attribute("media-type", resource.mediaType) +
                    (resource.properties.isEmpty() ? QString()
                                                   : attribute("properties", resource.properties)) +
                    QStringLiteral("/>\n");
    }
    return manifest;
}

QString EpubWriter::packageDocument() const {
    QString spine;
    for (const auto& [id, file] : m_documents) {
        spine += QStringLiteral("<itemref") + attribute("idref", id) + QStringLiteral("/>\n");
    }
    return QStringLiteral(
               "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" "
               "unique-identifier=\"book-id\"") +
           attribute("xml:lang", languageTag(m_book.language)) +
           QStringLiteral(">\n<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">\n") +
           packageMetadata() + QStringLiteral("</metadata>\n<manifest>\n") + packageManifest() +
           QStringLiteral("</manifest>\n<spine toc=\"ncx\">\n") + spine +
           QStringLiteral("</spine>\n</package>\n");
}

std::vector<std::pair<QString, QByteArray>> EpubWriter::build(ExportResult* result) {
    prepare();
    addFonts();
    addCover();
    const size_t count = m_book.items.size();
    for (size_t index = 0; index < count; ++index) {
        const ExportItem& item = m_book.items[index];
        if (std::cmp_equal(index, m_contentsItem)) {
            m_documents.emplace_back(QStringLiteral("nav"), QStringLiteral("nav.xhtml"));
        } else if (item.kind != ExportItemKind::Group || m_withTitle[index]) {
            // A part without its title has nothing to show
            m_files.emplace_back(fileOf(index), itemDocument(index).toUtf8());
            m_documents.emplace_back(QStringLiteral("item-") + fileNumber(index + 1),
                                     fileOf(index));
        }
        if (m_progress) {
            m_progress(static_cast<int>(TEXTS_SHARE * (index + 1) / std::max<size_t>(1, count)));
        }
    }
    if (!m_bookEndnotes.empty()) {
        m_file = QStringLiteral("text/endnotes.xhtml");
        const QString body = notesOf(m_bookEndnotes);
        m_files.emplace_back(m_file, document(m_title, body, m_file).toUtf8());
        m_documents.emplace_back(QStringLiteral("endnotes"), m_file);
    }
    m_file = QStringLiteral("nav.xhtml");
    m_files.emplace_back(m_file, navDocument().toUtf8());
    m_files.emplace_back(QStringLiteral("styles/book.css"), styleCss().toUtf8());
    m_files.emplace_back(QStringLiteral("toc.ncx"), ncx().toUtf8());
    m_files.emplace_back(QStringLiteral("content.opf"), packageDocument().toUtf8());

    // The archive: its type first and as it is, the container, the publication
    std::vector<std::pair<QString, QByteArray>> archive;
    archive.emplace_back(QStringLiteral("mimetype"), QByteArray("application/epub+zip"));
    archive.emplace_back(
        QStringLiteral("META-INF/container.xml"),
        QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                   "<container version=\"1.0\" "
                   "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">\n"
                   "<rootfiles>\n<rootfile full-path=\"OEBPS/content.opf\" "
                   "media-type=\"application/oebps-package+xml\"/>\n</rootfiles>\n</container>\n"));
    for (auto& [name, data] : m_files) {
        archive.emplace_back(QStringLiteral("OEBPS/") + name, std::move(data));
    }
    if (result != nullptr) {
        result->images = m_imagesWritten;
        result->missingImages = m_missingImages;
        result->coverMissing = m_coverMissing;
        result->fontNotEmbedded = m_fontNotEmbedded;
    }
    return archive;
}

}  // namespace kalahari::editor::exporting::epub
