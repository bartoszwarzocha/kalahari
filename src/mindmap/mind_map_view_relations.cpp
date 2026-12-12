// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_relations.cpp
/// @brief The map of nodes: nodes joined and the relations of their cards; the map arranged -
/// by its layout, in the generations of a family, its cards in a grid

#include <kalahari/core/card_relations.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/dialogs/relation_dialog.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_layout.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_picker.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QHash>
#include <QList>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::mindmap {

namespace {

/// Arrange: the gaps of the layouts, times this, as the nodes are boxes
constexpr double ARRANGE_GAPS = 2.0;
/// The generations of a family: the columns this far apart
constexpr double GENERATION_GAP = 110.0;
/// The rounds that settle the generations of a family, at most
constexpr int MOST_ROUNDS = 64;
constexpr qsizetype MOST_IN_COLUMN = 5;  ///< The places and items in a column of generations
/// The order of a card without parents on the map: after all the others
constexpr double WITHOUT_PARENTS = 1e9;

/// The order of the kinds of cards whose relation a link saves: a character before an item,
/// an item before a place
int rankOf(const QString& kind) {
    if (kind.endsWith(QLatin1String(":character"))) {
        return 0;
    }
    if (kind.endsWith(QLatin1String(":item"))) {
        return 1;
    }
    if (kind.endsWith(QLatin1String(":location"))) {
        return 2;
    }
    return 3;
}

/// The relation of @p after that @p before did not have
std::optional<core::ShownRelation> newOf(const QList<core::ShownRelation>& before,
                                         const QList<core::ShownRelation>& after) {
    for (const core::ShownRelation& relation : after) {
        if (!before.contains(relation)) {
            return relation;
        }
    }
    return std::nullopt;
}

/// The heading of the relations of the sockets of @p kind, in the list of their choices
QString relationsTitle(SocketKind kind) {
    switch (kind) {
    case SocketKind::Family:
        //: The heading of the relations of a family in the list over a mind map. In Polish:
        //: Rodzina
        return QCoreApplication::translate("kalahari::mindmap::MindMapView", "Family");
    case SocketKind::Places:
        //: In Polish: Miejsca
        return QCoreApplication::translate("kalahari::mindmap::MindMapView", "Places");
    case SocketKind::Items:
        //: In Polish: Przedmioty
        return QCoreApplication::translate("kalahari::mindmap::MindMapView", "Items");
    case SocketKind::Branch:
    case SocketKind::Relations:
        break;
    }
    //: In Polish: Relacje
    return QCoreApplication::translate("kalahari::mindmap::MindMapView", "Relations");
}

/// The characters on a map of relations and their relations that make generations
struct Family {
    QStringList characters;                      ///< Their nodes
    QList<std::pair<QString, QString>> parents;  ///< Parent, child
    QList<std::pair<QString, QString>> same;     ///< Two in the same generation
};

/// Add relation @p relation of node @p id with node @p other to @p family, when it is one of
/// those that make generations
void addRelation(Family& family, const QString& id, const QString& other,
                 const QString& relation) {
    if (relation == QLatin1String("parent")) {
        family.parents.append({other, id});
    } else if (relation == QLatin1String("child")) {
        family.parents.append({id, other});
    } else if (relation == QLatin1String("spouse") || relation == QLatin1String("partner") ||
               relation == QLatin1String("sibling")) {
        family.same.append({id, other});
    }
}

/// The characters of the cards of @p scene and their relations in @p book
Family familyOn(const MindMapScene& scene, const core::ProjectManager& book) {
    Family family;
    QHash<QString, QString> nodeOfCard;
    for (const NodeBox& box : scene.nodes()) {
        if (box.content.cardKind.endsWith(QLatin1String(":character")) &&
            !box.content.elementId.isEmpty()) {
            family.characters.append(box.id);
            nodeOfCard.insert(box.content.elementId, box.id);
        }
    }
    const core::CardRelations relations = book.cardRelations();
    for (const QString& id : std::as_const(family.characters)) {
        const QString card = scene.box(id)->content.elementId;
        for (const core::ShownRelation& relation : relations.of(card)) {
            if (const QString other = nodeOfCard.value(relation.otherId); !other.isEmpty()) {
                addRelation(family, id, other, relation.relation);
            }
        }
    }
    return family;
}

/// One round of the generations of @p family: each child after its parents, two of the same
/// generation in the later one of theirs; whether a generation changed
bool settleGenerations(const Family& family, QHash<QString, int>& generation) {
    bool changed = false;
    for (const auto& [parent, child] : family.parents) {
        if (generation.value(child) < generation.value(parent) + 1) {
            generation[child] = generation.value(parent) + 1;
            changed = true;
        }
    }
    for (const auto& [a, b] : family.same) {
        const int both = std::max(generation.value(a), generation.value(b));
        if (generation.value(a) != both || generation.value(b) != both) {
            generation[a] = both;
            generation[b] = both;
            changed = true;
        }
    }
    return changed;
}

/// The generation of each character of @p family, from 0
QHash<QString, int> generationsOf(const Family& family) {
    QHash<QString, int> generation;
    for (const QString& id : family.characters) {
        generation.insert(id, 0);
    }
    int round = 0;
    while (round < MOST_ROUNDS && settleGenerations(family, generation)) {
        ++round;
    }
    return generation;
}

/// The columns of a map of relations in generations: the generations of the characters of
/// @p family, then the other cards of @p scene by kind, a few in a column, then the writer's
/// own nodes; not the main topic @p root
std::map<int, QStringList> generationColumns(const MindMapScene& scene, const QString& root,
                                             const Family& family,
                                             const QHash<QString, int>& generation) {
    std::map<int, QStringList> columns;
    int last = 0;
    for (const QString& id : family.characters) {
        columns[generation.value(id)].append(id);
        last = std::max(last, generation.value(id));
    }
    // The items and the places of the characters together, by kind, in columns of a few
    QStringList others;
    QStringList own;
    for (const NodeBox& box : scene.nodes()) {
        if (box.id == root || family.characters.contains(box.id)) {
            continue;
        }
        if (box.content.cardKind.isEmpty()) {
            own.append(box.id);
        } else {
            others.append(box.id);
        }
    }
    std::ranges::stable_sort(others, [&scene](const QString& a, const QString& b) {
        return rankOf(scene.box(a)->content.cardKind) < rankOf(scene.box(b)->content.cardKind);
    });
    int next = last + 1;
    for (qsizetype first = 0; first < others.size(); first += MOST_IN_COLUMN) {
        columns[next++] = others.mid(first, MOST_IN_COLUMN);
    }
    if (!own.isEmpty()) {
        columns[next] = own;
    }
    return columns;
}

/// The mean place of the parents of node @p id in @p order; WITHOUT_PARENTS without parents
/// there
double meanParentOrder(const QHash<QString, double>& order,
                       const QList<std::pair<QString, QString>>& parents, const QString& id) {
    double sum = 0.0;
    int count = 0;
    for (const auto& [parent, child] : parents) {
        if (child == id && order.contains(parent)) {
            sum += order.value(parent);
            ++count;
        }
    }
    return count > 0 ? sum / count : WITHOUT_PARENTS;
}

/// Each of @p columns in the order of the parents of its nodes in the columns before it
void orderByParents(std::map<int, QStringList>& columns,
                    const QList<std::pair<QString, QString>>& parents) {
    QHash<QString, double> order;
    for (auto& [column, ids] : columns) {
        std::ranges::stable_sort(ids, [&order, &parents](const QString& a, const QString& b) {
            return meanParentOrder(order, parents, a) < meanParentOrder(order, parents, b);
        });
        for (qsizetype i = 0; i < ids.size(); ++i) {
            order.insert(ids.at(i), static_cast<double>(i));
        }
    }
}

/// The places of the nodes of @p columns right of @p anchor, each column in the middle of the
/// height of the tallest
QHash<QString, QPointF> columnPlaces(const MindMapScene& scene,
                                     const std::map<int, QStringList>& columns,
                                     const QRectF& anchor) {
    const double step = NodeMetrics::GAP_ALONG * ARRANGE_GAPS;
    double tallest = 0.0;
    QHash<int, double> heights;
    for (const auto& [column, ids] : columns) {
        double height = 0.0;
        for (const QString& id : ids) {
            height += scene.sizeOf(id).height() + step;
        }
        heights.insert(column, height);
        tallest = std::max(tallest, height);
    }
    const double left = anchor.right() + GENERATION_GAP;
    const double top = anchor.center().y() - (tallest / 2);
    QHash<QString, QPointF> places;
    for (const auto& [column, ids] : columns) {
        double y = top + ((tallest - heights.value(column)) / 2);
        const double x = left + (column * (NodeMetrics::WIDTH + GENERATION_GAP));
        for (const QString& id : ids) {
            places.insert(id, QPointF(x, y));
            y += scene.sizeOf(id).height() + step;
        }
    }
    return places;
}

}  // namespace

// =============================================================================
// Joining nodes, the relations of the cards
// =============================================================================

void MindMapView::joinSockets(const SocketBox& from, const SocketBox& to,
                              const QPoint& globalPoint) {
    const std::optional<SocketKind> kind = MindMapScene::joinable(from, to);
    if (!kind) {
        return;
    }
    if (*kind == SocketKind::Branch) {
        joinBranch(from, to);
        return;
    }
    pickRelation(from, to, *kind, globalPoint);
}

void MindMapView::joinBranch(const SocketBox& from, const SocketBox& to) {
    const MindMap& map = m_document.map();
    const SocketBox& output = from.right ? from : to;
    const SocketBox& input = from.right ? to : from;
    const QString parent = map.parentOf(input.node);
    bool joined = false;
    if (!from.right && !parent.isEmpty() && parent != output.node &&
        !map.descendantsOf(input.node).contains(output.node)) {
        // The input of a branch dragged to another output: the branch goes there
        joined = m_document.moveNode(input.node, output.node, -1);
    } else {
        joined = m_document.joinNodes(output.node, input.node);
    }
    if (joined) {
        //: In the bar under a mind map. In Polish: Połączono „%1” z „%2”.
        emit told(tr("Connected “%1” with “%2”.").arg(titleOf(output.node), titleOf(input.node)),
                  true);
    }
}

void MindMapView::pickRelation(const SocketBox& from, const SocketBox& to, SocketKind kind,
                               const QPoint& globalPoint) {
    // Two cards: the relation is saved on both; the card of a character has it, before an
    // item, before a place
    const MindMap& map = m_document.map();
    const MindMapNode* a = map.node(from.node);
    const MindMapNode* b = map.node(to.node);
    if (a == nullptr || b == nullptr || m_book == nullptr) {
        return;
    }
    QString cardId = a->link;
    QString otherId = b->link;
    if (rankOf(to.cardKind) < rankOf(from.cardKind)) {
        std::swap(cardId, otherId);
    }
    const QList<core::RelationInfo> choices = m_content.relationChoices(cardId, otherId, kind);
    QList<PickItem> items;
    const QString language = gui::programLanguage();
    for (const core::RelationInfo& choice : choices) {
        items.append(PickItem{.text = choice.choiceText(language),
                              .group = relationsTitle(kind),
                              .color = QColor()});
    }
    //: The last item of the relations over a mind map, which opens the window Relation. In
    //: Polish: Inna relacja…
    items.append(PickItem{.text=tr("Other relation…"), .group=QString(), .color=QColor()});
    //: The small window over a mind map that picks the relation of two cards. In Polish:
    //: Relacja
    auto* picker = new MindMapPicker(tr("Relation"), items, this);
    connect(picker, &MindMapPicker::picked, this, [this, choices, cardId, otherId](int index) {
        if (index < choices.size()) {
            addRelation(cardId, otherId, choices.at(index).id);
        } else {
            addOtherRelation(cardId, otherId);
        }
    });
    picker->popUp(globalPoint.isNull() ? mapToGlobal(rect().center()) : globalPoint);
}

void MindMapView::addRelation(const QString& cardId, const QString& otherId,
                              const QString& relationId) {
    core::ProjectManager* book = m_book;
    if (book == nullptr) {
        return;
    }
    auto added = std::make_shared<std::optional<core::ShownRelation>>();
    //: What Undo undoes in a mind map. In Polish: dodanie relacji
    const bool saved = m_document.changeWithBook(
        tr("adding a relation"), nullptr,
        [book, cardId, otherId, relationId, added]() {
            const QList<core::ShownRelation> before = book->cardRelations().of(cardId);
            if (!book->addRelation(cardId, otherId, relationId, QString())) {
                return false;
            }
            *added = newOf(before, book->cardRelations().of(cardId));
            return true;
        },
        [book, added]() { return !*added || book->removeRelation(**added); });
    if (!saved) {
        //: In the bar under a mind map. In Polish: Nie udało się zapisać relacji.
        emit told(tr("The relation could not be saved."), false);
        return;
    }
    const core::ProjectElement* card = book->findElement(cardId);
    const core::ProjectElement* other = book->findElement(otherId);
    //: In the bar under a mind map. In Polish: Relacja zapisana na kartach: %1 i %2.
    emit told(tr("The relation is saved on the cards: %1 and %2.")
                  .arg(card != nullptr ? card->title : QString(),
                       other != nullptr ? other->title : QString()),
              true);
}

void MindMapView::addOtherRelation(const QString& cardId, const QString& otherId) {
    core::ProjectManager* book = m_book;
    if (book == nullptr) {
        return;
    }
    gui::dialogs::RelationDialog dialog(*book, cardId, std::nullopt, this);
    dialog.setCurrentCard(otherId);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const gui::dialogs::RelationChoice choice = dialog.choice();
    auto added = std::make_shared<std::optional<core::ShownRelation>>();
    auto first = std::make_shared<bool>(true);
    const QPointer<QWidget> parent(this);
    const bool saved = m_document.changeWithBook(
        tr("adding a relation"), nullptr,
        [book, cardId, choice, added, first, parent]() {
            if (!*first) {
                // Redo: the relation saved the first time
                return *added && book->addRelation((*added)->ownerId, (*added)->linkTo,
                                                   (*added)->linkRole, (*added)->note);
            }
            *first = false;
            const QList<core::ShownRelation> before = book->cardRelations().of(cardId);
            if (gui::dialogs::saveRelation(*book, cardId, choice, std::nullopt, parent.data())
                    .isEmpty()) {
                return false;
            }
            *added = newOf(before, book->cardRelations().of(cardId));
            return true;
        },
        [book, added]() { return !*added || book->removeRelation(**added); });
    if (saved) {
        //: In the bar under a mind map. In Polish: Relacja zapisana na obu kartach.
        emit told(tr("The relation is saved on both cards."), true);
    }
}

void MindMapView::changeRelation(const core::ShownRelation& relation) {
    core::ProjectManager* book = m_book;
    if (book == nullptr) {
        return;
    }
    // The card whose node the link leaves shows it so
    const QString cardId = relation.ownerId == relation.linkTo ? relation.otherId
                                                               : relation.ownerId;
    const QString shownBy = book->cardRelations().of(cardId).contains(relation) ? cardId
                                                                                : relation.otherId;
    gui::dialogs::RelationDialog dialog(*book, shownBy, relation, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const gui::dialogs::RelationChoice choice = dialog.choice();
    auto added = std::make_shared<std::optional<core::ShownRelation>>();
    auto first = std::make_shared<bool>(true);
    const QPointer<QWidget> parent(this);
    //: What Undo undoes in a mind map. In Polish: zmiana relacji
    const bool saved = m_document.changeWithBook(
        tr("changing a relation"), nullptr,
        [book, shownBy, choice, relation, added, first, parent]() {
            if (!*first) {
                return *added && book->removeRelation(relation) &&
                       book->addRelation((*added)->ownerId, (*added)->linkTo, (*added)->linkRole,
                                         (*added)->note);
            }
            *first = false;
            const QList<core::ShownRelation> before = book->cardRelations().of(shownBy);
            if (gui::dialogs::saveRelation(*book, shownBy, choice, relation, parent.data())
                    .isEmpty()) {
                return false;
            }
            *added = newOf(before, book->cardRelations().of(shownBy));
            return true;
        },
        [book, relation, added]() {
            if (!*added) {
                return true;
            }
            return book->removeRelation(**added) &&
                   book->addRelation(relation.ownerId, relation.linkTo, relation.linkRole,
                                     relation.note);
        });
    if (saved) {
        //: In the bar under a mind map. In Polish: Zmieniono relację na obu kartach.
        emit told(tr("The relation is changed on both cards."), true);
    }
}

void MindMapView::removeRelation(const core::ShownRelation& relation) {
    core::ProjectManager* book = m_book;
    if (book == nullptr) {
        return;
    }
    //: What Undo undoes in a mind map. In Polish: usunięcie relacji
    const bool removed = m_document.changeWithBook(
        tr("deleting a relation"), nullptr,
        [book, relation]() { return book->removeRelation(relation); },
        [book, relation]() {
            return book->addRelation(relation.ownerId, relation.linkTo, relation.linkRole,
                                     relation.note);
        });
    if (removed) {
        selectLink(std::nullopt);
        //: In the bar under a mind map. In Polish: Usunięto relację z obu kart.
        emit told(tr("The relation is deleted from both cards."), true);
    }
}

void MindMapView::connectTo() {
    finishEditing(true);
    const QString from = m_document.selected();
    if (from.isEmpty() || !m_scene) {
        return;
    }
    QStringList targets;
    QList<PickItem> items;
    for (const NodeBox& box : m_scene->nodes()) {
        if (box.id != from) {
            targets.append(box.id);
            items.append(
                PickItem{.text=box.content.title, .group=QString(), .color=m_look.kindColor(box.content.color)});
        }
    }
    //: The small window over a mind map that connects the node selected with another. In
    //: Polish: Połącz z
    auto* picker = new MindMapPicker(tr("Connect To"), items, this);
    connect(picker, &MindMapPicker::picked, this, [this, from, targets](int index) {
        if (index < 0 || index >= targets.size()) {
            return;
        }
        const QString& to = targets.at(index);
        if (m_document.joinNodes(from, to)) {
            emit told(tr("Connected “%1” with “%2”.").arg(titleOf(from), titleOf(to)), true);
        }
    });
    const NodeBox* box = m_scene->box(from);
    picker->popUp(box != nullptr ? mapToGlobal(toView(box->rect.bottomLeft()).toPoint())
                                 : mapToGlobal(rect().center()));
}

// =============================================================================
// Arranging
// =============================================================================

void MindMapView::arrange(MindMapLayout layout) {
    finishEditing(true);
    finishAnimations();
    const MindMap& map = m_document.map();
    const NodeBox* root = m_scene ? m_scene->box(map.root()) : nullptr;
    if (root == nullptr) {
        return;
    }
    MindMapLayout used = layout;
    if (used == MindMapLayout::Free) {
        used = map.layout() == MindMapLayout::Free ? MindMapLayout::Right : map.layout();
    }
    MindMapLayoutOptions options;
    options.everyNode = true;
    options.gaps = ARRANGE_GAPS;
    options.stackLoose = true;
    const QHash<QString, MindMapPlace> laid = layOutMindMap(
        map, used,
        [this](const MindMapNode& node, int /*depth*/) { return m_scene->sizeOf(node.id); },
        options);
    if (!laid.contains(map.root())) {
        return;
    }
    // The main topic stays where it is
    const QSizeF rootSize = root->rect.size();
    const QPointF shift = root->rect.topLeft() -
                          (laid.value(map.root()).centre -
                           QPointF(rootSize.width(), rootSize.height()) / 2.0);
    QHash<QString, QPointF> places;
    for (auto it = laid.cbegin(); it != laid.cend(); ++it) {
        const QSizeF size = m_scene->sizeOf(it.key());
        places.insert(it.key(), it->centre - (QPointF(size.width(), size.height()) / 2) + shift);
    }
    //: What Undo undoes in a mind map. In Polish: uporządkowanie mapy
    animateTo(places, tr("arranging the map"), used);
}

bool MindMapView::hasFamilies() const {
    if (!m_scene) {
        return false;
    }
    return std::count_if(m_scene->nodes().cbegin(), m_scene->nodes().cend(), [](const NodeBox& box) {
               return box.content.cardKind.endsWith(QLatin1String(":character"));
           }) >= 2;
}

void MindMapView::arrangeGenerations() {
    finishEditing(true);
    finishAnimations();
    if (!m_scene || m_book == nullptr) {
        return;
    }
    const MindMap& map = m_document.map();
    QRectF anchor;
    if (const NodeBox* root = m_scene->box(map.root()); root != nullptr) {
        anchor = root->rect;
    } else {
        // The main topic is not drawn: the cards from where they begin now
        QRectF cards;
        for (const NodeBox& box : m_scene->nodes()) {
            cards = cards.united(box.rect);
        }
        anchor = QRectF(QPointF(cards.left() - GENERATION_GAP, cards.center().y()), QSizeF());
    }
    QHash<QString, QPointF> places = generationPlaces(anchor);
    if (m_scene->box(map.root()) != nullptr) {
        places.insert(map.root(), anchor.topLeft());
    }
    animateTo(places, tr("arranging the map"), std::nullopt);
}

QHash<QString, QPointF> MindMapView::generationPlaces(const QRectF& anchor) const {
    if (!m_scene || m_book == nullptr) {
        return {};
    }
    // The characters: a parent one generation before its child; spouses, partners and
    // siblings in the same generation
    const Family family = familyOn(*m_scene, *m_book);
    std::map<int, QStringList> columns =
        generationColumns(*m_scene, m_document.map().root(), family, generationsOf(family));
    // A child below the parents seen before it: each column in the order of their parents
    orderByParents(columns, family.parents);
    return columnPlaces(*m_scene, columns, anchor);
}

QHash<QString, QPointF> MindMapView::gridPlaces(const QPointF& topLeft) const {
    // The cards by kind (characters, items, places), each kind in the order of the Workshop,
    // in rows of about as many as there are rows
    QHash<QString, QPointF> places;
    if (!m_scene) {
        return places;
    }
    QStringList ids;
    for (const NodeBox& box : m_scene->nodes()) {
        if (box.id != m_document.map().root()) {
            ids.append(box.id);
        }
    }
    std::ranges::stable_sort(ids, [this](const QString& a, const QString& b) {
        return rankOf(m_scene->box(a)->content.cardKind) <
               rankOf(m_scene->box(b)->content.cardKind);
    });
    const auto across = static_cast<qsizetype>(
        std::max(1.0, std::ceil(std::sqrt(static_cast<double>(ids.size())))));
    double y = topLeft.y();
    for (qsizetype first = 0; first < ids.size(); first += across) {
        double tallest = 0.0;
        for (qsizetype i = first; i < std::min(first + across, ids.size()); ++i) {
            const QString& id = ids.at(i);
            const double x = topLeft.x() +
                             (static_cast<double>(i - first) * (NodeMetrics::WIDTH + GENERATION_GAP));
            places.insert(id, QPointF(x, y));
            tallest = std::max(tallest, m_scene->sizeOf(id).height());
        }
        y += tallest + (NodeMetrics::GAP_ALONG * ARRANGE_GAPS * 2);
    }
    return places;
}

}  // namespace kalahari::mindmap
