// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_openers.h
/// @brief The ways the writer opens a window or a menu from a window: its buttons that open
///        a window or a menu, and the context menus of its lists and of the program's views

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_OPENERS_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_OPENERS_H

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class QMenu;
class QWidget;

namespace kalahari::test {

/// A way to open a window or a menu from a window
struct Opener {
    QString name;  ///< The step of the way: "Browse...", "menu at "Chapter One""
    QString key;   ///< The same way in every window of its class
    /// What it opens from: the same for the menus of the items of one list, whose items of
    /// the same text open the same windows
    QString from;
    std::function<void()> open;  ///< Opens it, as the writer does
};

/// @brief The openers of @p window as it shows now: its buttons whose text ends with an
///        ellipsis (they open a window) or that have a menu, the context menu of each item
///        of its lists (a click with the right button), and the context menus of the views of
///        the program (the menu key, and a click with the right button in their middle)
/// @param alsoOpening The buttons, by their object names, that open a window without an
///        ellipsis in their text, as the window asks nothing ("notificationsSample")
[[nodiscard]] QList<Opener> openersOf(QWidget& window, const QStringList& alsoOpening = {});

/// @brief The menu key pressed in @p widget: the context menu of what is chosen in it
void pressMenuKey(QWidget& widget);

/// @brief The items of @p menu that open more: a window (their text ends with an ellipsis)
///        or a submenu; their texts as the writer reads them, without the access key (the
///        program may give it another letter as the items around change) and the keys
[[nodiscard]] QStringList openingItemsOf(const QMenu& menu);

/// @brief Choose @p path in @p menu as the writer does from the keyboard: each item, then
///        Right for a submenu, Enter for the last item (the menu closes and the item does its
///        work)
/// @return The submenu the path ends in, which shows; nullptr when it ends in an item; none
///         when the menu has an item of the path no more
std::optional<QMenu*> chooseIn(QMenu& menu, const QStringList& path);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_OPENERS_H
