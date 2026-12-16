// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_content.cpp
/// @brief What the nodes of a mind map show of the book, and what the book has to put on a map

#include <kalahari/mindmap/mind_map_content.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_look.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLatin1String>

#include <algorithm>
#include <functional>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>

namespace kalahari::mindmap {

namespace {

/// The kinds of the cards of the base package that the nodes have colors and sockets for
constexpr QLatin1String CHARACTER("character");
constexpr QLatin1String LOCATION("location");
constexpr QLatin1String ITEM("item");
constexpr QLatin1String FAMILY("family");
constexpr QLatin1String TIMELINE_EDITOR("timeline");

/// The id of the kind in "package:kind"
QString kindIdOf(const QString& kind) {
    const qsizetype colon = kind.lastIndexOf(QLatin1Char(':'));
    return colon >= 0 ? kind.mid(colon + 1) : kind;
}

/// The order of the rows of the relations: the family and the others first, then the places,
/// the items and the other kinds
int rowRankOf(const QString& kind, const QString& otherKind) {
    if (kind == otherKind) {
        return 0;
    }
    const QString id = kindIdOf(otherKind);
    if (id == CHARACTER) {
        return 1;
    }
    if (id == LOCATION) {
        return 2;
    }
    if (id == ITEM) {
        return 3;
    }
    return 4;
}

/// The color of the node of a card of kind @p id: the kinds of the base package have their own
NodeColor cardColorOf(const QString& id) {
    if (id == CHARACTER) {
        return NodeColor::Character;
    }
    if (id == LOCATION) {
        return NodeColor::Place;
    }
    if (id == ITEM) {
        return NodeColor::Item;
    }
    return NodeColor::Element;
}

/// Whether a relation is one of the family
bool isFamilyRelation(const core::RelationInfo& info) {
    return info.groupText(QStringLiteral("en")).compare(FAMILY, Qt::CaseInsensitive) == 0;
}

/// The groups of the rows of the relations @p between of a card of kind @p kind with the cards
/// of kind @p other: between cards of one kind the family and the others, else one row
QStringList relationGroupsOf(const QString& kind, const QString& other,
                             const QList<core::RelationInfo>& between) {
    if (other != kind) {
        return {QString()};
    }
    QStringList groups;
    if (std::ranges::any_of(between, isFamilyRelation)) {
        groups.append(FAMILY);
    }
    if (std::ranges::any_of(between, std::not_fn(isFamilyRelation))) {
        groups.append(QString());
    }
    return groups;
}

core::KindRef kindRefOf(const QString& kind) {
    const std::optional<core::KindReference> reference = core::KindReference::parse(kind);
    return reference ? core::ProjectManager::installedBookTypes().findKind(reference->packageId,
                                                                           reference->kindId)
                     : core::KindRef();
}

}  // namespace

int cardKindOrder(const QString& kind) {
    const QString id = kindIdOf(kind);
    if (id == CHARACTER) {
        return 0;
    }
    if (id == ITEM) {
        return 1;
    }
    if (id == LOCATION) {
        return 2;
    }
    return 3;
}

QString NodeRows::relationsRow(const QString& kind, const QString& otherKind, const QString& group) {
    return QString::fromLatin1(RELATIONS) + kind + QLatin1Char('|') + otherKind + QLatin1Char('|') +
           group;
}

MindMapContent::MindMapContent(const core::ProjectManager* book) : m_book(book) {}

void MindMapContent::forget() {
    m_timelines.clear();
    m_scenes.clear();
    m_images.clear();
    m_relationRows.clear();
    m_cardKinds.reset();
}

// =============================================================================
// Names
// =============================================================================

QString MindMapContent::ownKindName(const QString& kind) {
    if (kind == QLatin1String(MindMapNode::TOPIC_KIND)) {
        //: The kind of a node of a mind map. In Polish: Temat główny
        return tr("Main topic");
    }
    if (kind == QLatin1String(MindMapNode::QUESTION_KIND)) {
        //: The kind of a node of a mind map. In Polish: Pytanie
        return tr("Question");
    }
    if (kind == QLatin1String(MindMapNode::NOTE_KIND)) {
        //: The kind of a node of a mind map. In Polish: Notatka
        return tr("Note");
    }
    //: The kind of a node of a mind map. In Polish: Pomysł
    return tr("Idea");
}

QString MindMapContent::statusName(const QString& status) {
    if (status == QLatin1String("final")) {
        //: The status of a text on a node of a mind map. In Polish: Gotowy
        return tr("Final");
    }
    if (status == QLatin1String("revision")) {
        //: The status of a text on a node of a mind map. In Polish: Poprawki
        return tr("Revision");
    }
    //: The status of a text on a node of a mind map. In Polish: Szkic
    return tr("Draft");
}

QString MindMapContent::cardKindOf(const QString& elementId) const {
    if (m_book == nullptr || elementId.isEmpty()) {
        return {};
    }
    const core::ProjectElement* element = m_book->findElement(elementId);
    return element != nullptr && core::ProjectManager::isCard(*element) ? element->kind.toString()
                                                                        : QString();
}

QString MindMapContent::pluralOf(const QString& kind) const {
    const core::KindRef reference = m_book != nullptr ? kindRefOf(kind) : core::KindRef();
    if (!reference) {
        return kindIdOf(kind);
    }
    const QString plural = reference.kind->plural.text(gui::programLanguage());
    return plural.isEmpty() ? reference.kind->name.text(gui::programLanguage()) : plural;
}

NodeColor MindMapContent::colorOf(const core::ProjectElement& element) const {
    if (m_book == nullptr) {
        return NodeColor::Element;
    }
    if (core::ProjectManager::isCard(element)) {
        return cardColorOf(element.kind.kindId);
    }
    const core::KindRef kind = core::ProjectManager::kindOf(element);
    if (kind && kind.kind->form == core::ElementForm::Text) {
        return NodeColor::Text;
    }
    return NodeColor::Element;
}

QString MindMapContent::sceneTitle(const QString& textId, int scene, bool planned) const {
    const core::ProjectElement* text = m_book != nullptr ? m_book->findElement(textId) : nullptr;
    if (text == nullptr) {
        return {};
    }
    QString title;
    if (planned) {
        if (scene >= 0 && scene < text->plot.planned.size()) {
            title = text->plot.planned.at(scene).plot.title;
        }
        //: The title of a node of a mind map: a scene in the plan of a text, without a title
        //: of its own. %1: its number. In Polish: Scena w planie %1
        return title.isEmpty() ? tr("Planned scene %1").arg(scene + 1) : title;
    }
    const QList<core::KmlScene>& scenes = scenesOf(textId);
    if (scene == 0) {
        title = text->plot.opening.title;
    } else if (scene > 0 && scene < scenes.size()) {
        title = scenes.at(scene).plot.title;
    }
    //: The title of a node of a mind map: a scene of a text without a title of its own. %1:
    //: its number. In Polish: Scena %1
    return title.isEmpty() ? tr("Scene %1").arg(scene + 1) : title;
}

QString MindMapContent::titleOf(const MindMap& map, const MindMapNode& node,
                                const QString& mapTitle) const {
    if (!node.text.isEmpty()) {
        return node.text;
    }
    if (node.id == map.root()) {
        return mapTitle;
    }
    if (m_book == nullptr || node.link.isEmpty()) {
        return {};
    }
    const core::ProjectElement* element = m_book->findElement(node.link);
    if (element == nullptr) {
        //: The title of a node of a mind map whose element is not in the book any more. In
        //: Polish: (usunięty element)
        return tr("(deleted element)");
    }
    if (node.kind == QLatin1String(MindMapNode::SCENE_KIND)) {
        return sceneTitle(node.link, node.scene, node.planned);
    }
    if (node.kind == QLatin1String(MindMapNode::THREAD_KIND)) {
        for (const auto& [id, thread] : threadsOf(node.link)) {
            if (id == node.thread) {
                return thread.name;
            }
        }
        //: The title of a node of a mind map whose thread is not in the timeline any more.
        //: In Polish: (usunięty wątek)
        return tr("(deleted thread)");
    }
    return element->title;
}

// =============================================================================
// The book read
// =============================================================================

const QList<core::KmlScene>& MindMapContent::scenesOf(const QString& textId) const {
    auto it = m_scenes.find(textId);
    if (it == m_scenes.end()) {
        it = m_scenes.insert(textId, m_book != nullptr ? m_book->scenesOf(textId)
                                                       : QList<core::KmlScene>());
    }
    return *it;
}

QList<std::pair<QString, MindMapContent::ThreadInfo>> MindMapContent::threadsOf(
    const QString& timelineId) const {
    QList<std::pair<QString, ThreadInfo>> threads;
    const core::ProjectElement* timeline = m_book != nullptr ? m_book->findElement(timelineId)
                                                             : nullptr;
    if (timeline == nullptr) {
        return threads;
    }
    auto it = m_timelines.find(timelineId);
    if (it == m_timelines.end()) {
        QFile file(m_book->filePathOf(*timeline));
        QJsonObject json;
        if (file.open(QIODevice::ReadOnly)) {
            json = QJsonDocument::fromJson(file.readAll()).object();
        }
        it = m_timelines.insert(timelineId, json);
    }
    QHash<QString, int> events;
    for (const auto& value : it->value(QStringLiteral("events")).toArray()) {
        events[value.toObject().value(QStringLiteral("thread")).toString()] += 1;
    }
    for (const auto& value : it->value(QStringLiteral("threads")).toArray()) {
        const QJsonObject thread = value.toObject();
        const QString id = thread.value(QStringLiteral("id")).toString();
        if (!id.isEmpty()) {
            threads.append({id, ThreadInfo{.name=thread.value(QStringLiteral("name")).toString(),
                                           .events=events.value(id)}});
        }
    }
    return threads;
}

QStringList MindMapContent::cardKinds() const {
    if (m_cardKinds) {
        return *m_cardKinds;
    }
    QStringList kinds;
    if (m_book != nullptr) {
        for (const core::KindRef& kind : m_book->kindsFor(core::BookPlace::Workshop)) {
            if (kind.kind->isCard() && !kinds.contains(kind.reference())) {
                kinds.append(kind.reference());
            }
        }
        const core::CardRelations relations = m_book->cardRelations();
        for (const core::ProjectElement* card : relations.cards()) {
            const QString kind = card->kind.toString();
            if (!kinds.contains(kind)) {
                kinds.append(kind);
            }
        }
    }
    m_cardKinds = kinds;
    return kinds;
}

bool MindMapContent::shows(const RelationMapOptions& options, const QString& kind,
                           const QString& otherKind, const QString& group) {
    if (kind != otherKind) {
        return options.across;
    }
    return group == FAMILY ? options.family : options.others;
}

QString MindMapContent::groupOf(const QString& relationId, const QString& kind) const {
    if (m_book == nullptr) {
        return {};
    }
    const std::optional<core::RelationInfo> info = m_book->cardRelations().find(relationId, kind);
    return info && info->groupText(QStringLiteral("en")).compare(FAMILY, Qt::CaseInsensitive) == 0
               ? FAMILY
               : QString();
}

SocketKind MindMapContent::socketOf(const QString& kind, const QString& otherKind,
                                    const QString& group) {
    if (kind == otherKind) {
        return group == FAMILY ? SocketKind::Family : SocketKind::Relations;
    }
    const QString a = kindIdOf(kind);
    const QString b = kindIdOf(otherKind);
    if (a == LOCATION || b == LOCATION) {
        return SocketKind::Places;
    }
    if (a == ITEM || b == ITEM) {
        return SocketKind::Items;
    }
    return SocketKind::Relations;
}

QList<NodeRow> MindMapContent::relationRows(const QString& kind) const {
    if (const auto it = m_relationRows.constFind(kind); it != m_relationRows.cend()) {
        return *it;
    }
    QList<NodeRow> rows;
    if (m_book != nullptr) {
        const core::CardRelations relations = m_book->cardRelations();
        QStringList others = cardKinds();
        std::ranges::stable_sort(others, [&kind](const QString& a, const QString& b) {
            return rowRankOf(kind, a) < rowRankOf(kind, b);
        });
        for (const QString& other : std::as_const(others)) {
            const QList<core::RelationInfo> between = relations.between(kind, other);
            if (between.isEmpty()) {
                continue;
            }
            for (const QString& group : relationGroupsOf(kind, other, between)) {
                rows.append(relationRow(kind, other, group));
            }
        }
    }
    m_relationRows.insert(kind, rows);
    return rows;
}

NodeRow MindMapContent::relationRow(const QString& kind, const QString& other,
                                    const QString& group) const {
    NodeRow row;
    row.id = NodeRows::relationsRow(kind, other, group);
    row.otherKind = other;
    row.group = group;
    row.socket = socketOf(kind, other, group);
    if (other == kind) {
        row.left = true;
        row.right = true;
        if (group == FAMILY) {
            //: A row of a node of a card on a mind map: its family, with its socket. In Polish:
            //: Rodzina
            row.label = tr("Family");
        } else {
            //: A row of a node of a card on a mind map: its other relations with cards of its
            //: kind. In Polish: Relacje
            row.label = tr("Relations");
        }
        return row;
    }
    // A character has its places and its items on its right edge, an item its places
    const int order = cardKindOrder(kind);
    const int otherOrder = cardKindOrder(other);
    const bool right = order < otherOrder || (order == otherOrder && kind < other);
    row.right = right;
    row.left = !right;
    row.label = pluralOf(other);
    return row;
}

// =============================================================================
// The relations
// =============================================================================

QList<RelationLink> MindMapContent::relationLinks(const MindMap& map) const {
    QList<RelationLink> links;
    if (m_book == nullptr) {
        return links;
    }
    const QHash<QString, QString> nodes = cardNodesOf(map);  // Card -> its node
    if (nodes.size() < 2) {
        return links;
    }
    const core::CardRelations relations = m_book->cardRelations();
    const std::optional<RelationMapOptions>& options = map.relationMap();
    for (auto it = nodes.cbegin(); it != nodes.cend(); ++it) {
        const core::ProjectElement* card = m_book->findElement(it.key());
        const QString kind = card->kind.toString();
        for (const core::ShownRelation& relation : relations.of(it.key())) {
            if (relation.ownerId != it.key() || !nodes.contains(relation.otherId)) {
                continue;
            }
            const core::ProjectElement* other = m_book->findElement(relation.otherId);
            const QString group = groupOf(relation.linkRole, kind);
            if (options && !shows(*options, kind, other->kind.toString(), group)) {
                continue;
            }
            RelationLink link = linkOf(relations, relation, *card, *other, group);
            link.from = it.value();
            link.to = nodes.value(relation.otherId);
            links.append(link);
        }
    }
    // The same order each time: by the nodes
    std::ranges::sort(links, [](const RelationLink& a, const RelationLink& b) {
        return std::tie(a.from, a.to, a.relation.linkRole) <
               std::tie(b.from, b.to, b.relation.linkRole);
    });
    return links;
}

QHash<QString, QString> MindMapContent::cardNodesOf(const MindMap& map) const {
    QHash<QString, QString> nodes;
    for (const QString& id : map.nodeIds()) {
        const MindMapNode* node = map.node(id);
        if (node->kind == QLatin1String(MindMapNode::ELEMENT_KIND) && !node->link.isEmpty() &&
            !nodes.contains(node->link) && !cardKindOf(node->link).isEmpty()) {
            nodes.insert(node->link, id);
        }
    }
    return nodes;
}

RelationLink MindMapContent::linkOf(const core::CardRelations& relations,
                                    const core::ShownRelation& relation,
                                    const core::ProjectElement& card,
                                    const core::ProjectElement& other, const QString& group) {
    const QString kind = card.kind.toString();
    const QString otherKind = other.kind.toString();
    RelationLink link;
    link.fromRow = NodeRows::relationsRow(kind, otherKind, group);
    // The row at the other card names the kind of this one
    link.toRow = NodeRows::relationsRow(other.kind.toString(), card.kind.toString(), group);
    link.kind = socketOf(kind, otherKind, group);
    link.relation = relation;
    // What each card is to the other: "dziadek – wnuczka"
    const QString language = gui::programLanguage();
    const QString otherIs = relations.labelOf(relation.linkRole, kind, other, language);
    const std::optional<core::RelationInfo> info = relations.find(relation.linkRole, kind);
    const QString cardIs =
        info ? relations.labelOf(info->inverse, otherKind, card, language) : QString();
    link.label = cardIs.isEmpty() || cardIs == otherIs
                     ? otherIs
                     : QStringLiteral("%1 – %2").arg(cardIs, otherIs);
    return link;
}

QList<core::RelationInfo> MindMapContent::relationChoices(const QString& cardId,
                                                          const QString& otherId,
                                                          SocketKind kind) const {
    QList<core::RelationInfo> choices;
    if (m_book == nullptr) {
        return choices;
    }
    const core::ProjectElement* card = m_book->findElement(cardId);
    const core::ProjectElement* other = m_book->findElement(otherId);
    if (card == nullptr || other == nullptr) {
        return choices;
    }
    const core::CardRelations relations = m_book->cardRelations();
    for (const core::RelationInfo& info : relations.between(*card, *other)) {
        const bool family =
            info.groupText(QStringLiteral("en")).compare(FAMILY, Qt::CaseInsensitive) == 0;
        if ((kind == SocketKind::Family && !family) || (kind == SocketKind::Relations && family)) {
            continue;
        }
        choices.append(info);
    }
    return choices;
}

// =============================================================================
// What the book has to put on a map
// =============================================================================

QList<CatalogEntry> MindMapContent::catalog() const {
    if (m_book == nullptr || m_book->project() == nullptr) {
        return {};
    }
    QList<CatalogEntry> entries = cardEntries();
    entries.append(textEntries());
    //: A group of the menu Add Node of a mind map: the threads of the timelines. In Polish:
    //: Wątki
    const QString threads = tr("Threads");
    for (const core::ProjectElement& each :
         m_book->project()->elementsIn(core::BookPlace::Workshop)) {
        addThreadEntries(each, threads, entries);
    }
    return entries;
}

QList<CatalogEntry> MindMapContent::cardEntries() const {
    QList<CatalogEntry> entries;
    const QString element = QString::fromLatin1(MindMapNode::ELEMENT_KIND);
    // The cards, by their kinds
    const core::CardRelations relations = m_book->cardRelations();
    for (const QString& kind : cardKinds()) {
        for (const core::ProjectElement* card : relations.cards()) {
            if (card->kind.toString() == kind) {
                entries.append(CatalogEntry{.kind=element, .elementId=card->id, .scene=-1, .planned=false, .thread=QString(), .title=card->title,
                                            .group=pluralOf(kind), .color=colorOf(*card)});
            }
        }
    }
    return entries;
}

QList<CatalogEntry> MindMapContent::textEntries() const {
    QList<CatalogEntry> entries;
    const QString element = QString::fromLatin1(MindMapNode::ELEMENT_KIND);
    // The texts of the book and their scenes
    //: A group of the menu Add Node of a mind map. In Polish: Teksty
    const QString texts = tr("Texts");
    //: A group of the menu Add Node of a mind map. In Polish: Sceny
    const QString scenes = tr("Scenes");
    QList<CatalogEntry> sceneEntries;
    for (const core::ProjectElement* text :
         m_book->project()->readingOrder(m_book->currentBookIndex())) {
        const core::KindRef kind = core::ProjectManager::kindOf(*text);
        if (!kind || kind.kind->form != core::ElementForm::Text ||
            core::ProjectManager::isCard(*text)) {
            continue;
        }
        entries.append(CatalogEntry{.kind=element, .elementId=text->id, .scene=-1, .planned=false, .thread=QString(), .title=text->title, .group=texts,
                                    .color=NodeColor::Text});
        const qsizetype written = scenesOf(text->id).size();
        if (written > 1) {
            for (int scene = 0; scene < written; ++scene) {
                sceneEntries.append(CatalogEntry{
                    .kind=QString::fromLatin1(MindMapNode::SCENE_KIND), .elementId=text->id, .scene=scene, .planned=false, .thread=QString(),
                    .title=QStringLiteral("%1 › %2").arg(text->title, sceneTitle(text->id, scene, false)),
                    .group=scenes, .color=NodeColor::Scene});
            }
        }
        for (int scene = 0; scene < text->plot.planned.size(); ++scene) {
            sceneEntries.append(CatalogEntry{
                .kind=QString::fromLatin1(MindMapNode::SCENE_KIND), .elementId=text->id, .scene=scene, .planned=true, .thread=QString(),
                .title=QStringLiteral("%1 › %2").arg(text->title, sceneTitle(text->id, scene, true)),
                .group=scenes, .color=NodeColor::Scene});
        }
    }
    entries.append(sceneEntries);
    return entries;
}

void MindMapContent::addThreadEntries(const core::ProjectElement& top, const QString& group,
                                      QList<CatalogEntry>& entries) const {
    // In the order of the tree: each element before the elements inside it
    QList<const core::ProjectElement*> waiting{&top};
    while (!waiting.isEmpty()) {
        const core::ProjectElement* item = waiting.takeLast();
        const core::KindRef kind = core::ProjectManager::kindOf(*item);
        if (kind && kind.kind->editor == TIMELINE_EDITOR) {
            for (const auto& [id, thread] : threadsOf(item->id)) {
                entries.append(CatalogEntry{.kind = QString::fromLatin1(MindMapNode::THREAD_KIND),
                                            .elementId = item->id,
                                            .scene = -1,
                                            .planned = false,
                                            .thread = id,
                                            .title = QStringLiteral("%1 › %2").arg(item->title,
                                                                                    thread.name),
                                            .group = group,
                                            .color = NodeColor::Thread});
            }
        }
        for (const core::ProjectElement& inside : std::views::reverse(item->elements)) {
            waiting.append(&inside);
        }
    }
}

}  // namespace kalahari::mindmap
