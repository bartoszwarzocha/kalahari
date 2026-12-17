// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_lifecycle.cpp
/// @brief DocumentCoordinator: a book opened and closed in the window - its Navigator, its styles
///        and statistics, its files open outside it, and its tabs

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_database.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/statistics_collector.h"
#include "kalahari/editor/style_resolver.h"
#include "kalahari/gui/detail/document_coordinator_internal.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/book_dictionary_panel.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/material_list_panel.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/plot_board_panel.h"
#include "kalahari/gui/panels/preview_panel.h"

#include <QChar>
#include <QFileInfo>
#include <QStatusBar>
#include <QString>
#include <QTabWidget>

#include <memory>
#include <ranges>

namespace kalahari::gui {

using documents::EXPLANATION_MS;
using documents::EditorKind;
using documents::LONG_MESSAGE_MS;
using documents::SHORT_MESSAGE_MS;
using documents::editorsOfKind;
using documents::standaloneFileOf;

void DocumentCoordinator::onProjectOpened(const QString& projectPath) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    const core::BookProject* project = pm.project();

    if (project == nullptr) {
        logger.error("onProjectOpened: No project");
        return;
    }

    // The styles and the statistics of the book
    connectBookDatabase();

    // Update Navigator panel with the book's structure, and the files no element has; the
    // expansion state of the last session decides whether their item is open
    // A book open read-only is grey and takes no changes there
    m_readOnlyBarDismissed = false;
    m_navigatorPanel->setReadOnly(pm.isReadOnly());
    m_navigatorPanel->loadProject(*project, core::ProjectManager::installedBookTypes());
    m_navigatorPanel->setUnassignedFiles(pm.unassignedFiles(), pm.getProjectPath());

    // The items expanded when the book was closed last
    const QString projectId = navigatorStateId(projectPath);
    m_navigatorPanel->restoreExpansionState(projectId);
    logger.debug("Restored expansion state for project: {}", projectId.toStdString());

    // The title of the window names the book, and says whether it is read-only
    m_updateWindowTitle();

    // Log and status bar
    logger.info("Project opened: {}", projectPath.toStdString());
    m_statusBar->showMessage(tr("Book opened: %1").arg(projectPath), LONG_MESSAGE_MS);
    adoptBookFiles();
    updateStandaloneInfoBar();  // its message names the open project
    emit documentOpened();
}

void DocumentCoordinator::adoptBookFiles() {
    if (m_navigatorCoordinator == nullptr) {
        return;
    }

    QWidget* current = DocumentWindows::of(*m_centralTabs).frontPage();
    QStringList adopted;
    for (EditorPanel* file : editorsOfKind(m_book, *m_centralTabs, EditorKind::StandaloneFile)) {
        const core::ProjectElement* element = elementToOpen(file);
        if (element == nullptr) {
            continue;
        }
        const QString title = element->title;  // before the tab of the element opens
        EditorPanel* chapter = openAsElement(file, *element);
        if (chapter == nullptr) {
            continue;
        }
        if (current == file) {
            current = chapter;
        }
        adopted << title;
    }
    QTabWidget* currentTabs = current != nullptr ? DocumentWindows::tabsOf(current) : nullptr;
    if (currentTabs != nullptr) {
        currentTabs->setCurrentWidget(current);
    }
    if (!adopted.isEmpty()) {
        //: %1: the titles of the elements. In Polish: Pliki tej książki otwarte wcześniej
        //: osobno są teraz otwarte jako jej elementy: %1
        m_statusBar->showMessage(
            tr("Files of this book that were open on their own are open as its elements now: "
               "%1")
                .arg(adopted.join(QStringLiteral(", "))),
            EXPLANATION_MS);
    }
}

const core::ProjectElement* DocumentCoordinator::elementToOpen(const EditorPanel* file) const {
    const core::ProjectElement* element = m_book.elementWithFile(standaloneFileOf(file).path());
    if (element == nullptr || core::ProjectManager::formOf(*element) != core::ElementForm::Text) {
        return nullptr;
    }
    // A chapter of a book open read-only would not take the changes: the file keeps them in its
    // tab
    return isEditorDirty(file) && m_book.isReadOnly() ? nullptr : element;
}

EditorPanel* DocumentCoordinator::openAsElement(EditorPanel* file,
                                                const core::ProjectElement& element) {
    // The tab of the element opens, with the changes of the file's tab, and takes its place
    const QString path = standaloneFileOf(file).path();
    const QString elementId = element.id;
    const bool changed = isEditorDirty(file);
    const QString text = file->getContent();
    DocumentWindows& texts = DocumentWindows::of(*m_centralTabs);
    m_navigatorCoordinator->onElementSelected(elementId, element.title);
    auto* chapter = qobject_cast<EditorPanel*>(texts.frontPage());
    if (chapter == nullptr || chapter == file
        || chapter->property("elementId").toString() != elementId) {
        return nullptr;  // it could not be opened: the file stays in its tab
    }
    if (changed) {
        // The changes are the chapter's now, not saved yet: one edit, which undo takes back
        chapter->getBookEditor()->replaceWithKml(text);
    }
    // In the place of the file's tab, also in a window of its own
    if (QTabWidget* fileTabs = DocumentWindows::tabsOf(file)) {
        texts.moveTo(chapter, *fileTabs, fileTabs->indexOf(file));
    }
    DocumentWindows::removePage(file);
    file->deleteLater();
    m_standaloneFilePaths.removeAll(path);
    m_navigatorPanel->removeStandaloneFile(path);
    core::Logger::getInstance().info("The file {} is open as the element {} of the book",
                                     path.toStdString(), elementId.toStdString());
    return chapter;
}

void DocumentCoordinator::onProjectClosed() {
    // Already done when prepareForProjectClose() ran before, which is harmless
    disconnectBookDatabase();

    // The book's chapters close with it; their changes were saved or discarded before (also
    // those in windows of their own, which close with their last tab). So do the previews and
    // the cards of its materials, the lists of them, the page of its dictionary and its plot
    // board.
    const QList<QWidget*> pages = DocumentWindows::of(*m_centralTabs).pages();
    for (QWidget* widget : std::views::reverse(pages)) {
        const bool ofElement = qobject_cast<EditorPanel*>(widget) != nullptr ||
                               qobject_cast<PreviewPanel*>(widget) != nullptr ||
                               qobject_cast<MaterialCardPanel*>(widget) != nullptr;
        const bool ofBook = qobject_cast<MaterialListPanel*>(widget) != nullptr ||
                            qobject_cast<BookDictionaryPanel*>(widget) != nullptr ||
                            qobject_cast<PlotBoardPanel*>(widget) != nullptr;
        if ((ofElement && !widget->property("elementId").toString().isEmpty()) || ofBook) {
            DocumentWindows::removePage(widget);
            widget->deleteLater();
        }
    }

    // Clear Navigator panel, its modified indicators first (OpenSpec #00042 Phase 7.5)
    m_navigatorPanel->clearAllModifiedIndicators();
    m_navigatorPanel->clearDocument();
    m_navigatorPanel->setReadOnly(false);
    m_readOnlyBarDismissed = false;
    // What the info bar said of the book goes with it
    if (m_notice.anyTab) {
        clearNotice();
    }
    relistStandaloneFiles();  // they stay open without the book

    // Reset window title
    emit windowTitleChanged("Kalahari");

    // Clear chapter editing state via NavigatorCoordinator
    if (m_navigatorCoordinator != nullptr) {
        m_navigatorCoordinator->clearDirtyChapters();
        m_navigatorCoordinator->clearCurrentElement();
    }

    // Log and status bar
    core::Logger::getInstance().info("Project closed");
    m_statusBar->showMessage(tr("Book closed"), SHORT_MESSAGE_MS);
    updateStandaloneInfoBar();
    emit documentClosed();
}

QString DocumentCoordinator::navigatorStateId(const QString& projectPath) {
    // The full path of the book's folder, without the characters of paths
    QString id = QFileInfo(projectPath).absoluteFilePath();
    for (const QChar separator : {u'/', u'\\', u':', u' '}) {
        id.replace(separator, u'_');
    }
    return id;
}

bool DocumentCoordinator::saveNavigatorState() {
    const QString projectPath = m_book.getProjectPath();
    if (projectPath.isEmpty() || m_navigatorPanel == nullptr) {
        return false;
    }
    const QString projectId = navigatorStateId(projectPath);
    m_navigatorPanel->saveExpansionState(projectId);
    core::Logger::getInstance().debug("Saved expansion state for project: {}",
                                      projectId.toStdString());
    return true;
}

void DocumentCoordinator::prepareForProjectClose() {
    // The Navigator's expanded items while the project path is still known: closeProject()
    // clears the path before it emits projectClosed, so this cannot wait for onProjectClosed()
    if (saveNavigatorState()) {
        // Persist to disk immediately
        core::SettingsManager::getInstance().save();
    }
    disconnectBookDatabase();
}

void DocumentCoordinator::connectBookDatabase() {
    auto& logger = core::Logger::getInstance();
    core::ProjectDatabase* database = m_book.getDatabase();
    if (database == nullptr || !database->isOpen()) {
        logger.warn("Project database not available for StyleResolver/StatisticsCollector");
        return;
    }

    // OpenSpec #00042 Task 7.6: the styles of the book
    if (!m_styleResolver) {
        m_styleResolver = std::make_unique<editor::StyleResolver>(this);
    }
    m_styleResolver->setDatabase(database);
    m_styleResolver->reloadFromDatabase();

    // OpenSpec #00042 Task 7.7: the statistics of the writing session, also of the editors
    // that NavigatorCoordinator opens later
    if (!m_statisticsCollector) {
        m_statisticsCollector = std::make_unique<editor::StatisticsCollector>(this);
    }
    m_statisticsCollector->setDatabase(database);
    m_statisticsCollector->startSession();
    if (m_navigatorCoordinator != nullptr) {
        m_navigatorCoordinator->setStatisticsCollector(m_statisticsCollector.get());
    }
    logger.info("StyleResolver and StatisticsCollector connected to the project database, "
                "session started");
}

void DocumentCoordinator::disconnectBookDatabase() {
    // The statistics session ends BEFORE the database is closed: StatisticsCollector writes
    // the statistics to it, and would use a dangling pointer once ProjectManager destroys it.
    // Ending a session that has ended does nothing.
    if (m_statisticsCollector) {
        if (m_navigatorCoordinator != nullptr) {
            m_navigatorCoordinator->setStatisticsCollector(nullptr);
        }
        m_statisticsCollector->endSession();
        m_statisticsCollector->setDatabase(nullptr);
    }
    if (m_styleResolver) {
        m_styleResolver->setDatabase(nullptr);
        m_styleResolver->invalidateCache();
    }
}

} // namespace kalahari::gui
