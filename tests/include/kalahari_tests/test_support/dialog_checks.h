// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file dialog_checks.h
/// @brief Checks of the windows of the tests: the keys of their tabs and sections, their size
///        on a small screen, the font of another system, the windows in Polish

#ifndef KALAHARI_TESTS_TEST_SUPPORT_DIALOG_CHECKS_H
#define KALAHARI_TESTS_TEST_SUPPORT_DIALOG_CHECKS_H

#include "kalahari_tests/polish.h"

#include <QFont>
#include <QSize>
#include <QString>

class QTabWidget;
class QWidget;

namespace kalahari::test {

/// @brief The page of the tabs that has @p widget; null for a widget outside the tabs
const QWidget* tabPageOf(const QWidget* widget);

/// @brief Whether @p widget shows on its tab, whichever tab is in front
bool onItsTab(const QWidget* widget);

/// @brief Whether a label of @p window has the text @p text, shown or hidden
bool hasLabel(const QWidget& window, const QString& text);

/// @brief Whether @p window shows a label with the text @p text, also while the window itself
///        is still hidden
bool showsLabel(const QWidget& window, const QString& text);

/// @brief Whether @p window shows a label whose text holds @p part, also while the window
///        itself is still hidden
bool showsLabelWith(const QWidget& window, const QString& part);

/// @brief The texts with the same access key, or with a key that is not a Latin letter or
///        digit (Alt does not reach "ś"), on any tab of @p tabs in front: the titles of the
///        tabs shown, and the labels of the fields, the buttons and the groups that show on
///        that tab or outside the tabs; empty when each key is the only one
QString keyProblems(const QWidget& dialog, const QTabWidget& tabs);

/// @brief The texts with the same access key, or with a key that is not a Latin letter or
///        digit, in a window of sections (gui::CollapsibleSection): the headers and what is
///        outside the sections with each other and with the fields of each section; empty
///        when each key is the only one. The fields of two sections may share a key, as
///        Alt and the key go from one to the other
QString sectionKeyProblems(const QWidget& dialog);

/// @brief The texts with the same access key, or with a key that is not a Latin letter or
///        digit, among the labels of the fields, the buttons, the groups and the tabs of
///        @p window that show now; empty when each key is the only one
QString shownKeyProblems(const QWidget& window);

/// @brief The room a window has on the smallest screen it has to fit: on Windows and Linux
///        1366x768 at 150%, 911 pixels wide and 460 high. A Mac has no such scaling: its
///        smallest screen is 1366x768 at 100% (the 11-inch MacBook Air), 640 pixels high under
///        the menu bar, the title bar and the Dock, and its controls and spacing are larger
QSize smallScreen();

/// @brief The window fits a small screen whole (smallScreen()), so nothing in it scrolls
void checkFitsSmallScreen(const QWidget& dialog);

/// @brief The font of the program of @p pixels while it lives: the window fits with the font
///        of another system, whose letters are as high (Windows' Segoe UI has the lines of a
///        13 pixel font, macOS has 13 pixels)
class AppFontOfPixels {
public:
    /// @brief The font of the program @p pixels high
    explicit AppFontOfPixels(int pixels);
    /// @brief The font it had back
    ~AppFontOfPixels();
    AppFontOfPixels(const AppFontOfPixels&) = delete;
    AppFontOfPixels& operator=(const AppFontOfPixels&) = delete;
    AppFontOfPixels(AppFontOfPixels&&) = delete;
    AppFontOfPixels& operator=(AppFontOfPixels&&) = delete;

private:
    QFont m_font;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TEST_SUPPORT_DIALOG_CHECKS_H
