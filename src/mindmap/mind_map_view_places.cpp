// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_places.cpp
/// @brief The map of nodes: the places of the nodes that have none yet - in the layout of the
/// map, around the cards they are related to, below the others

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

#include <algorithm>
#include <optional>

namespace kalahari::mindmap {

namespace {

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

}  // namespace kalahari::mindmap
