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

#include <QHash>
#include <QString>

#include <utility>
#include <vector>

namespace kalahari::editor::import_kml {

// -----------------------------------------------------------------------------
// Cleanups (book_import_cleanups.cpp)
// -----------------------------------------------------------------------------

/// @brief Whether a paragraph has nothing in it but white space
bool isEmptyParagraph(const ImportBlock& block);

/// @brief The book's styles of the paragraphs of an imported text and the cleanups of their
///        text the options ask for
class TextCleaner {
public:
    /// @brief The cleaner of the texts of @p document as @p options ask
    TextCleaner(const ImportDocument& document, const ImportKmlOptions& options);

    /// @brief The blocks of a text with the book's styles of their paragraphs and their text
    ///        cleaned, also in the cells of its tables; its empty paragraphs and scene marks as
    ///        the options ask
    std::vector<ImportBlock> cleaned(std::vector<ImportBlock> blocks);

    /// @brief The text of a paragraph with the book's style cleaned, the style of dialogue
    ///        for a paragraph that starts with a dash
    void cleanParagraph(ImportBlock& block) const;

private:
    /// The paragraphs of a table cleaned, with those of the tables in its cells
    void cleanTable(ImportBlock& block);
    /// The paragraphs of a cell cleaned; its tables added to @p tables to clean
    void cleanCell(ImportCell& cell, std::vector<ImportBlock*>& tables);
    /// A block that is not a table: a paragraph cleaned, of the text (@p topLevel, not of a
    /// cell) also a scene mark as a scene break
    void cleanTextBlock(ImportBlock& block, bool topLevel);
    QString bookStyleOf(const ImportBlock& block);
    [[nodiscard]] bool isCode(const QString& style) const;
    [[nodiscard]] bool isDialogue(const ImportBlock& block) const;

    const ImportDocument* m_document;   ///< Not null: the document outlives the cleaner
    const ImportKmlOptions* m_options;  ///< Not null: the options outlive the cleaner
    AutoCorrectOptions m_typography;    ///< The typography of the cleanups (cleanup.autoCorrect)
    QHash<QString, QString> m_suggested;  ///< The book's style of each style of the file
};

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
