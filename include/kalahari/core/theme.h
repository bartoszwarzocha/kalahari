// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file theme.h
/// @brief Theme data structure for Kalahari appearance system

#ifndef KALAHARI_CORE_THEME_H
#define KALAHARI_CORE_THEME_H

#include <nlohmann/json.hpp>

#include <QColor>
#include <QPalette>

#include <map>
#include <set>
#include <string>

namespace kalahari::core {

/// @brief The relative luminance of a color (WCAG), from 0 (black) to 1 (white)
double relativeLuminance(const QColor& color);

/// @brief The contrast ratio of two colors (WCAG), from 1 (none) to 21 (black on white)
double contrastRatio(const QColor& a, const QColor& b);

/// @brief A color between two others
/// @param amount How much of @p over there is (0 to 1)
QColor mixedColor(const QColor& under, const QColor& over, double amount);

/// @brief Whether @p color is dark: its lightness (QColor::lightness(), 0 to 255) is below the
/// middle
bool isDarkColor(const QColor& color);

/// @brief The color nearest to @p color with at least @p ratio contrast with @p background
///
/// @p color itself when it has it; else it is moved toward black on a light background and
/// toward white on a dark one.
QColor readableColor(const QColor& color, const QColor& background, double ratio);

/// @brief The colours of the icons until a theme gives its own, and in the theme the program
///        falls back to when it cannot read one: those of the Light theme
///        (resources/themes/Light.json, "primary" and "secondary")
inline constexpr QColor FALLBACK_ICON_PRIMARY(0x8f, 0x8f, 0x8f);
inline constexpr QColor FALLBACK_ICON_SECONDARY(0xeb, 0xeb, 0xeb);

/// @brief Theme configuration data structure
///
/// Contains all color definitions for Kalahari's appearance system.
/// The `palette` section maps directly to QPalette color roles for
/// native Qt widget styling via QApplication::setPalette().
struct Theme {
    /// @brief Theme metadata
    std::string name;        ///< Theme name (e.g., "Light", "Dark")
    std::string version;     ///< Theme version (e.g., "1.0")
    std::string author;      ///< Theme author
    std::string description; ///< Theme description

    /// @brief Main application colors (for icons, custom drawing)
    struct Colors {
        QColor primary;     ///< Primary color (main UI elements, icons)
        QColor secondary;   ///< Secondary color (accents, borders)
        QColor accent;      ///< Accent color (buttons, links)
        QColor background;  ///< Background color (windows, panels)
        QColor text;        ///< Text color (labels, content)
        QColor infoHeader; ///< Color for information panel headers
        QColor infoBarBackground; ///< Info bar (standalone file banner) background color
        QColor infoBarBorder; ///< Info bar (standalone file banner) border color
        QColor styleTag; ///< Background of the tag of a writer's own style in the style lists
    } colors;

    /// @brief Qt Palette colors (for native widget styling)
    ///
    /// These colors are applied via QApplication::setPalette()
    /// and Qt Fusion style uses them for all native widgets.
    struct Palette {
        QColor window;          ///< General background color
        QColor windowText;      ///< General foreground color
        QColor base;            ///< Background for text entry widgets
        QColor alternateBase;   ///< Alternate background for views
        QColor text;            ///< Foreground for text entry widgets
        QColor button;          ///< Button background color
        QColor buttonText;      ///< Button foreground color
        QColor highlight;       ///< Selection/focus highlight color
        QColor highlightedText; ///< Text color when highlighted
        QColor light;           ///< Lighter than button color
        QColor midlight;        ///< Between button and light
        QColor mid;             ///< Between button and dark
        QColor dark;            ///< Darker than button color
        QColor shadow;          ///< Very dark, for shadows
        QColor link;            ///< Hyperlink color
        QColor linkVisited;     ///< Visited hyperlink color

        // Additional QPalette roles (OpenSpec #00028)
        QColor toolTipBase;     ///< Tooltip background color
        QColor toolTipText;     ///< Tooltip text color
        QColor placeholderText; ///< Input placeholder text color
        QColor brightText;      ///< High contrast text (on dark backgrounds)

        /// @brief Convert to QPalette object
        /// @return QPalette with all color roles set
        [[nodiscard]] QPalette toQPalette() const;
    } palette;

    /// @brief Log panel specific colors
    struct LogColors {
        QColor trace;      ///< TRACE message color (diagnostic mode only)
        QColor debug;      ///< DEBUG message color (diagnostic mode only)
        QColor info;       ///< INFO message color
        QColor warning;    ///< WARNING message color (orange)
        QColor error;      ///< ERROR message color (red)
        QColor critical;   ///< CRITICAL message color (red, same as error)
        QColor background; ///< Log panel background color
    } log;

    /// @brief Editor colors by name, from the theme file's "editor" section
    ///
    /// Open-ended: a new editor color needs only an entry in each theme file.
    /// The user's values are kept for each theme, themes.<name>.editor.<key>
    /// (ThemeManager::editorColorSetting()).
    std::map<std::string, QColor> editor;

    /// @brief The palette colors made from the theme's color (colors.primary, the color of the
    /// icons), as the theme file's palette does not list them: of "highlight",
    /// "highlightedText", "link" and "linkVisited" (followThemeColor())
    std::set<std::string> themeColorPalette;

    /// @brief Make the palette colors of themeColorPalette from the theme's color
    ///
    /// The selection in the theme's color, its text black or white, whichever reads better on
    /// it; the links in the theme's color and the visited ones a little toward the text, both
    /// readable on the base (palette.base).
    /// @param kept Colors of themeColorPalette left as they are: the user's own
    void followThemeColor(const std::set<std::string>& kept = {});

    /// @brief Load Theme from JSON object
    /// @param json JSON object from theme file
    /// @return Parsed Theme struct
    /// @throws std::runtime_error if JSON is malformed
    static Theme fromJson(const nlohmann::json& json);

    /// @brief Convert Theme to JSON object
    /// @return JSON representation of theme
    [[nodiscard]] nlohmann::json toJson() const;
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_THEME_H
