// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file table_dialogs_internal.h
/// @brief What the source files of the windows of the Table menu share (not part of their
///        API): the room around the text of a cell in a preview, a radio button of a group

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_TABLE_DIALOGS_INTERNAL_H
#define KALAHARI_GUI_DIALOGS_DETAIL_TABLE_DIALOGS_INTERNAL_H

class QButtonGroup;
class QRadioButton;
class QString;
class QWidget;

namespace kalahari::gui::dialogs::table_dialogs {

/// @brief The room between the lines of a cell in a preview and its text, in pixels
inline constexpr int CELL_TEXT_PADDING = 3;

/// @brief A radio button with @p text, in @p group with @p id; the text gives it its key
[[nodiscard]] QRadioButton* radio(const QString& text, QButtonGroup* group, int id,
                                  QWidget* parent);

}  // namespace kalahari::gui::dialogs::table_dialogs

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_TABLE_DIALOGS_INTERNAL_H
