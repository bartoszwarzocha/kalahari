// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_grouping.cpp
/// @brief NavigatorCoordinator: the groups the Navigator shows – the sections of the book, shown
///        or hidden, with their names, and the cards of the Workshop in Libraries or not

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"

#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QWidget>

namespace kalahari::gui {

namespace {

/// What a change of the sections of the book does in the Navigator
enum class SectionsChange {
    Shown,    ///< The sections show
    Hidden,   ///< The sections no longer show
    Renamed,  ///< They have other names
};

/// What the sections @p sections do in place of @p previous
SectionsChange changeOf(const core::BookSections& previous, const core::BookSections& sections) {
    if (sections.shown && !previous.shown) {
        return SectionsChange::Shown;
    }
    if (!sections.shown && previous.shown) {
        return SectionsChange::Hidden;
    }
    return SectionsChange::Renamed;
}

/// The title of the message when @p change could not be saved
QString failedTitle(SectionsChange change) {
    switch (change) {
    case SectionsChange::Shown:
        return NavigatorCoordinator::tr("Show Sections Failed");
    case SectionsChange::Hidden:
        return NavigatorCoordinator::tr("Hide Sections Failed");
    case SectionsChange::Renamed:
        break;
    }
    return NavigatorCoordinator::tr("Rename Sections Failed");
}

/// What the status bar says after @p change
QString doneMessage(SectionsChange change) {
    switch (change) {
    case SectionsChange::Shown:
        return NavigatorCoordinator::tr("Sections shown");
    case SectionsChange::Hidden:
        return NavigatorCoordinator::tr("Sections hidden");
    case SectionsChange::Renamed:
        break;
    }
    return NavigatorCoordinator::tr("Sections renamed");
}

}  // namespace

void NavigatorCoordinator::onRequestShowSections(bool shown) {
    const core::ProjectBook* book = m_book.book();
    if (book == nullptr) {
        core::Logger::getInstance().warn(
            "NavigatorCoordinator: Show sections requested but no project open");
        return;
    }

    // The elements stay in their sections; only the Navigator shows them another way
    core::BookSections sections = book->sections();
    sections.shown = shown;
    onRequestSections(sections);
}

void NavigatorCoordinator::onRequestSections(const core::BookSections& sections) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    if (book == nullptr) {
        logger.warn("NavigatorCoordinator: Sections requested but no project open");
        return;
    }
    const core::BookSections previous = book->sections();
    if (sections == previous) {
        return;
    }

    const SectionsChange change = changeOf(previous, sections);
    if (!pm.setSections(sections)) {
        logger.error("NavigatorCoordinator: Failed to save the project after changing sections");
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()), failedTitle(change),
                                        tr("Failed to save changes."));
        m_propertiesPanel->refresh();  // its fields show the sections the book still has
        return;
    }
    logger.info("NavigatorCoordinator: Sections {}, names: {}",
                pm.book()->partsLayer ? "shown" : "hidden", pm.book()->sectionSet.toStdString());

    refreshNavigator();
    if (change == SectionsChange::Shown) {
        // The sections come back as when the book opens: the main one expanded
        QStringList expanded = m_navigatorPanel->expandedItemIds();
        expanded << QStringLiteral("type:section_body:%1")
                        .arg(pm.book()->sectionName(core::BookPlace::Main));
        m_navigatorPanel->setExpandedItemIds(expanded);
    }
    if (change == SectionsChange::Hidden &&
        m_propertiesPanel->currentPage() == PropertiesPanel::Page::Section) {
        // A hidden section has no item to show the properties of
        m_propertiesPanel->showProjectProperties();
    } else {
        m_propertiesPanel->refresh();
    }
    m_statusBar->showMessage(doneMessage(change), STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onRequestWorkshopGrouped(bool grouped) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        logger.warn("NavigatorCoordinator: Workshop grouping requested but no project open");
        return;
    }
    if (project->workshop.grouped == grouped) {
        return;
    }
    if (!pm.setWorkshopGrouped(grouped)) {
        logger.error("NavigatorCoordinator: Failed to save the project after grouping the "
                     "Workshop");
        //: In Polish: Nie udało się zmienić grupowania
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()),
                                        tr("Grouping Failed"), tr("Failed to save changes."));
        refreshNavigator();  // The check of its menu shows the Workshop as it still is
        return;
    }
    logger.info("NavigatorCoordinator: Workshop {}", grouped ? "grouped" : "not grouped");

    refreshNavigator();
    m_statusBar->showMessage(grouped
                                 //: In Polish: Warsztat jest pogrupowany
                                 ? tr("Workshop grouped")
                                 //: In Polish: Warsztat nie jest pogrupowany
                                 : tr("Workshop not grouped"),
                             STATUS_MESSAGE_MS);
    emit documentModified();
}

} // namespace kalahari::gui
