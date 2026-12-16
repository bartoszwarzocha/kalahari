// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_editors.cpp
/// @brief NavigatorCoordinator: the elements that open in a window editor (the card For
///        Publishers, the card of a spread, the editors of the Workshop's elements)

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QWidget>

#include <memory>
#include <string>

namespace kalahari::gui {

namespace {

/// How long the status bar shows what the card For Publishers says (Link to a Point and others)
constexpr int PUBLISHING_MESSAGE_MS = 4000;
/// How long a message of the card of a spread shows in the status bar
constexpr int SPREAD_MESSAGE_MS = 4000;

/// How long the status bar says that an element of the Workshop has no editor in the program
constexpr int NO_EDITOR_MESSAGE_MS = 5000;

}  // namespace

PublishingCardPanel* NavigatorCoordinator::openPublishingCard(const QString& elementId,
                                                              bool keys) {
    if (!m_book.isProjectOpen()) {
        m_statusBar->showMessage(tr("No book loaded"), STATUS_MESSAGE_MS);
        return nullptr;
    }
    DocumentWindows& texts = DocumentWindows::of(*m_centralTabs);
    PublishingCardPanel* card = nullptr;
    for (QWidget* page : texts.pages()) {
        if (auto* open = qobject_cast<PublishingCardPanel*>(page)) {
            card = open;
        }
    }
    if (card == nullptr) {
        card = new PublishingCardPanel(m_book, m_commands, m_centralTabs);
        const QString iconId = QStringLiteral("book.publishing");
        card->setProperty("tabIconId", iconId);
        //: The tab of the card For Publishers. In Polish: Dla wydawnictwa
        m_centralTabs->addTab(card, core::ArtProvider::getInstance().getIcon(iconId),
                              tr("For Publishers"));
        connect(card, &PublishingCardPanel::titleChanged, this,
                [this](const QString& id) { m_navigatorPanel->refreshItem(id); });
        connect(card, &PublishingCardPanel::publishingChanged, this,
                &NavigatorCoordinator::onMaterialChanged);
        connect(card, &PublishingCardPanel::requestDelete, this,
                &NavigatorCoordinator::onRequestDelete);
        connect(card, &PublishingCardPanel::requestOpen, this, [this](const QString& id) {
            if (const core::ProjectElement* element = m_book.findElement(id)) {
                onElementSelected(id, element->title);
            }
        });
        connect(card, &PublishingCardPanel::statusMessage, this, [this](const QString& text) {
            m_statusBar->showMessage(text, PUBLISHING_MESSAGE_MS);
        });
        emit publishingCardCreated(card);
    }
    texts.showPage(card);
    if (elementId.isEmpty() || !card->showVersion(elementId, keys)) {
        card->showPart(card->part(), keys);
    }
    return card;
}

void NavigatorCoordinator::openWindowEditor(const core::ProjectElement& element) {
    // A spread has the card of the program
    if (core::ProjectManager::isSpread(element)) {
        openSpreadCard(element);
        return;
    }
    const core::KindRef kind = core::ProjectManager::kindOf(element);
    const std::shared_ptr<core::IWindowEditorProvider> provider =
        kind ? core::windowEditorProvider(kind.kind->editor) : nullptr;
    if (!provider) {
        core::Logger::getInstance().warn("NavigatorCoordinator: No editor of {} for {}",
                                         kind ? kind.kind->editor.toStdString() : std::string(),
                                         element.id.toStdString());
        //: The status bar, when an element of the Workshop has no editor in the program. In
        //: Polish: Program nie ma jeszcze edytora {kind:genitive}.
        m_statusBar->showMessage(
            core::fillWords(tr("The program does not have an editor for the {kind} yet."),
                            {{QStringLiteral("kind"), wordsOf(m_book, element)}}),
            NO_EDITOR_MESSAGE_MS);
        return;
    }
    const QString elementId = element.id;
    QWidget* page =
        provider->createEditor(windowEditorContext(provider->editorId(), elementId), m_centralTabs);
    if (page == nullptr) {
        return;
    }
    const QString iconId = NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(),
                                                    element, nullptr);
    page->setProperty("elementId", elementId);
    page->setProperty("tabIconId", iconId);
    const int index = m_centralTabs->addTab(
        page, core::ArtProvider::getInstance().getIcon(iconId), element.title);
    m_centralTabs->setCurrentIndex(index);
    page->setFocus(Qt::OtherFocusReason);
    m_currentElementId = elementId;
    m_statusBar->showMessage(tr("Opened: %1").arg(element.title), STATUS_MESSAGE_MS);
}

void NavigatorCoordinator::openSpreadCard(const core::ProjectElement& element) {
    auto* card = new SpreadCard(m_book, m_pageNumbers, element.id, m_centralTabs);
    const QString iconId = NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(),
                                                    element, nullptr);
    card->setProperty("tabIconId", iconId);
    connect(card, &SpreadCard::moveRequested, this, &NavigatorCoordinator::onRequestMove);
    connect(card, &SpreadCard::materialAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(card, &SpreadCard::statusMessage, this, [this](const QString& text) {
        m_statusBar->showMessage(text, SPREAD_MESSAGE_MS);
    });
    emit spreadCardCreated(card);
    const int index = m_centralTabs->addTab(
        card, core::ArtProvider::getInstance().getIcon(iconId), element.title);
    m_centralTabs->setCurrentIndex(index);
    if (SpreadPagesView* pages = card->view()) {
        pages->setFocus(Qt::OtherFocusReason);
    }
    m_currentElementId = element.id;
    m_statusBar->showMessage(tr("Opened: %1").arg(element.title), STATUS_MESSAGE_MS);
}

core::WindowEditorContext NavigatorCoordinator::windowEditorContext(const QString& editorId,
                                                                    const QString& elementId) {
    return core::WindowEditorContext{
        .book=m_book, .commands=m_commands, .elementId=elementId,
        .openSettings=[this, editorId]() { emit windowEditorSettingsRequested(editorId); },
        .openElement=[this](const QString& otherId) { onRequestOpenLink(otherId); }};
}

void NavigatorCoordinator::offerAfterRelation(RelationsBox* box, const QString& cardId,
                                              const QString& otherId,
                                              const QString& relationId) {
    if (box == nullptr) {
        return;
    }
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        if (QWidget* offer = provider->relationAdded(
                windowEditorContext(provider->editorId(), QString()), cardId, otherId,
                relationId, box)) {
            box->showOffer(offer);
            return;
        }
    }
}

void NavigatorCoordinator::runWindowEditorCommand(const std::string& commandId) {
    for (const std::shared_ptr<core::IWindowEditorProvider>& provider :
         core::windowEditorProviders()) {
        for (const core::WindowEditorCommand& command : provider->commands()) {
            if (command.id == commandId && command.run) {
                command.run(windowEditorContext(provider->editorId(), QString()),
                            m_centralTabs->window());
                return;
            }
        }
    }
}

}  // namespace kalahari::gui
