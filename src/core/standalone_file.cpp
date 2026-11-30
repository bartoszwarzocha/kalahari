// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file standalone_file.cpp
/// @brief Chapters and plain text files opened on their own, outside a book project

#include <kalahari/core/standalone_file.h>

#include <kalahari/core/chapter_document.h>
#include <kalahari/core/text_file.h>
#include <kalahari/editor/clipboard_handler.h>

#include <QFileInfo>
#include <QXmlStreamReader>

#include <optional>

namespace kalahari::core {

StandaloneFile::Type StandaloneFile::typeOf(const QString& path) {
    const QString suffix = QFileInfo(path).suffix();
    if (suffix.compare(QLatin1String("kchapter"), Qt::CaseInsensitive) == 0) {
        return Type::Chapter;
    }
    if (suffix.compare(QLatin1String("txt"), Qt::CaseInsensitive) == 0) {
        return Type::PlainText;
    }
    return Type::Unsupported;
}

StandaloneFile::TextLoss StandaloneFile::lostAsText(const QString& kml) {
    // The text of a plain text file is its paragraphs: any other element of the content, and
    // a paragraph with an alignment of its own, would be lost
    TextLoss lost;
    QXmlStreamReader reader(kml);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        const QStringView name = reader.name();
        if (name == u"annotations" || name == u"annotation" || name == u"anchor") {
            lost.annotations = true;
        } else if (name != u"kml" && (name != u"p" || !reader.attributes().isEmpty())) {
            lost.formatting = true;
        }
    }
    return lost;
}

std::optional<StandaloneFile> StandaloneFile::open(const QString& path, QString& kml,
                                                   QString* error) {
    StandaloneFile file;
    file.m_path = path;
    file.m_type = typeOf(path);
    switch (file.m_type) {
    case Type::Chapter: {
        const auto chapter = ChapterDocument::load(path);
        if (!chapter) {
            return std::nullopt;
        }
        kml = chapter->kml();
        return file;
    }
    case Type::PlainText: {
        const auto content = readTextFile(path, error);
        if (!content) {
            return std::nullopt;
        }
        kml = editor::ClipboardHandler::textToKml(content->text);
        file.m_textFormat = content->format;
        return file;
    }
    case Type::Unsupported:
        break;
    }
    return std::nullopt;
}

bool StandaloneFile::save(const QString& kml, const QString& text, QString* error) {
    return saveAs(m_path, kml, text, error);
}

bool StandaloneFile::saveAs(const QString& path, const QString& kml, const QString& text,
                            QString* error) {
    const Type type = typeOf(path);
    switch (type) {
    case Type::Chapter: {
        // The chapter's other data comes from the file the content was opened from
        ChapterDocument chapter;
        if (m_type == Type::Chapter) {
            chapter = ChapterDocument::load(m_path).value_or(ChapterDocument());
        }
        if (chapter.title().isEmpty()) {
            chapter.setTitle(QFileInfo(path).completeBaseName());
        }
        chapter.setKml(kml);
        if (!chapter.save(path)) {
            return false;  // the log says why
        }
        break;
    }
    case Type::PlainText: {
        TextFileFormat format = m_type == Type::PlainText ? m_textFormat : TextFileFormat::newFile();
        // A text file has only lines: a line break in a paragraph ends one too
        QString lines = text;
        lines.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
        if (!writeTextFile(path, lines, format, error)) {
            return false;
        }
        m_textFormat = format;
        break;
    }
    case Type::Unsupported:
        return false;
    }
    m_path = path;
    m_type = type;
    return true;
}

}  // namespace kalahari::core
