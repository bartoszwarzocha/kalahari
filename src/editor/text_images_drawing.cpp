// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_images_drawing.cpp
/// @brief Images: their pictures as they show (crop, turn, colors) and their frames drawn

#include "kalahari/editor/detail/text_images_internal.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/editor/text_images.h"

#include <QBrush>
#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QRectF>
#include <QSize>
#include <QTransform>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

namespace kalahari::editor {


namespace {

/// The filter Wash: how much of the colors goes to gray
constexpr double WASH_GRAY = 0.3;

/// The filter Wash: how much of the dark is kept
constexpr double WASH_DEPTH = 0.3;

/// The largest value of a channel of a pixel of Qt (QRgb)
constexpr double CHANNEL_MAX = 255.0;

/// The middle of a channel (0 to 1), around which the contrast stretches the colors
constexpr double MID_CHANNEL = 0.5;

/// The weights of the red, green and blue of a pixel in a channel made of them
using ChannelWeights = std::array<double, 3>;

/// The brightness of a pixel (Rec. 709)
constexpr ChannelWeights LUMA{0.2126, 0.7152, 0.0722};

/// The red of the filter Sepia, as CSS makes it
constexpr ChannelWeights SEPIA_RED{0.393, 0.769, 0.189};

/// The green of the filter Sepia, as CSS makes it
constexpr ChannelWeights SEPIA_GREEN{0.349, 0.686, 0.168};

/// The blue of the filter Sepia, as CSS makes it
constexpr ChannelWeights SEPIA_BLUE{0.272, 0.534, 0.131};

/// The channels of a pixel, 0 to 1
struct Rgb {
    double r = 0.0;  ///< Red
    double g = 0.0;  ///< Green
    double b = 0.0;  ///< Blue
};

/// A channel made of the red, green and blue of @p pixel
double weighted(const ChannelWeights& weights, const Rgb& pixel)
{
    return (weights[0] * pixel.r) + (weights[1] * pixel.g) + (weights[2] * pixel.b);
}

/// A channel of a pixel (0 to 1) clamped
double channel(double value)
{
    return std::clamp(value, 0.0, 1.0);
}

/// The channels of a pixel after an image's filter
/// @param threshold The threshold of black and white, 0 to 1
Rgb filtered(const Rgb& pixel, ImageFilter filter, double threshold)
{
    const double luma = weighted(LUMA, pixel);
    switch (filter) {
        case ImageFilter::None:
            break;
        case ImageFilter::Grayscale:
            return {.r = luma, .g = luma, .b = luma};
        case ImageFilter::Sepia:
            return {.r = channel(weighted(SEPIA_RED, pixel)),
                    .g = channel(weighted(SEPIA_GREEN, pixel)),
                    .b = channel(weighted(SEPIA_BLUE, pixel))};
        case ImageFilter::BlackWhite: {
            const double shade = luma < threshold ? 0.0 : 1.0;
            return {.r = shade, .g = shade, .b = shade};
        }
        case ImageFilter::Wash: {
            // A little gray, and most of the way to white: the paper stays white, the darkest
            // parts become a light gray
            const auto washed = [luma](double value) {
                const double grayer = value + ((luma - value) * WASH_GRAY);
                return channel(1.0 - ((1.0 - grayer) * WASH_DEPTH));
            };
            return {.r = washed(pixel.r), .g = washed(pixel.g), .b = washed(pixel.b)};
        }
    }
    return pixel;
}

/// The colors of a picture as CSS filters change them: the corrections first (a dark scan
/// made lighter before its threshold), then the filter, then the transparency
/// @param recolored Whether it has a filter or corrections; false: only its transparency
void recolor(QImage& picture, const ImageProperties& image, bool recolored)
{
    const double brightness = 1.0 + (image.brightness / 100.0);
    const double contrast = 1.0 + (image.contrast / 100.0);
    const double threshold = image.threshold / 100.0;
    const double opacity = 1.0 - (image.transparency / 100.0);
    const auto corrected = [brightness, contrast](double value) {
        return channel((((value * brightness) - MID_CHANNEL) * contrast) + MID_CHANNEL);
    };
    const auto value = [](double shown) {
        return static_cast<int>(std::lround(shown * CHANNEL_MAX));
    };
    // Each line copied out of the picture and back, as pixels of 32 bits
    std::vector<QRgb> line(static_cast<std::size_t>(picture.width()));
    const std::size_t lineBytes = line.size() * sizeof(QRgb);
    for (int y = 0; y < picture.height(); ++y) {
        std::memcpy(line.data(), picture.constScanLine(y), lineBytes);
        for (QRgb& pixel : line) {
            Rgb shown{.r = qRed(pixel) / CHANNEL_MAX,
                      .g = qGreen(pixel) / CHANNEL_MAX,
                      .b = qBlue(pixel) / CHANNEL_MAX};
            if (recolored) {
                shown = filtered(
                    {.r = corrected(shown.r), .g = corrected(shown.g), .b = corrected(shown.b)},
                    image.filter, threshold);
            }
            const int alpha = static_cast<int>(std::lround(qAlpha(pixel) * opacity));
            pixel = qRgba(value(shown.r), value(shown.g), value(shown.b), alpha);
        }
        std::memcpy(picture.scanLine(y), line.data(), lineBytes);
    }
}

/// The pen of an image's border lines (a double border: two solid ones)
Qt::PenStyle penStyleOf(ImageBorderLine line)
{
    switch (line) {
        case ImageBorderLine::Dashed:
            return Qt::DashLine;
        case ImageBorderLine::Dotted:
            return Qt::DotLine;
        case ImageBorderLine::None:
        case ImageBorderLine::Solid:
        case ImageBorderLine::Double:
            break;
    }
    return Qt::SolidLine;
}

}  // namespace

QImage shownPicture(const QImage& picture, const ImageProperties& image, const QSize& pixels)
{
    if (picture.isNull() || pixels.isEmpty()) {
        return {};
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
    shown = shown.convertToFormat(QImage::Format_ARGB32);
    recolor(shown, image, recolored);
    return shown;
}

QRectF drawImageFrame(QPainter& painter, const QRectF& box, const ImageProperties& image,
                      double pixels, const QColor& textColor, const QBrush& paper)
{
    const double shadow = image.shadow ? std::round(IMAGE_SHADOW_POINTS * pixels) : 0.0;
    // The frame's outer edge: the box less the room of the shadow
    const QRectF outer = box.adjusted(0.0, 0.0, -shadow, -shadow);
    const QColor color = image.borderColor.isValid() ? image.borderColor : textColor;
    painter.save();
    if (image.shadow) {
        QColor shade = color;
        shade.setAlphaF(shade.alphaF() * IMAGE_SHADOW_OPACITY);
        painter.fillRect(outer.translated(shadow, shadow), shade);
        // The paper under the picture, so the shadow shows only beside it (a transparent
        // picture, its padding)
        painter.fillRect(outer, paper);
    }
    if (image.borderLine != ImageBorderLine::None) {
        const double width = std::max(1.0, image.borderWidth * pixels);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, width, penStyleOf(image.borderLine), Qt::FlatCap, Qt::MiterJoin));
        const double half = width / 2.0;
        painter.drawRect(outer.adjusted(half, half, -half, -half));
        if (image.borderLine == ImageBorderLine::Double) {
            const double inner = (width * (DOUBLE_BORDER_LINES - 1.0)) + half;
            painter.drawRect(outer.adjusted(inner, inner, -inner, -inner));
        }
    }
    painter.restore();
    return outer;
}

}  // namespace kalahari::editor
