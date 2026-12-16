// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_filter.cpp
/// @brief NavigatorPanel: the filter of the tree by text and by type

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QComboBox>
#include <QLineEdit>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>

#include <ranges>

namespace kalahari::gui {

using navigator::ID_ROLE;
using navigator::KIND_ROLE;
using navigator::typeOf;

namespace {

/// Whether an item of @p type holds other items: the project, the book, its sections, groups,
/// the Workshop and its groups...
bool isContainerType(const QString& type) {
    static const QStringList containers{QStringLiteral("document"),
                                        QStringLiteral("book"),
                                        QStringLiteral("section_frontmatter"),
                                        QStringLiteral("section_body"),
                                        QStringLiteral("section_backmatter"),
                                        QStringLiteral("group_element"),
                                        QStringLiteral("book_files"),
                                        QStringLiteral("workshop"),
                                        QStringLiteral("workshop_shelf"),
                                        QStringLiteral("workshop_group"),
                                        QStringLiteral("unassigned_files"),
                                        QStringLiteral("other_files")};
    return containers.contains(type);
}

/// Whether a node under @p item is shown
bool showsNodeUnder(const QTreeWidgetItem* item) {
    for (int i = 0; i < item->childCount(); ++i) {
        if (!item->child(i)->isHidden()) {
            return true;
        }
    }
    return false;
}

/// Whether node @p item of a file outside the book (its id is its path) or of an element of
/// the book is of kind @p kindId ("mindmap") or of a file with extension @p extension
bool isOfKindOrFile(const QTreeWidgetItem* item, const char* kindId, const char* extension) {
    if (typeOf(item) == QLatin1String("standalone_file")) {
        return item->data(0, ID_ROLE).toString().endsWith(QLatin1String(extension),
                                                          Qt::CaseInsensitive);
    }
    // The id of the element's kind, without its package: "mindmap"
    return item->data(0, KIND_ROLE).toString().section(QLatin1Char(':'), -1) ==
           QLatin1String(kindId);
}

}  // namespace

void NavigatorPanel::filterTree(const QString& text) {
    // Both filters empty: all the nodes are shown
    const bool all = text.isEmpty() && m_currentFilterType == FilterType::All;
    const QString filterText = text.toLower();
    QList<QTreeWidgetItem*> nodes;
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        nodes.append(*it);
    }
    // Each node after the nodes under it, which a container needs to be shown
    for (QTreeWidgetItem* node : std::views::reverse(nodes)) {
        if (all) {
            node->setHidden(false);
        } else {
            filterItem(node, filterText);
        }
    }
}

void NavigatorPanel::clearFilter() {
    // The text that changes filters the tree again
    m_searchEdit->clear();
}

void NavigatorPanel::onTypeFilterChanged(int index) {
    m_currentFilterType = static_cast<FilterType>(m_typeFilter->itemData(index).toInt());
    filterTree(m_searchEdit->text());
}

bool NavigatorPanel::matchesTypeFilter(const QTreeWidgetItem* item) const {
    // The sections and the groups match, to show their nodes
    const QString type = typeOf(item);
    if (isContainerType(type)) {
        return true;
    }
    switch (m_currentFilterType) {
    case FilterType::TextFiles:
        // The texts: chapters and all front/back matter items with text, and the files of the
        // book outside its text
        return type == QLatin1String("text_element") || type == QLatin1String("book_file");
    case FilterType::MindMaps:
        return isOfKindOrFile(item, "mindmap", ".kmap");
    case FilterType::Timelines:
        return isOfKindOrFile(item, "timeline", ".ktl");
    case FilterType::OtherFiles:
        // The files of the book outside its text, the files outside the book and those of
        // "Unassigned Files"
        return type == QLatin1String("book_file") || type == QLatin1String("standalone_file") ||
               type == QLatin1String("unassigned_file");
    case FilterType::All:
        break;
    }
    return true;
}

void NavigatorPanel::filterItem(QTreeWidgetItem* item, const QString& filterText) const {
    // A container is shown when a node under it is; another node when it matches both the
    // text and the type
    const bool shownUnder = showsNodeUnder(item);
    const bool visible = isContainerType(typeOf(item))
                             ? shownUnder
                             : (filterText.isEmpty() ||
                                item->text(0).toLower().contains(filterText)) &&
                                   matchesTypeFilter(item);
    item->setHidden(!visible);
    // The nodes with matching nodes under them open
    if (shownUnder) {
        item->setExpanded(true);
    }
}

}  // namespace kalahari::gui
