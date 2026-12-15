// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_text.h
/// @brief Export to Markdown: the text of the file, which Markdown would read as its own
///        marks, escaped; the destinations of links and the anchors of headings (not part
///        of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_MARKDOWN_TEXT_H
#define KALAHARI_EDITOR_DETAIL_MARKDOWN_TEXT_H

#include <QString>

namespace kalahari::editor::markdown {

/// @brief A text with the characters of Markdown escaped
QString escaped(const QString& text);

/// @brief The lines of a block with what would start Markdown at their starts escaped (a
///        heading, a list, a quote, a thematic break, a code block of four spaces)
QString escapedLineStarts(const QString& text);

/// @brief An address as a destination of a link: in angle brackets when it has spaces or
///        brackets
QString destination(const QString& address);

/// @brief The anchor GitHub gives a heading: its letters, digits, hyphens and underscores in
///        lower case, its spaces hyphens
QString headingSlug(const QString& text);

}  // namespace kalahari::editor::markdown

#endif  // KALAHARI_EDITOR_DETAIL_MARKDOWN_TEXT_H
