// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_places.cpp
/// @brief ProjectManager: the places of the elements – where a new element goes, where an
///        element can move, and moving it

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <algorithm>
#include <cerrno>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::core {

std::optional<ElementPlace> ProjectManager::newPlaceAfter(const QString& elementId,
                                                          const KindRef& kind) const {
    if (!m_project || !kind) {
        return std::nullopt;
    }
    const std::optional<ElementPlace> at = m_project->placeOf(elementId);
    if (!at) {
        return std::nullopt;
    }
    const QList<KindRef> kinds = kindsFor(at->place, at->groupId);
    if (!kinds.contains(kind)) {
        return std::nullopt;
    }
    const ProjectElement* group = at->groupId.isEmpty() ? nullptr : findElement(at->groupId);
    const qsizetype bookIndex = std::max<qsizetype>(m_project->bookIndexOf(elementId), 0);
    const QList<ProjectElement>& list =
        group != nullptr ? group->elements : m_project->elementsIn(at->place, bookIndex);

    // A prologue or an epilogue goes where its kind goes
    ElementPlace after{.place = at->place, .groupId = at->groupId, .index = at->index + 1};
    if (kind.kind->position != KindPosition::Any) {
        after.index = newIndexIn(list, kind);
        return after;
    }
    // Any other kind before the elements of the end that it would follow
    const BookTypeRegistry& registry = installedBookTypes();
    const auto closes = [&registry](const ProjectElement& element) {
        const KindRef elementKind = BookProject::kindOf(registry, element);
        return elementKind && elementKind.kind->position == KindPosition::End;
    };
    while (after.index > 0 && closes(list.at(after.index - 1))) {
        --after.index;
    }
    return after;
}

qsizetype ProjectManager::newIndexIn(const QList<ProjectElement>& elements,
                                     const KindRef& kind) {
    return BookProject::newIndexIn(installedBookTypes(), elements, kind);
}

ElementPlace ProjectManager::newPlaceOf(const KindRef& kind, BookPlace place,
                                        const QString& groupId) const {
    ElementPlace at{.place = place, .groupId = groupId, .index = 0};
    if (!m_project || !kind) {
        return at;
    }
    const ProjectElement* group = groupId.isEmpty() ? nullptr : findElement(groupId);
    if (!groupId.isEmpty() && group == nullptr) {
        return at;
    }
    const QList<ProjectElement>& list =
        group != nullptr ? group->elements : m_project->elementsIn(place, currentBookIndex());
    at.index = newIndexIn(list, kind);

    // In the body: before the elements that close it, also when they end a part
    if (place != BookPlace::Main || group != nullptr || kind.kind->position != KindPosition::Any ||
        kind.kind->form == ElementForm::Group) {
        return at;
    }
    const QList<const ProjectElement*> closing = BookProject::closingElementsOf(
        installedBookTypes(), list);
    const std::optional<ElementPlace> first =
        closing.isEmpty() ? std::nullopt : m_project->placeOf(closing.first()->id);
    if (!first) {
        return at;
    }
    if (first->groupId.isEmpty()) {
        at.index = first->index;
        return at;
    }
    return kindsFor(place, first->groupId).contains(kind) ? *first : at;
}

ElementPlace ProjectManager::placeOfNew(const KindRef& kind, BookPlace place,
                                        const QString& groupId, qsizetype index) const {
    return index < 0 ? newPlaceOf(kind, place, groupId)
                     : ElementPlace{.place = place, .groupId = groupId, .index = index};
}

bool ProjectManager::moveElement(const QString& elementId, qsizetype index) {
    if (!m_project || refusesChange("moveElement")) {
        return false;
    }
    qsizetype from = -1;
    QList<ProjectElement>* list = m_project->listOf(elementId, &from);
    if (list == nullptr || index < 0 || index >= list->size()) {
        Logger::getInstance().warn("moveElement: Cannot move {} to place {}",
                                   elementId.toStdString(), index);
        return false;
    }
    if (from == index) {
        return true;
    }
    // Nothing goes before the title page; the list without the element has its new place
    QList<ProjectElement> without = *list;
    without.removeAt(from);
    if (!BookProject::canBeAt(installedBookTypes(), without, kindOf(list->at(from)), index)) {
        Logger::getInstance().warn("moveElement: {} cannot be at place {} of its list",
                                   elementId.toStdString(), index);
        return false;
    }
    list->move(from, index);
    if (!saveManifest()) {
        list->move(index, from);
        return false;
    }
    return true;
}

QList<ElementPlace> ProjectManager::movePlacesOf(const QString& elementId) const {
    return m_project ? m_project->movePlacesOf(installedBookTypes(), elementId)
                     : QList<ElementPlace>{};
}

bool ProjectManager::canMoveTo(const QString& elementId, const ElementPlace& to,
                               const QString& bookId) const {
    return (bookId.isEmpty() ? movePlacesOf(elementId) : movePlacesIn(elementId, bookId))
        .contains(to);
}

bool ProjectManager::moveElementTo(const QString& elementId, const ElementPlace& to,
                                   const QString& bookId) {
    auto& logger = Logger::getInstance();
    if (refusesChange("moveElementTo")) {
        return false;
    }
    const std::optional<ElementPlace> from =
        m_project ? m_project->placeOf(elementId) : std::nullopt;
    if (!from) {
        logger.warn("moveElementTo: The project has no element {}", elementId.toStdString());
        return false;
    }
    const QString otherBook = otherBookThan(elementId, bookId);
    if (*from == to && otherBook.isEmpty()) {
        return true;  // It is there
    }
    const std::string where = to.groupId.isEmpty() ? bookPlaceName(to.place).toStdString()
                                                   : to.groupId.toStdString();

    // The project as it was comes back when the change cannot be saved
    const BookProject previous = *m_project;
    if (!m_project->moveElementTo(installedBookTypes(), elementId, to, otherBook)) {
        logger.warn("moveElementTo: {} cannot go to place {} of {}", elementId.toStdString(),
                    to.index, where);
        return false;
    }
    if (!saveManifest()) {
        *m_project = previous;
        return false;
    }
    logger.info("moveElementTo: Moved {} to place {} of {}", elementId.toStdString(), to.index,
                where);
    return true;
}

qsizetype ProjectManager::startIndexOf(const QString& elementId) const {
    qsizetype from = -1;
    const QList<ProjectElement>* list =
        m_project ? std::as_const(*m_project).listOf(elementId, &from) : nullptr;
    if (list == nullptr) {
        return -1;
    }
    const auto isOfStart = [](const ProjectElement& element) {
        const KindRef kind = kindOf(element);
        return kind && kind.kind->position == KindPosition::Start;
    };
    const KindRef own = kindOf(list->at(from));
    if (own && own.kind->first) {
        return 0;
    }
    // After the title page, and after the other elements of the kinds of the start that open
    // the list
    QList<ProjectElement> without = *list;
    without.removeAt(from);
    qsizetype index = BookProject::afterOpeningOf(installedBookTypes(), without);
    if (isOfStart(list->at(from))) {
        return index;
    }
    while (index < without.size() && isOfStart(without.at(index))) {
        ++index;
    }
    return index;
}

qsizetype ProjectManager::endIndexOf(const QString& elementId) const {
    qsizetype from = -1;
    const QList<ProjectElement>* list =
        m_project ? std::as_const(*m_project).listOf(elementId, &from) : nullptr;
    if (list == nullptr) {
        return -1;
    }
    const auto isOfEnd = [](const ProjectElement& element) {
        const KindRef kind = kindOf(element);
        return kind && kind.kind->position == KindPosition::End;
    };
    const qsizetype last = list->size() - 1;
    if (isOfEnd(list->at(from))) {
        return last;
    }
    // The title page stays first
    const KindRef own = kindOf(list->at(from));
    if (own && own.kind->first) {
        return from;
    }
    // Before the other elements of the kinds of the end that close the list
    qsizetype index = last;
    for (qsizetype i = last; i >= 0; --i) {
        if (i == from) {
            continue;
        }
        if (!isOfEnd(list->at(i))) {
            break;
        }
        --index;
    }
    return index;
}

}  // namespace kalahari::core
