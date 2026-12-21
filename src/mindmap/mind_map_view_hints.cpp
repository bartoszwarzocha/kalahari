// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_hints.cpp
/// @brief The line under the map of nodes: what is selected and what the keys and the mouse do
/// with it

#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_content.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

namespace kalahari::mindmap {

QString MindMapView::socketName(SocketKind kind) {
    switch (kind) {
    case SocketKind::Branch:
        //: The sockets of a node of a mind map, in a message. In Polish: gałąź
        return tr("branch");
    case SocketKind::Family:
        //: In Polish: rodzina
        return tr("family");
    case SocketKind::Relations:
        //: In Polish: relacje
        return tr("relations");
    case SocketKind::Places:
        //: In Polish: miejsca
        return tr("places");
    case SocketKind::Items:
        //: In Polish: przedmioty
        return tr("items");
    }
    return {};
}

QString MindMapView::linkHint(const LinkLine& line) {
    QString what;
    switch (line.type) {
    case LinkLine::Type::Branch:
        //: In the line under a mind map, when a branch is selected. In Polish: Gałąź.
        //: Delete ją odłącza; węzeł zostaje na mapie.
        return tr("A branch. Delete detaches it; the node stays on the map.");
    case LinkLine::Type::Connection:
        //: In Polish: połączenie
        what = tr("a connection");
        break;
    case LinkLine::Type::Relation:
        what = socketName(line.kind);
        break;
    }
    return line.label.isEmpty()
               //: In the line under a mind map; %1: "relacje", "rodzina", "połączenie".
               //: In Polish: Połączenie: %1. Delete je usuwa.
               ? tr("Link: %1. Delete removes it.").arg(what)
               //: %2: its label. In Polish: Połączenie: %1, „%2”. Delete je usuwa.
               : tr("Link: %1, “%2”. Delete removes it.").arg(what, line.label);
}

QString MindMapView::nodeHint(const NodeBox& box, const QString& id) const {
    const QString kind = box.content.kindName.toLower();
    if (!box.content.cardKind.isEmpty()) {
        //: In the line under a mind map; %1: the name of a card, %2: its kind ("postać").
        //: In Polish: %1: węzeł karty Warsztatu (%2). Gniazda w kolorach rodzajów łączą
        //: się z gniazdami tego samego koloru.
        return tr("%1: a node of a Workshop card (%2). Sockets in the colors of the kinds "
                  "join with the sockets of the same color.")
            .arg(box.content.title, kind);
    }
    if (id == m_document.map().root()) {
        //: In Polish: %1: główny temat. Tab dodaje gałąź po prawej, Shift+A – węzeł
        //: dowolnego rodzaju.
        return tr("%1: the main topic. Tab adds a branch on the right, Shift+A – a node of "
                  "any kind.")
            .arg(box.content.title);
    }
    //: %2: its kind ("pomysł"). In Polish: %1: %2. Tab dodaje gałąź po prawej, Enter –
    //: węzeł poniżej.
    return tr("%1: %2. Tab adds a branch on the right, Enter – a node below.")
        .arg(box.content.title, kind);
}

QString MindMapView::hint() const {
    if (m_link && m_scene != nullptr) {
        const qsizetype index = linkIndexOf(*m_link);
        if (index >= 0) {
            return linkHint(m_scene->links().at(index));
        }
    }
    if (!m_frame.isEmpty()) {
        //: In the line under a mind map, when a frame is selected. In Polish: Ramka. Jej tytuł
        //: przeciąga ją razem z węzłami; Delete usuwa ramkę, węzły zostają.
        return tr("A frame. Its title drags it with its nodes; Delete removes the frame, the "
                  "nodes stay.");
    }
    const QString id = m_document.selected();
    const NodeBox* box = m_scene != nullptr && !id.isEmpty() ? m_scene->box(id) : nullptr;
    if (box != nullptr && m_document.selection().size() == 1) {
        return nodeHint(*box, id);
    }
    if (m_document.selection().size() > 1) {
        //: In the line under a mind map. In Polish: Wybrane węzły: %n. Przeciągnięcie przesuwa
        //: je razem; Ctrl+J otacza je ramką.
        return tr("Selected nodes: %n. Dragging moves them together; Ctrl+J puts a frame around "
                  "them.",
                  nullptr, static_cast<int>(m_document.selection().size()));
    }
    //: In the line under a mind map, when nothing is selected. In Polish: Przeciągnij od gniazda
    //: do gniazda, aby połączyć. Kółko myszy powiększa, przeciągnięcie tła przesuwa mapę.
    return tr("Drag from socket to socket to connect. The mouse wheel zooms, dragging the "
              "background moves the map.");
}

}  // namespace kalahari::mindmap
