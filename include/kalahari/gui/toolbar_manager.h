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
#include <QSet>
#include <QStringList>
#include <QToolBar>

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// Forward declarations for Qt widgets
class QFontComboBox;
class QSpinBox;

namespace kalahari::editor {
class BookEditor;
}  // namespace kalahari::editor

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
        std::string id;                                     ///< Unique toolbar ID ("file", "edit")
        std::string label;                                  ///< Display label, with its access
                                                            ///< key in the menus ("&File Toolbar")
        Qt::ToolBarArea defaultArea = Qt::TopToolBarArea;   ///< Default dock area
        bool defaultVisible = true;                         ///< Default visibility
        std::vector<std::string> commandIds;                ///< Command IDs to show in toolbar

        /// @brief Its name in the menus, translated, with its access key ("&Edit Toolbar")
        [[nodiscard]] QString menuText() const;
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
    /// @note Must be called after CommandRegistry::registerCommand()
    /// @note Toolbars are movable, floatable, and dockable by default
    void createToolbars();

    /// @brief Get toolbar by ID
    ///
    /// @param id Toolbar ID ("file", "edit", "book", "views", "view", "tools", ...)
    /// @return QToolBar pointer or nullptr if not found
    QToolBar* getToolbar(const std::string& id);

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

    /// @brief Update toolbar icon sizes from ArtProvider
    ///
    /// Called when icon sizes change in Settings. Updates all toolbars
    /// to use the new icon size from ArtProvider::getIconSize(), and lays out the window
    /// for them before each toolbar lays out its buttons.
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
    /// @return true if user-created toolbar (its id starts with USER_TOOLBAR_PREFIX)
    [[nodiscard]] static bool isUserToolbar(const QString& toolbarId);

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

    /// @brief Give the buttons of command @p cmdId, on every toolbar, an arrow with a menu
    ///        (QToolButton::MenuButtonPopup): the button gives the command, its arrow opens
    ///        @p menu. The command itself has no menu, so it stays an item of the menu bar.
    ///        The toolbars made later, or made anew, get the arrow too.
    /// @param menu The window's (nullptr: no arrow any more)
    void setButtonMenu(const QString& cmdId, QMenu* menu);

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

    /// @brief Fill the toolbars' context menu: the toolbars to show or hide, locking their
    /// positions, customizing them and their default configuration
    /// @param menu The menu to add the items to
    void fillContextMenu(QMenu* menu);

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
    /// A separator between the buttons
    static constexpr const char* SEPARATOR_ID = "_SEPARATOR_";
    /// The list of fonts
    static constexpr const char* WIDGET_FONT_COMBO_ID = "_WIDGET_FONT_COMBO_";
    /// The field of the font size
    static constexpr const char* WIDGET_FONT_SIZE_ID = "_WIDGET_FONT_SIZE_";
    /// The start of the id of a toolbar that the writer made
    static constexpr const char* USER_TOOLBAR_PREFIX = "user_";

    /// The setting that shows the Log button on the Panels toolbar; without it the Panels
    /// toolbar leaves the button out, while its list of commands keeps it
    static constexpr const char* LOG_BUTTON_KEY = "panels.showLogButton";

    /// The setting with the place of the buttons of Save Version and Version History: on the
    /// toolbar Versions and Backups, with Backup Now (VERSION_BUTTONS_OWN_TOOLBAR), or on
    /// Quick Actions, next to Backup Now there (VERSION_BUTTONS_QUICK_ACTIONS). The other
    /// place leaves them out, while its list of commands keeps them; Versions and Backups is
    /// hidden then, also in the menus of the toolbars.
    static constexpr const char* VERSION_BUTTONS_KEY = "editor.versions.buttons";
    /// The buttons on the toolbar Versions and Backups
    static constexpr const char* VERSION_BUTTONS_OWN_TOOLBAR = "ownToolbar";
    /// The buttons on Quick Actions
    static constexpr const char* VERSION_BUTTONS_QUICK_ACTIONS = "quickActions";
    /// Id of the toolbar Versions and Backups
    static constexpr const char* VERSIONS_TOOLBAR_ID = "versions";

    // ========================================================================
    // Font Toolbar Integration (OpenSpec #00042 Phase 7.2)
    // ========================================================================

    /// @brief Give the font field and the size field of the Format toolbar the editor they
    ///        change: the font and the size chosen there go on its selection, or on the text
    ///        at its caret; the fields made later, on a toolbar made anew, too
    /// @param getEditor Callback function returning current EditorPanel*
    void connectFontWidgets(std::function<EditorPanel*()> getEditor);

    /// @brief Sync font widgets to match editor's current appearance
    /// @param editor EditorPanel to read font settings from (nullptr to reset)
    ///
    /// Updates font combo and size spinner to reflect the editor's current font.
    /// Call this when the active tab changes. The fields follow that editor's look from then
    /// on: another font of the editor in the settings shows in them at once, with the cursor
    /// where it was.
    void syncFontWidgetsToEditor(EditorPanel* editor);

private:
    /// @brief Initialize toolbar configurations: the built-in toolbars
    void initializeConfigs();

    /// @brief Create a toolbar of the window, with the items of its commands: movable unless
    /// the toolbars are locked, floatable, the toolbar icon size, icons only, and the toolbars'
    /// context menu
    /// @param toolbarId Its id, also its name for QMainWindow::saveState()
    /// @param title Its name in the window
    /// @param area Where in the window it goes
    /// @return The toolbar, kept under @p toolbarId
    QToolBar* addToolbar(const QString& toolbarId, const QString& title, Qt::ToolBarArea area);

    /// @brief Show or hide toolbar
    ///
    /// @param id Toolbar ID
    /// @param visible true to show, false to hide
    /// @note Updates corresponding View menu action if it exists
    void showToolbar(const std::string& id, bool visible);

    /// @brief Rebuild toolbar from current configuration
    /// @param toolbarId Toolbar ID to rebuild
    void rebuildToolbar(const QString& toolbarId);

    /// @brief Add toolbar item (action, separator, or widget) to toolbar
    ///
    /// @param toolbar Target toolbar to add item to
    /// @param cmdId Command ID or special widget ID (SEPARATOR_ID, WIDGET_FONT_COMBO_ID, etc.)
    void addToolbarItem(QToolBar* toolbar, const QString& cmdId);

    /// @brief The button of @p action on @p toolbar gets the arrow of the menu of @p cmdId
    ///        (setButtonMenu())
    void applyButtonMenu(QToolBar* toolbar, QAction* action, const QString& cmdId) const;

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

    /// @brief Set toolbar positions locked/unlocked
    /// @param locked true to lock (prevent moving), false to unlock
    void setToolbarsLocked(bool locked);

    /// @brief Load toolbar configurations from SettingsManager
    void loadConfigurations();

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

    /// @brief Whether toolbar @p id is shown in the default layout: a built-in one as its
    /// configuration says, a user toolbar always
    [[nodiscard]] bool shownByDefault(const std::string& id) const;

    /// @brief Versions and Backups right after Quick Actions, in its row: in a layout saved
    /// before it existed, where Qt leaves it at the end of the last row
    void placeVersionsToolbar();

    /// @brief Writing Statistics right before Help, in its row: in a layout saved before it
    /// existed, where Qt leaves it at the end of the last row
    void placeStatsToolbar();

    /// @brief Panels by the right edge of the window, shown: in a layout saved while it was
    /// hidden at the top by default, once (the writer's own place for it is kept after)
    void placePanelsToolbar();

    /// @brief View > Toolbars, a new submenu right after View > Panels of @p viewMenu; the
    /// submenu and its items are forgotten when it goes
    QMenu* insertToolbarsMenu(QMenu* viewMenu);

    /// @brief The items of the user toolbars in View > Toolbars, with access keys that are not
    /// in @p usedKeys, as many of them as can have one
    void addUserToolbarItems(QSet<QChar> usedKeys);

    /// @brief A checkable item of View > Toolbars that shows or hides @p toolbar and follows
    /// it as it is shown or hidden; kept under the toolbar's @p id, not yet in the menu
    /// @param text Its text, with its access key
    QAction* newToggleAction(QToolBar* toolbar, const std::string& id, const QString& text);

    /// @brief Add View menu action for a user toolbar
    /// @param toolbarId Toolbar ID
    /// @param name Display name for toolbar
    void addViewMenuAction(const QString& toolbarId, const QString& name);

    /// @brief Remove View menu action for a user toolbar
    /// @param toolbarId Toolbar ID
    void removeViewMenuAction(const QString& toolbarId);

    /// @brief Show context menu at position
    /// @param globalPos Global screen position to show menu at
    void showContextMenu(const QPoint& globalPos);

    /// @brief The font field of the Format toolbar, on @p toolbar: a family chosen in the
    /// list, with the arrows, or typed and taken with Enter goes on the text
    QFontComboBox* createFontCombo(QToolBar* toolbar);

    /// @brief The size field of the Format toolbar, on @p toolbar: the size chosen goes on the
    /// text; one typed at Enter, not at each digit (7 of 72)
    QSpinBox* createFontSizeSpinner(QToolBar* toolbar);

    /// @brief Show the font of @p editor in the fields again whenever its look changes (the
    ///        font of the editor in the settings); the editor shown before is not followed
    void followLookOf(EditorPanel* editor);

    /// @brief The text that the font fields change now: that of the editor of
    /// connectFontWidgets(); none without one, or while syncFontWidgetsToEditor() shows its
    /// font in them
    [[nodiscard]] editor::BookEditor* fontTarget() const;

    QMainWindow* m_mainWindow;  ///< Parent main window
    std::unordered_map<std::string, QToolBar*> m_toolbars;       ///< Toolbars by ID
    std::unordered_map<std::string, ToolbarConfig> m_configs;    ///< Toolbar configs
    std::unordered_map<std::string, QAction*> m_viewActions;     ///< View menu actions
    QMenu* m_toolbarsMenu{nullptr};     ///< View > Toolbars (its texts are translated); none
                                        ///< once it is gone
    QAction* m_managerAction{nullptr};  ///< Toolbar Manager... in it
    QMetaObject::Connection m_toolbarsMenuGone;  ///< Forgets the menu and its items as it goes

    // OpenSpec #00031: Customization support
    QMap<QString, QStringList> m_toolbarCommands;  ///< Toolbar ID -> its commands
    QMap<QString, QString> m_userToolbarNames;     ///< User toolbar ID -> its name
    QMap<QString, QStringList> m_defaultConfigs;     ///< Default configurations for reset

    // OpenSpec #00031 - Phase E: Toolbar locking
    bool m_toolbarsLocked = false;                   ///< Whether toolbar positions are locked

    QMap<QString, QPointer<QMenu>> m_buttonMenus;  ///< Of setButtonMenu(), by command

    // Format toolbar widgets: the last ones made
    QFontComboBox* m_fontComboBox = nullptr;         ///< Font family dropdown
    QSpinBox* m_fontSizeSpinner = nullptr;           ///< Font size spinner
    std::function<EditorPanel*()> m_getEditorCallback;  ///< Callback to get current editor
    bool m_fontWidgetsSyncing = false;                   ///< Prevent recursive updates
    QPointer<editor::BookEditor> m_lookFollowed;  ///< The text whose look the fields follow
    QMetaObject::Connection m_lookFollowing;      ///< To its look (followLookOf())
    int m_settingsListener = 0;  ///< Rebuilds the Panels toolbar when LOG_BUTTON_KEY changes,
                                 ///< and Quick Actions when VERSION_BUTTONS_KEY does

    /// Context of the connections whose lambdas capture this manager: declared last, so it is
    /// destroyed first and Qt drops those connections before the rest of the manager goes
    QObject m_connectionContext;
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_TOOLBAR_MANAGER_H
