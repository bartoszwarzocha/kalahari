// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_format_registry.h
/// @brief KML Format Registry - Single source of truth for KML tag mappings (OpenSpec #00043)
///
/// Provides centralized definitions for KML tag to QTextCharFormat mappings,
/// used by both the KML reader (KmlDocumentModel) and KmlSerializer to ensure consistency.

#ifndef KALAHARI_EDITOR_KML_FORMAT_REGISTRY_H
#define KALAHARI_EDITOR_KML_FORMAT_REGISTRY_H

#include <QString>
#include <QStringList>
#include <QTextCharFormat>
#include <QVariantMap>
#include <QVector>
#include <QXmlStreamAttributes>

namespace kalahari::editor {

/// @brief Custom property IDs for KML metadata in QTextCharFormat
///
/// These properties allow storing KML-specific data (annotations, references, etc.)
/// inline with the text formatting, enabling round-trip serialization.
/// Property IDs start at QTextFormat::UserProperty + 100 to avoid conflicts.
enum KmlPropertyId {
    /// @brief Annotations (comments, TODOs, notes) anchored to the text: an AnnotationList
    /// (see annotation.h)
    KmlPropAnnotations = QTextFormat::UserProperty + 100,

    /// @brief Character reference (link to Character entity)
    KmlPropCharRef = QTextFormat::UserProperty + 103,

    /// @brief Location reference (link to Location entity)
    KmlPropLocRef = QTextFormat::UserProperty + 104,

    /// @brief Letter spacing of the text (<span spacing>): points (double), more than 0
    /// expanded, less condensed; the layout shows it as Qt's absolute letter spacing
    KmlPropLetterSpacing = QTextFormat::UserProperty + 105,

    /// @brief Points of the template of a text for publishers the text is linked to
    /// (<points ids>, see text_points.h)
    KmlPropTemplatePoints = QTextFormat::UserProperty + 106,
};

/// @brief The narrowest letter spacing accepted, in points
inline constexpr qreal MIN_LETTER_SPACING = -20.0;
/// @brief The widest letter spacing accepted, in points
inline constexpr qreal MAX_LETTER_SPACING = 100.0;

/// @brief Metadata tag definition
struct MetadataTagDef {
    QString tagName;              ///< Tag name in KML (e.g., "charref", "locref")
    KmlPropertyId propertyId;     ///< QTextFormat property ID
    QStringList knownAttributes;  ///< Known attributes for this tag
};

/// @brief KML Format Registry - centralized tag/format mappings
///
/// This namespace provides functions for converting between KML tags and
/// QTextCharFormat properties. Both the KML reader and KmlSerializer should use
/// these functions to ensure consistent behavior.
namespace KmlFormatRegistry {

// =============================================================================
// Formatting Tags
// =============================================================================

/// @brief Check if tag is a known formatting tag
/// @param tag The tag name (e.g., "b", "bold", "strong", "i", "italic", etc.)
/// @return true if tag is a recognized formatting tag
bool isFormattingTag(const QString& tag);

/// @brief Apply formatting tag to a base format
/// @param tag The formatting tag name
/// @param base Base format to apply modifications to (default: empty format)
/// @return Modified format with tag's styling applied
QTextCharFormat applyTagFormat(const QString& tag,
                                const QTextCharFormat& base = QTextCharFormat());

/// @brief Get canonical tag name for a formatting tag
/// @param tag Any valid formatting tag (e.g., "bold", "strong", "b")
/// @return Canonical short form (e.g., "b", "i", "u", "s", "sub", "sup")
///         or empty string if not a formatting tag
QString canonicalFormattingTag(const QString& tag);

/// @brief Get opening tags for format properties
/// @param format The text format to serialize
/// @return Opening tags string (e.g., "<b><i>")
QString formatToOpenTags(const QTextCharFormat& format);

/// @brief Get closing tags for format properties (reverse order)
/// @param format The text format to serialize
/// @return Closing tags string in reverse order (e.g., "</i></b>")
QString formatToCloseTags(const QTextCharFormat& format);

// =============================================================================
// Metadata Tags
// =============================================================================

/// @brief Check if tag is a known metadata tag
/// @param tag The tag name (e.g., "charref", "locref")
/// @return true if tag is a recognized metadata tag
bool isMetadataTag(const QString& tag);

/// @brief Get all metadata tag definitions
/// @return Vector of all supported metadata tag definitions
const QVector<MetadataTagDef>& metadataTagDefinitions();

/// @brief Get metadata tag definition by tag name
/// @param tag The tag name
/// @return Pointer to definition, or nullptr if not found
const MetadataTagDef* getMetadataTagDef(const QString& tag);

/// @brief Get metadata tag definition by property ID
/// @param propId The KmlPropertyId
/// @return Pointer to definition, or nullptr if not found
const MetadataTagDef* getMetadataTagDefByProperty(KmlPropertyId propId);

/// @brief Read a metadata tag's XML attributes into the map stored under its property
///
/// Numeric attributes (number) become int; every other attribute is kept as a string,
/// so unknown attributes survive a load/save cycle.
/// @param attrs XML attributes of the metadata start element
/// @return Map of attribute name to value
QVariantMap readMetadataAttributes(const QXmlStreamAttributes& attrs);

/// @brief Serialize a metadata map as XML attributes, e.g. ` id="c1" resolved="true"`
///
/// The tag's known attributes come first, in definition order, then any other keys.
/// Empty values are omitted; values are XML-escaped.
/// @param tag The metadata tag name
/// @param metadata Map stored under the tag's property
/// @return Attribute string, each attribute preceded by a space
QString writeMetadataAttributes(const QString& tag, const QVariantMap& metadata);

// =============================================================================
// Inline Style Attributes
// =============================================================================

/// @brief Apply inline style attributes (font, size, color, bg, caps, spacing) from XML to
///        format
///
/// caps is "small" (small capitals) or "all" (all capitals): how the letters are shown, the
/// text stays as typed; spacing is the letter spacing in points (KmlPropLetterSpacing).
/// @param attrs XML attributes from a formatting or span tag
/// @param format Character format to update (modified in place)
void applyInlineStyleAttributes(const QXmlStreamAttributes& attrs,
                                QTextCharFormat& format);

// =============================================================================
// Document Structure
// =============================================================================

/// @brief Give KML the root element the editor reads it with
///
/// Content that does not start with a <kml>, <document> or <doc> element, such as a
/// bare sequence of paragraphs, is wrapped in <kml>...</kml>.
/// @param kml KML content
/// @return Trimmed content with a single root element
QString withRootElement(const QString& kml);

/// @brief Check if an element inside a paragraph contributes its text
///
/// True for formatting tags, metadata tags, annotation anchors (<anchor>), links (<a>) and
/// text runs (<t>, <text>). The editor skips any other element inside a paragraph together with
/// everything in it.
/// @param tag The tag name
/// @return true if the element's text belongs to the paragraph
bool isInlineTextTag(const QString& tag);

// =============================================================================
// Utilities
// =============================================================================

/// @brief Escape XML special characters
/// @param text Input text
/// @return Text with &, <, >, ", ' escaped to XML entities
QString escapeXml(const QString& text);

/// @brief Escape the value of an attribute: as escapeXml(), with the ends of lines and the
///        tabs as character references, which a reader keeps (it reads a line end in an
///        attribute as a space)
QString escapeXmlAttribute(const QString& text);

/// @brief Whether XML holds a character: not a control character other than tab and line
///        breaks, not a surrogate alone, not U+FFFE or U+FFFF
bool isXmlCharacter(char16_t code);

/// @brief Unescape XML entities
/// @param text Input text with XML entities
/// @return Text with entities converted back to characters
QString unescapeXml(const QString& text);

} // namespace KmlFormatRegistry

} // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_KML_FORMAT_REGISTRY_H
