// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_serializer.cpp
/// @brief KML Serializer implementation (OpenSpec #00043 Phase 11.2)
///
/// Serializes QTextDocument content to KML (Kalahari Markup Language) format.
/// This is the reverse operation of reading KML (KmlDocumentModel).

#include <kalahari/editor/kml_serializer.h>

#include "kalahari/editor/detail/kml_list_elements.h"

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_format_registry.h>  // For KmlPropertyId enum and registry functions
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/tab_guides.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextTable>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// @brief Text as XML can hold it: escaped, without the characters XML has no place for
/// (control characters other than tab and line breaks, unpaired surrogates, U+FFFE, U+FFFF)
/// and without the object replacement character (an object is an element of its own)
QString xmlText(const QString& text)
{
    QString kept;
    kept.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        const char16_t code = ch.unicode();
        if (ch.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
            kept += ch;
            kept += text.at(++i);
        } else if (KmlFormatRegistry::isXmlCharacter(code) &&
                   code != QChar::ObjectReplacementCharacter) {
            kept += ch;
        }
    }
    return KmlFormatRegistry::escapeXml(kept);
}

/// @brief An anchor of an annotation: its start tag, or the whole tag of an empty one
QString anchorTag(const QString& id, bool empty)
{
    return QStringLiteral("<anchor ref=\"") + KmlFormatRegistry::escapeXml(id) +
           (empty ? QStringLiteral("\"/>") : QStringLiteral("\">"));
}

/// @brief Remember an annotation anchored in the serialized text (once)
void noteAnnotation(AnnotationList* annotations, const Annotation& annotation)
{
    if (annotations == nullptr) {
        return;
    }
    const bool known =
        std::ranges::any_of(std::as_const(*annotations), [&annotation](const Annotation& a) {
            return a.id == annotation.id;
        });
    if (!known) {
        annotations->append(annotation);
    }
}

/// @brief The anchors of the annotations on places among @p list, which are remembered
QString placeAnchors(const AnnotationList& list, AnnotationList* annotations)
{
    QString anchors;
    for (const Annotation& annotation : list) {
        if (annotation.point) {
            anchors += anchorTag(annotation.id, true);
            noteAnnotation(annotations, annotation);
        }
    }
    return anchors;
}

/// @brief Take the annotations on places out of a fragment's format: an annotation on a
///        place is on the character before it
/// @return The annotations taken
AnnotationList takePlaceAnnotations(QTextCharFormat& format)
{
    AnnotationList kept = annotationsOf(format);
    AnnotationList places;
    kept.removeIf([&places](const Annotation& a) {
        if (a.point) {
            places.append(a);
        }
        return a.point;
    });
    setAnnotations(format, kept);
    return places;
}

/// @brief The element of an object of the line a format is: an image, a caption's number, a
///        cross-reference, a field or a note; empty for text
QString objectElementOf(const QTextCharFormat& format)
{
    if (const std::optional<ImageProperties> image = imageOf(format)) {
        return imageKml(*image);
    }
    if (const std::optional<CaptionNumberField> number = captionNumberOf(format)) {
        return captionNumberKml(*number);
    }
    if (const std::optional<CrossReference> reference = crossReferenceOf(format)) {
        return crossReferenceKml(*reference);
    }
    if (const std::optional<TextField> field = textFieldOf(format)) {
        return textFieldKml(*field);
    }
    if (const std::optional<Footnote> note = footnoteOf(format)) {
        return noteKml(*note);
    }
    return {};
}

/// @brief Escaped text of a run: a line break in the paragraph is the element <br/>, the
///        object replacement character the element of the run's object (left out of text)
QString textPartKml(const QString& part, const QString& objectElement)
{
    QString kml = KmlFormatRegistry::escapeXml(
        objectElement.isEmpty() ? QString(part).remove(QChar::ObjectReplacementCharacter) : part);
    kml.replace(QChar(QChar::LineSeparator), QStringLiteral("<br/>"));
    if (!objectElement.isEmpty()) {
        kml.replace(QChar(QChar::ObjectReplacementCharacter), objectElement);
    }
    return kml;
}

/// @brief The KML of the text of a run, with the anchors of the annotations on places inside
///        it after their characters (which are remembered)
QString runTextKml(const QString& text, const QString& objectElement,
                   const std::vector<std::pair<qsizetype, AnnotationList>>& places,
                   AnnotationList* annotations)
{
    QString kml;
    qsizetype written = 0;
    for (const auto& [offset, placeAnnotations] : places) {
        kml += textPartKml(text.mid(written, offset - written), objectElement) +
               placeAnchors(placeAnnotations, annotations);
        written = offset;
    }
    return kml + textPartKml(text.mid(written), objectElement);
}

/// @brief An annotation of the <annotations> section
QString annotationElement(const Annotation& annotation)
{
    QString element = QStringLiteral("<annotation id=\"") +
                      KmlFormatRegistry::escapeXml(annotation.id) + QStringLiteral("\" kind=\"") +
                      annotationKindName(annotation.kind) + QLatin1Char('"');
    auto attribute = [&element](const QString& name, const QString& value) {
        element += QLatin1Char(' ') + name + QStringLiteral("=\"") + xmlText(value) +
                   QLatin1Char('"');
    };
    if (!annotation.author.isEmpty()) {
        attribute(QStringLiteral("author"), annotation.author);
    }
    if (annotation.created.isValid()) {
        attribute(QStringLiteral("created"), annotation.created.toUTC().toString(Qt::ISODate));
    }
    if (annotation.done) {
        attribute(QStringLiteral("done"), QStringLiteral("true"));
    }
    for (auto it = annotation.otherAttributes.cbegin(); it != annotation.otherAttributes.cend();
         ++it) {
        const bool known = it.key() == QStringLiteral("id") || it.key() == QStringLiteral("kind") ||
                           it.key() == QStringLiteral("author") ||
                           it.key() == QStringLiteral("done") ||
                           (it.key() == QStringLiteral("created") && annotation.created.isValid());
        if (!known) {
            attribute(it.key(), it.value());
        }
    }
    return element + QLatin1Char('>') + xmlText(annotation.text) +
           QStringLiteral("</annotation>");
}

}  // anonymous namespace

// =============================================================================
// Constructor
// =============================================================================

KmlSerializer::KmlSerializer() = default;

// =============================================================================
// Public Serialization Methods
// =============================================================================

QString KmlSerializer::toKml(const QTextDocument* document) const
{
    if (document == nullptr) {
        return {};
    }

    // The whole text, without the paragraph separator that ends the document
    QString kml = toKml(document, 0, document->characterCount() - 1);

    // and its tab guides, first: they are of the whole text (a part of it has none)
    const std::vector<double> guides = tabGuidesOf(*document);
    if (!guides.empty()) {
        const QString newline = m_indented ? QStringLiteral("\n") : QString();
        const QString indent = m_indented ? QStringLiteral("  ") : QString();
        QString section = indent + QStringLiteral("<tab-guides>") + newline;
        for (const double guide : guides) {
            section += indent + indent +
                       QStringLiteral("<guide at=\"%1\"/>").arg(QString::number(guide)) +
                       newline;
        }
        section += indent + QStringLiteral("</tab-guides>") + newline;
        kml.insert(QStringLiteral("<kml>").size() + newline.size(), section);
    }
    return kml;
}

QString KmlSerializer::toKml(const QTextDocument* document, int from, int to) const
{
    if (document == nullptr) {
        return {};
    }

    const int end = document->characterCount() - 1;
    from = std::clamp(from, 0, end);
    to = std::clamp(to, from, end);

    const QString newline = m_indented ? QStringLiteral("\n") : QString();
    const QString indent = m_indented ? QStringLiteral("  ") : QString();

    // A range inside one cell of a table is text: the paragraphs of the cell
    const QTextTable* fromTable = tableAt(*document, from);
    const bool oneCell = fromTable != nullptr && fromTable == tableAt(*document, to) &&
                         fromTable->cellAt(from) == fromTable->cellAt(to);
    AnnotationList annotations;
    const QString paragraphs =
        oneCell ? cellParagraphsToKml(*document, from, to, m_indented, &annotations)
                : paragraphsToKml(*document, from, to, m_indented, &annotations);

    // The annotations anchored in the paragraphs come first, so a reader knows them
    // when it meets their anchors
    QString result = QStringLiteral("<kml>") + newline;
    if (!annotations.isEmpty()) {
        result += indent + QStringLiteral("<annotations>") + newline;
        for (const Annotation& annotation : annotations) {
            result += indent + indent + annotationElement(annotation) + newline;
        }
        result += indent + QStringLiteral("</annotations>") + newline;
    }
    result += paragraphs;
    result += QStringLiteral("</kml>");

    return result;
}

namespace {

/// @brief The KML of a horizontal line or a break in a range of the text: an element of its
///        own (a scene break with what it says of its scene)
QString objectToKml(const QTextBlock& block, TextObject object, const QString& indent,
                    const QString& newline)
{
    QString kml = indent + QLatin1Char('<') + kmlElementOf(object);
    const SceneBreakAttributes attributes =
        sceneBreakAttributes(block.begin().fragment().charFormat());
    for (const QString& name : sceneBreakAttributeNames()) {
        if (const auto value = attributes.constFind(name); value != attributes.cend()) {
            kml += QLatin1Char(' ') + name + QStringLiteral("=\"") +
                   KmlFormatRegistry::escapeXmlAttribute(*value) + QLatin1Char('"');
        }
    }
    return kml + QStringLiteral("/>") + newline;
}

/// @brief The style attribute of a paragraph or a list item; none in the normal style
QString styleAttribute(const QString& style)
{
    if (style == QLatin1String(NORMAL_STYLE_ID)) {
        return {};
    }
    return QStringLiteral(" style=\"") + KmlFormatRegistry::escapeXml(style) + QLatin1Char('"');
}

/// @brief The number a list item shows, for an item that keeps it; the numbers of the items
///        of the document are counted once, the first time one is needed
std::optional<int> shownNumberOf(const QTextBlock& block, std::vector<int>& numbers)
{
    if (numbers.empty()) {
        numbers = listNumbers(*block.document());
    }
    const auto index = static_cast<size_t>(block.blockNumber());
    if (index < numbers.size() && numbers[index] >= 0) {
        return numbers[index];
    }
    return std::nullopt;
}

}  // anonymous namespace

/// @brief The KML paragraphsToKml() and cellParagraphsToKml() write, and what they need to
///        write it
struct KmlSerializer::ParagraphsKml {
    /// @brief Write the range [@p rangeFrom, @p rangeTo), each element of the text's level on
    ///        a line of its own, indented, when @p indented
    ParagraphsKml(int rangeFrom, int rangeTo, bool indented, AnnotationList* anchored)
        : from(rangeFrom)
        , to(rangeTo)
        , annotations(anchored)
        , indent(indented ? QStringLiteral("  ") : QString())
        , newline(indented ? QStringLiteral("\n") : QString())
        , lists(indent, newline)
    {
    }

    int from;                                  ///< The start of the range
    int to;                                    ///< Its end
    AnnotationList* annotations;               ///< The annotations anchored in it
    QString indent;                            ///< Before an element of the text's level
    QString newline;                           ///< After it
    KmlListElements lists;                     ///< The list elements open
    std::vector<int> numbers;                  ///< Of the items, counted when one keeps its own
    QString kml;                               ///< Written so far
};

QString KmlSerializer::paragraphsToKml(const QTextDocument& document, int from, int to,
                                       bool indented, AnnotationList* annotations) const
{
    ParagraphsKml out(from, to, indented, annotations);

    // Every block (paragraph) from the one holding the range start to the one holding its end
    const QTextBlock last = document.findBlock(to);
    for (QTextBlock block = document.findBlock(from); block.isValid(); block = block.next()) {
        const QTextTable* table = tableOf(block);
        if (table == nullptr) {
            writeBlock(block, out);
        } else {
            // A table as a whole; the paragraphs go on after it, unless the range ends in it
            out.lists.closeAll(out.kml);
            out.kml += tableToKml(*table, from, to, annotations);
            if (last.position() <= table->lastPosition()) {
                break;
            }
            block = document.findBlock(table->lastPosition());  // its last paragraph
        }
        if (block == last) {
            break;
        }
    }
    out.lists.closeAll(out.kml);
    return out.kml;
}

QString KmlSerializer::cellParagraphsToKml(const QTextDocument& document, int from, int to,
                                           bool indented, AnnotationList* annotations)
{
    ParagraphsKml out(from, to, indented, annotations);
    const QTextBlock last = document.findBlock(to);
    for (QTextBlock block = document.findBlock(from); block.isValid(); block = block.next()) {
        writeBlock(block, out);
        if (block == last) {
            break;
        }
    }
    out.lists.closeAll(out.kml);
    return out.kml;
}

/// @brief Write a paragraph of a range: a horizontal line or a break, a list item or a
///        paragraph
void KmlSerializer::writeBlock(const QTextBlock& block, ParagraphsKml& out)
{
    const TextObject object = blockObject(block);
    const std::optional<ListItem> item =
        object == TextObject::None ? listItemOf(block.blockFormat()) : std::nullopt;
    if (item) {
        writeListItem(block, *item, out);
        return;
    }
    out.lists.closeAll(out.kml);
    if (object == TextObject::None) {
        writeParagraph(block, out);
    } else if (block.position() >= out.from && block.position() < out.to) {
        out.kml += objectToKml(block, object, out.indent, out.newline);
    } else {
        // Only the paragraph break after it: an empty paragraph
        out.kml += out.indent + QStringLiteral("<p></p>") + out.newline;
    }
}

/// @brief Write an item of a list: the elements of its list down to its level are open
void KmlSerializer::writeListItem(const QTextBlock& block, const ListItem& item,
                                  ParagraphsKml& out)
{
    out.lists.closeUntil(item, out.kml);
    QString attributes =
        styleAttribute(paragraphStyleOf(block.blockFormat())) + serializeBlockAttributes(block);
    std::optional<int> value = item.value;
    if (!value && item.numbered && out.lists.startsAnew(item)) {
        // A list written before, but not just before, starts its numbers anew on reading:
        // its item keeps its number
        value = shownNumberOf(block, out.numbers);
    }
    if (!item.numbered) {
        attributes += QStringLiteral(" numbered=\"false\"");
    }
    out.lists.startItem(item, attributes, value, out.kml);
    out.kml += serializeBlockContent(block, out.from, out.to, out.annotations);
}

/// @brief Write a paragraph: a heading is an element of its level, any other style an
///        attribute
void KmlSerializer::writeParagraph(const QTextBlock& block, ParagraphsKml& out)
{
    const QString style = paragraphStyleOf(block.blockFormat());
    const int level = headingLevelOf(style);
    const QString element = level > 0 ? QStringLiteral("h%1").arg(level) : QStringLiteral("p");
    out.kml += out.indent + QLatin1Char('<') + element +
               (level > 0 ? QString() : styleAttribute(style)) + serializeBlockAttributes(block) +
               QLatin1Char('>') + serializeBlockContent(block, out.from, out.to, out.annotations) +
               QStringLiteral("</") + element + QLatin1Char('>') + out.newline;
}

QString KmlSerializer::tableToKml(const QTextTable& table, int from, int to,
                                  AnnotationList* annotations) const
{
    // The rows from the one holding the range start to the one holding its end
    TableCellRange rows;
    rows.lastRow = table.rows() - 1;
    rows.lastColumn = table.columns() - 1;
    if (from > table.firstPosition()) {
        rows.firstRow = table.cellAt(from).row();
    }
    if (to < table.lastPosition()) {
        const QTextTableCell cell = table.cellAt(to);
        rows.lastRow = cell.row() + cell.rowSpan() - 1;
    }
    return cellsToKml(table, rows, from, to, annotations);
}

namespace {

/// @brief The attributes written after an element's name: ` name="value"` each
QString attributesText(const std::vector<KmlAttribute>& attributes)
{
    QString text;
    for (const auto& [name, value] : attributes) {
        text += QLatin1Char(' ') + name + QStringLiteral("=\"") +
                KmlFormatRegistry::escapeXml(value) + QLatin1Char('"');
    }
    return text;
}

/// @brief The col elements of the columns of a range of a table, their widths a hundred
///        percent together; none for a table without widths of its columns
QString columnsToKml(const TableShape& shape, const TableCellRange& cells)
{
    if (shape.columnWidths.empty()) {
        return {};
    }
    double sum = 0.0;
    for (int column = cells.firstColumn; column <= cells.lastColumn; ++column) {
        sum += shape.columnWidths[static_cast<size_t>(column)];
    }
    QString kml;
    for (int column = cells.firstColumn; column <= cells.lastColumn; ++column) {
        const double width = sum > 0.0
                                 ? shape.columnWidths[static_cast<size_t>(column)] * 100.0 / sum
                                 : 100.0 / cells.columns();
        kml += QStringLiteral("<col width=\"%1%\"/>")
                   .arg(QString::number(std::round(width * 100.0) / 100.0));
    }
    return kml;
}

/// @brief Whether a cell starts at a place of a range of its table: a cell spanning more rows
///        in its first row, or in the first row of the range; one spanning more columns in
///        its first column, or in the first column of the range
bool startsAt(const QTextTableCell& cell, int row, int column, const TableCellRange& cells)
{
    return (cell.column() == column || column == cells.firstColumn) &&
           (cell.row() == row || row == cells.firstRow);
}

/// @brief The start tag of a cell (th or td) at a place of a range of its table: the rows and
///        the columns of the range it spans, and its properties
QString cellStartTag(const QTextTableCell& cell, const TableCellRange& cells, int row, int column,
                     const QString& element)
{
    const int rows = std::min(cell.row() + cell.rowSpan(), cells.lastRow + 1) - row;
    const int columns = std::min(cell.column() + cell.columnSpan(), cells.lastColumn + 1) - column;
    QString tag = QLatin1Char('<') + element;
    if (columns > 1) {
        tag += QStringLiteral(" colspan=\"%1\"").arg(columns);
    }
    if (rows > 1) {
        tag += QStringLiteral(" rowspan=\"%1\"").arg(rows);
    }
    return tag + attributesText(cellKmlAttributes(cellPropertiesOf(cell))) + QLatin1Char('>');
}

/// @brief The colour attributes of a run: its text colour when set and not the default black,
///        its background when set and not transparent
QString colorAttributes(const QTextCharFormat& format)
{
    QString attrs;
    if (format.foreground().style() != Qt::NoBrush) {
        const QColor color = format.foreground().color();
        if (color.isValid() && color != QColor(Qt::black)) {
            attrs += QStringLiteral(" color=\"") +
                     color.name() +
                     QStringLiteral("\"");
        }
    }
    if (format.background().style() != Qt::NoBrush) {
        const QColor bgColor = format.background().color();
        if (bgColor.isValid() && bgColor.alpha() > 0) {
            attrs += QStringLiteral(" bg=\"") +
                     bgColor.name() +
                     QStringLiteral("\"");
        }
    }
    return attrs;
}

}  // anonymous namespace

QString KmlSerializer::cellsToKml(const QTextTable& table, const TableCellRange& cells, int from,
                                  int to, AnnotationList* annotations) const
{
    const QString newline = m_indented ? QStringLiteral("\n") : QString();
    const QString indent = m_indented ? QStringLiteral("  ") : QString();
    const TableShape shape = tableShapeOf(table);

    QString kml = indent + QStringLiteral("<table") +
                  attributesText(tableKmlAttributes(shape.properties)) + QLatin1Char('>') +
                  newline;
    if (const QString columns = columnsToKml(shape, cells); !columns.isEmpty()) {
        kml += indent + indent + columns + newline;
    }
    for (int row = cells.firstRow; row <= cells.lastRow; ++row) {
        kml += indent + indent + QStringLiteral("<tr") +
               attributesText(rowKmlAttributes(rowPropertiesOf(table, row))) + QLatin1Char('>');
        const QString element =
            row < shape.headerRows ? QStringLiteral("th") : QStringLiteral("td");
        for (int column = cells.firstColumn; column <= cells.lastColumn; ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (startsAt(cell, row, column, cells)) {
                kml += cellStartTag(cell, cells, row, column, element) +
                       cellContentToKml(table, cell, from, to, annotations) + QStringLiteral("</") +
                       element + QLatin1Char('>');
            }
        }
        kml += QStringLiteral("</tr>") + newline;
    }
    kml += indent + QStringLiteral("</table>") + newline;
    return kml;
}

/// @brief The paragraphs of a cell of a table in the range [from, to); an empty paragraph for
///        a cell without them
QString KmlSerializer::cellContentToKml(const QTextTable& table, const QTextTableCell& cell,
                                        int from, int to, AnnotationList* annotations)
{
    const int cellFrom = std::max(from, cell.firstPosition());
    const int cellTo = std::min(to, cell.lastPosition());
    const QString content =
        cellFrom <= cellTo
            ? cellParagraphsToKml(*table.document(), cellFrom, cellTo, false, annotations)
            : QString();
    return content.isEmpty() ? QStringLiteral("<p></p>") : content;
}

QString KmlSerializer::toKml(const TableCellRange& cells) const
{
    if (cells.table == nullptr) {
        return {};
    }
    const QString newline = m_indented ? QStringLiteral("\n") : QString();
    const QString indent = m_indented ? QStringLiteral("  ") : QString();
    AnnotationList annotations;
    const QString table = cellsToKml(*cells.table, cells, cells.table->firstPosition(),
                                     cells.table->lastPosition(), &annotations);
    QString result = QStringLiteral("<kml>") + newline;
    if (!annotations.isEmpty()) {
        result += indent + QStringLiteral("<annotations>") + newline;
        for (const Annotation& annotation : annotations) {
            result += indent + indent + annotationElement(annotation) + newline;
        }
        result += indent + QStringLiteral("</annotations>") + newline;
    }
    return result + table + QStringLiteral("</kml>");
}

QString KmlSerializer::blockToKml(const QTextBlock& block)
{
    if (!block.isValid()) {
        return {};
    }

    return serializeBlockContent(block, block.position(), block.position() + block.length() - 1,
                                 nullptr);
}

// =============================================================================
// Options
// =============================================================================

void KmlSerializer::setIndented(bool indented)
{
    m_indented = indented;
}

bool KmlSerializer::isIndented() const
{
    return m_indented;
}

// =============================================================================
// Internal Serialization Methods
// =============================================================================

QString KmlSerializer::serializeBlockAttributes(const QTextBlock& block)
{
    QString attrs;

    const Qt::Alignment align = ownAlignment(block.blockFormat());

    if (align.testFlag(Qt::AlignHCenter)) {
        attrs += QStringLiteral(" align=\"center\"");
    } else if (align.testFlag(Qt::AlignRight)) {
        attrs += QStringLiteral(" align=\"right\"");
    } else if (align.testFlag(Qt::AlignJustify)) {
        attrs += QStringLiteral(" align=\"justify\"");
    } else if (align.testFlag(Qt::AlignLeft)) {
        attrs += QStringLiteral(" align=\"left\"");
    }
    // No attribute: a paragraph without its own alignment, shown with the default

    for (const auto& [name, value] : paragraphFormatToKml(paragraphFormatOf(block.blockFormat()))) {
        attrs += QLatin1Char(' ') + name + QStringLiteral("=\"") + value + QLatin1Char('"');
    }
    // A caption above its image
    if (isCaptionAbove(block.blockFormat())) {
        attrs += QStringLiteral(" caption=\"above\"");
    }
    return attrs;
}

QString KmlSerializer::serializeBlockContent(const QTextBlock& block, int from, int to,
                                            AnnotationList* annotations)
{
    QString result;

    // The annotations on the paragraph's start, when the range holds it
    if (block.position() >= from) {
        result += placeAnchors(annotationsOf(block.charFormat()), annotations);
    }

    // Iterate through all fragments in the block, each cut to the range. Neighbouring
    // fragments with the same format (an edit splits a run into several) make one run;
    // so do those that differ only by annotations on places, written inside the run.
    QString runText;
    QTextCharFormat runFormat;
    RunPlaces runPlaces;
    auto flush = [&]() {
        if (!runText.isEmpty()) {
            result += serializeRun(runText, runFormat, runPlaces, annotations);
            runText.clear();
            runPlaces.clear();
        }
    };
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const QTextFragment fragment = it.fragment();
        const int start = std::max(fragment.position(), from);
        const int end = fragment.position() + fragment.length();
        const int stop = std::min(end, to);
        if (!fragment.isValid() || start >= stop) {
            continue;
        }
        QTextCharFormat format = fragment.charFormat();
        const AnnotationList places = takePlaceAnnotations(format);
        if (format != runFormat) {
            flush();
            runFormat = format;
        }
        runText += fragment.text().mid(start - fragment.position(), stop - start);
        if (!places.isEmpty() && stop == end) {
            runPlaces.emplace_back(runText.size(), places);
        }
    }
    flush();

    return result;
}

QString KmlSerializer::buildInlineStyleAttributes(const QTextCharFormat& format)
{
    QString attrs;

    // Font family — emit when explicitly set
    const QStringList families = format.fontFamilies().toStringList();
    if (!families.isEmpty()) {
        attrs += QStringLiteral(" font=\"") +
                 KmlFormatRegistry::escapeXml(families.first()) +
                 QStringLiteral("\"");
    }

    // Font size — emit when explicitly set (0 means "use document default")
    const qreal pointSize = format.fontPointSize();
    if (pointSize > 0) {
        attrs += QStringLiteral(" size=\"") +
                 QString::number(pointSize) +
                 QStringLiteral("\"");
    }

    // Text and background colors
    attrs += colorAttributes(format);

    // Small or all capitals
    if (format.fontCapitalization() == QFont::SmallCaps) {
        attrs += QStringLiteral(" caps=\"small\"");
    } else if (format.fontCapitalization() == QFont::AllUppercase) {
        attrs += QStringLiteral(" caps=\"all\"");
    }

    // Letter spacing in points
    const qreal spacing = format.doubleProperty(KmlPropLetterSpacing);
    if (spacing != 0.0) {
        attrs += QStringLiteral(" spacing=\"") + kmlNumber(spacing) + QStringLiteral("\"");
    }

    return attrs;
}

QString KmlSerializer::serializeRun(const QString& text, const QTextCharFormat& format,
                                   const RunPlaces& places, AnnotationList* annotations)
{
    // Handle special case: paragraph separator (0x2029)
    // These are inserted by Qt between blocks - skip them
    if (text == QString(QChar::ParagraphSeparator)) {
        return {};
    }

    // The fragments the run belongs to: their anchors enclose everything else
    const AnnotationList fragments = annotationsOf(format);
    for (const Annotation& annotation : fragments) {
        noteAnnotation(annotations, annotation);
    }
    QString result;
    for (const Annotation& annotation : fragments) {
        result += anchorTag(annotation.id, false);
    }
    result += formattingToKml(format, runTextKml(text, objectElementOf(format), places,
                                                 annotations));
    for (qsizetype i = 0; i < fragments.size(); ++i) {
        result += QStringLiteral("</anchor>");
    }
    return result;
}

/// @brief The KML of a run in its formatting: a link around the metadata, the metadata
///        around the formatting tags, the inline style attributes on the first of them (or a
///        span)
QString KmlSerializer::formattingToKml(const QTextCharFormat& format, const QString& content)
{
    QString openTags = KmlFormatRegistry::formatToOpenTags(format);
    QString closeTags = KmlFormatRegistry::formatToCloseTags(format);
    if (const QString inlineAttrs = buildInlineStyleAttributes(format); !inlineAttrs.isEmpty()) {
        if (openTags.isEmpty()) {
            // No formatting tags but has style overrides — wrap with <span>
            openTags = QStringLiteral("<span>");
            closeTags = QStringLiteral("</span>");
        }
        // Inject attributes into the first formatting tag: <b> → <b font="...">
        if (const qsizetype end = openTags.indexOf(QLatin1Char('>')); end >= 0) {
            openTags.insert(end, inlineAttrs);
        }
    }
    QString result = openTags + content + closeTags;
    if (hasMetadata(format)) {
        result = metadataToOpenTag(format) + result + metadataToCloseTag(format);
    }
    // A link, inside the anchors of the annotations, around the rest of the formatting
    if (const QString link = linkAddressOf(format); !link.isEmpty()) {
        result = QStringLiteral("<a href=\"") + KmlFormatRegistry::escapeXml(link) +
                 QStringLiteral("\">") + result + QStringLiteral("</a>");
    }
    return result;
}

// Note: formatToOpenTags and formatToCloseTags are now provided by KmlFormatRegistry

bool KmlSerializer::hasMetadata(const QTextCharFormat& format)
{
    // Check if any metadata property is set
    const auto& defs = KmlFormatRegistry::metadataTagDefinitions();
    return std::ranges::any_of(defs, [&format](const MetadataTagDef& def) {
        return format.property(def.propertyId).isValid();
    });
}

QString KmlSerializer::metadataToOpenTag(const QTextCharFormat& format)
{
    // Every metadata property present opens its own tag - nested in definition order -
    // with all of its attributes (KmlFormatRegistry escapes the values)
    QString tags;
    for (const auto& def : KmlFormatRegistry::metadataTagDefinitions()) {
        const QVariant metadata = format.property(def.propertyId);
        if (metadata.isValid()) {
            tags += QLatin1Char('<') + def.tagName +
                    KmlFormatRegistry::writeMetadataAttributes(def.tagName, metadata.toMap()) +
                    QLatin1Char('>');
        }
    }
    return tags;
}

QString KmlSerializer::metadataToCloseTag(const QTextCharFormat& format)
{
    // Close the tags opened by metadataToOpenTag(), innermost first
    QString tags;
    const auto& defs = KmlFormatRegistry::metadataTagDefinitions();
    for (const auto& def : std::views::reverse(defs)) {
        if (format.property(def.propertyId).isValid()) {
            tags += QStringLiteral("</") + def.tagName + QLatin1Char('>');
        }
    }
    return tags;
}

// Note: escapeXml is now provided by KmlFormatRegistry::escapeXml()

} // namespace kalahari::editor
