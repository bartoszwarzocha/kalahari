// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project.cpp
/// @brief Book project: the parts of its books, its elements and where they are

#include <kalahari/core/book_project.h>

#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/detail/book_project_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/publishing_texts.h>

#include <QUuid>

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

using klh::BOOK_PARTS;
using klh::BookPart;
using klh::SCENE_FIELDS;
using klh::SceneField;

/// The part @p place of a book among BOOK_PARTS; @p place is not the Workshop
klh::BookParts::const_iterator bookPart(BookPlace place) {
    Q_ASSERT(place != BookPlace::Workshop);
    return std::ranges::find(BOOK_PARTS, place, &BookPart::place);
}

/// The list of elements of @p Project: const for a const project
template <typename Project>
using ElementList = std::conditional_t<std::is_const_v<Project>, const QList<ProjectElement>,
                                       QList<ProjectElement>>;

/// Where an element is in a list of elements, at any depth
template <typename List>
struct PlaceInList {
    List* list = nullptr;  ///< The list that holds it; nullptr: it is not there
    QString groupId;       ///< The group of that list; empty: the list looked in
    qsizetype index = -1;  ///< Its index in that list
};

/// Where element @p id is in @p list, at any depth
template <typename List>
PlaceInList<List> placeInList(List& list, const QString& id) {
    // The lists still to look in, each with its group
    std::vector<std::pair<List*, QString>> waiting{{&list, QString()}};
    while (!waiting.empty()) {
        const auto [inside, groupId] = waiting.back();
        waiting.pop_back();
        for (qsizetype i = 0; i < inside->size(); ++i) {
            auto& element = (*inside)[i];
            if (element.id == id) {
                return {.list = inside, .groupId = groupId, .index = i};
            }
            waiting.emplace_back(&element.elements, element.id);
        }
    }
    return {};
}

/// The list in @p list, at any depth, that holds element @p id; @p index gets its index
template <typename List>
List* findInList(List& list, const QString& id, qsizetype& index) {
    const PlaceInList<List> found = placeInList(list, id);
    if (found.list != nullptr) {
        index = found.index;
    }
    return found.list;
}

/// The list in @p project that holds element @p id, or the files of a book outside its text
/// that hold it; @p index gets its index
template <typename Project>
ElementList<Project>* findList(Project& project, const QString& id, qsizetype& index) {
    for (auto& book : project.books) {
        for (const BookPart& part : BOOK_PARTS) {
            if (ElementList<Project>* list = findInList(book.*part.elements, id, index)) {
                return list;
            }
        }
        if (ElementList<Project>* files = findInList(book.files, id, index)) {
            return files;
        }
    }
    return findInList(project.workshop.elements, id, index);
}

/// The place of element @p id in @p list, at any depth: @p place gets its group and index
bool findPlaceIn(const QList<ProjectElement>& list, const QString& id, ElementPlace& place) {
    const PlaceInList<const QList<ProjectElement>> found = placeInList(list, id);
    if (found.list == nullptr) {
        return false;
    }
    place.groupId = found.groupId;
    place.index = found.index;
    return true;
}

}  // namespace

// =============================================================================
// ScenePlot
// =============================================================================

QMap<QString, QString> ScenePlot::toAttributes() const {
    QMap<QString, QString> attributes;
    for (const SceneField& field : SCENE_FIELDS) {
        if (const QString& value = this->*field.member; !value.isEmpty()) {
            attributes.insert(QLatin1String(field.key), value);
        }
    }
    return attributes;
}

const QStringList& ScenePlot::fieldNames() {
    static const QStringList NAMES = [] {
        QStringList names;
        for (const SceneField& field : SCENE_FIELDS) {
            names << QLatin1String(field.key);
        }
        return names;
    }();
    return NAMES;
}

ScenePlot ScenePlot::fromAttributes(const QMap<QString, QString>& attributes) {
    ScenePlot plot;
    for (const SceneField& field : SCENE_FIELDS) {
        plot.*field.member = attributes.value(QLatin1String(field.key));
    }
    return plot;
}

// =============================================================================
// Names of the parts of a book
// =============================================================================

QString SectionNameSet::name(BookPlace place, const QString& language) const {
    switch (place) {
    case BookPlace::Front:
        return front.text(language);
    case BookPlace::Main:
        return main.text(language);
    case BookPlace::Back:
        return back.text(language);
    case BookPlace::Workshop:
        break;
    }
    return {};
}

const QList<SectionNameSet>& ProjectBook::sectionNameSets() {
    // Names in the language of the book, like the titles of new elements; a language without
    // names of its own gets the English ones
    static const QList<SectionNameSet> sets = [] {
        const auto text = [](const char* polish, const char* english) {
            LocalizedText localized;
            localized.values.insert(QStringLiteral("pl"), QString::fromUtf8(polish));
            localized.values.insert(QStringLiteral("en"), QString::fromUtf8(english));
            return localized;
        };
        return QList<SectionNameSet>{
            {.id = QStringLiteral("sections"),
             .front = text("Sekcja początkowa", "Front Section"),
             .main = text("Sekcja główna", "Main Section"),
             .back = text("Sekcja końcowa", "Back Section")},
            {.id = QStringLiteral("matter"),
             .front = text("Strony początkowe", "Front Matter"),
             .main = text("Tekst główny", "Body"),
             .back = text("Strony końcowe", "Back Matter")},
            {.id = QStringLiteral("fragments"),
             .front = text("Fragment początkowy", "Opening Fragment"),
             .main = text("Fragment główny", "Main Fragment"),
             .back = text("Fragment końcowy", "Closing Fragment")},
            {.id = QStringLiteral("arc"),
             .front = text("Otwarcie", "Opening"),
             .main = text("Rozwinięcie", "Development"),
             .back = text("Zamknięcie", "Closing")},
        };
    }();
    return sets;
}

CaptionLabelNumbering BookCaptions::numberingOf(const QString& label) const {
    for (const CaptionLabelNumbering& numbered : numbering) {
        if (numbered.label == label) {
            return numbered;
        }
    }
    CaptionLabelNumbering fallback;
    fallback.label = label;
    return fallback;
}

const SectionNameSet& ProjectBook::sectionNameSet() const {
    const QList<SectionNameSet>& sets = sectionNameSets();
    const auto found = std::find_if(sets.cbegin(), sets.cend(),
                                    [this](const SectionNameSet& set) {
                                        return set.id == sectionSet;
                                    });
    return found != sets.cend() ? *found : sets.first();
}

QString ProjectBook::sectionName(BookPlace place) const {
    if (sectionSet == QLatin1String(CUSTOM_SECTIONS) && place != BookPlace::Workshop) {
        return sectionNames.value(std::distance(BOOK_PARTS.cbegin(), bookPart(place)));
    }
    return sectionNameSet().name(place, language);
}

BookSections ProjectBook::sections() const {
    BookSections sections;
    sections.shown = partsLayer;
    sections.set = sectionSet;
    if (sectionSet == QLatin1String(CUSTOM_SECTIONS)) {
        sections.names = sectionNames;
    }
    return sections;
}

void ProjectBook::setSections(const BookSections& sections) {
    partsLayer = sections.shown;
    sectionSet = sections.set;
    sectionNames.clear();
    if (sectionSet != QLatin1String(CUSTOM_SECTIONS)) {
        sectionNamesExtra = QJsonObject();  // the fields of names the book no longer has
        return;
    }
    const SectionNameSet& first = sectionNameSets().first();
    for (const BookPart& part : BOOK_PARTS) {
        // The name given at the place of the part in the list
        const QString given = sections.names.value(sectionNames.size()).trimmed();
        sectionNames << (given.isEmpty() ? first.name(part.place, language) : given);
    }
}

QStringList ProjectElement::linkTargets() const {
    QStringList targets;
    targets.reserve(links.size());
    for (const ElementLink& link : links) {
        targets << link.to;
    }
    return targets;
}

const ElementLink* ProjectElement::linkTo(const QString& target) const {
    const auto found =
        std::find_if(links.cbegin(), links.cend(),
                     [&target](const ElementLink& link) { return link.to == target; });
    return found == links.cend() ? nullptr : &*found;
}

bool ProjectElement::isRotation(int degrees) {
    constexpr int QUARTER_TURN = 90;
    constexpr int FULL_TURN = 360;
    return degrees >= 0 && degrees < FULL_TURN && degrees % QUARTER_TURN == 0;
}

bool ProjectElement::operator==(const ProjectElement& other) const {
    // Its own fields, without the elements inside it
    const auto ownFieldsOf = [](const ProjectElement& element) {
        return std::tie(element.id, element.kind, element.title, element.file, element.url,
                        element.status, element.firstPage, element.description,
                        element.fields, element.links, element.rotation, element.cover,
                        element.clipping, element.card, element.plot, element.source,
                        element.bookmarks, element.highlights, element.lastPage, element.quote,
                        element.publishing, element.spread, element.bookId, element.viewExtra,
                        element.extra);
    };
    // The elements still to compare, each with its pair, at any depth
    std::vector<std::pair<const ProjectElement*, const ProjectElement*>> waiting{{this, &other}};
    while (!waiting.empty()) {
        const auto [element, paired] = waiting.back();
        waiting.pop_back();
        if (ownFieldsOf(*element) != ownFieldsOf(*paired) ||
            element->elements.size() != paired->elements.size()) {
            return false;
        }
        for (qsizetype i = 0; i < element->elements.size(); ++i) {
            waiting.emplace_back(&element->elements.at(i), &paired->elements.at(i));
        }
    }
    return true;
}

// =============================================================================
// Elements
// =============================================================================

QList<ProjectElement>& BookProject::elementsIn(BookPlace place, qsizetype book) {
    if (place == BookPlace::Workshop) {
        return workshop.elements;
    }
    Q_ASSERT(book >= 0 && book < books.size());
    return books[book].*bookPart(place)->elements;
}

const QList<ProjectElement>& BookProject::elementsIn(BookPlace place, qsizetype book) const {
    if (place == BookPlace::Workshop) {
        return workshop.elements;
    }
    Q_ASSERT(book >= 0 && book < books.size());
    return books.at(book).*bookPart(place)->elements;
}

QList<const ProjectElement*> BookProject::readingOrder(qsizetype book) const {
    QList<const ProjectElement*> order;
    for (const BookPart& part : BOOK_PARTS) {
        order << allElementsIn(elementsIn(part.place, book));
    }
    return order;
}

ProjectElement* BookProject::findElement(const QString& elementId) {
    qsizetype index = -1;
    QList<ProjectElement>* list = findList(*this, elementId, index);
    return list != nullptr ? &(*list)[index] : nullptr;
}

const ProjectElement* BookProject::findElement(const QString& elementId) const {
    qsizetype index = -1;
    const QList<ProjectElement>* list = findList(*this, elementId, index);
    return list != nullptr ? &list->at(index) : nullptr;
}

const BookParagraphStyle* BookProject::findParagraphStyle(const QString& styleId) const {
    const auto it =
        std::find_if(paragraphStyles.cbegin(), paragraphStyles.cend(),
                     [&styleId](const BookParagraphStyle& style) { return style.id == styleId; });
    return it == paragraphStyles.cend() ? nullptr : &*it;
}

bool BookProject::isBookFile(const QString& elementId) const {
    return !elementId.isEmpty() &&
           std::any_of(books.cbegin(), books.cend(), [&elementId](const ProjectBook& book) {
               return std::any_of(book.files.cbegin(), book.files.cend(),
                                  [&elementId](const ProjectElement& file) {
                                      return file.id == elementId;
                                  });
           });
}

QString BookProject::sectionLink(BookPlace place, qsizetype book) const {
    if (place == BookPlace::Workshop || book < 0 || book >= books.size()) {
        return {};
    }
    return books.at(book).id + QLatin1Char('/') + QLatin1String(bookPart(place)->key);
}

std::optional<BookPlace> BookProject::linkedSection(const QString& link, qsizetype book) const {
    for (const BookPart& part : BOOK_PARTS) {
        if (!link.isEmpty() && link == sectionLink(part.place, book)) {
            return part.place;
        }
    }
    return std::nullopt;
}

bool BookProject::hasLinkTarget(const QString& link) const {
    if (findElement(link) != nullptr) {
        return true;
    }
    for (qsizetype book = 0; book < books.size(); ++book) {
        if (linkedSection(link, book)) {
            return true;
        }
    }
    return false;
}

QList<ProjectElement>* BookProject::listOf(const QString& elementId, qsizetype* index) {
    qsizetype found = -1;
    QList<ProjectElement>* list = findList(*this, elementId, found);
    if (list != nullptr && index != nullptr) {
        *index = found;
    }
    return list;
}

const QList<ProjectElement>* BookProject::listOf(const QString& elementId,
                                                 qsizetype* index) const {
    qsizetype found = -1;
    const QList<ProjectElement>* list = findList(*this, elementId, found);
    if (list != nullptr && index != nullptr) {
        *index = found;
    }
    return list;
}

std::optional<ElementPlace> BookProject::placeOf(const QString& elementId) const {
    ElementPlace found;
    for (const ProjectBook& book : books) {
        for (const BookPart& part : BOOK_PARTS) {
            found.place = part.place;
            if (findPlaceIn(book.*part.elements, elementId, found)) {
                return found;
            }
        }
    }
    found.place = BookPlace::Workshop;
    if (findPlaceIn(workshop.elements, elementId, found)) {
        return found;
    }
    return std::nullopt;
}

std::optional<ProjectElement> BookProject::takeElement(const QString& elementId) {
    qsizetype index = -1;
    QList<ProjectElement>* list = findList(*this, elementId, index);
    if (list == nullptr) {
        return std::nullopt;
    }
    return list->takeAt(index);
}

bool BookProject::moveElement(const QString& elementId, qsizetype index) {
    qsizetype from = -1;
    QList<ProjectElement>* list = findList(*this, elementId, from);
    if (list == nullptr || index < 0 || index >= list->size()) {
        return false;
    }
    list->move(from, index);
    return true;
}

qsizetype BookProject::bookIndex(const QString& bookId) const {
    for (qsizetype book = 0; book < books.size() && !bookId.isEmpty(); ++book) {
        if (books.at(book).id == bookId) {
            return book;
        }
    }
    return -1;
}

qsizetype BookProject::bookIndexOf(const QString& elementId) const {
    for (qsizetype book = 0; book < books.size(); ++book) {
        for (const BookPart& part : BOOK_PARTS) {
            qsizetype index = -1;
            if (findInList(books.at(book).*part.elements, elementId, index) != nullptr) {
                return book;
            }
        }
    }
    return -1;
}

bool BookProject::hasFile(const QString& file) const {
    return !file.isEmpty() &&
           std::ranges::any_of(allElementsOf(*this), [&file](const ProjectElement* element) {
               return element->file == file;
           });
}

QString BookProject::newElementId() const {
    QString newId;
    do {
        newId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    } while (findElement(newId) != nullptr);
    return newId;
}

ProjectElement BookProject::newElement(const KindRef& kind, const QString& title) const {
    ProjectElement element;
    element.id = newElementId();
    element.kind = kind.kindReference();
    element.title = title;
    return element;
}

}  // namespace kalahari::core
