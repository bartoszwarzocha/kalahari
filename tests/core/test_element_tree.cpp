// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_element_tree.cpp
/// @brief The elements of a list of a book project, or of the whole project, together with the
///        elements inside them

#include <kalahari/core/book_project.h>
#include <kalahari/core/element_tree.h>

#include <catch2/catch_test_macros.hpp>

#include <QList>
#include <QString>
#include <QStringList>

#include <utility>

using kalahari::core::allElementsIn;
using kalahari::core::allElementsOf;
using kalahari::core::BookProject;
using kalahari::core::ProjectBook;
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
template <typename Element>
QStringList idsOf(const QList<Element*>& elements) {
    QStringList ids;
    for (const ProjectElement* element : elements) {
        ids.append(element->id);
    }
    return ids;
}

/// A book with an element in each of its lists: front matter, main text with a chapter in a
/// part, back matter and a file outside its text; @p name begins the ids
ProjectBook bookOf(const QString& name) {
    ProjectBook book;
    book.frontElements = {elementOf(name + QStringLiteral(" title page"))};
    book.mainElements = {
        elementOf(name + QStringLiteral(" part"), {elementOf(name + QStringLiteral(" chapter"))})};
    book.backElements = {elementOf(name + QStringLiteral(" afterword"))};
    book.files = {elementOf(name + QStringLiteral(" file"))};
    return book;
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

TEST_CASE("The elements of a list can be changed through the list of all of them",
          "[core][element_tree]") {
    QList<ProjectElement> list{
        elementOf(QStringLiteral("part"), {elementOf(QStringLiteral("chapter"))})};
    const QList<ProjectElement*> all = allElementsIn(list);
    REQUIRE(idsOf(all) == QStringList{QStringLiteral("part"), QStringLiteral("chapter")});
    all.at(1)->title = QStringLiteral("Changed");
    CHECK(list.first().elements.first().title == QStringLiteral("Changed"));
}

TEST_CASE("A book lists its front matter, main text, back matter, then its files",
          "[core][element_tree]") {
    ProjectBook book = bookOf(QStringLiteral("one"));
    const QStringList expected{QStringLiteral("one title page"), QStringLiteral("one part"),
                               QStringLiteral("one chapter"), QStringLiteral("one afterword"),
                               QStringLiteral("one file")};
    CHECK(idsOf(allElementsOf(std::as_const(book))) == expected);
    CHECK(idsOf(allElementsOf(book)) == expected);
}

TEST_CASE("A project lists the elements of each book, then those of the Workshop",
          "[core][element_tree]") {
    BookProject project;
    project.books = {bookOf(QStringLiteral("one")), bookOf(QStringLiteral("two"))};
    project.workshop.elements = {
        elementOf(QStringLiteral("characters"), {elementOf(QStringLiteral("Anna"))})};
    const QStringList expected{
        QStringLiteral("one title page"), QStringLiteral("one part"),
        QStringLiteral("one chapter"),    QStringLiteral("one afterword"),
        QStringLiteral("one file"),       QStringLiteral("two title page"),
        QStringLiteral("two part"),       QStringLiteral("two chapter"),
        QStringLiteral("two afterword"),  QStringLiteral("two file"),
        QStringLiteral("characters"),     QStringLiteral("Anna")};
    CHECK(idsOf(allElementsOf(std::as_const(project))) == expected);

    const QList<ProjectElement*> all = allElementsOf(project);
    REQUIRE(idsOf(all) == expected);
    all.last()->title = QStringLiteral("Anna Changed");
    CHECK(project.workshop.elements.first().elements.first().title ==
          QStringLiteral("Anna Changed"));
}
