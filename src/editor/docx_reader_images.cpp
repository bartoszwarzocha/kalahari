// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_images.cpp
/// @brief Import of a Word document (DOCX): the images of its drawings and VML pictures, its
///        shapes and their text boxes

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_images.h>

#include <QByteArray>
#include <QFileInfo>
#include <QImageReader>
#include <QLatin1Char>
#include <QLatin1String>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr auto VML_OFFICE = "urn:schemas-microsoft-com:office:office"_L1;

constexpr double EMU_PER_CENTIMETRE = 360000.0;
constexpr double CROP_UNITS_PER_PERCENT = 1000.0;
constexpr int ROTATION_UNITS_PER_DEGREE = 60000;
constexpr int DEGREES_PER_TURN = 360;
constexpr int DEGREES_PER_QUARTER_TURN = 90;
constexpr double CENTIMETRES_PER_INCH = 2.54;

/// The width of a drawing's image of its wp:extent
void readExtent(const Node& frame, ImageProperties& look) {
    const Node* extent = frame.child("extent"_L1);
    const std::optional<double> cx =
        extent != nullptr ? numberOf(extent->attr("cx"_L1)) : std::nullopt;
    if (cx && *cx > 0) {
        look.unit = ImageWidthUnit::Centimeters;
        look.width = *cx / EMU_PER_CENTIMETRE;
    }
}

/// The text and the name of a drawing's image of its wp:docPr
void readDescription(const Node& properties, ImageProperties& look) {
    static const QRegularExpression generic(
        QStringLiteral("^(?:Picture|Image|Obraz|Rysunek|Grafika)\\s*\\d*$"),
        QRegularExpression::CaseInsensitiveOption);
    const QStringList lines = properties.attr("descr"_L1).split(QLatin1Char('\n'));
    look.decorative = properties.find("decorative"_L1) != nullptr;
    look.alt = look.decorative ? QString() : lines.value(0).trimmed();
    look.description = lines.mid(1).join(QLatin1Char('\n')).trimmed();
    if (const QString name = properties.attr("name"_L1).trimmed();
        !generic.match(name).hasMatch()) {
        look.name = name;
    }
}

/// The crop of a drawing's image of its a:srcRect
ImageCrop cropOf(const Node& crop) {
    const auto percent = [&crop](QLatin1StringView side) {
        return std::clamp(numberOf(crop.attr(side)).value_or(0.0) / CROP_UNITS_PER_PERCENT, 0.0,
                          MAX_IMAGE_CROP);
    };
    return {.left = percent("l"_L1),
            .top = percent("t"_L1),
            .right = percent("r"_L1),
            .bottom = percent("b"_L1)};
}

/// The turn and the mirroring of a drawing's image of its a:xfrm
void readTransform(const Node& transform, ImageProperties& look) {
    const int rotation = static_cast<int>(numberOf(transform.attr("rot"_L1)).value_or(0.0));
    const int degrees =
        (((rotation / ROTATION_UNITS_PER_DEGREE) % DEGREES_PER_TURN) + DEGREES_PER_TURN) %
        DEGREES_PER_TURN;
    if (degrees % DEGREES_PER_QUARTER_TURN == 0) {
        look.rotation = degrees / DEGREES_PER_QUARTER_TURN;
    }
    look.flipHorizontal = transform.attr("flipH"_L1) == QLatin1String("1");
    look.flipVertical = transform.attr("flipV"_L1) == QLatin1String("1");
}

/// Whether the program reads the image of a part (not EMF or WMF)
bool isReadableImage(const QString& part) {
    static const QList<QByteArray> readable = QImageReader::supportedImageFormats();
    QString extension = QFileInfo(part).suffix().toLower();
    if (extension == QLatin1String("jpg")) {
        extension = QStringLiteral("jpeg");
    }
    return readable.contains(extension.toLatin1()) && extension != QLatin1String("emf") &&
           extension != QLatin1String("wmf");
}

}  // namespace

DrawingKind drawingKindOf(const Node* data) {
    const QString uri = data != nullptr ? data->attr("uri"_L1) : QString();
    if (uri.endsWith("/picture"_L1)) {
        return DrawingKind::Picture;
    }
    if (uri.endsWith("/chart"_L1) || uri.contains("chartex"_L1) || uri.endsWith("/diagram"_L1)) {
        return DrawingKind::Chart;
    }
    return DrawingKind::Shape;
}

QString pictureIdOf(const Node& data) {
    const Node* blip = data.find("blip"_L1);
    if (blip == nullptr) {
        return {};
    }
    const QString embedded = blip->relationship("embed"_L1);
    return embedded.isEmpty() ? blip->relationship("link"_L1) : embedded;
}

ImageProperties pictureLookOf(const Node& frame, const Node& data) {
    ImageProperties look;
    readExtent(frame, look);
    if (const Node* properties = frame.child("docPr"_L1)) {
        readDescription(*properties, look);
    }
    if (const Node* crop = data.find("srcRect"_L1)) {
        look.crop = cropOf(*crop);
    }
    if (const Node* transform = data.find("xfrm"_L1)) {
        readTransform(*transform, look);
    }
    return look;
}

QString vmlImageIdOf(const Node& image) {
    const QString id = image.relationship("id"_L1);
    return id.isEmpty() ? image.relationship("pict"_L1) : id;
}

ImageProperties vmlLookOf(const Node& picture) {
    ImageProperties look;
    const Node* shape = picture.find("shape"_L1);
    if (shape == nullptr) {
        return look;
    }
    static const QRegularExpression width(QStringLiteral("width:\\s*([0-9.]+)pt"));
    if (const QRegularExpressionMatch match = width.match(shape->attr("style"_L1));
        match.hasMatch()) {
        look.unit = ImageWidthUnit::Centimeters;
        look.width = match.captured(1).toDouble() * CENTIMETRES_PER_INCH / POINTS_PER_INCH;
    }
    look.alt = shape->attr("alt"_L1).trimmed();
    return look;
}

bool isHorizontalRule(const Node& picture) {
    const auto isLine = [&picture](QLatin1StringView name) {
        const Node* shape = picture.find(name);
        return shape != nullptr && shape->attrIn(VML_OFFICE, "hr"_L1) == QLatin1String("t");
    };
    return isLine("rect"_L1) || isLine("line"_L1);
}

std::vector<const Node*> textBoxesOf(const Node& shape) {
    return elementsOf(shape, "txbxContent"_L1,
                      [](const Node& node) { return !node.is("txbxContent"_L1); });
}

int readImage(const Package& package, const Relationships& rels, const QString& id,
              const ImageProperties& look, ImportDocument& document) {
    const Relationship target = rels.value(id);
    if (id.isEmpty() || target.target.isEmpty() ||
        (!target.external && !isReadableImage(target.target))) {
        ++document.omissions[ImportOmission::Image];
        return -1;
    }
    ImportImage image;
    image.look = look;
    image.address = target.target;
    image.fileName = QFileInfo(target.target).fileName();
    if (target.external) {
        image.web = target.target.startsWith("http"_L1, Qt::CaseInsensitive);
        image.missing = !image.web;
    } else if (const std::optional<QByteArray> bytes = package.read(target.target)) {
        image.data = *bytes;
    } else {
        image.missing = true;
    }
    const int index = static_cast<int>(document.images.size());
    document.images.push_back(std::move(image));
    return index;
}

}  // namespace kalahari::editor::docx
