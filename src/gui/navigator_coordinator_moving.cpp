// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_moving.cpp
/// @brief NavigatorCoordinator: the elements moved – up and down their lists, to another place
///        of the book or to another volume of a series

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/move_element_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"

#include <QDialog>
#include <QHash>
#include <QList>
#include <QStatusBar>
#include <QString>
#include <QWidget>

namespace kalahari::gui {

void NavigatorCoordinator::onRequestMove(const QString& elementId, int direction) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    if (project == nullptr) {
        logger.warn("NavigatorCoordinator: Move requested but no project open");
        return;
    }

    // An element moves within its list: a section of the book or a part
    qsizetype index = -1;
    const QList<core::ProjectElement>* list = project->listOf(elementId, &index);
    if (list == nullptr) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        return;
    }
    const qsizetype newIndex = index + direction;
    if (newIndex < 0 || newIndex >= list->size()) {
        logger.debug("NavigatorCoordinator: Could not move element: {} (at boundary)",
                     elementId.toStdString());
        return;
    }

    // ProjectManager saves the project at once
    if (!pm.moveElement(elementId, newIndex)) {
        logger.error("NavigatorCoordinator: Failed to save the project after move");
        return;
    }
    logger.info("NavigatorCoordinator: Moved element {} from {} to {}",
                elementId.toStdString(), index, newIndex);

    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    m_statusBar->showMessage(direction < 0 ? tr("Moved up") : tr("Moved down"),
                             STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onElementMoved(const QString& elementId, int index) {
    auto& logger = core::Logger::getInstance();

    // ProjectManager saves the project at once
    if (m_book.moveElement(elementId, index)) {
        logger.info("NavigatorCoordinator: Moved element {} to place {}",
                    elementId.toStdString(), index);
        emit documentModified();
    } else {
        logger.error("NavigatorCoordinator: Failed to move element {}", elementId.toStdString());
    }

    // The tree shows the order of the project, also when the move failed
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
}

void NavigatorCoordinator::onRequestMoveTo(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    if (!m_book.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Move requested but no project open");
        return;
    }

    const dialogs::MoveElementDialog::Book book =
        dialogs::MoveElementDialog::openBook(m_book, elementId);
    if (book.sections.isEmpty()) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        refreshNavigator();
        return;
    }
    dialogs::MoveElementDialog dialog(book, core::ProjectManager::installedBookTypes(),
                                      qobject_cast<QWidget*>(parent()));
    if (dialog.exec() == QDialog::Accepted && dialog.movesElement()) {
        moveElementTo(elementId, dialog.place(), dialog.volume());
    }
}

void NavigatorCoordinator::onElementMovedTo(const QString& elementId,
                                            const core::ElementPlace& place,
                                            const QString& bookId) {
    moveElementTo(elementId, place, bookId);
}

void NavigatorCoordinator::moveElementTo(const QString& elementId,
                                         const core::ElementPlace& place,
                                         const QString& bookId) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    const core::ProjectElement* element = pm.findElement(elementId);
    if (element == nullptr) {
        logger.warn("NavigatorCoordinator: Element not found for move: {}",
                    elementId.toStdString());
        refreshNavigator();
        return;
    }
    const QString title = element->title;
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, *element)}};

    // ProjectManager saves the project at once
    if (!pm.moveElementTo(elementId, place, bookId)) {
        logger.error("NavigatorCoordinator: Failed to move element {}", elementId.toStdString());
        refreshNavigator();
        //: In Polish: Nie udało się przenieść {kind:genitive}
        dialogs::MessageDialog::warning(qobject_cast<QWidget*>(parent()),
                                        core::fillWords(tr("Move {Kind} Failed"), nouns),
                                        tr("The changes in the book could not be saved. The "
                                           "program's log has the details."));
        return;
    }

    // The element is shown at its new place, also inside a collapsed part
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    m_propertiesPanel->refresh();
    //: %1: the title of the element. In Polish: Przeniesiono {kind:accusative}: %1
    m_statusBar->showMessage(core::fillWords(tr("{Kind} moved: %1"), nouns).arg(title),
                             STATUS_MESSAGE_MS);
    emit documentModified();
}

} // namespace kalahari::gui
