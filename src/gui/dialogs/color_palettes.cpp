// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file color_palettes.cpp
/// @brief The palettes of the color window

#include "kalahari/gui/dialogs/color_palettes.h"

#include <QCoreApplication>

#include <array>
#include <cstddef>
#include <limits>

namespace kalahari::gui::dialogs {

namespace {

constexpr const char* CONTEXT = "ColorPalettes";

/// @brief A family of colors: its name, and its hue and saturation in degrees and percent
struct Family {
    const char* name;
    int hue;
    int saturation;
};

/// @brief A palette as data: its families in its lightness, from light to dark, in percent.
/// Basic has greys from white to black in its first column.
struct PaletteData {
    const char* id;
    const char* name;
    const char* description;
    bool greys;
    std::array<int, PALETTE_SHADES> lightness;
    std::array<Family, PALETTE_FAMILIES> families;
};

/// @brief The lightness of the greys, from white to black
constexpr std::array<int, PALETTE_SHADES> GREY_LIGHTNESS = {100, 80, 60, 40, 20, 0};

// The greys of Basic have names of their own; the first family is only its column
const std::array<const char*, PALETTE_SHADES> GREY_NAMES = {
    QT_TRANSLATE_NOOP("ColorPalettes", "White"),
    QT_TRANSLATE_NOOP("ColorPalettes", "Light grey"),
    QT_TRANSLATE_NOOP("ColorPalettes", "Grey"),
    QT_TRANSLATE_NOOP("ColorPalettes", "Dark grey"),
    QT_TRANSLATE_NOOP("ColorPalettes", "Very dark grey"),
    QT_TRANSLATE_NOOP("ColorPalettes", "Black")};

//: The name of a color of a palette in its shade; %1: the name of its family. In Polish:
//: %1 – bardzo jasny odcień (and so on for the other shades)
const std::array<const char*, PALETTE_SHADES> SHADE_NAMES = {
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, very light"),
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, light"),
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, medium light"),
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, medium dark"),
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, dark"),
    QT_TRANSLATE_NOOP("ColorPalettes", "%1, very dark")};

const std::array<PaletteData, 6> PALETTES = {{
    {.id = "basic",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Basic"),
     .description = QT_TRANSLATE_NOOP("ColorPalettes", "Plain, clear colors and greys"),
     .greys = true,
     .lightness = {88, 76, 62, 48, 34, 22},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Grey"), .hue = 0, .saturation = 0},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Red"), .hue = 0, .saturation = 70},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Orange"), .hue = 30, .saturation = 80},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Yellow"), .hue = 50, .saturation = 80},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Green"), .hue = 120, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Turquoise"), .hue = 170, .saturation = 55},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Sky blue"), .hue = 200, .saturation = 65},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Blue"), .hue = 220, .saturation = 65},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Violet"), .hue = 270, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Pink"), .hue = 320, .saturation = 55}}}},
    {.id = "kalahari",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Kalahari"),
     .description = QT_TRANSLATE_NOOP(
         "ColorPalettes", "Stone, sand, ochre and terracotta of the desert, its grasses and sky"),
     .greys = false,
     .lightness = {88, 76, 63, 50, 38, 26},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Stone"), .hue = 30, .saturation = 10},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Sand"), .hue = 42, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Dry grass"), .hue = 52, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Ochre"), .hue = 36, .saturation = 72},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Dune"), .hue = 24, .saturation = 70},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Terracotta"), .hue = 12, .saturation = 52},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Pink dusk"), .hue = 345, .saturation = 35},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Acacia"), .hue = 75, .saturation = 25},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Desert sky"), .hue = 205, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Desert night"),
            .hue = 225,
            .saturation = 35}}}},
    {.id = "okavango",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Okavango"),
     .description = QT_TRANSLATE_NOOP("ColorPalettes",
                                      "Greens, azures and blues of the Okavango Delta"),
     .greys = false,
     .lightness = {88, 74, 60, 47, 35, 23},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Marsh"), .hue = 90, .saturation = 12},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Papyrus"), .hue = 70, .saturation = 45},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Reed"), .hue = 95, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Leaves"), .hue = 115, .saturation = 45},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Emerald"), .hue = 150, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Lagoon"), .hue = 175, .saturation = 55},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Azure"), .hue = 192, .saturation = 70},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Clear sky"), .hue = 205, .saturation = 65},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Deep water"), .hue = 218, .saturation = 60},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Water lily"),
            .hue = 255,
            .saturation = 35}}}},
    {.id = "pastel",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Pastel"),
     .description = QT_TRANSLATE_NOOP("ColorPalettes", "Soft, whitened colors"),
     .greys = false,
     .lightness = {95, 91, 87, 83, 78, 73},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Pearl"), .hue = 30, .saturation = 15},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Powder pink"), .hue = 340, .saturation = 60},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Peach"), .hue = 20, .saturation = 75},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Apricot"), .hue = 35, .saturation = 80},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Vanilla"), .hue = 50, .saturation = 75},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Pistachio"), .hue = 90, .saturation = 45},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Mint"), .hue = 150, .saturation = 45},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Pale blue"), .hue = 195, .saturation = 60},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Forget-me-not"),
            .hue = 215,
            .saturation = 65},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Lavender"), .hue = 260, .saturation = 45}}}},
    {.id = "ink",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Ink and Paper"),
     .description = QT_TRANSLATE_NOOP("ColorPalettes", "Colors of paper, ink and pencil"),
     .greys = false,
     .lightness = {94, 82, 67, 52, 37, 22},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Paper"), .hue = 45, .saturation = 35},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Parchment"), .hue = 38, .saturation = 50},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Sepia"), .hue = 28, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Iron gall ink"), .hue = 20, .saturation = 25},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Graphite"), .hue = 210, .saturation = 6},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Navy ink"), .hue = 225, .saturation = 55},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Blue ink"), .hue = 210, .saturation = 70},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Violet ink"), .hue = 275, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Red pencil"), .hue = 2, .saturation = 65},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Green ink"), .hue = 160, .saturation = 45}}}},
    {.id = "savannaDusk",
     .name = QT_TRANSLATE_NOOP("ColorPalettes", "Savanna Dusk"),
     .description = QT_TRANSLATE_NOOP("ColorPalettes",
                                      "Gold, pinks and violets of the setting sun"),
     .greys = false,
     .lightness = {86, 74, 62, 50, 38, 26},
     .families =
         {{{.name = QT_TRANSLATE_NOOP("ColorPalettes", "Ash"), .hue = 260, .saturation = 8},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Golden hour"), .hue = 42, .saturation = 85},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Tangerine"), .hue = 25, .saturation = 85},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Coral"), .hue = 8, .saturation = 75},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Raspberry"), .hue = 345, .saturation = 60},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Evening pink"), .hue = 325, .saturation = 45},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Plum"), .hue = 300, .saturation = 30},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Dusk violet"), .hue = 275, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Indigo"), .hue = 245, .saturation = 40},
           {.name = QT_TRANSLATE_NOOP("ColorPalettes", "Night sky"), .hue = 225, .saturation = 45}}}},
}};

QString translated(const char* text)
{
    return QCoreApplication::translate(CONTEXT, text);
}

} // namespace

QList<ColorPalette> colorPalettes()
{
    QList<ColorPalette> palettes;
    for (const PaletteData& data : PALETTES) {
        ColorPalette palette{.id = QString::fromLatin1(data.id), .name = translated(data.name),
                             .description = translated(data.description), .colors = {}};
        for (int shade = 0; shade < PALETTE_SHADES; ++shade) {
            const auto row = static_cast<size_t>(shade);
            for (size_t column = 0; column < data.families.size(); ++column) {
                const Family& family = data.families.at(column);
                if (data.greys && column == 0) {
                    palette.colors.append({.color = colorFromHsl(0, 0, GREY_LIGHTNESS.at(row)),
                                           .name = translated(GREY_NAMES.at(row))});
                } else {
                    palette.colors.append(
                        {.color = colorFromHsl(family.hue, family.saturation,
                                               data.lightness.at(row)),
                         .name = translated(SHADE_NAMES.at(row)).arg(translated(family.name))});
                }
            }
        }
        palettes.append(palette);
    }
    return palettes;
}

QColor colorFromHsl(int hue, int saturation, int lightness)
{
    constexpr float DEGREES = 360.0F;
    constexpr float PERCENT = 100.0F;
    return QColor::fromRgb(QColor::fromHslF(static_cast<float>(hue) / DEGREES,
                                            static_cast<float>(saturation) / PERCENT,
                                            static_cast<float>(lightness) / PERCENT)
                               .rgb());
}

QString paletteColorName(const QList<ColorPalette>& palettes, const QColor& color)
{
    for (const ColorPalette& palette : palettes) {
        for (const NamedColor& named : palette.colors) {
            if (named.color.rgb() == color.rgb()) {
                return named.name;
            }
        }
    }
    return {};
}

QString closestPaletteColorName(const QList<ColorPalette>& palettes, const QColor& color)
{
    // The eye tells green apart best and blue least: a distance that weighs them so
    constexpr int RED_WEIGHT = 2;
    constexpr int GREEN_WEIGHT = 4;
    constexpr int BLUE_WEIGHT = 3;
    QString closest;
    long long shortest = std::numeric_limits<long long>::max();
    for (const ColorPalette& palette : palettes) {
        for (const NamedColor& named : palette.colors) {
            const long long red = named.color.red() - color.red();
            const long long green = named.color.green() - color.green();
            const long long blue = named.color.blue() - color.blue();
            const long long distance = (RED_WEIGHT * red * red) + (GREEN_WEIGHT * green * green) +
                                       (BLUE_WEIGHT * blue * blue);
            if (distance < shortest) {
                shortest = distance;
                closest = named.name;
            }
        }
    }
    return closest;
}

} // namespace kalahari::gui::dialogs
