// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator_internal.h
/// @brief What the source files of NavigatorCoordinator share (not part of its API): the
///        messages about the materials and the lists in messages

#ifndef KALAHARI_GUI_DETAIL_NAVIGATOR_COORDINATOR_INTERNAL_H
#define KALAHARI_GUI_DETAIL_NAVIGATOR_COORDINATOR_INTERNAL_H

#include <QString>
#include <QStringList>

namespace kalahari::gui::navigator {

/// @brief How long the status bar says what was added or downloaded for the materials
inline constexpr int MATERIALS_MESSAGE_MS = 6000;

/// @brief @p lines one a line, for a message; several are indented, as a list
///        (navigator_coordinator_deleting.cpp)
[[nodiscard]] QString listLines(const QStringList& lines);

}  // namespace kalahari::gui::navigator

#endif  // KALAHARI_GUI_DETAIL_NAVIGATOR_COORDINATOR_INTERNAL_H
