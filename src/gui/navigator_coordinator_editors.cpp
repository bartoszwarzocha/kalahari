// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_editors.cpp
/// @brief NavigatorCoordinator: the elements open on tabs to edit them – a text in the editor,
///        a character, a location or an item on its full card, the card For Publishers, the
///        card of a spread, the editors of the modules

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/statistics_collector.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/book_texts.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/card_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QStatusBar>
#include <QString>
#include <QTabWidget>
#include <QWidget>

#include <chrono>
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

void NavigatorCoordinator::onElementSelected(const QString& elementId,
                                             const QString& elementTitle) {
    auto& logger = core::Logger::getInstance();
    logger.info("Navigator element selected: {} (id={})", elementTitle.toStdString(),
                elementId.toStdString());

    const auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        logger.debug("No project loaded - ignoring Navigator selection");
        m_statusBar->showMessage(tr("No book loaded"), STATUS_MESSAGE_MS);
        return;
    }

    // A text for publishers is written on the card For Publishers
    const core::ProjectElement* element = pm.findElement(elementId);
    if (element != nullptr && core::ProjectManager::isPublishingText(*element)) {
        openPublishingCard(elementId, true);
        return;
    }

    // Open already: its tab comes to the front
    DocumentWindows& texts = DocumentWindows::of(*m_centralTabs);
    if (auto* open = texts.pageOf<QWidget>(elementId); open != nullptr) {
        logger.debug("Chapter already open in a tab - switching to it");
        texts.showPage(open);
        m_currentElementId = elementId;
        return;
    }

    // A text in the plan has no file to edit yet: its card of the Book Plan shows it
    if (element != nullptr && core::ProjectManager::isPlannedText(*element)) {
        emit requestShowPlanned(elementId);
        return;
    }

    // An element of a window kind opens on the tab of the module that edits it
    if (element != nullptr &&
        core::ProjectManager::formOf(*element) == core::ElementForm::Window &&
        !core::ProjectManager::isMaterial(*element)) {
        openWindowEditor(*element);
        return;
    }

    // Switching chapters does NOT prompt to save. The current chapter's tab stays
    // open with its "*" modified indicator (tab + navigator tree), and any unsaved
    // changes are reported once at application close. This avoids nagging on every
    // chapter switch (per the user's UX design: signal with an icon, prompt at close).
    openTextTab(element, elementId, elementTitle);
}

void NavigatorCoordinator::openTextTab(const core::ProjectElement* element,
                                       const QString& elementId, const QString& title) {
    auto& logger = core::Logger::getInstance();
    const auto started = std::chrono::steady_clock::now();
    auto& pm = m_book;

    // A text changed while it was not open and not saved yet (Replace All in Book): the tab
    // has its file as the saved text and the change as an edit, to save or to undo
    const bool unsaved = pm.hasUnsavedText(elementId);
    const QString unsavedText = unsaved ? pm.chapterText(elementId) : QString();

    const QString content = pm.loadChapterContent(elementId);
    if (content.isEmpty()) {
        // Still a tab, with an empty text
        logger.warn("Failed to load content for element: {}", elementId.toStdString());
    }

    EditorPanel* editor = addTextTab(element, elementId, title);
    // The text loaded is the saved text (BookEditor::fromKml()); the signals are connected
    // after it, so loading counts no words. The images of the text name their files in the
    // book's main folder.
    editor->setImagesFolder(pm.imagesBaseFolder());
    const bool complete = editor->setContent(content);
    connectTextTab(editor, elementId);

    // The change not saved, as an edit of the tab: it shows the "*" of a text to save
    if (unsaved) {
        m_dirtyChapters[elementId] = false;
        editor->getBookEditor()->replaceWithKml(unsavedText);
    }

    // Connect to statistics collector if available (OpenSpec #00042 Task 7.7)
    if (m_statisticsCollector != nullptr) {
        editor->setStatisticsCollector(m_statisticsCollector);
    }

    m_propertiesPanel->showChapterProperties(elementId);
    emit elementOpened(elementId);

    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started);
    logger.info("Opened chapter: {} ({}) in {} ms", title.toStdString(), elementId.toStdString(),
                took.count());
    m_statusBar->showMessage(tr("Opened: %1").arg(title), STATUS_MESSAGE_MS);

    if (!complete) {
        const core::KindWords kind = element != nullptr ? wordsOf(m_book, *element) : mainWords(m_book);
        EditorPanel::warnDamagedChapter(m_centralTabs->window(), title, &kind);
    }
}

EditorPanel* NavigatorCoordinator::addTextTab(const core::ProjectElement* element,
                                              const QString& elementId, const QString& title) {
    const auto& pm = m_book;
    // A character, a location or an item has its full card, with its text beside its data
    EditorPanel* editor = element != nullptr && core::ProjectManager::isCard(*element)
                              ? createCardPanel(elementId)
                              : new EditorPanel(m_book, m_commands, m_centralTabs);
    // A chapter of a book open read-only is read, copied and searched only; before the tab
    // comes, as the commands follow the tab in front
    editor->getBookEditor()->setReadOnly(pm.isReadOnly());
    // The margins and the numbers of its pages: its first page in the book
    m_pageNumbers->apply(*editor, elementId);

    // The icon of the element, as in the Navigator; a kind the program does not have: its
    // icon on the book's card of its package
    const core::PackageCard* card =
        element != nullptr && element->hasKind() && !core::ProjectManager::kindOf(*element)
            ? pm.packageCard(element->kind.packageId)
            : nullptr;
    const QString iconId =
        element != nullptr
            ? NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), *element, card)
            : QStringLiteral("template.chapter");

    // The element before the tab comes: the tab in front decides what Save and Save As do
    editor->setProperty("elementId", elementId);
    const int index = m_centralTabs->addTab(
        editor, core::ArtProvider::getInstance().getPackageIcon(iconId, card), title);
    editor->setProperty("tabIconId", iconId);
    if (card != nullptr) {
        editor->setProperty("tabIconPackage", card->id);  // refreshTabIcons()
    }
    m_centralTabs->setCurrentIndex(index);
    m_currentElementId = elementId;
    return editor;
}

void NavigatorCoordinator::connectTextTab(EditorPanel* editor, const QString& elementId) {
    // The tab and the Navigator show a "*" while the text differs from the saved text: a
    // letter typed and deleted again, or an edit undone, leaves none
    connect(editor, &EditorPanel::modifiedChanged, this,
            [this, elementId, editor](bool modified) {
                showChapterModified(elementId, editor, modified);
            });
    // The words of the book follow the text, before it is saved
    connect(editor, &EditorPanel::contentChanged, this, [this, elementId]() {
        if (m_book.isProjectOpen()) {
            m_uncountedChapters.insert(elementId);
            m_wordCountTimer->start();
        }
    });
    // Replace All can be undone in the editor only until the chapter is closed: the book
    // keeps the text before it as a version
    const editor::BookEditor* bookEditor = editor->getBookEditor();
    connect(bookEditor, &editor::BookEditor::aboutToReplaceAll, this,
            [this, elementId, bookEditor](const QString& found, const QString& replacement,
                                          int count) {
                keepVersionBeforeReplaceAll(m_book, elementId, bookEditor->toKml(), found,
                                            replacement, count);
            });
}

CardPanel* NavigatorCoordinator::createCardPanel(const QString& elementId) {
    auto* panel = new CardPanel(m_book, m_commands, elementId, m_centralTabs);
    const CardPage* page = panel->page();
    // A new name on the card: its tab, the Navigator and the short card show it
    connect(page, &CardPage::titleChanged, this, [this](const QString& cardId) {
        refreshTabTitle(cardId);
        m_navigatorPanel->refreshItem(cardId);
    });
    // A portrait from a file is a new material of the Workshop, as is a card made with a
    // relation
    connect(page, &CardPage::materialAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(page, &CardPage::cardAdded, this, &NavigatorCoordinator::refreshNavigator);
    connect(page, &CardPage::relationAdded, this, &NavigatorCoordinator::offerAfterRelation);
    connect(page, &CardPage::requestSettings, this,
            &NavigatorCoordinator::cardSettingsRequested);
    // The other card of a relation: its full card; a chapter of the card in its editor
    const auto open = [this](const QString& otherId) {
        if (const core::ProjectElement* element = m_book.findElement(otherId)) {
            onElementSelected(otherId, element->title);
        }
    };
    connect(page, &CardPage::requestOpenCard, this, open);
    connect(page, &CardPage::requestOpenChapter, this, open);
    connect(page, &CardPage::requestOpenMaterial, this,
            &NavigatorCoordinator::onRequestOpenMaterial);
    // What is dropped on the card: its materials
    connect(page, &CardPage::requestAddMaterials, this,
            &NavigatorCoordinator::onRequestAddMaterials);
    connect(page, &CardPage::requestFindInBook, this,
            &NavigatorCoordinator::findInBookRequested);
    // The declension of its name: the window "Name", another name
    connect(page, &CardPage::requestNameWindow, this,
            &NavigatorCoordinator::nameWindowRequested);
    connect(page, &CardPage::requestOtherName, this, [this, page](const QString& cardId) {
        emit otherNameRequested(cardId, page->window());
    });
    return panel;
}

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
        .book = &m_book,
        .commands = &m_commands,
        .elementId = elementId,
        .openSettings = [this, editorId]() { emit windowEditorSettingsRequested(editorId); },
        .openElement = [this](const QString& otherId) { onRequestOpenLink(otherId); }};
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
