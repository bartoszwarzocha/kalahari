// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation_colors.h
/// @brief The colors of the panels of kinds (Annotations; Spelling and Grammar): the cards,
///        readable on the panel and on the paper, the dots of the kinds and the texts

#ifndef KALAHARI_GUI_PANELS_ANNOTATION_COLORS_H
#define KALAHARI_GUI_PANELS_ANNOTATION_COLORS_H

#include "kalahari/core/theme.h"

#include <QColor>
#include <QIcon>
#include <QPalette>

namespace kalahari::gui {

using core::contrastRatio;
using core::mixedColor;
using core::readableColor;

/// @brief The contrast every text of a card has with the card at least (WCAG, normal text)
constexpr double MIN_TEXT_CONTRAST = 4.5;

/// @brief The contrast an optimized color of a kind has with what it is shown on at least: of
///        the parts of a picture one must see (WCAG, graphical objects)
constexpr double MIN_MARK_CONTRAST = 3.0;

/// @brief The colors of a card of one kind of annotation: in the Annotations panel, or the
/// frame its text is written in
///
/// Every color of text has at least MIN_TEXT_CONTRAST with the card's background.
struct AnnotationCardColors {
    QColor kind;        ///< The kind's own color: the bar on the left
    QColor background;  ///< The card: what it lies on, tinted with the kind's color
    QColor kindName;    ///< The kind's name: its color, darker or lighter to be read
    QColor text;        ///< The annotation's text
    QColor secondary;   ///< Less important text: the chapter, the date, a hint, a done one

    bool operator==(const AnnotationCardColors& other) const = default;
};

/// @brief A theme's color of a kind (a mark, a wave, a frame) as it is shown on a background
///
/// With "Optimize colors in themes" on (@p optimize), a color too light for a light background
/// is darkened and one too dark for a dark background lightened, as little as gives it
/// MIN_MARK_CONTRAST there (readableColor()); otherwise, and for an invalid color, the color
/// itself.
QColor shownColor(const QColor& color, const QColor& background, bool optimize);

/// @brief Whether a surface the cards lie on is dark: the cards there take more of their
///        kinds' colors to be told apart
bool isDarkSurface(const QColor& surface);

/// @brief The colors of a card of a kind whose background is tinted already: the kind's name
///        and the texts readable on it
/// @param kindColor The kind's color
/// @param background The card's background
/// @param text The color of the text on the surface the card lies on
AnnotationCardColors cardColorsOn(const QColor& kindColor, const QColor& background,
                                  const QColor& text);

/// @brief The colors of the cards of a kind
/// @param kindColor The kind's color (from the theme)
/// @param surface What the cards lie on: the panel's base, or the paper
/// @param text The color of the text on that surface
/// @param tint How much of the kind's color the card has, as a share of the usual (the cards
///        under the paragraphs, Settings > Annotations); at most 0.6 of the color in all
AnnotationCardColors annotationCardColors(const QColor& kindColor, const QColor& surface,
                                          const QColor& text, double tint = 1.0);

/// @brief Less important text on a background (a date, a hint): between the text and the
///        background, readable on it
QColor secondaryTextColor(const QColor& text, const QColor& background);

/// @brief The frame of a control on a background: between the text and the background
QColor controlBorderColor(const QColor& text, const QColor& background);

/// @brief A theme's color, or the palette's when the theme has none
QColor themeColor(const QColor& color, const QPalette& palette, QPalette::ColorRole role);

/// @brief The dot in a kind's color on the button of the kind
QIcon kindDot(const QColor& color, qreal devicePixelRatio);

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_ANNOTATION_COLORS_H
