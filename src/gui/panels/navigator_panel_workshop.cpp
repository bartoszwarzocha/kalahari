// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_workshop.cpp
/// @brief NavigatorPanel: the Workshop – its groups of kinds, cards and materials, and the
///        pages its nodes show on tabs

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_relations.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"

#include <QCollator>
#include <QFont>
#include <QLocale>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

using navigator::COUNT_ROLE;
using navigator::CARD_ROLE;
using navigator::ICON_ROLE;
using navigator::ID_ROLE;
using navigator::KIND_ROLE;
using navigator::TITLE_ROLE;
using navigator::TYPE_ROLE;
using navigator::typeOf;

namespace {

/// The id of a group of the Workshop starts with it: "workshop:kalahari.base:work_note"
constexpr QLatin1String WORKSHOP_ID_PREFIX("workshop:");
/// The type of the node of the book's dictionary at the top of the Workshop
constexpr QLatin1String BOOK_DICTIONARY_TYPE("book_dictionary");
/// The type of the node of the plan of the book, the first one of the Workshop
constexpr QLatin1String BOOK_PLAN_TYPE("book_plan");
/// The type of the node of the card For Publishers at the top of the Workshop
constexpr QLatin1String PUBLISHING_TYPE("publishing_card");

/// The id of the node of the Workshop @p name: "workshop:materials"
QString workshopId(const QString& name) {
    return WORKSHOP_ID_PREFIX + name;
}

/// The id of the node of Libraries (@p library) or Materials: "workshop:materials"
QString shelfId(bool library) {
    return workshopId(library ? QStringLiteral("libraries") : QStringLiteral("materials"));
}

/// The node of Libraries (@p library) or Materials of the Workshop @p workshopItem; nullptr
/// while it has none
QTreeWidgetItem* shelfItemOf(const QTreeWidgetItem* workshopItem, bool library) {
    const QString id = shelfId(library);
    for (int i = 0; i < workshopItem->childCount(); ++i) {
        if (workshopItem->child(i)->data(0, ID_ROLE).toString() == id) {
            return workshopItem->child(i);
        }
    }
    return nullptr;
}

/// The order of the elements in a group of the Workshop: alphabetical by title, in the
/// language of the book, "Note 2" before "Note 10"
QCollator workshopOrder(const core::BookProject& project) {
    const core::ProjectBook* book = project.books.isEmpty() ? nullptr : &project.books.first();
    QCollator collator(QLocale(book != nullptr && !book->language.isEmpty() ? book->language
                                                                            : programLanguage()));
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

/// A group of the Workshop: a kind with its elements
struct KindGroup {
    core::KindRef kind;
    QString key;     ///< The kind with its package: "kalahari.base:work_note"
    QString name;    ///< "Working notes"
    QString iconId;
    QString card;    ///< The package of a kind the program does not have
    core::WorkshopGroup shelf = core::WorkshopGroup::None;
    QList<core::ProjectElement> elements;

    /// The group of @p kind of the Workshop of the book's type, without its elements yet
    static KindGroup of(const core::KindRef& kind) {
        return {.kind = kind,
                .key = kind.reference(),
                .name = kind.kind->plural.text(programLanguage()),
                .iconId = NavigatorPanel::iconIdOf(kind),
                .card = QString(),
                .shelf = kind.kind->workshopGroup,
                .elements = {}};
    }

    /// The group of the kind @p kind of @p element, which the book's type does not have in its
    /// Workshop: the kind of another type, or (@p kind empty) one the program does not have,
    /// with its words and its icon on the card of its package in @p book
    static KindGroup ofElement(const core::ProjectManager& book,
                               const core::BookTypeRegistry& registry,
                               const core::ProjectElement& element, const core::KindRef& kind) {
        const core::PackageCard* card = kind ? nullptr : book.packageCard(element.kind.packageId);
        return {.kind = kind,
                .key = kind ? kind.reference() : element.kind.toString(),
                .name = core::fillWords(QStringLiteral("{Kind:plural}"),
                                        {{QStringLiteral("kind"), wordsOf(registry, element, card)}}),
                .iconId = NavigatorPanel::iconIdOf(registry, element, card),
                .card = kind ? QString() : element.kind.packageId,
                .shelf = kind ? kind.kind->workshopGroup : core::WorkshopGroup::None,
                .elements = {}};
    }
};

/// The groups of the Workshop of @p project, of book @p book: one for each kind of the
/// Workshop, in the order of the book's type; then the kinds the program does not have, of the
/// elements that have them
QList<KindGroup> kindGroupsOf(const core::ProjectManager& book, const core::BookProject& project,
                              const core::BookTypeRegistry& registry) {
    QList<KindGroup> groups;
    for (const core::KindRef& kind : project.kindsIn(registry, core::BookPlace::Workshop)) {
        groups.append(KindGroup::of(kind));
    }
    for (const core::ProjectElement& element : project.workshop.elements) {
        const core::KindRef kind = core::BookProject::kindOf(registry, element);
        const QString key = kind ? kind.reference() : element.kind.toString();
        auto group = std::ranges::find_if(groups, [&kind, &key](const KindGroup& known) {
            return kind ? known.kind.kind == kind.kind : !known.kind && known.key == key;
        });
        if (group == groups.end()) {
            groups.append(KindGroup::ofElement(book, registry, element, kind));
            group = std::prev(groups.end());
        }
        group->elements.append(element);
    }
    return groups;
}

/// Whether @p group has no node in the Workshop: a kind the program does not make elements
/// of without elements, and the texts for publishers, which are on the card For Publishers
bool isWithoutNode(const KindGroup& group) {
    const core::KindRef publishingKind = core::ProjectManager::publishingKind();
    return (group.elements.isEmpty() && !core::ProjectManager::canAdd(group.kind)) ||
           (publishingKind && group.kind.kind == publishingKind.kind);
}

}  // namespace

QTreeWidgetItem* NavigatorPanel::addWorkshopNode(QTreeWidgetItem* parent, const QString& id,
                                                 const QString& type, const QString& iconId) {
    auto* item = new QTreeWidgetItem(parent);
    item->setData(0, ID_ROLE, id);
    item->setData(0, TYPE_ROLE, type);
    item->setData(0, ICON_ROLE, iconId);
    item->setIcon(0, itemIcon(item, iconId));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}

void NavigatorPanel::addWorkshopItem(QTreeWidgetItem* rootItem, const core::BookProject& project,
                                     const core::BookTypeRegistry& registry) {
    // The Workshop, which the writer can name ("Workshop")
    auto* workshop = new QTreeWidgetItem(rootItem);
    workshop->setText(0, workshopName(project));
    workshop->setData(0, ID_ROLE, QString());
    workshop->setData(0, TYPE_ROLE, QStringLiteral("workshop"));
    workshop->setIcon(0, core::ArtProvider::getInstance().getIcon(
                             getIconIdForType(QStringLiteral("workshop")),
                             core::IconContext::TreeView));
    workshop->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);

    // First the plan of the book, its dictionary and the card For Publishers, as in the Book
    // menu, which show their pages on tabs
    QTreeWidgetItem* plan = addWorkshopNode(workshop, workshopId(QStringLiteral("plan")),
                                            BOOK_PLAN_TYPE, QStringLiteral("view.plotBoard"));
    //: The first node of the Workshop in the Navigator: the board, the outline and the
    //: chronology of the book on their tab. In Polish: Plan książki
    plan->setText(0, tr("Book Plan"));
    //: In Polish: Tablica, konspekt i chronologia książki
    plan->setToolTip(0, tr("The board, the outline and the chronology of the book"));
    QTreeWidgetItem* dictionary =
        addWorkshopNode(workshop, workshopId(QStringLiteral("dictionary")), BOOK_DICTIONARY_TYPE,
                        QStringLiteral("book.dictionary"));
    //: The node at the top of the Workshop in the Navigator that shows the book's dictionary
    //: (its names, spelling rules and words) on a tab. In Polish: Słownik książki
    dictionary->setText(0, tr("Book Dictionary"));
    QTreeWidgetItem* publishing =
        addWorkshopNode(workshop, workshopId(QStringLiteral("publishing")), PUBLISHING_TYPE,
                        QStringLiteral("book.publishing"));
    //: The node at the top of the Workshop in the Navigator, after Book Dictionary, that shows
    //: the card of the texts for publishers and the set on a tab. In Polish: Dla wydawnictwa
    publishing->setText(0, tr("For Publishers"));

    addWorkshopItems(workshop, project, registry);
    workshop->setExpanded(true);
}

void NavigatorPanel::addWorkshopItems(QTreeWidgetItem* workshopItem,
                                      const core::BookProject& project,
                                      const core::BookTypeRegistry& registry) {
    QList<KindGroup> groups = kindGroupsOf(m_book, project, registry);
    // The elements in alphabetical order of their titles; the cards of some kinds in trees
    const QCollator collator = workshopOrder(project);
    m_cardTrees = cardTreesOf(project);

    // A kind the program makes elements of has its group also empty, so that one can be added
    // to it; the other kinds when they have elements. A kind of materials hidden in the
    // settings is not there, but its materials are in the number of Materials.
    const QStringList hidden = MaterialList::hiddenKinds();
    qsizetype hiddenCount = 0;
    for (KindGroup& group : groups) {
        if (isWithoutNode(group)) {
            continue;
        }
        QTreeWidgetItem* parent = shelfOf(workshopItem, group.shelf, project.workshop.grouped);
        if (group.shelf == core::WorkshopGroup::Resources && hidden.contains(group.key)) {
            hiddenCount += group.elements.size();
            continue;
        }
        std::ranges::sort(group.elements, [&collator](const core::ProjectElement& a,
                                                      const core::ProjectElement& b) {
            return collator.compare(a.title, b.title) < 0;
        });
        QTreeWidgetItem* item = addWorkshopNode(parent, workshopId(group.key),
                                                QStringLiteral("workshop_group"), group.iconId);
        item->setText(0, group.name);
        item->setData(0, KIND_ROLE, group.key);
        if (!group.card.isEmpty()) {
            // A kind the program does not have: its icon is on the book's card of its package
            item->setData(0, CARD_ROLE, group.card);
            item->setIcon(0, itemIcon(item, group.iconId));
        }
        // The kinds of the Materials show their lists on tabs; their materials are under them
        // only when the settings say so, collapsed at first
        const bool material = group.shelf == core::WorkshopGroup::Resources;
        addGroupElements(item, group.kind, group.elements, material, registry);
        item->setExpanded(!material);
        if (material) {
            setCount(item, group.elements.size());
        }
    }
    if (QTreeWidgetItem* materials = shelfItemOf(workshopItem, false)) {
        addSourcesItem(materials, hiddenCount);
    }
}

QTreeWidgetItem* NavigatorPanel::shelfOf(QTreeWidgetItem* workshopItem, core::WorkshopGroup shelf,
                                         bool grouped) {
    const bool library = shelf == core::WorkshopGroup::Libraries;
    if (shelf == core::WorkshopGroup::None || (library && !grouped)) {
        return workshopItem;
    }
    QTreeWidgetItem* item = shelfItemOf(workshopItem, library);
    return item != nullptr ? item : addShelfItem(workshopItem, library);
}

QTreeWidgetItem* NavigatorPanel::addShelfItem(QTreeWidgetItem* workshopItem, bool library) {
    QTreeWidgetItem* item = addWorkshopNode(
        workshopItem, shelfId(library), QStringLiteral("workshop_shelf"),
        library ? QStringLiteral("structure.libraries") : QStringLiteral("structure.materials"));
    if (library) {
        //: The group of the cards of the Workshop (characters, locations, items) when
        //: it is grouped. In Polish: Biblioteki
        item->setText(0, tr("Libraries"));
    } else {
        //: The node of the Workshop with the working notes and the materials (quotes,
        //: web pages, pictures...), in groups of their kinds. In Polish: Materiały
        item->setText(0, tr("Materials"));
    }
    item->setExpanded(true);
    return item;
}

void NavigatorPanel::addSourcesItem(QTreeWidgetItem* materials, qsizetype hiddenCount) {
    // Materials has the number of all of them, with those of the kinds hidden in the settings
    qsizetype all = hiddenCount;
    for (int i = 0; i < materials->childCount(); ++i) {
        all += materials->child(i)->data(0, COUNT_ROLE).toInt();
    }
    setCount(materials, all);

    // First Sources: the materials with a bibliographic description, of every kind; a view of
    // them, in italics, not a kind
    const QString sourcesList = QString::fromLatin1(MaterialList::SOURCES);
    QTreeWidgetItem* sources = addWorkshopNode(nullptr, workshopId(sourcesList),
                                               QStringLiteral("workshop_view"),
                                               MaterialList::iconIdOf(sourcesList));
    materials->insertChild(0, sources);
    sources->setText(0, MaterialList::nameOf(sourcesList));
    sources->setData(0, KIND_ROLE, sourcesList);
    QFont italic = m_treeWidget->font();
    italic.setItalic(true);
    sources->setFont(0, italic);
    //: The tooltip of Sources in the Navigator. In Polish: Materiały z opisem
    //: bibliograficznym, każdego typu
    sources->setToolTip(0, tr("The materials with a bibliographic description, of every kind"));
    setCount(sources, MaterialList::countOf(m_book, sourcesList));
}

void NavigatorPanel::addGroupElements(QTreeWidgetItem* item, const core::KindRef& kind,
                                      const QList<core::ProjectElement>& elements,
                                      bool material, const core::BookTypeRegistry& registry) {
    if (kind && kind.kind->isCard()) {
        addCardItems(item, elements, registry);
    } else if (!material || materialsExpandable()) {
        addElementItems(item, elements, registry, true);
    }
}

void NavigatorPanel::addCardItems(QTreeWidgetItem* parent,
                                  const QList<core::ProjectElement>& cards,
                                  const core::BookTypeRegistry& registry) {
    // The cards under each card, in the order of @p cards; under none: the top ones
    QHash<QString, QList<const core::ProjectElement*>> under;
    for (const core::ProjectElement& card : cards) {
        under[m_cardTrees.value(card.id)].append(&card);
    }
    QList<std::pair<QTreeWidgetItem*, QString>> waiting{{parent, QString()}};
    QList<QTreeWidgetItem*> added;
    while (!waiting.isEmpty()) {
        const auto [at, aboveId] = waiting.takeFirst();
        for (const core::ProjectElement* card : under.value(aboveId)) {
            QTreeWidgetItem* item = addElementItem(at, *card, registry, true);
            waiting.append({item, card->id});
            added << item;
        }
    }
    // The cards with cards under them open
    for (QTreeWidgetItem* item : added) {
        item->setExpanded(item->childCount() > 0);
    }
}

QHash<QString, QString> NavigatorPanel::cardTreesOf(const core::BookProject& project) const {
    QHash<QString, QString> trees;
    if (!cardsInTrees()) {
        return trees;
    }
    // The cards of the Workshop by their kinds that have trees
    QHash<const core::ElementKind*, QList<const core::ProjectElement*>> kinds;
    const core::BookTypeRegistry& registry = core::ProjectManager::installedBookTypes();
    for (const core::ProjectElement& element : project.workshop.elements) {
        const core::KindRef kind = core::BookProject::kindOf(registry, element);
        if (kind && kind.kind->isCard() &&
            core::CardRelations::treeField(*kind.kind) != nullptr) {
            kinds[kind.kind].append(&element);
        }
    }
    const core::CardRelations relations(m_book);
    for (auto it = kinds.cbegin(); it != kinds.cend(); ++it) {
        trees.insert(relations.treeOf(it.value(), *core::CardRelations::treeField(*it.key())));
    }
    return trees;
}

void NavigatorPanel::showMovedCards(const QHash<QString, QString>& before) {
    for (auto it = m_cardTrees.cbegin(); it != m_cardTrees.cend(); ++it) {
        if (before.value(it.key()) == it.value()) {
            continue;
        }
        const QTreeWidgetItem* item = findItemByElementId(it.key());
        for (QTreeWidgetItem* above = item != nullptr ? item->parent() : nullptr; above != nullptr;
             above = above->parent()) {
            above->setExpanded(true);
        }
    }
}

bool NavigatorPanel::cardTreesChanged() const {
    const core::BookProject* project = m_book.project();
    return project != nullptr && cardTreesOf(*project) != m_cardTrees;
}

bool NavigatorPanel::cardsInTrees() {
    return core::SettingsManager::getInstance().get<std::string>(CARDS_TREE_SETTING, "tree") !=
           "list";
}

void NavigatorPanel::refreshSourcesCount() {
    const QString list = QString::fromLatin1(MaterialList::SOURCES);
    const QString id = workshopId(list);
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        if ((*it)->data(0, ID_ROLE).toString() == id) {
            setCount(*it, MaterialList::countOf(m_book, list));
            m_treeWidget->viewport()->update();
            return;
        }
    }
}

void NavigatorPanel::setCount(QTreeWidgetItem* item, qsizetype count) {
    item->setData(0, COUNT_ROLE, static_cast<int>(count));
    //: A node of the Navigator with its number of elements, as a screen reader reads it: %1
    //: the name, %2 the number. In Polish: %1 (%2)
    item->setData(0, Qt::AccessibleTextRole,
                  tr("%1 (%2)").arg(item->text(0), QLocale().toString(count)));
}

void NavigatorPanel::placeInWorkshopGroup(QTreeWidgetItem* item) {
    const core::BookProject* project = m_book.project();
    QTreeWidgetItem* group = item->parent();
    if (project == nullptr || group == nullptr) {
        return;
    }
    const QCollator order = workshopOrder(*project);
    const QString title = item->data(0, TITLE_ROLE).toString();
    const auto titleAt = [group](int index) {
        return group->child(index)->data(0, TITLE_ROLE).toString();
    };
    const int at = group->indexOfChild(item);
    const bool afterPrevious = at == 0 || order.compare(titleAt(at - 1), title) <= 0;
    const bool beforeNext =
        at == group->childCount() - 1 || order.compare(title, titleAt(at + 1)) <= 0;
    if (afterPrevious && beforeNext) {
        return;
    }
    // Its place: after the others whose titles do not come after its own
    int place = 0;
    for (int i = 0; i < group->childCount(); ++i) {
        if (i != at && order.compare(titleAt(i), title) <= 0) {
            ++place;
        }
    }

    // The tree keeps its current item, the items open under the element and its scroll; the
    // move asks for no properties, so the Properties panel keeps what is typed in it
    const bool current = m_treeWidget->currentItem() == item;
    QStringList expanded;
    collectExpandedIds(item, expanded);
    const int scrolled = m_treeWidget->verticalScrollBar()->value();
    {
        const QSignalBlocker blocker(m_treeWidget);
        group->takeChild(at);
        group->insertChild(place, item);
        if (current) {
            m_treeWidget->setCurrentItem(item);
        }
    }
    expandItemsById(expanded);
    m_treeWidget->verticalScrollBar()->setValue(scrolled);
}

// =============================================================================
// The pages of the nodes of the Workshop
// =============================================================================

QString NavigatorPanel::quickMaterials() {
    const QString value = QString::fromStdString(
        core::SettingsManager::getInstance().get<std::string>(QUICK_MATERIALS_SETTING, "link"));
    return value == QLatin1String("add") || value == QLatin1String("window")
               ? value
               : QStringLiteral("link");
}

bool NavigatorPanel::materialsExpandable() {
    return core::SettingsManager::getInstance().get<std::string>(MATERIALS_TREE_SETTING,
                                                                 "types") == "expand";
}

std::optional<QString> NavigatorPanel::materialListOf(const QTreeWidgetItem* item) {
    if (item == nullptr) {
        return std::nullopt;
    }
    const QString materials = shelfId(false);
    if (item->data(0, ID_ROLE).toString() == materials) {
        return QString::fromLatin1(MaterialList::ALL);
    }
    const QString type = typeOf(item);
    if ((type == QLatin1String("workshop_group") || type == QLatin1String("workshop_view")) &&
        item->parent() != nullptr && item->parent()->data(0, ID_ROLE).toString() == materials) {
        return item->data(0, KIND_ROLE).toString();
    }
    return std::nullopt;
}

std::optional<QString> NavigatorPanel::cardListOf(const QTreeWidgetItem* item) {
    if (item == nullptr || typeOf(item) != QLatin1String("workshop_group")) {
        return std::nullopt;
    }
    const QString list = item->data(0, KIND_ROLE).toString();
    return CardList::isCardList(list) ? std::optional<QString>(list) : std::nullopt;
}

std::optional<QString> NavigatorPanel::listOf(const QTreeWidgetItem* item) {
    const std::optional<QString> list = materialListOf(item);
    return list ? list : cardListOf(item);
}

bool NavigatorPanel::requestPageOf(const QTreeWidgetItem* item, bool keys) {
    const QString type = item != nullptr ? typeOf(item) : QString();
    if (type == BOOK_DICTIONARY_TYPE) {
        emit requestOpenBookDictionary(keys);
    } else if (type == BOOK_PLAN_TYPE) {
        emit requestOpenBookPlan(keys);
    } else if (type == PUBLISHING_TYPE) {
        emit requestOpenPublishing(keys);
    } else if (const std::optional<QString> list = listOf(item)) {
        emit requestOpenMaterialList(*list, keys);
    } else {
        return false;
    }
    return true;
}

}  // namespace kalahari::gui
