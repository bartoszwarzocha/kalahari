// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_renaming.cpp
/// @brief NavigatorCoordinator: the names the writer gives – of an element, of the nodes of the
///        book and of the Workshop, of a section of the book

#include "kalahari/gui/navigator_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/rename_element_dialog.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"

#include <QDialog>
#include <QLatin1String>
#include <QStatusBar>
#include <QString>
#include <QWidget>

#include <array>
#include <optional>

namespace kalahari::gui {

namespace {

/// A section of the book as the Navigator names its item, with its icon
struct SectionItem {
    const char* type;    ///< Type of the Navigator's item, e.g. "section_body"
    core::BookPlace place;
    const char* iconId;  ///< Icon of the item
};

constexpr std::array SECTION_ITEMS{
    SectionItem{.type = "section_frontmatter",
                .place = core::BookPlace::Front,
                .iconId = "structure.frontmatter"},
    SectionItem{.type = "section_body", .place = core::BookPlace::Main, .iconId = "structure.body"},
    SectionItem{.type = "section_backmatter",
                .place = core::BookPlace::Back,
                .iconId = "structure.backmatter"},
};

/// The section whose Navigator's item has type @p type, or nullptr
const SectionItem* sectionItem(const QString& type) {
    for (const SectionItem& section : SECTION_ITEMS) {
        if (type == QLatin1String(section.type)) {
            return &section;
        }
    }
    return nullptr;
}

/// The node of the book or of the Workshop, as Rename shows it
struct NamedNode {
    QString name;         ///< Its name now
    QString defaultName;  ///< Its name without one of the writer's own, in the program's language
    QString iconId;       ///< Its icon
};

/// The node @p itemType, "book" or "workshop", of the open book; none without it
std::optional<NamedNode> namedNode(const core::ProjectManager& book, const QString& itemType) {
    const core::BookProject* project = book.project();
    const core::ProjectBook* current = book.book();
    if (project == nullptr || current == nullptr) {
        return std::nullopt;
    }
    if (itemType == QLatin1String("workshop")) {
        return NamedNode{.name = NavigatorPanel::workshopName(*project),
                         .defaultName = NavigatorPanel::workshopName(core::BookProject{}),
                         .iconId = QStringLiteral("structure.workshop")};
    }
    if (itemType == QLatin1String("book")) {
        return NamedNode{.name = NavigatorPanel::bookName(*current),
                         .defaultName = NavigatorPanel::bookName(core::ProjectBook{}),
                         .iconId = QStringLiteral("structure.book")};
    }
    return std::nullopt;
}

/// The new name the writer gives @p name, with icon @p iconId, in the Rename window; none when
/// the writer cancels or keeps the name
std::optional<QString> askNewName(QWidget* window, const QString& name, const QString& iconId) {
    dialogs::RenameElementDialog dialog(name, iconId, window);
    if (dialog.exec() != QDialog::Accepted) {
        return std::nullopt;
    }
    QString newName = dialog.name();
    if (newName.isEmpty() || newName == name) {
        return std::nullopt;  // No change
    }
    return newName;
}

/// The writer is told that the new name could not be saved
void sayRenameFailed(QWidget* window) {
    dialogs::MessageDialog::warning(window, NavigatorCoordinator::tr("Rename Failed"),
                                    NavigatorCoordinator::tr("Failed to save changes."));
}

}  // namespace

void NavigatorCoordinator::onRequestRename(const QString& elementId, const QString& currentTitle) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    if (!pm.isProjectOpen()) {
        logger.warn("NavigatorCoordinator: Rename requested but no project open");
        return;
    }

    Q_UNUSED(currentTitle);  // display text is decorated; the clean title comes from the model

    // Resolve the target and read its REAL title from the model. The passed-in
    // currentTitle is the tree item's DISPLAY text, which carries decorations (the
    // "*" dirty indicator and a " [Status]" suffix); using it would leak those into
    // the renamed title (e.g. a doubled "[Draft]").
    const core::ProjectElement* element = pm.findElement(elementId);
    if (element == nullptr) {
        logger.warn("NavigatorCoordinator: Element not found for rename: {}",
                    elementId.toStdString());
        return;
    }

    // The new name starts as the clean title
    const std::optional<QString> newTitle = askNewName(
        window, element->title,
        NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), *element));
    if (!newTitle) {
        return;
    }

    // ProjectManager saves the project at once
    if (!pm.renameElement(elementId, *newTitle)) {
        logger.error("NavigatorCoordinator: Failed to save the project after rename");
        sayRenameFailed(window);
        return;
    }
    logger.info("NavigatorCoordinator: Renamed element '{}' to '{}'", elementId.toStdString(),
                newTitle->toStdString());

    // Refresh navigator and the open tab to show new name; in the Workshop the element goes
    // to the place of its new title
    refreshNavigator();
    m_navigatorPanel->revealElement(elementId);
    refreshTabTitle(elementId);

    m_statusBar->showMessage(tr("Renamed to '%1'").arg(*newTitle), STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onRequestRenameNode(const QString& itemType) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    const std::optional<NamedNode> node = namedNode(pm, itemType);
    if (!node) {
        logger.warn("NavigatorCoordinator: No node to rename: {}", itemType.toStdString());
        return;
    }
    const std::optional<QString> newName = askNewName(window, node->name, node->iconId);
    if (!newName) {
        return;
    }

    // The default name is no name of the writer's own: it follows the language of the program
    const QString name = *newName == node->defaultName ? QString() : *newName;
    const bool saved = itemType == QLatin1String("workshop") ? pm.setWorkshopName(name)
                                                             : pm.setBookName(name);
    if (!saved) {
        logger.error("NavigatorCoordinator: Failed to save the project after renaming the {}",
                     itemType.toStdString());
        sayRenameFailed(window);
        return;
    }
    logger.info("NavigatorCoordinator: Renamed the {} '{}' to '{}'", itemType.toStdString(),
                node->name.toStdString(), newName->toStdString());

    refreshNavigator();
    m_statusBar->showMessage(tr("Renamed to '%1'").arg(*newName), STATUS_MESSAGE_MS);
    emit documentModified();
}

void NavigatorCoordinator::onRequestRenameSection(const QString& sectionType) {
    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;
    auto* window = qobject_cast<QWidget*>(parent());

    const core::ProjectBook* book = pm.book();
    const SectionItem* section = sectionItem(sectionType);
    if (book == nullptr || section == nullptr) {
        logger.warn("NavigatorCoordinator: No section to rename: {}", sectionType.toStdString());
        return;
    }

    const QString currentName = book->sectionName(section->place);
    const std::optional<QString> newName =
        askNewName(window, currentName, QLatin1String(section->iconId));
    if (!newName) {
        return;
    }

    // The section gets the writer's own name; the other two keep the names they have
    core::BookSections sections = book->sections();
    sections.set = QString::fromLatin1(core::ProjectBook::CUSTOM_SECTIONS);
    sections.names.clear();
    for (const SectionItem& item : SECTION_ITEMS) {
        sections.names << (item.place == section->place ? *newName
                                                         : book->sectionName(item.place));
    }
    if (!pm.setSections(sections)) {
        logger.error("NavigatorCoordinator: Failed to save the project after renaming a section");
        sayRenameFailed(window);
        return;
    }
    logger.info("NavigatorCoordinator: Renamed section '{}' to '{}'", currentName.toStdString(),
                newName->toStdString());

    refreshNavigator();
    m_propertiesPanel->refresh();
    m_statusBar->showMessage(tr("Renamed to '%1'").arg(*newName), STATUS_MESSAGE_MS);
    emit documentModified();
}

} // namespace kalahari::gui
