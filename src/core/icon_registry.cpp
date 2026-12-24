// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file icon_registry.cpp
/// @brief Implementation of IconRegistry - central icon management system

#include "kalahari/core/icon_registry.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/resource_paths.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme.h"

#include <cstddef>
#include <optional>
// Note: ThemeManager.h not included here - connection made externally by MainWindow
// to avoid circular dependencies between kalahari_core.dll and kalahari.exe
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QRandomGenerator>
#include <QSvgRenderer>
#include <QTemporaryFile>
#include <QTextStream>

namespace kalahari::core {

namespace {

/// The log shows the colors of the first so many icons asked for, and of the first so many
/// whose colors are put in their SVG
constexpr int LOGGED_ICONS = 10;
constexpr int LOGGED_REPLACEMENTS = 5;

/// The lightness (0 to 255) a primary color needs to show on a dark background, of an icon
/// and of the Dark theme
constexpr int MIN_ICON_LIGHTNESS = 50;
constexpr int MIN_DARK_THEME_LIGHTNESS = 100;

}  // namespace

// ============================================================================
// Static Constants
// ============================================================================

// Note: ThemeConfig::DEFAULT_LIGHT and DEFAULT_DARK removed.
// Icon colors are now synchronized from ThemeManager at runtime.
// Fallback values (#8f8f8f/#ebebeb) match ThemeManager Light defaults
// and are used only in loadFromSettings() when settings file is missing or corrupted.

const IconSizeConfig IconSizeConfig::DEFAULT_SIZES = {
    .toolbar = 24,  // toolbar
    .menu = 16,  // menu
    .panel = 20,  // panel
    .dialog = 32,  // dialog
    .treeView = 16,  // treeView
    .tabBar = 16,  // tabBar
    .statusBar = 16,  // statusBar
    .button = 20,  // button
    .comboBox = 16   // comboBox
};

// ============================================================================
// Singleton Instance
// ============================================================================

IconRegistry& IconRegistry::getInstance() {
    static IconRegistry instance;
    return instance;
}

// ============================================================================
// Constructor
// ============================================================================

IconRegistry::IconRegistry()
    : QObject(nullptr)
{
    // QObject initialization
}

// ============================================================================
// Initialization and Theme Connection
// ============================================================================

void IconRegistry::initialize() {
    Logger::getInstance().info("IconRegistry: Initializing icon system...");

    // Load customizations from QSettings (includes default theme colors as fallback)
    loadFromSettings();

    // Note: IconRegistry is deliberately NOT connected to ThemeManager::themeChanged.
    // ArtProvider::onThemeChanged calls onThemeChanged() below directly, so that the
    // registry always adopts new colors before managed actions refresh their icons.

    // DIAGNOSTIC: Warn if colors are black (likely indicates theme not loaded)
    if (m_theme.primaryColor == QColor("#000000")) {
        Logger::getInstance().warn("IconRegistry: PRIMARY color is BLACK - icons will be invisible on dark backgrounds!");
    }
    if (m_theme.secondaryColor == QColor("#000000")) {
        Logger::getInstance().warn("IconRegistry: SECONDARY color is BLACK - icons may have invisible fills!");
    }

    Logger::getInstance().info("IconRegistry: Icon system initialized ({} icons registered, theme: '{}', primary={}, secondary={})",
        m_icons.size(),
        m_theme.name.toStdString(),
        m_theme.primaryColor.name().toStdString(),
        m_theme.secondaryColor.name().toStdString());
}

// ============================================================================
// Icon Registration
// ============================================================================

void IconRegistry::registerIcon(const QString& actionId,
                                 const QString& defaultSVGPath,
                                 const QString& label)
{
    IconDescriptor desc;
    desc.defaultSVGPath = defaultSVGPath;
    desc.label = label;

    m_icons[actionId] = desc;

    Logger::getInstance().debug("IconRegistry: Registered icon '{}' ({})",
        actionId.toStdString(), label.toStdString());
}

bool IconRegistry::hasIcon(const QString& actionId) const {
    return m_icons.count(actionId) > 0;
}

QStringList IconRegistry::getAllIconIds() const {
    QStringList ids;
    ids.reserve(static_cast<int>(m_icons.size()));

    for (const auto& pair : m_icons) {
        ids.push_back(pair.first);
    }

    ids.sort();
    return ids;
}

// ============================================================================
// Icon Retrieval with Caching
// ============================================================================

QIcon IconRegistry::getIcon(const QString& actionId, const QString& theme, int size) {
    Q_UNUSED(size);  // Size parameter kept for API compatibility, but QIcon works at any size

    // Check if icon is registered
    if (!hasIcon(actionId)) {
        Logger::getInstance().warn("IconRegistry: Icon '{}' not registered", actionId.toStdString());
        return QIcon();
    }

    // Get IconDescriptor
    const IconDescriptor& desc = m_icons.at(actionId);

    // Determine effective colors
    const QColor primary = getEffectivePrimaryColor(actionId);
    const QColor secondary = getEffectiveSecondaryColor(actionId);

    // Debug log colors for first few icon requests (helps diagnose color issues)
    static int debugCount = 0;
    if (debugCount < LOGGED_ICONS) {
        Logger::getInstance().info("IconRegistry::getIcon '{}' - theme='{}', primary={}, secondary={} | m_theme.primary={}, m_theme.secondary={}",
            actionId.toStdString(), theme.toStdString(),
            primary.name().toStdString(), secondary.name().toStdString(),
            m_theme.primaryColor.name().toStdString(), m_theme.secondaryColor.name().toStdString());
        ++debugCount;
    }

    // DIAGNOSTIC: Warn if colors are inverted or black
    if (primary.lightness() < MIN_ICON_LIGHTNESS && debugCount <= LOGGED_ICONS) {
        Logger::getInstance().warn("IconRegistry: Icon '{}' has DARK primary color {} (lightness={}) - may be invisible on dark backgrounds!",
            actionId.toStdString(), primary.name().toStdString(), primary.lightness());
    }

    // Construct cache key (no size - QIcon is resolution-independent)
    const QString cacheKey = constructCacheKey(actionId, theme, primary, secondary);

    // Check cache
    auto cacheIt = m_iconCache.find(cacheKey);
    if (cacheIt != m_iconCache.end()) {
        // Cache hit!
        return cacheIt->second;
    }

    // Cache miss - load and render
    // Get SVG path and replace theme placeholder if needed
    QString svgPath = desc.getEffectiveSVGPath();

    // Replace theme in path (e.g., "twotone" -> "filled")
    // Paths are like: resources/icons/twotone/save.svg
    svgPath = inIconTheme(svgPath, theme);

    const QString svgContent = loadSVGFromFile(svgPath);

    if (svgContent.isEmpty()) {
        Logger::getInstance().warn("IconRegistry: Failed to load SVG from '{}'", svgPath.toStdString());
        return QIcon();
    }

    // Replace color placeholders
    const QString processedSVG = replaceColorPlaceholders(svgContent, primary, secondary);

    // Create QIcon from SVG content (pre-renders at multiple common sizes)
    QIcon icon = createIconFromSVG(processedSVG);

    if (icon.isNull()) {
        Logger::getInstance().error("IconRegistry: Failed to create icon for '{}'", actionId.toStdString());
        return QIcon();
    }

    // Cache the QIcon
    m_iconCache[cacheKey] = icon;

    return icon;
}
QIcon IconRegistry::getIconWithColors(const QString& actionId, const QString& theme, int size,
                                      const QColor& primary, const QColor& secondary) {
    Q_UNUSED(size);  // Size parameter kept for API compatibility, but QIcon works at any size

    // Check if icon is registered
    if (!hasIcon(actionId)) {
        Logger::getInstance().warn("IconRegistry: Icon '{}' not registered", actionId.toStdString());
        return QIcon();
    }

    // Get IconDescriptor
    const IconDescriptor& desc = m_icons.at(actionId);

    // Get SVG path
    QString svgPath = desc.getEffectiveSVGPath();

    // Replace theme in path
    svgPath = inIconTheme(svgPath, theme);

    const QString svgContent = loadSVGFromFile(svgPath);

    if (svgContent.isEmpty()) {
        Logger::getInstance().warn("IconRegistry: Failed to load SVG from '{}'", svgPath.toStdString());
        return QIcon();
    }

    // Replace color placeholders with PROVIDED colors (not theme colors!)
    const QString processedSVG = replaceColorPlaceholders(svgContent, primary, secondary);

    // Create QIcon from SVG content (pre-renders at multiple common sizes)
    QIcon icon = createIconFromSVG(processedSVG);

    if (icon.isNull()) {
        Logger::getInstance().error("IconRegistry: Failed to create icon for '{}'", actionId.toStdString());
        return QIcon();
    }

    // Don't cache - this is for preview only
    return icon;
}



QIcon IconRegistry::getIconFromFile(const QString& svgPath) {
    const QColor primary = m_theme.primaryColor;
    const QColor secondary = m_theme.secondaryColor;
    const QString cacheKey = constructCacheKey(QStringLiteral("file:") + svgPath, QString(),
                                               primary, secondary);
    if (const auto cached = m_iconCache.find(cacheKey); cached != m_iconCache.end()) {
        return cached->second;
    }
    const QString svgContent = loadSVGFromFile(svgPath);
    if (svgContent.isEmpty()) {
        return QIcon();
    }
    QIcon icon = createIconFromSVG(replaceColorPlaceholders(svgContent, primary, secondary));
    if (!icon.isNull()) {
        m_iconCache[cacheKey] = icon;
    }
    return icon;
}

const QStringList& IconRegistry::iconThemes() {
    static const QStringList themes{QStringLiteral("twotone"), QStringLiteral("filled"),
                                    QStringLiteral("outlined"), QStringLiteral("rounded")};
    return themes;
}

QString IconRegistry::svgFileOf(const QString& actionId, const QString& theme) const {
    const IconDescriptor* desc = getIconDescriptor(actionId);
    if (desc == nullptr || desc->defaultSVGPath.isEmpty()) {
        return QString();
    }
    const QString path = resolveSVGPath(inIconTheme(desc->defaultSVGPath, theme));
    return QFileInfo(path).isFile() ? path : QString();
}

QString IconRegistry::inIconTheme(QString svgPath, const QString& theme) {
    if (theme.isEmpty()) {
        return svgPath;
    }
    for (const QString& t : iconThemes()) {
        if (svgPath.contains("/" + t + "/")) {
            svgPath.replace("/" + t + "/", "/" + theme + "/");
            break;
        }
    }
    return svgPath;
}

const IconDescriptor* IconRegistry::getIconDescriptor(const QString& actionId) const {
    auto it = m_icons.find(actionId);
    if (it != m_icons.end()) {
        return &it->second;
    }
    return nullptr;
}

QString IconRegistry::getIconLabel(const QString& actionId) const {
    const IconDescriptor* desc = getIconDescriptor(actionId);
    if (desc != nullptr) {
        return desc->label;
    }
    return QString();
}

// ============================================================================
// User Customization
// ============================================================================

void IconRegistry::setCustomIconPath(const QString& actionId, const QString& svgPath) {
    if (!hasIcon(actionId)) {
        Logger::getInstance().warn("IconRegistry: Cannot set custom path for unregistered icon '{}'",
            actionId.toStdString());
        return;
    }

    m_icons[actionId].userSVGPath = svgPath;

    Logger::getInstance().info("IconRegistry: Custom SVG path set for '{}': {}",
        actionId.toStdString(), svgPath.toStdString());

    // Clear cache for this icon
    clearCachePattern(actionId + "_");

    // Save to settings
    saveToSettings();
}

void IconRegistry::clearCustomIconPath(const QString& actionId) {
    if (!hasIcon(actionId)) {
        return;
    }

    m_icons[actionId].userSVGPath = std::nullopt;

    Logger::getInstance().info("IconRegistry: Custom SVG path cleared for '{}'", actionId.toStdString());

    // Clear cache for this icon
    clearCachePattern(actionId + "_");

    // Save to settings
    saveToSettings();
}

void IconRegistry::setIconPrimaryColor(const QString& actionId, const QColor& color) {
    if (!hasIcon(actionId)) {
        Logger::getInstance().warn("IconRegistry: Cannot set primary color for unregistered icon '{}'",
            actionId.toStdString());
        return;
    }

    m_icons[actionId].primaryOverride = color;

    Logger::getInstance().info("IconRegistry: Primary color set for '{}': {}",
        actionId.toStdString(), color.name().toStdString());

    // Clear cache for this icon
    clearCachePattern(actionId + "_");

    // Save to settings
    saveToSettings();
}

void IconRegistry::setIconSecondaryColor(const QString& actionId, const QColor& color) {
    if (!hasIcon(actionId)) {
        Logger::getInstance().warn("IconRegistry: Cannot set secondary color for unregistered icon '{}'",
            actionId.toStdString());
        return;
    }

    m_icons[actionId].secondaryOverride = color;

    Logger::getInstance().info("IconRegistry: Secondary color set for '{}': {}",
        actionId.toStdString(), color.name().toStdString());

    // Clear cache for this icon
    clearCachePattern(actionId + "_");

    // Save to settings
    saveToSettings();
}

void IconRegistry::clearIconColors(const QString& actionId) {
    if (!hasIcon(actionId)) {
        return;
    }

    m_icons[actionId].primaryOverride = std::nullopt;
    m_icons[actionId].secondaryOverride = std::nullopt;

    Logger::getInstance().info("IconRegistry: Color overrides cleared for '{}'", actionId.toStdString());

    // Clear cache for this icon
    clearCachePattern(actionId + "_");

    // Save to settings
    saveToSettings();
}

void IconRegistry::resetAllCustomizations() {
    Logger::getInstance().info("IconRegistry: Resetting ALL customizations to defaults...");

    // Clear all per-icon customizations
    for (auto& pair : m_icons) {
        pair.second.userSVGPath = std::nullopt;
        pair.second.primaryOverride = std::nullopt;
        pair.second.secondaryOverride = std::nullopt;
    }

    // Reset theme
    resetTheme();

    // Reset sizes
    resetSizes();

    // Clear entire cache
    clearCache();

    // Save to settings (clears all custom keys)
    saveToSettings();

    Logger::getInstance().info("IconRegistry: All customizations reset to defaults");
}

// ============================================================================
// Size Configuration
// ============================================================================

void IconRegistry::setSizes(const IconSizeConfig& sizes) {
    m_sizes = sizes;

    Logger::getInstance().info("IconRegistry: Icon sizes updated (toolbar={}, menu={}, treeView={}, tabBar={}, button={})",
        sizes.toolbar, sizes.menu, sizes.treeView, sizes.tabBar, sizes.button);

    // Clear cache (all icons need re-render with new sizes)
    clearCache();

    // Save to settings
    saveToSettings();
}

void IconRegistry::resetSizes() {
    m_sizes = IconSizeConfig::DEFAULT_SIZES;

    Logger::getInstance().info("IconRegistry: Icon sizes reset to defaults");

    // Clear cache
    clearCache();

    // Save to settings
    saveToSettings();
}

// ============================================================================
// Theme Configuration
// ============================================================================

void IconRegistry::setThemeColors(const QColor& primary, const QColor& secondary, const QString& name) {
    m_theme.primaryColor = primary;
    m_theme.secondaryColor = secondary;
    m_theme.name = name;

    Logger::getInstance().info("IconRegistry: Theme changed to '{}' (primary={}, secondary={})",
        name.toStdString(), primary.name().toStdString(), secondary.name().toStdString());

    // Clear cache (all icons need re-render with new colors)
    clearCache();

    // Save to settings
    saveToSettings();
}

void IconRegistry::resetTheme() {
    // Reset to default fallback colors (Light theme)
    // Note: Actual theme colors will be provided by ThemeManager via onThemeChanged signal
    m_theme.primaryColor = QColor("#8f8f8f");   // Match ThemeManager Light default
    m_theme.secondaryColor = QColor("#ebebeb"); // Match ThemeManager Light default
    m_theme.name = "Light";

    Logger::getInstance().info("IconRegistry: Theme reset to default Light (will be updated by ThemeManager)");

    // Clear cache
    clearCache();

    // Note: Don't save to settings here - theme is owned by ThemeManager
}

// ============================================================================
// Internal Helpers - SVG Loading and Rendering
// ============================================================================

QString IconRegistry::resolveSVGPath(const QString& filePath) {
    if (QDir::isAbsolutePath(filePath)) {
        return filePath;
    }

    // Use ResourcePaths for relative paths like "resources/icons/twotone/save.svg"
    QString resolvedPath;
    if (filePath.startsWith("resources/icons/")) {
        const QString relativePart = filePath.mid(16);  // Remove "resources/icons/"
        const int slashPos = relativePart.indexOf('/');
        if (slashPos > 0) {
            const QString iconTheme = relativePart.left(slashPos);
            const QString iconName = relativePart.mid(slashPos + 1);
            resolvedPath = ResourcePaths::getInstance().getIconPath(iconTheme, iconName);
        }
    }

    // Fallback to old behavior if ResourcePaths didn't resolve
    if (resolvedPath.isEmpty()) {
        resolvedPath = QCoreApplication::applicationDirPath() + "/" + filePath;
    }
    return resolvedPath;
}

QString IconRegistry::loadSVGFromFile(const QString& filePath) const {
    const QString resolvedPath = resolveSVGPath(filePath);

    QFile file(resolvedPath);

    if (!file.exists()) {
        Logger::getInstance().warn("IconRegistry: Icon file not found: {}", resolvedPath.toStdString());
        return QString();
    }

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        Logger::getInstance().error("IconRegistry: Failed to open icon file: {}", filePath.toStdString());
        return QString();
    }

    QTextStream stream(&file);
    QString content = stream.readAll();
    file.close();

    return content;
}

QString IconRegistry::replaceColorPlaceholders(const QString& svgContent,
                                                const QColor& primary,
                                                const QColor& secondary) const {
    QString result = svgContent;

    // Count placeholders before replacement for diagnostic
    int primaryCount = result.count("{COLOR_PRIMARY}");
    int secondaryCount = result.count("{COLOR_SECONDARY}");

    result.replace("{COLOR_PRIMARY}", primary.name());
    result.replace("{COLOR_SECONDARY}", secondary.name());

    // Log replacement details for first 5 icons
    static int logCount = 0;
    if (logCount < LOGGED_REPLACEMENTS && (primaryCount > 0 || secondaryCount > 0)) {
        Logger::getInstance().info("IconRegistry: SVG color replacement - {} PRIMARY -> {}, {} SECONDARY -> {} (lightness: primary={}, secondary={})",
            primaryCount, primary.name().toStdString(),
            secondaryCount, secondary.name().toStdString(),
            primary.lightness(), secondary.lightness());
        ++logCount;
    }

    return result;
}

QPixmap IconRegistry::renderSVGToPixmap(const QString& svgContent, int size) const {
    QSvgRenderer renderer(svgContent.toUtf8());

    if (!renderer.isValid()) {
        Logger::getInstance().error("IconRegistry: Failed to parse SVG (invalid XML)");
        return QPixmap();
    }

    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    renderer.render(&painter);

    return pixmap;
}

QIcon IconRegistry::createIconFromSVG(const QString& svgContent) const {
    // Create QIcon by pre-rendering SVG at multiple common sizes
    // This provides crisp icons at any size Qt might request
    // Common icon sizes: 16 (menu/tree), 20 (button/panel), 24 (toolbar), 32 (dialog), 48/64/128 (hi-dpi)
    static const int sizes[] = {16, 20, 24, 32, 48, 64, 128};

    QIcon icon;
    QSvgRenderer renderer(svgContent.toUtf8());

    if (!renderer.isValid()) {
        Logger::getInstance().error("IconRegistry: Failed to parse SVG for QIcon creation (invalid XML)");
        return QIcon();
    }

    // Pre-render at all common sizes
    for (const int size : sizes) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        renderer.render(&painter);
        painter.end();

        if (!pixmap.isNull()) {
            icon.addPixmap(pixmap, QIcon::Normal, QIcon::Off);
        }
    }

    return icon;
}

// ============================================================================
// Internal Helpers - Color Resolution
// ============================================================================

QColor IconRegistry::getEffectivePrimaryColor(const QString& actionId) const {
    const IconDescriptor* desc = getIconDescriptor(actionId);
    if (desc != nullptr && desc->primaryOverride.has_value()) {
        // Per-icon override
        return *desc->primaryOverride;
    }

    // Fallback to theme color
    return m_theme.primaryColor;
}

QColor IconRegistry::getEffectiveSecondaryColor(const QString& actionId) const {
    const IconDescriptor* desc = getIconDescriptor(actionId);
    if (desc != nullptr && desc->secondaryOverride.has_value()) {
        // Per-icon override
        return *desc->secondaryOverride;
    }

    // Fallback to theme color
    return m_theme.secondaryColor;
}

// ============================================================================
// Internal Helpers - Caching
// ============================================================================

QString IconRegistry::constructCacheKey(const QString& actionId,
                                        const QString& theme,
                                        const QColor& primary,
                                        const QColor& secondary) const {
    // Cache key without size - QIcon is resolution-independent and works at any size
    return QString("%1_%2_%3_%4")
        .arg(actionId)
        .arg(theme)
        .arg(primary.name())
        .arg(secondary.name());
}

void IconRegistry::clearCachePattern(const QString& pattern) {
    // Remove all cache entries matching pattern (e.g., "file.save_*")
    auto it = m_iconCache.begin();
    while (it != m_iconCache.end()) {
        if (it->first.startsWith(pattern)) {
            it = m_iconCache.erase(it);
        } else {
            ++it;
        }
    }

    Logger::getInstance().debug("IconRegistry: Cleared cache entries matching '{}'", pattern.toStdString());
}

void IconRegistry::clearCache() {
    size_t count = m_iconCache.size();
    m_iconCache.clear();
    Logger::getInstance().debug("IconRegistry: Cleared entire cache ({} entries)", count);
}

// ============================================================================
// Settings Persistence
// ============================================================================

void IconRegistry::saveToSettings() {
    auto& settings = SettingsManager::getInstance();

    // Icon colors are not saved here: they belong to the theme (ThemeManager stores
    // them per theme as icons.themes.<name>.*)

    // Save sizes
    settings.set("icons/sizes/toolbar", m_sizes.toolbar);
    settings.set("icons/sizes/menu", m_sizes.menu);
    settings.set("icons/sizes/panel", m_sizes.panel);
    settings.set("icons/sizes/dialog", m_sizes.dialog);
    settings.set("icons/sizes/treeView", m_sizes.treeView);
    settings.set("icons/sizes/tabBar", m_sizes.tabBar);
    settings.set("icons/sizes/statusBar", m_sizes.statusBar);
    settings.set("icons/sizes/button", m_sizes.button);
    settings.set("icons/sizes/comboBox", m_sizes.comboBox);

    // Save per-icon customizations
    // First, clear all existing custom settings
    // (SettingsManager doesn't have removeGroup, so we manually track and remove)

    for (const auto& pair : m_icons) {
        const QString& actionId = pair.first;
        const IconDescriptor& desc = pair.second;

        const QString customPrefix = QString("icons/custom/%1/").arg(actionId);

        if (desc.userSVGPath.has_value()) {
            settings.set((customPrefix + "svg_path").toStdString(), desc.userSVGPath->toStdString());
        } else {
            settings.removeKey((customPrefix + "svg_path").toStdString());
        }

        if (desc.primaryOverride.has_value()) {
            settings.set((customPrefix + "primary_color").toStdString(), desc.primaryOverride->name().toStdString());
        } else {
            settings.removeKey((customPrefix + "primary_color").toStdString());
        }

        if (desc.secondaryOverride.has_value()) {
            settings.set((customPrefix + "secondary_color").toStdString(), desc.secondaryOverride->name().toStdString());
        } else {
            settings.removeKey((customPrefix + "secondary_color").toStdString());
        }
    }

    Logger::getInstance().debug("IconRegistry: Settings saved");
}

void IconRegistry::loadFromSettings() {
    auto& settings = SettingsManager::getInstance();

    // Icon colors come from the current theme (ArtProvider::initialize)

    // Load sizes (with defaults if missing)
    m_sizes.toolbar = settings.get<int>("icons/sizes/toolbar");
    m_sizes.menu = settings.get<int>("icons/sizes/menu");
    m_sizes.panel = settings.get<int>("icons/sizes/panel");
    m_sizes.dialog = settings.get<int>("icons/sizes/dialog");
    m_sizes.treeView = settings.get<int>("icons/sizes/treeView");
    m_sizes.tabBar = settings.get<int>("icons/sizes/tabBar");
    m_sizes.statusBar = settings.get<int>("icons/sizes/statusBar");
    m_sizes.button = settings.get<int>("icons/sizes/button");
    m_sizes.comboBox = settings.get<int>("icons/sizes/comboBox");

    // Load per-icon customizations
    // Note: This requires iterating over all registered icons and checking for custom keys
    // For now, we defer this to after icons are registered (called in initialize())

    Logger::getInstance().debug("IconRegistry: Settings loaded (sizes={}x{}x{}x{})",
        m_sizes.toolbar, m_sizes.menu, m_sizes.panel, m_sizes.dialog);
}

// ============================================================================
// Theme Changed Slot
// ============================================================================

void IconRegistry::onThemeChanged(const Theme& theme) {
    Logger::getInstance().info("IconRegistry::onThemeChanged - Received theme '{}' from ThemeManager",
        theme.name);
    Logger::getInstance().info("IconRegistry::onThemeChanged - BEFORE: m_theme.primaryColor={}, m_theme.secondaryColor={}",
        m_theme.primaryColor.name().toStdString(), m_theme.secondaryColor.name().toStdString());
    Logger::getInstance().info("IconRegistry::onThemeChanged - FROM THEME: colors.primary={}, colors.secondary={}",
        theme.colors.primary.name().toStdString(), theme.colors.secondary.name().toStdString());

    // Update icon colors from new theme
    m_theme.primaryColor = theme.colors.primary;
    m_theme.secondaryColor = theme.colors.secondary;
    m_theme.name = QString::fromStdString(theme.name);

    // Clear cache (all icons need re-render with new colors)
    clearCache();

    Logger::getInstance().info("IconRegistry::onThemeChanged - AFTER: m_theme.primaryColor={}, m_theme.secondaryColor={}",
        m_theme.primaryColor.name().toStdString(), m_theme.secondaryColor.name().toStdString());

    // DIAGNOSTIC: Check if Dark theme has correct colors
    if (theme.name == "Dark" && m_theme.primaryColor.lightness() < MIN_DARK_THEME_LIGHTNESS) {
        Logger::getInstance().warn("IconRegistry: Dark theme has LOW LIGHTNESS primary ({}) - icons may be invisible!",
            m_theme.primaryColor.name().toStdString());
    }
}

}  // namespace kalahari::core
