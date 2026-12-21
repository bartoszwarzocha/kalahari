// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_book_types.cpp
/// @brief ProjectManager: the types of books and the kinds of their elements – the
///        kinds a place can have, the kinds of texts and the statuses of texts

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/resource_paths.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QLatin1String>

#include <algorithm>
#include <memory>
#include <optional>

namespace kalahari::core {

using projects::textStatuses;

namespace {

/// The kind of the table of contents of a book
constexpr const char* CONTENTS_KIND = "toc";

/// Elements of @p kind in @p project
qsizetype countOf(const BookTypeRegistry& registry, const BookProject& project,
                  const KindRef& kind) {
    const QList<const ProjectElement*> all = allElementsOf(project);
    return std::count_if(all.cbegin(), all.cend(),
                         [&registry, &kind](const ProjectElement* element) {
                             return BookProject::kindOf(registry, *element) == kind;
                         });
}

/// Whether the elements of @p kind in @p project reached the kind's limit
bool limitReached(const BookTypeRegistry& registry, const BookProject& project,
                  const KindRef& kind) {
    return kind.kind->limit > 0 && countOf(registry, project, kind) >= kind.kind->limit;
}

/// The packages of book types and kinds installed with the program, the same for every book
/// window
BookTypeRegistry& installedRegistry() {
    static BookTypeRegistry registry;
    return registry;
}

/// Whether installedRegistry() was loaded
bool& installedLoaded() {
    static bool loaded = false;
    return loaded;
}

}  // namespace

namespace projects {

const QStringList& textStatuses() {
    static const QStringList statuses{QStringLiteral("draft"), QStringLiteral("revision"),
                                      QStringLiteral("final")};
    return statuses;
}

}  // namespace projects

const BookTypeRegistry& ProjectManager::installedBookTypes() {
    BookTypeRegistry& registry = installedRegistry();
    if (!installedLoaded()) {
        installedLoaded() = true;
        const QString folder = ResourcePaths::getInstance().getBookTypesDir();
        if (folder.isEmpty()) {
            Logger::getInstance().warn("Book types: the resources folder was not found");
        }
        registry.load(folder.isEmpty() ? QStringList{} : QStringList{folder});
    }
    return registry;
}

void ProjectManager::loadBookTypes(const QStringList& folders) {
    installedRegistry().load(folders);
    installedLoaded() = true;
}

KindRef ProjectManager::kindOf(const ProjectElement& element) {
    return BookProject::kindOf(installedBookTypes(), element);
}

ElementForm ProjectManager::formOf(const ProjectElement& element) {
    return BookProject::formOf(installedBookTypes(), element);
}

bool ProjectManager::isContents(const ProjectElement& element) {
    return element.kind.kindId == QLatin1String(CONTENTS_KIND) &&
           formOf(element) == ElementForm::Window;
}

QString ProjectManager::statusOf(const ProjectElement& element) {
    return element.status.isEmpty() ? QStringLiteral("draft") : element.status;
}

bool ProjectManager::isTextStatus(const QString& status) {
    return textStatuses().contains(status);
}

QList<KindRef> ProjectManager::kindsFor(BookPlace place, const QString& groupId) const {
    QList<KindRef> kinds;
    if (!m_project) {
        return kinds;
    }
    const BookTypeRegistry& registry = installedBookTypes();
    QList<KindRef> offered;
    if (groupId.isEmpty()) {
        offered = m_project->kindsIn(registry, place);
    } else if (const ProjectElement* group = m_project->findElement(groupId)) {
        offered = m_project->kindsInside(registry, group->kind.kindId);
    }
    for (const KindRef& kind : offered) {
        if (kind && !limitReached(registry, *m_project, kind)) {
            kinds.append(kind);
        }
    }
    return kinds;
}

QList<KindRef> ProjectManager::textKindsFor(BookPlace place, const QString& groupId) const {
    QList<KindRef> kinds = kindsFor(place, groupId);
    kinds.removeIf([](const KindRef& kind) { return kind.kind->form != ElementForm::Text; });
    return kinds;
}

KindRef ProjectManager::chapterKindFor(BookPlace place, const QString& groupId) const {
    const QList<KindRef> kinds = textKindsFor(place, groupId);
    if (kinds.isEmpty()) {
        return {};
    }
    const std::optional<ProjectType> projectType = m_project ? m_project->type : std::nullopt;
    if (projectType) {
        const BookTypeRegistry& registry = installedBookTypes();
        if (const BookTypePackage* type = registry.package(projectType->id)) {
            const KindRef primary = registry.findKind(type->id, type->primaryKind);
            for (const KindRef& kind : kinds) {
                if (kind.kind == primary.kind) {
                    return kind;
                }
            }
        }
    }
    return kinds.first();
}

KindRef ProjectManager::partKind() const {
    for (const KindRef& kind : kindsFor(BookPlace::Main)) {
        if (kind.kind->form == ElementForm::Group) {
            return kind;
        }
    }
    return {};
}

KindRef ProjectManager::mainTextKind() const {
    if (!m_project) {
        return {};
    }
    const BookTypeRegistry& registry = installedBookTypes();
    if (const std::optional<ProjectType>& projectType = m_project->type) {
        if (const BookTypePackage* type = registry.package(projectType->id)) {
            if (const KindRef primary = registry.findKind(type->id, type->primaryKind)) {
                return primary;
            }
        }
    }
    for (const KindRef& kind : m_project->kindsIn(registry, BookPlace::Main)) {
        if (kind.kind->form == ElementForm::Text) {
            return kind;
        }
    }
    return {};
}

QString ProjectManager::defaultTitle(const KindRef& kind) const {
    if (!m_project || !kind) {
        return {};
    }
    const ProjectBook* first = book();
    const int number = static_cast<int>(countOf(installedBookTypes(), *m_project, kind)) + 1;
    return kind.kind->defaultTitle(first != nullptr ? first->language : QString(), number);
}

}  // namespace kalahari::core
