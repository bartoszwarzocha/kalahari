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
#include <variant>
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
    TextReading text;
    text.open.emplace_back(RootElement{});
    reader.readNext();
    while (!text.open.empty()) {
        BlockStep step = std::visit(
            [this, &reader, &text](auto& block) { return this->readIn(reader, text, block); },
            text.open.back());
        if (step.ended) {
            text.open.pop_back();
        } else if (step.inner) {
            text.open.push_back(std::move(*step.inner));
        }
    }
}

bool KmlDocumentModel::toNextElement(QXmlStreamReader& reader)
{
    while (!reader.atEnd() && !reader.isStartElement() && !reader.isEndElement()) {
        reader.readNext();
    }
    return reader.isStartElement();
}

void KmlDocumentModel::readEnd(QXmlStreamReader& reader)
{
    if (reader.isEndElement()) {
        reader.readNext();
    }
}

void KmlDocumentModel::skipElement(QXmlStreamReader& reader)
{
    reader.skipCurrentElement();
    reader.readNext();
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     const RootElement& /*root*/)
{
    if (!toNextElement(reader)) {
        return BlockStep::end();  // the root's end: the reader stays on it
    }
    const QString tag = reader.name().toString();
    if (const TextObject object = textObjectOfElement(tag); object != TextObject::None) {
        appendObjectBlock(reader, object);
    } else if (isListElement(tag)) {
        return BlockStep::into(openList(reader, text));
    } else if (tag == QStringLiteral("table")) {
        return BlockStep::into(openTable(reader, text));
    } else if (isBlockElement(tag)) {
        Paragraph para;
        parseParagraphElement(reader, para);
        m_paragraphs.push_back(std::move(para));
    } else if (parseSection(tag, reader)) {
        reader.readNext();  // past its end element, where it stops
    } else {
        skipElement(reader);
    }
    return {};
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
    if (tag == QStringLiteral("p") || tag == QStringLiteral("paragraph") || isListElement(tag) ||
        tag == QStringLiteral("table")) {
        return true;
    }
    return headingLevelOfElement(tag) > 0 || textObjectOfElement(tag.toString()) != TextObject::None;
}

bool KmlDocumentModel::isListElement(QStringView tag)
{
    return tag == QStringLiteral("ol") || tag == QStringLiteral("ul");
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

KmlDocumentModel::ListElement KmlDocumentModel::openList(QXmlStreamReader& reader,
                                                     TextReading& text)
{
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
    text.lists.push_back(std::move(list));
    return openListLevel(reader, text.lists.back(), 0);
}

KmlDocumentModel::ListElement KmlDocumentModel::openListLevel(QXmlStreamReader& reader,
                                                          ListReading& list, int level)
{
    const int index = std::min(level, LIST_LEVELS - 1);
    list.definition.levels.at(static_cast<size_t>(index)) =
        listLevelFromKml(reader.name() == QStringLiteral("ol"), reader.attributes(), index);
    list.knownLevels |= 1U << static_cast<unsigned>(index);
    reader.readNext();
    return ListElement{.level = index};
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     const ListElement& element)
{
    // Text between its elements (the indentation of the KML) and elements it does not hold
    // are skipped
    if (!toNextElement(reader)) {
        readEnd(reader);
        if (element.level == 0) {
            endList(text);  // the list's own element
        }
        return BlockStep::end();
    }
    const QStringView child = reader.name();
    if (child == QStringLiteral("li")) {
        return BlockStep::into(openItem(reader, text.lists.back(), element.level));
    }
    if (isListElement(child)) {
        return BlockStep::into(openListLevel(reader, text.lists.back(), element.level + 1));
    }
    skipElement(reader);
    return {};
}

void KmlDocumentModel::endList(TextReading& text)
{
    const ListReading& list = text.lists.back();
    for (const auto& [index, known] : list.items) {
        std::optional<ListItem>& listItem = m_paragraphs[index].list;
        if (!listItem) {
            continue;
        }
        for (size_t level = 0; level < list.definition.levels.size(); ++level) {
            if ((known & (1U << level)) == 0) {
                listItem->definition.levels.at(level) = list.definition.levels.at(level);
            }
        }
    }
    m_lastListId = std::max(m_lastListId, list.id);
    m_lastListDefinition = list.definition;
    text.lists.pop_back();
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

KmlDocumentModel::ItemElement KmlDocumentModel::openItem(QXmlStreamReader& reader,
                                                     const ListReading& list, int level)
{
    ItemElement item;
    readParagraphAttributes(reader, item.paragraph);
    item.place = listItemOfKml(reader.attributes(), list.id, level, list.definition);
    item.paragraph.list = item.place;
    reader.readNext();
    return item;
}

KmlDocumentModel::BlockStep KmlDocumentModel::readIn(QXmlStreamReader& reader, TextReading& text,
                                                     ItemElement& item)
{
    ListReading& list = text.lists.back();
    if (item.afterBlock) {
        item.paragraph = Paragraph();
        item.paragraph.list = withoutNumber(item.place, list.definition);
    }
    const bool ended = parseInlineContent(reader, item.paragraph, QTextCharFormat(),
                                          QStringLiteral("li"), true);
    if (item.afterBlock) {
        trimLeadingIndentation(item.paragraph);
    }
    if (!ended) {
        return readBlockInItem(reader, text, item);
    }
    if (!item.afterBlock || !item.paragraph.text.trimmed().isEmpty() ||
        !item.paragraph.startAnnotations.isEmpty()) {
        appendListParagraph(std::move(item.paragraph), list);
    }
    return BlockStep::end();
}

KmlDocumentModel::BlockStep KmlDocumentModel::readBlockInItem(QXmlStreamReader& reader,
                                                              TextReading& text, ItemElement& item)
{
    ListReading& list = text.lists.back();
    Paragraph& before = item.paragraph;
    const QString child = reader.name().toString();
    const bool first = !std::exchange(item.afterBlock, true);
    const bool paragraph = !isListElement(child) && child != QStringLiteral("table");
    if (paragraph && first && before.text.trimmed().isEmpty() && before.formats.empty()) {
        // A paragraph inside the item: the item's own text when it has none yet
        before.text.clear();
        parseItemParagraph(reader, std::move(before), child, list);
        return {};
    }
    trimIndentation(before);
    if (first || !before.text.isEmpty() || !before.startAnnotations.isEmpty()) {
        appendListParagraph(std::move(before), list);
    }
    return readBlockAfterItemText(reader, text, item.place, child);
}

KmlDocumentModel::BlockStep KmlDocumentModel::readBlockAfterItemText(QXmlStreamReader& reader,
                                                                     TextReading& text,
                                                                     const ListItem& place,
                                                                     const QString& tag)
{
    ListReading& list = text.lists.back();
    if (isListElement(tag)) {
        return BlockStep::into(openListLevel(reader, list, place.level + 1));
    }
    if (tag == QStringLiteral("table")) {
        return BlockStep::into(openTable(reader, text));  // after the item's paragraph
    }
    Paragraph para;
    para.list = withoutNumber(place, list.definition);
    parseItemParagraph(reader, std::move(para), tag, list);
    return {};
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
