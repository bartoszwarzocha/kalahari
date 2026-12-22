// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_serializer.h
/// @brief KML Serializer - serializes QTextDocument back to KML (OpenSpec #00043 Phase 11.2)
///
/// KmlSerializer converts QTextDocument content to KML (Kalahari Markup Language) format.
/// This is the reverse operation of reading KML (KmlDocumentModel).
///
/// Key design principles (Phase 11 Architecture Correction):
/// - Direct QTextDocument -> KML serialization
/// - Standard formatting via QTextCharFormat (bold, italic, underline, strikethrough)
/// - Metadata (references), footnotes and annotations via QTextFormat::UserProperty
///
/// Output KML structure:
/// @code
/// <kml>
///   <annotations>
///     <annotation id="a1" kind="comment" author="Ann">Check the date.</annotation>
///   </annotations>
///   <p>Paragraph with <b>bold</b> and <i>italic</i> text.</p>
///   <p>Formula: H<sub>2</sub>O and x<sup>2</sup></p>
///   <p>Text with <anchor ref="a1">annotated</anchor> word.</p>
/// </kml>
/// @endcode

#ifndef KALAHARI_EDITOR_KML_SERIALIZER_H
#define KALAHARI_EDITOR_KML_SERIALIZER_H

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/kml_format_registry.h>  // For KmlPropertyId and format functions
#include <kalahari/editor/text_tables.h>

#include <QString>
#include <QTextCharFormat>

#include <utility>
#include <vector>

class QTextDocument;
class QTextBlock;
class QTextTable;
class QTextTableCell;

namespace kalahari::editor {

struct ListItem;

/// @brief Serializer for converting QTextDocument to KML format
///
/// Converts QTextDocument content back to KML markup. Uses QTextCharFormat
/// properties for formatting (bold, italic, etc.), metadata (references), the footnotes and
/// endnotes (text_footnotes.h) and annotations (comments, TODOs, notes: the <annotations>
/// section and the anchors).
///
/// Example usage:
/// @code
/// KmlSerializer serializer;
///
/// // Basic serialization
/// QString kml = serializer.toKml(document);
///
/// // Pretty-printed output
/// serializer.setIndented(true);
/// QString prettyKml = serializer.toKml(document);
/// @endcode
class KmlSerializer {
public:
    /// @brief Default constructor
    explicit KmlSerializer();

    /// @brief Destructor
    ~KmlSerializer() = default;

    // =========================================================================
    // Main Serialization Methods
    // =========================================================================

    /// @brief Serialize QTextDocument to KML string: its paragraphs, and its tab guides
    ///        (tab_guides.h) in the <tab-guides> section before them
    /// @param document The document to serialize
    /// @return KML markup string
    QString toKml(const QTextDocument* document) const;

    /// @brief Serialize the characters in [from, to) of a document to KML
    ///
    /// Every paragraph the range touches becomes a <p> with its block attributes and its
    /// content cut to the range. A range ending at the start of a paragraph ends with an
    /// empty <p> - the paragraph break before it is part of the range. A table becomes a
    /// <table> of the rows the range touches, its cells cut to the range, except in a range
    /// inside one cell: that is text of the cell's paragraphs. The annotations anchored in
    /// the range come first, in the <annotations> section.
    /// @param document The document to serialize
    /// @param from First document position of the range
    /// @param to Document position after the range
    /// @return KML markup string
    QString toKml(const QTextDocument* document, int from, int to) const;

    /// @brief Serialize a rectangle of cells of a table to KML: a <table> of its rows and
    ///        columns with the cells whole, the table's properties, the widths of its columns
    ///        (a hundred percent together) and the header rows among them
    /// @param cells The cells, no merged cell crossing their edges (wholeCells())
    /// @return KML markup string; empty without a table
    [[nodiscard]] QString toKml(const TableCellRange& cells) const;

    /// @brief Serialize a single block (paragraph) to KML
    /// @param block The text block to serialize
    /// @return KML paragraph content (without <p> wrapper), with the anchors of its
    ///         annotations but not the annotations themselves
    [[nodiscard]] QString blockToKml(const QTextBlock& block) const;

    // =========================================================================
    // Options
    // =========================================================================

    /// @brief Enable or disable indented (pretty-printed) output
    /// @param indented true for indented output, false for compact
    void setIndented(bool indented);

    /// @brief Check if indented output is enabled
    /// @return true if indented output is enabled
    [[nodiscard]] bool isIndented() const;

private:
    // =========================================================================
    // Internal Serialization Methods
    // =========================================================================

    /// @brief Serialize paragraph-level attributes: the alignment and the paragraph's own
    ///        formatting (indents, spacing, line spacing, breaks)
    /// @param block The text block
    /// @return Attribute string (e.g., " align=\"center\"")
    [[nodiscard]] QString serializeBlockAttributes(const QTextBlock& block) const;

    /// @brief Serialize the paragraphs from the one holding @p from to the one holding
    ///        @p to, each cut to the range [from, to), a table among them as a table
    ///        (tableToKml())
    /// @param indented Each top-level element on a line of its own, indented
    /// @param annotations Collects the annotations anchored in the content (may be null)
    QString paragraphsToKml(const QTextDocument& document, int from, int to, bool indented,
                            AnnotationList* annotations) const;

    /// @brief Serialize the paragraphs of a cell of a table (a range inside one cell, the
    ///        content of a cell) as paragraphsToKml() does: a cell holds no tables
    QString cellParagraphsToKml(const QTextDocument& document, int from, int to,
                                bool indented, AnnotationList* annotations) const;

    struct ParagraphsKml;  ///< The KML the paragraphs are written in (kml_serializer.cpp)
    void writeBlock(const QTextBlock& block, ParagraphsKml& out) const;
    void writeListItem(const QTextBlock& block, const ListItem& item, ParagraphsKml& out) const;
    void writeParagraph(const QTextBlock& block, ParagraphsKml& out) const;

    /// @brief Serialize the rows of a table the range [from, to) touches: <table> with
    ///        the widths of its columns, and the cells of each row with their paragraphs
    ///        cut to the range (an empty cell, or one outside the range, has an empty <p>)
    QString tableToKml(const QTextTable& table, int from, int to,
                       AnnotationList* annotations) const;

    /// @brief Serialize the rows and columns of a rectangle of a table's cells as
    ///        tableToKml() does, the cells cut to the range [from, to)
    QString cellsToKml(const QTextTable& table, const TableCellRange& cells, int from, int to,
                       AnnotationList* annotations) const;
    QString cellContentToKml(const QTextTable& table, const QTextTableCell& cell, int from,
                             int to, AnnotationList* annotations) const;

    /// @brief Serialize the part of a text block's inline content inside [from, to)
    /// @param block The text block to serialize
    /// @param from First document position to include
    /// @param to Document position after the last one to include
    /// @param annotations Collects the annotations anchored in the content (may be null)
    /// @return KML markup for the block content
    QString serializeBlockContent(const QTextBlock& block, int from, int to,
                                  AnnotationList* annotations) const;

    /// @brief Annotations on places inside a run: after how many characters of its text
    using RunPlaces = std::vector<std::pair<qsizetype, AnnotationList>>;

    /// @brief Serialize a run of text with its format
    /// @param text The text of the run
    /// @param format The character format of the run (with annotations on a fragment only)
    /// @param places Annotations on places inside the run, in text order
    /// @param annotations Collects the annotations anchored in the run (may be null)
    /// @return KML markup for the run
    /// @note Uses KmlFormatRegistry for format serialization
    QString serializeRun(const QString& text, const QTextCharFormat& format,
                         const RunPlaces& places, AnnotationList* annotations) const;
    [[nodiscard]] QString formattingToKml(const QTextCharFormat& format,
                                          const QString& content) const;

    /// @brief Build inline style attributes string from character format
    /// @param format The character format to extract style from
    /// @return Attribute string (e.g., " font=\"Arial\" size=\"14\"")
    [[nodiscard]] QString buildInlineStyleAttributes(const QTextCharFormat& format) const;

    // Note: formatToOpenTags and formatToCloseTags are now provided by KmlFormatRegistry

    /// @brief Check if format has metadata properties
    /// @param format The character format to check
    /// @return true if format contains any metadata property
    [[nodiscard]] bool hasMetadata(const QTextCharFormat& format) const;

    /// @brief Generate metadata opening tag with attributes
    /// @param format The character format containing metadata
    /// @return Opening metadata tag (e.g., "<comment id=\"c1\">")
    [[nodiscard]] QString metadataToOpenTag(const QTextCharFormat& format) const;

    /// @brief Generate metadata closing tag
    /// @param format The character format containing metadata
    /// @return Closing metadata tag (e.g., "</comment>")
    [[nodiscard]] QString metadataToCloseTag(const QTextCharFormat& format) const;

    // Note: escapeXml is now provided by KmlFormatRegistry::escapeXml()

    // =========================================================================
    // Members
    // =========================================================================

    bool m_indented = false;  ///< Whether to produce indented (pretty-printed) output
};

} // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_KML_SERIALIZER_H
