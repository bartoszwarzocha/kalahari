// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file theme_manager.h
/// @brief Theme management system for Kalahari

#ifndef KALAHARI_CORE_THEME_MANAGER_H
#define KALAHARI_CORE_THEME_MANAGER_H

#include "kalahari/core/theme.h"

#include <QColor>
#include <QObject>
#include <QString>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>

namespace kalahari::core {

/// @brief Manages application themes (load, switch, persist)
///
/// Singleton class responsible for:
/// - Loading themes from JSON files in resources/themes/
/// - Switching between themes
/// - Applying user color overrides
/// - Notifying UI components of theme changes via signals
class ThemeManager : public QObject {
    Q_OBJECT

public:
    /// @brief Get ThemeManager singleton instance
    static ThemeManager& getInstance();

    // Delete copy/move constructors (singleton)
    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;
    ThemeManager(ThemeManager&&) = delete;
    ThemeManager& operator=(ThemeManager&&) = delete;

    /// @brief Load theme from JSON file
    /// @param themeName Theme name (without .json extension)
    /// @return Loaded Theme object
    /// @throws std::runtime_error if theme file not found or malformed
    static Theme loadTheme(const QString& themeName);

    /// @brief A theme as the program shows it: its file with the user's stored colors, and the
    ///        selection and the links made from the user's color of the icons
    ///        (Theme::followThemeColor())
    /// @param themeName Theme name (without .json extension)
    /// @throws std::runtime_error if theme file not found or malformed
    static Theme storedTheme(const QString& themeName);

    /// @brief Get currently active theme
    /// @return Current theme (or default Light theme if none loaded)
    [[nodiscard]] const Theme& getCurrentTheme() const;

    /// @brief Editor color of the current theme, with the user's stored value applied
    /// @param key Name from the theme file's "editor" section (e.g. "commentMarker")
    /// @param fallback Returned if the theme does not define the color
    [[nodiscard]] QColor editorColor(const std::string& key, const QColor& fallback) const;

    /// @brief An editor color as the current theme's file gives it, without the user's value
    /// @param key Name from the theme file's "editor" section
    /// @param fallback Returned if the theme does not define the color
    [[nodiscard]] QColor defaultEditorColor(const std::string& key, const QColor& fallback) const;

    /// @brief The setting of the user's own value of an editor color of a theme
    ///
    /// Each theme keeps its own values. A changed setting of the current theme reaches it by
    /// itself (editorColorsChanged() follows).
    /// @param themeName The theme's name (Theme::name)
    /// @param key Name from the theme file's "editor" section (e.g. "spelling")
    /// @return "themes.<themeName>.editor.<key>"
    static std::string editorColorSetting(const std::string& themeName, const std::string& key);

    /// @brief The setting of "Optimize colors in themes" (a bool, on by default)
    static constexpr const char* OPTIMIZE_COLORS_SETTING = "editor.colors.optimize";

    /// @brief Whether the editor colors are adapted to what they are shown on: darker on a
    ///        light background and lighter on a dark one where they are hard to see there
    ///
    /// The setting OPTIMIZE_COLORS_SETTING; a change of it emits editorColorsChanged(), as a
    /// changed color does.
    [[nodiscard]] static bool optimizesEditorColors();

    /// @brief Move the colors of the papers the settings kept outside the themes
    ///        (editor.colors.<name>) into the themes, and drop the former settings
    ///
    /// Those colors were the same in every theme: a color the user chose goes to each theme
    /// that has neither a value of its own for it nor this color in its file. Runs at startup,
    /// before the stored colors are applied; without the former settings it does nothing.
    static void moveFormerPaperColors();

    /// @brief Get list of available themes in resources/themes/
    /// @return List of theme names (without .json extension)
    [[nodiscard]] static QStringList getAvailableThemes();

    /// @brief Switch to theme by name
    /// @param themeName Theme name to load and apply
    /// @return true if successful, false if theme not found
    bool switchTheme(const QString& themeName);

    /// @brief Load a theme with the user's stored per-theme colors and apply it once
    /// @param themeName Theme name to load (the current one to pick up changed colors)
    /// @param extraOverrides Colors that are not stored per theme (e.g. info panels)
    /// @return true if successful, false if the theme could not be loaded
    ///
    /// Applies the palette once and emits themeChanged once, with the same
    /// result as loading the theme at startup. Does not save settings.
    bool reloadTheme(const QString& themeName,
                     const std::map<std::string, QColor>& extraOverrides = {});

    /// @brief Apply user color overrides to current theme
    /// @param overrides Map of color keys to custom colors: the keys of setColorOverride(),
    ///        without the editor colors; an unknown key is left out
    /// Example: {"primary": "#FF0000", "secondary": "#00FF00"}
    void applyColorOverrides(const std::map<std::string, QColor>& overrides);

    /// @brief Set a single color override
    /// @param key Color key (e.g., "primary", "secondary", "palette.window", "log.info")
    /// @param color Color value to set
    /// Supported keys:
    /// - "primary", "secondary", "accent", "background", "text" - Theme colors
    /// - "palette.*" - QPalette colors (window, windowText, base, etc.)
    /// - "log.*" - Log panel colors (trace, debug, info, etc.)
    void setColorOverride(const QString& key, const QColor& color);

    /// @brief Reset all color overrides (restore theme defaults)
    void resetColorOverrides();

    /// @brief Refresh theme application (reapply the palette)
    /// Call this after multiple setColorOverride() calls to apply changes
    void refreshTheme();

signals:
    /// @brief Emitted when theme changes
    /// @param theme New active theme (with overrides applied)
    void themeChanged(const Theme& theme);

    /// @brief Emitted after the palette is applied (for additional widget refresh)
    void themeStyleChanged();

    /// @brief Emitted when an editor color of the theme in use or "Optimize colors in themes"
    ///        changed, and not the theme: the editors and the panels that show these colors
    ///        show them anew, the icons and the rest of the window stay as they are
    void editorColorsChanged();

private slots:
    /// @brief Apply the user's editor colors again; emit editorColorsChanged when one changed
    ///        (called by name, queued after the settings changed)
    void reloadEditorColors();

private:
    ThemeManager(); // Private constructor (singleton)
    ~ThemeManager() override;

    Theme m_currentTheme;         ///< Currently active theme
    Theme m_baseTheme;            ///< Base theme (before overrides)
    std::map<std::string, QColor> m_overrides; ///< User color overrides

    /// @brief Apply the user's stored per-theme colors to m_currentTheme
    void applyStoredColors();

    /// @brief Apply the user's stored per-theme colors to @p theme
    /// @param overrides Gets each stored color that differs from the theme's own (or nullptr)
    static void applyStoredColors(Theme& theme, std::map<std::string, QColor>* overrides);

    /// @brief Make the palette colors of m_currentTheme that follow its color again, except
    ///        the user's own: stored for the theme or set by setColorOverride()
    void followThemeColor();

    int m_settingsListener = -1;                     ///< Subscription to the editor colors
    std::atomic<bool> m_editorColorsPending{false};  ///< A reload of the editor colors is queued
    std::mutex m_changedSettingsMutex;               ///< Guards m_changedEditorSettings
    /// The editor color settings changed since the last reload: a color the theme file does
    /// not list (the parts that show it derive it from the theme's colors) changes only there
    std::set<std::string> m_changedEditorSettings;
    bool m_optimizesEditorColors = true;             ///< optimizesEditorColors() at the last reload

    /// @brief Apply m_currentTheme's palette to the application and its tooltips
    void applyPalette() const;

    /// @brief Load theme JSON file from resources/themes/
    /// @param themeName Theme name
    /// @return JSON content
    static std::optional<nlohmann::json> loadThemeFile(const QString& themeName);
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_THEME_MANAGER_H
