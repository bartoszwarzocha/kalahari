// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page_internal.h
/// @brief What the parts of Settings > Keyboard Shortcuts share: the items of the list, the
///        keys and the names of the commands, the width of a field (not part of the API of
///        ShortcutsPage)

#ifndef KALAHARI_GUI_SETTINGS_DETAIL_SHORTCUTS_PAGE_INTERNAL_H
#define KALAHARI_GUI_SETTINGS_DETAIL_SHORTCUTS_PAGE_INTERNAL_H

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"

#include <QLineEdit>
#include <QMargins>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QTreeWidgetItem>

#include <string>

namespace kalahari::gui::shortcuts_page {

/// @brief What an item of the list is
enum class ItemKind {
    Menu,        ///< A group of the commands of a menu
    Command,     ///< A command and its keys
    FixedGroup,  ///< A group of the keys no command can have
    FixedRow,    ///< A row of such a group
    NoMatch      ///< What the list says when the search leaves nothing in it
};

constexpr int KIND_ROLE = Qt::UserRole;       ///< ItemKind
constexpr int INDEX_ROLE = Qt::UserRole + 1;  ///< The command in m_entries, or the group
constexpr int ROW_ROLE = Qt::UserRole + 2;    ///< The row of the fixed group

/// @brief What an item of the list is
inline ItemKind kindOf(const QTreeWidgetItem* item) {
    return static_cast<ItemKind>(item->data(0, KIND_ROLE).toInt());
}

/// @brief Whether the item or its group is hidden by the search
inline bool isHiddenInList(const QTreeWidgetItem* item) {
    return item->isHidden() || (item->parent() != nullptr && item->parent()->isHidden());
}

/// @brief The keys of a command in a map of keys; none where it has none there
inline KeyboardShortcut keysIn(const CommandRegistry::ShortcutMap& keys,
                               const std::string& commandId) {
    const auto found = keys.find(commandId);
    return found != keys.end() ? found->second : KeyboardShortcut();
}

/// @brief A menu and its submenus and command as the page writes them: "File › Save"
inline QString pathOf(const QStringList& parts) {
    return parts.join(QStringLiteral(" › "));
}

/// @brief The width a line edit needs to show a text of a width whole
inline int lineEditWidth(const QLineEdit* field, int textWidth) {
    /// Room a line edit keeps beside its text
    constexpr int FIELD_TEXT_ROOM = 6;
    QStyleOptionFrame option;
    option.initFrom(field);
    option.lineWidth = field->style()->pixelMetric(QStyle::PM_DefaultFrameWidth, &option, field);
    const QMargins textMargins = field->textMargins();
    const QSize text(textWidth + FIELD_TEXT_ROOM + textMargins.left() + textMargins.right(),
                     field->sizeHint().height());
    return field->style()->sizeFromContents(QStyle::CT_LineEdit, &option, text, field).width();
}

}  // namespace kalahari::gui::shortcuts_page

#endif  // KALAHARI_GUI_SETTINGS_DETAIL_SHORTCUTS_PAGE_INTERNAL_H
