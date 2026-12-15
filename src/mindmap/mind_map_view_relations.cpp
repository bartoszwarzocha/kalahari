// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_relations.cpp
/// @brief The map of nodes: nodes joined and the relations of their cards

#include <kalahari/core/card_relations.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/dialogs/relation_dialog.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/mindmap/detail/mind_map_view_internal.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_picker.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QList>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::mindmap {

using view::kindRank;

namespace {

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

}  // namespace

int view::kindRank(const QString& kind) {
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
    if (kindRank(to.cardKind) < kindRank(from.cardKind)) {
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

}  // namespace kalahari::mindmap
