// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_pictures.cpp
/// @brief Import of RTF: the pictures (\pict) and the attachments of TextEdit

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/detail/word_units.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/editor/text_images.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLatin1Char>
#include <QLatin1String>
#include <QList>
#include <QSet>
#include <QString>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

constexpr double TWIPS_PER_CENTIMETRE = TWIPS_PER_POINT * POINTS_PER_CENTIMETRE;
constexpr double HUNDREDTHS = 100.0;   ///< The widths of images, in hundredths of a centimetre

/// Whether the program reads images of files with @p suffix (not EMF and WMF)
bool isReadableImage(const QString& suffix) {
    const QByteArray format = suffix.toLower().toLatin1();
    if (format == "emf" || format == "wmf") {
        return false;
    }
    static const QList<QByteArray> readable = QImageReader::supportedImageFormats();
    return readable.contains(format);
}

/// The width of an image of so many twips, in centimetres rounded to hundredths
double centimetresOf(double twips) {
    return std::round(twips / TWIPS_PER_CENTIMETRE * HUNDREDTHS) / HUNDREDTHS;
}

}  // namespace

void RtfReader::readPictureWord(const QByteArray& word, std::optional<int> parameter) {
    static const QSet<QByteArray> unread{
        "emfblip", "wmetafile", "macpict", "dibitmap", "wbitmap", "pmmetafile",
    };
    if (word == "pngblip") {
        m_picture.suffix = QStringLiteral("png");
    } else if (word == "jpegblip") {
        m_picture.suffix = QStringLiteral("jpg");
    } else if (unread.contains(word)) {
        m_picture.suffix.clear();
    } else if (word == "picwgoal" && parameter) {
        m_picture.goalWidth = *parameter;
    } else if (word == "picscalex" && parameter) {
        m_picture.scale = *parameter;
    }
}

void RtfReader::readBinary(int size) {
    const qsizetype count = std::clamp<qsizetype>(size, 0, m_data.size() - m_pos);
    if (state().destination == Destination::Picture) {
        m_picture.binary += m_data.mid(m_pos, count);
    }
    m_pos += count;
}

void RtfReader::endPicture() {
    const PictureEntry picture = std::exchange(m_picture, PictureEntry());
    if (picture.suffix.isEmpty()) {
        ++m_document.omissions[ImportOmission::Image];
        return;
    }
    ImportImage image;
    image.data = picture.binary.isEmpty() ? QByteArray::fromHex(picture.hex) : picture.binary;
    if (image.data.isEmpty()) {
        return;
    }
    const auto index = static_cast<int>(m_document.images.size());
    image.fileName = QStringLiteral("image%1.%2").arg(index + 1).arg(picture.suffix);
    if (picture.goalWidth > 0) {
        image.look.unit = ImageWidthUnit::Centimeters;
        image.look.width =
            centimetresOf(picture.goalWidth * picture.scale / static_cast<double>(PERCENT));
    }
    m_document.images.push_back(std::move(image));
    addRun(ImportRun::Kind::Image, index);
}

void RtfReader::endAttachment() {
    const QString name = QFileInfo(std::exchange(m_text, QString()).trimmed()).fileName();
    m_afterAttachment = true;
    if (name.isEmpty()) {
        return;
    }
    if (!isReadableImage(QFileInfo(name).suffix())) {
        ++m_document.omissions[ImportOmission::Image];
        return;
    }
    ImportImage image;
    image.address = name;
    image.fileName = name;
    if (!m_options.folder.isEmpty()) {
        QFile file(QDir(m_options.folder).filePath(name));
        if (file.open(QIODevice::ReadOnly)) {
            image.data = file.readAll();
        }
    }
    image.missing = image.data.isEmpty();
    if (m_attachmentWidth > 0) {
        image.look.unit = ImageWidthUnit::Centimeters;
        image.look.width = centimetresOf(m_attachmentWidth);
    }
    const auto index = static_cast<int>(m_document.images.size());
    m_document.images.push_back(std::move(image));
    addRun(ImportRun::Kind::Image, index);
}

}  // namespace kalahari::editor::rtf
