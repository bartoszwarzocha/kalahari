// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_keys.cpp
/// @brief The map of nodes and the keys: which keys the map takes before the commands of the
/// window, and what each of them does

#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include <QEvent>
#include <QKeyEvent>

namespace kalahari::mindmap {

namespace {

/// The modifiers of @p event without the keypad's: a key of the keypad acts as the same key
Qt::KeyboardModifiers modifiersOf(const QInputEvent& event) {
    Qt::KeyboardModifiers modifiers = event.modifiers();
    modifiers.setFlag(Qt::KeypadModifier, false);
    return modifiers;
}

}  // namespace

bool MindMapView::ownKey(const QKeyEvent& key) {
    const Qt::KeyboardModifiers modifiers = modifiersOf(key);
    const int code = key.key();
    const bool plain = modifiers == Qt::NoModifier;
    const bool shift = modifiers == Qt::ShiftModifier;
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    const bool alt = modifiers == Qt::AltModifier;
    const bool enter = code == Qt::Key_Return || code == Qt::Key_Enter;
    const bool arrow = code == Qt::Key_Left || code == Qt::Key_Right || code == Qt::Key_Up ||
                       code == Qt::Key_Down;
    if (plain) {
        return enter || arrow || code == Qt::Key_Delete || code == Qt::Key_Backspace ||
               code == Qt::Key_F2 || code == Qt::Key_Insert || code == Qt::Key_Home ||
               code == Qt::Key_Escape || code == Qt::Key_Tab || code == Qt::Key_H;
    }
    if (shift) {
        return enter || code == Qt::Key_A || code == Qt::Key_Backtab;
    }
    if (control) {
        return enter || arrow || code == Qt::Key_Z || code == Qt::Key_Y || code == Qt::Key_C ||
               code == Qt::Key_V || code == Qt::Key_A || code == Qt::Key_J ||
               code == Qt::Key_Plus || code == Qt::Key_Equal || code == Qt::Key_Minus ||
               code == Qt::Key_0;
    }
    return alt && enter;
}

bool MindMapView::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride && !isEditing() &&
        ownKey(*static_cast<QKeyEvent*>(event))) {
        // The keys of the map go to it before the commands of the window: Delete, Ctrl+Z...
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

void MindMapView::keyPressEvent(QKeyEvent* event) {
    if (isEditing() || !ownKey(*event)) {
        QWidget::keyPressEvent(event);
        return;
    }
    finishAnimations();
    const Qt::KeyboardModifiers modifiers = modifiersOf(*event);
    const int code = event->key();
    if (modifiers.testFlag(Qt::ControlModifier)) {
        handleControlKey(code, modifiers);
    } else if (modifiers == Qt::AltModifier) {
        if (const QString selected = m_document.selected(); !selected.isEmpty()) {
            emit nodeWindowRequested(selected);
        }
    } else if (modifiers == Qt::ShiftModifier) {
        handleShiftKey(code);
    } else {
        handlePlainKey(code);
    }
    event->accept();
}

void MindMapView::handleControlKey(int code, Qt::KeyboardModifiers modifiers) {
    const double step = NodeMetrics::GRID;
    switch (code) {
    case Qt::Key_Z:
        tellUndone(modifiers.testFlag(Qt::ShiftModifier));
        break;
    case Qt::Key_Y:
        tellUndone(true);
        break;
    case Qt::Key_C:
        copySelected();
        break;
    case Qt::Key_V:
        paste();
        break;
    case Qt::Key_A:
        m_link.reset();
        m_frame.clear();
        m_document.setSelection(m_document.map().nodeIds());
        break;
    case Qt::Key_J:
        frameSelected();
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        zoomBy(1);
        break;
    case Qt::Key_Minus:
        zoomBy(-1);
        break;
    case Qt::Key_0:
        resetZoom();
        break;
    case Qt::Key_Left:
        moveSelectedBy(QPointF(-step, 0.0));
        break;
    case Qt::Key_Right:
        moveSelectedBy(QPointF(step, 0.0));
        break;
    case Qt::Key_Up:
        moveSelectedBy(QPointF(0.0, -step));
        break;
    case Qt::Key_Down:
        moveSelectedBy(QPointF(0.0, step));
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        openSelected();
        break;
    default:
        break;
    }
}

void MindMapView::handleShiftKey(int code) {
    const QString selected = m_document.selected();
    if (code == Qt::Key_Return || code == Qt::Key_Enter) {
        addBelow(true);
    } else if (code == Qt::Key_A) {
        openAddNode();
    } else if (code == Qt::Key_Backtab && !selected.isEmpty()) {
        if (const QString parent = m_document.map().parentOf(selected); !parent.isEmpty()) {
            m_document.select(parent);
        }
    }
}

void MindMapView::handlePlainKey(int code) {
    switch (code) {
    case Qt::Key_Tab:
    case Qt::Key_Insert:
        addBranch();
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        addBelow(false);
        break;
    case Qt::Key_F2:
        startEditingSelected();
        break;
    case Qt::Key_H:
        foldSelected();
        break;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        removeSelected();
        break;
    case Qt::Key_Home:
        showAll();
        break;
    case Qt::Key_Escape:
        if (m_drag != Drag::None) {
            m_drag = Drag::None;
            m_linkStart.reset();
            m_linkTarget.reset();
            refresh();
        } else {
            clearSelection();
        }
        break;
    case Qt::Key_Left:
        selectToward(-1, 0);
        break;
    case Qt::Key_Right:
        selectToward(1, 0);
        break;
    case Qt::Key_Up:
        selectToward(0, -1);
        break;
    case Qt::Key_Down:
        selectToward(0, 1);
        break;
    default:
        break;
    }
}

void MindMapView::startEditingSelected() {
    if (m_link && m_link->type == LinkLine::Type::Connection) {
        startEditingLabel(m_link->connection);
    } else if (!m_frame.isEmpty()) {
        startEditingFrame(m_frame);
    } else if (const QString selected = m_document.selected(); !selected.isEmpty()) {
        startEditing(selected);
    }
}

void MindMapView::selectToward(int dx, int dy) {
    const QString selected = m_document.selected();
    if (selected.isEmpty()) {
        // The main topic, or the first node a map of relations draws
        if (m_document.map().showsRoot()) {
            m_document.select(m_document.map().root());
        } else if (m_scene && !m_scene->nodes().isEmpty()) {
            m_document.select(m_scene->nodes().constFirst().id);
        }
        return;
    }
    if (const QString next = m_scene ? m_scene->nodeToward(selected, dx, dy) : QString();
        !next.isEmpty()) {
        m_document.select(next);
    }
}

}  // namespace kalahari::mindmap
