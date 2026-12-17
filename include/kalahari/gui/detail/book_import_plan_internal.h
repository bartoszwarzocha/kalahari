// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_plan_internal.h
/// @brief What the source files of the plan of an import share (not part of its API): the
///        reading of a file of a plugin and of a project of Scrivener for readImportFile()

#ifndef KALAHARI_GUI_DETAIL_BOOK_IMPORT_PLAN_INTERNAL_H
#define KALAHARI_GUI_DETAIL_BOOK_IMPORT_PLAN_INTERNAL_H

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/scrivener_import.h"
#include "kalahari/gui/book_import_plan.h"

#include <QString>

namespace kalahari::gui::import_plan {

/// @brief Read file @p path with the plugin of the format @p plugin into @p document; false:
///        @p problem says why it could not
[[nodiscard]] bool readPluginFile(const QString& path, const QString& plugin,
                                  editor::ImportDocument* document, editor::ImportProblem* problem);

/// @brief Read the project of Scrivener @p path into @p document: its draft as @p options
///        divides it, then the snapshots of its texts and its research; @p file takes what the
///        project says of them (ImportFile::project), or why it could not be read
[[nodiscard]] bool readProject(const QString& path, const editor::ScrivenerDraftOptions& options,
                               editor::ImportDocument* document, ImportFile* file);

}  // namespace kalahari::gui::import_plan

#endif  // KALAHARI_GUI_DETAIL_BOOK_IMPORT_PLAN_INTERNAL_H
