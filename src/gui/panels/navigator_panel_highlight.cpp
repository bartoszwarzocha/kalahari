// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_highlight.cpp
/// @brief NavigatorPanel: the node of the text open in the editor, and the nodes the program
///        shows

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QBrush>
#include <QPalette>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>

namespace kalahari::gui {

using navigator::sectionPlaceOf;
using navigator::typeOf;

namespace {

/// How much of the color of the selection the node of the open text has (of 255)
constexpr int HIGHLIGHT_ALPHA = 100;

/// Open the nodes above @p item
void openAbove(const QTreeWidgetItem* item) {
    for (QTreeWidgetItem* parent = item->parent(); parent != nullptr; parent = parent->parent()) {
        parent->setExpanded(true);
    }
}

}  // namespace

void NavigatorPanel::highlightElement(const QString& elementId) {
    clearHighlight();
    QTreeWidgetItem* item = findItemByElementId(elementId);
    if (item == nullptr) {
        return;
    }
    m_highlightedItem = item;
    item->setBackground(0, QBrush(m_highlightColor));
    openAbove(item);
    m_treeWidget->scrollToItem(item, QAbstractItemView::EnsureVisible);
}

void NavigatorPanel::clearHighlight() {
    if (m_highlightedItem != nullptr) {
        m_highlightedItem->setBackground(0, QBrush());
        m_highlightedItem = nullptr;
    }
}

void NavigatorPanel::updateHighlightColor() {
    // The color of the selection of the theme, half seen through
    QColor highlight = core::ThemeManager::getInstance()
                           .getCurrentTheme()
                           .palette.toQPalette()
                           .highlight()
                           .color();
    highlight.setAlpha(HIGHLIGHT_ALPHA);
    m_highlightColor = highlight;
    if (m_highlightedItem != nullptr) {
        m_highlightedItem->setBackground(0, QBrush(m_highlightColor));
    }
    // The files that no element has stay grey in the colors of the theme
    updateUnassignedLook();
}

void NavigatorPanel::revealElement(const QString& elementId) {
    QTreeWidgetItem* item = findItemByElementId(elementId);
    // A material its kind does not show: its kind, and its card in the Properties panel
    const bool material = item == nullptr;
    if (material) {
        item = materialKindItemOf(elementId);
    }
    if (item == nullptr) {
        return;
    }
    openAbove(item);
    m_treeWidget->setCurrentItem(item);
    m_treeWidget->scrollToItem(item, QAbstractItemView::EnsureVisible);
    if (material) {
        emit requestProperties(elementId);
    }
}

QTreeWidgetItem* NavigatorPanel::materialKindItemOf(const QString& elementId) const {
    const core::ProjectElement* element = m_book.findElement(elementId);
    const core::KindRef kind =
        element != nullptr ? core::ProjectManager::kindOf(*element) : core::KindRef{};
    if (!kind) {
        return nullptr;
    }
    const QString list = kind.reference();
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        if (materialListOf(*it) == list) {
            return *it;
        }
    }
    return nullptr;
}

void NavigatorPanel::revealSection(core::BookPlace place) {
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        if (sectionPlaceOf(typeOf(*it)) == place) {
            openAbove(*it);
            m_treeWidget->setCurrentItem(*it);
            m_treeWidget->scrollToItem(*it, QAbstractItemView::EnsureVisible);
            return;
        }
    }
}

}  // namespace kalahari::gui
