// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images_kml.cpp
/// @brief Images in the text: their properties in KML (the attributes of <img>)

#include "kalahari/editor/text_images.h"

#include "kalahari/editor/detail/text_images_internal.h"
#include "kalahari/editor/kml_format_registry.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QStringList>
#include <QXmlStreamAttributes>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace kalahari::editor {

using images::BORDER_NAMES;
using images::FILTER_NAMES;
using images::QUARTER_TURN;
using images::WRAP_NAMES;

namespace {

/// The attributes of an image in KML, by their names, in their order
using KmlAttributes = std::vector<std::pair<QString, QString>>;

/// The points of a centimeter
constexpr double POINTS_PER_CENTIMETER = 72.0 / 2.54;

/// A number of KML has at most two decimals: hundredths, and the digits it is written with
constexpr double KML_NUMBER_STEPS = 100.0;
constexpr int KML_NUMBER_DIGITS = 8;

/// The largest percentage of KML, either way
constexpr double KML_PERCENT_LIMIT = 1000.0;

/// The most sides a crop of KML gives
constexpr qsizetype CROP_SIDES = 4;

/// A number of KML: at most two decimals, without trailing zeros
QString kmlNumber(double value)
{
    return QString::number(std::round(value * KML_NUMBER_STEPS) / KML_NUMBER_STEPS, 'g',
                           KML_NUMBER_DIGITS);
}

/// A flag of KML: "true" or "1", in any letter case
bool kmlFlag(const QXmlStreamAttributes& attributes, const char* name)
{
    const QString value = attributes.value(QLatin1String(name)).toString().trimmed().toLower();
    return value == QStringLiteral("true") || value == QStringLiteral("1");
}

/// A whole number of KML, with or without "%"; std::nullopt when it is none
std::optional<int> kmlPercent(const QXmlStreamAttributes& attributes, const char* name)
{
    QString value = attributes.value(QLatin1String(name)).toString().trimmed();
    if (value.endsWith(QLatin1Char('%'))) {
        value.chop(1);
    }
    bool ok = false;
    const double number = value.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(number)) {
        return std::nullopt;
    }
    return static_cast<int>(std::lround(std::clamp(number, -KML_PERCENT_LIMIT, KML_PERCENT_LIMIT)));
}

/// The index of a name of KML among the names of an enum (0: none of them)
int kmlName(const QXmlStreamAttributes& attributes, const char* name,
            std::span<const char* const> names)
{
    const QString value = attributes.value(QLatin1String(name)).toString().trimmed().toLower();
    for (std::size_t i = 1; i < names.size(); ++i) {
        if (value == QLatin1String(names[i])) {
            return static_cast<int>(i);
        }
    }
    return 0;
}

/// The name of KML of a value among the names of its enum; empty for the first (none)
template <typename Enum>
QString kmlNameOf(Enum value, std::span<const char* const> names)
{
    const auto index = static_cast<std::size_t>(value);
    return index > 0 && index < names.size() ? QString(QLatin1String(names[index])) : QString();
}

/// The crop of KML: one to four percentages as CSS gives the sides of a box (top, right,
/// bottom, left; "5%" all four, "5% 10%" top and bottom, then left and right)
ImageCrop kmlCrop(const QString& text)
{
    QList<double> values;
    for (QString part : text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (part.endsWith(QLatin1Char('%'))) {
            part.chop(1);
        }
        bool ok = false;
        const double value = part.toDouble(&ok);
        if (!ok || !std::isfinite(value)) {
            return ImageCrop{};
        }
        values << value;
    }
    if (values.isEmpty() || values.size() > CROP_SIDES) {
        return ImageCrop{};
    }
    ImageCrop crop;
    crop.top = values.at(0);
    crop.right = values.size() > 1 ? values.at(1) : crop.top;
    crop.bottom = values.size() > 2 ? values.at(2) : crop.top;
    crop.left = values.size() > 3 ? values.at(3) : crop.right;
    return crop;
}

/// Add an attribute
void add(KmlAttributes& attributes, const char* name, const QString& value)
{
    attributes.emplace_back(QLatin1String(name), value);
}

/// The attributes of the file and the size of an image
void addSizeAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    add(attributes, "src", image.source);
    if (!image.alt.isEmpty()) {
        add(attributes, "alt", image.alt);
    }
    if (image.unit == ImageWidthUnit::Percent) {
        add(attributes, "width", kmlNumber(image.width) + QLatin1Char('%'));
    } else if (image.unit == ImageWidthUnit::Centimeters) {
        add(attributes, "width", kmlNumber(image.width) + QStringLiteral("cm"));
    }
    if (image.height > 0.0) {
        add(attributes, "height", kmlNumber(image.height) + QStringLiteral("cm"));
    }
}

/// The attributes that describe an image: its name, its description and whether it only
/// decorates the text
void addDescriptionAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    if (!image.name.isEmpty()) {
        add(attributes, "name", image.name);
    }
    if (!image.description.isEmpty()) {
        add(attributes, "description", image.description);
    }
    if (image.decorative) {
        add(attributes, "decorative", QStringLiteral("true"));
    }
}

/// The attributes of the turn, the flips and the crop of an image
void addTurnAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    if (image.rotation != 0) {
        add(attributes, "rotate", QString::number(image.rotation * QUARTER_TURN));
    }
    QStringList flips;
    if (image.flipHorizontal) {
        flips << QStringLiteral("horizontal");
    }
    if (image.flipVertical) {
        flips << QStringLiteral("vertical");
    }
    if (!flips.isEmpty()) {
        add(attributes, "flip", flips.join(QLatin1Char(' ')));
    }
    if (!image.crop.isEmpty()) {
        const ImageCrop& crop = image.crop;
        QStringList sides;
        for (const double side : {crop.top, crop.right, crop.bottom, crop.left}) {
            sides << kmlNumber(side) + QLatin1Char('%');
        }
        add(attributes, "crop", sides.join(QLatin1Char(' ')));
    }
}

/// The attributes of the look of an image: its filter and its corrections
void addLookAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    const auto percent = [](int value) { return QString::number(value) + QLatin1Char('%'); };
    if (image.filter != ImageFilter::None) {
        add(attributes, "filter", imageFilterKml(image.filter));
    }
    if (image.brightness != 0) {
        add(attributes, "brightness", percent(image.brightness));
    }
    if (image.contrast != 0) {
        add(attributes, "contrast", percent(image.contrast));
    }
    if (image.filter == ImageFilter::BlackWhite && image.threshold != DEFAULT_IMAGE_THRESHOLD) {
        add(attributes, "threshold", percent(image.threshold));
    }
    if (image.transparency != 0) {
        add(attributes, "transparency", percent(image.transparency));
    }
}

/// The attributes of the frame of an image: its border, the space inside it and the shadow
void addFrameAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    if (image.borderLine != ImageBorderLine::None) {
        add(attributes, "border", kmlNameOf(image.borderLine, BORDER_NAMES));
        if (image.borderWidth != DEFAULT_IMAGE_BORDER_WIDTH) {
            add(attributes, "border-width", kmlLength(image.borderWidth));
        }
        if (image.borderColor.isValid()) {
            add(attributes, "border-color", image.borderColor.name());
        }
    }
    if (image.hasFrame() && image.borderPadding > 0.0) {
        add(attributes, "border-padding", kmlLength(image.borderPadding));
    }
    if (image.shadow) {
        add(attributes, "shadow", QStringLiteral("true"));
    }
}

/// The attributes of the place of an image: how the text goes around it and the space
/// around it
void addPlaceAttributes(KmlAttributes& attributes, const ImageProperties& image)
{
    if (image.wrap != ImageWrap::Inline) {
        add(attributes, "wrap", imageWrapKml(image.wrap));
    }
    if (image.spaceAbove != DEFAULT_IMAGE_SPACE_ABOVE) {
        add(attributes, "space-above", kmlLength(image.spaceAbove));
    }
    if (image.spaceBelow != DEFAULT_IMAGE_SPACE_BELOW) {
        add(attributes, "space-below", kmlLength(image.spaceBelow));
    }
    if (image.spaceBeside != DEFAULT_IMAGE_SPACE_BESIDE) {
        add(attributes, "space-beside", kmlLength(image.spaceBeside));
    }
}

/// Give an image the width of KML: a percentage, or a length (in centimeters); none for a
/// width that is not one
void setKmlWidth(ImageProperties& image, const QString& width)
{
    if (width.endsWith(QLatin1Char('%'))) {
        bool ok = false;
        const double percent = width.chopped(1).trimmed().toDouble(&ok);
        if (ok && percent > 0.0) {
            image.unit = ImageWidthUnit::Percent;
            image.width = percent;
        }
        return;
    }
    if (const std::optional<double> points = pointsOfKmlLength(width); points && *points > 0.0) {
        image.unit = ImageWidthUnit::Centimeters;
        image.width = *points / POINTS_PER_CENTIMETER;
    }
}

}  // namespace

// =============================================================================
// The properties in KML
// =============================================================================

std::vector<std::pair<QString, QString>> imageKmlAttributes(const ImageProperties& image)
{
    const ImageProperties normalized = normalizedImage(image);
    KmlAttributes attributes;
    addSizeAttributes(attributes, normalized);
    addDescriptionAttributes(attributes, normalized);
    addTurnAttributes(attributes, normalized);
    addLookAttributes(attributes, normalized);
    addFrameAttributes(attributes, normalized);
    addPlaceAttributes(attributes, normalized);
    return attributes;
}

QString imageKml(const ImageProperties& image)
{
    QString kml = QStringLiteral("<img");
    for (const auto& [name, value] : imageKmlAttributes(image)) {
        kml += QLatin1Char(' ') + name + QStringLiteral("=\"") +
               KmlFormatRegistry::escapeXml(value) + QLatin1Char('"');
    }
    return kml + QStringLiteral("/>");
}

ImageProperties imagePropertiesOfKml(const QXmlStreamAttributes& attributes)
{
    ImageProperties image;
    image.source = attributes.value(QStringLiteral("src")).toString().trimmed();
    image.alt = attributes.value(QStringLiteral("alt")).toString();
    setKmlWidth(image, attributes.value(QStringLiteral("width")).toString().trimmed());
    const QString height = attributes.value(QStringLiteral("height")).toString().trimmed();
    if (const std::optional<double> points = pointsOfKmlLength(height); points && *points > 0.0) {
        image.height = *points / POINTS_PER_CENTIMETER;
    }
    image.name = attributes.value(QStringLiteral("name")).toString();
    image.description = attributes.value(QStringLiteral("description")).toString();
    image.decorative = kmlFlag(attributes, "decorative");
    if (const std::optional<int> degrees = kmlPercent(attributes, "rotate")) {
        // A quarter turn the nearest to the angle, as an image of the line turns
        image.rotation =
            static_cast<int>(std::lround(*degrees / static_cast<double>(QUARTER_TURN)));
    }
    const QStringList flips = attributes.value(QStringLiteral("flip")).toString().toLower().split(
        QLatin1Char(' '), Qt::SkipEmptyParts);
    image.flipHorizontal = flips.contains(QStringLiteral("horizontal"));
    image.flipVertical = flips.contains(QStringLiteral("vertical"));
    image.crop = kmlCrop(attributes.value(QStringLiteral("crop")).toString());
    image.filter = static_cast<ImageFilter>(kmlName(attributes, "filter", FILTER_NAMES));
    image.brightness = kmlPercent(attributes, "brightness").value_or(0);
    image.contrast = kmlPercent(attributes, "contrast").value_or(0);
    image.threshold = kmlPercent(attributes, "threshold").value_or(DEFAULT_IMAGE_THRESHOLD);
    image.transparency = kmlPercent(attributes, "transparency").value_or(0);
    image.borderLine = static_cast<ImageBorderLine>(kmlName(attributes, "border", BORDER_NAMES));
    const QString borderWidth = attributes.value(QStringLiteral("border-width")).toString();
    image.borderWidth = pointsOfKmlLength(borderWidth).value_or(DEFAULT_IMAGE_BORDER_WIDTH);
    const QString color = attributes.value(QStringLiteral("border-color")).toString().trimmed();
    image.borderColor = color.startsWith(QLatin1Char('#')) ? QColor(color) : QColor();
    const QString padding = attributes.value(QStringLiteral("border-padding")).toString();
    image.borderPadding = pointsOfKmlLength(padding).value_or(0.0);
    image.shadow = kmlFlag(attributes, "shadow");
    image.wrap = static_cast<ImageWrap>(kmlName(attributes, "wrap", WRAP_NAMES));
    const auto space = [&attributes](const char* name, double fallback) {
        return pointsOfKmlLength(attributes.value(QLatin1String(name)).toString())
            .value_or(fallback);
    };
    image.spaceAbove = space("space-above", DEFAULT_IMAGE_SPACE_ABOVE);
    image.spaceBelow = space("space-below", DEFAULT_IMAGE_SPACE_BELOW);
    image.spaceBeside = space("space-beside", DEFAULT_IMAGE_SPACE_BESIDE);
    return normalizedImage(image);
}

}  // namespace kalahari::editor
