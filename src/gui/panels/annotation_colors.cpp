// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation_colors.cpp
/// @brief The colors of the panels of kinds (Annotations; Spelling and Grammar): the cards,
///        readable on the panel and on the paper, the dots of the kinds and the texts

#include "kalahari/gui/panels/annotation_colors.h"

#include <QPainter>
#include <QPixmap>
#include <QRectF>
#include <QSize>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// @brief How much of the kind's color a card has on a light and on a dark surface
constexpr double LIGHT_TINT = 0.16;
constexpr double DARK_TINT = 0.24;

/// @brief The most of the kind's color a card has, whatever the tint asked for
constexpr double MAX_TINT = 0.6;

/// @brief How far the less important text is from the text, toward the background
constexpr double SECONDARY_SHARE = 0.38;

/// @brief How far the frame of a control is from the text, toward the background
constexpr double BORDER_SHARE = 0.55;

/// @brief A surface less light than this is dark (QColor::lightness(), 0 to 255)
constexpr int DARK_LIGHTNESS = 128;

/// @brief The dot of a kind, in device-independent pixels
constexpr int DOT_SIZE = 8;

}  // namespace

QColor shownColor(const QColor& color, const QColor& background, bool optimize) {
    if (!optimize || !color.isValid()) {
        return color;
    }
    return readableColor(color, background, MIN_MARK_CONTRAST);
}

bool isDarkSurface(const QColor& surface) {
    return surface.lightness() < DARK_LIGHTNESS;
}

AnnotationCardColors cardColorsOn(const QColor& kindColor, const QColor& background,
                                  const QColor& text) {
    AnnotationCardColors colors;
    colors.kind = kindColor;
    colors.background = background;
    colors.kindName = readableColor(kindColor, background, MIN_TEXT_CONTRAST);
    colors.text = readableColor(text, background, MIN_TEXT_CONTRAST);
    colors.secondary = secondaryTextColor(colors.text, background);
    return colors;
}

AnnotationCardColors annotationCardColors(const QColor& kindColor, const QColor& surface,
                                          const QColor& text, double tint) {
    const double share = (isDarkSurface(surface) ? DARK_TINT : LIGHT_TINT) * std::max(0.0, tint);
    return cardColorsOn(kindColor, mixedColor(surface, kindColor, std::min(share, MAX_TINT)),
                        text);
}

QColor secondaryTextColor(const QColor& text, const QColor& background) {
    return readableColor(mixedColor(text, background, SECONDARY_SHARE), background,
                         MIN_TEXT_CONTRAST);
}

QColor controlBorderColor(const QColor& text, const QColor& background) {
    return mixedColor(text, background, BORDER_SHARE);
}

QColor themeColor(const QColor& color, const QPalette& palette, QPalette::ColorRole role) {
    return color.isValid() ? color : palette.color(role);
}

QIcon kindDot(const QColor& color, qreal devicePixelRatio) {
    QPixmap pixmap(QSize(DOT_SIZE, DOT_SIZE) * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(0, 0, DOT_SIZE, DOT_SIZE));
    return {pixmap};
}

}  // namespace kalahari::gui
