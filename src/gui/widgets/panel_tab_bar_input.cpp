// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file panel_tab_bar_input.cpp
/// @brief The tabs of panels docked one over another: the mouse and the keys, dragging a tab
///        to another place

#include "kalahari/gui/widgets/panel_tab_bar.h"

#include "kalahari/gui/widgets/detail/panel_tab_bar_internal.h"

#include <QApplication>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPoint>
#include <QRect>
#include <QToolTip>

#include <algorithm>

namespace kalahari::gui {

using panel_tab_bar::MARK;

void PanelTabBar::setHover(int index, int close) {
    if (index == m_hover && close == m_hoverClose) {
        return;
    }
    m_hover = index;
    m_hoverClose = close;
    update();
}

void PanelTabBar::cancelDrag() {
    m_pressed = -1;
    m_pressedClose = -1;
    m_pressedKey = nullptr;
    m_dragging = false;
    m_dropGap = -1;
    m_dropLine = QRect();
}

void PanelTabBar::updateDrop(const QPoint& pos) {
    m_dropGap = -1;
    m_dropLine = QRect();
    if (m_placed.isEmpty() || !rect().contains(pos)) {
        update();
        return;
    }

    // The row at the height of the mouse, the nearest one above or below the tabs
    const int step = std::max(1, tabHeight() + spacing());
    const int row = std::clamp((pos.y() - marginY() + (spacing() / 2)) / step, 0, rowCount() - 1);
    int gap = -1;
    int last = -1;
    for (int i = 0; i < m_placed.size(); ++i) {
        if (m_placed.at(i).row != row) {
            continue;
        }
        if (pos.x() < m_placed.at(i).rect.center().x()) {
            gap = i;
            break;
        }
        last = i;
    }

    // Before tab gap, or after the last tab of the row
    QRect line;
    if (gap >= 0) {
        const QRect tab = m_placed.at(gap).rect;
        line = QRect(tab.left() - (spacing() / 2) - 1, tab.top(), MARK, tab.height());
    } else {
        const QRect tab = m_placed.at(last).rect;
        line = QRect(tab.right() + (spacing() / 2), tab.top(), MARK, tab.height());
        gap = last + 1;
    }

    // Dropped next to itself the tab stays where it is
    if (gap != m_pressed && gap != m_pressed + 1) {
        m_dropGap = gap;
        m_dropLine = line;
    }
    update();
}

void PanelTabBar::mousePressEvent(QMouseEvent* event) {
    // The tabs are no handle to float or move the panel by
    event->accept();
    if (event->button() != Qt::LeftButton) {
        return;
    }
    cancelDrag();
    m_pressPos = event->position().toPoint();
    // A close button closes its tab when the button goes up over it, as Qt's
    m_pressedClose = closeAt(m_pressPos);
    if (m_pressedClose >= 0) {
        update();
        return;
    }
    m_pressed = tabAt(m_pressPos);
    m_pressedKey = m_pressed >= 0 ? m_tabs.at(m_pressed).key : nullptr;
    update();
}

void PanelTabBar::mouseMoveEvent(QMouseEvent* event) {
    event->accept();
    const QPoint pos = event->position().toPoint();
    if (m_pressedClose >= 0) {
        setHover(tabAt(pos), closeAt(pos) == m_pressedClose ? m_pressedClose : -1);
        return;
    }
    if (m_pressed < 0 || !(event->buttons() & Qt::LeftButton)) {
        setHover(tabAt(pos), closeAt(pos));
        return;
    }
    if (!m_dragging && count() > 1 &&
        (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        m_dragging = true;
        QToolTip::hideText();
    }
    if (m_dragging) {
        updateDrop(pos);
    }
}

void PanelTabBar::mouseReleaseEvent(QMouseEvent* event) {
    event->accept();
    if (event->button() != Qt::LeftButton) {
        return;
    }
    const QPoint pos = event->position().toPoint();
    const int pressed = m_pressed;
    const int pressedClose = m_pressedClose;
    const bool dragged = m_dragging;
    const int gap = m_dropGap;
    cancelDrag();
    setHover(tabAt(pos), closeAt(pos));
    update();
    if (pressedClose >= 0) {
        if (closeAt(pos) == pressedClose) {
            emit tabCloseRequested(pressedClose);
        }
        return;
    }
    if (pressed < 0) {
        return;
    }
    if (dragged) {
        if (gap >= 0) {
            emit tabMoveRequested(pressed, gap > pressed ? gap - 1 : gap);
        }
        return;
    }
    if (tabAt(pos) == pressed) {
        if (pressed != m_current) {
            emit tabChosen(pressed);
        }
        emit tabClicked(pressed);
    }
}

void PanelTabBar::mouseDoubleClickEvent(QMouseEvent* event) {
    // Not the panel's title bar: a double click does not float the panel
    event->accept();
}

void PanelTabBar::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    setHover(-1, -1);
}

void PanelTabBar::keyPressEvent(QKeyEvent* event) {
    // Alt with an arrow is not a move between the tabs (Alt+Down lists the tabs in the middle
    // of the window: CentralTabs)
    if (event->modifiers().testFlag(Qt::AltModifier)) {
        QWidget::keyPressEvent(event);
        return;
    }
    int next = -1;
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Up:
        next = m_current - 1;
        break;
    case Qt::Key_Right:
    case Qt::Key_Down:
        next = m_current + 1;
        break;
    case Qt::Key_Home:
        next = 0;
        break;
    case Qt::Key_End:
        next = count() - 1;
        break;
    case Qt::Key_Escape:
        if (m_dragging) {
            cancelDrag();
            update();
            event->accept();
            return;
        }
        QWidget::keyPressEvent(event);
        return;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
    if (next >= 0 && next < count() && next != m_current) {
        emit tabChosen(next);
    }
}

void PanelTabBar::focusInEvent(QFocusEvent* event) {
    QWidget::focusInEvent(event);
    update();
}

void PanelTabBar::focusOutEvent(QFocusEvent* event) {
    QWidget::focusOutEvent(event);
    update();
}

} // namespace kalahari::gui
