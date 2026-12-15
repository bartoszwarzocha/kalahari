// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_kml_internal.h
/// @brief The parts of the KML of an imported text the book_import_kml sources share (not
///        part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_BOOK_IMPORT_KML_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_BOOK_IMPORT_KML_INTERNAL_H

#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/book_import.h>

#include <QChar>
#include <QString>

#include <utility>
#include <vector>

namespace kalahari::editor::import_kml {

/// @brief The deepest level of a heading of KML
inline constexpr int KML_HEADING_LEVELS = 3;

/// @brief An attribute of KML with a leading space
QString attribute(const QString& name, const QString& value);

// -----------------------------------------------------------------------------
// Cleanups (book_import_cleanups.cpp)
// -----------------------------------------------------------------------------

/// @brief Whether a character is white space at the start of a paragraph
bool isLeadingSpace(QChar ch);

/// @brief Whether a paragraph has nothing in it but white space
bool isEmptyParagraph(const ImportBlock& block);

/// @brief Whether a paragraph is a mark of a scene break alone: "* * *", "***", "#", "⁂", "❦"
///        or the short line the program copies ("───"), with any white space
///        ("*\u2003*\u2003*" of the export)
bool isSceneMarker(const ImportBlock& block);

/// @brief The runs without the white space at their start
void removeLeadingSpaces(std::vector<ImportRun>& runs);

/// @brief The runs with each run of spaces one space
void removeDoubleSpaces(std::vector<ImportRun>& runs);

/// @brief What autocorrect changes in an imported text: only the typography
AutoCorrectOptions typographyOptions(AutoCorrectOptions options);

/// @brief The runs with the quotation marks, apostrophes, dashes and ellipses autocorrect
///        makes, as if the paragraph were typed; the double quotation marks of another
///        language (“…”) become those of the book's
std::vector<ImportRun> withTypography(const std::vector<ImportRun>& runs,
                                      const AutoCorrectOptions& options,
                                      const QuoteMarks& marks);

// -----------------------------------------------------------------------------
// Formats (book_import_kml_formats.cpp)
// -----------------------------------------------------------------------------

/// @brief The runs with the neighbouring text of one format, link and annotations as one
std::vector<ImportRun> merged(const std::vector<ImportRun>& runs);

/// @brief The format of a run the text keeps: emphasis only for the styles alone, and in a
///        note
ImportCharFormat keptFormat(const ImportCharFormat& format, ImportFormatting formatting,
                            bool inNote);

/// @brief The elements of a format: the opening ones in their order, the closing ones
std::pair<QString, QString> formatElements(const ImportCharFormat& format);

/// @brief The attributes of a paragraph: its style, its alignment and its own formatting
/// @param item A list item: the indents are those of the list's level
QString paragraphAttributes(const ImportBlock& block, bool item,
                            const ImportKmlOptions& options);

}  // namespace kalahari::editor::import_kml

#endif  // KALAHARI_EDITOR_DETAIL_BOOK_IMPORT_KML_INTERNAL_H
