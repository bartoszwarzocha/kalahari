// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file menu_builder.h
/// @brief MenuBuilder class - dynamically builds QMenuBar from CommandRegistry (Qt6)
///
/// Task #00047 - Command Registry Qt Migration
///
/// OpenSpec #00026: Refactored to use ArtProvider::createAction() for
/// self-updating icons. Icons now refresh automatically when theme changes.

#ifndef KALAHARI_GUI_MENU_BUILDER_H
#define KALAHARI_GUI_MENU_BUILDER_H

#include "command_registry.h"

#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>

#include <string>
#include <vector>

namespace kalahari::gui {

/// @brief Dynamically builds QMenuBar from CommandRegistry with hierarchical menu support
///
/// MenuBuilder provides abstraction layer between CommandRegistry and Qt menu system.
/// Supports hierarchical menus via menuPath (e.g., "FILE/Import/DOCX Document..."),
/// automatic separator insertion, and dynamic submenu providers.
///
/// Key features:
/// - **Hierarchical menus:** FILE > Import > DOCX
/// - **Automatic ordering:** menuOrder (10, 20, 30...) allows insertion
/// - **Separators:** addSeparatorAfter for visual grouping
/// - **Dynamic submenu:** Recent Books, Perspectives, Panels
/// - **Planned commands:** greyed out; the tooltip and the status bar say they are in preparation
///
/// Example usage:
/// @code
/// MenuBuilder builder;
/// CommandRegistry& registry = commands();  // the commands of the window
/// builder.buildMenuBar(registry, this);
///
/// // Register dynamic submenu
/// builder.registerDynamicMenu("FILE/Recent Books", [this]() {
///     return getRecentBooksActions();
/// });
/// @endcode
class MenuBuilder {
public:
    /// @brief Dynamic submenu provider function
    ///
    /// Returns list of QActions to insert dynamically at runtime.
    /// Provider is called each time menu is shown (for fresh data).
    using DynamicMenuProvider = std::function<std::vector<QAction*>()>;

    /// @brief Default constructor
    MenuBuilder() = default;

    /// @brief Destructor
    ~MenuBuilder() = default;

    // Disable copy and move
    MenuBuilder(const MenuBuilder&) = delete;
    MenuBuilder& operator=(const MenuBuilder&) = delete;
    MenuBuilder(MenuBuilder&&) = delete;
    MenuBuilder& operator=(MenuBuilder&&) = delete;

    /// @brief Build complete menu bar from CommandRegistry
    ///
    /// Parses all commands' menuPath fields and builds hierarchical menu structure.
    /// Example:
    /// - menuPath="FILE/Import/DOCX Document..." → FILE menu → Import submenu → DOCX action
    /// - menuPath="VIEW/Panels/Navigator" → VIEW menu → Panels submenu → Navigator action
    ///
    /// Commands sorted by menuOrder within each submenu. Separators inserted where
    /// addSeparatorAfter=true.
    ///
    /// @param registry CommandRegistry to read commands from
    /// @param parent Parent window (typically MainWindow)
    void buildMenuBar(CommandRegistry& registry, QMainWindow* parent);

    /// @brief Register dynamic submenu provider
    ///
    /// Registers function to provide dynamic menu items at specified path.
    /// Provider called when menu shown (for up-to-date data).
    ///
    /// Example:
    /// @code
    /// builder.registerDynamicMenu("FILE/Recent Books", [this]() {
    ///     std::vector<QAction*> actions;
    ///     for (const auto& book : m_recentBooks) {
    ///         QAction* action = new QAction(QString::fromStdString(book.name));
    ///         connect(action, &QAction::triggered, [book]() { openBook(book.path); });
    ///         actions.push_back(action);
    ///     }
    ///     return actions;
    /// });
    /// @endcode
    ///
    /// @param menuPath Full path to dynamic submenu (e.g., "FILE/Recent Books")
    /// @param provider Function returning vector of QActions
    void registerDynamicMenu(const std::string& menuPath, DynamicMenuProvider provider);

    /// @brief Update all dynamic submenus
    ///
    /// Calls all registered providers and refreshes dynamic menu content.
    /// Useful after data changes (e.g., Recent Books list updated).
    void updateDynamicMenus();

    /// @brief Get menu by technical name (i18n-safe)
    ///
    /// Returns cached menu by technical name (e.g., "VIEW", "FILE").
    /// Use this instead of searching by translated text!
    ///
    /// @param technicalName Technical menu name (e.g., "VIEW", "FILE", "EDIT")
    /// @return QMenu pointer or nullptr if not found
    [[nodiscard]] QMenu* getMenu(const std::string& technicalName) const;

    /// @brief The translated text of a menu or a submenu in the menus, with its access key
    ///        ("FILE" → "&File", "Zoom" → "&Zoom")
    /// @param technicalName A part of Command::menuPath
    [[nodiscard]] static QString menuText(const std::string& technicalName);

    /// @brief The translated title of a menu or a submenu, without its access key, as lists
    ///        show it ("FILE" → "File", "Zoom" → "Zoom")
    /// @param technicalName A part of Command::menuPath
    [[nodiscard]] static QString menuTitle(const std::string& technicalName);

    /// @brief The menus of the menu bar in their order ("FILE", "EDIT"...)
    [[nodiscard]] static const std::vector<std::string>& topLevelMenus();

    /// @brief The parts of a menu path, empty ones left out
    ///        ("FILE/Import/DOCX Document..." → FILE, Import, DOCX Document...)
    [[nodiscard]] static std::vector<std::string> menuPathParts(const std::string& menuPath);

    /// @brief The submenus of a command's menu path, without its menu and its own name
    ///        ("FILE/Import/DOCX Document..." → Import)
    [[nodiscard]] static std::vector<std::string> submenusOf(const std::string& menuPath);

    /// @brief The icon of a submenu in IconRegistry ("Import" → "menu.import"); empty for a
    ///        name with none
    /// @param technicalName A part of Command::menuPath, or a submenu made elsewhere
    ///        ("Toolbars", "Recent Books")
    [[nodiscard]] static QString submenuIconId(const std::string& technicalName);

    /// @brief Show the icon @p iconId beside @p menu in its parent menu, in the icon theme,
    ///        colors and size of the commands' icons, and again whenever they change
    static void showSubmenuIcon(QMenu* menu, const QString& iconId);

    // OpenSpec #00026: refreshIcons() method REMOVED
    // Icon refresh is now automatic via ArtProvider::createAction()
    // which connects each action to ArtProvider::resourcesChanged() signal.

private:
    /// @brief Parse menuPath and build hierarchical structure
    ///
    /// Recursively creates QMenu/submenu hierarchy from menuPath strings.
    /// Example: "FILE/Import/DOCX" → FILE menu → Import submenu
    ///
    /// @param menuBar Target menu bar
    /// @param commands All commands to process
    /// @param registry CommandRegistry reference
    void buildMenuHierarchy(QMenuBar* menuBar,
                            const std::vector<Command>& commands,
                            CommandRegistry& registry);

    /// @brief Add the top-level menu @p topLevel ("FILE") to @p menuBar, with its translated
    ///        title and its object name ("FILEMenu"), and keep it for getMenu()
    QMenu* addTopMenu(QMenuBar* menuBar, const std::string& topLevel);

    /// @brief Add @p commands of a top-level menu to it in their menuOrder, in the submenus of
    ///        their menu paths, with the separators they ask for
    void fillMenu(QMenu* topMenu, std::vector<Command> commands, CommandRegistry& registry);

    /// @brief Get or create submenu at path
    ///
    /// Returns existing submenu or creates new one if needed, with its translated title and
    /// its icon.
    /// Example: getOrCreateSubmenu(fileMenu, "Import") → Import submenu
    ///
    /// @param parent Parent menu
    /// @param technicalName Submenu name, a part of Command::menuPath
    /// @return Existing or new submenu
    QMenu* getOrCreateSubmenu(QMenu* parent, const std::string& technicalName);

    /// @brief Create menu action from Command
    ///
    /// @param menu Target menu
    /// @param command Command descriptor
    /// @param registry CommandRegistry reference
    void createMenuAction(QMenu* menu,
                          const Command& command,
                          CommandRegistry& registry);

    // Dynamic submenu providers
    std::map<std::string, DynamicMenuProvider> m_dynamicProviders;

    // Menu cache (path → QMenu*)
    std::map<std::string, QMenu*> m_menuCache;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_MENU_BUILDER_H
