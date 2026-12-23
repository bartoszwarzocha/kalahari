// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_layout.cpp
/// @brief The menus, the toolbars and the panels of the book window, and their layout: kept,
///        restored and reset

#include "kalahari/gui/main_window.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/recent_books_menu.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/toolbar_manager.h"
#include "kalahari/gui/utils/distraction_free_layout.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/utils/tab_focus.h"

#include <QDockWidget>
#include <QLayout>
#include <QScreen>
#include <QStatusBar>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace kalahari::gui {

namespace {

/// How far a new window is from the window it came from, to the right and down
constexpr int NEW_WINDOW_OFFSET = 32;

/// How long the status bar says that the layout was reset
constexpr int LAYOUT_MESSAGE_MS = 2000;

} // namespace

void MainWindow::createMenus() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating menus from CommandRegistry");

    // Build menu bar from CommandRegistry using MenuBuilder
    // Task #00025: Store MenuBuilder for icon refresh on theme change
    m_menuBuilder = std::make_unique<MenuBuilder>();
    CommandRegistry& registry = commands();
    m_menuBuilder->buildMenuBar(registry, this);

    // Store FILE menu pointer for Recent Books integration
    m_fileMenu = m_menuBuilder->getMenu("FILE");

    // OpenSpec #00030: Add Recent Books submenu to FILE menu
    if (m_fileMenu != nullptr) {
        auto* recentBooks = new RecentBooksMenu(*m_commands, m_fileMenu);
        recentBooks->insertInto(m_fileMenu);

        // The documents, made later, open the chosen book
        connect(recentBooks, &RecentBooksMenu::bookChosen, this, &MainWindow::openRecentBook);

        logger.debug("Recent Books submenu added to FILE menu");
    }

    // Note: View menu will be populated by createDocks() with panel toggles
    // This is intentional - View menu is created empty by MenuBuilder
    // and filled with QDockWidget toggleViewAction() later

    logger.debug("Menus created successfully from CommandRegistry");
}

void MainWindow::createToolbars() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating toolbars from CommandRegistry using ToolbarManager");

    // Task #00019: Create ToolbarManager and build 5 toolbars
    m_toolbarManager = std::make_unique<ToolbarManager>(*m_commands, this);
    m_toolbarManager->createToolbars();

    // The bars follow the icon sizes. The status bar is as high as its highest indicator, a
    // hidden one too (the lock of a read-only book), and a hidden one does not tell it its size
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            [this]() {
                m_toolbarManager->updateIconSizes();
                statusBar()->layout()->invalidate();
            });

    // OpenSpec #00032: Connect ArtProvider::resourcesChanged() to refresh dock title bar icons
    // Note: Connection moved to createDocks() after DockCoordinator is created

    logger.debug("5 toolbars created successfully (File, Edit, Book, View, Tools)");
}

void MainWindow::createDocks() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating dock widgets via DockCoordinator");

    // Create DockCoordinator to manage all dock widgets and panels
    m_dockCoordinator = new DockCoordinator(*m_book, *m_commands, this, this);
    m_dockCoordinator->createDocks();

    // The parts made later (the Navigator, the documents, the settings) take the requests of
    // the panels through the window
    connect(m_dockCoordinator, &DockCoordinator::navigatorElementSelected,
            this, &MainWindow::onNavigatorElementSelected);
    connect(m_dockCoordinator, &DockCoordinator::openRecentBookRequested, this,
            &MainWindow::openRecentBook);
    connect(m_dockCoordinator, &DockCoordinator::addToProjectRequested, this, [this]() {
        if (m_documentCoordinator != nullptr) {
            m_documentCoordinator->onAddToProject();
        }
    });
    connect(m_dockCoordinator, &DockCoordinator::openSettingsRequested,
            this, &MainWindow::onSettings);
    // The gear on the title bar of a panel opens the settings at the panel's page
    connect(m_dockCoordinator, &DockCoordinator::settingsPageRequested, this,
            &MainWindow::openSettingsPage);

    // Connect PropertiesPanel status change to Navigator refresh
    connect(m_dockCoordinator, &DockCoordinator::chapterStatusChanged,
            m_dockCoordinator->navigatorPanel(), &NavigatorPanel::refreshItem);

    // A document brought to the front with a click on its tab gets the keys
    QTabWidget* centralTabs = m_dockCoordinator->centralTabs();
    utils::focusPageOnTabClick(*centralTabs);

    // The texts of the tabs, also in the windows of their own the tabs are moved to
    m_documentWindows = &DocumentWindows::of(*centralTabs);
    if (m_menuBuilder) {
        m_documentWindows->listWindowsIn(m_menuBuilder->getMenu("WINDOW"));
    }
    connect(m_documentWindows, &DocumentWindows::settingsRequested, this,
            settingsPageOpener(SettingsDialog::GENERAL_PAGE));

    // Close a tab, of the book window or of a window of its own (Task #00015)
    connect(m_dockCoordinator, &DockCoordinator::tabCloseRequested, this,
            [this, centralTabs](int index) { closeTab(centralTabs->widget(index)); });
    connect(m_documentWindows, &DocumentWindows::closeRequested, this, &MainWindow::closeTab);
    // The panels, the toolbar and the status bar follow the document in front
    connect(m_documentWindows, &DocumentWindows::frontChanged, this,
            &MainWindow::onFrontChanged);

    // OpenSpec #00032: Connect ArtProvider::resourcesChanged() to refresh dock title bar icons
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
            m_dockCoordinator, &DockCoordinator::refreshDockIcons);

    // Central tab icons are plain QIcons (not managed QActions), so they must be
    // refreshed explicitly on theme/color change, same as dock icons above.
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
            m_dockCoordinator, &DockCoordinator::refreshTabIcons);

    // Get VIEW menu reference for toolbar actions
    if (m_menuBuilder) {
        m_viewMenu = m_menuBuilder->getMenu("VIEW");
    }
    if (m_viewMenu == nullptr) {
        m_viewMenu = menuBar()->addMenu(tr("&View"));
    }

    // Task #00019: Add toolbar toggle actions to View menu
    if (m_toolbarManager) {
        m_toolbarManager->createViewMenuActions(m_viewMenu);
        logger.debug("Toolbar toggle actions added to VIEW menu");

        // OpenSpec #00042 Phase 7.2: Connect font toolbar widgets to active editor
        m_toolbarManager->connectFontWidgets([this]() -> EditorPanel* {
            return getCurrentEditor();
        });
        // Initially sync font widgets (disabled, no editor)
        m_toolbarManager->syncFontWidgetsToEditor(nullptr);
        logger.debug("Font toolbar widgets connected to editor callback");
    }

    logger.debug("Dock widgets created successfully via DockCoordinator");
}

void MainWindow::resetLayout() {
    // The toolbars as well: a floating one, or one by another edge, docks at the top again
    if (m_toolbarManager) {
        m_toolbarManager->applyDefaultLayout();
    }
    m_dockCoordinator->resetLayout(isDiagnosticMode(), isDevMode());
    statusBar()->showMessage(tr("Layout reset to default"), LAYOUT_MESSAGE_MS);
}

void MainWindow::restoreLayout() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Restoring window perspective");

    // OpenSpec #00037: Check if toolbar config needs reset BEFORE restoring state
    // If reset needed, clear saved window state to prevent old toolbar layout from being restored
    const bool toolbarResetNeeded = ToolbarManager::needsConfigReset();
    if (toolbarResetNeeded) {
        logger.info("Toolbar config reset needed, clearing saved window state");
        ToolbarManager::clearSavedWindowState();
    }

    // A new window takes the layout of the window it came from, a little lower and to the
    // right; the first one the saved layout
    auto& settings = core::SettingsManager::getInstance();
    restoreGeometry(m_layoutFrom ? m_layoutFrom->geometry : settings.getBinary("window.geometry"));
    if (m_layoutFrom && !isMaximized() && !isFullScreen()) {
        move(pos() + QPoint(NEW_WINDOW_OFFSET, NEW_WINDOW_OFFSET));
    }
    // A size saved on a larger screen, or at a smaller scaling, would leave the window
    // bigger than this screen
    if (!isMaximized() && !isFullScreen()) {
        utils::resizeWithinScreen(this, size());
    }

    // Only restore window state if we haven't cleared it for toolbar reset
    // IMPORTANT: Read windowState AFTER clearSavedWindowState() to get fresh value
    const QByteArray windowState =
        m_layoutFrom ? m_layoutFrom->state : settings.getBinary("window.state");
    const bool savedLayout = !windowState.isEmpty() && !toolbarResetNeeded;
    if (savedLayout) {
        // Normal case: restore saved window state (includes toolbar positions)
        restoreState(windowState);
    } else if (const QScreen* screen = this->screen()) {
        // No saved layout (the first start, or the toolbars were reset): a small screen
        // gets a layout that leaves the text room
        m_dockCoordinator->fitFirstLayout(screen->availableGeometry());
    }
    // A layout saved before the Statistics panel
    m_dockCoordinator->placeStatisticsPanel(savedLayout);

    // Task #00019: Restore toolbar state (visibility)
    // This runs AFTER QMainWindow::restoreState() to ensure our visibility settings
    // take precedence over Qt's saved state
    if (m_toolbarManager) {
        m_toolbarManager->restoreState();
    }

    // A layout saved before the Paragraph and Styles panel, or with it in its other place
    m_dockCoordinator->placeParagraphPanel(false);

    // OpenSpec #00024: LogDock visibility is INDEPENDENT of saveState/restoreState
    // It depends ONLY on diagnostic mode, not on saved window state
    // Use setVisible() instead of show()/hide() for more reliable behavior
    QDockWidget* logDock = m_dockCoordinator->logDock();
    if (logDock != nullptr) {
        const bool shouldShow = isDiagnosticMode() || isDevMode();
        logDock->setVisible(shouldShow);
        logger.info("LogDock: {} (diagnosticMode={}, devMode={})",
                   shouldShow ? "shown" : "hidden", isDiagnosticMode(), isDevMode());
    }

    logger.debug("Window perspective restored");
}

void MainWindow::saveLayout() {
    auto& logger = core::Logger::getInstance();

    // The window's bars, panels and size from before Distraction-Free are the ones to keep
    if (isDistractionFree()) {
        m_distractionFreeLayout->setActive(false);
    }

    // Save perspective (existing code)
    logger.debug("Saving window perspective");

    auto& settings = core::SettingsManager::getInstance();
    settings.setBinary("window.geometry", saveGeometry());
    settings.setBinary("window.state", saveState());

    // Task #00019: Save toolbar state (visibility)
    if (m_toolbarManager) {
        m_toolbarManager->saveState();
    }

    // Save settings to disk (including Navigator expansion state)
    core::SettingsManager::getInstance().save();

    logger.debug("Window perspective saved");
}

} // namespace kalahari::gui
