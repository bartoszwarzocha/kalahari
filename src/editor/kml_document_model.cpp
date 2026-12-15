// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model.cpp
/// @brief KML reader: the paragraphs of a chapter with their text and formatting
///
/// Reads KML in a single streaming pass, by the format rules of KmlFormatRegistry.

#include "kalahari/editor/kml_document_model.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/format_run.h"
#include "kalahari/editor/kml_format_registry.h"
#include "kalahari/editor/paragraph_styles.h"
#include "kalahari/editor/tab_guides.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/editor/text_fields.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/editor/text_link.h"
#include "kalahari/editor/text_lists.h"
#include "kalahari/editor/text_tables.h"

#include <QDateTime>
#include <QTimeZone>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

// Static member initialization
const std::vector<FormatRun> KmlDocumentModel::s_emptyFormats;

// =============================================================================
// Document Loading
// =============================================================================

bool KmlDocumentModel::loadKml(const QString& kml)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("KmlDocumentModel::loadKml: Loading {} chars", kml.size());

    // Clear existing content
    clear();

    if (kml.isEmpty()) {
        return true;
    }

    // Wrap KML in root element if needed
    QXmlStreamReader reader(KmlFormatRegistry::withRootElement(kml));

    // Skip to first start element (root)
    while (!reader.atEnd() && !reader.isStartElement()) {
        reader.readNext();
    }

    if (reader.atEnd()) {
        logger.warn("KmlDocumentModel::loadKml: No root element found");
        return true;
    }

    // Skip root element
    QString rootTag = reader.name().toString();
    reader.readNext();

    // Parse paragraphs
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            QString tag = reader.name().toString();
            if (tag == rootTag) {
                break;
            }
            reader.readNext();
            continue;
        }

        if (reader.isStartElement()) {
            QString tag = reader.name().toString();

            if (const TextObject object = textObjectOfElement(tag); object != TextObject::None) {
                // A horizontal line or a break: a block of its own, without content
                Paragraph para;
                para.object = object;
                if (object == TextObject::SceneBreak) {
                    const QXmlStreamAttributes attributes = reader.attributes();
                    for (const QString& name : sceneBreakAttributeNames()) {
                        if (const QString value = attributes.value(name).toString();
                            !value.isEmpty()) {
                            para.sceneAttributes.insert(name, value);
                        }
                    }
                }
                m_paragraphs.push_back(std::move(para));
                reader.skipCurrentElement();
                reader.readNext();
            } else if (tag == QStringLiteral("ol") || tag == QStringLiteral("ul")) {
                parseTopLevelList(reader);  // consumes </ol>
            } else if (tag == QStringLiteral("table")) {
                parseTable(reader);  // consumes </table>
            } else if (isBlockElement(tag)) {
                // Parse the paragraph straight from the document reader (consumes </p>)
                Paragraph para;
                parseParagraphElement(reader, para);
                m_paragraphs.push_back(std::move(para));
            } else if (!parseSection(tag, reader)) {
                // Skip unknown elements
                reader.skipCurrentElement();
            }
        } else {
            reader.readNext();
        }
    }

    const qsizetype unanchored = m_annotations.size() - m_anchoredIds.size();
    if (unanchored > 0) {
        logger.warn("KmlDocumentModel::loadKml: {} annotations have no place in the text, "
                    "they are left out", unanchored);
    }

    if (reader.hasError() &&
        reader.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
        logger.error("KmlDocumentModel::loadKml: XML error: {}",
                    reader.errorString().toStdString());
        return false;
    }

    logger.debug("KmlDocumentModel::loadKml: Loaded {} paragraphs", m_paragraphs.size());
    return true;
}

void KmlDocumentModel::clear()
{
    m_paragraphs.clear();
    m_tables.clear();
    m_tabGuides.clear();
    m_annotations.clear();
    m_anchoredIds.clear();
    m_captionIds.clear();
    m_noteIds.clear();
    m_lastListId = 0;
    m_lastListDefinition = ListDefinition();
}

// =============================================================================
// Private Methods
// =============================================================================

bool KmlDocumentModel::isBlockElement(QStringView tag)
{
    if (tag == QStringLiteral("p") || tag == QStringLiteral("paragraph") ||
        tag == QStringLiteral("ol") || tag == QStringLiteral("ul") ||
        tag == QStringLiteral("table")) {
        return true;
    }
    return headingLevelOfElement(tag) > 0 || textObjectOfElement(tag.toString()) != TextObject::None;
}

bool KmlDocumentModel::parseSection(QStringView tag, QXmlStreamReader& reader)
{
    if (tag == QStringLiteral("annotations")) {
        parseAnnotations(reader);  // stops at </annotations>
        return true;
    }
    if (tag == QStringLiteral("tab-guides")) {
        parseTabGuides(reader);  // stops at </tab-guides>
        return true;
    }
    return false;
}

void KmlDocumentModel::parseTabGuides(QXmlStreamReader& reader)
{
    std::vector<double> guides;
    while (reader.readNextStartElement()) {
        if (reader.name() == QStringLiteral("guide")) {
            bool known = false;
            const double at = reader.attributes().value(QStringLiteral("at")).toDouble(&known);
            if (known && std::isfinite(at)) {
                guides.push_back(at);
            }
        }
        reader.skipCurrentElement();
    }
    m_tabGuides = normalizedTabGuides(std::move(guides));
}

void KmlDocumentModel::parseParagraphElement(QXmlStreamReader& reader, Paragraph& para)
{
    const QString tag = reader.name().toString();
    readParagraphAttributes(reader, para);

    // Move past start element
    reader.readNext();

    // Parse inline content, up to and including the closing tag
    parseInlineContent(reader, para, QTextCharFormat(), tag);
}

void KmlDocumentModel::parseTopLevelList(QXmlStreamReader& reader)
{
    // A list goes on with the number of the one before it, or gets a new one
    ListReading list;
    const QString continues =
        reader.attributes().value(QStringLiteral("continue")).toString().trimmed().toLower();
    if (m_lastListId > 0 &&
        (continues == QStringLiteral("true") || continues == QStringLiteral("1"))) {
        list.id = m_lastListId;
        list.definition = m_lastListDefinition;
    } else {
        list.id = m_lastListId + 1;
        list.definition = ListDefinition::ofKind(reader.name() == QStringLiteral("ul")
                                                     ? ListKind::Bulleted
                                                     : ListKind::Numbered);
    }
    parseList(reader, list, 0);

    // The items read before the element of a deeper level take its format
    for (const auto& [index, known] : list.items) {
        std::optional<ListItem>& listItem = m_paragraphs[index].list;
        if (!listItem) {
            continue;
        }
        ListItem& item = *listItem;
        for (int level = 0; level < LIST_LEVELS; ++level) {
            if ((known & (1U << level)) == 0) {
                item.definition.levels[static_cast<size_t>(level)] =
                    list.definition.levels[static_cast<size_t>(level)];
            }
        }
    }
    m_lastListId = std::max(m_lastListId, list.id);
    m_lastListDefinition = list.definition;
}

void KmlDocumentModel::parseList(QXmlStreamReader& reader, ListReading& list, int level)
{
    const QString tag = reader.name().toString();
    const int index = std::min(level, LIST_LEVELS - 1);
    list.definition.levels[static_cast<size_t>(index)] =
        listLevelFromKml(tag == QStringLiteral("ol"), reader.attributes(), index);
    list.knownLevels |= 1U << index;

    // Its items, and the lists of a deeper level without an item of their own; text between
    // them (the indentation of the KML) and other elements are skipped. Each of them stops
    // after its end element, at the next token.
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();  // the list's own: its children are read whole
            return;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QStringView child = reader.name();
        if (child == QStringLiteral("li")) {
            parseListItem(reader, list, index);
        } else if (child == QStringLiteral("ol") || child == QStringLiteral("ul")) {
            parseList(reader, list, index + 1);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }
}

namespace {

/// @brief Remove the indentation at the end of an item's text before a list inside it: white
///        space with a line end, which indented KML puts there
void trimIndentation(QString& text, std::vector<FormatRun>& formats)
{
    qsizetype end = text.size();
    bool lineEnd = false;
    while (end > 0 && text.at(end - 1).isSpace()) {
        lineEnd |= text.at(end - 1) == QLatin1Char('\n');
        --end;
    }
    if (!lineEnd) {
        return;
    }
    text.truncate(end);
    const auto length = static_cast<size_t>(end);
    for (FormatRun& run : formats) {
        run.end = std::min(run.end, length);
    }
    formats.erase(std::remove_if(formats.begin(), formats.end(),
                                 [](const FormatRun& run) { return run.start >= run.end; }),
                  formats.end());
}

/// @brief Remove the indentation at the start of the text after a list inside an item: white
///        space with a line end
void trimLeadingIndentation(QString& text, std::vector<FormatRun>& formats)
{
    qsizetype start = 0;
    bool lineEnd = false;
    while (start < text.size() && text.at(start).isSpace()) {
        lineEnd |= text.at(start) == QLatin1Char('\n');
        ++start;
    }
    if (!lineEnd) {
        return;
    }
    text.remove(0, start);
    const auto removed = static_cast<size_t>(start);
    for (FormatRun& run : formats) {
        run.start = run.start > removed ? run.start - removed : 0;
        run.end = run.end > removed ? run.end - removed : 0;
    }
    formats.erase(std::remove_if(formats.begin(), formats.end(),
                                 [](const FormatRun& run) { return run.start >= run.end; }),
                  formats.end());
}

}  // anonymous namespace

void KmlDocumentModel::parseListItem(QXmlStreamReader& reader, ListReading& list, int level)
{
    Paragraph item;
    readParagraphAttributes(reader, item);
    const QXmlStreamAttributes attrs = reader.attributes();
    ListItem place;
    place.id = list.id;
    place.level = level;
    place.definition = list.definition;
    bool ok = false;
    const int value = attrs.value(QStringLiteral("value")).toString().trimmed().toInt(&ok);
    if (ok) {
        place.value = std::clamp(value, MIN_LIST_NUMBER, MAX_LIST_NUMBER);
    }
    const QString numbered = attrs.value(QStringLiteral("numbered")).toString().trimmed().toLower();
    place.numbered = numbered != QStringLiteral("false") && numbered != QStringLiteral("0");
    item.list = place;
    reader.readNext();

    // The item's own paragraph; after a list or a paragraph inside the item, its text goes
    // on in a paragraph of the item's level without a number
    Paragraph current = std::move(item);
    bool first = true;
    for (;;) {
        const bool ended = parseInlineContent(reader, current, QTextCharFormat(),
                                              QStringLiteral("li"), true);
        if (!first) {
            trimLeadingIndentation(current.text, current.formats);
        }
        if (ended) {
            if (first || !current.text.trimmed().isEmpty() || !current.startAnnotations.isEmpty()) {
                appendListParagraph(std::move(current), list);
            }
            return;
        }

        const QString child = reader.name().toString();
        if (child == QStringLiteral("ol") || child == QStringLiteral("ul")) {
            trimIndentation(current.text, current.formats);
            if (first || !current.text.isEmpty() || !current.startAnnotations.isEmpty()) {
                appendListParagraph(std::move(current), list);
            }
            parseList(reader, list, std::min(level + 1, LIST_LEVELS - 1));
        } else if (child == QStringLiteral("table")) {
            // A table goes after the item's paragraph
            trimIndentation(current.text, current.formats);
            if (first || !current.text.isEmpty() || !current.startAnnotations.isEmpty()) {
                appendListParagraph(std::move(current), list);
            }
            parseTable(reader);
        } else {
            // A paragraph inside the item: the item's own text when it has none yet
            const bool own = first && current.text.trimmed().isEmpty() && current.formats.empty();
            Paragraph para;
            if (own) {
                para = std::move(current);
                para.text.clear();
            } else {
                trimIndentation(current.text, current.formats);
                if (first || !current.text.isEmpty() || !current.startAnnotations.isEmpty()) {
                    appendListParagraph(std::move(current), list);
                }
                para.list = place;
                para.list->definition = list.definition;
                para.list->value.reset();
                para.list->numbered = false;
            }
            std::optional<ListItem> keptPlace = para.list;
            readParagraphAttributes(reader, para);
            para.list = keptPlace;
            reader.readNext();
            parseInlineContent(reader, para, QTextCharFormat(), child);
            appendListParagraph(std::move(para), list);
        }

        // The rest of the item's text: a paragraph of its level without a number
        first = false;
        current = Paragraph();
        current.list = place;
        current.list->definition = list.definition;
        current.list->value.reset();
        current.list->numbered = false;
    }
}

namespace {

/// @brief The width of a <col> element: the number before its unit ("40%", "120px");
///        std::nullopt without a number greater than 0 ("auto")
std::optional<double> columnWidthOf(const QString& written)
{
    const QString value = written.trimmed();
    qsizetype digits = 0;
    while (digits < value.size() &&
           (value.at(digits).isDigit() || value.at(digits) == QLatin1Char('.'))) {
        ++digits;
    }
    bool ok = false;
    const double width = value.left(digits).toDouble(&ok);
    if (!ok || width <= 0) {
        return std::nullopt;
    }
    return width;
}

/// @brief The widths of a table's columns in percent, from those its <col> elements give
///
/// The widths, in percent or another unit, are taken in proportion to one another. A column
/// without a <col> element gets the average width of the others; together the widths make
/// a hundred percent.
/// @return The widths; empty (equal columns) without <col> elements, or when one of them
///         has no width
std::vector<double> columnWidthsInPercent(std::vector<double> widths, bool known, int columns)
{
    if (!known || widths.empty() || columns <= 0) {
        return {};
    }
    widths.resize(std::min(widths.size(), static_cast<size_t>(columns)));
    double sum = 0;
    for (const double width : widths) {
        sum += width;
    }
    const double average = sum / static_cast<double>(widths.size());
    while (widths.size() < static_cast<size_t>(columns)) {
        widths.push_back(average);
        sum += average;
    }
    for (double& width : widths) {
        width = width * 100.0 / sum;
    }
    return widths;
}

}  // anonymous namespace

void KmlDocumentModel::parseTable(QXmlStreamReader& reader)
{
    TableReading table;
    table.index = static_cast<int>(m_tables.size());
    table.shape.properties = tablePropertiesOfKml(reader.attributes());
    parseTableRows(reader, table);

    TableShape& shape = table.shape;
    if (shape.rows == 0 || shape.columns == 0) {
        return;  // without cells: no paragraphs either
    }
    // A cell spanning more rows than the table has spans those it has
    for (TableSpan& span : shape.spans) {
        span.rows = std::min(span.rows, shape.rows - span.row);
    }
    shape.spans.erase(std::remove_if(shape.spans.begin(), shape.spans.end(),
                                     [](const TableSpan& span) {
                                         return span.rows <= 1 && span.columns <= 1;
                                     }),
                      shape.spans.end());
    shape.columnWidths = columnWidthsInPercent(table.widths, table.knownWidths, shape.columns);
    m_tables.push_back(std::move(shape));
}

void KmlDocumentModel::parseTableRows(QXmlStreamReader& reader, TableReading& table)
{
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();  // the element's own: its children are read whole
            return;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QString child = reader.name().toString();
        if (child == QStringLiteral("tr")) {
            parseTableRow(reader, table);
        } else if (child == QStringLiteral("col")) {
            const auto width = columnWidthOf(reader.attributes().value(QStringLiteral("width")).toString());
            if (width) {
                table.widths.push_back(*width);
            } else {
                table.knownWidths = false;
            }
            reader.skipCurrentElement();
            reader.readNext();
        } else if (child == QStringLiteral("colgroup") || child == QStringLiteral("thead") ||
                   child == QStringLiteral("tbody") || child == QStringLiteral("tfoot")) {
            parseTableRows(reader, table);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }
}

void KmlDocumentModel::parseTableRow(QXmlStreamReader& reader, TableReading& table)
{
    const int row = table.shape.rows++;
    if (const TableRowProperties properties = rowPropertiesOfKml(reader.attributes());
        properties != TableRowProperties()) {
        table.shape.rowFormats.push_back({row, properties});
    }
    int column = 0;
    bool headerCells = false;
    bool dataCells = false;
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();  // the row's own: its cells are read whole
            break;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QString child = reader.name().toString();
        if (child != QStringLiteral("td") && child != QStringLiteral("th")) {
            reader.skipCurrentElement();
            reader.readNext();
            continue;
        }

        // The cell goes in the first column the cells above do not span into, and spans
        // the free columns after it it asks for
        std::vector<int>& takenUntil = table.takenUntil;
        while (static_cast<size_t>(column) < takenUntil.size() &&
               takenUntil[static_cast<size_t>(column)] > row) {
            ++column;
        }
        const QXmlStreamAttributes attrs = reader.attributes();
        const auto spanOf = [&attrs](const QString& name) {
            bool ok = false;
            const int span = attrs.value(name).toString().trimmed().toInt(&ok);
            return ok ? std::clamp(span, 1, MAX_TABLE_SPAN) : 1;
        };
        const int rows = spanOf(QStringLiteral("rowspan"));
        int columns = spanOf(QStringLiteral("colspan"));
        const size_t end = static_cast<size_t>(column) + static_cast<size_t>(columns);
        if (takenUntil.size() < end) {
            takenUntil.resize(end, 0);
        }
        for (int free = 1; free < columns; ++free) {
            if (takenUntil[static_cast<size_t>(column) + static_cast<size_t>(free)] > row) {
                columns = free;
                break;
            }
        }
        for (int taken = column; taken < column + columns; ++taken) {
            takenUntil[static_cast<size_t>(taken)] = row + rows;
        }
        if (rows > 1 || columns > 1) {
            table.shape.spans.push_back({row, column, rows, columns});
        }
        table.shape.columns = std::max(table.shape.columns, column + columns);
        (child == QStringLiteral("th") ? headerCells : dataCells) = true;
        if (const TableCellProperties properties = cellPropertiesOfKml(attrs);
            properties != TableCellProperties()) {
            table.shape.cellFormats.push_back({row, column, properties});
        }

        // An empty cell has an empty paragraph
        const size_t before = m_paragraphs.size();
        const TableCellPlace place{table.index, row, column};
        parseCellContent(reader, place);
        if (m_paragraphs.size() == before) {
            Paragraph empty;
            empty.cell = place;
            m_paragraphs.push_back(std::move(empty));
        }
        column += columns;
    }

    // The first rows of header cells only are the table's header, with a row the cells of
    // the header span whole
    if (row == table.shape.headerRows && !dataCells && (headerCells || row > 0)) {
        table.shape.headerRows = row + 1;
    }
}

void KmlDocumentModel::parseCellContent(QXmlStreamReader& reader, const TableCellPlace& place)
{
    const QString tag = reader.name().toString();
    reader.readNext();
    for (;;) {
        // Text outside a paragraph (between its paragraphs: the indentation of the KML)
        Paragraph loose;
        const bool ended = parseInlineContent(reader, loose, QTextCharFormat(), tag, true);
        trimIndentation(loose.text, loose.formats);
        trimLeadingIndentation(loose.text, loose.formats);
        if (!loose.text.trimmed().isEmpty() || !loose.startAnnotations.isEmpty()) {
            loose.cell = place;
            m_paragraphs.push_back(std::move(loose));
        }
        if (ended) {
            return;
        }

        const QString child = reader.name().toString();
        const size_t first = m_paragraphs.size();
        if (child == QStringLiteral("ol") || child == QStringLiteral("ul")) {
            parseTopLevelList(reader);
        } else if (child == QStringLiteral("table")) {
            flattenInnerTable(reader, place);
        } else {
            Paragraph para;
            parseParagraphElement(reader, para);
            m_paragraphs.push_back(std::move(para));
        }
        for (size_t index = first; index < m_paragraphs.size(); ++index) {
            m_paragraphs[index].cell = place;
        }
    }
}

void KmlDocumentModel::flattenInnerTable(QXmlStreamReader& reader, const TableCellPlace& place)
{
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            reader.readNext();
            return;
        }
        if (!reader.isStartElement()) {
            reader.readNext();
            continue;
        }
        const QString child = reader.name().toString();
        if (child == QStringLiteral("td") || child == QStringLiteral("th")) {
            parseCellContent(reader, place);
        } else if (child == QStringLiteral("tr") || child == QStringLiteral("thead") ||
                   child == QStringLiteral("tbody") || child == QStringLiteral("tfoot") ||
                   child == QStringLiteral("table")) {
            flattenInnerTable(reader, place);
        } else {
            reader.skipCurrentElement();
            reader.readNext();
        }
    }
}

bool KmlDocumentModel::parseInlineContent(QXmlStreamReader& reader,
                                          Paragraph& para,
                                          QTextCharFormat currentFormat,
                                          const QString& endTag,
                                          bool stopAtBlocks)
{
    while (!reader.atEnd()) {
        if (reader.isEndElement()) {
            QString tag = reader.name().toString();
            if (tag == endTag || tag == QStringLiteral("paragraph")) {
                reader.readNext();
                return true;
            }
            return true;
        }

        if (reader.isCharacters()) {
            appendText(para, reader.text().toString(), currentFormat);
            reader.readNext();
        } else if (reader.isStartElement()) {
            QString tag = reader.name().toString();

            if (stopAtBlocks && isBlockElement(tag) &&
                textObjectOfElement(tag) == TextObject::None) {
                return false;  // a paragraph or a list inside a list item
            }
            if (tag == QStringLiteral("footnote") || tag == QStringLiteral("endnote")) {
                if (tag == QStringLiteral("footnote") && isOldFootnote(reader.attributes())) {
                    // The old footnote on a range of the text (with its number): the text
                    // stays, without a mark
                    reader.readNext();
                    parseInlineContent(reader, para, currentFormat, tag);
                } else {
                    // A note: its number in the format of its place, its text inside it. One
                    // without an id, or with the id of a note read before, gets one of its own.
                    Footnote note = readNoteElement(reader);
                    if (note.id.isEmpty() || m_noteIds.contains(note.id)) {
                        note.id = newFootnoteId(m_noteIds);
                    }
                    m_noteIds.insert(note.id);
                    QTextCharFormat format = currentFormat;
                    setFootnote(format, note);
                    appendObject(para, format);
                    reader.readNext();
                }
            } else if (KmlFormatRegistry::isFormattingTag(tag)) {
                // Apply formatting tag
                QTextCharFormat newFormat = KmlFormatRegistry::applyTagFormat(tag, currentFormat);
                // Read inline style attributes (font, size, color, bg) off the current
                // start element. Must run BEFORE reader.readNext() while the reader is
                // still positioned on this tag, otherwise reader.attributes() no longer
                // refers to it. Covers injected-attribute carriers (b/i/u/s/sub/sup) and
                // the <span> carrier (span is a formatting tag whose applyTagFormat is a
                // no-op, so only the attributes take effect).
                KmlFormatRegistry::applyInlineStyleAttributes(reader.attributes(), newFormat);
                reader.readNext();
                parseInlineContent(reader, para, newFormat, tag);
            } else if (const MetadataTagDef* def = KmlFormatRegistry::getMetadataTagDef(tag)) {
                // Apply metadata with all of its attributes
                QTextCharFormat newFormat = currentFormat;
                newFormat.setProperty(def->propertyId,
                                      KmlFormatRegistry::readMetadataAttributes(reader.attributes()));

                reader.readNext();
                parseInlineContent(reader, para, newFormat, tag);
            } else if (tag == QStringLiteral("anchor")) {
                // An annotation: on the text inside the anchor, or on its place when it
                // holds none. The text of an anchor of an unknown annotation stays plain.
                const QString ref = reader.attributes().value(QStringLiteral("ref")).toString();
                const auto record = m_annotations.constFind(ref);
                const qsizetype start = para.text.size();
                reader.readNext();
                if (record == m_annotations.cend()) {
                    core::Logger::getInstance().warn(
                        "KmlDocumentModel::loadKml: anchor of an unknown annotation '{}'",
                        ref.toStdString());
                    parseInlineContent(reader, para, currentFormat, tag);
                    continue;
                }
                Annotation annotation = *record;
                QTextCharFormat newFormat = currentFormat;
                setAnnotations(newFormat, withAnnotation(annotationsOf(currentFormat), annotation));
                parseInlineContent(reader, para, newFormat, tag);
                if (para.text.size() == start) {
                    annotation.point = true;
                    anchorAfterText(para, annotation);
                }
                m_anchoredIds.insert(ref);
            } else if (tag == QStringLiteral("a")) {
                // A link: its text with its address; without an address the text is plain
                QTextCharFormat newFormat = currentFormat;
                setLinkAddress(newFormat,
                               reader.attributes().value(QStringLiteral("href")).toString().trimmed());
                reader.readNext();
                parseInlineContent(reader, para, newFormat, tag);
            } else if (tag == QStringLiteral("t") || tag == QStringLiteral("text")) {
                // Text run - just parse content
                reader.readNext();
                parseInlineContent(reader, para, currentFormat, tag);
            } else if (tag == QStringLiteral("img")) {
                // An image of the line; one without a file is nothing
                const ImageProperties image = imagePropertiesOfKml(reader.attributes());
                if (!image.source.isEmpty()) {
                    appendImage(para, image, currentFormat);
                }
                reader.skipCurrentElement();
                reader.readNext();
            } else if (tag == QStringLiteral("caption-number")) {
                // The number of a caption; one without a label is nothing, one without an
                // id gets one (cross-references cannot name it yet)
                if (std::optional<CaptionNumberField> field =
                        captionNumberOfKml(reader.attributes())) {
                    if (field->id.isEmpty()) {
                        field->id = newCaptionId(m_captionIds);
                    }
                    m_captionIds.insert(field->id);
                    QTextCharFormat format = currentFormat;
                    setCaptionNumber(format, *field);
                    appendObject(para, format);
                }
                reader.skipCurrentElement();
                reader.readNext();
            } else if (tag == QStringLiteral("cross-reference")) {
                // A cross-reference to a caption; one without a target is nothing
                if (const std::optional<CrossReference> reference =
                        crossReferenceOfKml(reader.attributes())) {
                    QTextCharFormat format = currentFormat;
                    setCrossReference(format, *reference);
                    appendObject(para, format);
                }
                reader.skipCurrentElement();
                reader.readNext();
            } else if (tag == QStringLiteral("field")) {
                // A field of the book, the page, the words or the date; one of a type the
                // program does not know is nothing
                if (const std::optional<TextField> field = textFieldOfKml(reader.attributes())) {
                    QTextCharFormat format = currentFormat;
                    setTextField(format, *field);
                    appendObject(para, format);
                }
                reader.skipCurrentElement();
                reader.readNext();
            } else if (tag == QStringLiteral("br")) {
                // A line break in the paragraph (Shift+Enter): a character of its text, in
                // the format of its place
                appendText(para, QString(QChar(QChar::LineSeparator)), currentFormat);
                reader.skipCurrentElement();
                reader.readNext();
            } else {
                // Unknown element - skip it, together with its end tag (where
                // skipCurrentElement() stops), so the text after it is still parsed
                reader.skipCurrentElement();
                reader.readNext();
            }
        } else {
            reader.readNext();
        }
    }
    return true;
}

} // namespace kalahari::editor
