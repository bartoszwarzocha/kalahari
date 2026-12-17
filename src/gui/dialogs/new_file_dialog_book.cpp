// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_dialog_book.cpp
/// @brief New File and Add Element: what the window offers – the kinds of the book by its parts
/// and of the Workshop, each described, and the kind chosen at the start

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/detail/new_file_entry.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/publishing_names.h"
#include "kalahari/gui/section_words.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// The kinds of the groups of the book (a part, a cycle), for the words that say where the
/// elements of a kind can be: "in parts"
QList<core::KindRef> groupKindsOf(const core::BookProject& project,
                                  const core::BookTypeRegistry& registry)
{
    QList<core::KindRef> groups;
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        for (const core::KindRef& kind : project.kindsIn(registry, place)) {
            if (kind.kind->form == core::ElementForm::Group && !groups.contains(kind)) {
                groups.append(kind);
            }
        }
    }
    return groups;
}

/// Index in @p kinds of the first kind of which an element can be made, preferring the kind of
/// @p kind and then the main part of the book, among the kinds of @p places (empty: of all the
/// parts); -1: none
int indexOfKind(const QList<NewFileKind>& kinds, const core::KindRef& kind,
                const QList<core::BookPlace>& places)
{
    int found = -1;
    for (qsizetype index = 0; index < kinds.size(); ++index) {
        const NewFileKind& entry = kinds.at(index);
        if (!entry.unavailable.isEmpty() || !kind || entry.kind != kind ||
            (!places.isEmpty() && !places.contains(entry.section))) {
            continue;
        }
        if (found < 0 || entry.section == core::BookPlace::Main) {
            found = static_cast<int>(index);
        }
        if (entry.section == core::BookPlace::Main) {
            break;
        }
    }
    return found;
}

/// Index in @p kinds of the first kind of @p places (empty: of all the parts) of which an
/// element can be made; -1: none
int firstAvailable(const QList<NewFileKind>& kinds, const QList<core::BookPlace>& places)
{
    for (qsizetype index = 0; index < kinds.size(); ++index) {
        const NewFileKind& entry = kinds.at(index);
        if (entry.unavailable.isEmpty() && (places.isEmpty() || places.contains(entry.section))) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

/// The window's book before its kinds: what a new material of the cover needs from the book
/// open in @p pm
NewFileDialog::Book bookOf(const core::ProjectManager& pm)
{
    NewFileDialog::Book book;
    book.coverTitle = [&pm](const QString& part) { return CoverNames::newTitle(pm, part); };
    book.coverParts = pm.coverParts();
    return book;
}

/// Add Element's book before its kinds, opened on @p target in the book open in @p pm: also
/// what a new text for publishers needs, and the part of the cover the target asks for
NewFileDialog::Book addingBookOf(const core::ProjectManager& pm, const AddTarget& target)
{
    NewFileDialog::Book book = bookOf(pm);
    NewFileDialog::setPublishing(book, pm, target);
    book.adding = true;
    book.coverPart = target.coverPart;
    return book;
}

/// Where Add Element opened on a target adds a new element
struct TargetPlace {
    /// The part of the book or the Workshop; none: the whole book (AddTarget::Scope::Book)
    std::optional<core::BookPlace> place;
    /// The group of the target, whose kinds go inside it; nullptr: none
    const core::ProjectElement* group = nullptr;
    QString afterId;              ///< The element a new one goes right after; empty: none
    QList<core::KindRef> wanted;  ///< The kinds chosen at the start, the first that can be made

    /// @brief The id of the group; empty: none
    [[nodiscard]] QString groupId() const { return group != nullptr ? group->id : QString(); }
};

/// Where Add Element opened on @p target adds in the book open in @p pm, and the kinds it
/// chooses first: the one of the target, then the kind of its element or of its group of the
/// Workshop; none when the book has no element or group of the target
std::optional<TargetPlace> targetPlaceOf(const core::ProjectManager& pm, const AddTarget& target)
{
    TargetPlace place;
    place.wanted = {target.kind};
    switch (target.scope) {
    case AddTarget::Scope::Book:
        return place;
    case AddTarget::Scope::Section:
        place.place = target.place;
        return place;
    case AddTarget::Scope::Workshop:
        place.place = core::BookPlace::Workshop;
        place.wanted.append(target.kinds);
        return place;
    case AddTarget::Scope::Group:
    case AddTarget::Scope::Element:
        break;
    }
    const std::optional<core::ElementPlace> at = pm.project()->placeOf(target.id);
    if (!at) {
        return std::nullopt;
    }
    place.place = at->place;
    QString groupId = at->groupId;
    if (target.scope == AddTarget::Scope::Group) {
        groupId = target.id;
    } else {
        place.afterId = target.id;
        if (const core::ProjectElement* element = pm.findElement(target.id)) {
            place.wanted.append(core::ProjectManager::kindOf(*element));
        }
    }
    if (!groupId.isEmpty()) {
        place.group = pm.findElement(groupId);
        if (place.group == nullptr) {
            return std::nullopt;
        }
    }
    return place;
}

/// The kinds the window offers in the book open in a project manager, described, with the
/// places of their new elements
class Offer {
public:
    /// @brief The kinds of the book open in @p pm, which must outlive the offer
    explicit Offer(const core::ProjectManager& pm)
        : m_pm(&pm)
        , m_registry(&core::ProjectManager::installedBookTypes())
        , m_groups(groupKindsOf(*pm.project(), *m_registry))
    {
    }

    /// @brief Add part @p place of the book to @p book: its list of places and the name of
    /// its tiles, @p name, else its name in the Navigator, or in a book without sections its
    /// place in the book ("Content")
    void addSection(NewFileDialog::Book& book, core::BookPlace place,
                    const QString& name = QString()) const
    {
        const core::ProjectBook& projectBook = *m_pm->book();
        // A book without sections has no rows of its parts
        const QString rowName = projectBook.partsLayer ? projectBook.sectionName(place) : QString();
        QList<core::ProjectElement> elements =
            m_pm->project()->elementsIn(place, m_pm->currentBookIndex());
        book.sections.append(PickerSection{.place = place,
                                           .name = rowName,
                                           .words = SectionWords::forPart(&projectBook, place),
                                           .elements = std::move(elements)});
        const QString partName = projectBook.partsLayer ? rowName : SectionWords::groupName(place);
        book.groupNames.append(name.isEmpty() ? partName : name);
    }

    /// @brief Add to @p book the kinds of part @p place of which the book can have more
    /// elements, without the groups: a group is no file, the Navigator adds it (New File)
    void addFileKinds(NewFileDialog::Book& book, core::BookPlace place) const
    {
        const QList<core::KindRef> offered = m_pm->kindsFor(place);
        for (const core::KindRef& kind : m_pm->project()->kindsIn(*m_registry, place)) {
            if (kind.kind->form != core::ElementForm::Group && kind.offeredIn(place)) {
                book.kinds.append(entry(kind, place, offered));
            }
        }
    }

    /// @brief Add to @p book all the kinds of part @p place (Add Element with a choice); at
    /// @p target, those that can be inside its group go there, and all of them right after
    /// its element when they can
    void addAllKinds(NewFileDialog::Book& book, core::BookPlace place,
                     const TargetPlace& target) const
    {
        const QString groupId = target.groupId();
        const QList<core::KindRef> offered = m_pm->kindsFor(place);
        const QList<core::KindRef> inside =
            groupId.isEmpty() ? QList<core::KindRef>() : m_pm->kindsFor(place, groupId);
        for (const core::KindRef& kind : allKindsOf(place, target)) {
            const bool inGroup = inside.contains(kind);
            book.kinds.append(entry(kind, place, inGroup ? inside : offered,
                                    inGroup ? groupId : QString(), target.afterId));
        }
    }

    /// @brief Add to @p book the kinds of part @p place, or of the group of @p target, right
    /// after its element when they can (Add Element without a choice)
    void addKindsAt(NewFileDialog::Book& book, core::BookPlace place,
                    const TargetPlace& target) const
    {
        const QString groupId = target.groupId();
        const QList<core::KindRef> offered = m_pm->kindsFor(place, groupId);
        const bool inGroup = target.group != nullptr;
        const QList<core::KindRef> kinds =
            inGroup ? m_pm->project()->kindsInside(*m_registry, target.group->kind.kindId)
                    : m_pm->project()->kindsIn(*m_registry, place);
        for (const core::KindRef& kind : kinds) {
            if (inGroup || kind.offeredIn(place)) {
                book.kinds.append(entry(kind, place, offered, groupId, target.afterId));
            }
        }
    }

    /// @brief Add the Workshop to @p book: its list, named as the Navigator names it, and its
    /// kinds, those of @p only when it has any; its elements are in alphabetical order
    void addWorkshop(NewFileDialog::Book& book, const QList<core::KindRef>& only = {}) const
    {
        const core::BookProject& project = *m_pm->project();
        const core::BookPlace place = core::BookPlace::Workshop;
        book.sections.append(PickerSection{.place = place,
                                           .name = QString(),
                                           .words = SectionWords{},
                                           .elements = project.elementsIn(place)});
        book.groupNames.append(NavigatorPanel::workshopName(project));
        const QList<core::KindRef> offered = m_pm->kindsFor(place);
        for (const core::KindRef& kind : project.kindsIn(*m_registry, place)) {
            if (only.isEmpty() || only.contains(kind)) {
                book.kinds.append(entry(kind, place, offered));
            }
        }
    }

    /// @brief The name of the tiles of the kinds of @p group, e.g. a part: "In the part
    /// "Part I""
    [[nodiscard]] QString groupTilesName(const core::ProjectElement& group) const
    {
        return core::fillWords(
                   //: The name of the tiles of the kinds of a group, e.g. a part, in the Add
                   //: Element window; %1: its title. In Polish: W {group:locative} „%1”
                   NewFileDialog::tr("In the {group} \"%1\""),
                   {{QStringLiteral("group"), wordsOf(*m_registry, group)}})
            .arg(group.title);
    }

private:
    /// @brief The kinds of part @p place offered there, and after them those that can be
    /// inside the group of @p target
    [[nodiscard]] QList<core::KindRef> allKindsOf(core::BookPlace place,
                                                  const TargetPlace& target) const
    {
        QList<core::KindRef> kinds;
        for (const core::KindRef& kind : m_pm->project()->kindsIn(*m_registry, place)) {
            if (kind.offeredIn(place)) {
                kinds.append(kind);
            }
        }
        if (target.group != nullptr) {
            for (const core::KindRef& kind :
                 m_pm->project()->kindsInside(*m_registry, target.group->kind.kindId)) {
                if (!kinds.contains(kind)) {
                    kinds.append(kind);
                }
            }
        }
        return kinds;
    }

    /// @brief The entry of @p kind of part @p place, which the book can have more of when
    /// @p offered has its kind, with the place of a new element: right after @p afterId when
    /// it can go there, else the usual one in group @p groupId (empty: in the part)
    [[nodiscard]] NewFileKind entry(const core::KindRef& kind, core::BookPlace place,
                                    const QList<core::KindRef>& offered,
                                    const QString& groupId = QString(),
                                    const QString& afterId = QString()) const
    {
        NewFileKind entry = new_file::entryOf(*m_pm, kind, place, offered.contains(kind), m_groups);
        if (entry.unavailable.isEmpty()) {
            const std::optional<core::ElementPlace> after =
                afterId.isEmpty() ? std::nullopt : m_pm->newPlaceAfter(afterId, kind);
            entry.place = after ? *after : m_pm->newPlaceOf(kind, place, groupId);
        }
        return entry;
    }

    const core::ProjectManager* m_pm;
    const core::BookTypeRegistry* m_registry;
    QList<core::KindRef> m_groups;  ///< The group kinds of the book, for the words of a kind
};

} // anonymous namespace

int NewFileDialog::Book::startIndexOf(const QList<core::KindRef>& wanted,
                                      const QList<core::BookPlace>& places) const
{
    for (const core::KindRef& kind : wanted) {
        if (const int index = indexOfKind(kinds, kind, places); index >= 0) {
            return index;
        }
    }
    return firstAvailable(kinds, places);
}

NewFileDialog::Book NewFileDialog::openBook(const core::ProjectManager& pm,
                                            const QString& untitled)
{
    Book book = bookOf(pm);
    book.untitled = untitled;
    if (pm.project() == nullptr || pm.book() == nullptr) {
        return book;
    }
    book.mainKind = pm.mainTextKind();
    const Offer offer(pm);
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        offer.addSection(book, place);
        offer.addFileKinds(book, place);
    }

    // An empty text file with the book goes to the files of the book outside its text
    if (const QString path = pm.newBookFile(); !path.isEmpty()) {
        book.bookFile = new_file::inFolder(path);
    }

    // The main text kind in the main part; without it, the first kind of which an element can
    // be made
    book.current = book.startIndexOf({book.mainKind});
    return book;
}

void NewFileDialog::setPublishing(Book& book, const core::ProjectManager& pm,
                                  const AddTarget& target)
{
    book.publishingPart = target.publishingPart;
    book.publishingTemplates = pm.publishingTemplates();
    book.publishingTitle = [&pm](const QString& part) {
        return core::PublishingTexts::parts().contains(part) ? PublishingNames::newTitle(pm, part)
                                                             : CoverNames::newTitle(pm, part);
    };
}

NewFileDialog::Book NewFileDialog::forAdding(const core::ProjectManager& pm,
                                             const AddTarget& target, AddChooser chooser)
{
    Book book = chooser == AddChooser::None ? forPlace(pm, target)
                                            : forChoice(pm, target, chooser);
    // A kind chosen by its name: the small window of that kind at the place of the target, when
    // an element of it can be made there; else the usual window, whose greyed tile says why
    // not. The kinds stay, unseen: a tagline for publishers is a material of the cover.
    if (target.byName && target.kind && book.current >= 0 &&
        book.kinds.at(book.current).kind == target.kind) {
        book.byName = true;
        book.chooser = AddChooser::None;
    }
    return book;
}

NewFileDialog::Book NewFileDialog::forChoice(const core::ProjectManager& pm,
                                             const AddTarget& target, AddChooser chooser)
{
    Book book = addingBookOf(pm, target);
    book.chooser = chooser;
    if (pm.project() == nullptr || pm.book() == nullptr) {
        return book;
    }
    book.bookName = NavigatorPanel::bookName(*pm.book());
    book.mainKind = pm.mainTextKind();

    // The part the window starts at, the group whose kinds go inside it there and the element
    // they go right after
    const std::optional<TargetPlace> at = targetPlaceOf(pm, target);
    if (!at) {
        return book;
    }
    book.start = at->place.value_or(core::BookPlace::Main);

    // Each part of the book with all its kinds, those of the target where the window starts;
    // the Workshop with all its kinds
    const Offer offer(pm);
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        offer.addSection(book, place);
        offer.addAllKinds(book, place, place == book.start ? *at : TargetPlace{});
    }
    offer.addWorkshop(book);

    // The kind chosen at the start is one of the part the window starts at; with the whole
    // book to choose from, else one of the other sections
    QList<core::KindRef> wanted = at->wanted;
    wanted.append(book.mainKind);
    book.current = book.startIndexOf(wanted, {book.start});
    if (book.current < 0 && chooser == AddChooser::Book &&
        book.start != core::BookPlace::Workshop) {
        const QList<core::BookPlace> sections(core::BOOK_SECTIONS.cbegin(),
                                              core::BOOK_SECTIONS.cend());
        book.current = book.startIndexOf(wanted, sections);
    }
    return book;
}

NewFileDialog::Book NewFileDialog::forPlace(const core::ProjectManager& pm,
                                            const AddTarget& target)
{
    Book book = addingBookOf(pm, target);
    if (pm.project() == nullptr || pm.book() == nullptr) {
        return book;
    }
    book.mainKind = pm.mainTextKind();
    const Offer offer(pm);

    // The kinds chosen at the start, the first that can be made: the one of the target, then
    // the kind of the element the window was opened on, then the main text kind of the book
    QList<core::KindRef> wanted{target.kind};
    if (target.scope == AddTarget::Scope::Workshop) {
        // The Workshop: its kinds only, or those of a group or an element of it; its elements
        // are in alphabetical order, so no list of places
        offer.addWorkshop(book, target.kinds);
    } else {
        // The parts of the book the window offers the kinds of, or the group whose kinds it
        // offers inside it; an element: the kinds of its list, right after it
        const std::optional<TargetPlace> at = targetPlaceOf(pm, target);
        if (!at) {
            return book;
        }
        wanted = at->wanted;
        // The tiles of a group are named after it: "In the part "Part I""
        const QString name =
            at->group != nullptr ? offer.groupTilesName(*at->group) : QString();
        for (const core::BookPlace place : core::BOOK_SECTIONS) {
            offer.addSection(book, place, name);
            if (!at->place || *at->place == place) {
                offer.addKindsAt(book, place, *at);
            }
        }
    }
    wanted.append(book.mainKind);
    book.current = book.startIndexOf(wanted);
    return book;
}

} // namespace kalahari::gui::dialogs
