// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_elements.h
/// @brief The elements of a window as the writer sees them, for the checks of the tests of
///        the whole program

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_ELEMENTS_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_ELEMENTS_H

#include <QList>
#include <QString>
#include <QWidget>

#include <algorithm>

class QAction;

namespace kalahari::test {

/// @brief @p text without the "&" of its access key ("&&" is one "&")
[[nodiscard]] QString withoutAccessKey(const QString& text);

/// @brief The widgets of @p window that show now, in the order of the tree of the window;
///        none of the windows inside it (a list that opens, a menu)
[[nodiscard]] QList<QWidget*> shownWidgets(const QWidget& window);

/// @brief The widget of class @p Widget in @p window that shows now: a tool on the tab in
///        front, a panel; nullptr when none shows
template <typename Widget>
[[nodiscard]] Widget* shownChild(const QWidget& window) {
    const QList<Widget*> widgets = window.findChildren<Widget*>();
    const auto shown =
        std::ranges::find_if(widgets, [](const Widget* widget) { return widget->isVisible(); });
    return shown == widgets.cend() ? nullptr : *shown;
}

/// @brief The text that @p widget shows, as the writer reads it (without the "&" of the
///        access keys and the tags of a rich text): of a label, a button, a group, a field
///        (its placeholder when it is empty) and a list to choose from; empty for another
///        widget
[[nodiscard]] QString shownText(const QWidget& widget);

/// @brief The text of menu item @p action as the writer reads it: without the "&" of its
///        access key, which the program may give another letter as the items around it
///        change, and without the keys shown after it
[[nodiscard]] QString shownText(const QAction& action);

/// @brief The name a screen reader gives @p widget: its own name, its text, or the label
///        beside it among its siblings (QAccessibleWidget::text); empty: it has none
[[nodiscard]] QString screenReaderName(QWidget& widget);

/// @brief @p widget for the writer: its class and its text (QLabel "Size:"), else its name,
///        else its tooltip, else its place among the widgets of its kind in its parent
[[nodiscard]] QString describe(const QWidget& widget);

/// @brief @p text as it reads in every run of the tests: the folders of the tests and the
///        numbers (dates, counts) as their pattern ("#")
[[nodiscard]] QString steady(const QString& text);

/// @brief The place of @p widget in @p window, the same in each window of its class:
///        the widgets it is in, each by its class and its name
[[nodiscard]] QString pathOf(const QWidget& widget, const QWidget& window);

/// @brief Whether @p widget is in the scrolled contents of a list or a scroll area of
///        @p window, or on a tab of a bar that scrolls its tabs: it may be out of sight,
///        the writer scrolls to it
[[nodiscard]] bool scrolls(const QWidget& widget, const QWidget& window);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_ELEMENTS_H
