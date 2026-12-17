// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_entry.h
/// @brief New File: a kind as the window describes it; used only by the sources of
///        NewFileDialog

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_ENTRY_H
#define KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_ENTRY_H

#include "kalahari/core/book_type_package.h"
#include "kalahari/gui/dialogs/new_file_dialog.h"

#include <QList>
#include <QString>

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui::dialogs::new_file {

/// @brief @p kind, a kind of part @p section of the book open in @p pm, as the window
///        describes it: where its elements can be (in the parts of the book and in the
///        groups of @p groups), how many the book can have, the file of a new one, the type
///        of book, and why none can be made now; the place of a new element is not set
/// @param offered The book can have more elements of the kind there
NewFileKind entryOf(const core::ProjectManager& pm, const core::KindRef& kind,
                    core::BookPlace section, bool offered, const QList<core::KindRef>& groups);

/// @brief The words of the file @p path of a new element: "chapter_004.kchapter in the folder
///        "book""
QString inFolder(const QString& path);

}  // namespace kalahari::gui::dialogs::new_file

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_ENTRY_H
