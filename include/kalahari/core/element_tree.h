// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file element_tree.h
/// @brief The elements of a list of a book project together with the elements inside them

#ifndef KALAHARI_CORE_ELEMENT_TREE_H
#define KALAHARI_CORE_ELEMENT_TREE_H

#include <kalahari/core/book_project.h>

#include <QList>

namespace kalahari::core {

/// @brief @p elements and every element inside them, at any depth
///
/// In the order of the tree: each element before the elements inside it, which come before its
/// next sibling (as the Navigator lists them from the top).
/// @param elements A list of a part of a book, of the Workshop or of a group
[[nodiscard]] QList<const ProjectElement*> allElementsIn(const QList<ProjectElement>& elements);

} // namespace kalahari::core

#endif // KALAHARI_CORE_ELEMENT_TREE_H
