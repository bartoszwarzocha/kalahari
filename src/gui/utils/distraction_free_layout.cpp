// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file distraction_free_layout.cpp
/// @brief Implementation of the main window's layout for Distraction-Free writing

#include "kalahari/gui/utils/distraction_free_layout.h"

#include "kalahari/gui/utils/access_keys.h"

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDockWidget>
#include <QEvent>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVariant>

#include <utility>
#include <vector>

namespace kalahari::gui::utils {

namespace {

/// Marks the widgets the layout hid and the menu commands it gave to the window, so that
/// it brings back exactly those (one deleted meanwhile is simply gone)
constexpr const char* HIDDEN_PROPERTY = "kalahariDistractionFreeHidden";
constexpr const char* SHORTCUT_PROPERTY = "kalahariDistractionFreeShortcut";

/// The mouse this close to the top of the window shows the menus, and this far below them
/// hides them again
constexpr int MENUS_SHOW_DISTANCE = 3;
constexpr int MENUS_HIDE_DISTANCE = 20;

/// The commands with a shortcut in @p actions of the menus, also in their submenus, in the
/// order of the menus
QList<QAction*> shortcutActionsIn(const QList<QAction*>& actions) {
    QList<QAction*> found;
    // The commands still to look at, the next one last
    std::vector<QAction*> waiting(actions.crbegin(), actions.crend());
    while (!waiting.empty()) {
        QAction* action = waiting.back();
        waiting.pop_back();
        if (const QMenu* menu = action->menu()) {
            const QList<QAction*> inside = menu->actions();
            waiting.insert(waiting.end(), inside.crbegin(), inside.crend());
        } else if (!action->shortcuts().isEmpty()) {
            found.append(action);
        }
    }
    return found;
}

}  // namespace

DistractionFreeLayout::DistractionFreeLayout(QMainWindow* window)
    : QObject(window)
    , m_window(window)
{
}

void DistractionFreeLayout::setActive(bool active, const QList<QWidget*>& widgets, bool fullScreen) {
    if (active == m_active || m_window == nullptr) {
        return;
    }
    if (active) {
        hideParts(widgets, fullScreen);
    } else {
        showParts();
    }
    m_active = active;
    emit activeChanged(active);
}

bool DistractionFreeLayout::eventFilter(QObject* watched, QEvent* event) {
    // Every event of the program passes here while the layout is on
    switch (event->type()) {
    case QEvent::ShortcutOverride:
        noteAccessKey(watched, static_cast<QKeyEvent*>(event));
        break;
    case QEvent::KeyPress:
        if (keyPressed(watched, static_cast<QKeyEvent*>(event))) {
            return true;
        }
        break;
    case QEvent::Hide:
    case QEvent::FocusOut:
        // A menu closed, or the keys left the menus
        if (m_menusWithKeys && (watched == m_menus || qobject_cast<QMenu*>(watched) != nullptr)) {
            // Once the menu bar opened the next menu, or gave the keys back to the text
            QTimer::singleShot(0, this, &DistractionFreeLayout::endMenusWithKeys);
        }
        break;
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
        mouseMoved(watched, static_cast<QMouseEvent*>(event));
        break;
    case QEvent::Resize:
        if (watched == m_window && m_menus != nullptr && !m_menus->isHidden()) {
            placeMenus();
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void DistractionFreeLayout::noteAccessKey(const QObject* watched, const QKeyEvent* key) {
    // The widget with the keys gets it, and its parents while none of them keeps the key
    // from the shortcuts: the access key of a menu that reaches the window opens the
    // menu, as the menu bar does while it shows (the press of the key, keyPressed())
    if (m_menus == nullptr) {
        return;
    }
    m_accessKey = key->keyCombination();
    m_accessKeyOpensMenu =
        watched == m_window && m_menus->isHidden() && menuWithAccessKey(key) != nullptr;
}

bool DistractionFreeLayout::keyPressed(const QObject* watched, const QKeyEvent* key) {
    if (m_accessKeyOpensMenu) {
        m_accessKeyOpensMenu = false;
        QAction* menu = key->keyCombination() == m_accessKey ? menuWithAccessKey(key) : nullptr;
        if (menu != nullptr) {
            openMenuWithKeys(menu);
            return true;
        }
    }

    // A key no widget used goes up to the window
    if (watched == m_window && m_active && !m_endingMenuKeys && key->key() == Qt::Key_Escape &&
        key->modifiers() == Qt::NoModifier) {
        setActive(false);
        return true;
    }
    return false;
}

void DistractionFreeLayout::mouseMoved(QObject* watched, const QMouseEvent* mouse) {
    // The mouse over any widget of the window: the text, the menus at the top
    const auto* widget = qobject_cast<QWidget*>(watched);
    if (widget != nullptr && widget->window() == m_window) {
        followMouse(widget->mapTo(m_window, mouse->position()).toPoint(),
                    mouse->buttons() != Qt::NoButton);
    }
}

void DistractionFreeLayout::followMouse(const QPoint& pos, bool buttonPressed) {
    if (m_menus == nullptr) {
        return;
    }
    if (m_menus->isHidden()) {
        // Not for a selection dragged to the top (the text scrolls under it)
        if (pos.y() < MENUS_SHOW_DISTANCE && !buttonPressed) {
            showMenus();
        }
    } else if (pos.y() >= m_menus->height() + MENUS_HIDE_DISTANCE
               && QApplication::activePopupWidget() == nullptr) {
        // Away from the menus, unless one of them is open
        if (m_menus->hasFocus()) {
            // The keys still move through the menus (Esc closed one of them): a second Esc
            // ends that and gives them back to the text, without turning the layout off
            const QScopedValueRollback<bool> endingMenuKeys(m_endingMenuKeys, true);
            QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QCoreApplication::sendEvent(m_menus, &escape);
        }
        m_menus->hide();
    }
}

void DistractionFreeLayout::showMenus() {
    // The menus of the window's menu bar as they are now (Diagnostics comes and goes)
    const auto* menuBar = qobject_cast<QMenuBar*>(m_window->menuWidget());
    if (menuBar == nullptr) {
        return;
    }
    const QList<QAction*> menus = menuBar->actions();
    if (m_menus->actions() != menus) {
        const QList<QAction*> shown = m_menus->actions();
        for (QAction* action : shown) {
            m_menus->removeAction(action);
        }
        m_menus->addActions(menus);
    }
    placeMenus();
    m_menus->raise();
    m_menus->show();
}

void DistractionFreeLayout::placeMenus() {
    m_menus->setGeometry(0, 0, m_window->width(), m_menus->sizeHint().height());
}

QAction* DistractionFreeLayout::menuWithAccessKey(const QKeyEvent* event) const {
    const int key = event->key();
    const bool letterOrDigit =
        (key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9);
    const auto* menuBar = qobject_cast<QMenuBar*>(m_window->menuWidget());
    if (menuBar == nullptr || event->modifiers() != Qt::AltModifier || !letterOrDigit) {
        return nullptr;
    }
    const QChar pressed(static_cast<char16_t>(key));  // Qt::Key_A is 'A'
    const QList<QAction*> menus = menuBar->actions();
    for (QAction* menu : menus) {
        if (menu->menu() != nullptr && menu->isVisible() && menu->isEnabled() &&
            accessKeyOf(menu->text()) == pressed) {
            return menu;
        }
    }
    return nullptr;
}

void DistractionFreeLayout::openMenuWithKeys(QAction* menu) {
    showMenus();
    m_menusWithKeys = true;
    m_menus->setActiveAction(menu);
}

void DistractionFreeLayout::endMenusWithKeys() {
    if (!m_menusWithKeys || m_menus == nullptr || QApplication::activePopupWidget() != nullptr ||
        m_menus->hasFocus()) {
        return;
    }
    m_menusWithKeys = false;
    // The mouse at the top keeps them, until it goes away (followMouse())
    if (m_window->mapFromGlobal(QCursor::pos()).y() >= m_menus->height() + MENUS_HIDE_DISTANCE) {
        m_menus->hide();
    }
}

void DistractionFreeLayout::hideParts(const QList<QWidget*>& widgets, bool fullScreen) {
    m_geometry = m_window->saveGeometry();
    m_state = m_window->saveState();

    const auto hide = [](QWidget* widget) {
        if (widget != nullptr && !widget->isHidden()) {
            widget->hide();
            widget->setProperty(HIDDEN_PROPERTY, true);
        }
    };
    hide(m_window->menuWidget());
    for (QToolBar* toolbar : m_window->findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly)) {
        hide(toolbar);
    }
    for (QDockWidget* dock : m_window->findChildren<QDockWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
        hide(dock);
    }
    hide(m_window->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly));
    for (QWidget* widget : widgets) {
        hide(widget);
    }

    // The shortcuts of a menu bar work only while it shows, so the window carries its
    // commands meanwhile, and its menus show over the top of the window when the mouse
    // comes to the top edge (a native menu bar, as on macOS, does both by itself)
    auto* menuBar = qobject_cast<QMenuBar*>(m_window->menuWidget());
    if (menuBar != nullptr && !menuBar->isNativeMenuBar()) {
        carryShortcuts();

        // Not in the window's layout, so the text stays in its place under them; opaque,
        // in the color of the window behind a menu bar
        m_menus = new QMenuBar(m_window);
        m_menus->setObjectName(QStringLiteral("distractionFreeMenuBar"));
        m_menus->setNativeMenuBar(false);
        m_menus->setBackgroundRole(QPalette::Window);
        m_menus->setAutoFillBackground(true);
        m_menus->hide();
    }

    // Esc that reaches the window, and the mouse over any of its widgets (a filter on the
    // window alone would miss the mouse: each widget takes its own moves)
    QCoreApplication::instance()->installEventFilter(this);

    m_fullScreen = fullScreen && !m_window->isFullScreen();
    if (m_fullScreen) {
        m_window->showFullScreen();
    }
}

void DistractionFreeLayout::carryShortcuts() {
    auto* menuBar = qobject_cast<QMenuBar*>(m_window->menuWidget());
    if (menuBar == nullptr || menuBar->isNativeMenuBar()) {
        return;
    }
    const QList<QAction*> actions = shortcutActionsIn(menuBar->actions());
    const QList<QAction*> own = m_window->actions();
    for (QAction* action : std::as_const(actions)) {
        if (!own.contains(action)) {
            m_window->addAction(action);
            action->setProperty(SHORTCUT_PROPERTY, true);
        }
    }
}

void DistractionFreeLayout::updateShortcuts() {
    if (m_active) {
        carryShortcuts();
    }
}

void DistractionFreeLayout::showParts() {
    QCoreApplication::instance()->removeEventFilter(this);
    m_accessKeyOpensMenu = false;
    m_menusWithKeys = false;
    if (m_menus != nullptr) {
        // Deleted later: the layout may be turned off from one of its menus
        m_menus->hide();
        m_menus->deleteLater();
        m_menus = nullptr;
    }
    const QList<QAction*> actions = m_window->actions();
    for (QAction* action : actions) {
        if (action->property(SHORTCUT_PROPERTY).toBool()) {
            action->setProperty(SHORTCUT_PROPERTY, QVariant());
            m_window->removeAction(action);
        }
    }

    // The window's size and state first, then the toolbars and panels in it, with the
    // places and tabs they had; the widgets it hid show again
    if (m_fullScreen) {
        m_window->showNormal();
        m_window->restoreGeometry(m_geometry);
    }
    m_window->restoreState(m_state);
    const QList<QWidget*> widgets = m_window->findChildren<QWidget*>();
    for (QWidget* widget : widgets) {
        if (widget->property(HIDDEN_PROPERTY).toBool()) {
            widget->setProperty(HIDDEN_PROPERTY, QVariant());
            widget->show();
        }
    }
}

} // namespace kalahari::gui::utils
