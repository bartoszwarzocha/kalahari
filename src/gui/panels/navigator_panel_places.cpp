// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_places.cpp
/// @brief NavigatorPanel: the places an element of the book is dropped or moved to

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QTreeWidgetItem>

#include <algorithm>
#include <optional>

namespace kalahari::gui {

using core::BookPlace;
using core::ElementPlace;
using navigator::ID_ROLE;
using navigator::isElementType;
using navigator::sectionPlaceOf;
using navigator::typeOf;

namespace {

/// The places a drop shows with its line or its frame, the first ones first, and in a book
/// without sections the places of a line between two sections, where the element may already
/// be
struct DropCandidates {
    QList<ElementPlace> places;
    QList<ElementPlace> sameLine;
};

/// The parts of a book, in reading order
const QList<BookPlace>& bookParts() {
    static const QList<BookPlace> parts(core::BOOK_SECTIONS.begin(), core::BOOK_SECTIONS.end());
    return parts;
}

/// The elements of section @p place of @p book
const QList<core::ProjectElement>& sectionOf(const core::ProjectBook& book, BookPlace place) {
    switch (place) {
    case BookPlace::Front:
        return book.frontElements;
    case BookPlace::Back:
        return book.backElements;
    default:
        return book.mainElements;
    }
}

/// The place of element @p elementId in the text of its book, which the Navigator drops
/// elsewhere; none for an element of the Workshop
std::optional<ElementPlace> textPlaceOf(const core::BookProject& project,
                                        const QString& elementId) {
    std::optional<ElementPlace> place = project.placeOf(elementId);
    if (place && place->place == BookPlace::Workshop) {
        return std::nullopt;
    }
    return place;
}

/// Whether @p item shows items under it: it is expanded, and not all of them are hidden by
/// the filter
bool showsChildren(const QTreeWidgetItem* item) {
    if (!item->isExpanded()) {
        return false;
    }
    for (int i = 0; i < item->childCount(); ++i) {
        if (!item->child(i)->isHidden()) {
            return true;
        }
    }
    return false;
}

/// The first of @p drop's places that element @p elementId of @p project can have in book
/// @p book: none when the element stays where it is, also on a line between two sections
/// where it is already; in another volume of a series, any place its kind can have there
/// (BookProject::movePlacesIn())
std::optional<ElementPlace> firstDropPlace(const core::BookProject& project,
                                           const core::BookTypeRegistry& registry,
                                           const QString& elementId, qsizetype book,
                                           const DropCandidates& drop) {
    const bool elsewhere = book != project.bookIndexOf(elementId);
    const std::optional<ElementPlace> from =
        elsewhere ? std::nullopt : project.placeOf(elementId);
    if (from.has_value() && drop.sameLine.contains(*from)) {
        return std::nullopt;
    }
    const QList<ElementPlace> places =
        elsewhere ? project.movePlacesIn(registry, elementId, project.books.at(book).id)
                  : project.movePlacesOf(registry, elementId);
    const auto first = std::ranges::find_if(
        drop.places, [&places](const ElementPlace& candidate) { return places.contains(candidate); });
    if (first == drop.places.cend() || (from.has_value() && *first == *from)) {
        return std::nullopt;
    }
    return *first;
}

/// A drop on @p target, a section or a group of @p without (the book without the dropped
/// element, of kind @p kind): where an element of its kind is added to it
DropCandidates candidatesOn(const core::BookProject& without,
                            const core::BookTypeRegistry& registry, const core::KindRef& kind,
                            const QTreeWidgetItem* target, qsizetype book) {
    DropCandidates drop;
    if (!kind) {
        return drop;
    }
    const QString targetId = target->data(0, ID_ROLE).toString();
    const QString targetType = typeOf(target);
    if (const std::optional<BookPlace> section = sectionPlaceOf(targetType)) {
        drop.places.append({.place = *section,
                            .groupId = QString(),
                            .index = core::BookProject::newIndexIn(
                                registry, without.elementsIn(*section, book), kind)});
        return drop;
    }
    const core::ProjectElement* group = targetType == QLatin1String("group_element")
                                            ? without.findElement(targetId)
                                            : nullptr;
    const std::optional<ElementPlace> groupPlace =
        group != nullptr ? without.placeOf(targetId) : std::nullopt;
    if (groupPlace) {
        drop.places.append(
            {.place = groupPlace->place,
             .groupId = targetId,
             .index = core::BookProject::newIndexIn(registry, group->elements, kind)});
    }
    return drop;
}

/// A drop on the line above element @p at of @p without; in a book without sections (@p
/// oneList), at the start of a section the line is also at the end of the sections before it
/// up to the first one with elements
DropCandidates candidatesAbove(const core::BookProject& without, const ElementPlace& at,
                               bool oneList, qsizetype book) {
    DropCandidates drop;
    drop.places.append(at);
    for (qsizetype i = bookParts().indexOf(at.place) - 1; oneList && at.index == 0 && i >= 0;
         --i) {
        const QList<core::ProjectElement>& before = without.elementsIn(bookParts().at(i), book);
        drop.places.append({.place = bookParts().at(i), .groupId = QString(), .index = before.size()});
        if (!before.isEmpty()) {
            break;
        }
    }
    if (drop.places.size() > 1) {
        drop.sameLine = drop.places;
    }
    return drop;
}

/// A drop on the line below element @p at of @p without, whose node is @p target: first in a
/// group that shows its elements, else after it; in a book without sections (@p oneList), at
/// the end of a section the line is also at the start of the next ones up to the first one
/// with elements
DropCandidates candidatesBelow(const core::BookProject& without, const ElementPlace& at,
                               bool oneList, qsizetype book, const QTreeWidgetItem* target) {
    DropCandidates drop;
    if (typeOf(target) == QLatin1String("group_element") && showsChildren(target)) {
        drop.places.append(
            {.place = at.place, .groupId = target->data(0, ID_ROLE).toString(), .index = 0});
    }
    const ElementPlace after{.place = at.place, .groupId = at.groupId, .index = at.index + 1};
    const qsizetype afterAt = drop.places.size();
    drop.places.append(after);
    const qsizetype part = bookParts().indexOf(at.place);
    const bool atEnd =
        oneList && part >= 0 && after.index == without.elementsIn(at.place, book).size();
    for (qsizetype i = part + 1; atEnd && i < bookParts().size(); ++i) {
        drop.places.append({.place = bookParts().at(i), .groupId = QString(), .index = 0});
        if (!without.elementsIn(bookParts().at(i), book).isEmpty()) {
            break;
        }
    }
    if (drop.places.size() - afterAt > 1) {
        drop.sameLine = drop.places.mid(afterAt);
    }
    return drop;
}

/// The place of a move up (@p up) or down beyond the list of an element in group @p groupId:
/// before or after the group, when its kind can be there (@p places)
std::optional<ElementPlace> placeBeyondGroup(const core::BookProject& project,
                                             const QList<ElementPlace>& places,
                                             const QString& groupId, bool up) {
    const std::optional<ElementPlace> group = project.placeOf(groupId);
    if (!group) {
        return std::nullopt;
    }
    const ElementPlace beyond{.place = group->place,
                              .groupId = group->groupId,
                              .index = group->index + (up ? 0 : 1)};
    return places.contains(beyond) ? std::optional(beyond) : std::nullopt;
}

/// The line of @p place in the one list of @p book without sections, without the element at
/// @p from
qsizetype lineInList(const core::ProjectBook& book, const ElementPlace& from,
                     const ElementPlace& place) {
    qsizetype line = place.index;
    for (const BookPlace before : bookParts()) {
        if (before == place.place) {
            break;
        }
        line += sectionOf(book, before).size() - (before == from.place ? 1 : 0);
    }
    return line;
}

/// The place of a move up (@p up) or down beyond the list of an element at @p from in @p book
/// without sections: the end of a section and the start of the next one are the same place in
/// the list, so the element goes past the nearest element of another section, into the
/// section nearer to its own of the two
std::optional<ElementPlace> placeBeyondLine(const core::ProjectBook& book,
                                            const QList<ElementPlace>& places,
                                            const ElementPlace& from, bool up) {
    const qsizetype now = lineInList(book, from, from);
    std::optional<ElementPlace> found;
    qsizetype foundLine = 0;
    for (const ElementPlace& place : places) {
        if (!place.groupId.isEmpty() || place.place == from.place) {
            continue;
        }
        const qsizetype line = lineInList(book, from, place);
        const bool beyond = up ? line < now : line > now;
        const bool nearer = !found || (up ? line >= foundLine : line < foundLine);
        if (beyond && nearer) {
            found = place;
            foundLine = line;
        }
    }
    return found;
}

/// The place of a move up (@p up) or down beyond the list of an element in section @p part
/// (of bookParts()): the end of the nearest section before it or the start of the nearest one
/// after it where its kind can be (@p places)
std::optional<ElementPlace> placeBeyondSection(const QList<ElementPlace>& places, qsizetype part,
                                               bool up) {
    const int step = up ? -1 : 1;
    for (qsizetype i = part + step; i >= 0 && i < bookParts().size(); i += step) {
        std::optional<ElementPlace> found;
        for (const ElementPlace& place : places) {
            const bool further = up ? !found || place.index > found->index : place.index == 0;
            if (place.place == bookParts().at(i) && place.groupId.isEmpty() && further) {
                found = place;
            }
        }
        if (found) {
            return found;
        }
    }
    return std::nullopt;
}

}  // namespace

namespace navigator {

std::optional<ElementPlace> placeBeyondList(const core::BookProject& project,
                                            const core::ProjectBook* book,
                                            const QList<ElementPlace>& places,
                                            const QString& elementId, bool up) {
    const std::optional<ElementPlace> from = project.placeOf(elementId);
    if (!from) {
        return std::nullopt;
    }
    if (!from->groupId.isEmpty()) {
        return placeBeyondGroup(project, places, from->groupId, up);
    }
    const qsizetype part = bookParts().indexOf(from->place);
    if (part < 0) {
        return std::nullopt;
    }
    if (book != nullptr && !book->partsLayer) {
        return placeBeyondLine(*book, places, *from, up);
    }
    return placeBeyondSection(places, part, up);
}

}  // namespace navigator

std::optional<ElementPlace> NavigatorPanel::dropPlaceOf(const core::BookProject& project,
                                                        const core::BookTypeRegistry& registry,
                                                        const QTreeWidgetItem* dragged,
                                                        const QTreeWidgetItem* target,
                                                        DropSpot spot) {
    if (dragged == nullptr || target == nullptr || target == dragged ||
        !isElementType(typeOf(dragged))) {
        return std::nullopt;
    }
    const QString elementId = dragged->data(0, ID_ROLE).toString();
    // The places are in the book of the target: the book of the element, or another volume
    // of a series
    const qsizetype book = dropBookOf(project, elementId, target);
    if (!textPlaceOf(project, elementId) || book < 0) {
        return std::nullopt;
    }

    // The places are in the book without the element
    core::BookProject without = project;
    const std::optional<core::ProjectElement> element = without.takeElement(elementId);
    if (!element) {
        return std::nullopt;
    }
    if (spot == DropSpot::On) {
        return firstDropPlace(
            project, registry, elementId, book,
            candidatesOn(without, registry, core::BookProject::kindOf(registry, *element), target,
                         book));
    }
    if (!isElementType(typeOf(target))) {
        return std::nullopt;
    }
    const std::optional<ElementPlace> at = without.placeOf(target->data(0, ID_ROLE).toString());
    if (!at) {
        return std::nullopt;  // Inside the element itself
    }
    // In a book without sections, the elements of its three sections are in one list
    const bool oneList = at->groupId.isEmpty() && target->parent() != nullptr &&
                         typeOf(target->parent()) == QLatin1String("book");
    return firstDropPlace(project, registry, elementId, book,
                          spot == DropSpot::Above
                              ? candidatesAbove(without, *at, oneList, book)
                              : candidatesBelow(without, *at, oneList, book, target));
}

}  // namespace kalahari::gui
