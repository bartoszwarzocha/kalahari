// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_activation.cpp
/// @brief NavigatorPanel: a node chosen, activated or given keys – its page, its properties,
///        Rename and Delete

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/shortcut_rules.h"

#include <QEvent>
#include <QKeyEvent>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <optional>

namespace kalahari::gui {

using navigator::ID_ROLE;
using navigator::isElementType;
using navigator::sectionPlaceOf;
using navigator::TITLE_ROLE;
using navigator::typeOf;
using navigator::versionHistoryKeys;

namespace {

/// Whether @p key is Enter: the key of the main keyboard or that of the numeric keypad
bool isEnterKey(Qt::Key key) {
    return key == Qt::Key_Return || key == Qt::Key_Enter;
}

/// The command of the keys of a node of the tree
enum class NodeKey {
    None,        ///< Keys of no command of the node
    Add,         ///< Insert, Ctrl+Shift+Enter: Add...
    Rename,      ///< F2
    Delete,      ///< Delete
    Properties,  ///< Alt+Enter: its properties, with the keys in the Properties panel
    History      ///< Alt+Shift+H: Version History... of its text
};

/// The command of @p keys on a node
NodeKey nodeKeyOf(QKeyCombination keys) {
    const Qt::KeyboardModifiers modifiers = keys.keyboardModifiers();
    const bool enter = isEnterKey(keys.key());
    if ((keys.key() == Qt::Key_Insert && modifiers == Qt::NoModifier) ||
        (enter && modifiers == (Qt::ControlModifier | Qt::ShiftModifier))) {
        return NodeKey::Add;
    }
    if (enter && modifiers == Qt::AltModifier) {
        return NodeKey::Properties;
    }
    if (keys == QKeyCombination(Qt::Key_F2)) {
        return NodeKey::Rename;
    }
    if (keys == QKeyCombination(Qt::Key_Delete)) {
        return NodeKey::Delete;
    }
    return keys == versionHistoryKeys() ? NodeKey::History : NodeKey::None;
}

}  // namespace

void NavigatorPanel::onItemClicked(const QTreeWidgetItem* item) {
    // The book's dictionary, Materials and its kinds show their pages on tabs
    if (requestPageOf(item, false)) {
        return;
    }
    // A node of a volume makes it the current one. The card of a material is in the
    // Properties panel: it comes to the front
    chooseBookOf(item);
    if (requestPropertiesOf(item) && isMaterialItem(m_book, item)) {
        emit requestPropertiesPanel();
    }
}

void NavigatorPanel::onCurrentItemChanged(const QTreeWidgetItem* current) {
    updateAddButton();
    if (current == nullptr) {
        return;
    }
    // A node of a volume makes it the current one. As a click; a material chosen with the
    // keys brings its card to the front, one chosen by the program (a book opened, an element
    // shown) does not
    chooseBookOf(current);
    if (requestPropertiesOf(current) && isMaterialItem(m_book, current) &&
        m_treeWidget->hasFocus()) {
        emit requestPropertiesPanel();
    }
}

bool NavigatorPanel::requestPropertiesOf(const QTreeWidgetItem* item) {
    if (item == nullptr) {
        return false;
    }
    const QString elementId = item->data(0, ID_ROLE).toString();
    const QString type = typeOf(item);
    // The project and the book show the properties of the book, the node of a series those
    // of the series. Sections and groups emit with their type for aggregate statistics
    if (type == QLatin1String("document") || type == QLatin1String("book")) {
        requestBookProperties(type);
    } else if (const std::optional<core::BookPlace> place = sectionPlaceOf(type)) {
        emit requestSectionProperties(*place);
    } else if (type == QLatin1String("group_element")) {
        emit requestPartProperties(elementId);
    } else if (type == QLatin1String("text_element") || type == QLatin1String("book_file") ||
               (type == QLatin1String("window_element") && isWorkshopItem(item))) {
        emit requestProperties(elementId);
    } else {
        return false;
    }
    return true;
}

void NavigatorPanel::onItemActivated(const QTreeWidgetItem* item) {
    if (item == nullptr) {
        return;
    }
    const QString elementId = item->data(0, ID_ROLE).toString();
    const QString type = typeOf(item);
    if (type == QLatin1String("standalone_file")) {
        emit standaloneFileSelected(elementId);  // Its id is its path
        return;
    }
    // The book's dictionary, Materials and its kinds show their pages on tabs
    if (requestPageOf(item, true)) {
        return;
    }
    // A file that no element has shows its text; it opens in the editor once it is in the book
    if (type == QLatin1String("unassigned_file")) {
        emit requestPreviewUnassigned(elementId);
        return;
    }
    // Only text elements and the files of the book open in the editor; sections and groups
    // do not. A material of the Workshop opens as the settings say
    // (NavigatorCoordinator::onRequestOpenMaterial()), another window element on the tab of
    // the module that edits it (a mind map, a timeline).
    if (type == QLatin1String("text_element") || type == QLatin1String("book_file")) {
        emit elementSelected(elementId, item->data(0, TITLE_ROLE).toString());
    } else if (type == QLatin1String("window_element") && isWorkshopItem(item)) {
        openWindowElement(elementId, item->data(0, TITLE_ROLE).toString());
    }
}

void NavigatorPanel::openWindowElement(const QString& elementId, const QString& title) {
    const core::ProjectElement* element = m_book.findElement(elementId);
    const core::KindRef kind =
        element != nullptr ? core::ProjectManager::kindOf(*element) : core::KindRef{};
    if (kind && kind.kind->isMaterial()) {
        emit requestOpenMaterial(elementId);
    } else if (kind) {
        emit elementSelected(elementId, title);
    }
}

void NavigatorPanel::renameItem(const QTreeWidgetItem* item) {
    if (item == nullptr || !changeRefusal().isEmpty()) {
        return;
    }
    const QString type = typeOf(item);
    if (isElementType(type) || type == QLatin1String("book_file")) {
        emit requestRename(item->data(0, ID_ROLE).toString(),
                           item->data(0, TITLE_ROLE).toString());
    } else if (sectionPlaceOf(type)) {
        emit requestRenameSection(type);
    } else if (type == QLatin1String("book") || type == QLatin1String("workshop")) {
        emit requestRenameNode(type);
    }
}

void NavigatorPanel::deleteItem(const QTreeWidgetItem* item) {
    if (item == nullptr || !changeRefusal().isEmpty()) {
        return;
    }
    const QString type = typeOf(item);
    const QString id = item->data(0, ID_ROLE).toString();
    if (isElementType(type) || type == QLatin1String("book_file")) {
        emit requestDelete(id);
    } else if (type == QLatin1String("unassigned_file")) {
        emit requestDeleteUnassigned(id);
    }
}

bool NavigatorPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched != m_treeWidget ||
        (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress)) {
        return QWidget::eventFilter(watched, event);
    }
    // The keys of the current node; the same keys of the window's commands (Delete of the
    // Edit menu) wait while the tree has the keys
    auto* key = static_cast<QKeyEvent*>(event);
    const QKeyCombination keys = ShortcutRules::keysOf(key);
    const QTreeWidgetItem* item = m_treeWidget->currentItem();
    // A volume of a series: Alt+Up, Alt+Down and Delete
    if (runVolumeKey(keys, item, event->type() == QEvent::KeyPress)) {
        key->accept();
        return true;
    }
    // The versions of the text of the node; of the text in front (File > Version History...)
    // on any other node
    NodeKey command = nodeKeyOf(keys);
    if (command == NodeKey::History && versionsElementOf(item).isEmpty()) {
        command = NodeKey::None;
    }
    if (command == NodeKey::None) {
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::ShortcutOverride) {
        key->accept();
        return true;
    }
    switch (command) {
    case NodeKey::Properties:
        if (requestPropertiesOf(item)) {
            emit requestPropertiesPanel();
            emit requestPropertiesFocus();
        }
        break;
    case NodeKey::Add:
        addOn(item);
        break;
    case NodeKey::Rename:
        renameItem(item);
        break;
    case NodeKey::History:
        emit requestVersionHistory(versionsElementOf(item));
        break;
    case NodeKey::Delete:
        deleteItem(item);
        break;
    case NodeKey::None:
        break;
    }
    return true;
}

QString NavigatorPanel::versionsElementOf(const QTreeWidgetItem* item) const {
    if (item == nullptr) {
        return {};
    }
    const QString type = typeOf(item);
    if (type != QLatin1String("text_element") && type != QLatin1String("book_file")) {
        return {};
    }
    const QString elementId = item->data(0, ID_ROLE).toString();
    return m_book.versionsOf(elementId) ? elementId : QString();
}

}  // namespace kalahari::gui
