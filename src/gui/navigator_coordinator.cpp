// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator.cpp
/// @brief Navigator panel interaction coordination: the changes and the words of the open
///        chapters, the Navigator and the tabs shown again, the Properties panel on what the
///        Navigator chose
///
/// OpenSpec #00038 - Phase 6: Extract Navigator Handlers from MainWindow

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"

#include <QHash>
#include <QLatin1Char>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTimer>
#include <QWidget>

#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long after the last change in a chapter its words are counted for the counts of the
/// book: often enough to follow the writing, not at each key
constexpr int WORD_COUNT_DELAY_MS = 500;

}  // namespace

NavigatorCoordinator::NavigatorCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                           NavigatorPanel* navigatorPanel,
                                           PropertiesPanel* propertiesPanel,
                                           QTabWidget* centralTabs, QStatusBar* statusBar,
                                           QObject* parent)
    : QObject(parent),
      m_navigatorPanel(navigatorPanel),
      m_propertiesPanel(propertiesPanel),
      m_centralTabs(centralTabs),
      m_statusBar(statusBar),
      m_wordCountTimer(new QTimer(this)),
      m_downloader(new MaterialDownloader(this)),
      m_book(book),
      m_commands(commands) {
    m_pageNumbers = new BookPageNumbers(m_book, m_commands, m_centralTabs, this);
    if (m_propertiesPanel != nullptr) {
        m_propertiesPanel->setPageNumbers(m_pageNumbers);
    }

    // The counts of the book follow the text being written, without counting at each key
    m_wordCountTimer->setSingleShot(true);
    m_wordCountTimer->setInterval(WORD_COUNT_DELAY_MS);
    connect(m_wordCountTimer, &QTimer::timeout, this, &NavigatorCoordinator::countWords);

    // The title of a page or the copy of a picture comes after the material was added
    connect(m_downloader, &MaterialDownloader::finished, this,
            &NavigatorCoordinator::onDownloadFinished);

    // New Quote from a preview works with the chapter the writer was in last
    if (m_centralTabs != nullptr) {
        connect(&DocumentWindows::of(*m_centralTabs), &DocumentWindows::frontChanged, this,
                [this](QWidget* page) {
                    if (const auto* editor = qobject_cast<EditorPanel*>(page);
                        editor != nullptr) {
                        const QString elementId = editor->property("elementId").toString();
                        if (m_book.findElement(elementId) != nullptr) {
                            m_lastChapterId = elementId;
                        }
                    }
                });
    }

    // A card under another card in its tree: the relations of the cards, or the setting of the
    // trees, which may change on another thread
    connect(&m_book, &core::ProjectManager::linksChanged, this,
            &NavigatorCoordinator::refreshCardTrees);
    m_settingsListener = core::SettingsManager::getInstance().subscribe(
        [self = QPointer<NavigatorCoordinator>(this)](const std::string& key) {
            if (self != nullptr && key == NavigatorPanel::CARDS_TREE_SETTING) {
                QMetaObject::invokeMethod(self, "refreshCardTrees", Qt::QueuedConnection);
            }
        });

    core::Logger::getInstance().debug("NavigatorCoordinator created");
}

NavigatorCoordinator::~NavigatorCoordinator() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

// =============================================================================
// The changes of the open chapters and their words
// =============================================================================

bool NavigatorCoordinator::isChapterDirty(const QString& elementId) const {
    return m_dirtyChapters.value(elementId, false);
}

void NavigatorCoordinator::setChapterDirty(const QString& elementId, bool dirty) {
    m_dirtyChapters[elementId] = dirty;
}

void NavigatorCoordinator::clearDirtyChapters() {
    m_dirtyChapters.clear();
    m_uncountedChapters.clear();
}

void NavigatorCoordinator::discardChapterChanges(const QString& elementId) {
    // Forget the unsaved text ProjectManager keeps (single source of truth), with its words
    // and the points of its template waiting for it, which the Properties panel shows
    m_book.discardChapterContent(elementId);

    // Clear the display cache
    m_dirtyChapters[elementId] = false;
    m_uncountedChapters.remove(elementId);

    // Clear the navigator "*" indicator
    emit chapterDirtyStateChanged(elementId, false);

    // The counts of the book are those of the file again
    m_propertiesPanel->updateWordCounts();

    core::Logger::getInstance().debug("NavigatorCoordinator: Discarded changes for chapter: {}",
                                      elementId.toStdString());
}

void NavigatorCoordinator::showUnsavedText(const QString& elementId) {
    const bool unsaved = m_book.hasUnsavedText(elementId);
    if (m_dirtyChapters.value(elementId, false) != unsaved) {
        m_dirtyChapters[elementId] = unsaved;
        emit chapterDirtyStateChanged(elementId, unsaved);
        if (unsaved) {
            emit documentModified();
        }
    }
    m_propertiesPanel->updateWordCounts();
}

void NavigatorCoordinator::showChapterModified(const QString& elementId, EditorPanel* editor,
                                               bool modified) {
    if (!m_book.isProjectOpen() || modified == m_dirtyChapters.value(elementId, false)) {
        return;  // shown already, e.g. by the save that made the text the saved text
    }
    const bool inTabs = DocumentWindows::tabsOf(editor) != nullptr;
    const QString tabText = DocumentWindows::tabText(editor);
    if (modified) {
        // Only the text of the chapter changed, not the book (.klh): its structure and data are
        // saved at once
        m_dirtyChapters[elementId] = true;
        if (inTabs && !tabText.startsWith(QLatin1Char('*'))) {
            DocumentWindows::setTabText(editor, QLatin1Char('*') + tabText);
        }
        emit chapterDirtyStateChanged(elementId, true);
        emit documentModified();
    } else {
        // Back to the saved text: nothing to save, and the words are those of its file. The
        // points of a template ticked off meanwhile are those of the saved text.
        m_book.saveWaitingPoints(elementId);
        discardChapterChanges(elementId);
        if (tabText.startsWith(QLatin1Char('*'))) {
            DocumentWindows::setTabText(editor, tabText.mid(1));
        }
    }
}

void NavigatorCoordinator::countWords() {
    auto& pm = m_book;
    const QSet<QString> changed = std::exchange(m_uncountedChapters, {});
    if (!pm.isProjectOpen() || changed.isEmpty()) {
        return;
    }
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor == nullptr) {
            continue;
        }
        // A chapter saved or with its changes discarded meanwhile has the words of its file
        const QString elementId = editor->property("elementId").toString();
        if (!changed.contains(elementId) || !m_dirtyChapters.value(elementId, false)) {
            continue;
        }
        // Under any rules, so that the counts of the book follow new ones at once
        if (const editor::BookEditor* bookEditor = editor->getBookEditor()) {
            pm.setEditorWords(elementId, core::WordTally::of(bookEditor->textCounts(),
                                                             bookEditor->wordCountRules()));
        }
        // The set for the publisher has a text for publishers as written
        if (const core::ProjectElement* element = pm.findElement(elementId);
            element != nullptr && core::ProjectManager::isPublishingText(*element)) {
            pm.setEditorText(elementId, editor->getContent());
        }
    }
    m_propertiesPanel->updateWordCounts();
}

// =============================================================================
// The Navigator and the tabs shown again
// =============================================================================

EditorPanel* NavigatorCoordinator::getCurrentEditor() const {
    if (m_centralTabs == nullptr) {
        return nullptr;
    }
    // The text in front, in the book window or in a window of its own
    return qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage());
}

void NavigatorCoordinator::refreshNavigator() {
    const auto& pm = m_book;
    if (const core::BookProject* project = pm.project()) {
        // Rebuilding the tree resets expansion to defaults, so keep the user's state
        const QStringList expandedIds = m_navigatorPanel->expandedItemIds();
        m_navigatorPanel->loadProject(*project, core::ProjectManager::installedBookTypes());
        m_navigatorPanel->setExpandedItemIds(expandedIds);
        // The files no element has, after the elements: it keeps whether it was open
        m_navigatorPanel->setUnassignedFiles(pm.unassignedFiles(), pm.getProjectPath());
    }
    emit refreshNavigatorRequested();
}

void NavigatorCoordinator::refreshCardTrees() {
    if (m_navigatorPanel == nullptr || !m_navigatorPanel->cardTreesChanged()) {
        return;
    }
    // The cards that stand elsewhere show there, and the current item stays
    const QHash<QString, QString> before = m_navigatorPanel->cardTrees();
    const QString current = m_navigatorPanel->currentElementId();
    refreshNavigator();
    m_navigatorPanel->showMovedCards(before);
    m_navigatorPanel->restoreCurrentElement(current);
}

void NavigatorCoordinator::refreshTabTitle(const QString& elementId) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element == nullptr) {
        return;
    }
    // The "*" dirty indicator stays
    const QString title =
        m_dirtyChapters.value(elementId, false) ? "*" + element->title : element->title;
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        // The card For Publishers keeps its name whatever version it shows
        if (page->property("elementId").toString() == elementId &&
            qobject_cast<PublishingCardPanel*>(page) == nullptr) {
            DocumentWindows::setTabText(page, title);
        }
    }
}

void NavigatorCoordinator::refreshFirstPage(const QString& elementId) {
    // The texts after it may start on other pages too: all are placed again
    m_pageNumbers->refresh();
    if (auto* editor = DocumentWindows::of(*m_centralTabs).pageOf<EditorPanel>(elementId);
        editor != nullptr) {
        m_pageNumbers->apply(*editor, elementId);
    }
}

// =============================================================================
// The Properties panel on what the Navigator chose
// =============================================================================

void NavigatorCoordinator::onRequestProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Properties requested but no project open");
        return;
    }

    if (elementId.isEmpty() || elementId == "document") {
        logger.debug("NavigatorCoordinator: Showing project properties");
        m_propertiesPanel->showProjectProperties();
    } else {
        logger.debug("NavigatorCoordinator: Showing properties for element: {}",
                     elementId.toStdString());
        m_propertiesPanel->showChapterProperties(elementId);
    }
}

void NavigatorCoordinator::onRequestEndpaperProperties(const QString& side) {
    if (m_book.isProjectOpen()) {
        m_propertiesPanel->showEndpaperProperties(side);
    }
}

void NavigatorCoordinator::onRequestSectionProperties(core::BookPlace place) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Section properties requested but no project open");
        return;
    }
    logger.debug("NavigatorCoordinator: Showing section properties: {}",
                 core::bookPlaceName(place).toStdString());
    m_propertiesPanel->showSectionProperties(place);
}

void NavigatorCoordinator::onRequestPartProperties(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Part properties requested but no project open");
        return;
    }
    logger.debug("NavigatorCoordinator: Showing part properties: {}", partId.toStdString());
    m_propertiesPanel->showPartProperties(partId);
}

} // namespace kalahari::gui
