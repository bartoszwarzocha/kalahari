// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_kinds.cpp
/// @brief Book project: the kinds of its elements and the places they allow

#include <kalahari/core/book_project.h>

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/detail/book_project_internal.h>
#include <kalahari/core/element_tree.h>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::core {

namespace {

using klh::BOOK_PARTS;
using klh::BookPart;

/// Where the elements of the kind of @p element stand; Any for a kind @p registry does not have
KindPosition positionOf(const BookTypeRegistry& registry, const ProjectElement& element) {
    const KindRef kind = BookProject::kindOf(registry, element);
    return kind ? kind.kind->position : KindPosition::Any;
}

/// The list of @p place in @p project: of a section of book @p book, of the Workshop or of a
/// group; nullptr when the project has no such book or group
QList<ProjectElement>* listAt(BookProject& project, const ElementPlace& place, qsizetype book) {
    if (!place.groupId.isEmpty()) {
        ProjectElement* group = project.findElement(place.groupId);
        return group != nullptr ? &group->elements : nullptr;
    }
    if (place.place != BookPlace::Workshop && (book < 0 || book >= project.books.size())) {
        return nullptr;
    }
    return &project.elementsIn(place.place, book);
}

/// Whether an element of @p kind can be inside @p element: a group of a kind that can have it
bool canHold(const BookTypeRegistry& registry, const ProjectElement& element,
             const KindRef& kind) {
    return BookProject::formOf(registry, element) == ElementForm::Group &&
           kind.kind->allowsInside(element.kind.kindId);
}

/// Add to @p places, in reading order, the places of an element of @p kind in @p elements of
/// @p part (the list of group @p groupId, or of the part when it is empty) and in the groups in
/// them that can have it: the places of the list itself when @p here
void addPlacesIn(const BookTypeRegistry& registry, const KindRef& kind, BookPlace part,
                 const QList<ProjectElement>& elements, const QString& groupId, bool here,
                 QList<ElementPlace>& places) {
    // The lists still being gone through, the innermost last, each with its next place
    struct Walk {
        const QList<ProjectElement>* elements = nullptr;
        QString groupId;
        bool here = false;
        qsizetype next = 0;
    };
    QList<Walk> walks{Walk{.elements = &elements, .groupId = groupId, .here = here}};
    while (!walks.isEmpty()) {
        const Walk walk = walks.last();
        const qsizetype i = walk.next;
        if (i > walk.elements->size()) {
            walks.removeLast();
            continue;
        }
        walks.last().next = i + 1;
        if (walk.here && BookProject::canBeAt(registry, *walk.elements, kind, i)) {
            places.append({.place = part, .groupId = walk.groupId, .index = i});
        }
        if (i < walk.elements->size() && canHold(registry, walk.elements->at(i), kind)) {
            const ProjectElement& group = walk.elements->at(i);
            walks.append(Walk{.elements = &group.elements, .groupId = group.id, .here = true});
        }
    }
}

bool containsKind(const QList<KindRef>& kinds, const KindRef& ref) {
    return std::ranges::any_of(kinds,
                               [&ref](const KindRef& other) { return other.kind == ref.kind; });
}

}  // namespace

// =============================================================================
// Kinds
// =============================================================================

QList<KindRef> BookProject::kindsIn(const BookTypeRegistry& registry, BookPlace place) const {
    QList<KindRef> offered = type ? registry.kindsIn(type->id, place) : QList<KindRef>{};
    for (const KindReference& reference : kinds) {
        const KindRef ref = registry.findKind(reference.packageId, reference.kindId);
        if (ref && ref.offeredIn(place) && !containsKind(offered, ref)) {
            offered.append(ref);
        }
    }
    return offered;
}

QList<KindRef> BookProject::kindsInside(const BookTypeRegistry& registry,
                                        const QString& groupKindId) const {
    QList<KindRef> offered =
        type ? registry.kindsInside(type->id, groupKindId) : QList<KindRef>{};
    for (const KindReference& reference : kinds) {
        const KindRef ref = registry.findKind(reference.packageId, reference.kindId);
        if (ref && ref.kind->allowsInside(groupKindId) && !containsKind(offered, ref)) {
            offered.append(ref);
        }
    }
    return offered;
}

KindRef BookProject::kindOf(const BookTypeRegistry& registry, const ProjectElement& element) {
    return registry.findKind(element.kind.packageId, element.kind.kindId);
}

ElementForm BookProject::formOf(const BookTypeRegistry& registry, const ProjectElement& element) {
    if (const KindRef kind = kindOf(registry, element)) {
        return kind.kind->form;
    }
    // A kind of a package that is not installed: its file tells
    if (element.file.isEmpty()) {
        return ElementForm::Group;
    }
    return element.file.endsWith(QStringLiteral(".kchapter"), Qt::CaseInsensitive)
               ? ElementForm::Text
               : ElementForm::Window;
}

qsizetype BookProject::newIndexIn(const BookTypeRegistry& registry,
                                  const QList<ProjectElement>& elements, const KindRef& kind) {
    if (kind && kind.kind->first) {
        return 0;
    }
    const qsizetype opening = afterOpeningOf(registry, elements);
    const KindPosition position = kind ? kind.kind->position : KindPosition::Any;
    if (position == KindPosition::Start) {
        return opening;
    }
    qsizetype index = elements.size();
    if (position == KindPosition::End) {
        return index;
    }
    while (index > opening &&
           positionOf(registry, elements.at(index - 1)) == KindPosition::End) {
        --index;
    }
    return index;
}

bool BookProject::canBeAt(const BookTypeRegistry& registry, const QList<ProjectElement>& elements,
                          const KindRef& kind, qsizetype index) {
    if (index < 0 || index > elements.size()) {
        return false;
    }
    if (kind && kind.kind->first) {
        return index == 0;
    }
    return index >= afterOpeningOf(registry, elements);
}

qsizetype BookProject::afterOpeningOf(const BookTypeRegistry& registry,
                                      const QList<ProjectElement>& elements) {
    for (qsizetype i = elements.size(); i > 0; --i) {
        const KindRef kind = kindOf(registry, elements.at(i - 1));
        if (kind && kind.kind->first) {
            return i;
        }
    }
    return 0;
}

QList<const ProjectElement*> BookProject::contentOf(const BookTypeRegistry& registry,
                                                    const QList<ProjectElement>& elements) {
    // The elements in reading order, without their groups
    QList<const ProjectElement*> content = allElementsIn(elements);
    content.removeIf([&registry](const ProjectElement* element) {
        return formOf(registry, *element) == ElementForm::Group;
    });
    return content;
}

QList<const ProjectElement*> BookProject::openingElementsOf(const BookTypeRegistry& registry,
                                                            const QList<ProjectElement>& elements) {
    QList<const ProjectElement*> opening = contentOf(registry, elements);
    const auto first = std::ranges::find_if(opening, [&registry](const ProjectElement* element) {
        return positionOf(registry, *element) != KindPosition::Start;
    });
    opening.erase(first, opening.cend());
    return opening;
}

QList<const ProjectElement*> BookProject::closingElementsOf(const BookTypeRegistry& registry,
                                                            const QList<ProjectElement>& elements) {
    QList<const ProjectElement*> closing = contentOf(registry, elements);
    qsizetype start = closing.size();
    while (start > 0 && positionOf(registry, *closing.at(start - 1)) == KindPosition::End) {
        --start;
    }
    closing.remove(0, start);
    return closing;
}

QStringList BookProject::packageIds() const {
    QStringList ids;
    const auto note = [&ids](const QString& packageId) {
        if (!packageId.isEmpty() && !ids.contains(packageId)) {
            ids.append(packageId);
        }
    };
    if (type) {
        note(type->id);
    }
    for (const KindReference& reference : kinds) {
        note(reference.packageId);
    }
    for (const ProjectElement* element : allElementsOf(*this)) {
        note(element->kind.packageId);
    }
    return ids;
}

QStringList BookProject::missingPackages(const BookTypeRegistry& registry) const {
    QStringList missing;
    const auto note = [&missing](const QString& packageId) {
        if (!missing.contains(packageId)) {
            missing.append(packageId);
        }
    };
    for (const QString& packageId : packageIds()) {
        if (registry.package(packageId) == nullptr) {
            note(packageId);
        }
    }
    // A package of another version, without a kind the project names
    const auto noteKind = [&registry, &note](const KindReference& reference) {
        if (!reference.kindId.isEmpty() && registry.package(reference.packageId) &&
            !registry.findKind(reference.packageId, reference.kindId)) {
            note(reference.packageId);
        }
    };
    for (const KindReference& reference : kinds) {
        noteKind(reference);
    }
    for (const ProjectElement* element : allElementsOf(*this)) {
        noteKind(element->kind);
    }
    missing.sort();
    return missing;
}

// =============================================================================
// Where an element can move
// =============================================================================

QList<ElementPlace> BookProject::movePlacesOf(const BookTypeRegistry& registry,
                                              const QString& elementId) const {
    QList<ElementPlace> places;
    const std::optional<ElementPlace> from = placeOf(elementId);
    if (!from) {
        return places;
    }

    // The project without the element: its places are where the element goes once it has left
    // its own
    BookProject without = *this;
    const std::optional<ProjectElement> element = without.takeElement(elementId);
    const KindRef kind = element ? kindOf(registry, *element) : KindRef{};
    const qsizetype book = bookIndexOf(elementId);
    if (!kind) {
        // A kind the registry does not have: the places of its list after the title page
        const QList<ProjectElement>* list = listAt(without, *from, book);
        for (qsizetype i = 0; list != nullptr && i <= list->size(); ++i) {
            if (canBeAt(registry, *list, kind, i)) {
                places.append({.place = from->place, .groupId = from->groupId, .index = i});
            }
        }
        return places;
    }

    // In reading order: the place before an element, then the places inside it
    if (from->place == BookPlace::Workshop) {
        addPlacesIn(registry, kind, BookPlace::Workshop, without.workshop.elements, QString(),
                    kind.kind->allows(BookPlace::Workshop), places);
        return places;
    }
    for (const BookPart& part : BOOK_PARTS) {
        addPlacesIn(registry, kind, part.place, without.elementsIn(part.place, book), QString(),
                    kind.kind->allows(part.place), places);
    }
    return places;
}

QList<ElementPlace> BookProject::movePlacesIn(const BookTypeRegistry& registry,
                                              const QString& elementId,
                                              const QString& bookId) const {
    const qsizetype own = bookIndexOf(elementId);
    const qsizetype target = bookIndex(bookId);
    if (own < 0 || target < 0) {
        return {};
    }
    if (target == own) {
        return movePlacesOf(registry, elementId);
    }
    const ProjectElement* element = findElement(elementId);
    const KindRef kind = element != nullptr ? kindOf(registry, *element) : KindRef{};
    QList<ElementPlace> places;
    if (!kind) {
        return places;
    }
    for (const BookPart& part : BOOK_PARTS) {
        addPlacesIn(registry, kind, part.place, elementsIn(part.place, target), QString(),
                    kind.kind->allows(part.place), places);
    }
    return places;
}

bool BookProject::moveElementTo(const BookTypeRegistry& registry, const QString& elementId,
                                const ElementPlace& to, const QString& bookId) {
    // A place in another book of a series, or in the element's own book
    const qsizetype own = bookIndexOf(elementId);
    const bool elsewhere = !bookId.isEmpty() && (own < 0 || bookIndex(bookId) != own);
    const QList<ElementPlace> places =
        elsewhere ? movePlacesIn(registry, elementId, bookId) : movePlacesOf(registry, elementId);
    if (!places.contains(to)) {
        return false;
    }

    // The project as it was comes back if the element finds no list there
    const BookProject previous = *this;
    const qsizetype book = elsewhere ? bookIndex(bookId) : own;
    std::optional<ProjectElement> element = takeElement(elementId);
    if (!element) {
        return false;
    }
    QList<ProjectElement>* list = listAt(*this, to, book);
    if (list == nullptr || to.index > list->size()) {
        *this = previous;
        return false;
    }
    list->insert(to.index, std::move(*element));
    return true;
}

}  // namespace kalahari::core
