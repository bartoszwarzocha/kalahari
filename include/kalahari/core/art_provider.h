// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file art_provider.h
/// @brief Central Visual Resource Manager for Kalahari application
///
/// ArtProvider is the single source of truth for all visual resources:
/// - Icons (via IconRegistry delegation)
/// - Theme colors (via ThemeManager delegation)
/// - Icon sizes for different contexts
/// - Self-updating QAction factory
///
/// Components use ArtProvider instead of directly accessing IconRegistry/ThemeManager.
/// This provides clean separation and automatic icon refresh on theme/size changes.
///
/// OpenSpec #00026: Centralized Icon Management System

#ifndef KALAHARI_CORE_ART_PROVIDER_H
#define KALAHARI_CORE_ART_PROVIDER_H

#include <QAction>
#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QString>

namespace kalahari::core {

struct PackageCard;

// ============================================================================
// IconContext - Context for icon sizing
// ============================================================================

/// @brief Icon context determines size based on UI location
enum class IconContext {
    Toolbar,    ///< 24px default - toolbar buttons
    Menu,       ///< 16px default - menu items
    TreeView,   ///< 20px default - Navigator, file trees, outlines
    TabBar,     ///< 16px default - notebook tabs, central tab bar
    StatusBar,  ///< 16px default - status bar indicators
    Button,     ///< 20px default - QPushButton with icon
    Panel,      ///< 20px default - panel captions (Log, Search, etc.)
    Dialog,     ///< 32px default - dialog icons (About, Error, etc.)
    ComboBox    ///< 16px default - ComboBox item icons
};

// ============================================================================
// ArtProvider - Central Visual Resource Manager (Singleton)
// ============================================================================

/// @brief Central point for all visual resources in Kalahari
///
/// Provides unified API for icons, colors, and sizes. Components create actions
/// via createAction() which auto-update when theme/size changes.
///
/// Example usage:
/// @code
/// // In ToolbarManager - ZERO refresh logic needed
/// auto& art = ArtProvider::getInstance();
/// m_toolbar->addAction(art.createAction("file.new", tr("New"), this));
/// m_toolbar->addAction(art.createAction("file.save", tr("Save"), this));
/// // Actions auto-update on theme/size change!
///
/// // Direct icon access (for special cases)
/// QIcon icon = art.getIcon("file.save", IconContext::Toolbar);
/// @endcode
class ArtProvider final : public QObject {
    Q_OBJECT

public:
    /// @brief Get singleton instance
    static ArtProvider& getInstance();

    // Prevent copy and move (singleton)
    ArtProvider(const ArtProvider&) = delete;
    ArtProvider& operator=(const ArtProvider&) = delete;
    ArtProvider(ArtProvider&&) = delete;
    ArtProvider& operator=(ArtProvider&&) = delete;

    /// @brief Initialize ArtProvider (call once at startup)
    /// @note Must be called after IconRegistry::initialize() and ThemeManager setup
    void initialize();

    /// @brief Reset ArtProvider to a deterministic baseline
    /// @note FOR TESTING ONLY. Mirrors the TrustedKeys::clear() /
    ///       CommandRegistry::clear() test-only precedent (a plain public method,
    ///       no friend required). Main-thread only.
    ///
    /// Clears the mutable state this singleton accumulates (custom genre
    /// mappings, tracked actions, batch-mode flags) and re-runs initialize().
    /// It does NOT delete the tracked QActions (they are owned by their parents)
    /// and does NOT emit resourcesChanged(), so it is safe to call between tests.
    void reset();

    // ========================================================================
    // Action Factory (self-updating QAction)
    // ========================================================================

    /// @brief Create self-updating QAction
    /// @param cmdId Command ID (e.g., "file.new", "edit.copy")
    /// @param text Action text (label)
    /// @param parent Parent QObject (usually QMenu or QToolBar)
    /// @param context Icon context for sizing (default: Toolbar)
    /// @return QAction with icon, connected to resourcesChanged() for auto-update
    ///
    /// The returned action automatically updates its icon when:
    /// - Theme changes (colors update)
    /// - Icon theme changes (twotone/filled/outlined/rounded)
    /// - Icon size changes for the context
    QAction* createAction(const QString& cmdId,
                          const QString& text,
                          QObject* parent,
                          IconContext context = IconContext::Toolbar);

    // ========================================================================
    // Direct Icon Access
    // ========================================================================

    /// @brief Get icon for command ID with context-appropriate size
    /// @param cmdId Command ID (e.g., "file.save")
    /// @param context Icon context for sizing
    /// @return QIcon with current theme colors applied
    QIcon getIcon(const QString& cmdId, IconContext context = IconContext::Toolbar);

    /// @brief Icon @p iconId of a book type package, as getIcon() gives it; where the program
    /// has no icon of this id, the SVG file of it on @p card, a book's card of the package
    /// (PackageCard), in the current icon theme
    /// @param card The card, or nullptr for none
    /// @return The icon; an empty QIcon when neither the program nor the card has it
    QIcon getPackageIcon(const QString& iconId, const PackageCard* card,
                         IconContext context = IconContext::Toolbar);

    /// @brief Get pixmap for command ID with specific size
    /// @param cmdId Command ID
    /// @param size Icon size in pixels
    /// @return QPixmap with current theme colors applied
    QPixmap getPixmap(const QString& cmdId, int size);

    /// @brief Get icon with custom colors (or theme defaults if not specified)
    /// @param cmdId Action ID for the icon
    /// @param primary Primary color (optional, uses theme primary if invalid/not set)
    /// @param secondary Secondary color (optional, uses theme secondary if invalid/not set)
    /// @return QIcon that renders at any size from SVG
    QIcon getThemedIcon(const QString& cmdId,
                        const QColor& primary = QColor(),
                        const QColor& secondary = QColor());

    /// @brief The icon of the program (its logo): the windows, the taskbar and the Dock show it
    /// @return The sizes of resources/images/app_icon (kalahari_<N>.png, made by
    ///         scripts/make_app_icons.py); an empty QIcon when the resources are not found
    [[nodiscard]] static QIcon getApplicationIcon();

    /// @brief Get template icon ID for a book genre
    /// @param genre Genre string from .klh file (e.g., "fiction", "poetry", "nonfiction")
    /// @return Icon action ID (e.g., "template.novel", "template.poetry")
    /// @note This mapping is extensible - plugins can register custom genres
    ///
    /// Built-in mappings:
    /// - fiction, novel → template.novel
    /// - shortstories, short_stories, stories → template.shortStories
    /// - nonfiction, non-fiction, essay → template.nonfiction
    /// - screenplay, script, play → template.screenplay
    /// - poetry, poems, verse → template.poetry
    /// - (unknown) → template.novel (default fallback)
    [[nodiscard]] QString getGenreIconId(const QString& genre) const;

    /// @brief Register a custom genre-to-icon mapping (for plugins)
    /// @param genre Genre string (will be normalized to lowercase)
    /// @param iconId Icon action ID (must be already registered in IconRegistry)
    /// @note Plugins should call this during initialization
    /// @example registerGenreIcon("gamebook", "template.gamebook");
    void registerGenreIcon(const QString& genre, const QString& iconId);

    /// @brief Unregister a custom genre mapping (for plugin unload)
    /// @param genre Genre string to unregister
    void unregisterGenreIcon(const QString& genre);

    /// @brief Get all registered genre mappings (for debugging/UI)
    /// @return Map of genre → iconId (includes both built-in and custom)
    [[nodiscard]] QMap<QString, QString> getGenreMappings() const;

    /// @brief Get HiDPI-aware pixmap for preview (Settings Dialog)
    /// @param cmdId Command ID
    /// @param logicalSize Logical size (display size)
    /// @param devicePixelRatio Device pixel ratio for HiDPI
    /// @param iconThemeOverride Optional icon theme to preview (default: current)
    /// @return QPixmap rendered at physical size with correct devicePixelRatio
    QPixmap getPreviewPixmap(const QString& cmdId,
                             int logicalSize,
                             qreal devicePixelRatio,
                             const QString& iconThemeOverride = QString());

    // ========================================================================
    // Theme Information
    // ========================================================================

    /// @brief Get current icon theme (twotone/filled/outlined/rounded)
    [[nodiscard]] QString getIconTheme() const;

    /// @brief Get current primary icon color
    [[nodiscard]] QColor getPrimaryColor() const;

    /// @brief Get current secondary icon color
    [[nodiscard]] QColor getSecondaryColor() const;

    /// @brief Get current theme name (Light/Dark/Custom)
    [[nodiscard]] QString getThemeName() const;

    // ========================================================================
    // Size Configuration
    // ========================================================================

    /// @brief Get icon size for context
    [[nodiscard]] int getIconSize(IconContext context) const;

    /// @brief Set icon size for context
    /// @note Emits resourcesChanged() signal
    void setIconSize(IconContext context, int size);

    // ========================================================================
    // Theme Configuration
    // ========================================================================

    /// @brief Set icon theme (twotone/filled/outlined/rounded)
    /// @note Emits resourcesChanged() signal
    void setIconTheme(const QString& theme);

    /// @brief Set primary icon color
    /// @note Emits resourcesChanged() signal
    void setPrimaryColor(const QColor& color);

    /// @brief Set secondary icon color
    /// @note Emits resourcesChanged() signal
    void setSecondaryColor(const QColor& color);

    // ========================================================================
    // Batch Mode (for SettingsDialog - prevents multiple refreshes)
    // ========================================================================

    /// @brief Begin batch update mode
    ///
    /// While in batch mode, resourcesChanged() is deferred until endBatchUpdate().
    /// Use this in SettingsDialog when applying multiple changes at once.
    void beginBatchUpdate();

    /// @brief End batch update mode and emit resourcesChanged() if any changes occurred
    void endBatchUpdate();

    /// @brief Check if batch mode is active
    [[nodiscard]] bool isBatchMode() const { return m_batchMode; }

signals:
    /// @brief Emitted when any visual resource changes
    ///
    /// Connected to all managed QActions for automatic icon refresh.
    /// Also emitted when:
    /// - Theme changes (via ThemeManager)
    /// - Icon theme changes (twotone/filled/etc.)
    /// - Icon sizes change
    void resourcesChanged();

public slots:
    /// @brief Handle theme change from ThemeManager
    void onThemeChanged();

private:
    ArtProvider();
    ~ArtProvider() override = default;

    /// @brief Refresh icon for a managed action
    void refreshAction(QAction* action);

    /// @brief Current icon theme (twotone/filled/outlined/rounded)
    QString m_iconTheme;

    /// @brief Set of managed actions (for cleanup when destroyed)
    QSet<QAction*> m_managedActions;

    /// @brief Batch mode flag - when true, resourcesChanged() is deferred
    bool m_batchMode = false;

    /// @brief Flag indicating changes occurred during batch mode
    bool m_pendingChanges = false;

    /// @brief Custom genre-to-icon mappings (from plugins)
    /// Key: normalized genre (lowercase), Value: icon action ID
    QMap<QString, QString> m_customGenreMappings;

    /// @brief Emit resourcesChanged() unless in batch mode
    void emitResourcesChanged();
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_ART_PROVIDER_H
