// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_internal.h
/// @brief What the source files of NavigatorPanel share (not part of its API): the roles of
///        the nodes of the tree, the questions about a node and the keys of its commands

#ifndef KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_PANEL_INTERNAL_H
#define KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_PANEL_INTERNAL_H

#include "kalahari/core/book_project.h"

#include <QIcon>
#include <QKeyCombination>
#include <QList>
#include <QString>
#include <Qt>

#include <optional>

class QTreeWidgetItem;

namespace kalahari::gui::navigator {

// The roles of the nodes, each its own number

/// The id of the node: of an element, of a group of the Workshop ("workshop:materials"), the
/// path of a file outside the book; empty for the project, the book and its sections
constexpr int ID_ROLE = Qt::UserRole;
/// The type of the node: "text_element", "section_body", "workshop_group"...
constexpr int TYPE_ROLE = Qt::UserRole + 1;
/// Icon id of ArtProvider for the item (elements; other items take theirs from their type)
constexpr int ICON_ROLE = Qt::UserRole + 2;
/// Kind of an element with the package that defines it, e.g. "kalahari.base:chapter"
constexpr int KIND_ROLE = Qt::UserRole + 3;
/// Title of an element, without the status and modified marks
constexpr int TITLE_ROLE = Qt::UserRole + 4;
/// Package of an element's kind that the program does not have: the book's card of it has the
/// icon of the kind (ICON_ROLE)
constexpr int CARD_ROLE = Qt::UserRole + 5;
/// The element is of the Workshop: no status, not dragged
constexpr int WORKSHOP_ROLE = Qt::UserRole + 6;
/// The number of the elements of the Materials of the Workshop, and of each of its groups,
/// which the tree shows at the right of the name
constexpr int COUNT_ROLE = Qt::UserRole + 7;
/// The color of a card (core::CardData::color) as a dot at the right of its row, while the
/// setting core::CardColors::NAVIGATOR_DOT_SETTING shows it
constexpr int COLOR_ROLE = Qt::UserRole + 8;
/// The id of the book of the node of a book or of a volume of a series
constexpr int BOOK_ROLE = Qt::UserRole + 9;
/// A note at the right of the row, grey as a number: "in the plan" of a text without a file
constexpr int NOTE_ROLE = Qt::UserRole + 10;

/// @brief The type of @p item (TYPE_ROLE): "text_element", "section_body"...
[[nodiscard]] QString typeOf(const QTreeWidgetItem* item);

/// @brief Let @p item be dragged in the tree (@p dragged) and take the nodes dropped on it
/// (@p takesDrops), or not
void setDragAndDrop(QTreeWidgetItem* item, bool dragged, bool takesDrops);

/// @brief All the nodes under @p item, at any depth, in the order of the tree (each node
/// before the nodes under it); without @p item
[[nodiscard]] QList<QTreeWidgetItem*> nodesUnder(const QTreeWidgetItem* item);

/// @brief Whether an item of @p type is an element of the book
[[nodiscard]] bool isElementType(const QString& type);

/// @brief Whether an item of @p type is a node of the Workshop: the Workshop or a group of it
[[nodiscard]] bool isWorkshopNode(const QString& type);

/// @brief Whether @p item is a card with cards under it in its tree: the only element of the
/// Workshop with a text and elements under it
[[nodiscard]] bool isCardAbove(const QTreeWidgetItem* item);

/// @brief The part of the book of a section item of @p type; none for another item
[[nodiscard]] std::optional<core::BookPlace> sectionPlaceOf(const QString& type);

/// @brief The keys of Add... on a node of the Navigator, as in the editor: Ctrl+Shift+Enter
[[nodiscard]] QKeyCombination addKeys();

/// @brief The keys of Version History... on a text of the Navigator, as of the command in the
/// File menu: Alt+Shift+H (Cmd+Option+Shift+H on macOS)
[[nodiscard]] QKeyCombination versionHistoryKeys();

/// @brief Where Move Up (@p up) or Move Down takes element @p elementId of @p book from the
/// start or the end of its list, where its kind can be (@p places, of movePlacesOf()): before
/// or after its group; else to the end of the nearest section before it or the start of the
/// nearest one after it, or, in a book without sections, one step up or down in the one list
/// of its three sections. None when its kind cannot be there.
[[nodiscard]] std::optional<core::ElementPlace> placeBeyondList(
    const core::BookProject& project, const core::ProjectBook* book,
    const QList<core::ElementPlace>& places, const QString& elementId, bool up);

}  // namespace kalahari::gui::navigator

#endif  // KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_PANEL_INTERNAL_H
