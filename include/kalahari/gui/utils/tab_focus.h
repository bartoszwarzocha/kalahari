// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file tab_focus.h
/// @brief The keys go to the page in front of the tabs, also when a tab closes or is clicked;
///        Ctrl+Tab goes through pages as through tabs

#ifndef KALAHARI_GUI_UTILS_TAB_FOCUS_H
#define KALAHARI_GUI_UTILS_TAB_FOCUS_H

#include <Qt>

#include <functional>

class QTabWidget;
class QWidget;

namespace kalahari::gui::utils {

/// @brief Whether @p widget takes the keyboard focus from Tab, as its focus policy says
///
/// Qt::TabFocus, Qt::StrongFocus and Qt::WheelFocus take it; Qt::ClickFocus and Qt::NoFocus
/// do not.
/// @param widget The widget
[[nodiscard]] bool takesTabFocus(const QWidget& widget);

/// @brief Give the keyboard focus to the page in front of @p tabs, as a switch of tabs gives it
///
/// Its own field that had the focus last, else its first field that takes the focus from Tab,
/// else the page itself; the tabs themselves when they have no page. In a window behind another
/// one of the program, the field gets the focus when its window comes back.
/// @param tabs The tabs
void focusPageInFront(QTabWidget& tabs);

/// @brief Remove the tab at @p index from @p tabs, keeping the keyboard focus in the tabs
///
/// When the focus was on the page removed, Qt passes it on to the next field of the window,
/// such as the font box of a toolbar, and the keys typed next land there. Here the page now
/// in front gets it, as focusPageInFront() gives it, as in Word and LibreOffice the document
/// in front gets the keys. So it does when the tab removed was the one in front, wherever the
/// focus was, as in the Navigator: the document coming to the front gets the keys. A focus
/// elsewhere while a tab behind is closed stays there.
/// The same holds while a window of the program is in front, such as the question about
/// unsaved changes: the page in front gets the keys when the window comes back.
/// The page removed is not deleted.
/// @param tabs The tabs
/// @param index The index of the tab to remove; out of range does nothing
void removeTabKeepingFocus(QTabWidget& tabs, int index);

/// @brief Give the keyboard focus to the page of a tab clicked in @p tabs, from then on
///
/// Wherever the focus was, as in the Navigator, the page brought to the front with a click on
/// its tab gets it as focusPageInFront() gives it, as in Word and LibreOffice the document
/// brought to the front gets the keys; so does the page of the tab already in front.
/// @param tabs The tabs
void focusPageOnTabClick(QTabWidget& tabs);

/// @brief Ctrl+Tab and Ctrl+Shift+Tab in @p owner go to the next page and to the previous one,
///        as between tabs
///
/// For pages that are not the tabs of the window: a list of pages, buttons of choices, the
/// tabs of a panel. Ctrl+Backtab, as some systems send Ctrl+Shift+Tab, goes back too.
/// @param owner The widget the keys belong to
/// @param step Called with 1 for the next page, with -1 for the previous one
/// @param context Where the keys work: in the window of @p owner (Qt::WindowShortcut), or
///        in @p owner and the widgets in it (Qt::WidgetWithChildrenShortcut)
void stepPagesOnCtrlTab(QWidget& owner, const std::function<void(int)>& step,
                        Qt::ShortcutContext context = Qt::WindowShortcut);

} // namespace kalahari::gui::utils

#endif // KALAHARI_GUI_UTILS_TAB_FOCUS_H
