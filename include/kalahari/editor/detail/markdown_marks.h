// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_marks.h
/// @brief Import of Markdown: the text marked before Qt reads it, with what Qt does not read
///        itself (footnotes, a YAML header, hard line breaks, underline) as private characters
///        (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_MARKDOWN_MARKS_H
#define KALAHARI_EDITOR_DETAIL_MARKDOWN_MARKS_H

#include <QString>

#include <vector>

namespace kalahari::editor::markdown {

/// The marks of what Qt does not read, private characters the text cannot have
inline constexpr char16_t MARK_UNDERLINE_START = 0xE000;
inline constexpr char16_t MARK_UNDERLINE_END = 0xE001;  ///< The end of an underlined text
inline constexpr char16_t MARK_LINE_BREAK = 0xE002;     ///< A line break in a paragraph
inline constexpr char16_t MARK_SCENE_BREAK = 0xE003;    ///< A scene break
inline constexpr char16_t MARK_NOTE_START = 0xE004;  ///< Followed by the note's index and MARK_NOTE_END
inline constexpr char16_t MARK_NOTE_END = 0xE005;    ///< The end of a note's index
inline constexpr char16_t LAST_MARK = 0xE00F;        ///< The last character kept for marks

/// The Markdown of the file with its marks, its YAML header and the texts of its footnotes
/// taken out
struct MarkedMarkdown {
    QString text;                ///< The Markdown with its marks
    QString title;               ///< Of the YAML header
    QString author;              ///< Of the YAML header
    QString language;            ///< Of the YAML header
    std::vector<QString> notes;  ///< The Markdown of each reference's note, in their order
    bool html = false;           ///< It has HTML the reader leaves out
};

/// The Markdown of a file (or of a note) marked for Qt
MarkedMarkdown marked(const QString& source);

}  // namespace kalahari::editor::markdown

#endif  // KALAHARI_EDITOR_DETAIL_MARKDOWN_MARKS_H
