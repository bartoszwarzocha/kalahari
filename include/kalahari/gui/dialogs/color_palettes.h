// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file color_palettes.h
/// @brief The palettes of the color window: ten families of named colors in six shades

#ifndef KALAHARI_GUI_DIALOGS_COLOR_PALETTES_H
#define KALAHARI_GUI_DIALOGS_COLOR_PALETTES_H

#include <QColor>
#include <QList>
#include <QString>

namespace kalahari::gui::dialogs {

/// @brief A color of a palette with its name, e.g. "Ochre, medium light"
struct NamedColor {
    QColor color;  ///< The color of the palette
    QString name;  ///< Its name: "Ochre, medium light"
};

/// @brief A palette: ten families of colors (its columns) in six shades (its rows), from the
/// lightest to the darkest
struct ColorPalette {
    QString id;               ///< Kept in the settings: "basic", "kalahari", ...
    QString name;             ///< Shown in the list of palettes
    QString description;      ///< Shown under the list
    QList<NamedColor> colors; ///< Row by row: the lightest shade of each family first
};

constexpr int PALETTE_FAMILIES = 10;  ///< The columns of a palette
constexpr int PALETTE_SHADES = 6;     ///< The rows of a palette

/// @brief The palettes, named in the language of the program: Basic, Kalahari, Okavango,
/// Pastel, Ink and Paper, Savanna Dusk
QList<ColorPalette> colorPalettes();

/// @brief A color from hue, saturation and lightness in degrees and percent, rounded to whole
/// 0-255 values as HEX and RGB show it, so the same color always compares equal
QColor colorFromHsl(int hue, int saturation, int lightness);

/// @brief The name of @p color in @p palettes, those first that come first; empty when no
/// palette has it
QString paletteColorName(const QList<ColorPalette>& palettes, const QColor& color);

/// @brief The name of the color of @p palettes that looks closest to @p color
QString closestPaletteColorName(const QList<ColorPalette>& palettes, const QColor& color);

} // namespace kalahari::gui::dialogs

#endif  // KALAHARI_GUI_DIALOGS_COLOR_PALETTES_H
