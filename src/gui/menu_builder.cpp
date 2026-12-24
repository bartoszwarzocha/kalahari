// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file menu_builder.cpp
/// @brief MenuBuilder implementation with hierarchical menu support (Task #00016)
///
/// OpenSpec #00040: Refactored to use CommandRegistry::getAction() for shared
/// QAction instances. Menu and toolbar now share the same action objects.

#include "kalahari/gui/menu_builder.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QAction>
#include <QCoreApplication>
#include <QMenuBar>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// A part of Command::menuPath with the text of its menu
struct MenuName {
    std::string_view technicalName;
    const char* text = nullptr;  ///< In the context of QObject, where QObject::tr() put it before
};

// The texts of the menus and the submenus, with their access keys: unique among the menus of
// the menu bar and in each menu (test_menu_access_keys)
constexpr std::array MENU_NAMES{
    // Top-level menus
    MenuName{.technicalName = "FILE", .text = QT_TRANSLATE_NOOP("QObject", "&File")},
    MenuName{.technicalName = "EDIT", .text = QT_TRANSLATE_NOOP("QObject", "&Edit")},
    MenuName{.technicalName = "BOOK", .text = QT_TRANSLATE_NOOP("QObject", "&Book")},
    MenuName{.technicalName = "INSERT", .text = QT_TRANSLATE_NOOP("QObject", "&Insert")},
    MenuName{.technicalName = "FORMAT", .text = QT_TRANSLATE_NOOP("QObject", "F&ormat")},
    MenuName{.technicalName = "TABLE", .text = QT_TRANSLATE_NOOP("QObject", "Tab&le")},
    //: The menu of the selected image, between Table and Tools. In Polish: O&braz
    MenuName{.technicalName = "IMAGE", .text = QT_TRANSLATE_NOOP("QObject", "I&mage")},
    MenuName{.technicalName = "TOOLS", .text = QT_TRANSLATE_NOOP("QObject", "&Tools")},
    MenuName{.technicalName = "ASSISTANT", .text = QT_TRANSLATE_NOOP("QObject", "&Assistant")},
    MenuName{.technicalName = "VIEW", .text = QT_TRANSLATE_NOOP("QObject", "&View")},
    //: The menu of the windows of the program, before Help. In Polish: &Okno
    MenuName{.technicalName = "WINDOW", .text = QT_TRANSLATE_NOOP("QObject", "&Window")},
    MenuName{.technicalName = "HELP", .text = QT_TRANSLATE_NOOP("QObject", "&Help")},

    // Submenus
    MenuName{.technicalName = "Open", .text = QT_TRANSLATE_NOOP("QObject", "O&pen")},
    MenuName{.technicalName = "Import", .text = QT_TRANSLATE_NOOP("QObject", "&Import")},
    MenuName{.technicalName = "Export", .text = QT_TRANSLATE_NOOP("QObject", "&Export")},
    MenuName{.technicalName = "Text Style", .text = QT_TRANSLATE_NOOP("QObject", "Text &Style")},
    MenuName{.technicalName = "Text Effects",
             .text = QT_TRANSLATE_NOOP("QObject", "Te&xt Effects")},
    MenuName{.technicalName = "Change Case", .text = QT_TRANSLATE_NOOP("QObject", "&Change Case")},
    MenuName{.technicalName = "Align Text", .text = QT_TRANSLATE_NOOP("QObject", "A&lign Text")},
    MenuName{.technicalName = "Formatting Character",
             .text = QT_TRANSLATE_NOOP("QObject", "Formatting C&haracter")},
    // The Table menu (the cell's context menu has the same keys)
    MenuName{.technicalName = "Insert", .text = QT_TRANSLATE_NOOP("QObject", "Inse&rt")},
    MenuName{.technicalName = "Delete", .text = QT_TRANSLATE_NOOP("QObject", "D&elete")},
    MenuName{.technicalName = "Select", .text = QT_TRANSLATE_NOOP("QObject", "&Select")},
    MenuName{.technicalName = "Convert", .text = QT_TRANSLATE_NOOP("QObject", "&Convert")},
    // The Image menu (the image's context menu has the same keys)
    //: How the text flows around the selected image. In Polish: Opływanie t&ekstem
    MenuName{.technicalName = "Wrap Text", .text = QT_TRANSLATE_NOOP("QObject", "&Wrap Text")},
    //: In Polish: Ob&róć
    MenuName{.technicalName = "Rotate", .text = QT_TRANSLATE_NOOP("QObject", "R&otate")},
    //: In Polish: &Filtr
    MenuName{.technicalName = "Filter", .text = QT_TRANSLATE_NOOP("QObject", "&Filter")},
    MenuName{.technicalName = "Statistics", .text = QT_TRANSLATE_NOOP("QObject", "&Statistics")},
    MenuName{.technicalName = "Plugins", .text = QT_TRANSLATE_NOOP("QObject", "P&lugins")},
    MenuName{.technicalName = "Assistant Actions",
             .text = QT_TRANSLATE_NOOP("QObject", "Assistant A&ctions")},
    MenuName{.technicalName = "View Mode", .text = QT_TRANSLATE_NOOP("QObject", "View &Mode")},
    MenuName{.technicalName = "Zoom", .text = QT_TRANSLATE_NOOP("QObject", "&Zoom")},
    MenuName{.technicalName = "Margin Numbering",
             .text = QT_TRANSLATE_NOOP("QObject", "Margin &Numbering")},
    MenuName{.technicalName = "Panels", .text = QT_TRANSLATE_NOOP("QObject", "&Panels")},
    MenuName{.technicalName = "Perspectives",
             .text = QT_TRANSLATE_NOOP("QObject", "Pe&rspectives")},
    MenuName{.technicalName = "Toolbars", .text = QT_TRANSLATE_NOOP("QObject", "&Toolbars")},
    MenuName{.technicalName = "Recent Books",
             .text = QT_TRANSLATE_NOOP("QObject", "&Recent Books")},
    //: The submenu of Edit with Next To Do and Previous To Do. In Polish: Uwa&gi do zrobienia
    MenuName{.technicalName = "To Dos", .text = QT_TRANSLATE_NOOP("QObject", "T&o Dos")},
};

/// The text of the menu @p technicalName in MENU_NAMES, not translated; none for another menu
const char* listedText(std::string_view technicalName) {
    for (const MenuName& name : MENU_NAMES) {
        if (name.technicalName == technicalName) {
            return name.text;
        }
    }
    return nullptr;
}

/// How many submenus from the start two paths of submenus share
std::size_t sharedDepth(const std::vector<std::string>& path,
                        const std::vector<std::string>& next) {
    return static_cast<std::size_t>(
        std::distance(path.begin(), std::ranges::mismatch(path, next).in1));
}

}  // namespace

// Translate technical menu names to display names (i18n), with their access keys
QString MenuBuilder::menuText(const std::string& technicalName) {
    const char* const text = listedText(technicalName);
    if (text == nullptr) {
        // Fallback: as it is, with no access key
        return literalMenuText(QString::fromStdString(technicalName));
    }
    return QCoreApplication::translate("QObject", text);
}

QString MenuBuilder::menuTitle(const std::string& technicalName) {
    return withoutAccessKey(menuText(technicalName));
}

const std::vector<std::string>& MenuBuilder::topLevelMenus() {
    static const std::vector<std::string> menus = {
        "FILE", "EDIT", "BOOK", "INSERT", "FORMAT", "TABLE", "IMAGE", "TOOLS", "ASSISTANT", "VIEW",
        "WINDOW", "HELP"
    };
    return menus;
}

std::vector<std::string> MenuBuilder::menuPathParts(const std::string& menuPath) {
    std::vector<std::string> parts;
    std::istringstream stream(menuPath);
    std::string part;
    while (std::getline(stream, part, '/')) {
        if (!part.empty()) {
            parts.push_back(part);
        }
    }
    return parts;
}

std::vector<std::string> MenuBuilder::submenusOf(const std::string& menuPath) {
    std::vector<std::string> parts = menuPathParts(menuPath);
    if (parts.size() <= 2) {
        return {};
    }
    parts.pop_back();
    parts.erase(parts.begin());
    return parts;
}

QString MenuBuilder::submenuIconId(const std::string& technicalName) {
    // Registered by registerAllIcons()
    static const std::map<std::string, QString> icons = {
        {"Import", QStringLiteral("menu.import")},
        {"Export", QStringLiteral("menu.export")},
        {"Recent Books", QStringLiteral("menu.recentBooks")},
        {"Formatting Character", QStringLiteral("menu.formattingCharacter")},
        {"Text Style", QStringLiteral("menu.textStyle")},
        {"Text Effects", QStringLiteral("menu.textEffects")},
        {"Change Case", QStringLiteral("menu.changeCase")},
        {"Align Text", QStringLiteral("menu.alignText")},
        {"Insert", QStringLiteral("menu.tableInsert")},
        {"Delete", QStringLiteral("menu.tableDelete")},
        {"Select", QStringLiteral("menu.tableSelect")},
        {"Convert", QStringLiteral("menu.tableConvert")},
        {"Wrap Text", QStringLiteral("menu.imageWrap")},
        {"Rotate", QStringLiteral("menu.imageRotate")},
        {"Filter", QStringLiteral("menu.imageFilter")},
        {"Statistics", QStringLiteral("menu.statistics")},
        {"Plugins", QStringLiteral("menu.plugins")},
        {"Assistant Actions", QStringLiteral("menu.assistantActions")},
        {"View Mode", QStringLiteral("menu.viewMode")},
        {"Zoom", QStringLiteral("menu.zoom")},
        {"Margin Numbering", QStringLiteral("menu.marginNumbers")},
        {"Panels", QStringLiteral("menu.panels")},
        {"Perspectives", QStringLiteral("menu.perspectives")},
        {"Toolbars", QStringLiteral("menu.toolbars")},
        {"To Dos", QStringLiteral("menu.toDos")},
    };
    const auto it = icons.find(technicalName);
    return it != icons.end() ? it->second : QString();
}

void MenuBuilder::showSubmenuIcon(QMenu* menu, const QString& iconId) {
    if (menu == nullptr || iconId.isEmpty()) {
        return;
    }
    // As the commands' actions get theirs (CommandRegistry), drawn smaller in a menu
    const auto show = [menu, iconId]() {
        menu->setIcon(core::ArtProvider::getInstance().getIcon(iconId, core::IconContext::Toolbar));
    };
    show();
    QObject::connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, menu,
                     show);
}

void MenuBuilder::buildMenuBar(CommandRegistry& registry, QMainWindow* parent) {
    if (parent == nullptr) {
        throw std::runtime_error("MenuBuilder::buildMenuBar: parent cannot be null");
    }

    auto& logger = core::Logger::getInstance();
    logger.debug("MenuBuilder: Building menu bar from CommandRegistry");

    QMenuBar* menuBar = parent->menuBar();
    menuBar->clear();
    m_menuCache.clear();

    // Get all commands
    const std::vector<Command> allCommands = registry.getAllCommands();

    logger.debug("MenuBuilder: Processing {} commands", allCommands.size());

    // Build hierarchical menu structure from menuPath
    buildMenuHierarchy(menuBar, allCommands, registry);

    logger.info("MenuBuilder: Menu bar built successfully");
}

void MenuBuilder::buildMenuHierarchy(QMenuBar* menuBar,
                                      const std::vector<Command>& commands,
                                      CommandRegistry& registry) {
    // Group commands by top-level menu (first element of menuPath)
    std::map<std::string, std::vector<Command>> commandsByMenu;

    for (const Command& cmd : commands) {
        const std::vector<std::string> parts = menuPathParts(cmd.menuPath);
        if (!cmd.showInMenu || parts.empty()) {
            continue;  // Skip commands not shown in menu
        }
        commandsByMenu[parts.front()].push_back(cmd);
    }

    // Create top-level menus in order
    for (const std::string& topLevel : topLevelMenus()) {
        auto it = commandsByMenu.find(topLevel);
        if (it == commandsByMenu.end()) {
            continue;  // No commands for this menu
        }
        fillMenu(addTopMenu(menuBar, topLevel), std::move(it->second), registry);
    }
}

QMenu* MenuBuilder::addTopMenu(QMenuBar* menuBar, const std::string& topLevel) {
    // Create top-level menu (translated, with its access key)
    QMenu* topMenu = menuBar->addMenu(menuText(topLevel));
    // Menus hide action tooltips by default; they explain why a command is disabled
    topMenu->setToolTipsVisible(true);
    topMenu->setObjectName(QString::fromStdString(topLevel + "Menu"));  // e.g., "VIEWMenu"
    m_menuCache[topLevel] = topMenu;

    core::Logger::getInstance().debug("MenuBuilder: Created top-level menu: {} (objectName={})",
                                      topLevel, topMenu->objectName().toStdString());
    return topMenu;
}

void MenuBuilder::fillMenu(QMenu* topMenu, std::vector<Command> commands,
                           CommandRegistry& registry) {
    // Sort ALL commands by menuOrder (CRITICAL for correct order!)
    std::ranges::sort(commands, {}, &Command::menuOrder);

    // The submenus of each command: "FILE/Import/DOCX" → ["Import"]
    std::vector<std::vector<std::string>> submenus;
    submenus.reserve(commands.size());
    for (const Command& cmd : commands) {
        submenus.push_back(submenusOf(cmd.menuPath));
    }

    // The menu at the path of submenus under the top-level menu (translated, with access
    // keys), made where it is not there yet
    const auto menuAt = [topMenu](const std::vector<std::string>& path, std::size_t depth) {
        QMenu* menu = topMenu;
        for (std::size_t j = 0; j < depth && j < path.size(); ++j) {
            menu = getOrCreateSubmenu(menu, path[j]);
        }
        return menu;
    };

    // Add commands IN ORDER, creating submenus as needed
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const Command& cmd = commands[i];
        const std::vector<std::string>& path = submenus[i];

        // Create action and add to menu
        createMenuAction(menuAt(path, path.size()), cmd, registry);

        // Add separator if requested AND not last item. After the last item of a
        // submenu the line goes after the submenu, in the menu the next item shares
        if (cmd.addSeparatorAfter && i < commands.size() - 1) {
            menuAt(path, sharedDepth(path, submenus[i + 1]))->addSeparator();
        }
    }
}

QMenu* MenuBuilder::getOrCreateSubmenu(QMenu* parent, const std::string& technicalName) {
    if (parent == nullptr) {
        return nullptr;
    }

    // Check if submenu already exists
    const QString title = menuText(technicalName);
    for (QAction* action : parent->actions()) {
        if (action->menu() != nullptr && action->text() == title) {
            return action->menu();
        }
    }

    // Create new submenu
    QMenu* submenu = parent->addMenu(title);
    submenu->setToolTipsVisible(true);
    showSubmenuIcon(submenu, submenuIconId(technicalName));
    return submenu;
}

void MenuBuilder::createMenuAction(QMenu* menu,
                                    const Command& command,
                                    CommandRegistry& registry) {
    if (menu == nullptr) {
        return;
    }

    // OpenSpec #00040: Use shared QAction from CommandRegistry
    // CommandRegistry owns the action and handles all configuration:
    // - Icon (via ArtProvider with auto-refresh)
    // - Tooltip, shortcut, checkable state
    // - triggered signal connection to executeCommand()
    QAction* action = registry.getAction(command.id);
    if (action != nullptr) {
        menu->addAction(action);
    }
}

void MenuBuilder::registerDynamicMenu(const std::string& menuPath, DynamicMenuProvider provider) {
    auto& logger = core::Logger::getInstance();
    logger.debug("MenuBuilder: Registering dynamic menu: {}", menuPath);

    m_dynamicProviders[menuPath] = std::move(provider);
}

void MenuBuilder::updateDynamicMenus() {
    auto& logger = core::Logger::getInstance();
    logger.debug("MenuBuilder: Updating {} dynamic menus", m_dynamicProviders.size());

    for (auto& [path, provider] : m_dynamicProviders) {
        // Find menu in cache
        auto it = m_menuCache.find(path);
        if (it == m_menuCache.end()) {
            logger.warn("MenuBuilder: Dynamic menu not found in cache: {}", path);
            continue;
        }

        QMenu* menu = it->second;
        if (menu == nullptr) {
            continue;
        }

        // Clear existing dynamic actions (keep static ones)
        menu->clear();

        // Call provider and add actions
        const std::vector<QAction*> actions = provider();
        for (QAction* action : actions) {
            menu->addAction(action);
        }

        logger.debug("MenuBuilder: Updated dynamic menu '{}' with {} actions", path, actions.size());
    }
}

QMenu* MenuBuilder::getMenu(const std::string& technicalName) const {
    auto it = m_menuCache.find(technicalName);
    if (it != m_menuCache.end()) {
        return it->second;
    }
    return nullptr;
}

// OpenSpec #00040: refreshIcons() method REMOVED
// Icon refresh is now automatic via CommandRegistry's shared actions.
// CommandRegistry uses ArtProvider::createAction() which connects each
// action to ArtProvider::resourcesChanged() signal for auto-refresh.

} // namespace kalahari::gui
