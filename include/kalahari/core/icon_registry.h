// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file icon_registry.h
/// @brief Central icon management system with runtime theming and customization
///
/// IconRegistry is the heart of Kalahari's icon system. It provides:
/// - Centralized icon registration and retrieval
/// - Per-icon and global color customization (PRIMARY + SECONDARY)
/// - Context-aware sizing (toolbar, menu, panel, dialog)
/// - User customization (change icons, colors, sizes)
/// - Settings persistence (JSON via SettingsManager)
/// - QIcon caching for performance (renders at any size without quality loss)
/// - Automatic theme synchronization via ThemeManager signals
///
/// Ported from wxWidgets IconRegistry and extended for Qt6 + TwoTone support.

#ifndef KALAHARI_CORE_ICON_REGISTRY_H
#define KALAHARI_CORE_ICON_REGISTRY_H

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPixmap>
#include <QString>
#include <QStringList>

#include <map>
#include <optional>

namespace kalahari::core {

// Forward declaration to avoid circular dependency
struct Theme;

// ============================================================================
// IconDescriptor - Icon with Customization Options
// ============================================================================

/// @brief Descriptor for a single icon with customization options
struct IconDescriptor {
    QString defaultSVGPath;                       ///< Default SVG file path (e.g., "resources/icons/twotone/save.svg")
    std::optional<QString> userSVGPath;           ///< User-provided custom SVG path (optional override)
    std::optional<QColor> primaryOverride;        ///< Per-icon PRIMARY color override (optional)
    std::optional<QColor> secondaryOverride;      ///< Per-icon SECONDARY color override (optional)
    QString label;                                ///< Human-readable label ("Save File")

    /// @brief Get effective SVG path (user override or default)
    [[nodiscard]] QString getEffectiveSVGPath() const {
        return userSVGPath.has_value() ? *userSVGPath : defaultSVGPath;
    }

    /// @brief Check if icon has user customization (SVG or colors)
    [[nodiscard]] bool isCustomized() const {
        return userSVGPath.has_value() || primaryOverride.has_value() || secondaryOverride.has_value();
    }
};

// ============================================================================
// ThemeConfig - Theme Configuration (PRIMARY + SECONDARY Colors)
// ============================================================================

/// @brief Theme configuration with PRIMARY and SECONDARY colors
///
/// Note: Colors are synchronized from ThemeManager. Do not use hardcoded
/// defaults - IconRegistry::initialize() loads colors from ThemeManager.
struct ThemeConfig {
    QColor primaryColor;   ///< PRIMARY color (main icon shape)
    QColor secondaryColor; ///< SECONDARY color (TwoTone accent)
    QString name;          ///< Theme name ("Light", "Dark", "Custom")
};

// ============================================================================
// IconSizeConfig - Size Configuration for Different Contexts
// ============================================================================

/// @brief Icon size configuration for different UI contexts
///
/// Its sizes by default are those of the settings (icons.sizes.*: settings_schema.cpp takes
/// them from here).
struct IconSizeConfig {
    static constexpr int SMALL = 16;        ///< Menus, trees, tabs, the status bar, combo boxes
    static constexpr int MEDIUM = 20;       ///< Panel captions and buttons
    static constexpr int LARGE = 24;        ///< Toolbars
    static constexpr int EXTRA_LARGE = 32;  ///< Dialogs

    int toolbar = LARGE;       ///< Toolbar icon size (px)
    int menu = SMALL;          ///< Menu icon size (px)
    int panel = MEDIUM;        ///< Panel caption icon size (px)
    int dialog = EXTRA_LARGE;  ///< Dialog icon size (px)

    // Extended contexts (OpenSpec #00026)
    int treeView = SMALL;   ///< TreeView/Navigator icon size (px)
    int tabBar = SMALL;     ///< TabBar icon size (px)
    int statusBar = SMALL;  ///< StatusBar icon size (px)
    int button = MEDIUM;    ///< Button icon size (px)
    int comboBox = SMALL;   ///< ComboBox icon size (px)
};

// ============================================================================
// IconRegistry - Central Icon Management (Singleton)
// ============================================================================

/// @brief Central icon registry with runtime theming and customization
///
/// Singleton managing all icon mappings, sizes, colors, and user customizations.
/// Integrates with SettingsManager for persistence and QIcon caching for performance.
/// Automatically synchronizes with ThemeManager for live theme updates.
///
/// Example usage:
/// @code
/// // At application startup
/// IconRegistry::getInstance().initialize();
///
/// // Register icons
/// IconRegistry::getInstance().registerIcon(
///     "file.save",
///     "resources/icons/twotone/save.svg",
///     "Save File"
/// );
///
/// // Get icon with current theme
/// QIcon icon = IconRegistry::getInstance().getIcon("file.save", "twotone", 24);
///
/// // Change theme (usually via ThemeManager, but direct call also works)
/// IconRegistry::getInstance().setThemeColors(QColor("#2196F3"), QColor("#90CAF9"), "Blue");
///
/// // Customize icon color
/// IconRegistry::getInstance().setIconPrimaryColor("file.save", QColor("#FF0000"));
/// @endcode
class IconRegistry final : public QObject {
    Q_OBJECT

public:
    /// @brief Get singleton instance
    static IconRegistry& getInstance();

    // Prevent copy and move (singleton)
    IconRegistry(const IconRegistry&) = delete;
    IconRegistry& operator=(const IconRegistry&) = delete;
    IconRegistry(IconRegistry&&) = delete;
    IconRegistry& operator=(IconRegistry&&) = delete;

    /// @brief Initialize registry (load settings, log initialization)
    /// @note Called once at application startup
    void initialize();

    // ========================================================================
    // Icon Registration (called at startup)
    // ========================================================================

    /// @brief Register icon with default SVG path
    /// @param actionId Unique action ID (e.g., "file.save", "edit.copy")
    /// @param defaultSVGPath Default SVG file path (e.g., "resources/icons/twotone/save.svg")
    /// @param label Human-readable label ("Save File")
    void registerIcon(const QString& actionId,
                      const QString& defaultSVGPath,
                      const QString& label);

    /// @brief Check if icon is registered
    [[nodiscard]] bool hasIcon(const QString& actionId) const;

    /// @brief Get all registered action IDs (sorted alphabetically)
    [[nodiscard]] QStringList getAllIconIds() const;

    // ========================================================================
    // Icon Retrieval (called by Command Registry, UI)
    // ========================================================================

    /// @brief Get icon with color replacement and caching
    /// @param actionId Action ID (e.g., "file.save")
    /// @param theme Theme name (e.g., "twotone", "rounded", "outlined")
    /// @param size Icon size in pixels (e.g., 24)
    /// @return QIcon with colors applied, or empty QIcon if not found
    QIcon getIcon(const QString& actionId, const QString& theme, int size);

    /// @brief Get icon with explicit colors (for preview in Settings Dialog)
    /// @param actionId Action ID (e.g., "file.save")
    /// @param theme Theme name (e.g., "twotone", "rounded", "outlined")
    /// @param size Icon size in pixels (e.g., 24)
    /// @param primary PRIMARY color to use (overrides theme color)
    /// @param secondary SECONDARY color to use (overrides theme color)
    /// @return QIcon with specified colors applied
    QIcon getIconWithColors(const QString& actionId, const QString& theme, int size,
                            const QColor& primary, const QColor& secondary);

    /// @brief Icon from the SVG file @p svgPath, with the theme's colors: an icon that is not
    /// registered, e.g. one that comes with a book (PackageCard)
    /// @return The icon, or an empty QIcon when the file cannot be read as an SVG
    QIcon getIconFromFile(const QString& svgPath);

    /// @brief The icon themes the program has: "twotone", "filled", "outlined", "rounded"
    static const QStringList& iconThemes();

    /// @brief The program's SVG file of icon @p actionId in icon theme @p theme, as it was
    /// registered (not the user's own file), with the colors as placeholders
    /// @return Its absolute path, or empty when the icon is not registered or has no file there
    [[nodiscard]] QString svgFileOf(const QString& actionId, const QString& theme) const;

    /// @brief Get icon descriptor for action
    /// @return IconDescriptor pointer or nullptr if not found
    [[nodiscard]] const IconDescriptor* getIconDescriptor(const QString& actionId) const;

    /// @brief Get icon label
    [[nodiscard]] QString getIconLabel(const QString& actionId) const;

    // ========================================================================
    // User Customization (called by Settings Dialog, future Icon Manager)
    // ========================================================================

    /// @brief Set custom SVG path for action (user override)
    void setCustomIconPath(const QString& actionId, const QString& svgPath);

    /// @brief Clear custom SVG path (revert to default)
    void clearCustomIconPath(const QString& actionId);

    /// @brief Set per-icon PRIMARY color override
    void setIconPrimaryColor(const QString& actionId, const QColor& color);

    /// @brief Set per-icon SECONDARY color override
    void setIconSecondaryColor(const QString& actionId, const QColor& color);

    /// @brief Clear per-icon color overrides (revert to theme colors)
    void clearIconColors(const QString& actionId);

    /// @brief Reset ALL customizations (factory defaults)
    void resetAllCustomizations();

    // ========================================================================
    // Size Configuration
    // ========================================================================

    /// @brief Set icon sizes for all contexts
    void setSizes(const IconSizeConfig& sizes);

    /// @brief Get current size configuration
    [[nodiscard]] const IconSizeConfig& getSizes() const { return m_sizes; }

    /// @brief Reset sizes to defaults
    void resetSizes();

    // ========================================================================
    // Theme Configuration
    // ========================================================================

    /// @brief Set global theme colors
    /// @param primary PRIMARY color (main icon shape)
    /// @param secondary SECONDARY color (TwoTone accent)
    /// @param name Theme name ("Light", "Dark", "Custom")
    void setThemeColors(const QColor& primary, const QColor& secondary, const QString& name);

    /// @brief Get current theme configuration
    [[nodiscard]] const ThemeConfig& getThemeConfig() const { return m_theme; }

    /// @brief Reset theme to default Light
    void resetTheme();

    // ========================================================================
    // Persistence (integration with SettingsManager)
    // ========================================================================

    /// @brief Load customizations from settings
    void loadFromSettings();

    /// @brief Save customizations to settings
    void saveToSettings();

public slots:
    /// @brief Slot called when ThemeManager emits themeChanged signal
    /// Updates icon colors from theme and clears the cache
    /// @param theme New active theme
    void onThemeChanged(const Theme& theme);

private:
    IconRegistry();
    ~IconRegistry() override = default;

    // ========================================================================
    // Internal Helpers
    // ========================================================================

    /// @brief Load SVG file content from disk
    /// @param filePath Absolute or relative SVG file path
    /// @return SVG content as QString, or empty string if error
    [[nodiscard]] static QString loadSVGFromFile(const QString& filePath);

    /// @brief Absolute path of an SVG file: a relative "resources/icons/<theme>/<name>.svg" in
    /// the resources folder, else in the program's folder
    static QString resolveSVGPath(const QString& filePath);

    /// @brief @p svgPath, a path of the program's icons, in icon theme @p theme
    static QString inIconTheme(QString svgPath, const QString& theme);

    /// @brief Replace {COLOR_PRIMARY} and {COLOR_SECONDARY} placeholders
    /// @param svgContent Original SVG content with placeholders
    /// @param primary PRIMARY color (QColor::name() hex string)
    /// @param secondary SECONDARY color (QColor::name() hex string)
    /// @return Modified SVG content with colors applied
    [[nodiscard]] static QString replaceColorPlaceholders(const QString& svgContent,
                                                          const QColor& primary,
                                                          const QColor& secondary);

    /// @brief Render SVG to QPixmap
    /// @param svgContent SVG content (with colors already replaced)
    /// @param size Pixel size (width = height)
    /// @return Rendered QPixmap, or empty QPixmap if error
    [[nodiscard]] static QPixmap renderSVGToPixmap(const QString& svgContent, int size);

    /// @brief Get effective PRIMARY color for icon (per-icon override or theme)
    [[nodiscard]] QColor getEffectivePrimaryColor(const QString& actionId) const;

    /// @brief Get effective SECONDARY color for icon (per-icon override or theme)
    [[nodiscard]] QColor getEffectiveSecondaryColor(const QString& actionId) const;

    /// @brief Construct cache key for QIcon cache (without size - QIcon works at any size)
    /// @param actionId Action ID
    /// @param theme Theme name
    /// @param primary PRIMARY color
    /// @param secondary SECONDARY color
    /// @return Cache key (e.g., "file.save_twotone_#424242_#757575")
    [[nodiscard]] static QString constructCacheKey(const QString& actionId, const QString& theme,
                                                   const QColor& primary, const QColor& secondary);

    /// @brief Create QIcon from SVG content with multiple pre-rendered sizes
    /// @param svgContent SVG content (with colors already replaced)
    /// @return QIcon with pixmaps at common sizes (16, 24, 32, 48, 64, 128)
    [[nodiscard]] static QIcon createIconFromSVG(const QString& svgContent);

    /// @brief Clear cache entries matching pattern (e.g., "file.save_*")
    void clearCachePattern(const QString& pattern);

    /// @brief Clear entire cache (e.g., on theme change)
    void clearCache();

    // ========================================================================
    // Member Variables
    // ========================================================================

    /// @brief Icon registry (actionId → IconDescriptor)
    std::map<QString, IconDescriptor> m_icons;

    /// @brief Current theme configuration (initialized from ThemeManager in initialize())
    ThemeConfig m_theme;

    /// @brief Current size configuration
    IconSizeConfig m_sizes;

    /// @brief QIcon cache (cacheKey → QIcon)
    /// Cache key format: "{actionId}_{theme}_{primaryColor}_{secondaryColor}" (no size - QIcon works at any size)
    mutable std::map<QString, QIcon> m_iconCache;
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_ICON_REGISTRY_H
