// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_commands.cpp
/// @brief The commands of the map of nodes: adding, folding, framing and deleting, with their
/// messages; the menus of what is selected

#include <kalahari/core/art_provider.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_content.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_menus.h>
#include <kalahari/mindmap/mind_map_picker.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QAction>
#include <QMenu>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace kalahari::mindmap {

namespace {

/// The room a new node takes, until it is drawn
constexpr double NEW_HEIGHT = NodeMetrics::HEADER + 40.0;
/// Nodes stand at least this far apart, when a new one looks for its place
constexpr double FREE_ROOM = 14.0;
/// A new node looks for a free place at most this many times
constexpr int MOST_TRIES = 128;
/// The little squares of the colors of the palette in the menu
constexpr int SWATCH_SIZE = 16;

/// A shortcut shown beside an action of the menu; the keys themselves are the map's
void showKeys(QAction* action, const QKeySequence& keys) {
    action->setShortcut(keys);
    action->setShortcutContext(Qt::WidgetShortcut);
    action->setShortcutVisibleInContextMenu(true);
}

QAction* menuAction(QMenu& menu, const char* icon, const QString& text,
                    const QKeySequence& keys = QKeySequence()) {
    QAction* action = icon != nullptr ? menu.addAction(core::ArtProvider::getInstance().getIcon(
                                                           QString::fromLatin1(icon)),
                                                       text)
                                      : menu.addAction(text);
    if (!keys.isEmpty()) {
        showKeys(action, keys);
    }
    return action;
}

}  // namespace

// =============================================================================
// Where new nodes go
// =============================================================================

QPointF MindMapView::freePlace(const QPointF& wanted, double height, bool up) const {
    QPointF at = wanted;
    if (!m_scene) {
        return at;
    }
    for (int guard = 0; guard < MOST_TRIES; ++guard) {
        const auto hit = std::find_if(m_scene->nodes().cbegin(), m_scene->nodes().cend(),
                                      [&at, height](const NodeBox& box) {
                                          return std::abs(box.rect.left() - at.x()) <
                                                     NodeMetrics::WIDTH &&
                                                 at.y() < box.rect.bottom() + FREE_ROOM &&
                                                 at.y() + height + FREE_ROOM > box.rect.top();
                                      });
        if (hit == m_scene->nodes().cend()) {
            break;
        }
        at.setY(up ? hit->rect.top() - height - NodeMetrics::GAP_ALONG
                   : hit->rect.bottom() + NodeMetrics::GAP_ALONG);
    }
    return at;
}

QPointF MindMapView::newPlace() const {
    return freePlace(toMap(QRectF(rect()).center()) -
                         QPointF(NodeMetrics::WIDTH / 2, NodeMetrics::HEADER / 2),
                     NEW_HEIGHT, false);
}

QPointF MindMapView::placeRightOf(const QString& id) const {
    const NodeBox* box = m_scene ? m_scene->box(id) : nullptr;
    const MindMapNode* node = m_document.map().node(id);
    if (box == nullptr || node == nullptr) {
        return newPlace();
    }
    // A node left of the node it leaves has its branches on the left
    const NodeBox* parent = m_scene->box(m_document.map().parentOf(id));
    const bool left = parent != nullptr && box->rect.right() < parent->rect.left();
    const double x = left ? box->rect.left() - NodeMetrics::GAP_ACROSS - NodeMetrics::WIDTH
                          : box->rect.right() + NodeMetrics::GAP_ACROSS;
    double y = box->rect.top();
    bool first = true;
    for (const QString& child : node->children) {
        if (const NodeBox* below = m_scene->box(child)) {
            y = first ? below->rect.bottom() + NodeMetrics::GAP_ALONG
                      : std::max(y, below->rect.bottom() + NodeMetrics::GAP_ALONG);
            first = false;
        }
    }
    return freePlace(QPointF(x, y), NEW_HEIGHT, false);
}

QPointF MindMapView::placeBelow(const QString& id, bool above) const {
    const NodeBox* box = m_scene ? m_scene->box(id) : nullptr;
    if (box == nullptr) {
        return newPlace();
    }
    const double y = above ? box->rect.top() - NEW_HEIGHT - NodeMetrics::GAP_ALONG
                           : box->rect.bottom() + NodeMetrics::GAP_ALONG;
    return freePlace(QPointF(box->rect.left(), y), NEW_HEIGHT, above);
}

// =============================================================================
// Adding nodes
// =============================================================================

void MindMapView::addBranch() {
    finishEditing(true);
    finishAnimations();
    // Nothing selected: a branch of the main topic; on a map of relations, which does not
    // draw it, a loose node
    QString from = m_document.selected();
    if (from.isEmpty() && m_document.map().showsRoot()) {
        from = m_document.map().root();
    }
    //: The title of a new node of a mind map, which the writer changes at once. In Polish:
    //: Nowy pomysł
    const QString added = m_document.addNode(QString::fromLatin1(MindMapNode::IDEA_KIND),
                                             tr("New idea"),
                                             from.isEmpty() ? newPlace() : placeRightOf(from),
                                             from);
    if (added.isEmpty()) {
        return;
    }
    emit told(from.isEmpty()
                  //: In the bar under a mind map. In Polish: Dodano węzeł.
                  ? tr("Added a node.")
                  //: In Polish: Dodano gałąź: nowy węzeł po prawej, połączony z wybranym.
                  : tr("Added a branch: a new node on the right, joined with the one selected."),
              true);
    startEditing(added);
}

void MindMapView::addBelow(bool above) {
    finishEditing(true);
    finishAnimations();
    const MindMap& map = m_document.map();
    const QString id = m_document.selected();
    if (id.isEmpty() || id == map.root()) {
        addBranch();
        return;
    }
    const bool branch = !map.parentOf(id).isEmpty();
    const QString added = m_document.addSiblingAt(id, placeBelow(id, above), above, tr("New idea"));
    if (added.isEmpty()) {
        return;
    }
    if (above) {
        emit told(branch
                      //: In the bar under a mind map. In Polish: Dodano węzeł powyżej, z tej
                      //: samej gałęzi.
                      ? tr("Added a node above, of the same branch.")
                      //: In Polish: Dodano węzeł powyżej.
                      : tr("Added a node above."),
                  true);
    } else {
        emit told(branch
                      //: In Polish: Dodano węzeł poniżej, z tej samej gałęzi.
                      ? tr("Added a node below, of the same branch.")
                      //: In Polish: Dodano węzeł poniżej.
                      : tr("Added a node below."),
                  true);
    }
    startEditing(added);
}

void MindMapView::openAddNode(const std::optional<QPointF>& mapPoint, const QString& from,
                              const QPoint& globalPoint) {
    finishEditing(true);
    finishAnimations();
    QString parent = from;
    QPointF place;
    if (mapPoint) {
        place = *mapPoint;
    } else if (!m_document.selected().isEmpty()) {
        parent = m_document.selected();
        place = placeRightOf(parent);
    } else {
        place = m_menuPoint.value_or(newPlace());
    }
    // The kinds of the writer's nodes, then what the book has
    const QStringList kinds{QString::fromLatin1(MindMapNode::IDEA_KIND),
                            QString::fromLatin1(MindMapNode::QUESTION_KIND),
                            QString::fromLatin1(MindMapNode::NOTE_KIND)};
    const std::array<NodeColor, 3> colors{NodeColor::Idea, NodeColor::Question, NodeColor::Note};
    QList<PickItem> items;
    for (qsizetype i = 0; i < kinds.size(); ++i) {
        //: The heading of the kinds of the new nodes in Add Node over a mind map. In Polish:
        //: Nowy
        items.append(PickItem{.text=MindMapContent::ownKindName(kinds.at(i)), .group=tr("New"),
                              .color=m_look.kindColor(colors.at(static_cast<std::size_t>(i)))});
    }
    const QList<CatalogEntry> catalog = m_content.catalog();
    for (const CatalogEntry& entry : catalog) {
        items.append(PickItem{.text=entry.title, .group=entry.group, .color=m_look.kindColor(entry.color)});
    }
    //: The small window over a mind map that adds a node. In Polish: Dodaj węzeł
    auto* picker = new MindMapPicker(tr("Add Node"), items, this);
    connect(picker, &MindMapPicker::picked, this, [this, kinds, catalog, place, parent](int index) {
        if (index < kinds.size()) {
            addOwnAt(kinds.at(index), place, parent);
        } else if (index - kinds.size() < catalog.size()) {
            addEntryAt(catalog.at(index - kinds.size()), place, parent);
        }
    });
    QPoint at = globalPoint;
    if (at.isNull()) {
        at = mapToGlobal(toView(place).toPoint());
    }
    picker->popUp(at);
}

void MindMapView::addOwnAt(const QString& kind, const QPointF& place, const QString& from) {
    const QString added = m_document.addNode(kind, MindMapContent::ownKindName(kind), place, from);
    if (added.isEmpty()) {
        return;
    }
    if (from.isEmpty()) {
        //: In the bar under a mind map. In Polish: Dodano węzeł.
        emit told(tr("Added a node."), true);
    } else {
        //: In Polish: Dodano węzeł połączony z „%1”.
        emit told(tr("Added a node joined with “%1”.").arg(titleOf(from)), true);
    }
    startEditing(added);
}

void MindMapView::addEntryAt(const CatalogEntry& entry, const QPointF& place, const QString& from) {
    if (entry.kind == QLatin1String(MindMapNode::ELEMENT_KIND)) {
        if (const QString there = m_document.map().nodeOfElement(entry.elementId);
            !there.isEmpty()) {
            m_document.select(there);
            //: In the bar under a mind map. In Polish: „%1” już jest na mapie.
            emit told(tr("“%1” is already on the map.").arg(entry.title), false);
            return;
        }
    }
    const qsizetype before = m_scene ? m_scene->relations().size() : 0;
    const QString added = m_document.addEntry(entry, place, from);
    if (added.isEmpty()) {
        return;
    }
    const qsizetype relations = (m_scene ? m_scene->relations().size() : 0) - before;
    if (relations > 0) {
        //: In the bar under a mind map. In Polish: Dodano „%1” z relacjami do kart na mapie:
        //: %2.
        emit told(tr("Added “%1” with its relations to the cards on the map: %2.")
                      .arg(entry.title)
                      .arg(relations),
                  true);
    } else {
        //: In Polish: Dodano „%1”.
        emit told(tr("Added “%1”.").arg(entry.title), true);
    }
}

void MindMapView::addCards(const QStringList& elementIds, const QPointF& place) {
    if (m_book == nullptr) {
        return;
    }
    QPointF at = place;
    QString already;
    int added = 0;
    for (const QString& id : elementIds) {
        const core::ProjectElement* element = m_book->findElement(id);
        if (element == nullptr) {
            continue;
        }
        if (const QString there = m_document.map().nodeOfElement(id); !there.isEmpty()) {
            already = there;
            continue;
        }
        CatalogEntry entry;
        entry.kind = QString::fromLatin1(MindMapNode::ELEMENT_KIND);
        entry.elementId = id;
        entry.title = element->title;
        entry.color = m_content.colorOf(*element);
        if (added == 0 && elementIds.size() == 1) {
            addEntryAt(entry, freePlace(at, NEW_HEIGHT, false), QString());
            return;
        }
        const QString last =
            m_document.addEntry(entry, freePlace(at, NEW_HEIGHT, false), QString());
        if (!last.isEmpty()) {
            ++added;
            at = nextPlaceBelow(last, at);
        }
    }
    if (added > 0) {
        //: In the bar under a mind map, after cards dragged from the Navigator. In Polish:
        //: Dodano elementy: %1.
        emit told(tr("Added elements: %1.").arg(added), true);
    } else if (!already.isEmpty()) {
        m_document.select(already);
        emit told(tr("“%1” is already on the map.").arg(titleOf(already)), false);
    }
}

QPointF MindMapView::nextPlaceBelow(const QString& id, const QPointF& at) const {
    const NodeBox* box = m_scene ? m_scene->box(id) : nullptr;
    return box != nullptr ? QPointF(at.x(), box->rect.bottom() + NodeMetrics::GAP_ALONG) : at;
}

void MindMapView::copySelected() {
    if (const QString message = MindMapMenus::copy(m_document, m_document.selected());
        !message.isEmpty()) {
        emit told(message, false);
    }
}

void MindMapView::paste() {
    const QString parent = m_document.selected().isEmpty() ? m_document.map().root()
                                                           : m_document.selected();
    QString message;
    MindMapMenus::paste(m_document, parent, &message);
    if (!message.isEmpty()) {
        emit told(message, true);
    }
}

// =============================================================================
// Folding, frames, deleting, opening
// =============================================================================

void MindMapView::foldSelected() {
    if (!m_document.selection().isEmpty()) {
        m_document.toggleFolded(m_document.selection());
    }
}

void MindMapView::frameSelected() {
    finishEditing(true);
    const QStringList nodes = m_document.selection();
    if (nodes.isEmpty()) {
        //: In the bar under a mind map. In Polish: Wybierz węzły, które ma objąć ramka.
        emit told(tr("Select the nodes to put in a frame."), false);
        return;
    }
    //: The title of a new frame of a mind map. In Polish: Nowa ramka
    const QString added = m_document.addFrame(nodes, tr("New frame"));
    if (added.isEmpty()) {
        return;
    }
    //: In the bar under a mind map. In Polish: Dodano ramkę. Przeciągnij jej tytuł, aby
    //: przesunąć ją razem z węzłami.
    emit told(tr("Added a frame. Drag its title to move it with its nodes."), true);
    startEditingFrame(added);
}

void MindMapView::removeSelected() {
    finishEditing(true);
    finishAnimations();
    if (m_link) {
        const LinkRef link = *m_link;
        removeLink(link);
        return;
    }
    if (!m_frame.isEmpty()) {
        if (m_document.removeFrame(m_frame)) {
            selectFrame(QString());
            //: In the bar under a mind map. In Polish: Usunięto ramkę; węzły zostają.
            emit told(tr("The frame is deleted; its nodes stay."), true);
        }
        return;
    }
    removeSelectedNodes();
}

void MindMapView::removeLink(const LinkRef& link) {
    bool removed = false;
    switch (link.type) {
    case LinkLine::Type::Branch:
        removed = m_document.detachBranch(link.to);
        if (removed) {
            //: In the bar under a mind map. In Polish: Odłączono gałąź; „%1” zostaje na
            //: mapie.
            emit told(tr("The branch is detached; “%1” stays on the map.").arg(titleOf(link.to)),
                      true);
        }
        break;
    case LinkLine::Type::Connection:
        removed = m_document.removeConnection(link.connection);
        if (removed) {
            //: In Polish: Usunięto połączenie.
            emit told(tr("The connection is deleted."), true);
        }
        break;
    case LinkLine::Type::Relation:
        removeRelation(link.relation);
        return;
    }
    if (removed) {
        selectLink(std::nullopt);
    }
}

void MindMapView::removeSelectedNodes() {
    const MindMap& map = m_document.map();
    QStringList ids = m_document.selection();
    ids.removeAll(map.root());
    if (ids.isEmpty()) {
        if (!m_document.selection().isEmpty()) {
            //: In Polish: Temat główny zostaje: to tytuł mapy. Usuń jego gałęzie albo całą
            //: mapę w Nawigatorze.
            emit told(tr("The main topic stays: it is the title of the map. Delete its "
                         "branches, or the whole map in the Navigator."),
                      false);
        }
        return;
    }
    const QString title = titleOf(ids.first());
    const MindMapNode* first = map.node(ids.first());
    const bool card = first != nullptr && m_scene != nullptr &&
                      m_scene->box(first->id) != nullptr &&
                      !m_scene->box(first->id)->content.cardKind.isEmpty();
    const bool branches = std::ranges::any_of(ids, [&map](const QString& id) {
        const MindMapNode* node = map.node(id);
        return node != nullptr && !node->children.isEmpty();
    });
    const int removed = m_document.removeNodes(ids);
    if (removed == 0) {
        return;
    }
    QString message;
    if (removed > 1) {
        //: In the bar under a mind map. In Polish: Usunięto węzły z mapy: %1.
        message = tr("Deleted nodes from the map: %1.").arg(removed);
    } else if (card) {
        //: In Polish: Usunięto „%1” z mapy; karta zostaje w Warsztacie.
        message = tr("Deleted “%1” from the map; the card stays in the Workshop.").arg(title);
    } else {
        //: In Polish: Usunięto „%1” z mapy.
        message = tr("Deleted “%1” from the map.").arg(title);
    }
    if (branches) {
        //: Added to the message of a deleted node. In Polish: Węzły jego gałęzi zostają.
        message += QLatin1Char(' ') + tr("The nodes of its branches stay.");
    }
    emit told(message, true);
}

void MindMapView::openSelected() {
    const NodeBox* box = m_scene ? m_scene->box(m_document.selected()) : nullptr;
    if (box == nullptr) {
        return;
    }
    if (box->content.elementId.isEmpty() || box->content.missing) {
        //: In Polish: Ten węzeł nie jest o żadnym elemencie książki.
        emit told(tr("This node is not about an element of the book."), false);
        return;
    }
    emit openElementRequested(box->content.elementId);
}

void MindMapView::moveSelectedBy(const QPointF& delta) {
    if (!m_document.selection().isEmpty()) {
        m_document.moveNodesBy(m_document.selection(), delta);
    }
}

void MindMapView::tellUndone(bool redo) {
    finishEditing(true);
    finishAnimations();
    const QString what = redo ? m_document.redoText() : m_document.undoText();
    if (what.isEmpty()) {
        return;
    }
    if (redo) {
        m_document.redo();
        //: In the bar under a mind map; %1 is what was done again: "dodanie węzła". In Polish:
        //: Ponowiono: %1.
        emit told(tr("Redone: %1.").arg(what), false);
    } else {
        m_document.undo();
        //: In the bar under a mind map; %1 is what was undone: "dodanie węzła". In Polish:
        //: Cofnięto: %1.
        emit told(tr("Undone: %1.").arg(what), false);
    }
}

// =============================================================================
// The menus
// =============================================================================

void MindMapView::fillMenu(QMenu& menu) {
    if (m_link) {
        addMenuOfLink(menu, *m_link);
        return;
    }
    if (!m_frame.isEmpty()) {
        addMenuOfFrame(menu, m_frame);
        return;
    }
    if (!m_document.selection().isEmpty()) {
        addMenuOfNode(menu);
        return;
    }
    addMenuOfMap(menu);
}

void MindMapView::addMenuOfLink(QMenu& menu, const LinkRef& link) {
    switch (link.type) {
    case LinkLine::Type::Connection: {
        const qsizetype index = link.connection;
        //: In the menu of a connection of a mind map. In Polish: Podpis…
        connect(menuAction(menu, MindMapIcons::LABEL, tr("Label…"), QKeySequence(Qt::Key_F2)),
                &QAction::triggered, this, [this, index]() { startEditingLabel(index); });
        //: In Polish: Odwróć kierunek
        connect(menuAction(menu, MindMapIcons::REVERSE, tr("Reverse the direction")),
                &QAction::triggered, this, [this, index]() {
                    m_document.reverseConnection(index);
                    selectLink(std::nullopt);
                });
        menu.addSeparator();
        //: In Polish: Usuń połączenie
        connect(menuAction(menu, MindMapIcons::REMOVE, tr("Delete the connection"),
                           QKeySequence(Qt::Key_Delete)),
                &QAction::triggered, this, &MindMapView::removeSelected);
        return;
    }
    case LinkLine::Type::Relation: {
        const core::ShownRelation relation = link.relation;
        //: In the menu of a relation of two cards on a mind map. In Polish: Zmień relację…
        connect(menuAction(menu, MindMapIcons::RENAME, tr("Change the relation…")),
                &QAction::triggered, this, [this, relation]() { changeRelation(relation); });
        menu.addSeparator();
        //: In Polish: Usuń relację z kart
        connect(menuAction(menu, MindMapIcons::REMOVE, tr("Delete the relation from the cards"),
                           QKeySequence(Qt::Key_Delete)),
                &QAction::triggered, this, &MindMapView::removeSelected);
        return;
    }
    case LinkLine::Type::Branch:
        //: In the menu of a branch of a mind map. In Polish: Odłącz gałąź
        connect(menuAction(menu, MindMapIcons::REMOVE, tr("Detach the branch"),
                           QKeySequence(Qt::Key_Delete)),
                &QAction::triggered, this, &MindMapView::removeSelected);
        return;
    }
}

void MindMapView::addMenuOfFrame(QMenu& menu, const QString& frameId) {
    //: In the menu of a frame of a mind map. In Polish: Zmień tytuł
    connect(menuAction(menu, MindMapIcons::RENAME, tr("Change the title"), QKeySequence(Qt::Key_F2)),
            &QAction::triggered, this, [this, frameId]() { startEditingFrame(frameId); });
    //: In the menu of a frame of a mind map. In Polish: Kolor
    QMenu* colors = menu.addMenu(tr("Color"));
    const MindMapFrame* frame = m_document.map().frame(frameId);
    const QString now = frame != nullptr ? frame->color : QString();
    //: The color of a frame: that of the frames of the theme. In Polish: Zwykły
    QAction* plain = colors->addAction(tr("Plain"));
    plain->setCheckable(true);
    plain->setChecked(now.isEmpty());
    const auto setColor = [this, frameId](const QString& color) {
        if (const MindMapFrame* own = m_document.map().frame(frameId)) {
            MindMapFrame changed = *own;
            changed.color = color;
            m_document.setFrame(changed);
        }
    };
    connect(plain, &QAction::triggered, this, [setColor]() { setColor(QString()); });
    for (std::size_t i = 0; i < m_look.palette.size(); ++i) {
        const QString key = QString::number(i + 1);
        QPixmap swatch(SWATCH_SIZE, SWATCH_SIZE);
        swatch.fill(m_look.palette.at(i));
        //: A color of the palette of a frame; %1 is its number. In Polish: Kolor %1
        QAction* action = colors->addAction(QIcon(swatch), tr("Color %1").arg(key));
        action->setCheckable(true);
        action->setChecked(now == key);
        connect(action, &QAction::triggered, this, [setColor, key]() { setColor(key); });
    }
    menu.addSeparator();
    //: In Polish: Usuń ramkę
    connect(menuAction(menu, MindMapIcons::REMOVE, tr("Delete the frame"),
                       QKeySequence(Qt::Key_Delete)),
            &QAction::triggered, this, &MindMapView::removeSelected);
}

void MindMapView::addMenuOfNode(QMenu& menu) {
    const MindMap& map = m_document.map();
    const QString id = m_document.selected();
    const MindMapNode* node = map.node(id);
    if (node == nullptr) {
        return;
    }
    const bool one = m_document.selection().size() == 1;
    const bool root = id == map.root();
    //: In the menu of a node of a mind map. In Polish: Dodaj gałąź
    connect(menuAction(menu, MindMapIcons::BRANCH, tr("Add Branch"), QKeySequence(Qt::Key_Tab)),
            &QAction::triggered, this, &MindMapView::addBranch);
    if (!root) {
        //: In Polish: Dodaj poniżej
        connect(menuAction(menu, MindMapIcons::BELOW, tr("Add Below"), QKeySequence(Qt::Key_Return)),
                &QAction::triggered, this, [this]() { addBelow(false); });
        //: In Polish: Dodaj powyżej
        connect(menuAction(menu, nullptr, tr("Add Above"), QKeySequence(Qt::SHIFT | Qt::Key_Return)),
                &QAction::triggered, this, [this]() { addBelow(true); });
    }
    //: In Polish: Dodaj węzeł…
    connect(menuAction(menu, MindMapIcons::ADD, tr("Add Node…"),
                       QKeySequence(Qt::SHIFT | Qt::Key_A)),
            &QAction::triggered, this, [this]() { openAddNode(); });
    menu.addSeparator();
    if (one) {
        addMenuOfOneNode(menu, id, node->isOwn(root));
    }
    const bool folded = std::all_of(m_document.selection().cbegin(), m_document.selection().cend(),
                                    [&map](const QString& each) {
                                        const MindMapNode* own = map.node(each);
                                        return own != nullptr && own->folded;
                                    });
    connect(menuAction(menu, folded ? MindMapIcons::UNFOLD : MindMapIcons::FOLD,
                       folded
                           //: In Polish: Rozwiń
                           ? tr("Unfold")
                           //: In Polish: Zwiń
                           : tr("Fold"),
                       QKeySequence(Qt::Key_H)),
            &QAction::triggered, this, &MindMapView::foldSelected);
    //: In Polish: Ramka
    connect(menuAction(menu, MindMapIcons::FRAME, tr("Frame"), QKeySequence(Qt::CTRL | Qt::Key_J)),
            &QAction::triggered, this, &MindMapView::frameSelected);
    if (one) {
        MindMapMenus::addMarkers(menu, m_document, m_look, id);
        if (!root) {
            MindMapMenus::addColors(menu, m_document, m_look, id);
        }
    }
    menu.addSeparator();
    if (one) {
        //: In Polish: Kopiuj jako tekst
        connect(menuAction(menu, MindMapIcons::COPY, tr("Copy as text"),
                           QKeySequence(Qt::CTRL | Qt::Key_C)),
                &QAction::triggered, this, &MindMapView::copySelected);
    }
    QAction* pasted = menuAction(menu, MindMapIcons::PASTE, tr("Paste"),
                                 QKeySequence(Qt::CTRL | Qt::Key_V));
    pasted->setEnabled(MindMapMenus::canPaste());
    connect(pasted, &QAction::triggered, this, &MindMapView::paste);
    menu.addSeparator();
    //: In Polish: Usuń
    QAction* remove = menuAction(menu, MindMapIcons::REMOVE, tr("Delete"),
                                 QKeySequence(Qt::Key_Delete));
    remove->setEnabled(!(root && one));
    connect(remove, &QAction::triggered, this, &MindMapView::removeSelected);
}

void MindMapView::addMenuOfOneNode(QMenu& menu, const QString& id, bool own) {
    //: In Polish: Edytuj nazwę
    connect(menuAction(menu, MindMapIcons::RENAME, tr("Edit Name"), QKeySequence(Qt::Key_F2)),
            &QAction::triggered, this, [this, id]() { startEditing(id); });
    //: The window of a node: its note, its rows, its attributes, its picture. In Polish:
    //: Właściwości węzła…
    connect(menuAction(menu, MindMapIcons::PROPERTIES, tr("Node Properties…"),
                       QKeySequence(Qt::ALT | Qt::Key_Return)),
            &QAction::triggered, this, [this, id]() { emit nodeWindowRequested(id); });
    //: In Polish: Połącz z…
    connect(menuAction(menu, MindMapIcons::CONNECT, tr("Connect To…")), &QAction::triggered,
            this, &MindMapView::connectTo);
    const NodeBox* box = m_scene ? m_scene->box(id) : nullptr;
    if (box != nullptr && !box->content.elementId.isEmpty() && !box->content.missing) {
        //: In Polish: Otwórz element
        connect(menuAction(menu, MindMapIcons::OPEN, tr("Open the Element"),
                           QKeySequence(Qt::CTRL | Qt::Key_Return)),
                &QAction::triggered, this, &MindMapView::openSelected);
    }
    if (own) {
        //: In Polish: Element książki…
        connect(menu.addAction(tr("Element of the book…")), &QAction::triggered, this,
                [this, id]() { emit linkRequested(id); });
    }
    menu.addSeparator();
}

void MindMapView::addMenuOfMap(QMenu& menu) {
    const std::optional<QPointF> at = m_menuPoint;
    connect(menuAction(menu, MindMapIcons::ADD, tr("Add Node…"),
                       QKeySequence(Qt::SHIFT | Qt::Key_A)),
            &QAction::triggered, this, [this, at]() { openAddNode(at); });
    QAction* pasted = menuAction(menu, MindMapIcons::PASTE, tr("Paste"),
                                 QKeySequence(Qt::CTRL | Qt::Key_V));
    pasted->setEnabled(MindMapMenus::canPaste());
    connect(pasted, &QAction::triggered, this, &MindMapView::paste);
    menu.addSeparator();
    //: The menu of the layouts of a mind map. In Polish: Uporządkuj
    QMenu* arranged = menu.addMenu(core::ArtProvider::getInstance().getIcon(
                                       QString::fromLatin1(MindMapIcons::ARRANGE)),
                                   tr("Arrange"));
    //: A layout of a mind map. In Polish: Na obie strony
    connect(arranged->addAction(tr("On Both Sides")), &QAction::triggered, this,
            [this]() { arrange(MindMapLayout::BothSides); });
    //: In Polish: W prawo
    connect(arranged->addAction(tr("To the Right")), &QAction::triggered, this,
            [this]() { arrange(MindMapLayout::Right); });
    //: In Polish: W dół
    connect(arranged->addAction(tr("Down")), &QAction::triggered, this,
            [this]() { arrange(MindMapLayout::Down); });
    if (hasFamilies()) {
        //: In Polish: Rodzina w pokoleniach
        connect(arranged->addAction(tr("Family in Generations")), &QAction::triggered, this,
                &MindMapView::arrangeGenerations);
    }
    //: In Polish: Cała mapa
    connect(menuAction(menu, MindMapIcons::FIT, tr("Whole Map"), QKeySequence(Qt::Key_Home)),
            &QAction::triggered, this, [this]() { showAll(); });
    //: In Polish: Powiększenie 100%
    connect(menuAction(menu, nullptr, tr("Zoom 100%"), QKeySequence(Qt::CTRL | Qt::Key_0)),
            &QAction::triggered, this, &MindMapView::resetZoom);
}

}  // namespace kalahari::mindmap
