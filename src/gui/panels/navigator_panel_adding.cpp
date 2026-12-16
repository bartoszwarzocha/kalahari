// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_adding.cpp
/// @brief NavigatorPanel: Add... on a node – where it adds and the kinds it names

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QTreeWidgetItem>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

using navigator::ID_ROLE;
using navigator::isWorkshopNode;
using navigator::KIND_ROLE;
using navigator::sectionPlaceOf;
using navigator::typeOf;

namespace {

/// The kind of @p node of the Workshop of @p book: of a group of it, or of an element of it
core::KindRef workshopKindOf(const core::ProjectManager& book, const QTreeWidgetItem* node) {
    if (NavigatorPanel::isWorkshopItem(node)) {
        const core::ProjectElement* element = book.findElement(node->data(0, ID_ROLE).toString());
        return element != nullptr ? core::ProjectManager::kindOf(*element) : core::KindRef{};
    }
    const std::optional<core::KindReference> reference =
        core::KindReference::parse(node->data(0, KIND_ROLE).toString());
    return reference ? core::ProjectManager::installedBookTypes().findKind(reference->packageId,
                                                                            reference->kindId)
                     : core::KindRef{};
}

/// Where Add... adds on @p item of the Workshop of @p book: all its kinds on the Workshop; its
/// kind on a group of it or an element of it; on a group of groups (Libraries, Materials) the
/// kinds of its groups the program makes elements of. None on a kind the program does not
/// have.
std::optional<AddTarget> workshopTargetOf(const core::ProjectManager& book,
                                          const QTreeWidgetItem* item) {
    AddTarget target;
    target.scope = AddTarget::Scope::Workshop;
    const QString type = typeOf(item);
    if (type == QLatin1String("workshop_shelf")) {
        for (int i = 0; i < item->childCount(); ++i) {
            if (const core::KindRef kind = workshopKindOf(book, item->child(i));
                core::ProjectManager::canAdd(kind)) {
                target.kinds.append(kind);
            }
        }
    } else if (type != QLatin1String("workshop")) {
        const core::KindRef kind = workshopKindOf(book, item);
        if (!kind) {
            return std::nullopt;
        }
        target.kinds.append(kind);
        target.kind = kind;
    }
    return target;
}

/// Where Add... adds on @p item of the book: the book, a section, a group, or after an
/// element; none on the other nodes
std::optional<AddTarget> bookTargetOf(const QTreeWidgetItem* item) {
    const QString type = typeOf(item);
    AddTarget target;
    if (type == QLatin1String("book")) {
        target.scope = AddTarget::Scope::Book;
    } else if (const std::optional<core::BookPlace> place = sectionPlaceOf(type)) {
        target.scope = AddTarget::Scope::Section;
        target.place = *place;
    } else if (type == QLatin1String("group_element")) {
        target.scope = AddTarget::Scope::Group;
        target.id = item->data(0, ID_ROLE).toString();
    } else if (type == QLatin1String("text_element") || type == QLatin1String("window_element")) {
        target.scope = AddTarget::Scope::Element;
        target.id = item->data(0, ID_ROLE).toString();
    } else {
        return std::nullopt;
    }
    return target;
}

/// The kinds Add... names on a node, each once (NavigatorPanel::namedKindsOf())
class NamedKinds {
public:
    /// Add @p kind, unless it is there already
    void append(const core::KindRef& kind) {
        if (kind && std::ranges::none_of(m_kinds, [&kind](const core::KindRef& other) {
                return other.kind == kind.kind;
            })) {
            m_kinds.append(kind);
        }
    }

    /// Add @p kind when the program can add it, below its limit there (@p available)
    void appendOffered(const QList<core::KindRef>& available, const core::KindRef& kind) {
        if (isOffered(available, kind)) {
            append(kind);
        }
    }

    /// Whether the program can add @p kind, below its limit there (@p available)
    static bool isOffered(const QList<core::KindRef>& available, const core::KindRef& kind) {
        return kind && core::ProjectManager::canAdd(kind) &&
               std::ranges::any_of(available, [&kind](const core::KindRef& other) {
                   return other.kind == kind.kind;
               });
    }

    [[nodiscard]] QList<core::KindRef> kinds() && { return std::move(m_kinds); }

private:
    QList<core::KindRef> m_kinds;
};

/// The kinds Add... names on a node of the Workshop of @p book whose kinds are @p target's:
/// those the program makes elements of. A node of several kinds (the Workshop, Materials)
/// leaves the kinds of materials, many of the same weight, to the window, as the front and
/// back sections do. The clippings come from Edit > Cut to Clippings: one is added by hand only
/// in the window; a text for publishers there too, where its part is chosen.
void nameWorkshopKinds(NamedKinds& named, const core::ProjectManager& book,
                       const AddTarget& target) {
    const QList<core::KindRef> available = book.kindsFor(core::BookPlace::Workshop);
    const core::BookProject* project = book.project();
    const QList<core::KindRef> all =
        target.kinds.isEmpty() && project != nullptr
            ? project->kindsIn(core::ProjectManager::installedBookTypes(),
                               core::BookPlace::Workshop)
            : target.kinds;
    const bool several = all.size() > 1;
    const core::KindRef clipping = core::ProjectManager::clippingKind();
    const core::KindRef publishing = core::ProjectManager::publishingKind();
    for (const core::KindRef& kind : all) {
        const bool inWindow = kind.kind->isMaterial() ||
                              (clipping && kind.kind == clipping.kind) ||
                              (publishing && kind.kind == publishing.kind);
        if (!(several && inWindow)) {
            named.appendOffered(available, kind);
        }
    }
}

/// The kind Add... names on element @p elementId of @p book: its own kind, after it; else the
/// main text of the book where its list has it (a chapter after the prologue)
void nameElementKind(NamedKinds& named, const core::ProjectManager& book,
                     const QString& elementId) {
    const core::BookProject* project = book.project();
    const std::optional<core::ElementPlace> at =
        project != nullptr ? project->placeOf(elementId) : std::nullopt;
    const core::ProjectElement* element = book.findElement(elementId);
    if (!at || element == nullptr) {
        return;
    }
    const QList<core::KindRef> available = book.kindsFor(at->place, at->groupId);
    if (const core::KindRef own = core::ProjectManager::kindOf(*element);
        NamedKinds::isOffered(available, own)) {
        named.append(own);
    } else {
        named.appendOffered(available, book.mainTextKind());
    }
}

}  // namespace

AddChooser NavigatorPanel::addChooser() {
    const auto chooser =
        core::SettingsManager::getInstance().get<std::string>(ADD_WINDOW_SETTING, "sections");
    if (chooser == "book") {
        return AddChooser::Book;
    }
    return chooser == "place" ? AddChooser::None : AddChooser::Sections;
}

std::optional<AddTarget> NavigatorPanel::addTargetOf(const QTreeWidgetItem* item) const {
    if (m_book.project() == nullptr) {
        return std::nullopt;
    }
    // The project and no node: the book, when the window chooses where it adds
    if (item == nullptr || typeOf(item) == QLatin1String("document")) {
        return addChooser() == AddChooser::None ? std::nullopt
                                                : std::optional<AddTarget>(AddTarget{});
    }
    if (isWorkshopNode(typeOf(item)) || isWorkshopItem(item)) {
        return workshopTargetOf(m_book, item);
    }
    return bookTargetOf(item);
}

std::vector<std::shared_ptr<core::IWindowEditorProvider>> NavigatorPanel::windowEditorsAddedAt(
    const QTreeWidgetItem* item) const {
    std::vector<std::shared_ptr<core::IWindowEditorProvider>> providers;
    const std::optional<AddTarget> target = addTargetOf(item);
    if (!target || target->scope != AddTarget::Scope::Workshop) {
        return providers;
    }
    for (const core::KindRef& kind : target->kinds) {
        if (!kind || kind.kind->editor.isEmpty()) {
            continue;
        }
        std::shared_ptr<core::IWindowEditorProvider> provider =
            core::windowEditorProvider(kind.kind->editor);
        if (provider && std::ranges::find(providers, provider) == providers.cend()) {
            providers.push_back(std::move(provider));
        }
    }
    return providers;
}

QList<core::KindRef> NavigatorPanel::namedKindsOf(const QTreeWidgetItem* item) const {
    const std::optional<AddTarget> target = addTargetOf(item);
    if (!target || core::SettingsManager::getInstance().get<std::string>(ADD_COMMANDS_SETTING,
                                                                         "named") == "single") {
        return {};
    }
    NamedKinds named;
    switch (target->scope) {
    case AddTarget::Scope::Workshop:
        nameWorkshopKinds(named, m_book, *target);
        break;
    case AddTarget::Scope::Book:
        // The main text (a chapter) and the group (a part) of the book
        named.append(m_book.chapterKindFor(core::BookPlace::Main));
        named.append(m_book.partKind());
        break;
    case AddTarget::Scope::Section:
        // The main section: a part and a chapter; the front and back sections have many kinds
        // of the same weight, so the window shows them
        if (target->place == core::BookPlace::Main) {
            named.append(m_book.partKind());
            named.append(m_book.chapterKindFor(core::BookPlace::Main));
        }
        break;
    case AddTarget::Scope::Group:
        named.append(m_book.chapterKindFor(core::BookPlace::Main, target->id));
        break;
    case AddTarget::Scope::Element:
        nameElementKind(named, m_book, target->id);
        break;
    }
    return std::move(named).kinds();
}

void NavigatorPanel::addOn(const QTreeWidgetItem* item, const core::KindRef& kind) {
    std::optional<AddTarget> target = addTargetOf(item);
    if (!target || !changeRefusal().isEmpty()) {
        return;
    }
    // A kind chosen by its name: its small window, without the kinds
    if (kind) {
        target->kind = kind;
        target->byName = true;
    }
    emit requestAdd(*target);
}

}  // namespace kalahari::gui
