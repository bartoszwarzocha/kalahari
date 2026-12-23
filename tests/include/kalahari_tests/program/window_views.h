// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_views.h
/// @brief The views of a window the writer goes through: its tabs and its pages

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_VIEWS_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_VIEWS_H

#include <QString>

#include <functional>

class QWidget;

namespace kalahari::test {

/// @brief Lay out the windows as the event loop would after a change, nothing else done
///        meanwhile: no timer and no call that waits its turn runs (another window waits
///        for its own turn)
void layOutNow();

/// @brief Let the program do what it does a moment after a change, as the writer waits: a
///        panel refreshed, the pages counted again, a message of the status bar gone. The
///        event loop runs for 2.5 s, longer than the delays of the program (the longest, of
///        the count of the pages, 1.5 s) and the messages of the Settings window in the
///        status bar (2 s)
void catchUp();

/// @brief Bring @p window to the front, as the system does when the writer clicks it: it gets
///        the keys (the tests have no system that does it when a window over it closes)
void bringToFront(QWidget& window);

/// @brief Show each view of @p window in turn and call @p look in each, with the name of the
///        view: the window as it opened (an empty name), each tab of the tabs it shows, each
///        page of a list of pages (a list beside pages that the list chooses, as the tree of
///        the Settings dialog), of a bar of tabs beside pages (the parts of the book
///        dictionary) and of a switch of pages (exclusive buttons, as Board | Outline |
///        Chronology of the plot board); the window shows as it opened after it
void forEachView(QWidget& window, const std::function<void(const QString& view)>& look);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_VIEWS_H
