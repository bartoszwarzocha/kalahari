// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_menus.cpp
/// @brief ToolbarManager: View > Toolbars, the toolbars' context menu and the Toolbar Manager

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/logger.h"
#include "kalahari/gui/detail/toolbar_manager_internal.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/toolbar_manager_dialog.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QSignalBlocker>
#include <QStatusBar>

#include <algorithm>
#include <iterator>
#include <span>
#include <utility>

namespace kalahari::gui {

using toolbars::APART;
using toolbars::FIRST_ROW;
using toolbars::SECOND_ROW;

namespace {

/// How long the status bar says that the Toolbar Manager saved the toolbars
constexpr int SAVED_MESSAGE_MS = 3000;

}  // namespace

void ToolbarManager::createViewMenuActions(QMenu* viewMenu) {
    if (viewMenu == nullptr) {
        core::Logger::getInstance().error("ToolbarManager: View menu is null");
        return;
    }
    QMenu* toolbarsMenu = insertToolbarsMenu(viewMenu);

    // The access keys of the menu's own items, which a user toolbar's name does not get
    const QString managerText = QObject::tr("Toolbar &Manager...");
    QSet<QChar> usedKeys = {accessKeyOf(managerText)};

    // OpenSpec #00037: the built-in toolbars in the order of the layout - the 2 rows, then
    // File (hidden) and Panels (on the right)
    const auto addBuiltIn = [this, toolbarsMenu, &usedKeys](std::span<const char* const> ids) {
        for (const char* id : ids) {
            auto config = m_configs.find(id);
            QToolBar* toolbar = getToolbar(id);
            if (config != m_configs.end() && toolbar != nullptr) {
                const QString text = config->second.menuText();
                usedKeys.insert(accessKeyOf(text));
                toolbarsMenu->addAction(newToggleAction(toolbar, id, text));
            }
        }
    };
    addBuiltIn(FIRST_ROW);
    addBuiltIn(SECOND_ROW);
    addBuiltIn(APART);
    // Versions and Backups only with the buttons of the versions
    if (auto versions = m_viewActions.find(VERSIONS_TOOLBAR_ID); versions != m_viewActions.end()) {
        versions->second->setVisible(versionsToolbarInUse());
    }
    addUserToolbarItems(std::move(usedKeys));

    toolbarsMenu->addSeparator();
    m_managerAction = toolbarsMenu->addAction(managerText);
    QObject::connect(m_managerAction, &QAction::triggered, &m_connectionContext,
                     [this]() { openToolbarManagerDialog(); });

    core::Logger::getInstance().info(
        "ToolbarManager: Created {} View menu actions in Toolbars submenu", m_viewActions.size());
}

QMenu* ToolbarManager::insertToolbarsMenu(QMenu* viewMenu) {
    // OpenSpec #00030: the toolbars, the user toolbars, then Toolbar Manager..., in a submenu
    // right after View > Panels: the parts of the window together (the end of the menu without
    // the Panels submenu)
    auto* toolbarsMenu = new QMenu(MenuBuilder::menuText("Toolbars"), viewMenu);
    const QList<QAction*> viewItems = viewMenu->actions();
    const auto panels = std::ranges::find_if(viewItems, [](const QAction* item) {
        return item->menu() != nullptr && item->text() == MenuBuilder::menuText("Panels");
    });
    QAction* before = panels != viewItems.cend() && std::next(panels) != viewItems.cend()
                          ? *std::next(panels)
                          : nullptr;
    viewMenu->insertMenu(before, toolbarsMenu);
    MenuBuilder::showSubmenuIcon(toolbarsMenu, MenuBuilder::submenuIconId("Toolbars"));
    // The menu and its items are forgotten when it goes; an earlier menu going later does not
    // touch this one's
    QObject::disconnect(m_toolbarsMenuGone);
    m_toolbarsMenu = toolbarsMenu;
    m_toolbarsMenuGone = QObject::connect(toolbarsMenu, &QObject::destroyed,
                                          &m_connectionContext, [this]() {
                                              m_toolbarsMenu = nullptr;
                                              m_managerAction = nullptr;
                                              m_viewActions.clear();
                                          });
    return toolbarsMenu;
}

void ToolbarManager::addUserToolbarItems(QSet<QChar> usedKeys) {
    // OpenSpec #00039: the user toolbars, with keys the other items do not have, as many of
    // them as can have one
    if (m_userToolbarNames.isEmpty()) {
        return;
    }
    m_toolbarsMenu->addSeparator();
    QList<QToolBar*> toolbars;
    QStringList toolbarIds;
    QStringList names;
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        if (QToolBar* toolbar = getToolbar(it.key().toStdString())) {
            toolbars.append(toolbar);
            toolbarIds.append(it.key());
            names.append(it.value());
        }
    }
    const QStringList texts = withFreeAccessKeys(names, usedKeys);
    for (qsizetype index = 0; index < toolbars.size(); ++index) {
        m_toolbarsMenu->addAction(newToggleAction(toolbars.at(index),
                                                  toolbarIds.at(index).toStdString(),
                                                  texts.at(index)));
    }
}

QAction* ToolbarManager::newToggleAction(QToolBar* toolbar, const std::string& id,
                                         const QString& text) {
    auto* action = new QAction(text, m_toolbarsMenu);
    action->setCheckable(true);
    action->setChecked(toolbar->isVisible());
    action->setData(QString::fromStdString(id));
    QObject::connect(action, &QAction::toggled, &m_connectionContext,
                     [this, id](bool checked) { showToolbar(id, checked); });
    QObject::connect(toolbar, &QToolBar::visibilityChanged, action, [action](bool visible) {
        const QSignalBlocker blocker(action);
        action->setChecked(visible);
    });
    m_viewActions[id] = action;
    return action;
}

void ToolbarManager::addViewMenuAction(const QString& toolbarId, const QString& name) {
    const std::string id = toolbarId.toStdString();
    QToolBar* toolbar = getToolbar(id);
    if (toolbar == nullptr) {
        return;
    }
    // View > Toolbars, as createViewMenuActions() made it (its texts are translated)
    if (m_toolbarsMenu == nullptr) {
        core::Logger::getInstance().warn(
            "ToolbarManager: Could not find Toolbars submenu for adding '{}'", id);
        return;
    }

    // Before the separator above Toolbar Manager..., with a key the other items do not have
    const QList<QAction*> actions = m_toolbarsMenu->actions();
    const qsizetype managerIndex = actions.indexOf(m_managerAction);
    QAction* before = nullptr;
    if (managerIndex > 0 && actions.at(managerIndex - 1)->isSeparator()) {
        before = actions.at(managerIndex - 1);
    } else if (managerIndex >= 0) {
        before = m_managerAction;
    }
    QSet<QChar> usedKeys = accessKeysIn(m_toolbarsMenu);
    m_toolbarsMenu->insertAction(before,
                                 newToggleAction(toolbar, id, withFreeAccessKey(name, usedKeys)));
}

void ToolbarManager::removeViewMenuAction(const QString& toolbarId) {
    auto action = m_viewActions.find(toolbarId.toStdString());
    if (action == m_viewActions.end()) {
        return;
    }
    if (action->second != nullptr) {
        action->second->deleteLater();
    }
    m_viewActions.erase(action);
}

// ============================================================================
// Context Menu (OpenSpec #00031 - Phase E)
// ============================================================================

void ToolbarManager::showContextMenu(const QPoint& globalPos) {
    QMenu menu;
    fillContextMenu(&menu);
    menu.exec(globalPos);
}

void ToolbarManager::fillContextMenu(QMenu* menu) {
    // The access keys of the built-in items first: the names of the user's toolbars get
    // others, as many of them as can have one
    const QString lockText = QObject::tr("&Lock Toolbar Positions");
    const QString customizeText = QObject::tr("&Customize...");
    const QString resetText = QObject::tr("&Reset to Default");
    QSet<QChar> usedKeys = {accessKeyOf(lockText), accessKeyOf(customizeText),
                            accessKeyOf(resetText)};
    QList<QToolBar*> toolbars;
    QStringList texts;
    QList<qsizetype> userItems;  // the places of the user's toolbars among them
    QStringList userNames;
    for (const QString& id : getToolbarIds()) {
        const std::string idStd = id.toStdString();
        QToolBar* toolbar = getToolbar(idStd);
        // Versions and Backups only with the buttons of the versions
        if (toolbar == nullptr || (idStd == VERSIONS_TOOLBAR_ID && !versionsToolbarInUse())) {
            continue;
        }
        toolbars.append(toolbar);
        if (auto config = m_configs.find(idStd); config != m_configs.end()) {
            texts.append(config->second.menuText());
            usedKeys.insert(accessKeyOf(texts.constLast()));
        } else {
            userItems.append(texts.size());
            userNames.append(getToolbarName(id));
            texts.append(QString());
        }
    }
    const QStringList userTexts = withFreeAccessKeys(userNames, usedKeys);
    for (qsizetype index = 0; index < userItems.size(); ++index) {
        texts[userItems.at(index)] = userTexts.at(index);
    }

    // The toolbars, to show or hide
    for (qsizetype index = 0; index < toolbars.size(); ++index) {
        QToolBar* toolbar = toolbars.at(index);
        QAction* action = menu->addAction(texts.at(index));
        action->setCheckable(true);
        action->setChecked(toolbar->isVisible());
        QObject::connect(action, &QAction::toggled, toolbar, &QToolBar::setVisible);
    }

    menu->addSeparator();
    QAction* lockAction = menu->addAction(lockText);
    lockAction->setCheckable(true);
    lockAction->setChecked(m_toolbarsLocked);
    QObject::connect(lockAction, &QAction::toggled, &m_connectionContext,
                     [this](bool checked) { setToolbarsLocked(checked); });

    menu->addSeparator();
    QObject::connect(menu->addAction(customizeText), &QAction::triggered, &m_connectionContext,
                     [this]() { openToolbarManagerDialog(); });
    QObject::connect(menu->addAction(resetText), &QAction::triggered, &m_connectionContext,
                     [this]() {
                         if (dialogs::MessageDialog::confirm(
                                 m_mainWindow, QObject::tr("Reset Toolbars"),
                                 QObject::tr("Reset all toolbars to default configuration?"),
                                 QObject::tr("&Reset"))) {
                             resetToDefaults();
                         }
                     });
}

void ToolbarManager::openToolbarManagerDialog() {
    // The dialog applies and saves the configurations itself
    dialogs::ToolbarManagerDialog dialog(this, m_mainWindow);
    if (dialog.exec() == QDialog::Accepted) {
        m_mainWindow->statusBar()->showMessage(QObject::tr("Toolbar configuration saved"),
                                               SAVED_MESSAGE_MS);
    }
}

} // namespace kalahari::gui
