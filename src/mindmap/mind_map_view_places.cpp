// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_places.cpp
/// @brief The map of nodes: the places of its nodes - the map arranged by its layout, in the
/// generations of a family or its cards in a grid, and the places of the nodes that have none
/// yet (in the layout of the map, around the cards they are related to, below the others)

#include <kalahari/core/card_relations.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/mindmap/detail/mind_map_view_internal.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_content.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_layout.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QHash>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <utility>

namespace kalahari::mindmap {

using view::kindRank;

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

/// A new map, or one of format 1: its nodes put in their layout this much wider apart, and
/// its places of format 1 (free, loose) this much further, as the nodes are boxes now
constexpr double NEW_GAPS = 2.0;
constexpr double FORMAT1_SCALE_X = 1.9;
constexpr double FORMAT1_SCALE_Y = 1.6;

/// The most places tried for a node that has none, below the one before
constexpr int MOST_PLACES_TRIED = 200;

/// The place of node @p id: in @p places, else its own on @p map; none: not placed yet
std::optional<QPointF> placeOf(const MindMap& map, const QHash<QString, QPointF>& places,
                               const QString& id) {
    if (const auto found = places.constFind(id); found != places.cend()) {
        return *found;
    }
    const MindMapNode* node = map.node(id);
    return node != nullptr ? node->place : std::nullopt;
}

/// @p at moved down until a node of @p size there keeps its gap from each of @p taken
QPointF clearOf(const QList<QRectF>& taken, QPointF at, const QSizeF& size) {
    const double half = NodeMetrics::GAP_ALONG / 2;
    for (int tried = 0; tried < MOST_PLACES_TRIED; ++tried) {
        const QRectF wanted(at, size);
        const auto hit = std::ranges::find_if(taken, [&wanted, half](const QRectF& rect) {
            return rect.adjusted(-half, -half, half, half).intersects(wanted);
        });
        if (hit == taken.cend()) {
            break;
        }
        at.setY(hit->bottom() + NodeMetrics::GAP_ALONG);
    }
    return at;
}

/// Under all of @p taken, at their left; with none, a node of @p size in the middle of the map
QPointF belowAll(const QList<QRectF>& taken, const QSizeF& size) {
    if (taken.isEmpty()) {
        return {-size.width() / 2, -size.height() / 2};
    }
    double bottom = taken.constFirst().bottom();
    double left = taken.constFirst().left();
    for (const QRectF& rect : taken) {
        bottom = std::max(bottom, rect.bottom());
        left = std::min(left, rect.left());
    }
    return {left, bottom + (3 * NodeMetrics::GAP_ALONG)};
}

/// The nodes of @p map in the order they are placed: the tree of the main topic, then each
/// loose node with its tree
QStringList placingOrder(const MindMap& map) {
    QStringList order{map.root()};
    order += map.descendantsOf(map.root());
    for (const QString& loose : map.looseNodes()) {
        order.append(loose);
        order += map.descendantsOf(loose);
    }
    return order;
}

/// The other end of @p relation from node @p id; empty when @p id is at neither end
QString otherEnd(const RelationLink& relation, const QString& id) {
    if (relation.from == id) {
        return relation.to;
    }
    if (relation.to == id) {
        return relation.from;
    }
    return {};
}

/// A node of a relation of node @p id that has a place (placeOf()); empty: none
QString relatedPlaced(const MindMap& map, const QHash<QString, QPointF>& places,
                      const QList<RelationLink>& relations, const QString& id) {
    for (const RelationLink& relation : relations) {
        const QString other = otherEnd(relation, id);
        if (!other.isEmpty() && placeOf(map, places, other)) {
            return other;
        }
    }
    return {};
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
        return kindRank(scene.box(a)->content.cardKind) < kindRank(scene.box(b)->content.cardKind);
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

void MindMapView::placeNewNodes() {
    const MindMap& map = m_document.map();
    if (!map.hasNodesWithoutPlace() || !m_scene) {
        return;
    }
    QHash<QString, QPointF> places = startingPlaces();
    // The others (added by the list, pasted): right of their parents under their last nodes;
    // a loose node under all
    QList<QRectF> taken = placedRects(places);
    for (const QString& id : placingOrder(map)) {
        if (placeOf(map, places, id)) {
            continue;
        }
        const QSizeF size = m_scene->sizeOf(id);
        const QPointF at = clearOf(taken, wantedPlace(id, places, taken), size);
        places.insert(id, at);
        taken.append(QRectF(at, size));
    }
    if (places.isEmpty()) {
        return;
    }
    // Not a step of Undo: the nodes were there all along, only not placed yet
    m_document.changeView([&places](MindMap& changed) {
        for (auto it = places.cbegin(); it != places.cend(); ++it) {
            changed.setPlace(it.key(), it.value());
        }
    });
    rebuild();
}

QHash<QString, QPointF> MindMapView::startingPlaces() const {
    const MindMap& map = m_document.map();
    const MindMapNode* root = map.node(map.root());
    if (root == nullptr || root->place) {
        return {};
    }
    if (const std::optional<RelationMapOptions>& relations = map.relationMap()) {
        return relationMapPlaces(*relations);
    }
    return laidOutPlaces();
}

QHash<QString, QPointF> MindMapView::relationMapPlaces(const RelationMapOptions& options) const {
    // A new map of relations: its cards in generations, or in a grid, right of the main topic,
    // which it does not draw
    const MindMap& map = m_document.map();
    const QSizeF size = m_scene->sizeOf(map.root());
    const QRectF anchor(QPointF(-size.width(), -size.height()) / 2, size);
    QHash<QString, QPointF> places{{map.root(), anchor.topLeft()}};
    const QHash<QString, QPointF> cards =
        options.generations && hasFamilies()
            ? generationPlaces(anchor)
            : gridPlaces(QPointF(anchor.right() + NodeMetrics::GAP_ACROSS, anchor.top()));
    for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
        const MindMapNode* node = map.node(it.key());
        if (node != nullptr && !node->place) {
            places.insert(it.key(), it.value());
        }
    }
    return places;
}

QHash<QString, QPointF> MindMapView::laidOutPlaces() const {
    // A new map, or one of format 1: every node where the layout of the map puts it, the main
    // topic in the middle; the places of format 1 further apart, as the nodes are boxes now
    const MindMap& map = m_document.map();
    MindMapLayoutOptions options;
    options.everyNode = true;
    options.gaps = NEW_GAPS;
    options.placeScale = QPointF(FORMAT1_SCALE_X, FORMAT1_SCALE_Y);
    const QHash<QString, MindMapPlace> laid = layOutMindMap(
        map, map.layout(),
        [this](const MindMapNode& node, int /*depth*/) { return m_scene->sizeOf(node.id); },
        options);
    QHash<QString, QPointF> places;
    for (auto it = laid.cbegin(); it != laid.cend(); ++it) {
        const MindMapNode* node = map.node(it.key());
        if (node != nullptr && !node->place) {
            const QSizeF size = m_scene->sizeOf(it.key());
            places.insert(it.key(), it->centre - (QPointF(size.width(), size.height()) / 2));
        }
    }
    return places;
}

QList<QRectF> MindMapView::placedRects(const QHash<QString, QPointF>& places) const {
    const MindMap& map = m_document.map();
    QList<QRectF> taken;
    for (const NodeBox& box : m_scene->nodes()) {
        const MindMapNode* node = map.node(box.id);
        if (node != nullptr && node->place) {
            taken.append(box.rect);
        }
    }
    for (auto it = places.cbegin(); it != places.cend(); ++it) {
        taken.append(QRectF(it.value(), m_scene->sizeOf(it.key())));
    }
    return taken;
}

QPointF MindMapView::wantedPlace(const QString& id, const QHash<QString, QPointF>& places,
                                 const QList<QRectF>& taken) const {
    const MindMap& map = m_document.map();
    const QString parent = map.parentOf(id);
    if (const std::optional<QPointF> parentPlace =
            parent.isEmpty() ? std::nullopt : placeOf(map, places, parent)) {
        return *parentPlace +
               QPointF(m_scene->sizeOf(parent).width() + NodeMetrics::GAP_ACROSS, 0.0);
    }
    // A card that came to a map of relations: under a card it has a relation with
    const QString related = relatedPlaced(map, places, m_scene->relations(), id);
    if (const std::optional<QPointF> relatedPlace =
            related.isEmpty() ? std::nullopt : placeOf(map, places, related)) {
        return *relatedPlace +
               QPointF(0.0, m_scene->sizeOf(related).height() + (2 * NodeMetrics::GAP_ALONG));
    }
    return belowAll(taken, m_scene->sizeOf(id));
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
        return kindRank(m_scene->box(a)->content.cardKind) <
               kindRank(m_scene->box(b)->content.cardKind);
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
