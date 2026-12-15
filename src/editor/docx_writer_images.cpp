// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_images.cpp
/// @brief Export to a Word document: the images – their pictures as the media of the package,
///        each once, and their drawings in their lines or anchored to their paragraphs with the
///        text flowing around them

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/text_images.h>

#include <QByteArray>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QLatin1String>
#include <QSizeF>
#include <QString>

#include <cmath>

namespace kalahari::editor::exporting::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// English Metric Units in a point: the lengths of DrawingML
constexpr double EMU_PER_POINT = 12700.0;

/// The order of the images anchored to their paragraphs, one above another (Word's numbers
/// start here)
constexpr qint64 ANCHOR_HEIGHT_BASE = 251658240;

/// A length of DrawingML (English Metric Units) of @p points
QString emu(double points) {
    return number(std::llround(points * EMU_PER_POINT));
}

/// Where an image anchored to its paragraph goes across the column: on its side beside the
/// text, as its paragraph is aligned above and below the text
QString anchorSide(ImageWrap wrap, Qt::Alignment alignment) {
    if (wrap == ImageWrap::SquareRight ||
        (wrap == ImageWrap::TopBottom && (alignment & Qt::AlignRight) != 0)) {
        return QStringLiteral("right");
    }
    if (wrap == ImageWrap::TopBottom && (alignment & Qt::AlignHCenter) != 0) {
        return QStringLiteral("center");
    }
    return QStringLiteral("left");
}

/// The size of a drawing and the room of its effects (none)
QString extentElements(const QSizeF& points) {
    return QStringLiteral("<wp:extent") + attribute("cx", emu(points.width())) +
           attribute("cy", emu(points.height())) +
           QStringLiteral("/><wp:effectExtent l=\"0\" t=\"0\" r=\"0\" b=\"0\"/>");
}

/// The properties of a drawing: its id, its name and its description; an ornament, without
/// one, is marked decorative
QString drawingProperties(const ImageProperties& image, int id) {
    const QString name = image.name.isEmpty() ? QStringLiteral("Picture %1").arg(id) : image.name;
    QString docPr = QStringLiteral("<wp:docPr") + attribute("id", number(id)) + attribute("name", name);
    if (image.decorative) {
        return docPr +
               QStringLiteral(
                   "><a:extLst><a:ext uri=\"{C183D7F6-B498-43B3-948B-1728B52AA6E4}\">"
                   "<adec:decorative xmlns:adec=\"http://schemas.microsoft.com/office/drawing/2017/decorative\" val=\"1\"/>"
                   "</a:ext></a:extLst></wp:docPr>");
    }
    QString description = image.alt;
    if (!image.description.isEmpty()) {
        description += (description.isEmpty() ? QString() : QStringLiteral("\n")) + image.description;
    }
    if (!description.isEmpty()) {
        docPr += attribute("descr", description);
    }
    return docPr + QStringLiteral("/>");
}

/// The picture of a drawing: the media file of @p relationship, stretched to its size
QString pictureGraphic(const ImageProperties& image, int id, const QString& relationship,
                       const QSizeF& points) {
    return QStringLiteral("<wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/>"
                          "</wp:cNvGraphicFramePr><a:graphic>"
                          "<a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
                          "<pic:pic><pic:nvPicPr><pic:cNvPr") +
           attribute("id", number(id)) + attribute("name", QFileInfo(image.source).fileName()) +
           QStringLiteral("/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip") +
           attribute("r:embed", relationship) +
           QStringLiteral("/><a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr><a:xfrm>"
                          "<a:off x=\"0\" y=\"0\"/><a:ext") +
           attribute("cx", emu(points.width())) + attribute("cy", emu(points.height())) +
           QStringLiteral("/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom>"
                          "</pic:spPr></pic:pic></a:graphicData></a:graphic>");
}

/// A drawing anchored to its paragraph, the text flowing around it: beside it on the other
/// side of the column, or above and below it; the room above it is its paragraph's, below it
/// and beside it the image's own
QString anchoredDrawing(const ImageProperties& image, Qt::Alignment alignment, int id,
                        const QString& extent, const QString& content) {
    QString wrap = QStringLiteral("<wp:wrapTopAndBottom/>");
    if (image.wrap != ImageWrap::TopBottom) {
        wrap = QStringLiteral("<wp:wrapSquare") +
               attribute("wrapText", image.wrap == ImageWrap::SquareLeft ? QStringLiteral("right")
                                                                         : QStringLiteral("left")) +
               QStringLiteral("/>");
    }
    const QString beside = emu(image.spaceBeside);
    return QStringLiteral("<w:r><w:drawing><wp:anchor distT=\"0\"") +
           attribute("distB", emu(image.spaceBelow)) + attribute("distL", beside) +
           attribute("distR", beside) + QStringLiteral(" simplePos=\"0\"") +
           attribute("relativeHeight", number(ANCHOR_HEIGHT_BASE + id)) +
           QStringLiteral(" behindDoc=\"0\" locked=\"0\" layoutInCell=\"1\" allowOverlap=\"0\">"
                          "<wp:simplePos x=\"0\" y=\"0\"/><wp:positionH relativeFrom=\"column\">"
                          "<wp:align>") +
           anchorSide(image.wrap, alignment) +
           QStringLiteral("</wp:align></wp:positionH><wp:positionV relativeFrom=\"paragraph\">"
                          "<wp:posOffset>0</wp:posOffset></wp:positionV>") +
           extent + wrap + content + QStringLiteral("</wp:anchor></w:drawing></w:r>");
}

}  // namespace

QString DocxWriter::drawing(const ImageProperties& image, double lineWidth, Part part,
                            bool floating, Qt::Alignment alignment) {
    const ExportPicture picture = m_book.imagesFolder.isEmpty()
                                      ? ExportPicture()
                                      : exportPicture(m_images, image, lineWidth, m_textHeight);
    if (picture.missing) {
        ++m_missingImages;
        return {};
    }
    const QString relationship = mediaRelationship(picture, part);
    ++m_imagesWritten;
    const int id = m_nextDrawing++;
    const QString extent = extentElements(picture.points);
    const QString content =
        drawingProperties(image, id) + pictureGraphic(image, id, relationship, picture.points);
    if (floating && image.wrap != ImageWrap::Inline) {
        return anchoredDrawing(image, alignment, id, extent, content);
    }
    return QStringLiteral("<w:r><w:drawing>"
                          "<wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\">") +
           extent + content + QStringLiteral("</wp:inline></w:drawing></w:r>");
}

QString DocxWriter::mediaRelationship(const ExportPicture& picture, Part part) {
    const QByteArray hash = QCryptographicHash::hash(picture.data, QCryptographicHash::Sha1);
    QString media = m_mediaByHash.value(hash);
    if (media.isEmpty()) {
        media = QStringLiteral("media/image%1.%2").arg(m_media.size() + 1).arg(picture.extension);
        m_media.emplace_back(QStringLiteral("word/") + media, picture.data);
        m_mediaByHash.insert(hash, media);
        m_extensions.insert(picture.extension);
    }
    return relationshipsOf(part).add(officeRelationship("image"_L1), media);
}

}  // namespace kalahari::editor::exporting::docx
