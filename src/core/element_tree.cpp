// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file element_tree.cpp
/// @brief The elements of a list of a book project, or of the whole project, together with the
///        elements inside them

#include <kalahari/core/element_tree.h>

#include <kalahari/core/book_project.h>

#include <QList>

#include <ranges>

namespace kalahari::core {

namespace {

/// Append @p elements and every element inside them to @p all, depth first: each element before
/// the elements inside it, which come before its next sibling. @p List is a const list for
/// elements that do not change.
template <typename List, typename Element>
void appendTree(List& elements, QList<Element*>& all) {
    // The elements still to take, the next one last
    QList<Element*> waiting;
    const auto wait = [&waiting](List& list) {
        for (Element& element : std::views::reverse(list)) {
            waiting.append(&element);
        }
    };
    wait(elements);
    while (!waiting.isEmpty()) {
        Element* element = waiting.takeLast();
        all.append(element);
        wait(element->elements);
    }
}

/// Every element of @p book: its sections, then its files outside its text
template <typename Book, typename Element>
void appendBook(Book& book, QList<Element*>& all) {
    for (auto* list : {&book.frontElements, &book.mainElements, &book.backElements, &book.files}) {
        appendTree(*list, all);
    }
}

}  // namespace

QList<const ProjectElement*> allElementsIn(const QList<ProjectElement>& elements) {
    QList<const ProjectElement*> all;
    appendTree(elements, all);
    return all;
}

QList<ProjectElement*> allElementsIn(QList<ProjectElement>& elements) {
    QList<ProjectElement*> all;
    appendTree(elements, all);
    return all;
}

QList<const ProjectElement*> allElementsOf(const ProjectBook& book) {
    QList<const ProjectElement*> all;
    appendBook(book, all);
    return all;
}

QList<ProjectElement*> allElementsOf(ProjectBook& book) {
    QList<ProjectElement*> all;
    appendBook(book, all);
    return all;
}

QList<const ProjectElement*> allElementsOf(const BookProject& project) {
    QList<const ProjectElement*> all;
    for (const ProjectBook& book : project.books) {
        appendBook(book, all);
    }
    appendTree(project.workshop.elements, all);
    return all;
}

QList<ProjectElement*> allElementsOf(BookProject& project) {
    QList<ProjectElement*> all;
    for (ProjectBook& book : project.books) {
        appendBook(book, all);
    }
    appendTree(project.workshop.elements, all);
    return all;
}

} // namespace kalahari::core
