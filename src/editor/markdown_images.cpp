// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_images.cpp
/// @brief Export to Markdown: the images of the file, the files of the book referenced from
///        its folder or copied to a folder of images beside it

#include "kalahari/editor/detail/markdown_images.h"

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/markdown_text.h"
#include <kalahari/core/page_start.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/text_images.h>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QLatin1Char>
#include <QLatin1String>

#include <utility>

namespace kalahari::editor::markdown {

namespace {

/// @brief The bytes of a file to write and the name it wants
struct ImageFile {
    QByteArray data;
    QString name;
};

/// @brief The file of an image as it is
ImageFile plainFile(const QString& source) {
    ImageFile file;
    QFile read(source);
    if (read.open(QIODevice::ReadOnly)) {
        file.data = read.readAll();
    }
    file.name = QFileInfo(source).fileName();
    return file;
}

/// @brief The picture of an image as the editor shows it, in a file of its own
ImageFile pictureFile(const ImageStore& store, const ImageProperties& image,
                      const QString& source, double textWidth) {
    const exporting::ExportPicture picture = exporting::exportPicture(store, image, textWidth, 0.0);
    const QString extension =
        picture.extension == QLatin1String("jpeg") ? QStringLiteral("jpg") : picture.extension;
    return {.data = picture.data,
            .name = QFileInfo(source).completeBaseName() + QLatin1Char('.') + extension};
}

}  // namespace

MarkdownImages::MarkdownImages(const BookExport& book, QString folder, QString folderName)
    : m_book(&book), m_folder(std::move(folder)), m_folderName(std::move(folderName)),
      m_textWidth(book.page.textWidthPoints()) {
    m_store.setFolder(book.imagesFolder);
    m_store.setOutsideFiles(book.pictures);
}

QString MarkdownImages::madeFolder() const {
    return m_folderMade ? m_folder + QLatin1Char('/') + m_folderName : QString();
}

QString MarkdownImages::reference(const ImageProperties& image) {
    const QString source =
        m_book->imagesFolder.isEmpty() ? QString() : m_store.filePath(image.source);
    if (source.isEmpty() || !m_store.shownPixelSize(normalizedImage(image))) {
        ++m_missing;
        return {};
    }
    // Without copies the file of the book, from the folder of the Markdown file
    const QString path = m_book->copyImages
                             ? copied(image, source)
                             : QDir::fromNativeSeparators(QDir(m_folder).relativeFilePath(source));
    if (path.isEmpty()) {
        return {};
    }
    ++m_written;
    const QString alt = escaped(image.alt.isEmpty() ? image.name : image.alt);
    return QStringLiteral("![") + alt + QStringLiteral("](") + destination(path) +
           QLatin1Char(')');
}

QString MarkdownImages::copied(const ImageProperties& image, const QString& source) {
    // A copy in the folder of the images: the file itself when it is shown as it is, else the
    // picture as the editor shows it
    const bool plain = image.hasPlainPicture() && !image.hasFrame();
    const QString key = plain ? source
                              : source + QLatin1Char('#') + pictureLookKey(image) +
                                    QStringLiteral("#%1").arg(static_cast<int>(image.borderLine)) +
                                    (image.shadow ? QStringLiteral("s") : QString());
    QString name = m_files.value(key);
    if (name.isEmpty()) {
        name = writeCopy(image, source, plain);
        if (name.isEmpty()) {
            return {};
        }
        m_files.insert(key, name);
    }
    return m_folderName + QLatin1Char('/') + name;
}

QString MarkdownImages::writeCopy(const ImageProperties& image, const QString& source,
                                  bool plain) {
    const ImageFile file =
        plain ? plainFile(source) : pictureFile(m_store, image, source, m_textWidth);
    if (file.data.isEmpty()) {
        ++m_missing;
        return {};
    }
    const QString folder = m_folder + QLatin1Char('/') + m_folderName;
    if (!m_folderMade && !QDir().mkpath(folder)) {
        m_failed = true;
        m_problem.kind = ExportProblem::Kind::CannotWrite;
        m_problem.lines << QStringLiteral("%1: the folder cannot be created").arg(folder);
        return {};
    }
    m_folderMade = true;
    QString name = freeName(file.name);
    if (!exporting::writeExportFile(folder + QLatin1Char('/') + name, file.data, &m_problem)) {
        m_failed = true;
        return {};
    }
    m_takenNames.insert(name.toLower());
    return name;
}

QString MarkdownImages::freeName(const QString& wanted) const {
    QString name = wanted;
    const QFileInfo parts(wanted);
    for (int n = 2; m_takenNames.contains(name.toLower()); ++n) {
        name = parts.completeBaseName() + QStringLiteral("-%1.").arg(n) + parts.suffix();
    }
    return name;
}

}  // namespace kalahari::editor::markdown
