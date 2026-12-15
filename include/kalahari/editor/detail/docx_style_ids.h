// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_style_ids.h
/// @brief The ids of the book's paragraph styles in a Word document the program exports, which
///        its import knows again (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_DOCX_STYLE_IDS_H
#define KALAHARI_EDITOR_DETAIL_DOCX_STYLE_IDS_H

#include <QString>

namespace kalahari::editor::exporting::docx {

/// @brief The id of the book's style @p bookId in Word: Word's own for Normal, the headings,
///        Quote, Caption and the footnotes, the words of the book's id in capitals for the
///        others ("chapter_title": ChapterTitle), after "Style" when they start with no letter
/// @note The export numbers an id another style has already taken ("ChapterTitle2")
[[nodiscard]] QString wordStyleId(const QString& bookId);

}  // namespace kalahari::editor::exporting::docx

#endif  // KALAHARI_EDITOR_DETAIL_DOCX_STYLE_IDS_H
