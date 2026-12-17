// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_internal.h
/// @brief What the source files of DocumentCoordinator share (not part of its API): what an
///        editor tab shows, the file of a tab of a file outside the book, and the messages

#ifndef KALAHARI_GUI_DETAIL_DOCUMENT_COORDINATOR_INTERNAL_H
#define KALAHARI_GUI_DETAIL_DOCUMENT_COORDINATOR_INTERNAL_H

#include "kalahari/core/standalone_file.h"

#include <QList>
#include <QString>

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

class QTabWidget;

namespace kalahari::gui {
class EditorPanel;
}  // namespace kalahari::gui

namespace kalahari::gui::documents {

/// @brief How long the status bar keeps a message of a few words: a file opened or saved, the
///        book saved or closed, why a command has nothing to do
inline constexpr int SHORT_MESSAGE_MS = 2000;

/// @brief How long the status bar keeps a longer message: one with the path or the title of a
///        book, or a whole sentence
inline constexpr int LONG_MESSAGE_MS = 3000;

/// @brief How long the status bar keeps a sentence that says why a command did what it did:
///        that Save As does not save a chapter of the book on its own, that a file of the book
///        opens as its element
inline constexpr int EXPLANATION_MS = 5000;

/// @brief What an editor tab shows, which decides how it is saved
enum class EditorKind {
    ProjectChapter,  ///< Chapter of the open project (saved with the project)
    StandaloneFile,  ///< Chapter or text file outside the project, or a new one without a file
                     ///< yet (saved on its own)
    Opening          ///< A tab before it knows what it shows: nothing to save
};

/// @brief What @p editor shows, with @p book open or not
[[nodiscard]] EditorKind editorKind(const core::ProjectManager& book, const EditorPanel* editor);

/// @brief The editors of the tabs of @p tabs, in the book window and in windows of their own,
///        that show texts of @p kind, with @p book open or not
[[nodiscard]] QList<EditorPanel*> editorsOfKind(const core::ProjectManager& book, QTabWidget& tabs,
                                                EditorKind kind);

/// @brief The file of a tab of a file outside the book
[[nodiscard]] core::StandaloneFile standaloneFileOf(const EditorPanel* editor);

/// @brief Keeps @p file as the file of the tab of @p editor
void setStandaloneFile(EditorPanel* editor, const core::StandaloneFile& file);

/// @brief The key of the file of a tab of a file outside the book in the Navigator: its path,
///        or the key of a new file that has no file yet
[[nodiscard]] QString listKeyOf(const EditorPanel* editor);

/// @brief The icon of the tab of a file outside the book
[[nodiscard]] QString standaloneIconId(const QString& path);

}  // namespace kalahari::gui::documents

#endif  // KALAHARI_GUI_DETAIL_DOCUMENT_COORDINATOR_INTERNAL_H
