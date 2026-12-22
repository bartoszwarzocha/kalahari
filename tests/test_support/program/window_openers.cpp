// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_openers.cpp
/// @brief The ways the writer opens a window or a menu from a window

#include "kalahari_tests/program/window_openers.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"

#include <catch2/catch_test_macros.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QModelIndex>
#include <QModelIndexList>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>

#include <algorithm>

namespace kalahari::test {

namespace {

/// The items of a list that get their context menu: a longer list repeats the kinds of its
/// items (the characters of a font, the words of a dictionary)
constexpr int MOST_ITEMS = 64;

/// Whether @p text says that its button or item opens a window: it ends with an ellipsis
bool opensWindow(const QString& text) {
    const QString trimmed = text.trimmed();
    return trimmed.endsWith(QStringLiteral("...")) || trimmed.endsWith(QChar(0x2026));
}

/// The text of menu item @p action as the writer reads it: without the "&" of its access key,
/// which the program may give another letter as the items around it change, and without the
/// keys shown after it
QString itemText(const QAction& action) {
    return withoutAccessKey(action.text().section(QLatin1Char('\t'), 0, 0));
}

/// The menu of @p button, if it has one
QMenu* menuOf(const QAbstractButton& button) {
    if (const auto* push = qobject_cast<const QPushButton*>(&button)) {
        return push->menu();
    }
    if (const auto* tool = qobject_cast<const QToolButton*>(&button)) {
        const QAction* action = tool->defaultAction();
        return tool->menu() != nullptr ? tool->menu()
                                       : (action != nullptr ? action->menu() : nullptr);
    }
    return nullptr;
}

/// The menu of @p button shown, as a click on the button or its arrow shows it
void showMenuOf(QAbstractButton* button) {
    if (auto* push = qobject_cast<QPushButton*>(button)) {
        push->showMenu();
    } else if (auto* tool = qobject_cast<QToolButton*>(button)) {
        tool->showMenu();
    }
}

/// The context menu of @p widget asked for at @p at, by the mouse or the menu key, as the
/// writer asks for it: in the window in front, from the widget the keys go to (a window
/// that another closed gave the front back to stays behind otherwise; a popup, as a menu,
/// is in front while it shows)
void askForMenu(QWidget& widget, const QPoint& at, QContextMenuEvent::Reason reason) {
    const QWidget* window = widget.window();
    if (window->windowType() != Qt::Popup) {
        widget.activateWindow();
        CHECK(waitUntil([window] { return QApplication::activeWindow() == window; }));
    }
    if (widget.focusPolicy() != Qt::NoFocus) {
        widget.setFocus(Qt::OtherFocusReason);
    }
    QContextMenuEvent event(reason, at, widget.mapToGlobal(at));
    QCoreApplication::sendEvent(&widget, &event);
}

/// The openers of the buttons of @p window
void addButtons(QWidget& window, QList<Opener>& openers) {
    for (QWidget* widget : shownWidgets(window)) {
        auto* button = qobject_cast<QAbstractButton*>(widget);
        if (button == nullptr || !button->isEnabled()) {
            continue;
        }
        // A button whose text changes with what it does (Add Quote..., Add Clipping...)
        // opens another window with each text
        const QString name = describe(*button);
        const QString key = QStringLiteral("%1/%2/%3")
                                .arg(classOf(window), pathOf(*button, window), name);
        const QPointer<QAbstractButton> press(button);
        if (menuOf(*button) != nullptr) {
            openers << Opener{.name = name,
                              .key = key,
                              .from = key,
                              .open = [press]() { showMenuOf(press.data()); }};
        } else if (opensWindow(shownText(*button))) {
            openers << Opener{.name = shownText(*button),
                              .key = key,
                              .from = key,
                              .open = [press]() {
                                  if (!press.isNull()) {
                                      press->click();
                                  }
                              }};
        }
    }
}

/// The way to @p item from @p root: the texts of the items it is in and its own
QStringList wayTo(const QModelIndex& item, const QModelIndex& root) {
    QStringList way;
    for (QModelIndex each = item; each.isValid() && each != root; each = each.parent()) {
        way.prepend(each.data().toString());
    }
    return way;
}

/// The item at @p way (wayTo()) from @p root of @p model, if it has one: found anew when it
/// is wanted, as a list may be filled anew after a window it opened
QModelIndex itemAt(const QAbstractItemModel& model, const QModelIndex& root,
                   const QStringList& way) {
    QModelIndex item = root;
    for (const QString& text : way) {
        const QModelIndexList found =
            model.match(model.index(0, 0, item), Qt::DisplayRole, text, 1, Qt::MatchExactly);
        if (found.isEmpty()) {
            return {};
        }
        item = found.first();
    }
    return item;
}

/// The ways to the items of @p view, each before the items in it, at most MOST_ITEMS
QList<QStringList> itemsOf(const QAbstractItemView& view) {
    QList<QStringList> items;
    QList<QModelIndex> left{view.rootIndex()};
    const QAbstractItemModel* model = view.model();
    while (model != nullptr && !left.isEmpty() && items.size() < MOST_ITEMS) {
        const QModelIndex parent = left.takeLast();
        for (int row = model->rowCount(parent) - 1; row >= 0; --row) {
            left << model->index(row, 0, parent);
        }
        if (parent != view.rootIndex()) {
            items << wayTo(parent, view.rootIndex());
        }
    }
    return items;
}

/// The context menu of the item at @p way of @p list, as a click with the right button on it
/// asks for it
void askForItemMenu(QAbstractItemView& list, const QStringList& way) {
    const QModelIndex item = itemAt(*list.model(), list.rootIndex(), way);
    if (!item.isValid()) {
        return;
    }
    list.scrollTo(item);
    list.setCurrentIndex(item);
    askForMenu(*list.viewport(), list.visualRect(item).center(), QContextMenuEvent::Mouse);
}

/// The openers of the context menus of the items of the lists of @p window
void addItemMenus(QWidget& window, QList<Opener>& openers) {
    for (QWidget* widget : shownWidgets(window)) {
        auto* view = qobject_cast<QAbstractItemView*>(widget);
        // A header names the columns of its list: its sections are no items
        if (view == nullptr || !view->isEnabled() || qobject_cast<QHeaderView*>(view) != nullptr) {
            continue;
        }
        const QPointer<QAbstractItemView> list(view);
        for (const QStringList& item : itemsOf(*view)) {
            const QString text = steady(item.join(QStringLiteral(" / ")));
            const QString from = classOf(window) + QLatin1Char('/') + pathOf(*view, window);
            const QString name = QStringLiteral("menu at \"%1\" in %2").arg(text, describe(*view));
            openers << Opener{.name = name,
                              .key = from + QStringLiteral("/menu at ") + text,
                              .from = from,
                              .open = [list, item]() {
                                  if (!list.isNull()) {
                                      askForItemMenu(*list, item);
                                  }
                              }};
        }
    }
}

/// Whether @p widget is a view of the program that may have a context menu of its own: a
/// widget of the program, or one whose menu the program gives
bool mayHaveMenu(const QWidget& widget) {
    return widget.isEnabled() && qobject_cast<const QAbstractItemView*>(&widget) == nullptr &&
           widget.contextMenuPolicy() != Qt::NoContextMenu &&
           (classOf(widget).startsWith(QStringLiteral("kalahari::")) ||
            widget.contextMenuPolicy() == Qt::CustomContextMenu);
}

/// The openers of the context menus of the views of the program in @p window
void addViewMenus(QWidget& window, QList<Opener>& openers) {
    for (QWidget* widget : shownWidgets(window)) {
        if (!mayHaveMenu(*widget)) {
            continue;
        }
        const QPointer<QWidget> view(widget);
        const QString name = describe(*widget);
        const QString key = classOf(window) + QLatin1Char('/') + pathOf(*widget, window);
        openers << Opener{.name = QStringLiteral("menu key in ") + name,
                          .key = key + QStringLiteral("/menu key"),
                          .from = key,
                          .open = [view]() {
                              if (!view.isNull()) {
                                  pressMenuKey(*view);
                              }
                          }};
        openers << Opener{.name = QStringLiteral("menu in the middle of ") + name,
                          .key = key + QStringLiteral("/menu"),
                          .from = key,
                          .open = [view]() {
                              if (!view.isNull()) {
                                  askForMenu(*view, view->rect().center(),
                                             QContextMenuEvent::Mouse);
                              }
                          }};
    }
}

/// The visible and enabled item of @p menu with @p text
QAction* itemOf(const QMenu& menu, const QString& text) {
    const QList<QAction*> actions = menu.actions();
    const auto found = std::ranges::find_if(actions, [&text](const QAction* action) {
        return action->isVisible() && action->isEnabled() && itemText(*action) == text;
    });
    return found == actions.cend() ? nullptr : *found;
}

}  // namespace

QList<Opener> openersOf(QWidget& window) {
    QList<Opener> openers;
    addButtons(window, openers);
    addItemMenus(window, openers);
    addViewMenus(window, openers);
    return openers;
}

void pressMenuKey(QWidget& widget) {
    askForMenu(widget, widget.rect().center(), QContextMenuEvent::Keyboard);
}

QStringList openingItemsOf(const QMenu& menu) {
    QStringList items;
    for (const QAction* action : menu.actions()) {
        const QString text = itemText(*action);
        const bool opens = action->menu() != nullptr || opensWindow(text);
        if (opens && action->isVisible() && action->isEnabled() && !action->isSeparator()) {
            items << text;
        }
    }
    return items;
}

QMenu* chooseIn(QMenu& menu, const QStringList& path) {
    QMenu* in = &menu;
    for (const QString& text : path) {
        QAction* item = itemOf(*in, text);
        if (item == nullptr) {
            FAIL_CHECK("The menu " << classOf(*in).toStdString() << " has no item "
                                   << text.toStdString() << " any more");
            return nullptr;
        }
        in->setActiveAction(item);
        QMenu* submenu = item->menu();
        QKeyEvent key(QEvent::KeyPress, submenu != nullptr ? Qt::Key_Right : Qt::Key_Return,
                      Qt::NoModifier);
        QCoreApplication::sendEvent(in, &key);
        in = submenu;
        if (in == nullptr) {
            return nullptr;
        }
    }
    return in;
}

}  // namespace kalahari::test
