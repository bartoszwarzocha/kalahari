// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_elements.cpp
/// @brief NavigatorPanel: the nodes of the elements of the book, their titles and marks

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/busy_pulse.h"
#include "kalahari/core/card_data.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QColor>
#include <QFont>
#include <QTreeWidgetItem>

#include <utility>

namespace kalahari::gui {

using navigator::COLOR_ROLE;
using navigator::CARD_ROLE;
using navigator::ICON_ROLE;
using navigator::ID_ROLE;
using navigator::isCardAbove;
using navigator::KIND_ROLE;
using navigator::NOTE_ROLE;
using navigator::TITLE_ROLE;
using navigator::TYPE_ROLE;
using navigator::typeOf;
using navigator::WORKSHOP_ROLE;

namespace {

/// The type of the node of an element of @p form
QString itemTypeOf(core::ElementForm form) {
    switch (form) {
    case core::ElementForm::Group:
        return QStringLiteral("group_element");
    case core::ElementForm::Window:
        return QStringLiteral("window_element");
    case core::ElementForm::Text:
        break;
    }
    return QStringLiteral("text_element");
}

/// The name of @p status of a text in the menu Set Status; empty for the final one, which the
/// tree does not show. An unknown status is shown as it is, capitalized.
QString statusName(const QString& status) {
    if (status == QLatin1String("draft")) {
        return NavigatorPanel::tr("Draft");
    }
    if (status == QLatin1String("revision")) {
        return NavigatorPanel::tr("Revision");
    }
    if (status == QLatin1String("final") || status.isEmpty()) {
        return {};
    }
    return status.front().toUpper() + status.mid(1);
}

/// Show @p item as a text in the plan, without a file: in italics, "in the plan" at the right
void showPlanned(QTreeWidgetItem* item) {
    QFont italic = item->font(0);
    italic.setItalic(true);
    item->setFont(0, italic);
    //: At the right of a text in the plan, without a file, in the Navigator. In Polish: w
    //: planie
    item->setData(0, NOTE_ROLE, NavigatorPanel::tr("in the plan"));
    //: The tooltip of a text in the plan in the Navigator. In Polish: Rozdział w planie, bez
    //: pliku. Menu: Utwórz plik rozdziału
    item->setToolTip(0, NavigatorPanel::tr("A chapter in the plan, without a file. Menu: Create "
                                           "the Chapter File"));
}

}  // namespace

QTreeWidgetItem* NavigatorPanel::addSectionItem(QTreeWidgetItem* parent, const QString& title,
                                                const QString& sectionType) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, title);
    item->setData(0, ID_ROLE, QString());  // A section has no id
    item->setData(0, TYPE_ROLE, sectionType);
    item->setIcon(0, core::ArtProvider::getInstance().getIcon(getIconIdForType(sectionType),
                                                             core::IconContext::TreeView));
    // Sections take the drops of their elements; they are dragged only to the links of a
    // material
    item->setFlags(item->flags() | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
    return item;
}

void NavigatorPanel::addElementItems(QTreeWidgetItem* parent,
                                     const QList<core::ProjectElement>& elements,
                                     const core::BookTypeRegistry& registry, bool workshop) {
    // The elements of each group under its item, the groups open
    QList<std::pair<QTreeWidgetItem*, const QList<core::ProjectElement>*>> waiting{
        {parent, &elements}};
    QList<QTreeWidgetItem*> groups;
    while (!waiting.isEmpty()) {
        const auto [at, list] = waiting.takeFirst();
        for (const core::ProjectElement& element : *list) {
            QTreeWidgetItem* item = addElementItem(at, element, registry, workshop);
            if (core::BookProject::formOf(registry, element) == core::ElementForm::Group) {
                waiting.append({item, &element.elements});
                groups << item;
            }
        }
    }
    for (QTreeWidgetItem* group : groups) {
        group->setExpanded(true);
    }
}

QTreeWidgetItem* NavigatorPanel::addElementItem(QTreeWidgetItem* parent,
                                                const core::ProjectElement& element,
                                                const core::BookTypeRegistry& registry,
                                                bool workshop) {
    // A spinner that waits for the book turns while the tree is made (test of 24.11)
    core::BusyPulse::beat();
    const core::ElementForm form = core::BookProject::formOf(registry, element);
    // A kind the program does not have shows its icon on the book's card of its package
    const bool cardKind = element.hasKind() && !core::BookProject::kindOf(registry, element);
    const QString iconId = iconIdOf(
        registry, element, cardKind ? m_book.packageCard(element.kind.packageId) : nullptr);

    // The elements of the Workshop have no status, and are in alphabetical order: they are
    // dragged only to the links of a material. A group takes the drops of its elements.
    const bool text = form == core::ElementForm::Text;
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, getDisplayTitle(element, text && !workshop,
                                     m_modifiedElements.contains(element.id)));
    item->setData(0, ID_ROLE, element.id);
    item->setData(0, TYPE_ROLE, itemTypeOf(form));
    item->setData(0, WORKSHOP_ROLE, workshop);
    item->setData(0, ICON_ROLE, iconId);
    item->setData(0, KIND_ROLE, element.kind.toString());
    item->setData(0, TITLE_ROLE, element.title);
    if (cardKind) {
        item->setData(0, CARD_ROLE, element.kind.packageId);
    }
    showCardColor(item, element);
    if (text && !workshop && element.hasKind() && element.file.isEmpty()) {
        showPlanned(item);
    }
    item->setIcon(0, itemIcon(item, iconId));
    Qt::ItemFlags flags = Qt::ItemIsDragEnabled;
    if (form == core::ElementForm::Group) {
        flags |= Qt::ItemIsDropEnabled;
    }
    item->setFlags((item->flags() & ~Qt::ItemIsDragEnabled & ~Qt::ItemIsDropEnabled) | flags);
    return item;
}

void NavigatorPanel::addBookFileItems(QTreeWidgetItem* parent,
                                      const QList<core::ProjectElement>& files) {
    if (files.isEmpty()) {
        return;
    }
    // Not dragged, and nothing is dropped on it: the files have no place in the text
    auto* group = new QTreeWidgetItem(parent);
    //: The item of the Navigator with the files of the book outside its text, such as notes,
    //: which the finished book does not have. In Polish: Inne pliki
    group->setText(0, tr("Other Files"));
    group->setData(0, ID_ROLE, QString());
    group->setData(0, TYPE_ROLE, QStringLiteral("book_files"));
    //: In Polish: Pliki trzymane razem z książką, które nie należą do jej treści: gotowa książka
    //: ich nie zawiera
    group->setToolTip(0, tr("Files kept with the book that are not part of its text: the "
                            "finished book does not have them"));
    group->setIcon(0, core::ArtProvider::getInstance().getIcon(
                          getIconIdForType(QStringLiteral("book_files")),
                          core::IconContext::TreeView));
    group->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);

    const QString iconId = getIconIdForType(QStringLiteral("book_file"));
    for (const core::ProjectElement& file : files) {
        auto* item = new QTreeWidgetItem(group);
        item->setText(0, getDisplayTitle(file, false, m_modifiedElements.contains(file.id)));
        item->setData(0, ID_ROLE, file.id);
        item->setData(0, TYPE_ROLE, QStringLiteral("book_file"));
        item->setData(0, ICON_ROLE, iconId);
        item->setData(0, TITLE_ROLE, file.title);
        item->setIcon(0, core::ArtProvider::getInstance().getIcon(iconId,
                                                                 core::IconContext::TreeView));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
    group->setExpanded(true);
}

QString NavigatorPanel::getDisplayTitle(const core::ProjectElement& element, bool isText,
                                        bool isModified) {
    QString title = element.title;
    // A text that is not final shows its status, with the names of the menu Set Status; a file
    // of the book outside its text has no status, nor has a text in the plan, without a file
    if (isText && element.hasKind() && !element.file.isEmpty()) {
        if (const QString status = statusName(core::ProjectManager::statusOf(element));
            !status.isEmpty()) {
            title += QStringLiteral(" [%1]").arg(status);
        }
    }
    // The "*" of unsaved changes is part of the title, so that it stays when the tree is made
    // again or the item is refreshed, and never goes into a new name
    if (isModified) {
        title.prepend(QLatin1Char('*'));
    }
    return title;
}

void NavigatorPanel::refreshItem(const QString& elementId) {
    if (elementId.isEmpty()) {
        return;
    }
    refreshSourcesCount();
    QTreeWidgetItem* item = findItemByElementId(elementId);
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (item == nullptr || element == nullptr) {
        return;
    }
    // The title with the status and the "*" of unsaved changes, as the tree was made; the
    // elements of the Workshop have no status
    const bool text = core::ProjectManager::formOf(*element) == core::ElementForm::Text;
    item->setText(0, getDisplayTitle(*element, text && !isWorkshopItem(item),
                                     m_modifiedElements.contains(elementId)));
    item->setData(0, TITLE_ROLE, element->title);
    showCardColor(item, *element);
    // In a group of the Workshop, or under a card of its tree
    if (const QTreeWidgetItem* parent = item->parent();
        parent != nullptr &&
        (typeOf(parent) == QLatin1String("workshop_group") || isCardAbove(parent))) {
        placeInWorkshopGroup(item);
    }
}

void NavigatorPanel::showCardColor(QTreeWidgetItem* item, const core::ProjectElement& element) {
    const bool shown = core::SettingsManager::getInstance().get<bool>(
        core::CardColors::NAVIGATOR_DOT_SETTING, true);
    const QColor color(element.card.color);
    item->setData(0, COLOR_ROLE, shown && color.isValid() ? QVariant(color) : QVariant());
}

void NavigatorPanel::setElementModified(const QString& elementId, bool isModified) {
    if (elementId.isEmpty()) {
        return;
    }
    // The "*" comes from getDisplayTitle() when refreshItem() gives the item its title
    const bool wasModified = m_modifiedElements.contains(elementId);
    if (isModified) {
        m_modifiedElements.insert(elementId);
    } else {
        m_modifiedElements.remove(elementId);
    }
    if (wasModified != isModified) {
        refreshItem(elementId);
    }
}

void NavigatorPanel::clearAllModifiedIndicators() {
    const QSet<QString> ids = std::exchange(m_modifiedElements, {});
    for (const QString& elementId : ids) {
        refreshItem(elementId);
    }
}

}  // namespace kalahari::gui
