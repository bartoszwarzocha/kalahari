// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file theme_manager.cpp
/// @brief Implementation of ThemeManager

#include "kalahari/core/theme_manager.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/resource_paths.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QToolTip>

#include <exception>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace kalahari::core;

namespace {

/// @brief The settings of the user's editor colors of a theme: THEMES_PREFIX, the theme's
///        name, EDITOR_PART and the color's name (editorColorSetting())
constexpr const char* THEMES_PREFIX = "themes.";
constexpr const char* EDITOR_PART = ".editor.";

/// @brief The colors of the papers the settings kept outside the themes, and their names in the
///        themes' "editor" sections (ThemeManager::moveFormerPaperColors())
constexpr std::pair<const char*, const char*> FORMER_PAPER_COLORS[] = {
    {"editor.colors.backgroundLight", "paperLight"},
    {"editor.colors.textLight", "textLight"},
    {"editor.colors.inactiveLight", "focusDimmedLight"},
    {"editor.colors.formattingMarksLight", "formattingMarksLight"},
    {"editor.colors.backgroundDark", "paperDark"},
    {"editor.colors.textDark", "textDark"},
    {"editor.colors.inactiveDark", "focusDimmedDark"},
    {"editor.colors.formattingMarksDark", "formattingMarksDark"},
};

/// @brief Whether a setting changes how the editor colors are shown: a user's editor color of a
///        theme or "Optimize colors in themes"
bool isEditorColorSetting(const std::string& key) {
    return key == ThemeManager::OPTIMIZE_COLORS_SETTING ||
           (key.rfind(THEMES_PREFIX, 0) == 0 && key.find(EDITOR_PART) != std::string::npos);
}

/// @brief The palette colors of @p theme that follow its color and that the user stored a
///        color of their own for
std::set<std::string> storedThemeColorPalette(const Theme& theme) {
    const auto& settings = SettingsManager::getInstance();
    std::set<std::string> stored;
    for (const std::string& key : theme.themeColorPalette) {
        if (settings.hasKey(THEMES_PREFIX + theme.name + ".palette." + key)) {
            stored.insert(key);
        }
    }
    return stored;
}

}  // namespace

// ============================================================================
// Singleton Instance
// ============================================================================

ThemeManager& ThemeManager::getInstance() {
    static ThemeManager instance;
    return instance;
}

// ============================================================================
// Constructor
// ============================================================================

ThemeManager::ThemeManager() {
    Logger::getInstance().info("ThemeManager: Initializing...");

    // Create fallback theme first (used if loading fails)
    m_currentTheme.name = "Fallback";
    m_currentTheme.version = "1.0";
    m_currentTheme.colors.primary = QColor("#8f8f8f");
    m_currentTheme.colors.secondary = QColor("#ebebeb");
    m_currentTheme.colors.accent = QColor("#0078D4");
    m_currentTheme.colors.background = QColor("#FFFFFF");
    m_currentTheme.colors.text = QColor("#000000");
    m_currentTheme.colors.infoHeader = QColor("#2B4763");
    m_currentTheme.colors.styleTag = QColor("#1F6FC5");
    m_currentTheme.colors.infoBarBorder = QColor("#FFD54F");
    m_currentTheme.colors.infoBarBackground = QColor("#FFF8E1");
    m_currentTheme.log.info = QColor("#000000");
    m_currentTheme.log.debug = QColor("#666666");
    m_currentTheme.log.background = QColor("#F5F5F5");
    m_baseTheme = m_currentTheme;

    // Load saved theme from settings (default: "Light")
    auto& settings = SettingsManager::getInstance();
    QString savedThemeName = QString::fromStdString(settings.getTheme());

    try {
        m_currentTheme = loadTheme(savedThemeName);
        m_baseTheme = m_currentTheme;
        Logger::getInstance().info("ThemeManager: Theme '{}' loaded from settings",
                                   savedThemeName.toStdString());
    } catch (const std::exception& e) {
        Logger::getInstance().error("ThemeManager: Failed to load theme '{}': {}",
                                    savedThemeName.toStdString(), e.what());
        Logger::getInstance().warn("ThemeManager: Using fallback theme");
    }

    // Load user's custom per-theme colors, so icons and widgets have them at startup
    moveFormerPaperColors();
    m_baseTheme = m_currentTheme;
    applyStoredColors();
    m_optimizesEditorColors = optimizesEditorColors();

    // Apply palette to QApplication at startup for full theme support
    // Requires Fusion style (set in main.cpp before ThemeManager init)
    applyPalette();

    Logger::getInstance().info("ThemeManager: Initial palette applied (Fusion style)");

    // A changed editor color (or "Optimize colors in themes") reaches the editors and the
    // panels, wherever it was changed: once for all the colors written together (Apply in the
    // Settings dialog writes several)
    m_settingsListener = settings.subscribe([this](const std::string& key) {
        if (!isEditorColorSetting(key)) {
            return;
        }
        {
            const std::lock_guard<std::mutex> lock(m_changedSettingsMutex);
            m_changedEditorSettings.insert(key);
        }
        if (m_editorColorsPending.exchange(true)) {
            return;
        }
        if (QCoreApplication::instance() == nullptr) {
            reloadEditorColors();  // No event loop to run it later
            return;
        }
        QMetaObject::invokeMethod(this, "reloadEditorColors", Qt::QueuedConnection);
    });
}

ThemeManager::~ThemeManager() {
    SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

// ============================================================================
// Theme Loading
// ============================================================================

std::optional<nlohmann::json> ThemeManager::loadThemeFile(const QString& themeName) {
    // Use ResourcePaths for cross-platform resource resolution (OpenSpec #00029)
    QString themePath = ResourcePaths::getInstance().getThemePath(themeName);

    if (themePath.isEmpty()) {
        Logger::getInstance().error("ThemeManager: Resources not found, cannot load theme '{}'",
            themeName.toStdString());
        return std::nullopt;
    }

    QFile file(themePath);
    if (!file.exists()) {
        Logger::getInstance().error("ThemeManager: Theme file not found: {}", themePath.toStdString());
        return std::nullopt;
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        Logger::getInstance().error("ThemeManager: Cannot open theme file: {}", themePath.toStdString());
        return std::nullopt;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    try {
        nlohmann::json json = nlohmann::json::parse(jsonData.toStdString());
        Logger::getInstance().debug("ThemeManager: Theme file '{}' parsed successfully", themeName.toStdString());
        return json;
    } catch (const nlohmann::json::parse_error& e) {
        Logger::getInstance().error("ThemeManager: JSON parse error in '{}': {}",
                                    themeName.toStdString(), e.what());
        return std::nullopt;
    }
}

Theme ThemeManager::loadTheme(const QString& themeName) {
    Logger::getInstance().info("ThemeManager: Loading theme '{}'", themeName.toStdString());

    auto jsonOpt = loadThemeFile(themeName);
    if (!jsonOpt.has_value()) {
        throw std::runtime_error("Failed to load theme file: " + themeName.toStdString());
    }

    Theme theme = Theme::fromJson(jsonOpt.value());
    Logger::getInstance().info("ThemeManager: Theme '{}' loaded successfully", theme.name);

    return theme;
}

// ============================================================================
// Theme Management
// ============================================================================

const Theme& ThemeManager::getCurrentTheme() const {
    return m_currentTheme;
}

QColor ThemeManager::editorColor(const std::string& key, const QColor& fallback) const {
    auto it = m_currentTheme.editor.find(key);
    return it != m_currentTheme.editor.end() ? it->second : fallback;
}

QColor ThemeManager::defaultEditorColor(const std::string& key, const QColor& fallback) const {
    auto it = m_baseTheme.editor.find(key);
    return it != m_baseTheme.editor.end() ? it->second : fallback;
}

std::string ThemeManager::editorColorSetting(const std::string& themeName,
                                             const std::string& key) {
    return THEMES_PREFIX + themeName + EDITOR_PART + key;
}

bool ThemeManager::optimizesEditorColors() const {
    return SettingsManager::getInstance().get<bool>(OPTIMIZE_COLORS_SETTING, true);
}

void ThemeManager::moveFormerPaperColors() {
    auto& settings = SettingsManager::getInstance();
    std::vector<std::pair<std::string, QColor>> chosen;
    for (const auto& [former, key] : FORMER_PAPER_COLORS) {
        if (!settings.hasKey(former)) {
            continue;
        }
        const QColor color(QString::fromStdString(settings.get<std::string>(former, std::string())));
        settings.removeKey(former);
        if (color.isValid()) {
            chosen.emplace_back(key, color);
        }
    }
    if (chosen.empty()) {
        return;
    }

    // A color as the theme's file gives it is not kept: the theme decides it, as in Settings
    int moved = 0;
    for (const QString& themeName : getAvailableThemes()) {
        Theme theme;
        try {
            theme = loadTheme(themeName);
        } catch (const std::exception& e) {
            Logger::getInstance().error("ThemeManager: The colors of the papers not moved into "
                                        "theme '{}': {}",
                                        themeName.toStdString(), e.what());
            continue;
        }
        for (const auto& [key, color] : chosen) {
            const std::string setting = editorColorSetting(theme.name, key);
            const auto own = theme.editor.find(key);
            if (settings.hasKey(setting) || (own != theme.editor.end() && own->second == color)) {
                continue;
            }
            settings.set<std::string>(setting, color.name().toStdString());
            ++moved;
        }
    }
    Logger::getInstance().info("ThemeManager: {} colors of the papers moved into the themes",
                               moved);
}

QStringList ThemeManager::getAvailableThemes() const {
    QStringList themes;

    // Use ResourcePaths for cross-platform resource resolution (OpenSpec #00029)
    QString themesPath = ResourcePaths::getInstance().getThemesDir();
    if (themesPath.isEmpty()) {
        Logger::getInstance().warn("ThemeManager: Resources not found, cannot list themes");
        return themes;
    }

    QDir themesDir(themesPath);
    if (!themesDir.exists()) {
        Logger::getInstance().warn("ThemeManager: Themes directory not found: {}", themesPath.toStdString());
        return themes;
    }

    QStringList filters;
    filters << "*.json";
    themesDir.setNameFilters(filters);

    QFileInfoList files = themesDir.entryInfoList(QDir::Files);
    for (const QFileInfo& fileInfo : files) {
        QString themeName = fileInfo.baseName();  // Name without extension
        themes.append(themeName);
    }

    Logger::getInstance().debug("ThemeManager: Found {} available themes", themes.size());
    return themes;
}

bool ThemeManager::switchTheme(const QString& themeName) {
    if (!reloadTheme(themeName)) {
        return false;
    }
    SettingsManager::getInstance().save();
    return true;
}

void ThemeManager::applyStoredColors(Theme& theme, std::map<std::string, QColor>* overrides) {
    // A stored color replaces the theme's own value; colors that are not stored keep
    // the theme file values (the user may have changed only some of them)
    auto& settings = SettingsManager::getInstance();
    const std::string themeName = theme.name;

    auto apply = [overrides](const std::string& overrideKey, QColor& target,
                             const std::string& saved) {
        QColor color(QString::fromStdString(saved));
        if (color.isValid() && color != target) {
            target = color;
            if (overrides != nullptr) {
                (*overrides)[overrideKey] = color;
            }
        }
    };
    auto current = [](const QColor& color) { return color.name().toStdString(); };

    apply("primary", theme.colors.primary,
          settings.getIconColorPrimaryForTheme(themeName, current(theme.colors.primary)));
    apply("secondary", theme.colors.secondary,
          settings.getIconColorSecondaryForTheme(themeName, current(theme.colors.secondary)));

    // Info panel colors, stored as themes.<name>.colors.<key>; the Dashboard and info icon
    // colors stored before the Dashboard icons took the icon colors are not read
    const std::pair<const char*, QColor Theme::Colors::*> panelColors[] = {
        {"infoHeader", &Theme::Colors::infoHeader},
        {"styleTag", &Theme::Colors::styleTag},
    };
    for (const auto& [key, field] : panelColors) {
        QColor& target = theme.colors.*field;
        apply(std::string("colors.") + key, target,
              settings.get<std::string>("themes." + themeName + ".colors." + key, current(target)));
    }

    const std::pair<const char*, QColor Theme::Palette::*> paletteColors[] = {
        {"window", &Theme::Palette::window}, {"windowText", &Theme::Palette::windowText},
        {"base", &Theme::Palette::base}, {"alternateBase", &Theme::Palette::alternateBase},
        {"text", &Theme::Palette::text}, {"button", &Theme::Palette::button},
        {"buttonText", &Theme::Palette::buttonText}, {"highlight", &Theme::Palette::highlight},
        {"highlightedText", &Theme::Palette::highlightedText}, {"light", &Theme::Palette::light},
        {"midlight", &Theme::Palette::midlight}, {"mid", &Theme::Palette::mid},
        {"dark", &Theme::Palette::dark}, {"shadow", &Theme::Palette::shadow},
        {"link", &Theme::Palette::link}, {"linkVisited", &Theme::Palette::linkVisited},
    };
    for (const auto& [key, field] : paletteColors) {
        QColor& target = theme.palette.*field;
        apply(std::string("palette.") + key, target,
              settings.getPaletteColorForTheme(themeName, key, current(target)));
    }

    // The selection and the links the theme file does not list: in the user's color of the
    // icons, unless the user chose colors of their own for them
    theme.followThemeColor(storedThemeColorPalette(theme));

    // Tooltip, placeholder and bright text are stored by the Settings dialog under "ui"
    const std::pair<const char*, QColor Theme::Palette::*> uiColors[] = {
        {"toolTipBase", &Theme::Palette::toolTipBase}, {"toolTipText", &Theme::Palette::toolTipText},
        {"placeholderText", &Theme::Palette::placeholderText}, {"brightText", &Theme::Palette::brightText},
    };
    for (const auto& [key, field] : uiColors) {
        QColor& target = theme.palette.*field;
        apply(std::string("palette.") + key, target,
              settings.getUiColorForTheme(themeName, key, current(target)));
    }

    const std::pair<const char*, QColor Theme::LogColors::*> logColors[] = {
        {"trace", &Theme::LogColors::trace}, {"debug", &Theme::LogColors::debug},
        {"info", &Theme::LogColors::info}, {"warning", &Theme::LogColors::warning},
        {"error", &Theme::LogColors::error}, {"critical", &Theme::LogColors::critical},
        {"background", &Theme::LogColors::background},
    };
    for (const auto& [key, field] : logColors) {
        QColor& target = theme.log.*field;
        apply(std::string("log.") + key, target,
              settings.getLogColorForTheme(themeName, key, current(target)));
    }

    // Editor colors: whatever the theme file lists
    for (auto& [key, target] : theme.editor) {
        apply("editor." + key, target,
              settings.get<std::string>(editorColorSetting(themeName, key), current(target)));
    }
}

void ThemeManager::applyStoredColors() {
    applyStoredColors(m_currentTheme, &m_overrides);
    if (!m_overrides.empty()) {
        Logger::getInstance().info("ThemeManager: Applied {} stored colors for theme '{}'",
                                   m_overrides.size(), m_currentTheme.name);
    }
}

Theme ThemeManager::storedTheme(const QString& themeName) {
    Theme theme = loadTheme(themeName);
    applyStoredColors(theme, nullptr);
    return theme;
}

void ThemeManager::followThemeColor() {
    std::set<std::string> own = storedThemeColorPalette(m_currentTheme);
    for (const std::string& key : m_currentTheme.themeColorPalette) {
        if (m_overrides.count("palette." + key) != 0) {
            own.insert(key);
        }
    }
    m_currentTheme.followThemeColor(own);
}

void ThemeManager::reloadEditorColors() {
    m_editorColorsPending = false;
    std::set<std::string> changedSettings;
    {
        const std::lock_guard<std::mutex> lock(m_changedSettingsMutex);
        changedSettings.swap(m_changedEditorSettings);
    }
    auto& settings = SettingsManager::getInstance();
    bool changed = false;
    for (const auto& [key, themeColor] : m_baseTheme.editor) {
        const QColor stored(QString::fromStdString(settings.get<std::string>(
            editorColorSetting(m_currentTheme.name, key), std::string())));
        const std::string overrideKey = "editor." + key;
        if (stored.isValid() && stored != themeColor) {
            m_overrides[overrideKey] = stored;
        } else {
            m_overrides.erase(overrideKey);
        }
        QColor& current = m_currentTheme.editor[key];
        const QColor color = stored.isValid() ? stored : themeColor;
        if (current != color) {
            current = color;
            changed = true;
        }
    }
    // A color of the theme in use that the theme file does not list: the parts that show it
    // derive it from the theme's colors, or take the setting
    const std::string themePrefix = editorColorSetting(m_currentTheme.name, std::string());
    for (const std::string& setting : changedSettings) {
        if (setting.rfind(themePrefix, 0) == 0 &&
            m_baseTheme.editor.count(setting.substr(themePrefix.size())) == 0) {
            changed = true;
        }
    }
    // The colors are shown otherwise with "Optimize colors in themes" changed
    const bool optimizes = optimizesEditorColors();
    if (optimizes != m_optimizesEditorColors) {
        m_optimizesEditorColors = optimizes;
        changed = true;
    }
    // Only what shows the editor colors follows: the whole window does not have to be themed
    // again for them (the icons drawn anew, ...)
    if (changed) {
        Logger::getInstance().debug("ThemeManager: Editor colors changed");
        emit editorColorsChanged();
    }
}

bool ThemeManager::reloadTheme(const QString& themeName,
                               const std::map<std::string, QColor>& extraOverrides) {
    Theme theme;
    try {
        theme = loadTheme(themeName);
    } catch (const std::exception& e) {
        Logger::getInstance().error("ThemeManager: Failed to load theme '{}': {}",
                                    themeName.toStdString(), e.what());
        return false;
    }

    m_baseTheme = theme;
    m_currentTheme = theme;
    m_overrides.clear();
    applyStoredColors();
    for (const auto& [key, color] : extraOverrides) {
        setColorOverride(QString::fromStdString(key), color);
    }
    SettingsManager::getInstance().setTheme(theme.name);

    refreshTheme();
    Logger::getInstance().info("ThemeManager: Reloaded theme '{}'", theme.name);
    return true;
}

// ============================================================================
// Color Overrides
// ============================================================================

void ThemeManager::applyColorOverrides(const std::map<std::string, QColor>& overrides) {
    m_overrides = overrides;
    m_currentTheme = m_baseTheme;  // Start from base theme

    // Apply overrides
    for (const auto& [key, color] : overrides) {
        if (key == "primary") {
            m_currentTheme.colors.primary = color;
        } else if (key == "secondary") {
            m_currentTheme.colors.secondary = color;
        } else if (key == "accent") {
            m_currentTheme.colors.accent = color;
        } else if (key == "background") {
            m_currentTheme.colors.background = color;
        } else if (key == "text") {
            m_currentTheme.colors.text = color;
        } else if (key == "infoHeader") {
            m_currentTheme.colors.infoHeader = color;
        } else if (key == "styleTag") {
            m_currentTheme.colors.styleTag = color;
        } else if (key == "infoBarBorder") {
            m_currentTheme.colors.infoBarBorder = color;
        } else if (key == "infoBarBackground") {
            m_currentTheme.colors.infoBarBackground = color;
        } else if (key == "log.info") {
            m_currentTheme.log.info = color;
        } else if (key == "log.debug") {
            m_currentTheme.log.debug = color;
        } else if (key == "log.background") {
            m_currentTheme.log.background = color;
        }
    }
    followThemeColor();

    // Re-apply palette with overrides
    applyPalette();

    Logger::getInstance().info("ThemeManager: Applied {} color overrides", overrides.size());

    emit themeChanged(m_currentTheme);
    emit themeStyleChanged();
}

void ThemeManager::setColorOverride(const QString& key, const QColor& color) {
    if (!color.isValid()) {
        Logger::getInstance().warn("ThemeManager: Invalid color for key '{}'", key.toStdString());
        return;
    }

    // Store the override
    m_overrides[key.toStdString()] = color;

    // Apply override to current theme
    // Theme colors
    if (key == "primary" || key == "colors.primary") {
        m_currentTheme.colors.primary = color;
    } else if (key == "secondary" || key == "colors.secondary") {
        m_currentTheme.colors.secondary = color;
    } else if (key == "accent" || key == "colors.accent") {
        m_currentTheme.colors.accent = color;
    } else if (key == "background" || key == "colors.background") {
        m_currentTheme.colors.background = color;
    } else if (key == "text" || key == "colors.text") {
        m_currentTheme.colors.text = color;
    }
    // Custom color: styleTag
    else if (key == "styleTag" || key == "colors.styleTag") {
        m_currentTheme.colors.styleTag = color;
    }
    // Custom color: infoBarBorder
    else if (key == "infoBarBorder" || key == "colors.infoBarBorder") {
        m_currentTheme.colors.infoBarBorder = color;
    }
    // Custom color: infoBarBackground
    else if (key == "infoBarBackground" || key == "colors.infoBarBackground") {
        m_currentTheme.colors.infoBarBackground = color;
    }
    // Custom color: infoHeader
    else if (key == "infoHeader" || key == "colors.infoHeader") {
        m_currentTheme.colors.infoHeader = color;
    }
    // Log colors
    else if (key == "log.trace") {
        m_currentTheme.log.trace = color;
    } else if (key == "log.debug") {
        m_currentTheme.log.debug = color;
    } else if (key == "log.info") {
        m_currentTheme.log.info = color;
    } else if (key == "log.warning") {
        m_currentTheme.log.warning = color;
    } else if (key == "log.error") {
        m_currentTheme.log.error = color;
    } else if (key == "log.critical") {
        m_currentTheme.log.critical = color;
    } else if (key == "log.background") {
        m_currentTheme.log.background = color;
    }
    // Palette colors (16 standard QPalette roles)
    else if (key == "palette.window") {
        m_currentTheme.palette.window = color;
    } else if (key == "palette.windowText") {
        m_currentTheme.palette.windowText = color;
    } else if (key == "palette.base") {
        m_currentTheme.palette.base = color;
    } else if (key == "palette.alternateBase") {
        m_currentTheme.palette.alternateBase = color;
    } else if (key == "palette.text") {
        m_currentTheme.palette.text = color;
    } else if (key == "palette.button") {
        m_currentTheme.palette.button = color;
    } else if (key == "palette.buttonText") {
        m_currentTheme.palette.buttonText = color;
    } else if (key == "palette.highlight") {
        m_currentTheme.palette.highlight = color;
    } else if (key == "palette.highlightedText") {
        m_currentTheme.palette.highlightedText = color;
    } else if (key == "palette.light") {
        m_currentTheme.palette.light = color;
    } else if (key == "palette.midlight") {
        m_currentTheme.palette.midlight = color;
    } else if (key == "palette.mid") {
        m_currentTheme.palette.mid = color;
    } else if (key == "palette.dark") {
        m_currentTheme.palette.dark = color;
    } else if (key == "palette.shadow") {
        m_currentTheme.palette.shadow = color;
    } else if (key == "palette.link") {
        m_currentTheme.palette.link = color;
    } else if (key == "palette.linkVisited") {
        m_currentTheme.palette.linkVisited = color;
    }
    // Additional UI palette colors
    else if (key == "palette.toolTipBase") {
        m_currentTheme.palette.toolTipBase = color;
    } else if (key == "palette.toolTipText") {
        m_currentTheme.palette.toolTipText = color;
    } else if (key == "palette.placeholderText") {
        m_currentTheme.palette.placeholderText = color;
    } else if (key == "palette.brightText") {
        m_currentTheme.palette.brightText = color;
    } else if (key.startsWith("editor.")) {
        m_currentTheme.editor[key.mid(7).toStdString()] = color;
    } else {
        Logger::getInstance().warn("ThemeManager: Unknown color key '{}'", key.toStdString());
    }
    // The selection and the links follow a changed color of the icons (and the selection's
    // text a changed selection)
    followThemeColor();
}

void ThemeManager::applyPalette() {
    // The palette alone styles the whole application (tooltips included, drawn by
    // KalahariStyle). An application style sheet is avoided on purpose: setting one
    // re-polishes every widget, which made a theme switch take about 1.2 s on Windows
    const QPalette palette = m_currentTheme.palette.toQPalette();
    QApplication::setPalette(palette);
    QToolTip::setPalette(palette);
}

void ThemeManager::refreshTheme() {
    // Re-apply palette with current overrides
    applyPalette();

    Logger::getInstance().debug("ThemeManager: Theme refreshed (palette)");

    emit themeChanged(m_currentTheme);
    emit themeStyleChanged();
}

void ThemeManager::resetColorOverrides() {
    m_overrides.clear();
    m_currentTheme = m_baseTheme;

    Logger::getInstance().info("ThemeManager: Reset all color overrides");
    emit themeChanged(m_currentTheme);
}
