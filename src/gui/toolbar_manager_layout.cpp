// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_layout.cpp
/// @brief ToolbarManager: the places of the toolbars in the window and whether they are shown,
///        saved and restored, and the default layout

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/detail/toolbar_manager_internal.h"

#include <algorithm>
#include <string>

namespace kalahari::gui {

using toolbars::FIRST_ROW;
using toolbars::SECOND_ROW;
using toolbars::STATS_TOOLBAR_ID;

namespace {

/// The prefix of the setting with whether a toolbar was shown when the window closed
constexpr const char* VISIBLE_SETTING_PREFIX = "toolbars.visible.";

/// The setting with whether the saved layout has the Panels toolbar put by the right edge
/// (ToolbarManager::placePanelsToolbar())
constexpr const char* PANELS_PLACED_SETTING = "toolbars.panelsByRightEdge";

/// The setting with the TOOLBAR_CONFIG_VERSION of the saved window state
constexpr const char* CONFIG_VERSION_SETTING = "toolbars.configVersion";

// OpenSpec #00037: Toolbar config version for reset detection
// Increment this when changing default toolbar visibility or layout
// Version history:
//   1: Initial version (all toolbars visible by default)
//   2: OpenSpec #00037 - File, Edit, Quick Actions, Help visible; others hidden
//   3: Fix toolbar visibility reset - force re-apply of default visibility
//   4: Final toolbar fix - quickActions/edit/format/help visible, no addToolBarBreak
//   5: Final layout - Row 1: Quick Actions, Edit, Format, Insert; Row 2: Book, Styles, Tools,
//      Help; Hidden: File, View
// A toolbar added later (Views, Versions and Backups) needs no new version:
// QMainWindow::restoreState() leaves a toolbar the saved state does not know in its area, at
// the end of the last row (placeVersionsToolbar() moves one where it belongs), whereas a new
// version would also discard the saved places of the panels.
constexpr int TOOLBAR_CONFIG_VERSION = 5;

/// The setting with whether toolbar @p id was shown when the window closed
std::string visibleSetting(const std::string& id) {
    return VISIBLE_SETTING_PREFIX + id;
}

}  // namespace

void ToolbarManager::saveState() {
    auto& settings = core::SettingsManager::getInstance();
    for (const auto& [id, toolbar] : m_toolbars) {
        settings.set(visibleSetting(id), toolbar->isVisible());
    }
    core::Logger::getInstance().debug("ToolbarManager: Toolbar state saved");

    // Note: Toolbar positions are automatically saved by Qt via
    // QMainWindow::saveState() in MainWindow::closeEvent()
}

void ToolbarManager::restoreState() {
    auto& settings = core::SettingsManager::getInstance();

    // OpenSpec #00037: Check if we have any saved toolbar visibility settings
    // If not (first run or after clearSavedWindowState), use defaults and apply layout
    const bool hasSavedSettings = std::ranges::any_of(m_configs, [&settings](const auto& entry) {
        return settings.hasKey(visibleSetting(entry.first));
    });
    // A layout saved before Versions and Backups or Writing Statistics existed leaves it at
    // the end of the last row
    if (hasSavedSettings && !settings.hasKey(visibleSetting(VERSIONS_TOOLBAR_ID))) {
        placeVersionsToolbar();
    }
    if (hasSavedSettings && !settings.hasKey(visibleSetting(STATS_TOOLBAR_ID))) {
        placeStatsToolbar();
    }

    for (const auto& [id, toolbar] : m_toolbars) {
        const bool visible = hasSavedSettings
                                 ? settings.get<bool>(visibleSetting(id), shownByDefault(id))
                                 : shownByDefault(id);
        toolbar->setVisible(visible);
        if (auto action = m_viewActions.find(id); action != m_viewActions.end()) {
            action->second->setChecked(visible);
        }
    }

    // A layout saved while the Panels toolbar was hidden at the top by default keeps it there:
    // once, it stands by the right edge, shown, as in the default layout
    if (hasSavedSettings && !settings.get<bool>(PANELS_PLACED_SETTING, false)) {
        placePanelsToolbar();
    }
    settings.set<bool>(PANELS_PLACED_SETTING, true);

    // OpenSpec #00037: Apply default layout if no saved settings
    // This ensures proper 2-row layout on first run or after config reset
    if (!hasSavedSettings) {
        core::Logger::getInstance().info(
            "ToolbarManager: No saved toolbar settings, applying default 2-row layout");
        applyDefaultLayout();
    }

    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    // Note: Toolbar positions are automatically restored by Qt via
    // QMainWindow::restoreState() in MainWindow::showEvent()
}

bool ToolbarManager::shownByDefault(const std::string& id) const {
    auto config = m_configs.find(id);
    return config == m_configs.end() || config->second.defaultVisible;
}

void ToolbarManager::applyDefaultLayout() {
    // First, remove all toolbars from main window (but don't delete them): a toolbar out of
    // its place (floating, or by another edge of the window) and the breaks between the rows
    // go with them, as a row goes with its last toolbar
    // NOTE: removeToolBar() also HIDES the toolbar, so we must restore visibility after adding
    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr) {
            m_mainWindow->removeToolBar(toolbar);
        }
    }

    // Adding a toolbar docks a floating one again (QMainWindowLayout::addToolBar)
    const auto addTo = [this](Qt::ToolBarArea area, const std::string& id) {
        if (auto it = m_toolbars.find(id); it != m_toolbars.end() && it->second != nullptr) {
            m_mainWindow->addToolBar(area, it->second);
        }
    };
    for (const char* id : FIRST_ROW) {
        addTo(Qt::TopToolBarArea, id);
    }
    m_mainWindow->addToolBarBreak(Qt::TopToolBarArea);
    // The second row, then the hidden File toolbar and the user toolbars, in the order they are
    // made at the start
    for (const char* id : SECOND_ROW) {
        addTo(Qt::TopToolBarArea, id);
    }
    addTo(Qt::TopToolBarArea, "file");
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        addTo(Qt::TopToolBarArea, it.key().toStdString());
    }
    // The Panels toolbar by the right edge of the window, standing next to the panels there
    addTo(Qt::RightToolBarArea, "view");

    // CRITICAL: Restore visibility after addToolBar() because removeToolBar() hides toolbars
    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr) {
            toolbar->setVisible(shownByDefault(id));
        }
    }
    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    core::Logger::getInstance().info("ToolbarManager: Applied default 2-row toolbar layout");
}

void ToolbarManager::placeVersionsToolbar() {
    QToolBar* versions = getToolbar(VERSIONS_TOOLBAR_ID);
    QToolBar* quickActions = getToolbar("quickActions");
    if (versions == nullptr || quickActions == nullptr || quickActions->isFloating() ||
        m_mainWindow->toolBarArea(quickActions) != m_mainWindow->toolBarArea(versions)) {
        return;
    }
    // QMainWindow can put a toolbar only before another one: Versions and Backups before
    // Quick Actions, then Quick Actions before it, each keeping whether it is shown
    const bool versionsShown = !versions->isHidden();
    const bool quickActionsShown = !quickActions->isHidden();
    m_mainWindow->insertToolBar(quickActions, versions);
    m_mainWindow->insertToolBar(versions, quickActions);
    versions->setVisible(versionsShown);
    quickActions->setVisible(quickActionsShown);
    core::Logger::getInstance().info(
        "ToolbarManager: Versions and Backups placed after Quick Actions in a saved layout");
}

void ToolbarManager::placeStatsToolbar() {
    QToolBar* stats = getToolbar(STATS_TOOLBAR_ID);
    QToolBar* help = getToolbar("help");
    if (stats == nullptr || help == nullptr || help->isFloating() ||
        m_mainWindow->toolBarArea(help) != m_mainWindow->toolBarArea(stats)) {
        return;
    }
    const bool shown = !stats->isHidden();
    m_mainWindow->insertToolBar(help, stats);
    stats->setVisible(shown);
    core::Logger::getInstance().info(
        "ToolbarManager: Writing Statistics placed before Help in a saved layout");
}

void ToolbarManager::placePanelsToolbar() {
    QToolBar* panels = getToolbar("view");
    if (panels == nullptr) {
        return;
    }
    m_mainWindow->addToolBar(Qt::RightToolBarArea, panels);
    panels->setVisible(true);
    if (auto action = m_viewActions.find("view"); action != m_viewActions.end()) {
        action->second->setChecked(true);
    }
    core::Logger::getInstance().info(
        "ToolbarManager: Panels placed by the right edge and shown in a saved layout");
}

bool ToolbarManager::needsConfigReset() {
    return core::SettingsManager::getInstance().get<int>(CONFIG_VERSION_SETTING) <
           TOOLBAR_CONFIG_VERSION;
}

void ToolbarManager::clearSavedWindowState() {
    auto& settings = core::SettingsManager::getInstance();

    // Clear the window state, which contains toolbar positions/visibility
    // This forces QMainWindow to use default toolbar layout
    settings.removeKey("window.state");

    // Also clear individual toolbar visibility settings
    settings.removeKey("toolbars.visible");
    settings.set(CONFIG_VERSION_SETTING, TOOLBAR_CONFIG_VERSION);

    core::Logger::getInstance().info(
        "ToolbarManager: Window state cleared, will use default toolbar layout");
}

} // namespace kalahari::gui
