// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file element_tree.cpp
/// @brief The elements of a list of a book project together with the elements inside them

#include <kalahari/core/element_tree.h>

#include <kalahari/core/book_project.h>

#include <QList>

#include <ranges>

namespace kalahari::core {

QList<const ProjectElement*> allElementsIn(const QList<ProjectElement>& elements) {
    QList<const ProjectElement*> all;
    // Depth first: the elements still to take, the next one last
    QList<const ProjectElement*> waiting;
    const auto wait = [&waiting](const QList<ProjectElement>& list) {
        for (const ProjectElement& element : std::views::reverse(list)) {
            waiting.append(&element);
        }
    };
    wait(elements);
    while (!waiting.isEmpty()) {
        const ProjectElement* element = waiting.takeLast();
        all.append(element);
        wait(element->elements);
    }
    return all;
}

} // namespace kalahari::core
