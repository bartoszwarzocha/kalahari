// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_expansion.cpp
/// @brief NavigatorPanel: the open nodes of a book, kept between sessions

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/busy_pulse.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>

#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

using navigator::ID_ROLE;
using navigator::isCardAbove;
using navigator::isWorkshopNode;
using navigator::typeOf;

namespace {

/// In a list of open items, the tree has the book and the Workshop as nodes of their own; a
/// list without it (saved before them) opens them
constexpr QLatin1String WORKSHOP_LAYOUT("layout:workshop");
/// The key of a node without an id in the list of open nodes starts with it:
/// "type:<type>:<text>"
constexpr QLatin1String TYPE_KEY("type:");
/// The key of a volume of a series or a node of it without an id starts with it
/// (bookNodeKey())
constexpr QLatin1String BOOK_KEY("book:");

/// The setting of the open nodes of project @p projectId
std::string expansionSetting(const QString& projectId) {
    return "navigator.expansion." + projectId.toStdString();
}

/// Whether the tree has one node of @p type, found by its type: the document, the book, each
/// section, the Workshop and the headers of the files, whose names change (a renamed book or
/// section)
bool isSingleType(const QString& type) {
    static const QStringList single{QStringLiteral("document"),
                                    QStringLiteral("book"),
                                    QStringLiteral("workshop"),
                                    QStringLiteral("section_frontmatter"),
                                    QStringLiteral("section_body"),
                                    QStringLiteral("section_backmatter"),
                                    QStringLiteral("book_files"),
                                    QStringLiteral("unassigned_files"),
                                    QStringLiteral("other_files")};
    return single.contains(type);
}

}  // namespace

void NavigatorPanel::saveExpansionState(const QString& projectId) const {
    if (projectId.isEmpty()) {
        return;
    }
    core::SettingsManager::getInstance().set(expansionSetting(projectId),
                                             expandedItemIds().join(QLatin1Char(',')).toStdString());
}

void NavigatorPanel::restoreExpansionState(const QString& projectId) {
    auto& settings = core::SettingsManager::getInstance();
    if (projectId.isEmpty() || !settings.hasKey(expansionSetting(projectId))) {
        return;
    }
    // An empty value is a valid state: everything collapsed
    const auto value = settings.get<std::string>(expansionSetting(projectId), "");
    setExpandedItemIds(QString::fromStdString(value).split(QLatin1Char(','), Qt::SkipEmptyParts));
}

QStringList NavigatorPanel::expandedItemIds() const {
    QStringList expandedIds;
    for (int i = 0; i < m_treeWidget->topLevelItemCount(); ++i) {
        collectExpandedIds(m_treeWidget->topLevelItem(i), expandedIds);
    }
    // The list knows the nodes of the book and of the Workshop (setExpandedItemIds())
    if (m_treeWidget->topLevelItemCount() > 0) {
        expandedIds.append(WORKSHOP_LAYOUT);
    }
    return expandedIds;
}

void NavigatorPanel::setExpandedItemIds(const QStringList& ids) {
    // The nodes open by default (the document, the body, the parts) close too, else a
    // collapsed part would open again with every load
    m_treeWidget->collapseAll();
    expandItemsById(ids);

    // A list saved before the book and the Workshop had nodes of their own opens them, and
    // the groups of the Workshop and the cards with cards under them, as a new book shows
    // them: the kinds of the Materials stay collapsed
    if (ids.contains(WORKSHOP_LAYOUT)) {
        return;
    }
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        const QString type = typeOf(*it);
        const std::optional<QString> list = materialListOf(*it);
        if (type == QLatin1String("book") ||
            (isWorkshopNode(type) && (!list || list->isEmpty())) || isCardAbove(*it)) {
            (*it)->setExpanded(true);
        }
    }
}

void NavigatorPanel::collectExpandedIds(QTreeWidgetItem* item, QStringList& expandedIds) const {
    QList<QTreeWidgetItem*> nodes = navigator::nodesUnder(item);
    nodes.prepend(item);
    for (const QTreeWidgetItem* node : std::as_const(nodes)) {
        if (!node->isExpanded()) {
            continue;
        }
        // A node with an id by its id; a volume of a series or a section of it by its key
        // ("book:<book id>:<type>"); another node without an id by its type and its text
        // ("type:<type>:<text>")
        const QString elementId = node->data(0, ID_ROLE).toString();
        const QString type = typeOf(node);
        if (!elementId.isEmpty()) {
            expandedIds.append(elementId);
        } else if (const QString key = bookNodeKey(node); !key.isEmpty()) {
            expandedIds.append(key);
        } else if (!type.isEmpty()) {
            expandedIds.append(TYPE_KEY + type + QLatin1Char(':') + node->text(0));
        }
    }
}

void NavigatorPanel::expandItemsById(const QStringList& ids) {
    for (const QString& id : ids) {
        // A spinner that waits for the book turns meanwhile (test of 24.11)
        core::BusyPulse::beat();
        if (QTreeWidgetItem* item = itemOfExpandedId(id)) {
            item->setExpanded(true);
        }
    }
}

QTreeWidgetItem* NavigatorPanel::itemOfExpandedId(const QString& id) const {
    if (id.startsWith(BOOK_KEY)) {
        return itemOfBookNodeKey(id);
    }
    if (!id.startsWith(TYPE_KEY)) {
        return findItemByElementId(id);
    }
    // "type:<type>:<text>", where the text may have colons
    const QStringList parts = id.split(QLatin1Char(':'));
    if (parts.size() < 3) {
        return nullptr;
    }
    return findItemByTypeAndText(parts.at(1), parts.mid(2).join(QLatin1Char(':')));
}

QTreeWidgetItem* NavigatorPanel::findItemByTypeAndText(const QString& elementType,
                                                        const QString& text) const {
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        if (typeOf(*it) == elementType && (isSingleType(elementType) || (*it)->text(0) == text)) {
            return *it;
        }
    }
    return nullptr;
}

}  // namespace kalahari::gui
