// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_lists.cpp
/// @brief Export to a Word document: its lists – the look of the levels of each list of a text
///        and the instances that start a level at an item's own number

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/text_lists.h>

#include <QChar>
#include <QString>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace kalahari::editor::exporting::docx {

namespace {

/// The format of a number of a list, as WordprocessingML names it
QString numberFormatValue(ListNumberFormat format) {
    switch (format) {
        case ListNumberFormat::Decimal: return QStringLiteral("decimal");
        case ListNumberFormat::LowerAlpha: return QStringLiteral("lowerLetter");
        case ListNumberFormat::UpperAlpha: return QStringLiteral("upperLetter");
        case ListNumberFormat::LowerRoman: return QStringLiteral("lowerRoman");
        case ListNumberFormat::UpperRoman: return QStringLiteral("upperRoman");
        case ListNumberFormat::Bullet: return QStringLiteral("bullet");
    }
    return QStringLiteral("decimal");
}

/// Where the marks of a level are in their room, as WordprocessingML names it
QString markerAlignmentValue(ListMarkerAlignment alignment) {
    switch (alignment) {
        case ListMarkerAlignment::Center: return QStringLiteral("center");
        case ListMarkerAlignment::Right: return QStringLiteral("right");
        case ListMarkerAlignment::Left: break;
    }
    return QStringLiteral("left");
}

/// The text of a numbered level as Word writes it: its prefix, the numbers of the levels
/// above it the level shows ("%1."), its own number and its suffix: "§ %1.%2."
QString wordLevelText(const ListDefinition& definition, int level) {
    const ListLevel& format = definition.levels.at(static_cast<size_t>(level));
    QString text = format.prefix;
    for (int above = level - std::clamp(format.shownLevels, 0, level); above < level; ++above) {
        if (!definition.levels.at(static_cast<size_t>(above)).isBullet()) {
            text += QStringLiteral("%%1.").arg(above + 1);
        }
    }
    return text + QStringLiteral("%%1").arg(level + 1) + format.suffix;
}

/// The look of a level of a list: its first number, the format of its numbers or its bullet,
/// where its marks are and its indents
QString levelXml(const ListDefinition& definition, int level) {
    const ListLevel& format = definition.levels.at(static_cast<size_t>(level));
    QString text;
    QString runProperties;
    if (format.isBullet()) {
        text = format.bullet.isEmpty() ? QString(QChar(BULLET_DISC)) : format.bullet;
        runProperties = QStringLiteral("<w:rPr><w:rFonts w:hint=\"default\"/></w:rPr>");
    } else {
        text = wordLevelText(definition, level);
    }
    return QStringLiteral("<w:lvl w:ilvl=\"%1\">").arg(level) +
           valueElement("start", number(std::max(0, format.start))) +
           valueElement("numFmt", numberFormatValue(format.format)) +
           valueElement("lvlText", text) +
           valueElement("lvlJc", markerAlignmentValue(format.alignment)) +
           QStringLiteral("<w:pPr><w:ind") + attribute("w:left", number(twips(format.textIndent))) +
           attribute("w:hanging", number(twips(hangingOf(format)))) +
           QStringLiteral("/></w:pPr>") + runProperties + QStringLiteral("</w:lvl>");
}

/// The abstract numbering of a list: the look of its levels
QString abstractNumbering(int abstractId, const ListDefinition& definition) {
    QString xml = QStringLiteral("<w:abstractNum w:abstractNumId=\"%1\">"
                                 "<w:multiLevelType w:val=\"multilevel\"/>")
                      .arg(abstractId);
    for (int level = 0; level < LIST_LEVELS; ++level) {
        xml += levelXml(definition, level);
    }
    return xml + QStringLiteral("</w:abstractNum>");
}

/// The overrides of an instance of a list that starts @p level at @p number, and the levels
/// above it where they are now
QString restartOverrides(const WordList& list, int level, int number) {
    const auto startOverride = [](int overridden, int start) {
        return QStringLiteral("<w:lvlOverride w:ilvl=\"%1\"><w:startOverride w:val=\"%2\"/>"
                              "</w:lvlOverride>")
            .arg(overridden)
            .arg(start);
    };
    QString overrides;
    for (int above = 0; above < level; ++above) {
        if (const int counter = list.counters.at(static_cast<size_t>(above)); counter >= 0) {
            overrides += startOverride(above, counter + 1);
        }
    }
    return overrides + startOverride(level, number);
}

}  // namespace

double hangingOf(const ListLevel& level) {
    return std::max(0.0, level.textIndent - level.markerIndent);
}

QString DocxWriter::listNumbering(size_t item, const ListItem& listItem, int shownNumber) {
    WordList& list = wordListOf(item, listItem);
    const int level = std::clamp(listItem.level, 0, LIST_LEVELS - 1);
    const auto index = static_cast<size_t>(level);
    const ListLevel& format = list.definition.levels.at(index);
    const int last = list.counters.at(index);
    const int expected = last >= 0 ? last + 1 : format.start;
    if (!format.isBullet() && shownNumber >= 0 && shownNumber != expected) {
        // The item has a number of its own: a new instance of the list that starts the level
        // at it
        list.numId = addNumbering(list.abstractId, restartOverrides(list, level, shownNumber));
    }
    list.counters.at(index) = shownNumber >= 0 ? shownNumber : expected;
    for (size_t below = index + 1; below < list.counters.size(); ++below) {
        list.counters.at(below) = -1;
    }
    return QStringLiteral("<w:numPr><w:ilvl w:val=\"%1\"/><w:numId w:val=\"%2\"/></w:numPr>")
        .arg(level)
        .arg(list.numId);
}

WordList& DocxWriter::wordListOf(size_t item, const ListItem& listItem) {
    const auto key = std::make_pair(item, listItem.id);
    if (const auto found = m_lists.find(key); found != m_lists.end()) {
        return found->second;
    }
    WordList list;
    list.definition = listItem.definition;
    list.abstractId = static_cast<int>(m_abstractNums.size());
    m_abstractNums.push_back(abstractNumbering(list.abstractId, list.definition));
    list.numId = addNumbering(list.abstractId, QString());
    return m_lists.emplace(key, list).first->second;
}

int DocxWriter::addNumbering(int abstractId, const QString& overrides) {
    const int numId = static_cast<int>(m_nums.size()) + 1;
    m_nums.push_back(
        QStringLiteral("<w:num w:numId=\"%1\"><w:abstractNumId w:val=\"%2\"/>%3</w:num>")
            .arg(numId)
            .arg(abstractId)
            .arg(overrides));
    return numId;
}

QString DocxWriter::numberingXml() const {
    QString xml = XML_HEAD + QStringLiteral("<w:numbering") + W_NAMESPACES + QStringLiteral(">");
    for (const QString& abstract : m_abstractNums) {
        xml += abstract;
    }
    for (const QString& num : m_nums) {
        xml += num;
    }
    return xml + QStringLiteral("</w:numbering>");
}

}  // namespace kalahari::editor::exporting::docx
