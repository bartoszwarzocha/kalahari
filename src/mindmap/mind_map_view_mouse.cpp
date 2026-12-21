// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_mouse.cpp
/// @brief The map of nodes and the mouse: clicks and drags of the nodes, the links and the band,
/// the menu and the cards dragged from the Navigator

#include <kalahari/core/project_manager.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>

#include <limits>
#include <optional>
#include <utility>

namespace kalahari::mindmap {

namespace {

/// How near a socket the mouse catches it, on the screen
constexpr double SOCKET_REACH = 9.0;
/// How near a socket a dragged link snaps to it
constexpr double TARGET_REACH = 16.0;
/// How near a line the mouse catches it
constexpr double LINK_REACH = 6.0;
/// The arrow of a header catches the mouse this much around it
constexpr double FOLD_REACH = 3.0;

/// Whether @p point is on the arrow that folds the node of @p box, or near enough to catch it
bool onFold(const NodeBox& box, const QPointF& point) {
    return box.fold.adjusted(-FOLD_REACH, -FOLD_REACH, FOLD_REACH, FOLD_REACH).contains(point);
}

/// The elements of the book among the links dragged from the Navigator
QStringList elementsOf(const core::ProjectManager* book, const QMimeData* data) {
    QStringList elements;
    if (book == nullptr || data == nullptr) {
        return elements;
    }
    for (const QString& link : gui::NavigatorPanel::linksOf(data)) {
        if (book->findElement(link) != nullptr && !elements.contains(link)) {
            elements.append(link);
        }
    }
    return elements;
}

}  // namespace

// =============================================================================
// The mouse
// =============================================================================

void MindMapView::mousePressEvent(QMouseEvent* event) {
    finishAnimations();
    if (isEditing()) {
        finishEditing(true);
    }
    setFocus(Qt::MouseFocusReason);
    const QPointF point = toMap(event->position());
    m_pressAt = event->position().toPoint();
    m_pressMap = point;
    m_dragMap = point;
    m_dragDone = QPointF();
    m_pressNode.clear();
    m_dragNodes.clear();
    m_linkStart.reset();
    m_linkTarget.reset();
    m_panOffset = m_offset;
    if (event->button() == Qt::MiddleButton) {
        m_drag = Drag::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton || !m_scene) {
        QWidget::mousePressEvent(event);
        return;
    }
    const bool adding = event->modifiers().testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier);
    m_drag = Drag::Pending;
    if (const std::optional<SocketBox> socket = m_scene->socketAt(point, reach(SOCKET_REACH))) {
        m_linkStart = socket;
        m_pending = Drag::Link;
        return;
    }
    if (const QString id = m_scene->nodeAt(point); !id.isEmpty()) {
        pressNode(id, point, adding);
        return;
    }
    if (const QString frame = m_scene->frameAt(point); !frame.isEmpty()) {
        selectFrame(frame);
        if (const MindMapFrame* own = m_document.map().frame(frame)) {
            m_dragNodes = own->nodes;
        }
        m_pending = Drag::Frame;
        return;
    }
    if (const qsizetype link = m_scene->linkAt(point, reach(LINK_REACH)); link >= 0) {
        selectLink(linkRefOf(link));
        m_drag = Drag::None;
        return;
    }
    m_pending = adding ? Drag::Band : Drag::Pan;
}

void MindMapView::pressNode(const QString& id, const QPointF& point, bool adding) {
    const NodeBox* box = m_scene->box(id);
    if (!adding && onFold(*box, point)) {
        m_drag = Drag::None;
        m_document.select(id);
        m_document.toggleFolded({id});
        return;
    }
    m_link.reset();
    m_frame.clear();
    m_pressNode = id;
    if (adding) {
        m_document.toggleSelection(id);
    } else if (!m_document.selection().contains(id)) {
        m_document.select(id);
    }
    m_dragNodes = m_document.selection();
    m_pending = m_dragNodes.contains(id) ? Drag::Nodes : Drag::None;
    update();
}

std::optional<SocketBox> MindMapView::targetOf(const QPointF& mapPoint) const {
    if (!m_scene || !m_linkStart) {
        return std::nullopt;
    }
    if (std::optional<SocketBox> socket = m_scene->socketAt(mapPoint, reach(TARGET_REACH));
        socket && MindMapScene::joinable(*m_linkStart, *socket)) {
        return socket;
    }
    // Over a node: its socket that joins, the nearest
    const NodeBox* box = m_scene->box(m_scene->nodeAt(mapPoint));
    if (box == nullptr) {
        return std::nullopt;
    }
    std::optional<SocketBox> best;
    double nearest = std::numeric_limits<double>::max();
    for (const SocketBox& socket : box->sockets) {
        if (!MindMapScene::joinable(*m_linkStart, socket)) {
            continue;
        }
        const QPointF way = socket.centre - mapPoint;
        const double distance = (way.x() * way.x()) + (way.y() * way.y());
        if (distance < nearest) {
            nearest = distance;
            best = socket;
        }
    }
    return best;
}

void MindMapView::mouseMoveEvent(QMouseEvent* event) {
    const QPointF point = toMap(event->position());
    if (m_drag == Drag::Pending) {
        if ((event->position().toPoint() - m_pressAt).manhattanLength() <
            QApplication::startDragDistance()) {
            return;
        }
        m_drag = m_pending;
        if (m_drag == Drag::Pan) {
            setCursor(Qt::ClosedHandCursor);
        }
    }
    switch (m_drag) {
    case Drag::Nodes:
    case Drag::Frame: {
        const QPointF delta = point - m_pressMap - m_dragDone;
        if (m_scene) {
            m_scene->moveNodes(m_dragNodes, delta);
        }
        m_dragDone += delta;
        update();
        break;
    }
    case Drag::Pan:
        m_offset = m_panOffset + (event->position() - QPointF(m_pressAt));
        viewMoved();
        break;
    case Drag::Link:
        m_dragMap = point;
        m_linkTarget = targetOf(point);
        update();
        break;
    case Drag::Band:
        m_dragMap = point;
        update();
        break;
    case Drag::None:
    case Drag::Pending: {
        const std::optional<SocketBox> socket = m_scene
                                                    ? m_scene->socketAt(point, reach(SOCKET_REACH))
                                                    : std::nullopt;
        if (socket != m_hoverSocket) {
            m_hoverSocket = socket;
            update();
        }
        if (socket) {
            setCursor(Qt::CrossCursor);
        } else {
            unsetCursor();
        }
        break;
    }
    }
}

void MindMapView::mouseReleaseEvent(QMouseEvent* event) {
    if (m_drag == Drag::Pending) {
        // A click: what it was on is selected
        m_drag = Drag::None;
        const bool adding = event->modifiers().testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier);
        if (m_pending == Drag::Pan) {
            clearSelection();
        } else if (m_pending == Drag::Nodes && !adding && m_document.selection().size() > 1) {
            m_document.select(m_pressNode);
        } else if (m_pending == Drag::Link && m_linkStart) {
            m_link.reset();
            m_frame.clear();
            m_document.select(m_linkStart->node);
        }
        m_linkStart.reset();
        update();
        return;
    }
    if (m_drag == Drag::None) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    finishDrag(toMap(event->position()), event->globalPosition().toPoint(), event->modifiers());
}

void MindMapView::finishDrag(const QPointF& mapPoint, const QPoint& globalPoint,
                             Qt::KeyboardModifiers modifiers) {
    const Drag drag = std::exchange(m_drag, Drag::None);
    unsetCursor();
    switch (drag) {
    case Drag::Nodes:
    case Drag::Frame: {
        const QPointF done = std::exchange(m_dragDone, QPointF());
        if (done.isNull() || !m_document.moveNodesBy(m_dragNodes, done)) {
            refresh();
        }
        break;
    }
    case Drag::Link:
        finishLink(mapPoint, globalPoint);
        break;
    case Drag::Band:
        selectInBand(mapPoint, modifiers);
        break;
    case Drag::Pan:
    case Drag::Pending:
    case Drag::None:
        break;
    }
    m_linkStart.reset();
    m_linkTarget.reset();
    m_dragNodes.clear();
    update();
}

void MindMapView::selectInBand(const QPointF& mapPoint, Qt::KeyboardModifiers modifiers) {
    const QRectF band = QRectF(m_pressMap, mapPoint).normalized();
    QStringList ids = modifiers.testAnyFlags(Qt::ControlModifier | Qt::ShiftModifier)
                          ? m_document.selection()
                          : QStringList();
    if (m_scene) {
        for (const NodeBox& box : m_scene->nodes()) {
            if (band.intersects(box.rect) && !ids.contains(box.id)) {
                ids.append(box.id);
            }
        }
    }
    if (ids.isEmpty()) {
        clearSelection();
    } else {
        m_link.reset();
        m_frame.clear();
        m_document.setSelection(ids);
    }
}

void MindMapView::finishLink(const QPointF& mapPoint, const QPoint& globalPoint) {
    if (!m_linkStart || !m_scene) {
        return;
    }
    const SocketBox start = *m_linkStart;
    if (const std::optional<SocketBox> target = targetOf(mapPoint)) {
        m_linkStart.reset();
        m_linkTarget.reset();
        joinSockets(start, *target, globalPoint);
        return;
    }
    if (const std::optional<SocketBox> other = m_scene->socketAt(mapPoint, reach(TARGET_REACH));
        other && other->node != start.node) {
        //: In the bar under a mind map, when a link is dropped on a socket of another color.
        //: In Polish: Te gniazda się nie łączą: %1 i %2. Łączą się gniazda tego samego koloru.
        emit told(tr("These sockets do not join: %1 and %2. Sockets of the same color join.")
                      .arg(socketName(start.kind), socketName(other->kind)),
                  false);
        return;
    }
    if (const QString over = m_scene->nodeAt(mapPoint); !over.isEmpty()) {
        if (over != start.node) {
            //: In the bar under a mind map. In Polish: Ten węzeł nie ma gniazda, które łączy się
            //: z tym połączeniem.
            emit told(tr("This node has no socket that joins with this link."), false);
        }
        return;
    }
    if (start.kind == SocketKind::Branch && start.right) {
        // From the output to an empty place: a new node there, joined
        openAddNode(mapPoint - QPointF(0.0, NodeMetrics::HEADER / 2), start.node, globalPoint);
        return;
    }
    //: In the bar under a mind map, when a link is dropped on an empty place. In Polish:
    //: Upuść połączenie na gnieździe tego samego koloru. Z prawego gniazda gałęzi w puste
    //: miejsce dodasz połączony węzeł.
    emit told(tr("Drop the link on a socket of the same color. From the socket of a branch on "
                 "the right to an empty place, you add a joined node."),
              false);
}

void MindMapView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !m_scene) {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    m_drag = Drag::None;
    const QPointF point = toMap(event->position());
    if (m_scene->socketAt(point, reach(SOCKET_REACH))) {
        return;
    }
    if (const QString id = m_scene->nodeAt(point); !id.isEmpty()) {
        doubleClickNode(id, point);
    } else if (const QString frame = m_scene->frameAt(point); !frame.isEmpty()) {
        startEditingFrame(frame);
    } else if (const qsizetype index = m_scene->linkAt(point, reach(LINK_REACH)); index >= 0) {
        doubleClickLink(index);
    } else {
        // On an empty place: Add Node, the new node there
        openAddNode(point - NodeMetrics::HEADER_CENTRE, QString(),
                    event->globalPosition().toPoint());
    }
}

void MindMapView::doubleClickNode(const QString& id, const QPointF& point) {
    const NodeBox* box = m_scene->box(id);
    if (!box->header.contains(point)) {
        emit nodeWindowRequested(id);
    } else if (!onFold(*box, point)) {
        startEditing(id);
    }
}

void MindMapView::doubleClickLink(qsizetype index) {
    const std::optional<LinkRef> link = linkRefOf(index);
    if (link && link->type == LinkLine::Type::Connection) {
        startEditingLabel(link->connection);
    } else if (link && link->type == LinkLine::Type::Relation) {
        changeRelation(link->relation);
    }
}

// =============================================================================
// The menu
// =============================================================================

void MindMapView::contextMenuEvent(QContextMenuEvent* event) {
    if (isEditing() || !m_scene) {
        return;
    }
    finishAnimations();
    QPoint at = event->pos();
    m_menuPoint.reset();
    if (event->reason() == QContextMenuEvent::Mouse) {
        const QPointF point = toMap(event->pos());
        if (const QString id = m_scene->nodeAt(point); !id.isEmpty()) {
            m_link.reset();
            m_frame.clear();
            if (!m_document.selection().contains(id)) {
                m_document.select(id);
            }
        } else if (const qsizetype link = m_scene->linkAt(point, reach(LINK_REACH)); link >= 0) {
            selectLink(linkRefOf(link));
        } else if (const QString frame = m_scene->frameAt(point); !frame.isEmpty()) {
            selectFrame(frame);
        } else {
            clearSelection();
            m_menuPoint = point;
        }
    } else if (const NodeBox* box = m_scene->box(m_document.selected())) {
        at = toView(box->rect.center()).toPoint();
    } else {
        at = rect().center();
    }
    QMenu menu(this);
    fillMenu(menu);
    if (!menu.isEmpty()) {
        menu.exec(mapToGlobal(at));
    }
    m_menuPoint.reset();
}

// =============================================================================
// The cards dragged from the Navigator
// =============================================================================

void MindMapView::dragEnterEvent(QDragEnterEvent* event) {
    if (elementsOf(m_book, event->mimeData()).isEmpty()) {
        event->ignore();
        return;
    }
    m_dropping = true;
    m_dropAt = toMap(event->position()) - NodeMetrics::HEADER_CENTRE;
    event->acceptProposedAction();
    update();
}

void MindMapView::dragMoveEvent(QDragMoveEvent* event) {
    // Qt sends the moves only to the widget that took the drag when it came in
    m_dropAt = toMap(event->position()) - NodeMetrics::HEADER_CENTRE;
    event->acceptProposedAction();
    update();
}

void MindMapView::dragLeaveEvent(QDragLeaveEvent* event) {
    m_dropping = false;
    update();
    QWidget::dragLeaveEvent(event);
}

void MindMapView::dropEvent(QDropEvent* event) {
    const QStringList elements = elementsOf(m_book, event->mimeData());
    m_dropping = false;
    if (elements.isEmpty()) {
        event->ignore();
        update();
        return;
    }
    event->acceptProposedAction();
    const QPointF place = toMap(event->position()) - NodeMetrics::HEADER_CENTRE;
    setFocus(Qt::OtherFocusReason);
    addCards(elements, place);
    update();
}

}  // namespace kalahari::mindmap
