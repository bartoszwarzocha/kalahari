// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_workshop.cpp
/// @brief The Workshop of the book in the book window: the paperclips of the materials beside
///        the paragraphs, the lists of the materials, the plot board and the card For
///        Publishers, and their settings

#include "kalahari/gui/main_window.h"

#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/material_list_coordinator.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/paragraph_marks_coordinator.h"
#include "kalahari/gui/plot_board_coordinator.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/panel_toggle.h"

#include <functional>
#include <memory>

namespace kalahari::gui {

void MainWindow::createWorkshop() {
    // A material or a card shown in the Properties panel comes to the front; with the keys
    // (Alt+Enter) at its first field
    const auto showProperties = [this](bool keys) {
        utils::showPanel(m_dockCoordinator->propertiesDock(), keys);
        if (keys) {
            m_dockCoordinator->propertiesPanel()->focusFirstField();
        }
    };

    // The paperclips beside the paragraphs that materials are linked with: one chosen shows
    // its material in the Properties panel, brought to the front; a card chosen at the sign of
    // its kind opens
    m_paragraphMarksCoordinator = new ParagraphMarksCoordinator(
        *m_book, m_dockCoordinator->centralTabs(),
        [this](const QString& materialId) {
            m_dockCoordinator->propertiesPanel()->showMaterialProperties(materialId);
            utils::showPanel(m_dockCoordinator->propertiesDock(), true);
        },
        std::bind_front(&MainWindow::openElement, this), this);

    // The lists of the kinds of materials on their tabs: a kind of the Materials clicked in
    // the Navigator, or Materials itself. A material chosen in a list shows in the Properties
    // panel, brought to the front; Alt+Enter gives it the keys.
    m_materialListCoordinator = new MaterialListCoordinator(
        *m_book, m_dockCoordinator->centralTabs(), m_navigatorCoordinator, statusBar(),
        showProperties, this);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenMaterialList,
            m_materialListCoordinator, &MaterialListCoordinator::openList);
    // The plot board and the outline of the book on their tab (Book > Plot Board, Outline);
    // Alt+Enter on a card shows it in the Properties panel with the keys
    m_plotBoardCoordinator = new PlotBoardCoordinator(
        *m_book, m_dockCoordinator->centralTabs(), m_navigatorCoordinator, statusBar(),
        showProperties, this);
    // Show on the Plot Board in the menu of the book, a part and a text of the Navigator
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestShowOnPlotBoard,
            m_plotBoardCoordinator, &PlotBoardCoordinator::showOnBoard);
    // A text in the plan opens on its card; Book Plan in the Workshop opens the plan; Create
    // the Chapter File in the menu of a text in the plan
    connect(m_navigatorCoordinator, &NavigatorCoordinator::requestShowPlanned,
            m_plotBoardCoordinator, &PlotBoardCoordinator::showOnBoard);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenBookPlan,
            m_plotBoardCoordinator,
            [this](bool keys) { m_plotBoardCoordinator->openBoard(QString(), keys); });
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestCreateTextFile,
            m_plotBoardCoordinator, &PlotBoardCoordinator::createFile);
    // For Publishers at the top of the Workshop of the Navigator, as Book > For Publishers
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenPublishing,
            m_navigatorCoordinator, [this](bool keys) {
                m_navigatorCoordinator->openPublishingCard(QString(), keys);
            });
    // The gear over the board: Settings > Plot Board
    connect(m_plotBoardCoordinator, &PlotBoardCoordinator::settingsRequested, this,
            settingsPageOpener(SettingsDialog::PLOT_BOARD_PAGE));
    // Hide Kind in the menu of a kind of the Navigator; Kind Settings... there and the gear of
    // a list: the materials in Settings > Navigator
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestHideKind,
            m_materialListCoordinator, &MaterialListCoordinator::hideKind);
    const std::function<void()> openMaterialSettings =
        settingsPageOpener(SettingsDialog::NAVIGATOR_PAGE);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestMaterialSettings, this,
            openMaterialSettings);
    // Source Settings... of Sources and the gears of the entries of the sources: Settings >
    // Materials
    const std::function<void()> openSourceSettings =
        settingsPageOpener(SettingsDialog::MATERIALS_PAGE);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestSourceSettings, this,
            openSourceSettings);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestSourceSettings, this,
            openSourceSettings);
    connect(m_navigatorCoordinator, &NavigatorCoordinator::sourceSettingsRequested, this,
            openSourceSettings);
    connect(m_materialListCoordinator, &MaterialListCoordinator::settingsRequested, this,
            openMaterialSettings);
}

} // namespace kalahari::gui
