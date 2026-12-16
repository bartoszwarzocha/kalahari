// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_navigator.cpp
/// @brief The Navigator of the book window: what its panel and the Properties panel ask of it,
///        the elements it opens and the cards of the book

#include "kalahari/gui/main_window.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/book_search_coordinator.h"
#include "kalahari/gui/cards_in_text_coordinator.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/material_list_coordinator.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QStatusBar>

#include <functional>
#include <memory>

namespace kalahari::gui {

namespace {

/// How long the status bar keeps a message of the Properties panel
constexpr int PROPERTIES_MESSAGE_MS = 2000;

} // namespace

void MainWindow::createNavigator() {
    auto& logger = core::Logger::getInstance();

    // Create NavigatorCoordinator after docks (needs DockCoordinator for panel/dock access)
    // OpenSpec #00038 Phase 6 - Navigator handlers extracted from MainWindow
    m_navigatorCoordinator = new NavigatorCoordinator(
        *m_book, *m_commands, m_dockCoordinator->navigatorPanel(),
        m_dockCoordinator->propertiesPanel(), m_dockCoordinator->centralTabs(), statusBar(), this);
    logger.debug("MainWindow: NavigatorCoordinator created");

    // Connect DockCoordinator navigator signals to NavigatorCoordinator
    // These connections must be made after NavigatorCoordinator is created
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestRename,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestRename);
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestDelete,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestDelete);
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestMove,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestMove);
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestProperties,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestProperties);
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestSectionProperties,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestSectionProperties);
    connect(m_dockCoordinator, &DockCoordinator::navigatorRequestPartProperties,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestPartProperties);
    connect(m_dockCoordinator, &DockCoordinator::elementMoved,
            m_navigatorCoordinator, &NavigatorCoordinator::onElementMoved);
    // Move...: any place of the book its kind can have, in the Move dialog or dragged there
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestMoveTo,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestMoveTo);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::elementMovedTo,
            m_navigatorCoordinator, &NavigatorCoordinator::onElementMovedTo);
    // New Relation Map... and the other commands of the modules in the menus of the Navigator
    // run as in the Book menu
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::moduleCommandRequested, this,
            [this](const QString& commandId) { commands().executeCommand(commandId.toStdString()); });
    // A chapter title changed in the Properties panel shows on its tab too
    connect(m_dockCoordinator, &DockCoordinator::chapterStatusChanged,
            m_navigatorCoordinator, &NavigatorCoordinator::refreshTabTitle);
    // ... and the page it starts on, in the margins and the numbers of its pages
    connect(m_dockCoordinator, &DockCoordinator::chapterFirstPageChanged,
            m_navigatorCoordinator, &NavigatorCoordinator::refreshFirstPage);
    // The pages of the book counted: the status bar shows the page of the book
    connect(&m_navigatorCoordinator->pageNumbers(), &BookPageNumbers::counted, this,
            &MainWindow::updatePageStatus);
    // Add... on a node of the Navigator: the Add Element window with the kinds of the node
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestAdd,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestAdd);
    // The nodes of the book and of the Workshop: their names, and the groups of the Workshop
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestRenameNode,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestRenameNode);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestWorkshopGrouped,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestWorkshopGrouped);
    // A material of the Workshop opens as the settings say: on its preview tab or in the
    // program the system gives its file. Its card in the Properties panel opens it both ways
    // and opens the elements it is about; the page of an element opens its materials.
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenMaterial,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenMaterial);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenMaterial,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenMaterial);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestPreview,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestPreview);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenWithSystem,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenWithSystem);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenLink,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenLink);
    // The source of a quote opens on its card
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenMaterialCard,
            m_navigatorCoordinator, [this](const QString& elementId) {
                m_navigatorCoordinator->onRequestOpenMaterialCard(elementId);
            });
    // A material with an address: its page in the browser, the copy of its picture; a change
    // on one card of a material shows on the others
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenInBrowser,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenInBrowser);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestSaveCopy,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestSaveCopy);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::materialChanged,
            m_navigatorCoordinator, &NavigatorCoordinator::onMaterialChanged);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, PROPERTIES_MESSAGE_MS); });
    // The card of a material in the middle of the window; files, web addresses and pictures
    // dropped on the Navigator or pasted in it are new materials
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenMaterialCard,
            m_navigatorCoordinator,
            [this](const QString& elementId) {
                m_navigatorCoordinator->onRequestOpenMaterialCard(elementId);
            });
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestAddMaterials,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestAddMaterials);
    // The sections of the book: shown or not, and their names
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestShowSections,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestShowSections);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestRenameSection,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestRenameSection);
    // The volumes of a series: a new one, their order and their removal
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestNewVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestNewVolume);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestMoveVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestMoveVolume);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestDeleteVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestDeleteVolume);
    // A volume taken out as a book of its own, which opens in a new window
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestTakeOutVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestTakeOutVolume);
    connect(m_navigatorCoordinator, &NavigatorCoordinator::requestOpenBookInNewWindow, this,
            [this](const QString& manifest) { openBookInNewWindow(manifest); });
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestNewVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestNewVolume);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestOpenVolume,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestOpenVolume);
    // The files no element of the book has: shown, added back to the book or deleted
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestPreviewUnassigned,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestPreviewUnassigned);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestAddUnassigned,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestAddUnassigned);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestDeleteUnassigned,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestDeleteUnassigned);
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestDeleteAllUnassigned,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestDeleteAllUnassigned);
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestSections,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestSections);
    // The Navigator shows the title of the book and the names of its sections in its language
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::bookChanged,
            m_navigatorCoordinator, &NavigatorCoordinator::refreshNavigator);
    // Connect NavigatorCoordinator dirty state signal to NavigatorPanel (OpenSpec #00042 Phase 7.5)
    connect(m_navigatorCoordinator, &NavigatorCoordinator::chapterDirtyStateChanged,
            m_dockCoordinator->navigatorPanel(), &NavigatorPanel::setElementModified);
    // A chapter opens where its cursor was when it was closed last
    connect(m_navigatorCoordinator, &NavigatorCoordinator::elementOpened,
            this, &MainWindow::placeOpenedChapterCursor);
    logger.debug("MainWindow: Connected DockCoordinator navigator signals to NavigatorCoordinator");
}

void MainWindow::openElement(const QString& elementId) {
    if (const core::ProjectElement* element = book().findElement(elementId)) {
        m_navigatorCoordinator->onElementSelected(elementId, element->title);
    }
}

void MainWindow::onNavigatorElementSelected(const QString& elementId, const QString& elementTitle) {
    // OpenSpec #00038 Phase 6: Delegate to NavigatorCoordinator
    if (m_navigatorCoordinator != nullptr) {
        m_navigatorCoordinator->onElementSelected(elementId, elementTitle);
    }
    // The chapter opened, or brought to the front, gets the keys
    const EditorPanel* editor = getCurrentEditor();
    if (editor != nullptr && editor->property("elementId").toString() == elementId) {
        focusCurrentText();
    }
}

void MainWindow::openChapter(const QString& elementId, const QString& elementTitle) {
    // OpenSpec #00043: Public wrapper for CLI/benchmark access
    onNavigatorElementSelected(elementId, elementTitle);
}

void MainWindow::connectCards() {
    PropertiesPanel* properties = m_dockCoordinator->propertiesPanel();
    connect(properties, &PropertiesPanel::requestOpenCard, this, &MainWindow::openElement);
    const std::function<void()> openCardSettings = settingsPageOpener(SettingsDialog::CARDS_PAGE);
    connect(properties, &PropertiesPanel::requestCardSettings, this, openCardSettings);
    // "+" of the cards of the paragraph: the paragraph at the cursor of the text in front
    connect(properties, &PropertiesPanel::requestLinkParagraphCard, this, [this]() {
        EditorPanel* editor = getCurrentEditor();
        if (m_cardsInTextCoordinator != nullptr && editor != nullptr) {
            m_cardsInTextCoordinator->linkParagraph(editor->getBookEditor());
        }
    });
    connect(m_navigatorCoordinator, &NavigatorCoordinator::cardSettingsRequested, this,
            openCardSettings);
    connect(m_materialListCoordinator, &MaterialListCoordinator::cardSettingsRequested, this,
            openCardSettings);
    // The gear of a mind map or a timeline: the page of its module
    connect(m_navigatorCoordinator, &NavigatorCoordinator::windowEditorSettingsRequested, this,
            &MainWindow::openSettingsPage);
    connect(properties, &PropertiesPanel::cardMaterialAdded, m_navigatorCoordinator,
            &NavigatorCoordinator::refreshNavigator);
    // The other card of a relation, and a card made with a relation
    connect(properties, &PropertiesPanel::requestSelectCard, m_dockCoordinator->navigatorPanel(),
            &NavigatorPanel::revealElement);
    connect(properties, &PropertiesPanel::cardAdded, m_navigatorCoordinator,
            &NavigatorCoordinator::refreshNavigator);
    // What the modules offer after a new relation of a card: a map of relations
    connect(properties, &PropertiesPanel::relationAdded, m_navigatorCoordinator,
            &NavigatorCoordinator::offerAfterRelation);
    // What is dropped on a card: its materials; Find in Book of the full card
    connect(properties, &PropertiesPanel::requestAddCardMaterials, m_navigatorCoordinator,
            &NavigatorCoordinator::onRequestAddMaterials);
    connect(m_navigatorCoordinator, &NavigatorCoordinator::findInBookRequested, this,
            [this](const QString& cardId) {
                if (m_bookSearchCoordinator != nullptr) {
                    m_bookSearchCoordinator->findCardInBook(cardId);
                }
            });
}

} // namespace kalahari::gui
