// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager.h
/// @brief Centralized toolbar management system (Task #00019)
///
/// Manages multiple toolbars with icons, configuration, and state persistence.
///
/// OpenSpec #00026: Refactored to use ArtProvider::createAction() for
/// self-updating icons. Icons now refresh automatically when theme changes.

#ifndef KALAHARI_GUI_TOOLBAR_MANAGER_H
#define KALAHARI_GUI_TOOLBAR_MANAGER_H

#include <QAction>
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QToolBar>

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// Forward declarations for Qt widgets
class QFontComboBox;
class QSpinBox;

namespace kalahari::gui {

// Forward declarations
class CommandRegistry;
class EditorPanel;

/// @brief Centralized toolbar management system
///
/// ToolbarManager creates and manages multiple toolbars, provides visibility
/// control, and persists toolbar state (positions and visibility) across sessions.
///
/// Features:
/// - Multiple toolbars (Quick Actions, Versions and Backups, Edit, Format, Insert, Book,
///   Styles, Views, Tools, Help, File, Panels)
/// - Icon-based toolbar buttons (24x24 icons)
/// - View menu integration (toggle visibility)
/// - State persistence via QSettings
/// - Toolbar movability and floatability
///
/// Example usage:
/// @code
/// ToolbarManager* manager = new ToolbarManager(mainWindow);
/// manager->createToolbars(registry);
/// manager->createViewMenuActions(viewMenu);
/// manager->restoreState();  // Restore from previous session
/// @endcode
class ToolbarManager {
public:
    /// @brief Toolbar configuration descriptor
    struct ToolbarConfig {
        std::string id;                  ///< Unique toolbar ID ("file", "edit")
        std::string label;               ///< Display label, with its access key in the
                                         ///< menus ("&File Toolbar")
        Qt::ToolBarArea defaultArea;     ///< Default dock area (Qt::TopToolBarArea)
        bool defaultVisible;             ///< Default visibility (true)
        std::vector<std::string> commandIds; ///< Command IDs to show in toolbar
    };

    /// @brief Constructor
    /// @param commands The commands of its window
    /// @param mainWindow Parent QMainWindow (toolbar owner)
    explicit ToolbarManager(CommandRegistry& commands, QMainWindow* mainWindow);

    /// @brief Destructor
    ///
    /// ToolbarManager does NOT own toolbars - they are owned by QMainWindow.
    /// Qt parent-child ownership handles cleanup.
    ~ToolbarManager();

    /// @brief The commands of its window, those the toolbars show
    [[nodiscard]] CommandRegistry& commands() const { return m_commands; }

    // Disable copy and move (manager class, single instance per MainWindow)
    ToolbarManager(const ToolbarManager&) = delete;
    ToolbarManager& operator=(const ToolbarManager&) = delete;
    ToolbarManager(ToolbarManager&&) = delete;
    ToolbarManager& operator=(ToolbarManager&&) = delete;

    /// @brief Create all toolbars from configuration
    ///
    /// Creates the built-in toolbars and the user toolbars and adds them to MainWindow.
    /// Each toolbar is configured with commands from CommandRegistry.
    ///
    /// Toolbar structure (built-in toolbars, among others):
    /// - File: New, Open, Save, SaveAs, Close
    /// - Edit: Undo, Redo, [SEP], Cut, Copy, Paste, SelectAll
    /// - Book: NewChapter, NewCharacter, NewLocation, BookProperties
    /// - Views: Continuous, Page Layout, [SEP], Distraction-Free, Focus, Typewriter Scrolling,
    ///   Dark Paper, Text Frame Border, [SEP], Zoom Out, Zoom In, Zoom 100%, Page Width,
    ///   Whole Page
    /// - Panels (id "view"): Dashboard, Navigator, Properties, Paragraph and Styles, Search,
    ///   Assistant, Annotations, Log (shown only with LOG_BUTTON_KEY)
    /// - Tools: Spellcheck, Grammar, Auto-correct, WordCount
    ///
    /// @param registry CommandRegistry to retrieve commands from
    /// @note Must be called after CommandRegistry::registerCommand()
    /// @note Toolbars are movable, floatable, and dockable by default
    void createToolbars(CommandRegistry& registry);

    /// @brief Get toolbar by ID
    ///
    /// @param id Toolbar ID ("file", "edit", "book", "views", "view", "tools", ...)
    /// @return QToolBar pointer or nullptr if not found
    QToolBar* getToolbar(const std::string& id);

    /// @brief Show or hide toolbar
    ///
    /// @param id Toolbar ID
    /// @param visible true to show, false to hide
    /// @note Updates corresponding View menu action if it exists
    void showToolbar(const std::string& id, bool visible);

    /// @brief Check if toolbar is visible
    ///
    /// @param id Toolbar ID
    /// @return true if toolbar is visible, false otherwise
    bool isToolbarVisible(const std::string& id);

    /// @brief Save toolbar state to QSettings
    ///
    /// Saves toolbar visibility for each toolbar.
    /// Qt automatically saves toolbar positions via QMainWindow::saveState().
    ///
    /// @note Called from MainWindow::closeEvent()
    void saveState();

    /// @brief Restore toolbar state from QSettings
    ///
    /// Restores toolbar visibility from previous session.
    /// Qt automatically restores toolbar positions via QMainWindow::restoreState().
    ///
    /// @note Called from MainWindow::showEvent() on first show
    void restoreState();

    /// @brief Create View menu actions for toolbar toggles
    ///
    /// Adds "Toolbars" submenu to View menu with checkable actions
    /// for each toolbar. Actions are synced with toolbar visibility.
    ///
    /// @param viewMenu View menu to add actions to
    /// @note Creates separator before "Toolbars" section
    void createViewMenuActions(QMenu* viewMenu);

    // OpenSpec #00026: refreshIcons() method REMOVED
    // Icon refresh is now automatic via ArtProvider::createAction()
    // which connects each action to ArtProvider::resourcesChanged() signal.

    /// @brief Update toolbar icon sizes from ArtProvider
    ///
    /// Called when icon sizes change in Settings. Updates all toolbars
    /// to use the new icon size from ArtProvider::getIconSize().
    ///
    /// @note Call this from MainWindow when ArtProvider::resourcesChanged() is emitted
    void updateIconSizes();

    // ========================================================================
    // Customization API (OpenSpec #00031)
    // ========================================================================

    /// @brief Get custom toolbar configuration
    /// @param toolbarId Toolbar ID (e.g., "main", "edit", "user_xxx")
    /// @return List of command IDs in toolbar
    [[nodiscard]] QStringList getToolbarCommands(const QString& toolbarId) const;

    /// @brief Set custom toolbar configuration
    /// @param toolbarId Toolbar ID
    /// @param commands List of command IDs (use "_SEPARATOR_" for separators)
    void setToolbarCommands(const QString& toolbarId, const QStringList& commands);

    /// @brief Get list of all toolbar IDs
    /// @return List of toolbar IDs (built-in + user-defined)
    [[nodiscard]] QStringList getToolbarIds() const;

    /// @brief Get toolbar display name
    /// @param toolbarId Toolbar ID
    /// @return User-visible toolbar name
    [[nodiscard]] QString getToolbarName(const QString& toolbarId) const;

    /// @brief Check if toolbar is user-defined
    /// @param toolbarId Toolbar ID
    /// @return true if user-created toolbar
    [[nodiscard]] bool isUserToolbar(const QString& toolbarId) const;

    /// @brief Create new user-defined toolbar
    /// @param name Display name for toolbar
    /// @param commands Initial command IDs
    /// @return Generated toolbar ID
    QString createUserToolbar(const QString& name, const QStringList& commands = {});

    /// @brief Delete user-defined toolbar
    /// @param toolbarId Toolbar ID (must be user toolbar)
    /// @return true if deleted, false if not found or not user toolbar
    bool deleteUserToolbar(const QString& toolbarId);

    /// @brief Rename user-defined toolbar
    /// @param toolbarId Toolbar ID
    /// @param newName New display name
    /// @return true if renamed
    bool renameUserToolbar(const QString& toolbarId, const QString& newName);

    /// @brief Rebuild toolbar from current configuration
    /// @param toolbarId Toolbar ID to rebuild
    void rebuildToolbar(const QString& toolbarId);

    /// @brief Give the buttons of command @p cmdId, on every toolbar, an arrow with a menu
    ///        (QToolButton::MenuButtonPopup): the button gives the command, its arrow opens
    ///        @p menu. The command itself has no menu, so it stays an item of the menu bar.
    ///        The toolbars made later, or made anew, get the arrow too.
    /// @param menu The window's (nullptr: no arrow any more)
    void setButtonMenu(const QString& cmdId, QMenu* menu);

    /// @brief The menu setButtonMenu() gave the buttons of command @p cmdId; none: no arrow
    [[nodiscard]] QMenu* buttonMenu(const QString& cmdId) const;

    /// @brief Reset all toolbars to default configuration
    void resetToDefaults();

    /// @brief Apply default 2-row toolbar layout
    ///
    /// Docks every toolbar at the top of the window again, a floating one too, in 2 rows:
    /// - Row 1: Quick Actions, Versions and Backups, Edit, Format, Insert
    /// - Row 2: Book, Styles, Views, Tools, Help, the hidden File and Panels, then the user
    ///   toolbars
    /// and shows the toolbars shown by default and the user toolbars, hiding the others
    /// (Versions and Backups too while the buttons of the versions are on Quick Actions).
    ///
    /// OpenSpec #00037: Call this after resetToDefaults() or when detecting
    /// that saved layout doesn't match expected multi-row layout; View > Reset Layout calls it
    /// with the panels' reset.
    void applyDefaultLayout();

    /// @brief Load toolbar configurations from SettingsManager
    void loadConfigurations();

    // ========================================================================
    // Context Menu & Locking API (OpenSpec #00031 - Phase E)
    // ========================================================================

    /// @brief Show context menu at position
    /// @param globalPos Global screen position to show menu at
    void showContextMenu(const QPoint& globalPos);

    /// @brief Fill the toolbars' context menu: the toolbars to show or hide, locking their
    /// positions, customizing them and their default configuration
    /// @param menu The menu to add the items to
    void fillContextMenu(QMenu* menu);

    /// @brief Set toolbar positions locked/unlocked
    /// @param locked true to lock (prevent moving), false to unlock
    void setToolbarsLocked(bool locked);

    /// @brief Check if toolbars are locked
    /// @return true if toolbars are locked (cannot be moved)
    [[nodiscard]] bool isToolbarsLocked() const;

    /// @brief Save toolbar configurations to SettingsManager
    void saveConfigurations();

    /// @brief Open Toolbar Manager dialog
    ///
    /// Opens the ToolbarManagerDialog for customizing toolbars.
    /// Used by tools.toolbarManager command callback.
    void openToolbarManagerDialog();

    /// @brief Check if toolbar configuration needs reset
    ///
    /// Checks if the saved toolbar config version is older than current.
    /// Call this BEFORE QMainWindow::restoreState() to determine if
    /// the old window state should be skipped for toolbars.
    ///
    /// @return true if config version changed and reset is needed
    static bool needsConfigReset();

    /// @brief Clear saved window state for toolbars
    ///
    /// Clears the windowState from QSettings so that QMainWindow::restoreState()
    /// won't restore old toolbar positions. Call this when needsConfigReset() returns true.
    static void clearSavedWindowState();

    // ========================================================================
    // Constants for special toolbar items
    // ========================================================================
    static constexpr const char* SEPARATOR_ID = "_SEPARATOR_";
    static constexpr const char* WIDGET_FONT_COMBO_ID = "_WIDGET_FONT_COMBO_";
    static constexpr const char* WIDGET_FONT_SIZE_ID = "_WIDGET_FONT_SIZE_";

    /// The setting that shows the Log button on the Panels toolbar; without it the Panels
    /// toolbar leaves the button out, while its list of commands keeps it
    static constexpr const char* LOG_BUTTON_KEY = "panels.showLogButton";

    /// The setting with the place of the buttons of Save Version and Version History: on the
    /// toolbar Versions and Backups, with Backup Now (VERSION_BUTTONS_OWN_TOOLBAR), or on
    /// Quick Actions, next to Backup Now there (VERSION_BUTTONS_QUICK_ACTIONS). The other
    /// place leaves them out, while its list of commands keeps them; Versions and Backups is
    /// hidden then, also in the menus of the toolbars.
    static constexpr const char* VERSION_BUTTONS_KEY = "editor.versions.buttons";
    static constexpr const char* VERSION_BUTTONS_OWN_TOOLBAR = "ownToolbar";
    static constexpr const char* VERSION_BUTTONS_QUICK_ACTIONS = "quickActions";
    /// Id of the toolbar Versions and Backups
    static constexpr const char* VERSIONS_TOOLBAR_ID = "versions";

private:
    /// @brief Initialize toolbar configurations
    ///
    /// Defines 6 toolbar configurations with command lists.
    void initializeConfigs();

    /// @brief Create single toolbar from configuration
    ///
    /// @param config Toolbar configuration
    /// @param registry CommandRegistry to retrieve commands
    /// @return Created QToolBar
    QToolBar* createToolbar(const ToolbarConfig& config, CommandRegistry& registry);

    /// @brief What every toolbar has, built-in or the user's: movable unless the toolbars are
    /// locked, floatable, the toolbar icon size, icons only, and the toolbars' context menu
    void setUpToolbar(QToolBar* toolbar);

    /// @brief Give the toolbars that the writer customized the commands added to the built-in
    /// toolbars after version @p saved of the changes, once, where the default toolbars have
    /// them
    /// @return Whether a toolbar got a command
    bool addNewCommands(int saved);

    /// @brief Give the toolbars that the writer customized the new order of the commands moved
    /// on the built-in toolbars after version @p saved of the changes, once, in the places the
    /// commands have on them
    /// @return Whether a toolbar changed
    bool moveCommands(int saved);

    /// @brief Add toolbar item (action, separator, or widget) to toolbar
    ///
    /// Shared helper method used by both createToolbar() and rebuildToolbar()
    /// to avoid code duplication.
    ///
    /// @param toolbar Target toolbar to add item to
    /// @param cmdId Command ID or special widget ID (SEPARATOR_ID, WIDGET_FONT_COMBO_ID, etc.)
    /// @param registry CommandRegistry to retrieve command info
    void addToolbarItem(QToolBar* toolbar, const QString& cmdId, CommandRegistry& registry);

    /// @brief Whether toolbar @p toolbarId shows command @p cmdId of its list: all do, but the
    /// Log button of the Panels toolbar without LOG_BUTTON_KEY, and the buttons of the toolbar
    /// Versions and Backups on Quick Actions while that toolbar has them (VERSION_BUTTONS_KEY)
    [[nodiscard]] static bool showsCommand(const QString& toolbarId, const QString& cmdId);

    /// @brief The items of @p commands that toolbar @p toolbarId shows (showsCommand()),
    /// without a separator at either end or next to another one
    [[nodiscard]] static QStringList shownItems(const QString& toolbarId,
                                                const QStringList& commands);

    /// @brief Whether the buttons of the versions are on the toolbar Versions and Backups
    /// (VERSION_BUTTONS_KEY)
    [[nodiscard]] static bool versionsToolbarInUse();

    /// @brief Versions and Backups and its items in the menus shown or hidden as
    /// VERSION_BUTTONS_KEY says, and Quick Actions with the buttons of the versions or without
    /// @param changed The setting has just changed: the toolbar chosen shows; else a hidden
    ///        one stays hidden
    void applyVersionButtons(bool changed);

    /// @brief Versions and Backups right after Quick Actions, in its row: in a layout saved
    /// before it existed, where Qt leaves it at the end of the last row
    void placeVersionsToolbar();

    /// @brief Writing Statistics right before Help, in its row: in a layout saved before it
    /// existed, where Qt leaves it at the end of the last row
    void placeStatsToolbar();

    /// @brief Panels by the right edge of the window, shown: in a layout saved while it was
    /// hidden at the top by default, once (the writer's own place for it is kept after)
    void placePanelsToolbar();

    /// @brief Slot called when View menu toolbar action is toggled
    ///
    /// @param checked New checked state
    /// @note This is connected to View menu actions
    void onViewActionToggled(bool checked);

    QMainWindow* m_mainWindow;  ///< Parent main window
    std::unordered_map<std::string, QToolBar*> m_toolbars;       ///< Toolbars by ID
    std::unordered_map<std::string, ToolbarConfig> m_configs;    ///< Toolbar configs
    std::unordered_map<std::string, QAction*> m_viewActions;     ///< View menu actions
    QMenu* m_toolbarsMenu{nullptr};     ///< View > Toolbars (its texts are translated); none
                                        ///< once it is gone
    QAction* m_managerAction{nullptr};  ///< Toolbar Manager... in it
    QMetaObject::Connection m_toolbarsMenuGone;  ///< Forgets the menu and its items as it goes

    // OpenSpec #00031: Customization support
    QMap<QString, QStringList> m_toolbarCommands;    ///< Toolbar configurations (toolbar ID -> command list)
    QMap<QString, QString> m_userToolbarNames;       ///< User toolbar names (toolbar ID -> display name)
    QMap<QString, QStringList> m_defaultConfigs;     ///< Default configurations for reset

    // OpenSpec #00031 - Phase E: Toolbar locking
    bool m_toolbarsLocked = false;                   ///< Whether toolbar positions are locked

    /// @brief Add View menu action for a user toolbar
    /// @param toolbarId Toolbar ID
    /// @param name Display name for toolbar
    void addViewMenuAction(const QString& toolbarId, const QString& name);

    /// @brief Remove View menu action for a user toolbar
    /// @param toolbarId Toolbar ID
    void removeViewMenuAction(const QString& toolbarId);

    /// @brief The button of @p action on @p toolbar gets the arrow of the menu of @p cmdId
    ///        (setButtonMenu())
    void applyButtonMenu(QToolBar* toolbar, QAction* action, const QString& cmdId) const;

    QMap<QString, QPointer<QMenu>> m_buttonMenus;  ///< Of setButtonMenu(), by command

    // Format toolbar widgets (for future editor integration)
    QFontComboBox* m_fontComboBox = nullptr;         ///< Font family dropdown
    QSpinBox* m_fontSizeSpinner = nullptr;           ///< Font size spinner

public:
    // ========================================================================
    // Font Toolbar Integration (OpenSpec #00042 Phase 7.2)
    // ========================================================================

    /// @brief Connect font widgets to active editor
    /// @param getEditor Callback function returning current EditorPanel*
    ///
    /// Connects QFontComboBox and QSpinBox signals to update the active editor's
    /// appearance when font family or size changes.
    void connectFontWidgets(std::function<EditorPanel*()> getEditor);

    /// @brief Sync font widgets to match editor's current appearance
    /// @param editor EditorPanel to read font settings from (nullptr to reset)
    ///
    /// Updates font combo and size spinner to reflect the editor's current font.
    /// Call this when the active tab changes.
    void syncFontWidgetsToEditor(EditorPanel* editor);

private:
    std::function<EditorPanel*()> m_getEditorCallback;  ///< Callback to get current editor
    bool m_fontWidgetsSyncing = false;                   ///< Prevent recursive updates
    int m_settingsListener = 0;  ///< Rebuilds the Panels toolbar when LOG_BUTTON_KEY changes,
                                 ///< and Quick Actions when VERSION_BUTTONS_KEY does

    /// Context of the connections whose lambdas capture this manager: declared last, so it is
    /// destroyed first and Qt drops those connections before the rest of the manager goes
    QObject m_connectionContext;
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_TOOLBAR_MANAGER_H
