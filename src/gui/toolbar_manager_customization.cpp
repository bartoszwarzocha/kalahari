// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_customization.cpp
/// @brief ToolbarManager: the commands of the toolbars as the writer customizes them, the
///        writer's own toolbars, and the default toolbars back (OpenSpec #00031)

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/logger.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QRegularExpression>

#include <string>

namespace kalahari::gui {

QStringList ToolbarManager::getToolbarCommands(const QString& toolbarId) const {
    return m_toolbarCommands.value(toolbarId, QStringList());
}

void ToolbarManager::setToolbarCommands(const QString& toolbarId, const QStringList& commands) {
    auto& logger = core::Logger::getInstance();

    if (!m_toolbarCommands.contains(toolbarId) && !isUserToolbar(toolbarId)) {
        logger.warn("ToolbarManager: Cannot set commands for unknown toolbar '{}'",
                    toolbarId.toStdString());
        return;
    }

    m_toolbarCommands[toolbarId] = commands;
    rebuildToolbar(toolbarId);
    saveConfigurations();

    logger.debug("ToolbarManager: Updated commands for toolbar '{}'", toolbarId.toStdString());
}

QStringList ToolbarManager::getToolbarIds() const {
    return m_toolbarCommands.keys();
}

QString ToolbarManager::getToolbarName(const QString& toolbarId) const {
    if (m_userToolbarNames.contains(toolbarId)) {
        return m_userToolbarNames[toolbarId];
    }
    if (auto config = m_configs.find(toolbarId.toStdString()); config != m_configs.end()) {
        return withoutAccessKey(config->second.menuText());
    }
    return toolbarId;
}

bool ToolbarManager::isUserToolbar(const QString& toolbarId) {
    return toolbarId.startsWith(QLatin1String(USER_TOOLBAR_PREFIX));
}

QString ToolbarManager::createUserToolbar(const QString& name, const QStringList& commands) {
    // An id of its own, from the name
    static const QRegularExpression notLetterOrDigit(QStringLiteral("[^a-z0-9]"));
    const QString baseId = QString::fromLatin1(USER_TOOLBAR_PREFIX) +
                           name.toLower().replace(notLetterOrDigit, QStringLiteral("_"));
    QString toolbarId = baseId;
    int counter = 1;
    while (m_toolbarCommands.contains(toolbarId)) {
        toolbarId = baseId + QLatin1Char('_') + QString::number(counter++);
    }

    m_userToolbarNames[toolbarId] = name;
    m_toolbarCommands[toolbarId] = commands;
    // Locked with the others, and with their context menu, as after the next start
    addToolbar(toolbarId, name, Qt::TopToolBarArea);
    // OpenSpec #00039: Add to View menu
    addViewMenuAction(toolbarId, name);
    saveConfigurations();

    core::Logger::getInstance().info("ToolbarManager: Created user toolbar '{}' with ID '{}'",
                                     name.toStdString(), toolbarId.toStdString());
    return toolbarId;
}

bool ToolbarManager::deleteUserToolbar(const QString& toolbarId) {
    auto& logger = core::Logger::getInstance();

    if (!isUserToolbar(toolbarId)) {
        logger.warn("ToolbarManager: Cannot delete non-user toolbar '{}'", toolbarId.toStdString());
        return false;
    }

    if (!m_toolbarCommands.contains(toolbarId)) {
        logger.warn("ToolbarManager: User toolbar '{}' not found", toolbarId.toStdString());
        return false;
    }

    // OpenSpec #00039: Remove from View menu
    removeViewMenuAction(toolbarId);

    m_toolbarCommands.remove(toolbarId);
    m_userToolbarNames.remove(toolbarId);

    if (auto toolbar = m_toolbars.find(toolbarId.toStdString()); toolbar != m_toolbars.end()) {
        m_mainWindow->removeToolBar(toolbar->second);
        toolbar->second->deleteLater();
        m_toolbars.erase(toolbar);
    }

    saveConfigurations();

    logger.info("ToolbarManager: Deleted user toolbar '{}'", toolbarId.toStdString());
    return true;
}

bool ToolbarManager::renameUserToolbar(const QString& toolbarId, const QString& newName) {
    auto& logger = core::Logger::getInstance();

    if (!isUserToolbar(toolbarId)) {
        logger.warn("ToolbarManager: Cannot rename non-user toolbar '{}'", toolbarId.toStdString());
        return false;
    }

    if (!m_userToolbarNames.contains(toolbarId)) {
        logger.warn("ToolbarManager: User toolbar '{}' not found", toolbarId.toStdString());
        return false;
    }

    m_userToolbarNames[toolbarId] = newName;

    const std::string id = toolbarId.toStdString();
    if (QToolBar* toolbar = getToolbar(id)) {
        toolbar->setWindowTitle(newName);
    }

    // And its item in View > Toolbars, with a key the other items do not have
    auto action = m_viewActions.find(id);
    if (action != m_viewActions.end() && action->second != nullptr && m_toolbarsMenu != nullptr) {
        QSet<QChar> usedKeys = accessKeysIn(m_toolbarsMenu, action->second);
        action->second->setText(withFreeAccessKey(newName, usedKeys));
    }

    saveConfigurations();

    logger.debug("ToolbarManager: Renamed toolbar '{}' to '{}'",
                 toolbarId.toStdString(), newName.toStdString());
    return true;
}

void ToolbarManager::resetToDefaults() {
    auto& logger = core::Logger::getInstance();
    logger.info("ToolbarManager: Resetting all toolbars to defaults");

    QStringList userToolbars = m_toolbarCommands.keys();
    userToolbars.removeIf([](const QString& id) { return !isUserToolbar(id); });
    for (const QString& id : userToolbars) {
        deleteUserToolbar(id);
    }

    for (auto it = m_defaultConfigs.constBegin(); it != m_defaultConfigs.constEnd(); ++it) {
        m_toolbarCommands[it.key()] = it.value();
        rebuildToolbar(it.key());
    }

    saveConfigurations();

    // OpenSpec #00037: Apply default 2-row layout after reset
    applyDefaultLayout();

    logger.info("ToolbarManager: Reset complete");
}

} // namespace kalahari::gui
