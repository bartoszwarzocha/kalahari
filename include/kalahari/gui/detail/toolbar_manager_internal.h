// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_internal.h
/// @brief What the source files of ToolbarManager share (not part of its API): the rows of the
///        default layout and the toolbars that the setting of the versions changes

#ifndef KALAHARI_GUI_DETAIL_TOOLBAR_MANAGER_INTERNAL_H
#define KALAHARI_GUI_DETAIL_TOOLBAR_MANAGER_INTERNAL_H

#include "kalahari/gui/toolbar_manager.h"

#include <array>

namespace kalahari::gui::toolbars {

/// @brief The toolbar of the statistics of writing
inline constexpr const char* STATS_TOOLBAR_ID = "stats";

/// @brief The buttons of the toolbar Versions and Backups, which Quick Actions has too and
///        shows only while that toolbar does not (ToolbarManager::VERSION_BUTTONS_KEY)
inline constexpr std::array<const char*, 3> VERSIONS_TOOLBAR_COMMANDS{
    "file.saveVersion", "file.versionHistory", "tools.backupNow"};

/// @brief The first row of the default layout: Quick Actions, Versions and Backups, Edit,
///        Format, Insert
inline constexpr std::array<const char*, 5> FIRST_ROW{
    "quickActions", ToolbarManager::VERSIONS_TOOLBAR_ID, "edit", "format", "insert"};

/// @brief The second row of the default layout: Book, Styles, Views, Tools, Writing
///        Statistics, Help
inline constexpr std::array<const char*, 6> SECOND_ROW{"book",  "styles",         "views",
                                                       "tools", STATS_TOOLBAR_ID, "help"};

/// @brief The built-in toolbars out of the rows: File, hidden, and Panels, by the right edge
inline constexpr std::array<const char*, 2> APART{"file", "view"};

}  // namespace kalahari::gui::toolbars

#endif  // KALAHARI_GUI_DETAIL_TOOLBAR_MANAGER_INTERNAL_H
