// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file art_provider.cpp
/// @brief Implementation of ArtProvider - Central Visual Resource Manager

#include "kalahari/core/art_provider.h"

#include "kalahari/core/icon_registry.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/resource_paths.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"

#include <QFileInfo>
#include <QSize>

#include <array>
#include <string>

namespace kalahari::core {

namespace {

/// The log shows the colors of the first so many pictures of icons asked for
constexpr int LOGGED_PIXMAPS = 5;

/// The size an icon in its own colors is made at: the icon scales to the size it is shown at
constexpr int THEMED_ICON_SIZE = 32;

}  // namespace

// ============================================================================
// Singleton Instance
// ============================================================================

ArtProvider& ArtProvider::getInstance() {
    static ArtProvider instance;
    return instance;
}

// ============================================================================
// Constructor
// ============================================================================

ArtProvider::ArtProvider()
    : QObject(nullptr)
    , m_iconTheme("twotone")
{
}

// ============================================================================
// Initialization
// ============================================================================

void ArtProvider::initialize() {
    Logger::getInstance().info("ArtProvider: Initializing central visual resource manager...");

    // Load icon theme from settings
    auto& settings = SettingsManager::getInstance();
    m_iconTheme = QString::fromStdString(
        settings.get<std::string>("appearance.iconTheme")
    );

    // CRITICAL: Synchronize IconRegistry colors from ThemeManager BEFORE any icons are loaded
    // This ensures toolbars/menus get correct colors at startup
    const Theme& currentTheme = ThemeManager::getInstance().getCurrentTheme();
    IconRegistry::getInstance().setThemeColors(
        currentTheme.colors.primary,
        currentTheme.colors.secondary,
        QString::fromStdString(currentTheme.name)
    );
    Logger::getInstance().info("ArtProvider: Synchronized IconRegistry colors from ThemeManager (primary={}, secondary={})",
        currentTheme.colors.primary.name().toStdString(),
        currentTheme.colors.secondary.name().toStdString());

    // Connect to ThemeManager for automatic updates.
    // Qt::UniqueConnection keeps initialize() idempotent: reset() (test-only)
    // may call initialize() repeatedly without accumulating duplicate connections.
    //
    // This is the ONLY themeChanged connection in the icon stack: onThemeChanged()
    // drives IconRegistry itself, in a guaranteed order. IconRegistry must not be
    // connected to themeChanged separately -- two independent connections would run
    // in registration order, which is exactly the defect described there.
    connect(&ThemeManager::getInstance(), &ThemeManager::themeChanged,
            this, &ArtProvider::onThemeChanged, Qt::UniqueConnection);

    Logger::getInstance().info("ArtProvider: Initialized (iconTheme={})",
        m_iconTheme.toStdString());
}

// ============================================================================
// Reset (test-only)
// ============================================================================

void ArtProvider::reset() {
    // FOR TESTING ONLY. Return to a deterministic baseline between tests.
    //
    // Stop tracking any managed actions. We deliberately do NOT delete them:
    // they are owned by their parent QObjects (menus/toolbars). Clearing the
    // set only drops our tracking so a subsequent theme change cannot touch a
    // dangling pointer.
    m_managedActions.clear();

    // Drop plugin-registered genre mappings.
    m_customGenreMappings.clear();

    // Reset batch-mode bookkeeping.
    m_batchMode = false;
    m_pendingChanges = false;

    // Re-run initialization to restore icon theme and IconRegistry color sync.
    // No resourcesChanged() is emitted here, so this is safe between tests.
    initialize();
}

// ============================================================================
// Action Factory
// ============================================================================

QAction* ArtProvider::createAction(const QString& cmdId,
                                    const QString& text,
                                    QObject* parent,
                                    IconContext context)
{
    auto* action = new QAction(text, parent);

    // Store cmdId and context in action's data for refresh
    QVariantMap data;
    data["cmdId"] = cmdId;
    data["context"] = static_cast<int>(context);
    action->setData(data);

    // Set initial icon
    action->setIcon(getIcon(cmdId, context));

    // Connect to resourcesChanged for auto-update
    connect(this, &ArtProvider::resourcesChanged, action, [this, action]() {
        refreshAction(action);
    });

    // Track managed action
    m_managedActions.insert(action);

    // Remove from tracking when destroyed
    connect(action, &QObject::destroyed, this, [this, action]() {
        m_managedActions.remove(action);
    });

    Logger::getInstance().debug("ArtProvider: Created action '{}' ({})",
        cmdId.toStdString(), text.toStdString());

    return action;
}

// ============================================================================
// Direct Icon Access
// ============================================================================

QIcon ArtProvider::getIcon(const QString& cmdId, IconContext context) {
    const int size = getIconSize(context);
    return IconRegistry::getInstance().getIcon(cmdId, m_iconTheme, size);
}

QIcon ArtProvider::getPackageIcon(const QString& iconId, const PackageCard* card,
                                   IconContext context) {
    IconRegistry& registry = IconRegistry::getInstance();
    if (registry.hasIcon(iconId)) {
        return getIcon(iconId, context);
    }
    const QString file = card != nullptr ? card->iconFile(iconId, m_iconTheme) : QString();
    return file.isEmpty() ? QIcon() : registry.getIconFromFile(file);
}

QPixmap ArtProvider::getPixmap(const QString& cmdId, int size) {
    // DIAGNOSTIC: Log theme colors for debugging icon color issues
    const Theme& theme = ThemeManager::getInstance().getCurrentTheme();
    static int logCount = 0;
    if (logCount < LOGGED_PIXMAPS) {
        Logger::getInstance().info("ArtProvider::getPixmap '{}' size={} | ThemeManager: primary={}, secondary={} | IconRegistry: primary={}, secondary={}",
            cmdId.toStdString(), size,
            theme.colors.primary.name().toStdString(),
            theme.colors.secondary.name().toStdString(),
            IconRegistry::getInstance().getThemeConfig().primaryColor.name().toStdString(),
            IconRegistry::getInstance().getThemeConfig().secondaryColor.name().toStdString());
        ++logCount;
    }

    const QIcon icon = IconRegistry::getInstance().getIcon(cmdId, m_iconTheme, size);
    QPixmap pixmap = icon.pixmap(size, size);

    if (pixmap.isNull()) {
        Logger::getInstance().warn("ArtProvider::getPixmap - null pixmap for '{}' at size {}",
            cmdId.toStdString(), size);
    }

    return pixmap;
}

QIcon ArtProvider::getThemedIcon(const QString& cmdId,
                                  const QColor& primary,
                                  const QColor& secondary) {
    const Theme& theme = ThemeManager::getInstance().getCurrentTheme();

    // Use provided colors or fall back to theme defaults
    const QColor effectivePrimary = primary.isValid() ? primary : theme.colors.primary;
    const QColor effectiveSecondary = secondary.isValid() ? secondary : theme.colors.secondary;

    // Use IconRegistry's getIconWithColors method
    return IconRegistry::getInstance().getIconWithColors(
        cmdId, m_iconTheme, THEMED_ICON_SIZE, effectivePrimary, effectiveSecondary);
}

QIcon ArtProvider::getApplicationIcon() {
    // The sizes scripts/make_app_icons.py makes, each drawn for its size
    static constexpr std::array APPLICATION_ICON_SIZES{16, 24, 32, 48, 64, 128, 256, 512};

    QIcon icon;
    const QString resourcesDir = ResourcePaths::getInstance().getResourcesDir();
    if (resourcesDir.isEmpty()) {
        return icon;
    }
    for (const int size : APPLICATION_ICON_SIZES) {
        const QString file =
            QStringLiteral("%1/images/app_icon/kalahari_%2.png").arg(resourcesDir).arg(size);
        if (QFileInfo::exists(file)) {
            icon.addFile(file, QSize(size, size));
        }
    }
    if (icon.isNull()) {
        Logger::getInstance().warn("ArtProvider: no icon of the program in {}/images/app_icon",
                                   resourcesDir.toStdString());
    }
    return icon;
}

QPixmap ArtProvider::getPreviewPixmap(const QString& cmdId,
                                       int logicalSize,
                                       qreal devicePixelRatio,
                                       const QString& iconThemeOverride)
{
    const QString theme = iconThemeOverride.isEmpty() ? m_iconTheme : iconThemeOverride;
    const int physicalSize = static_cast<int>(logicalSize * devicePixelRatio);

    // Get icon at physical size
    const QIcon icon = IconRegistry::getInstance().getIcon(cmdId, theme, physicalSize);
    QPixmap pixmap = icon.pixmap(physicalSize, physicalSize);

    // Set device pixel ratio for HiDPI display
    pixmap.setDevicePixelRatio(devicePixelRatio);

    return pixmap;
}

// ============================================================================
// Theme Information
// ============================================================================

QString ArtProvider::getIconTheme() const {
    return m_iconTheme;
}

// The getters are called on the instance, as CLAUDE.md asks
// (ArtProvider::getInstance().getPrimaryColor()), like the setters of the same values below
// (docs/QUALITY_GATE.md)
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
QColor ArtProvider::getPrimaryColor() const {
    return IconRegistry::getInstance().getThemeConfig().primaryColor;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
QColor ArtProvider::getSecondaryColor() const {
    return IconRegistry::getInstance().getThemeConfig().secondaryColor;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
QString ArtProvider::getThemeName() const {
    return IconRegistry::getInstance().getThemeConfig().name;
}

// ============================================================================
// Size Configuration
// ============================================================================

// Called on the instance like the other getters (above)
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
int ArtProvider::getIconSize(IconContext context) const {
    const auto& sizes = IconRegistry::getInstance().getSizes();

    switch (context) {
        case IconContext::Toolbar:   return sizes.toolbar;
        case IconContext::Menu:      return sizes.menu;
        case IconContext::TreeView:  return sizes.treeView;
        case IconContext::TabBar:    return sizes.tabBar;
        case IconContext::StatusBar: return sizes.statusBar;
        case IconContext::Button:    return sizes.button;
        case IconContext::Panel:     return sizes.panel;
        case IconContext::Dialog:    return sizes.dialog;
        case IconContext::ComboBox:  return sizes.comboBox;
        default:                     return sizes.toolbar;
    }
}

void ArtProvider::setIconSize(IconContext context, int size) {
    auto sizes = IconRegistry::getInstance().getSizes();

    switch (context) {
        case IconContext::Toolbar:   sizes.toolbar = size; break;
        case IconContext::Menu:      sizes.menu = size; break;
        case IconContext::TreeView:  sizes.treeView = size; break;
        case IconContext::TabBar:    sizes.tabBar = size; break;
        case IconContext::StatusBar: sizes.statusBar = size; break;
        case IconContext::Button:    sizes.button = size; break;
        case IconContext::Panel:     sizes.panel = size; break;
        case IconContext::Dialog:    sizes.dialog = size; break;
        case IconContext::ComboBox:  sizes.comboBox = size; break;
    }

    IconRegistry::getInstance().setSizes(sizes);

    Logger::getInstance().info("ArtProvider: Icon size changed for context {} to {}px",
        static_cast<int>(context), size);

    emitResourcesChanged();
}

// ============================================================================
// Theme Configuration
// ============================================================================

void ArtProvider::setIconTheme(const QString& theme) {
    if (m_iconTheme == theme) {
        return;
    }

    m_iconTheme = theme;

    // Save to settings
    auto& settings = SettingsManager::getInstance();
    settings.set("appearance.iconTheme", theme.toStdString());

    Logger::getInstance().info("ArtProvider: Icon theme changed to '{}'",
        theme.toStdString());

    emitResourcesChanged();
}

void ArtProvider::setPrimaryColor(const QColor& color) {
    auto& registry = IconRegistry::getInstance();
    auto config = registry.getThemeConfig();

    if (config.primaryColor == color) {
        return;
    }

    registry.setThemeColors(color, config.secondaryColor, config.name);

    Logger::getInstance().info("ArtProvider: Primary color changed to {}",
        color.name().toStdString());

    emitResourcesChanged();
}

void ArtProvider::setSecondaryColor(const QColor& color) {
    auto& registry = IconRegistry::getInstance();
    auto config = registry.getThemeConfig();

    if (config.secondaryColor == color) {
        return;
    }

    registry.setThemeColors(config.primaryColor, color, config.name);

    Logger::getInstance().info("ArtProvider: Secondary color changed to {}",
        color.name().toStdString());

    emitResourcesChanged();
}

// ============================================================================
// Theme Changed Slot
// ============================================================================

void ArtProvider::onThemeChanged() {
    Logger::getInstance().info("ArtProvider: Theme changed, refreshing all icons...");

    // Order is load-bearing: IconRegistry must adopt the new colors and drop its
    // cache BEFORE any managed action refreshes. emitResourcesChanged() makes every
    // managed QAction re-request its icon; if the registry still held the previous
    // theme's colors and a warm cache, those requests would hit the cache and
    // re-apply stale-coloured icons, with nothing left to re-trigger them.
    //
    // ThemeManager emits themeChanged(m_currentTheme) only after committing the new
    // theme, so getCurrentTheme() here is the theme that was just applied.
    IconRegistry::getInstance().onThemeChanged(ThemeManager::getInstance().getCurrentTheme());

    emitResourcesChanged();
}

// ============================================================================
// Batch Mode
// ============================================================================

void ArtProvider::beginBatchUpdate() {
    m_batchMode = true;
    m_pendingChanges = false;
    Logger::getInstance().debug("ArtProvider: Batch update mode started");
}

void ArtProvider::endBatchUpdate() {
    m_batchMode = false;
    if (m_pendingChanges) {
        Logger::getInstance().debug("ArtProvider: Batch update ended, emitting resourcesChanged");
        m_pendingChanges = false;
        emit resourcesChanged();
    } else {
        Logger::getInstance().debug("ArtProvider: Batch update ended, no changes pending");
    }
}

void ArtProvider::emitResourcesChanged() {
    if (m_batchMode) {
        m_pendingChanges = true;
        Logger::getInstance().debug("ArtProvider: Change deferred (batch mode active)");
    } else {
        emit resourcesChanged();
    }
}

// ============================================================================
// Genre to Icon Mapping
// ============================================================================

QString ArtProvider::getGenreIconId(const QString& genre) const {
    // Normalize genre to lowercase for comparison
    const QString g = genre.toLower().trimmed();

    // 1. Check custom mappings first (from plugins)
    if (m_customGenreMappings.contains(g)) {
        return m_customGenreMappings.value(g);
    }

    // 2. Built-in mappings

    // Fiction / Novel (default)
    if (g == "fiction" || g == "novel" || g.isEmpty()) {
        return QStringLiteral("template.novel");
    }

    // Short Stories
    if (g == "shortstories" || g == "short_stories" || g == "stories" ||
        g == "short stories" || g == "anthology") {
        return QStringLiteral("template.shortStories");
    }

    // Non-fiction
    if (g == "nonfiction" || g == "non-fiction" || g == "non_fiction" ||
        g == "essay" || g == "memoir" || g == "biography" || g == "reference") {
        return QStringLiteral("template.nonfiction");
    }

    // Screenplay
    if (g == "screenplay" || g == "script" || g == "play" ||
        g == "theater" || g == "theatre" || g == "drama") {
        return QStringLiteral("template.screenplay");
    }

    // Poetry
    if (g == "poetry" || g == "poems" || g == "verse" || g == "haiku") {
        return QStringLiteral("template.poetry");
    }

    // Default fallback - novel/fiction icon
    Logger::getInstance().debug("ArtProvider: Unknown genre '{}', using default icon",
                                genre.toStdString());
    return QStringLiteral("template.novel");
}

void ArtProvider::registerGenreIcon(const QString& genre, const QString& iconId) {
    const QString g = genre.toLower().trimmed();
    if (g.isEmpty()) {
        Logger::getInstance().warn("ArtProvider: Cannot register empty genre");
        return;
    }

    m_customGenreMappings[g] = iconId;
    Logger::getInstance().info("ArtProvider: Registered genre '{}' -> icon '{}'",
                               g.toStdString(), iconId.toStdString());
}

void ArtProvider::unregisterGenreIcon(const QString& genre) {
    const QString g = genre.toLower().trimmed();
    if (m_customGenreMappings.remove(g) > 0) {
        Logger::getInstance().info("ArtProvider: Unregistered genre '{}'", g.toStdString());
    }
}

QMap<QString, QString> ArtProvider::getGenreMappings() const {
    // Start with built-in mappings
    QMap<QString, QString> result;

    // Built-in (hardcoded for documentation purposes)
    result["fiction"] = "template.novel";
    result["novel"] = "template.novel";
    result["shortstories"] = "template.shortStories";
    result["stories"] = "template.shortStories";
    result["anthology"] = "template.shortStories";
    result["nonfiction"] = "template.nonfiction";
    result["non-fiction"] = "template.nonfiction";
    result["essay"] = "template.nonfiction";
    result["memoir"] = "template.nonfiction";
    result["biography"] = "template.nonfiction";
    result["screenplay"] = "template.screenplay";
    result["script"] = "template.screenplay";
    result["play"] = "template.screenplay";
    result["drama"] = "template.screenplay";
    result["poetry"] = "template.poetry";
    result["poems"] = "template.poetry";
    result["verse"] = "template.poetry";
    result["haiku"] = "template.poetry";

    // Override with custom mappings (plugins take priority)
    for (auto it = m_customGenreMappings.constBegin(); it != m_customGenreMappings.constEnd(); ++it) {
        result[it.key()] = it.value();
    }

    return result;
}

// ============================================================================
// Internal Helpers
// ============================================================================

void ArtProvider::refreshAction(QAction* action) {
    if (action == nullptr) {
        return;
    }

    const QVariantMap data = action->data().toMap();
    const QString cmdId = data.value("cmdId").toString();
    const IconContext context = static_cast<IconContext>(data.value("context").toInt());

    if (cmdId.isEmpty()) {
        return;
    }

    const QIcon newIcon = getIcon(cmdId, context);
    action->setIcon(newIcon);

    Logger::getInstance().debug("ArtProvider: Refreshed action '{}'", cmdId.toStdString());
}

} // namespace kalahari::core
