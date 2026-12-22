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

    parseText(reader);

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

void KmlDocumentModel::parseText(QXmlStreamReader& reader)
{
    const QString rootTag = reader.name().toString();
    reader.readNext();
    while (!reader.atEnd()) {
        if (reader.isEndElement() && reader.name() == rootTag) {
            break;
        }
        if (reader.isStartElement()) {
            parseTextLevelElement(reader);
        } else {
            reader.readNext();
        }
    }
}

void KmlDocumentModel::parseTextLevelElement(QXmlStreamReader& reader)
{
    const QString tag = reader.name().toString();
    if (const TextObject object = textObjectOfElement(tag); object != TextObject::None) {
        appendObjectBlock(reader, object);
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
}

void KmlDocumentModel::appendObjectBlock(QXmlStreamReader& reader, TextObject object)
{
    Paragraph para;
    para.object = object;
    if (object == TextObject::SceneBreak) {
        const QXmlStreamAttributes attributes = reader.attributes();
        for (const QString& name : sceneBreakAttributeNames()) {
            if (const QString value = attributes.value(name).toString(); !value.isEmpty()) {
                para.sceneAttributes.insert(name, value);
            }
        }
    }
    m_paragraphs.push_back(std::move(para));
    reader.skipCurrentElement();
    reader.readNext();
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

/// @brief The place of an item <li> of a list's level: its own number and whether it is
///        numbered
ListItem listItemOfKml(const QXmlStreamAttributes& attrs, int id, int level,
                       const ListDefinition& definition)
{
    ListItem place;
    place.id = id;
    place.level = level;
    place.definition = definition;
    bool ok = false;
    const int value = attrs.value(QStringLiteral("value")).toString().trimmed().toInt(&ok);
    if (ok) {
        place.value = std::clamp(value, MIN_LIST_NUMBER, MAX_LIST_NUMBER);
    }
    const QString numbered = attrs.value(QStringLiteral("numbered")).toString().trimmed().toLower();
    place.numbered = numbered != QStringLiteral("false") && numbered != QStringLiteral("0");
    return place;
}

/// @brief The place of the text of an item after a list or a paragraph inside it: of the
///        item's level, without a number
ListItem withoutNumber(ListItem place, const ListDefinition& definition)
{
    place.definition = definition;
    place.value.reset();
    place.numbered = false;
    return place;
}

}  // anonymous namespace

void KmlDocumentModel::parseListItem(QXmlStreamReader& reader, ListReading& list, int level)
{
    Paragraph current;
    readParagraphAttributes(reader, current);
    const ListItem place = listItemOfKml(reader.attributes(), list.id, level, list.definition);
    current.list = place;
    reader.readNext();

    // The item's own paragraph; after a list or a paragraph inside the item, its text goes
    // on in a paragraph of the item's level without a number
    for (bool first = true;; first = false) {
        const bool ended = parseInlineContent(reader, current, QTextCharFormat(),
                                              QStringLiteral("li"), true);
        if (!first) {
            trimLeadingIndentation(current);
        }
        if (ended) {
            if (first || !current.text.trimmed().isEmpty() || !current.startAnnotations.isEmpty()) {
                appendListParagraph(std::move(current), list);
            }
            return;
        }
        parseInListItem(reader, std::move(current), first, place, list);
        current = Paragraph();
        current.list = withoutNumber(place, list.definition);
    }
}

void KmlDocumentModel::parseInListItem(QXmlStreamReader& reader, Paragraph&& text, bool first,
                                       const ListItem& place, ListReading& list)
{
    const QString child = reader.name().toString();
    const bool nested = child == QStringLiteral("ol") || child == QStringLiteral("ul");
    if (!nested && child != QStringLiteral("table") && first && text.text.trimmed().isEmpty() &&
        text.formats.empty()) {
        // A paragraph inside the item: the item's own text when it has none yet
        text.text.clear();
        parseItemParagraph(reader, std::move(text), child, list);
        return;
    }
    trimIndentation(text);
    if (first || !text.text.isEmpty() || !text.startAnnotations.isEmpty()) {
        appendListParagraph(std::move(text), list);
    }
    if (nested) {
        parseList(reader, list, std::min(place.level + 1, LIST_LEVELS - 1));
    } else if (child == QStringLiteral("table")) {
        parseTable(reader);  // a table goes after the item's paragraph
    } else {
        Paragraph para;
        para.list = withoutNumber(place, list.definition);
        parseItemParagraph(reader, std::move(para), child, list);
    }
}

void KmlDocumentModel::parseItemParagraph(QXmlStreamReader& reader, Paragraph&& para,
                                          const QString& tag, ListReading& list)
{
    const std::optional<ListItem> keptPlace = para.list;
    readParagraphAttributes(reader, para);
    para.list = keptPlace;
    reader.readNext();
    parseInlineContent(reader, para, QTextCharFormat(), tag);
    appendListParagraph(std::move(para), list);
}

} // namespace kalahari::editor
