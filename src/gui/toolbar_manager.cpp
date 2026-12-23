// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager.cpp
/// @brief ToolbarManager: the toolbars of the window and their items
///
/// The other parts: the built-in toolbars (toolbar_manager_defaults.cpp), their places and
/// whether they are shown (_layout), View > Toolbars and the context menu (_menus), the
/// writer's own commands and toolbars (_customization) and saving them (_configurations), and
/// the font fields of the Format toolbar (_font_widgets).
///
/// The toolbars show the actions of CommandRegistry, which owns them; ArtProvider keeps their
/// icons up to date (OpenSpec #00026, #00040).

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/detail/toolbar_manager_internal.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QFontComboBox>
#include <QLayout>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <span>

namespace kalahari::gui {

using toolbars::APART;
using toolbars::FIRST_ROW;
using toolbars::SECOND_ROW;
using toolbars::VERSIONS_TOOLBAR_COMMANDS;

namespace {

/// The setting with whether the positions of the toolbars are locked
constexpr const char* LOCKED_SETTING = "toolbars.locked";

}  // namespace

ToolbarManager::ToolbarManager(CommandRegistry& commands, QMainWindow* mainWindow)
    : m_mainWindow(mainWindow)
    , m_commands(commands)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Constructor called");

    initializeConfigs();

    // OpenSpec #00031: Initialize default configs for reset functionality
    for (const auto& [id, config] : m_configs) {
        QStringList toolbarCommands;
        for (const auto& cmdId : config.commandIds) {
            toolbarCommands << QString::fromStdString(cmdId);
        }
        m_defaultConfigs[QString::fromStdString(id)] = toolbarCommands;
        m_toolbarCommands[QString::fromStdString(id)] = toolbarCommands;
    }

    // Load user configurations (may override defaults)
    loadConfigurations();
    // OpenSpec #00031 - Phase E: Load toolbar lock state
    m_toolbarsLocked = core::SettingsManager::getInstance().get<bool>(LOCKED_SETTING);

    // The Log button comes and goes with its setting (Settings > Advanced > Log), the buttons
    // of the versions with theirs (Settings > Editor > Versions); the listener runs on the
    // thread that changes the setting, the toolbars change on the window's
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (key == LOG_BUTTON_KEY) {
                QTimer::singleShot(0, &m_connectionContext, [this]() {
                    if (m_toolbars.count("view") != 0) {
                        rebuildToolbar(QStringLiteral("view"));
                    }
                });
            } else if (key == VERSION_BUTTONS_KEY) {
                QTimer::singleShot(0, &m_connectionContext,
                                   [this]() { applyVersionButtons(true); });
            }
        });

    logger.debug("ToolbarManager: Initialized with {} toolbar configs", m_configs.size());
}

ToolbarManager::~ToolbarManager() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

bool ToolbarManager::showsCommand(const QString& toolbarId, const QString& cmdId) {
    if (toolbarId == QLatin1String("view") && cmdId == QLatin1String("view.log")) {
        return core::SettingsManager::getInstance().get<bool>(LOG_BUTTON_KEY, false);
    }
    if (toolbarId == QLatin1String("quickActions") &&
        std::ranges::any_of(VERSIONS_TOOLBAR_COMMANDS, [&cmdId](const char* command) {
            return cmdId == QLatin1String(command);
        })) {
        return !versionsToolbarInUse();
    }
    return true;
}

QStringList ToolbarManager::shownItems(const QString& toolbarId, const QStringList& commands) {
    QStringList shown;
    for (const QString& cmdId : commands) {
        if (!showsCommand(toolbarId, cmdId)) {
            continue;
        }
        // A separator divides two groups: none at the start or after another one
        if (cmdId == QLatin1String(SEPARATOR_ID) &&
            (shown.isEmpty() || shown.constLast() == QLatin1String(SEPARATOR_ID))) {
            continue;
        }
        shown.append(cmdId);
    }
    if (!shown.isEmpty() && shown.constLast() == QLatin1String(SEPARATOR_ID)) {
        shown.removeLast();
    }
    return shown;
}

bool ToolbarManager::versionsToolbarInUse() {
    return core::SettingsManager::getInstance().get<std::string>(
               VERSION_BUTTONS_KEY, VERSION_BUTTONS_OWN_TOOLBAR) !=
           VERSION_BUTTONS_QUICK_ACTIONS;
}

void ToolbarManager::createToolbars() {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Creating toolbars from configurations");

    // OpenSpec #00037 Phase E: the built-in toolbars in 2 rows, then File (hidden) and Panels
    // (by the right edge); each with the commands of its configuration, which the writer may
    // have customized (m_toolbarCommands)
    const auto createAll = [this](std::span<const char* const> ids) {
        for (const char* id : ids) {
            if (auto config = m_configs.find(id); config != m_configs.end()) {
                addToolbar(QString::fromLatin1(id), withoutAccessKey(config->second.menuText()),
                           config->second.defaultArea)
                    ->setVisible(config->second.defaultVisible);
            }
        }
    };
    createAll(FIRST_ROW);
    m_mainWindow->addToolBarBreak(Qt::TopToolBarArea);
    createAll(SECOND_ROW);
    createAll(APART);

    // OpenSpec #00039: Create user toolbars from loaded configurations
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        addToolbar(it.key(), it.value(), Qt::TopToolBarArea);
    }

    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    logger.info("ToolbarManager: Created {} toolbars", m_toolbars.size());
}

QToolBar* ToolbarManager::addToolbar(const QString& toolbarId, const QString& title,
                                     Qt::ToolBarArea area) {
    auto* toolbar = new QToolBar(title, m_mainWindow);
    toolbar->setObjectName(toolbarId);  // For QMainWindow::saveState()
    // OpenSpec #00031 - Phase E: Apply lock state when creating toolbar
    toolbar->setMovable(!m_toolbarsLocked);
    toolbar->setFloatable(true);
    // OpenSpec #00026: Icon size now managed by ArtProvider/IconSizeConfig
    const int toolbarIconSize =
        core::ArtProvider::getInstance().getIconSize(core::IconContext::Toolbar);
    toolbar->setIconSize(QSize(toolbarIconSize, toolbarIconSize));
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);  // Icons only, no text

    // OpenSpec #00031 - Phase E: Set up context menu for right-click
    toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(toolbar, &QWidget::customContextMenuRequested, &m_connectionContext,
                     [this, toolbar](const QPoint& pos) {
                         showContextMenu(toolbar->mapToGlobal(pos));
                     });

    m_mainWindow->addToolBar(area, toolbar);
    m_toolbars[toolbarId.toStdString()] = toolbar;
    rebuildToolbar(toolbarId);
    core::Logger::getInstance().debug("ToolbarManager: Created toolbar '{}'",
                                      toolbarId.toStdString());
    return toolbar;
}

QToolBar* ToolbarManager::getToolbar(const std::string& id) {
    auto it = m_toolbars.find(id);
    return (it != m_toolbars.end()) ? it->second : nullptr;
}

void ToolbarManager::showToolbar(const std::string& id, bool visible) {
    auto& logger = core::Logger::getInstance();

    QToolBar* toolbar = getToolbar(id);
    if (toolbar == nullptr) {
        logger.warn("ToolbarManager: Toolbar '{}' not found", id);
        return;
    }

    toolbar->setVisible(visible);
    logger.debug("ToolbarManager: Toolbar '{}' visibility set to {}", id, visible);

    // Update corresponding View menu action if it exists
    auto actionIt = m_viewActions.find(id);
    if (actionIt != m_viewActions.end()) {
        QAction* action = actionIt->second;
        action->blockSignals(true);  // Prevent recursive triggering
        action->setChecked(visible);
        action->blockSignals(false);
    }
}

void ToolbarManager::rebuildToolbar(const QString& toolbarId) {
    auto& logger = core::Logger::getInstance();
    std::string id = toolbarId.toStdString();

    auto toolbarIt = m_toolbars.find(id);
    if (toolbarIt == m_toolbars.end()) {
        logger.warn("ToolbarManager: Cannot rebuild unknown toolbar '{}'", id);
        return;
    }

    QToolBar* toolbar = toolbarIt->second;
    toolbar->clear();

    const QStringList& commands = m_toolbarCommands[toolbarId];
    for (const QString& cmdId : shownItems(toolbarId, commands)) {
        addToolbarItem(toolbar, cmdId);
    }

    logger.debug("ToolbarManager: Rebuilt toolbar '{}' with {} commands", id, commands.size());
}

void ToolbarManager::addToolbarItem(QToolBar* toolbar, const QString& cmdId) {
    if (cmdId == QLatin1String(SEPARATOR_ID)) {
        toolbar->addSeparator();
    } else if (cmdId == QLatin1String(WIDGET_FONT_COMBO_ID)) {
        toolbar->addWidget(createFontCombo(toolbar));
    } else if (cmdId == QLatin1String(WIDGET_FONT_SIZE_ID)) {
        toolbar->addWidget(createFontSizeSpinner(toolbar));
    } else if (QAction* action = m_commands.getAction(cmdId)) {
        // The action of CommandRegistry, with its icon, shortcut and tooltip
        toolbar->addAction(action);
        applyButtonMenu(toolbar, action, cmdId);
    } else {
        core::Logger::getInstance().warn("ToolbarManager: Command '{}' not found or not executable",
                                         cmdId.toStdString());
    }
}

void ToolbarManager::setButtonMenu(const QString& cmdId, QMenu* menu) {
    if (menu != nullptr) {
        m_buttonMenus[cmdId] = menu;
    } else {
        m_buttonMenus.remove(cmdId);
    }
    QAction* action = m_commands.getAction(cmdId);
    if (action == nullptr) {
        return;
    }
    for (const auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr && toolbar->actions().contains(action)) {
            applyButtonMenu(toolbar, action, cmdId);
        }
    }
}

void ToolbarManager::applyButtonMenu(QToolBar* toolbar, QAction* action,
                                     const QString& cmdId) const {
    auto* button = qobject_cast<QToolButton*>(toolbar->widgetForAction(action));
    if (button == nullptr) {
        return;
    }
    QMenu* menu = m_buttonMenus.value(cmdId);
    button->setMenu(menu);
    button->setPopupMode(menu != nullptr ? QToolButton::MenuButtonPopup
                                         : QToolButton::DelayedPopup);
}

void ToolbarManager::updateIconSizes() {
    auto& logger = core::Logger::getInstance();
    auto& artProvider = core::ArtProvider::getInstance();

    const int newSize = artProvider.getIconSize(core::IconContext::Toolbar);
    const QSize iconSize(newSize, newSize);

    logger.debug("ToolbarManager: Updating icon sizes to {}x{}", newSize, newSize);

    // The window lays out its bars for their new sizes before each bar lays out its buttons.
    // In the other order a bar that shows a button makes Qt lay out the window at once
    // (QWidgetPrivate::setVisible activates the layouts of the parents): the bar gets its new
    // width in the middle of laying out for the old one and ends with the old one, its buttons
    // cut off and the arrow of the rest in the middle (QToolBarLayout::setGeometry). A bar
    // tells the window of its new size only as it lays itself out, so it tells it here
    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr) {
            toolbar->setIconSize(iconSize);
            toolbar->updateGeometry();
        }
    }
    if (QLayout* windowLayout = m_mainWindow->layout(); windowLayout != nullptr) {
        windowLayout->activate();
    }

    logger.info("ToolbarManager: Updated {} toolbars to icon size {}x{}",
        m_toolbars.size(), newSize, newSize);
}

void ToolbarManager::applyVersionButtons(bool changed) {
    const bool own = versionsToolbarInUse();
    if (QToolBar* versions = getToolbar(VERSIONS_TOOLBAR_ID)) {
        // A toolbar the writer hid stays hidden, until the buttons come back to it
        if (!own || changed) {
            versions->setVisible(own);
        }
        // Not in the menu of the window either (MainWindow::createPopupMenu())
        versions->toggleViewAction()->setVisible(own);
    }
    if (auto action = m_viewActions.find(VERSIONS_TOOLBAR_ID); action != m_viewActions.end()) {
        action->second->setVisible(own);
    }
    if (changed && m_toolbars.count("quickActions") != 0) {
        rebuildToolbar(QStringLiteral("quickActions"));
    }
}

void ToolbarManager::setToolbarsLocked(bool locked) {
    m_toolbarsLocked = locked;

    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr) {
            toolbar->setMovable(!locked);
        }
    }

    // Persist setting
    auto& settings = core::SettingsManager::getInstance();
    settings.set<bool>(LOCKED_SETTING, locked);
    settings.save();

    core::Logger::getInstance().info("ToolbarManager: Toolbars locked state set to {}", locked);
}

} // namespace kalahari::gui
