// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_internal.h
/// @brief What the source files of MaterialList share (not part of its API): the kind of a
///        material and the materials of a list

#ifndef KALAHARI_GUI_DETAIL_MATERIAL_LIST_INTERNAL_H
#define KALAHARI_GUI_DETAIL_MATERIAL_LIST_INTERNAL_H

#include <QList>
#include <QString>

namespace kalahari::core {
class ProjectManager;
struct KindRef;
struct ProjectElement;
}  // namespace kalahari::core

namespace kalahari::gui::material_list {

/// @brief The id of kind @p kind of the base package, else empty: a kind of another package
///        has the columns of any kind
[[nodiscard]] QString baseKindOf(const core::KindRef& kind);

/// @brief The elements of the Workshop of the book open in @p book that list @p list has, in
///        their order
[[nodiscard]] QList<const core::ProjectElement*> elementsOf(const core::ProjectManager& book,
                                                            const QString& list);

}  // namespace kalahari::gui::material_list

#endif  // KALAHARI_GUI_DETAIL_MATERIAL_LIST_INTERNAL_H
