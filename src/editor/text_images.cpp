// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images.cpp
/// @brief Images in the text: a picture that is a character of its line

#include "kalahari/editor/text_images.h"

#include "kalahari/editor/block_space.h"
#include "kalahari/editor/detail/text_images_internal.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QFileInfo>
#include <QImage>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTransform>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

using images::BORDER_NAMES;
using images::FILTER_NAMES;
using images::QUARTER_TURN;
using images::WRAP_NAMES;

namespace {

/// The image properties of a character's format
constexpr int IMAGE_PROPERTIES[] = {
    IMAGE_SOURCE_PROPERTY,          IMAGE_ALT_PROPERTY,           IMAGE_WIDTH_UNIT_PROPERTY,
    IMAGE_WIDTH_PROPERTY,           IMAGE_HEIGHT_PROPERTY,        IMAGE_NAME_PROPERTY,
    IMAGE_DESCRIPTION_PROPERTY,     IMAGE_DECORATIVE_PROPERTY,    IMAGE_ROTATION_PROPERTY,
    IMAGE_FLIP_HORIZONTAL_PROPERTY, IMAGE_FLIP_VERTICAL_PROPERTY, IMAGE_CROP_LEFT_PROPERTY,
    IMAGE_CROP_TOP_PROPERTY,        IMAGE_CROP_RIGHT_PROPERTY,    IMAGE_CROP_BOTTOM_PROPERTY,
    IMAGE_FILTER_PROPERTY,          IMAGE_BRIGHTNESS_PROPERTY,    IMAGE_CONTRAST_PROPERTY,
    IMAGE_THRESHOLD_PROPERTY,       IMAGE_TRANSPARENCY_PROPERTY,  IMAGE_BORDER_LINE_PROPERTY,
    IMAGE_BORDER_WIDTH_PROPERTY,    IMAGE_BORDER_COLOR_PROPERTY,  IMAGE_BORDER_PADDING_PROPERTY,
    IMAGE_SHADOW_PROPERTY,          IMAGE_WRAP_PROPERTY,          IMAGE_SPACE_ABOVE_PROPERTY,
    IMAGE_SPACE_BELOW_PROPERTY,     IMAGE_SPACE_BESIDE_PROPERTY};

/// The filter Wash: how much of the colors goes to gray, how much of the dark is kept
constexpr double WASH_GRAY = 0.3;
constexpr double WASH_DEPTH = 0.3;

/// The extensions of the files the editor shows
constexpr const char* IMAGE_EXTENSIONS[] = {"png", "jpg", "jpeg", "gif", "bmp", "svg"};

/// Text an attribute of XML can hold: each control character (a line break, a tab) a space
QString withoutControls(const QString& text)
{
    QString kept = text;
    for (QChar& ch : kept) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F || ch == QChar::LineSeparator ||
            ch == QChar::ParagraphSeparator || ch == QChar::ObjectReplacementCharacter ||
            ch.unicode() == 0xFFFE || ch.unicode() == 0xFFFF) {
            ch = QLatin1Char(' ');
        }
    }
    return kept;
}

/// Clamp a crop: each side 0 or more, both of a direction together at most MAX_IMAGE_CROP
ImageCrop normalizedCrop(const ImageCrop& crop)
{
    const auto side = [](double value) {
        return std::isfinite(value) ? std::clamp(value, 0.0, MAX_IMAGE_CROP) : 0.0;
    };
    ImageCrop clamped{side(crop.left), side(crop.top), side(crop.right), side(crop.bottom)};
    const auto pair = [](double& first, double& second) {
        const double both = first + second;
        if (both > MAX_IMAGE_CROP) {
            first *= MAX_IMAGE_CROP / both;
            second *= MAX_IMAGE_CROP / both;
        }
    };
    pair(clamped.left, clamped.right);
    pair(clamped.top, clamped.bottom);
    // Two decimals, as KML writes them
    for (double* value : {&clamped.left, &clamped.top, &clamped.right, &clamped.bottom}) {
        *value = std::round(*value * 100.0) / 100.0;
    }
    return clamped;
}

/// A channel of a pixel (0 to 1) clamped
double channel(double value)
{
    return std::clamp(value, 0.0, 1.0);
}

}  // namespace

bool ImageProperties::hasPlainPicture() const
{
    return rotation == 0 && !flipHorizontal && !flipVertical && crop.isEmpty() &&
           filter == ImageFilter::None && brightness == 0 && contrast == 0 && transparency == 0;
}

double ImageProperties::borderLineWidth() const
{
    switch (borderLine) {
        case ImageBorderLine::None:
            return 0.0;
        case ImageBorderLine::Double:
            return borderWidth * DOUBLE_BORDER_LINES;
        case ImageBorderLine::Solid:
        case ImageBorderLine::Dashed:
        case ImageBorderLine::Dotted:
            break;
    }
    return borderWidth;
}

double ImageProperties::frameSide() const
{
    return hasFrame() ? borderLineWidth() + borderPadding : 0.0;
}

bool isImageFormat(const QTextFormat& format)
{
    return format.objectType() == IMAGE_OBJECT;
}

std::optional<ImageProperties> imageOf(const QTextFormat& format)
{
    if (!isImageFormat(format)) {
        return std::nullopt;
    }
    ImageProperties image;
    image.source = format.stringProperty(IMAGE_SOURCE_PROPERTY);
    image.alt = format.stringProperty(IMAGE_ALT_PROPERTY);
    const int unit = format.intProperty(IMAGE_WIDTH_UNIT_PROPERTY);
    if (unit == static_cast<int>(ImageWidthUnit::Percent) ||
        unit == static_cast<int>(ImageWidthUnit::Centimeters)) {
        image.unit = static_cast<ImageWidthUnit>(unit);
        image.width = format.doubleProperty(IMAGE_WIDTH_PROPERTY);
    }
    image.height = format.doubleProperty(IMAGE_HEIGHT_PROPERTY);
    image.name = format.stringProperty(IMAGE_NAME_PROPERTY);
    image.description = format.stringProperty(IMAGE_DESCRIPTION_PROPERTY);
    image.decorative = format.boolProperty(IMAGE_DECORATIVE_PROPERTY);
    image.rotation = format.intProperty(IMAGE_ROTATION_PROPERTY);
    image.flipHorizontal = format.boolProperty(IMAGE_FLIP_HORIZONTAL_PROPERTY);
    image.flipVertical = format.boolProperty(IMAGE_FLIP_VERTICAL_PROPERTY);
    image.crop = ImageCrop{format.doubleProperty(IMAGE_CROP_LEFT_PROPERTY),
                           format.doubleProperty(IMAGE_CROP_TOP_PROPERTY),
                           format.doubleProperty(IMAGE_CROP_RIGHT_PROPERTY),
                           format.doubleProperty(IMAGE_CROP_BOTTOM_PROPERTY)};
    image.filter = static_cast<ImageFilter>(format.intProperty(IMAGE_FILTER_PROPERTY));
    image.brightness = format.intProperty(IMAGE_BRIGHTNESS_PROPERTY);
    image.contrast = format.intProperty(IMAGE_CONTRAST_PROPERTY);
    if (format.hasProperty(IMAGE_THRESHOLD_PROPERTY)) {
        image.threshold = format.intProperty(IMAGE_THRESHOLD_PROPERTY);
    }
    image.transparency = format.intProperty(IMAGE_TRANSPARENCY_PROPERTY);
    image.borderLine = static_cast<ImageBorderLine>(format.intProperty(IMAGE_BORDER_LINE_PROPERTY));
    if (format.hasProperty(IMAGE_BORDER_WIDTH_PROPERTY)) {
        image.borderWidth = format.doubleProperty(IMAGE_BORDER_WIDTH_PROPERTY);
    }
    if (format.hasProperty(IMAGE_BORDER_COLOR_PROPERTY)) {
        image.borderColor = format.colorProperty(IMAGE_BORDER_COLOR_PROPERTY);
    }
    image.borderPadding = format.doubleProperty(IMAGE_BORDER_PADDING_PROPERTY);
    image.shadow = format.boolProperty(IMAGE_SHADOW_PROPERTY);
    image.wrap = static_cast<ImageWrap>(format.intProperty(IMAGE_WRAP_PROPERTY));
    if (format.hasProperty(IMAGE_SPACE_ABOVE_PROPERTY)) {
        image.spaceAbove = format.doubleProperty(IMAGE_SPACE_ABOVE_PROPERTY);
    }
    if (format.hasProperty(IMAGE_SPACE_BELOW_PROPERTY)) {
        image.spaceBelow = format.doubleProperty(IMAGE_SPACE_BELOW_PROPERTY);
    }
    if (format.hasProperty(IMAGE_SPACE_BESIDE_PROPERTY)) {
        image.spaceBeside = format.doubleProperty(IMAGE_SPACE_BESIDE_PROPERTY);
    }
    return normalizedImage(image);
}

void setImage(QTextCharFormat& format, const ImageProperties& image)
{
    const ImageProperties normalized = normalizedImage(image);
    format.setObjectType(IMAGE_OBJECT);
    format.setProperty(IMAGE_SOURCE_PROPERTY, normalized.source);
    if (normalized.alt.isEmpty()) {
        format.clearProperty(IMAGE_ALT_PROPERTY);
    } else {
        format.setProperty(IMAGE_ALT_PROPERTY, normalized.alt);
    }
    if (normalized.unit == ImageWidthUnit::Natural) {
        format.clearProperty(IMAGE_WIDTH_UNIT_PROPERTY);
        format.clearProperty(IMAGE_WIDTH_PROPERTY);
    } else {
        format.setProperty(IMAGE_WIDTH_UNIT_PROPERTY, static_cast<int>(normalized.unit));
        format.setProperty(IMAGE_WIDTH_PROPERTY, normalized.width);
    }
    // The rest only where it is not the default: formats of the same image compare equal
    const auto set = [&format](int property, const QVariant& value, bool isDefault) {
        if (isDefault) {
            format.clearProperty(property);
        } else {
            format.setProperty(property, value);
        }
    };
    const ImageProperties plain;
    set(IMAGE_HEIGHT_PROPERTY, normalized.height, normalized.height <= 0.0);
    set(IMAGE_NAME_PROPERTY, normalized.name, normalized.name.isEmpty());
    set(IMAGE_DESCRIPTION_PROPERTY, normalized.description, normalized.description.isEmpty());
    set(IMAGE_DECORATIVE_PROPERTY, true, !normalized.decorative);
    set(IMAGE_ROTATION_PROPERTY, normalized.rotation, normalized.rotation == 0);
    set(IMAGE_FLIP_HORIZONTAL_PROPERTY, true, !normalized.flipHorizontal);
    set(IMAGE_FLIP_VERTICAL_PROPERTY, true, !normalized.flipVertical);
    set(IMAGE_CROP_LEFT_PROPERTY, normalized.crop.left, normalized.crop.left <= 0.0);
    set(IMAGE_CROP_TOP_PROPERTY, normalized.crop.top, normalized.crop.top <= 0.0);
    set(IMAGE_CROP_RIGHT_PROPERTY, normalized.crop.right, normalized.crop.right <= 0.0);
    set(IMAGE_CROP_BOTTOM_PROPERTY, normalized.crop.bottom, normalized.crop.bottom <= 0.0);
    set(IMAGE_FILTER_PROPERTY, static_cast<int>(normalized.filter),
        normalized.filter == ImageFilter::None);
    set(IMAGE_BRIGHTNESS_PROPERTY, normalized.brightness, normalized.brightness == 0);
    set(IMAGE_CONTRAST_PROPERTY, normalized.contrast, normalized.contrast == 0);
    set(IMAGE_THRESHOLD_PROPERTY, normalized.threshold, normalized.threshold == plain.threshold);
    set(IMAGE_TRANSPARENCY_PROPERTY, normalized.transparency, normalized.transparency == 0);
    set(IMAGE_BORDER_LINE_PROPERTY, static_cast<int>(normalized.borderLine),
        normalized.borderLine == ImageBorderLine::None);
    set(IMAGE_BORDER_WIDTH_PROPERTY, normalized.borderWidth,
        normalized.borderWidth == plain.borderWidth);
    set(IMAGE_BORDER_COLOR_PROPERTY, normalized.borderColor, !normalized.borderColor.isValid());
    set(IMAGE_BORDER_PADDING_PROPERTY, normalized.borderPadding, normalized.borderPadding <= 0.0);
    set(IMAGE_SHADOW_PROPERTY, true, !normalized.shadow);
    set(IMAGE_WRAP_PROPERTY, static_cast<int>(normalized.wrap),
        normalized.wrap == ImageWrap::Inline);
    set(IMAGE_SPACE_ABOVE_PROPERTY, normalized.spaceAbove,
        normalized.spaceAbove == DEFAULT_IMAGE_SPACE_ABOVE);
    set(IMAGE_SPACE_BELOW_PROPERTY, normalized.spaceBelow,
        normalized.spaceBelow == DEFAULT_IMAGE_SPACE_BELOW);
    set(IMAGE_SPACE_BESIDE_PROPERTY, normalized.spaceBeside,
        normalized.spaceBeside == DEFAULT_IMAGE_SPACE_BESIDE);
}

void clearImage(QTextCharFormat& format)
{
    if (isImageFormat(format)) {
        format.clearProperty(QTextFormat::ObjectType);
    }
    for (const int property : IMAGE_PROPERTIES) {
        format.clearProperty(property);
    }
}

QTextCharFormat imageCharFormat(const ImageProperties& image)
{
    QTextCharFormat format;
    setImage(format, image);
    return format;
}

std::optional<ImageProperties> imageAt(const QTextDocument& document, int position)
{
    if (position < 0 || position >= document.characterCount() - 1 ||
        document.characterAt(position) != QChar::ObjectReplacementCharacter) {
        return std::nullopt;
    }
    // The format of the character before the cursor's position, here the image's one
    QTextCursor cursor(const_cast<QTextDocument*>(&document));
    cursor.setPosition(position + 1);
    return imageOf(cursor.charFormat());
}

std::vector<int> imagePositions(const QTextDocument& document, int from, int to)
{
    std::vector<int> positions;
    for (QTextBlock block = document.findBlock(std::max(0, from));
         block.isValid() && block.position() < to; block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid() || !isImageFormat(fragment.charFormat())) {
                continue;
            }
            const QString text = fragment.text();
            for (qsizetype i = 0; i < text.size(); ++i) {
                const int position = fragment.position() + static_cast<int>(i);
                if (text.at(i) == QChar::ObjectReplacementCharacter && position >= from &&
                    position < to) {
                    positions.push_back(position);
                }
            }
        }
    }
    return positions;
}

bool hasImages(const QTextBlock& block)
{
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        if (it.fragment().isValid() && isImageFormat(it.fragment().charFormat())) {
            return true;
        }
    }
    return false;
}

bool holdsImageAlone(const QTextBlock& block)
{
    if (!block.isValid() || block.length() != 2 ||
        block.text().at(0) != QChar::ObjectReplacementCharacter || tableOf(block) != nullptr) {
        return false;
    }
    const QTextBlock::iterator it = block.begin();
    return !it.atEnd() && it.fragment().isValid() && isImageFormat(it.fragment().charFormat());
}

std::optional<ImageProperties> floatingImage(const QTextBlock& block)
{
    if (!holdsImageAlone(block)) {
        return std::nullopt;
    }
    std::optional<ImageProperties> image = imageOf(block.begin().fragment().charFormat());
    if (!image || image->wrap == ImageWrap::Inline) {
        return std::nullopt;
    }
    return image;
}

BlockSpace imageBlockSpace(const QTextBlock& block)
{
    BlockSpace space;
    if (holdsImageAlone(block)) {
        const std::optional<ImageProperties> image = imageOf(block.begin().fragment().charFormat());
        if (!image) {
            return space;
        }
        // The caption keeps the room on its side, close to the image
        const QTextBlock caption = captionBlockOf(block);
        const bool above = caption.isValid() && caption == block.previous();
        const bool below = caption.isValid() && caption == block.next();
        space.before = above ? 0.0 : image->spaceAbove;
        space.after = below ? 0.0 : image->spaceBelow;
        return space;
    }
    if (!isCaptionBlock(block)) {
        return space;
    }
    const QTextBlock imageBlock = imageBlockOfCaption(block);
    if (!holdsImageAlone(imageBlock)) {
        return space;
    }
    const std::optional<ImageProperties> image =
        imageOf(imageBlock.begin().fragment().charFormat());
    if (!image) {
        return space;
    }
    if (imageBlock == block.next()) {
        space.before = image->spaceAbove;
    } else {
        space.after = image->spaceBelow;
    }
    return space;
}

ImageProperties normalizedImage(const ImageProperties& image)
{
    ImageProperties normalized = image;
    normalized.source = withoutControls(image.source).trimmed();
    normalized.alt = withoutControls(image.alt);
    if (normalized.unit == ImageWidthUnit::Natural || !(normalized.width > 0.0)) {
        normalized.unit = ImageWidthUnit::Natural;
        normalized.width = 0.0;
    } else if (normalized.unit == ImageWidthUnit::Percent) {
        normalized.width = std::clamp(normalized.width, MIN_IMAGE_PERCENT, MAX_IMAGE_PERCENT);
    } else {
        normalized.width =
            std::clamp(normalized.width, MIN_IMAGE_CENTIMETERS, MAX_IMAGE_CENTIMETERS);
    }
    normalized.height = std::isfinite(normalized.height) && normalized.height > 0.0
                            ? std::clamp(normalized.height, MIN_IMAGE_CENTIMETERS,
                                         MAX_IMAGE_CENTIMETERS)
                            : 0.0;
    normalized.name = withoutControls(image.name).trimmed();
    normalized.description = withoutControls(image.description).trimmed();
    normalized.rotation = ((image.rotation % 4) + 4) % 4;
    normalized.crop = normalizedCrop(image.crop);
    const int filter = static_cast<int>(image.filter);
    normalized.filter = filter >= 0 && filter < static_cast<int>(std::size(FILTER_NAMES))
                            ? image.filter
                            : ImageFilter::None;
    normalized.brightness = std::clamp(image.brightness, MIN_IMAGE_CORRECTION, MAX_IMAGE_CORRECTION);
    normalized.contrast = std::clamp(image.contrast, MIN_IMAGE_CORRECTION, MAX_IMAGE_CORRECTION);
    normalized.threshold = std::clamp(image.threshold, MIN_IMAGE_THRESHOLD, MAX_IMAGE_THRESHOLD);
    normalized.transparency = std::clamp(image.transparency, 0, MAX_IMAGE_TRANSPARENCY);
    const int line = static_cast<int>(image.borderLine);
    normalized.borderLine = line >= 0 && line < static_cast<int>(std::size(BORDER_NAMES))
                                ? image.borderLine
                                : ImageBorderLine::None;
    const int wrap = static_cast<int>(image.wrap);
    normalized.wrap = wrap >= 0 && wrap < static_cast<int>(std::size(WRAP_NAMES))
                          ? image.wrap
                          : ImageWrap::Inline;
    normalized.borderWidth =
        std::isfinite(image.borderWidth)
            ? std::round(std::clamp(image.borderWidth, MIN_IMAGE_BORDER_WIDTH,
                                    MAX_IMAGE_BORDER_WIDTH) * 100.0) / 100.0
            : DEFAULT_IMAGE_BORDER_WIDTH;
    const auto space = [](double points, double fallback) {
        return std::isfinite(points)
                   ? std::round(std::clamp(points, 0.0, MAX_IMAGE_SPACE) * 100.0) / 100.0
                   : fallback;
    };
    normalized.spaceAbove = space(image.spaceAbove, DEFAULT_IMAGE_SPACE_ABOVE);
    normalized.spaceBelow = space(image.spaceBelow, DEFAULT_IMAGE_SPACE_BELOW);
    normalized.spaceBeside = space(image.spaceBeside, DEFAULT_IMAGE_SPACE_BESIDE);
    normalized.borderColor = image.borderColor.isValid() ? image.borderColor.toRgb() : QColor();
    if (normalized.borderColor.isValid()) {
        normalized.borderColor.setAlpha(255);
    }
    normalized.borderPadding =
        std::isfinite(image.borderPadding)
            ? std::round(std::clamp(image.borderPadding, 0.0, MAX_IMAGE_BORDER_PADDING) * 100.0) /
                  100.0
            : 0.0;
    return normalized;
}

QRect croppedRect(const QSize& filePixels, const ImageCrop& crop)
{
    const ImageCrop clamped = normalizedCrop(crop);
    const int left = static_cast<int>(std::lround(filePixels.width() * clamped.left / 100.0));
    const int right = static_cast<int>(std::lround(filePixels.width() * clamped.right / 100.0));
    const int top = static_cast<int>(std::lround(filePixels.height() * clamped.top / 100.0));
    const int bottom = static_cast<int>(std::lround(filePixels.height() * clamped.bottom / 100.0));
    return QRect(left, top, std::max(1, filePixels.width() - left - right),
                 std::max(1, filePixels.height() - top - bottom));
}

namespace {

/// The sides of a crop clockwise from the top: top, right, bottom, left
std::array<double, 4> sidesOf(const ImageCrop& crop)
{
    return {crop.top, crop.right, crop.bottom, crop.left};
}

ImageCrop cropOf(const std::array<double, 4>& sides)
{
    return ImageCrop{sides[3], sides[0], sides[1], sides[2]};
}

}  // namespace

ImageCrop shownCrop(const ImageProperties& image)
{
    std::array<double, 4> sides = sidesOf(image.crop);
    // Mirrored first, then turned clockwise: each side goes a quarter on
    if (image.flipHorizontal) {
        std::swap(sides[1], sides[3]);
    }
    if (image.flipVertical) {
        std::swap(sides[0], sides[2]);
    }
    std::array<double, 4> shown{};
    for (size_t side = 0; side < sides.size(); ++side) {
        shown[(side + static_cast<size_t>(image.rotation)) % 4] = sides[side];
    }
    return cropOf(shown);
}

ImageCrop fileCrop(const ImageCrop& shown, const ImageProperties& image)
{
    const std::array<double, 4> sides = sidesOf(shown);
    std::array<double, 4> file{};
    for (size_t side = 0; side < sides.size(); ++side) {
        file[side] = sides[(side + static_cast<size_t>(image.rotation)) % 4];
    }
    if (image.flipHorizontal) {
        std::swap(file[1], file[3]);
    }
    if (image.flipVertical) {
        std::swap(file[0], file[2]);
    }
    return cropOf(file);
}

ImageProperties withShownCrop(const ImageProperties& image, const ImageCrop& crop, bool keepScale,
                              double widthCentimeters)
{
    ImageProperties cropped = normalizedImage(image);
    const ImageCrop before = shownCrop(cropped);
    cropped.crop = normalizedCrop(fileCrop(crop, cropped));
    const ImageCrop after = shownCrop(cropped);
    // The part of the whole picture shown, across and down, after against before
    const double byWidth =
        (100.0 - after.left - after.right) / (100.0 - before.left - before.right);
    const double byHeight =
        (100.0 - after.top - after.bottom) / (100.0 - before.top - before.bottom);
    if (keepScale) {
        // A width of the file's own follows its cropped pixels by itself
        if (cropped.unit != ImageWidthUnit::Natural) {
            cropped.width *= byWidth;
        }
        if (cropped.height > 0.0) {
            cropped.height *= byHeight;
        }
    } else {
        if (cropped.unit == ImageWidthUnit::Natural && widthCentimeters > 0.0) {
            cropped.unit = ImageWidthUnit::Centimeters;
            cropped.width = widthCentimeters;
        }
        if (cropped.height > 0.0) {
            cropped.height *= byHeight / byWidth;
        }
    }
    return normalizedImage(cropped);
}

QSize shownPixels(const QSize& filePixels, const ImageProperties& image)
{
    const QSize cropped = croppedRect(filePixels, image.crop).size();
    return image.rotation % 2 == 1 ? cropped.transposed() : cropped;
}

QImage shownPicture(const QImage& picture, const ImageProperties& image, const QSize& pixels)
{
    if (picture.isNull() || pixels.isEmpty()) {
        return QImage();
    }
    QImage shown = image.crop.isEmpty() ? picture : picture.copy(croppedRect(picture.size(), image.crop));
    if (image.rotation != 0 || image.flipHorizontal || image.flipVertical) {
        // Mirrored first, as the file shows it, then turned
        QTransform transform;
        transform.rotate(QUARTER_TURN * image.rotation);
        transform.scale(image.flipHorizontal ? -1.0 : 1.0, image.flipVertical ? -1.0 : 1.0);
        shown = shown.transformed(transform);
    }
    if (shown.size() != pixels) {
        shown = shown.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    const bool recolored = image.filter != ImageFilter::None || image.brightness != 0 ||
                           image.contrast != 0;
    if (!recolored && image.transparency == 0) {
        return shown;
    }

    // The colors as CSS filters change them: the corrections first (a dark scan made
    // lighter before its threshold), then the filter, then the transparency
    shown = shown.convertToFormat(QImage::Format_ARGB32);
    const double brightness = 1.0 + image.brightness / 100.0;
    const double contrast = 1.0 + image.contrast / 100.0;
    const double threshold = image.threshold / 100.0;
    const double opacity = 1.0 - image.transparency / 100.0;
    for (int y = 0; y < shown.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(shown.scanLine(y));
        for (int x = 0; x < shown.width(); ++x) {
            const QRgb pixel = line[x];
            double r = qRed(pixel) / 255.0;
            double g = qGreen(pixel) / 255.0;
            double b = qBlue(pixel) / 255.0;
            if (recolored) {
                for (double* c : {&r, &g, &b}) {
                    *c = channel((*c * brightness - 0.5) * contrast + 0.5);
                }
                const double luma = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                switch (image.filter) {
                    case ImageFilter::None:
                        break;
                    case ImageFilter::Grayscale:
                        r = g = b = luma;
                        break;
                    case ImageFilter::Sepia: {
                        const double sr = 0.393 * r + 0.769 * g + 0.189 * b;
                        const double sg = 0.349 * r + 0.686 * g + 0.168 * b;
                        const double sb = 0.272 * r + 0.534 * g + 0.131 * b;
                        r = channel(sr);
                        g = channel(sg);
                        b = channel(sb);
                        break;
                    }
                    case ImageFilter::BlackWhite:
                        r = g = b = luma < threshold ? 0.0 : 1.0;
                        break;
                    case ImageFilter::Wash:
                        // A little gray, and most of the way to white: the paper stays
                        // white, the darkest parts become a light gray
                        for (double* c : {&r, &g, &b}) {
                            const double grayer = *c + (luma - *c) * WASH_GRAY;
                            *c = channel(1.0 - (1.0 - grayer) * WASH_DEPTH);
                        }
                        break;
                }
            }
            const int alpha = static_cast<int>(std::lround(qAlpha(pixel) * opacity));
            line[x] = qRgba(static_cast<int>(std::lround(r * 255.0)),
                            static_cast<int>(std::lround(g * 255.0)),
                            static_cast<int>(std::lround(b * 255.0)), alpha);
        }
    }
    return shown;
}

QString pictureLookKey(const ImageProperties& image)
{
    if (image.hasPlainPicture()) {
        return QString();
    }
    const ImageCrop& crop = image.crop;
    return QStringLiteral("%1|%2%3|%4,%5,%6,%7|%8,%9,%10,%11,%12")
        .arg(image.rotation)
        .arg(image.flipHorizontal ? 1 : 0)
        .arg(image.flipVertical ? 1 : 0)
        .arg(crop.left)
        .arg(crop.top)
        .arg(crop.right)
        .arg(crop.bottom)
        .arg(static_cast<int>(image.filter))
        .arg(image.brightness)
        .arg(image.contrast)
        .arg(image.filter == ImageFilter::BlackWhite ? image.threshold : 0)
        .arg(image.transparency);
}

QString imageFilterKml(ImageFilter filter)
{
    const int index = static_cast<int>(filter);
    return index > 0 && index < static_cast<int>(std::size(FILTER_NAMES))
               ? QLatin1String(FILTER_NAMES[index])
               : QString();
}

QString imageWrapKml(ImageWrap wrap)
{
    const int index = static_cast<int>(wrap);
    return index > 0 && index < static_cast<int>(std::size(WRAP_NAMES))
               ? QLatin1String(WRAP_NAMES[index])
               : QString();
}

// =============================================================================
// Files
// =============================================================================

bool isSafeImageSource(const QString& source)
{
    if (source.isEmpty() || source.startsWith(QLatin1Char('/')) ||
        source.startsWith(QLatin1Char('\\')) || source.contains(QLatin1Char(':')) ||
        source.contains(QChar(0))) {
        return false;  // a path of the whole disk, a drive ("C:"), a scheme ("https:")
    }
    const QStringList parts = QString(source).replace(QLatin1Char('\\'), QLatin1Char('/'))
                                  .split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return !parts.isEmpty() &&
           std::none_of(parts.cbegin(), parts.cend(),
                        [](const QString& part) { return part == QStringLiteral(".."); });
}

bool isImageFileName(const QString& fileName)
{
    const QString suffix = QFileInfo(fileName).suffix().toLower();
    return std::any_of(std::begin(IMAGE_EXTENSIONS), std::end(IMAGE_EXTENSIONS),
                       [&suffix](const char* extension) { return suffix == QLatin1String(extension); });
}

QString imageFileFilter(const QString& imagesTitle)
{
    QStringList patterns;
    for (const char* extension : IMAGE_EXTENSIONS) {
        patterns << QStringLiteral("*.") + QLatin1String(extension);
    }
    return imagesTitle + QStringLiteral(" (") + patterns.join(QLatin1Char(' ')) +
           QLatin1Char(')');
}

// =============================================================================
// One filter for every image
// =============================================================================

ImageProperties withImageFilter(const ImageProperties& image, ImageFilter filter, int threshold)
{
    ImageProperties changed = image;
    changed.filter = filter;
    if (filter == ImageFilter::BlackWhite) {
        changed.threshold = threshold;
    }
    return normalizedImage(changed);
}

std::vector<int> imagesWithOtherFilter(const QTextDocument& document, ImageFilter filter,
                                       int threshold)
{
    std::vector<int> changed;
    for (const int position : imagePositions(document, 0, document.characterCount())) {
        const std::optional<ImageProperties> image = imageAt(document, position);
        if (image && withImageFilter(*image, filter, threshold) != normalizedImage(*image)) {
            changed.push_back(position);
        }
    }
    return changed;
}

QString withImageFilterKml(const QString& kml, ImageFilter filter, int threshold, int* count)
{
    int changed = 0;
    QString result;
    qsizetype done = 0;
    QXmlStreamReader reader(kml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() || reader.name() != u"img") {
            continue;
        }
        // The reader is past the start tag, and a text before it took its "<" along: the tag
        // begins at the last "<" (an attribute holds none)
        const qsizetype start = kml.lastIndexOf(QLatin1Char('<'), reader.characterOffset() - 1);
        const ImageProperties image = imagePropertiesOfKml(reader.attributes());
        reader.skipCurrentElement();
        const qsizetype end = reader.characterOffset();
        // The element where the reader says it is (an image without a file stays)
        if (image.source.isEmpty() || start < 0 || start < done || end <= start ||
            !QStringView(kml).mid(start).startsWith(u"<img")) {
            continue;
        }
        const ImageProperties filtered = withImageFilter(image, filter, threshold);
        if (filtered == image) {
            continue;
        }
        result += QStringView(kml).mid(done, start - done);
        result += imageKml(filtered);
        done = end;
        ++changed;
    }
    if (count != nullptr) {
        *count = changed;
    }
    if (changed == 0 || reader.hasError()) {
        if (count != nullptr && reader.hasError()) {
            *count = 0;
        }
        return kml;  // nothing to change, or a text that is not KML
    }
    result += QStringView(kml).mid(done);
    return result;
}

}  // namespace kalahari::editor
