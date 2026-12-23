// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images.cpp
/// @brief Images in the text: a picture that is a character of its line

#include "kalahari/editor/text_images.h"

#include "kalahari/core/ascii_characters.h"
#include "kalahari/editor/block_space.h"
#include "kalahari/editor/detail/text_images_internal.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QFileInfo>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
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

/// The extensions of the files the editor shows
constexpr const char* IMAGE_EXTENSIONS[] = {"png", "jpg", "jpeg", "gif", "bmp", "svg"};

/// The first of the two last codes of UTF-16, U+FFFE and U+FFFF, which XML does not take
constexpr char16_t FIRST_NOT_IN_XML = 0xFFFE;

/// A border is opaque: the file keeps its color without alpha (#rrggbb)
constexpr int BORDER_ALPHA = 255;

/// Text an attribute of XML can hold: each control character (a line break, a tab) a space
QString withoutControls(const QString& text)
{
    QString kept = text;
    for (QChar& ch : kept) {
        if (core::isAsciiControl(ch) || ch == QChar::LineSeparator ||
            ch == QChar::ParagraphSeparator || ch == QChar::ObjectReplacementCharacter ||
            ch.unicode() >= FIRST_NOT_IN_XML) {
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
    ImageCrop clamped{.left = side(crop.left),
                      .top = side(crop.top),
                      .right = side(crop.right),
                      .bottom = side(crop.bottom)};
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

/// A value of an enum with a name in @p names (one for each value, from 0), else @p fallback
template <typename Enum, std::size_t Count>
Enum knownOr(Enum value, const std::array<const char*, Count>& names, Enum fallback)
{
    const int index = static_cast<int>(value);
    return index >= 0 && index < static_cast<int>(names.size()) ? value : fallback;
}

/// A finite value clamped, to two decimals as KML writes it; @p fallback for another one
double hundredths(double value, double least, double most, double fallback)
{
    return std::isfinite(value) ? std::round(std::clamp(value, least, most) * 100.0) / 100.0
                                : fallback;
}

/// The width and the height of an image clamped: a width of 0 or less the file's own, no
/// height of its own when it has none above 0
void normalizeSize(ImageProperties& image)
{
    if (image.unit == ImageWidthUnit::Natural || !(image.width > 0.0)) {
        image.unit = ImageWidthUnit::Natural;
        image.width = 0.0;
    } else if (image.unit == ImageWidthUnit::Percent) {
        image.width = std::clamp(image.width, MIN_IMAGE_PERCENT, MAX_IMAGE_PERCENT);
    } else {
        image.width = std::clamp(image.width, MIN_IMAGE_CENTIMETERS, MAX_IMAGE_CENTIMETERS);
    }
    image.height = std::isfinite(image.height) && image.height > 0.0
                       ? std::clamp(image.height, MIN_IMAGE_CENTIMETERS, MAX_IMAGE_CENTIMETERS)
                       : 0.0;
}

/// The positions of the images of a fragment from @p from to before @p to
void addImagePositions(std::vector<int>& positions, const QTextFragment& fragment, int from,
                       int to)
{
    const QString text = fragment.text();
    for (qsizetype i = 0; i < text.size(); ++i) {
        const int position = fragment.position() + static_cast<int>(i);
        if (text.at(i) == QChar::ObjectReplacementCharacter && position >= from && position < to) {
            positions.push_back(position);
        }
    }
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
    image.crop = ImageCrop{.left = format.doubleProperty(IMAGE_CROP_LEFT_PROPERTY),
                           .top = format.doubleProperty(IMAGE_CROP_TOP_PROPERTY),
                           .right = format.doubleProperty(IMAGE_CROP_RIGHT_PROPERTY),
                           .bottom = format.doubleProperty(IMAGE_CROP_BOTTOM_PROPERTY)};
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
            if (const QTextFragment fragment = it.fragment();
                fragment.isValid() && isImageFormat(fragment.charFormat())) {
                addImagePositions(positions, fragment, from, to);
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
    normalizeSize(normalized);
    normalized.name = withoutControls(image.name).trimmed();
    normalized.description = withoutControls(image.description).trimmed();
    normalized.rotation = ((image.rotation % 4) + 4) % 4;
    normalized.crop = normalizedCrop(image.crop);
    normalized.filter = knownOr(image.filter, FILTER_NAMES, ImageFilter::None);
    normalized.brightness = std::clamp(image.brightness, MIN_IMAGE_CORRECTION, MAX_IMAGE_CORRECTION);
    normalized.contrast = std::clamp(image.contrast, MIN_IMAGE_CORRECTION, MAX_IMAGE_CORRECTION);
    normalized.threshold = std::clamp(image.threshold, MIN_IMAGE_THRESHOLD, MAX_IMAGE_THRESHOLD);
    normalized.transparency = std::clamp(image.transparency, 0, MAX_IMAGE_TRANSPARENCY);
    normalized.borderLine = knownOr(image.borderLine, BORDER_NAMES, ImageBorderLine::None);
    normalized.wrap = knownOr(image.wrap, WRAP_NAMES, ImageWrap::Inline);
    normalized.borderWidth = hundredths(image.borderWidth, MIN_IMAGE_BORDER_WIDTH,
                                        MAX_IMAGE_BORDER_WIDTH, DEFAULT_IMAGE_BORDER_WIDTH);
    normalized.spaceAbove = hundredths(image.spaceAbove, 0.0, MAX_IMAGE_SPACE,
                                       DEFAULT_IMAGE_SPACE_ABOVE);
    normalized.spaceBelow = hundredths(image.spaceBelow, 0.0, MAX_IMAGE_SPACE,
                                       DEFAULT_IMAGE_SPACE_BELOW);
    normalized.spaceBeside = hundredths(image.spaceBeside, 0.0, MAX_IMAGE_SPACE,
                                        DEFAULT_IMAGE_SPACE_BESIDE);
    normalized.borderColor = image.borderColor.isValid() ? image.borderColor.toRgb() : QColor();
    if (normalized.borderColor.isValid()) {
        normalized.borderColor.setAlpha(BORDER_ALPHA);
    }
    normalized.borderPadding =
        hundredths(image.borderPadding, 0.0, MAX_IMAGE_BORDER_PADDING, 0.0);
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
    return ImageCrop{.left = sides[3], .top = sides[0], .right = sides[1], .bottom = sides[2]};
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
