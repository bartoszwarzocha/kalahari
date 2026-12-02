// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_element_tree.cpp
/// @brief The elements of a list of a book project together with the elements inside them

#include <kalahari/core/book_project.h>
#include <kalahari/core/element_tree.h>

#include <catch2/catch_test_macros.hpp>

#include <QList>
#include <QString>
#include <QStringList>

using kalahari::core::allElementsIn;
using kalahari::core::ProjectElement;

namespace {

/// An element @p id with the elements @p inside
ProjectElement elementOf(const QString& id, const QList<ProjectElement>& inside = {}) {
    ProjectElement element;
    element.id = id;
    element.elements = inside;
    return element;
}

/// The ids of @p elements, in their order
QStringList idsOf(const QList<const ProjectElement*>& elements) {
    QStringList ids;
    for (const ProjectElement* element : elements) {
        ids.append(element->id);
    }
    return ids;
}

} // namespace

TEST_CASE("An element comes before the elements inside it, they before its next sibling",
          "[core][element_tree]") {
    const QList<ProjectElement> list{
        elementOf(QStringLiteral("part"),
                  {elementOf(QStringLiteral("chapter 1"), {elementOf(QStringLiteral("scene"))}),
                   elementOf(QStringLiteral("chapter 2"))}),
        elementOf(QStringLiteral("epilogue"))};
    CHECK(idsOf(allElementsIn(list)) == QStringList{QStringLiteral("part"),
                                                     QStringLiteral("chapter 1"),
                                                     QStringLiteral("scene"),
                                                     QStringLiteral("chapter 2"),
                                                     QStringLiteral("epilogue")});
}

TEST_CASE("An empty list has no elements", "[core][element_tree]") {
    CHECK(allElementsIn({}).isEmpty());
}
