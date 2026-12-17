// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_kinds.cpp
/// @brief The kinds of the texts an import offers: of the open book, or of a new book of a type

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/book_import_texts.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QLatin1String>
#include <QList>
#include <QSet>
#include <QString>

#include <algorithm>
#include <functional>
#include <map>
#include <utility>

namespace kalahari::gui {

namespace {

/// The id of the kind of a title page in the packages of the program
constexpr QLatin1String TITLE_PAGE_KIND("title_page");

/// The room for texts of a kind: how many more the book can have; -1: any number
using RoomOf = std::function<int(const core::KindRef&)>;

/// Add @p kind of the part @p place of a book to @p kinds: a group of the main text is the
/// kind of the parts, a text that is not a card a kind of the texts (perhaps of a title page)
void addKind(ImportKinds& kinds, const core::KindRef& kind, core::BookPlace place,
             const QString& language, const RoomOf& roomOf) {
    if (kind.kind->form == core::ElementForm::Group) {
        if (!kinds.part && place == core::BookPlace::Main) {
            kinds.part = kind;
            kinds.partName = kind.kind->name.text(language);
        }
        return;
    }
    if (kind.kind->form != core::ElementForm::Text || kind.kind->isCard()) {
        return;
    }
    kinds.kinds.append({.kind = kind,
                        .name = kind.kind->name.text(language),
                        .iconId = NavigatorPanel::iconIdOf(kind),
                        .room = roomOf(kind)});
    if (kind.kind->id == TITLE_PAGE_KIND && !kinds.titlePage) {
        kinds.titlePage = kind;
    }
}

/// The kinds that @p kindsIn offers in the parts of a book, each once, as the import offers
/// them
ImportKinds kindsFrom(const std::function<QList<core::KindRef>(core::BookPlace)>& kindsIn,
                      const RoomOf& roomOf) {
    ImportKinds kinds;
    QSet<QString> seen;
    const QString language = programLanguage();
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        for (const core::KindRef& kind : kindsIn(place)) {
            if (!kind || seen.contains(kind.reference())) {
                continue;
            }
            seen.insert(kind.reference());
            addKind(kinds, kind, place, language, roomOf);
        }
    }
    return kinds;
}

}  // namespace

const ImportKind* ImportKinds::find(const QString& reference) const {
    const auto found = std::ranges::find_if(
        kinds, [&reference](const ImportKind& kind) { return kind.kind.reference() == reference; });
    return found != kinds.cend() ? &*found : nullptr;
}

ImportKinds importKindsOf(const core::ProjectManager& book) {
    const core::BookProject* project = book.project();
    if (project == nullptr || book.book() == nullptr) {
        return {};
    }
    const core::BookTypeRegistry& registry = core::ProjectManager::installedBookTypes();
    // The elements of each kind the book has now
    std::map<const core::ElementKind*, int> counts;
    for (const core::ProjectElement* element : project->readingOrder(book.currentBookIndex())) {
        if (const core::KindRef kind = core::BookProject::kindOf(registry, *element)) {
            ++counts[kind.kind];
        }
    }
    ImportKinds kinds = kindsFrom(
        [project, &registry](core::BookPlace place) { return project->kindsIn(registry, place); },
        [&counts](const core::KindRef& kind) {
            return kind.kind->limit > 0 ? std::max(0, kind.kind->limit - counts[kind.kind]) : -1;
        });
    kinds.main = book.mainTextKind();
    kinds.titles = importKindTitles(book);
    return kinds;
}

ImportKinds importKindsOf(const core::BookTypeRegistry& registry, const QString& typeId) {
    ImportKinds kinds = kindsFrom(
        [&registry, &typeId](core::BookPlace place) { return registry.kindsIn(typeId, place); },
        [](const core::KindRef& kind) { return kind.kind->limit > 0 ? kind.kind->limit : -1; });
    if (const core::BookTypePackage* type = registry.package(typeId); type != nullptr) {
        kinds.main = registry.findKind(type->id, type->primaryKind);
    }
    if (!kinds.main && !kinds.kinds.isEmpty()) {
        kinds.main = kinds.kinds.front().kind;
    }
    QList<core::KindRef> all;
    for (const ImportKind& kind : std::as_const(kinds.kinds)) {
        all.append(kind.kind);
    }
    kinds.titles = importKindTitles(all, kinds.main);
    return kinds;
}

}  // namespace kalahari::gui
