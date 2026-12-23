// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file theme.cpp
/// @brief Implementation of Theme data structure

#include "kalahari/core/theme.h"

#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace kalahari::core {

namespace {

/// @brief Steps of the search for a readable color (each halves the distance)
constexpr int READABLE_STEPS = 12;

/// @brief The palette colors that are made from the theme's color when the theme file's
/// palette does not list them (Theme::followThemeColor())
constexpr std::array<const char*, 4> THEME_COLOR_PALETTE = {"highlight", "highlightedText",
                                                            "link", "linkVisited"};

/// @brief The contrast the links have with the base and the window at least (WCAG, normal
/// text)
constexpr double MIN_LINK_CONTRAST = 4.5;

/// @brief How far a visited link is from the link's color toward the text
constexpr double VISITED_LINK_SHARE = 0.35;

/// @brief The sRGB transfer function (IEC 61966-2-1): a channel up to the limit is linear,
/// with the slope; above it a power curve, offset and with the gamma
constexpr double SRGB_LINEAR_LIMIT = 0.04045;
constexpr double SRGB_LINEAR_SLOPE = 12.92;
constexpr double SRGB_OFFSET = 0.055;
constexpr double SRGB_GAMMA = 2.4;

/// @brief The share of each channel in the relative luminance (WCAG, the primaries of sRGB)
constexpr double RED_LUMINANCE = 0.2126;
constexpr double GREEN_LUMINANCE = 0.7152;
constexpr double BLUE_LUMINANCE = 0.0722;

/// @brief The light of the surroundings added to both luminances of a contrast ratio (WCAG)
constexpr double CONTRAST_FLARE = 0.05;

/// @brief The middle of the range 0-255 of a channel, of the lightness and of the opacity of a
/// color
constexpr int HALF_OF_CHANNEL = 128;

}  // namespace

// ============================================================================
// Colors readable on others
// ============================================================================

double relativeLuminance(const QColor& color) {
    const auto linear = [](double channel) {
        return channel <= SRGB_LINEAR_LIMIT
                   ? channel / SRGB_LINEAR_SLOPE
                   : std::pow((channel + SRGB_OFFSET) / (1.0 + SRGB_OFFSET), SRGB_GAMMA);
    };
    return (RED_LUMINANCE * linear(color.redF())) + (GREEN_LUMINANCE * linear(color.greenF())) +
           (BLUE_LUMINANCE * linear(color.blueF()));
}

double contrastRatio(const QColor& a, const QColor& b) {
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + CONTRAST_FLARE) / (std::min(la, lb) + CONTRAST_FLARE);
}

bool isDarkColor(const QColor& color) {
    return color.lightness() < HALF_OF_CHANNEL;
}

QColor mixedColor(const QColor& under, const QColor& over, double amount) {
    const auto channel = [amount](int a, int b) {
        return static_cast<int>(std::lround(a + ((b - a) * amount)));
    };
    return QColor(channel(under.red(), over.red()), channel(under.green(), over.green()),
                  channel(under.blue(), over.blue()));
}

QColor readableColor(const QColor& color, const QColor& background, double ratio) {
    if (contrastRatio(color, background) >= ratio) {
        return color;
    }

    // Toward the end of the scale far from the background, as little as will do
    const bool towardBlack =
        contrastRatio(Qt::black, background) >= contrastRatio(Qt::white, background);
    const QColor target = towardBlack ? QColor(Qt::black) : QColor(Qt::white);
    double low = 0.0;
    double high = 1.0;
    for (int i = 0; i < READABLE_STEPS; ++i) {
        const double middle = (low + high) / 2.0;
        if (contrastRatio(mixedColor(color, target, middle), background) >= ratio) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return mixedColor(color, target, high);
}

// ============================================================================
// Helper Functions
// ============================================================================

/// @brief Parse QColor from hex string
static QColor parseColor(const std::string& hexColor) {
    QColor color(QString::fromStdString(hexColor));
    if (!color.isValid()) {
        throw std::runtime_error("Invalid color format: " + hexColor);
    }
    return color;
}

/// @brief Convert QColor to hex string
static std::string colorToHex(const QColor& color) {
    return color.name(QColor::HexRgb).toStdString();
}

/// @brief Check if background color is dark
static bool isDarkBackground(const QColor& bg) {
    // Using relative luminance formula
    const int luminance = ((bg.red() * 299) + (bg.green() * 587) + (bg.blue() * 114)) / 1000;
    return luminance < HALF_OF_CHANNEL;
}

namespace {

/// @brief The main colors of a theme, "colors"
Theme::Colors readColors(const nlohmann::json& colors) {
    Theme::Colors read;
    read.primary = parseColor(colors.value("primary", "#000000"));
    read.secondary = parseColor(colors.value("secondary", "#666666"));
    read.accent = parseColor(colors.value("accent", "#0078D4"));
    read.background = parseColor(colors.value("background", "#FFFFFF"));
    read.text = parseColor(colors.value("text", "#000000"));
    read.infoHeader = parseColor(colors.value("infoHeader", "#4A7A9E"));
    read.styleTag = parseColor(colors.value("styleTag", "#2F6FB3"));
    read.infoBarBorder = parseColor(colors.value("infoBarBorder", "#785E1E"));
    read.infoBarBackground = parseColor(colors.value("infoBarBackground", "#3E321E"));
    return read;
}

/// @brief The colors of the Qt palette of a theme, "palette"; the roles added later have
///        defaults for a dark or a light window (OpenSpec #00028)
Theme::Palette readPalette(const nlohmann::json& pal) {
    Theme::Palette read;
    read.window = parseColor(pal.value("window", "#ffffff"));
    read.windowText = parseColor(pal.value("windowText", "#000000"));
    read.base = parseColor(pal.value("base", "#ffffff"));
    read.alternateBase = parseColor(pal.value("alternateBase", "#f5f5f5"));
    read.text = parseColor(pal.value("text", "#000000"));
    read.button = parseColor(pal.value("button", "#e0e0e0"));
    read.buttonText = parseColor(pal.value("buttonText", "#000000"));
    read.highlight = parseColor(pal.value("highlight", "#0078d4"));
    read.highlightedText = parseColor(pal.value("highlightedText", "#ffffff"));
    read.light = parseColor(pal.value("light", "#ffffff"));
    read.midlight = parseColor(pal.value("midlight", "#e0e0e0"));
    read.mid = parseColor(pal.value("mid", "#a0a0a0"));
    read.dark = parseColor(pal.value("dark", "#606060"));
    read.shadow = parseColor(pal.value("shadow", "#000000"));
    read.link = parseColor(pal.value("link", "#0078d4"));
    read.linkVisited = parseColor(pal.value("linkVisited", "#551a8b"));

    const bool isDark = isDarkBackground(read.window);
    read.toolTipBase = parseColor(pal.value("toolTipBase", isDark ? "#3c3c3c" : "#ffffdc"));
    read.toolTipText = parseColor(pal.value("toolTipText", isDark ? "#e0e0e0" : "#000000"));
    read.placeholderText =
        parseColor(pal.value("placeholderText", isDark ? "#b9b9b9" : "#686868"));
    read.brightText = parseColor(pal.value("brightText", "#ffffff"));
    return read;
}

/// @brief The roles of THEME_COLOR_PALETTE (the selection and the links) that palette @p pal
///        does not list: they are in the theme's color
std::set<std::string> unlistedThemeColorRoles(const nlohmann::json& pal) {
    std::set<std::string> roles;
    for (const char* key : THEME_COLOR_PALETTE) {
        if (!pal.contains(key)) {
            roles.insert(key);
        }
    }
    return roles;
}

// The shades of the background in the palette made from it, as Qt's lighter() and darker()
// take them: 105 is 5% lighter or darker
constexpr int SHADE_FAINT = 105;     ///< Alternate rows, and the midlight of a light theme
constexpr int SHADE_SMALL = 110;     ///< Buttons of a light theme, alternate rows of a dark one
constexpr int SHADE_MEDIUM = 120;    ///< The most used one: fields, tips, visited links
constexpr int SHADE_CLEAR = 130;     ///< The mid color
constexpr int SHADE_STRONG = 140;    ///< Buttons of a dark theme
constexpr int SHADE_STRONGER = 150;  ///< The midlight of a dark theme
constexpr int SHADE_DEEP = 160;      ///< The dark color of a light theme
constexpr int SHADE_DEEPEST = 180;   ///< The light color of a dark theme

/// @brief The Qt palette of a theme without one, made from its main colors @p colors
///        (backward compatibility)
Theme::Palette paletteOf(const Theme::Colors& colors) {
    const bool isDark = isDarkBackground(colors.background);
    const QColor& background = colors.background;
    Theme::Palette made;
    made.window = background;
    made.windowText = colors.text;
    made.base = isDark ? background.lighter(SHADE_MEDIUM) : background;
    made.alternateBase =
        isDark ? background.lighter(SHADE_SMALL) : background.darker(SHADE_FAINT);
    made.text = colors.text;
    made.button = isDark ? background.lighter(SHADE_STRONG) : background.darker(SHADE_SMALL);
    made.buttonText = colors.text;
    made.highlight = colors.accent;
    made.highlightedText = isDark ? QColor("#000000") : QColor("#ffffff");
    made.light = isDark ? background.lighter(SHADE_DEEPEST) : background.lighter(SHADE_MEDIUM);
    made.midlight =
        isDark ? background.lighter(SHADE_STRONGER) : background.darker(SHADE_FAINT);
    made.mid = isDark ? background.lighter(SHADE_CLEAR) : background.darker(SHADE_CLEAR);
    made.dark = isDark ? background.darker(SHADE_MEDIUM) : background.darker(SHADE_DEEP);
    made.shadow = QColor("#000000");
    made.link = colors.accent;
    made.linkVisited = colors.accent.darker(SHADE_MEDIUM);

    // Additional QPalette roles (OpenSpec #00028)
    made.toolTipBase = isDark ? background.lighter(SHADE_MEDIUM) : QColor("#ffffdc");
    made.toolTipText = colors.text;
    made.placeholderText = isDark ? QColor("#b9b9b9") : QColor("#686868");
    made.brightText = QColor("#ffffff");
    return made;
}

/// @brief The colors of the log of a theme that has none: for a dark or a light background
Theme::LogColors defaultLogColors(bool isDark) {
    Theme::LogColors log;
    if (isDark) {
        log.trace = QColor("#FF66FF");    // Magenta
        log.debug = QColor("#FF66FF");    // Magenta
        log.info = QColor("#FFFFFF");     // Default text
        log.warning = QColor("#FFA500");  // Orange
        log.error = QColor("#FF4444");    // Red
        log.critical = QColor("#FF4444"); // Red (same as error)
        log.background = QColor("#252525");
    } else {
        log.trace = QColor("#CC00CC");
        log.debug = QColor("#CC00CC");
        log.info = QColor("#000000");
        log.warning = QColor("#FF8C00");
        log.error = QColor("#CC0000");
        log.critical = QColor("#CC0000");
        log.background = QColor("#f5f5f5");
    }
    return log;
}

/// @brief The colors of the log of a theme, "log"; one that it does not list is in @p defaults
Theme::LogColors readLogColors(const nlohmann::json& log, const Theme::LogColors& defaults) {
    Theme::LogColors read;
    read.trace = parseColor(log.value("trace", colorToHex(defaults.trace)));
    read.debug = parseColor(log.value("debug", colorToHex(defaults.debug)));
    read.info = parseColor(log.value("info", colorToHex(defaults.info)));
    read.warning = parseColor(log.value("warning", colorToHex(defaults.warning)));
    read.error = parseColor(log.value("error", colorToHex(defaults.error)));
    read.critical = parseColor(log.value("critical", colorToHex(defaults.critical)));
    read.background = parseColor(log.value("background", colorToHex(defaults.background)));
    return read;
}

/// @brief The editor colors of theme file @p json, "editor" (an open-ended list): the ones
///        that are texts
std::map<std::string, QColor> editorColors(const nlohmann::json& json) {
    std::map<std::string, QColor> colors;
    if (!json.contains("editor") || !json["editor"].is_object()) {
        return colors;
    }
    for (const auto& entry : json["editor"].items()) {
        if (entry.value().is_string()) {
            colors[entry.key()] = parseColor(entry.value().get<std::string>());
        }
    }
    return colors;
}

}  // namespace

// ============================================================================
// Theme::Palette Implementation
// ============================================================================

QPalette Theme::Palette::toQPalette() const {
    QPalette pal;

    // Set colors for all three color groups (Active, Inactive, Disabled)
    auto setColorForAllGroups = [&pal](QPalette::ColorRole role, const QColor& color) {
        pal.setColor(QPalette::Active, role, color);
        pal.setColor(QPalette::Inactive, role, color);
        // Disabled state: half transparent over the background
        QColor disabledColor = color;
        disabledColor.setAlpha(HALF_OF_CHANNEL);
        pal.setColor(QPalette::Disabled, role, disabledColor);
    };

    // A disabled background is opaque, halfway between its color and the window. Half
    // transparent, it would show what is under it, and a list paints its background over
    // nothing: a disabled list came out dark grey.
    auto setBackgroundForAllGroups = [&pal, this](QPalette::ColorRole role,
                                                  const QColor& color) {
        pal.setColor(QPalette::Active, role, color);
        pal.setColor(QPalette::Inactive, role, color);
        pal.setColor(QPalette::Disabled, role,
                     QColor((color.red() + window.red()) / 2,
                            (color.green() + window.green()) / 2,
                            (color.blue() + window.blue()) / 2));
    };

    setBackgroundForAllGroups(QPalette::Window, window);
    setColorForAllGroups(QPalette::WindowText, windowText);
    setBackgroundForAllGroups(QPalette::Base, base);
    setBackgroundForAllGroups(QPalette::AlternateBase, alternateBase);
    setColorForAllGroups(QPalette::Text, text);
    setBackgroundForAllGroups(QPalette::Button, button);
    setColorForAllGroups(QPalette::ButtonText, buttonText);
    setBackgroundForAllGroups(QPalette::Highlight, highlight);
    setColorForAllGroups(QPalette::HighlightedText, highlightedText);
    setColorForAllGroups(QPalette::Light, light);
    setColorForAllGroups(QPalette::Midlight, midlight);
    setColorForAllGroups(QPalette::Mid, mid);
    setColorForAllGroups(QPalette::Dark, dark);
    setColorForAllGroups(QPalette::Shadow, shadow);
    setColorForAllGroups(QPalette::Link, link);
    setColorForAllGroups(QPalette::LinkVisited, linkVisited);

    // Additional QPalette roles (OpenSpec #00028)
    setBackgroundForAllGroups(QPalette::ToolTipBase, toolTipBase);
    setColorForAllGroups(QPalette::ToolTipText, toolTipText);
    setColorForAllGroups(QPalette::PlaceholderText, placeholderText);
    setColorForAllGroups(QPalette::BrightText, brightText);

    return pal;
}

// ============================================================================
// Theme::fromJson
// ============================================================================

Theme Theme::fromJson(const nlohmann::json& json) {
    Theme theme;

    // Parse metadata
    theme.name = json.value("name", "Unnamed");
    theme.version = json.value("version", "1.0");
    theme.author = json.value("author", "Unknown");
    theme.description = json.value("description", "");

    if (!json.contains("colors") || !json["colors"].is_object()) {
        throw std::runtime_error("Theme JSON missing 'colors' object");
    }
    theme.colors = readColors(json["colors"]);

    // Parse Qt Palette colors (optional - auto-generate from main colors if missing)
    if (json.contains("palette") && json["palette"].is_object()) {
        theme.palette = readPalette(json["palette"]);
        // The selection and the links the file does not list are in the theme's color
        theme.themeColorPalette = unlistedThemeColorRoles(json["palette"]);
    } else {
        theme.palette = paletteOf(theme.colors);
        // A theme without a palette lists none of the selection and the links: they are in
        // the theme's color too
        theme.themeColorPalette.insert(THEME_COLOR_PALETTE.cbegin(), THEME_COLOR_PALETTE.cend());
    }
    theme.followThemeColor();

    // Parse log colors (optional, use defaults if missing)
    const LogColors defaults = defaultLogColors(isDarkBackground(theme.colors.background));
    theme.log = json.contains("log") && json["log"].is_object()
                    ? readLogColors(json["log"], defaults)
                    : defaults;

    theme.editor = editorColors(json);
    return theme;
}

// ============================================================================
// Theme::followThemeColor
// ============================================================================

void Theme::followThemeColor(const std::set<std::string>& kept) {
    const QColor& themeColor = colors.primary;
    if (!themeColor.isValid()) {
        return;
    }
    const auto follows = [this, &kept](const char* key) {
        return themeColorPalette.count(key) != 0 && kept.count(key) == 0;
    };
    if (follows("highlight")) {
        palette.highlight = themeColor;
    }
    if (follows("highlightedText")) {
        const bool black = contrastRatio(Qt::black, palette.highlight) >=
                           contrastRatio(Qt::white, palette.highlight);
        palette.highlightedText = black ? QColor(Qt::black) : QColor(Qt::white);
    }
    // A link lies on a field, or in a label on the window
    const auto readableLink = [this](const QColor& color) {
        return readableColor(readableColor(color, palette.base, MIN_LINK_CONTRAST),
                             palette.window, MIN_LINK_CONTRAST);
    };
    if (follows("link")) {
        palette.link = readableLink(themeColor);
    }
    if (follows("linkVisited")) {
        palette.linkVisited =
            readableLink(mixedColor(palette.link, palette.text, VISITED_LINK_SHARE));
    }
}

// ============================================================================
// Theme::toJson
// ============================================================================

nlohmann::json Theme::toJson() const {
    nlohmann::json json;

    // Metadata
    json["name"] = name;
    json["version"] = version;
    json["author"] = author;
    json["description"] = description;

    // Main colors
    json["colors"] = {
        {"primary", colorToHex(colors.primary)},
        {"secondary", colorToHex(colors.secondary)},
        {"accent", colorToHex(colors.accent)},
        {"background", colorToHex(colors.background)},
        {"text", colorToHex(colors.text)},
        {"infoHeader", colorToHex(colors.infoHeader)},
        {"styleTag", colorToHex(colors.styleTag)},
        {"infoBarBorder", colorToHex(colors.infoBarBorder)},
        {"infoBarBackground", colorToHex(colors.infoBarBackground)}
    };

    // Qt Palette colors
    json["palette"] = {
        {"window", colorToHex(palette.window)},
        {"windowText", colorToHex(palette.windowText)},
        {"base", colorToHex(palette.base)},
        {"alternateBase", colorToHex(palette.alternateBase)},
        {"text", colorToHex(palette.text)},
        {"button", colorToHex(palette.button)},
        {"buttonText", colorToHex(palette.buttonText)},
        {"highlight", colorToHex(palette.highlight)},
        {"highlightedText", colorToHex(palette.highlightedText)},
        {"light", colorToHex(palette.light)},
        {"midlight", colorToHex(palette.midlight)},
        {"mid", colorToHex(palette.mid)},
        {"dark", colorToHex(palette.dark)},
        {"shadow", colorToHex(palette.shadow)},
        {"link", colorToHex(palette.link)},
        {"linkVisited", colorToHex(palette.linkVisited)},
        // Additional QPalette roles (OpenSpec #00028)
        {"toolTipBase", colorToHex(palette.toolTipBase)},
        {"toolTipText", colorToHex(palette.toolTipText)},
        {"placeholderText", colorToHex(palette.placeholderText)},
        {"brightText", colorToHex(palette.brightText)}
    };
    // What follows the theme's color stays so: it is made again when the theme is read
    for (const std::string& key : themeColorPalette) {
        json["palette"].erase(key);
    }

    // Log colors
    json["log"] = {
        {"trace", colorToHex(log.trace)},
        {"debug", colorToHex(log.debug)},
        {"info", colorToHex(log.info)},
        {"warning", colorToHex(log.warning)},
        {"error", colorToHex(log.error)},
        {"critical", colorToHex(log.critical)},
        {"background", colorToHex(log.background)}
    };

    if (!editor.empty()) {
        json["editor"] = nlohmann::json::object();
        for (const auto& [key, color] : editor) {
            json["editor"][key] = colorToHex(color);
        }
    }

    return json;
}

} // namespace kalahari::core
