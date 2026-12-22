// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file element_tree.h
/// @brief The elements of a list of a book project, or of the whole project, together with the
///        elements inside them

#ifndef KALAHARI_CORE_ELEMENT_TREE_H
#define KALAHARI_CORE_ELEMENT_TREE_H

#include <kalahari/core/book_project.h>

#include <QList>

#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::core {

/// @brief @p elements and every element inside them, at any depth
///
/// In the order of the tree: each element before the elements inside it, which come before its
/// next sibling (as the Navigator lists them from the top).
/// @param elements A list of a part of a book, of the Workshop or of a group
[[nodiscard]] QList<const ProjectElement*> allElementsIn(const QList<ProjectElement>& elements);

/// @brief @p elements and every element inside them, at any depth, in the same order, to change
///
/// The elements may change, but not the lists they are in: the pointers are to the lists.
[[nodiscard]] QList<ProjectElement*> allElementsIn(QList<ProjectElement>& elements);

/// @brief Every element of @p book: of its front matter, main text and back matter, then its
///        files outside its text
///
/// Each list in the order of allElementsIn(); the text is then in its reading order.
[[nodiscard]] QList<const ProjectElement*> allElementsOf(const ProjectBook& book);

/// @brief Every element of @p book, in the same order, to change
///
/// The elements may change, but not the lists they are in: the pointers are to the lists.
[[nodiscard]] QList<ProjectElement*> allElementsOf(ProjectBook& book);

/// @brief Every element of @p project: of each book its front matter, main text, back matter
///        and files outside its text, then the elements of the Workshop
///
/// Each list in the order of allElementsIn(); a book's text is then in its reading order.
[[nodiscard]] QList<const ProjectElement*> allElementsOf(const BookProject& project);

/// @brief Every element of @p project, in the same order, to change
///
/// The elements may change, but not the lists they are in: the pointers are to the lists.
[[nodiscard]] QList<ProjectElement*> allElementsOf(BookProject& project);

/// @brief Visit @p elements and every element inside them, at any depth, in the order of
///        allElementsIn(), each with the value that the visit of the element holding it gave
///
/// For what mirrors the tree of the elements, such as the items of a tree view or the rows of
/// a list with their depth.
/// @param top The value of the elements of @p elements
/// @param visit Called as `visit(element, value)` with the value of the element that holds
///        it; what it returns is the value of the elements inside it
template <typename Value, typename Visit>
void walkElementTree(const QList<ProjectElement>& elements, const Value& top, Visit visit) {
    // The elements still to visit, each with its value, the next one last
    std::vector<std::pair<const ProjectElement*, Value>> waiting;
    const auto wait = [&waiting](const QList<ProjectElement>& list, const Value& value) {
        for (const ProjectElement& element : std::views::reverse(list)) {
            waiting.emplace_back(&element, value);
        }
    };
    wait(elements, top);
    while (!waiting.empty()) {
        const auto [element, value] = waiting.back();
        waiting.pop_back();
        wait(element->elements, visit(*element, value));
    }
}

} // namespace kalahari::core

#endif // KALAHARI_CORE_ELEMENT_TREE_H
