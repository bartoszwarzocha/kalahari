// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_lists.cpp
/// @brief Import of a Word document (DOCX): its lists, their levels, numbers and bullets

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/text_lists.h>

#include <QChar>
#include <QHash>
#include <QLatin1String>
#include <QRegularExpression>
#include <QString>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

/// The levels of a list without numbers
using NoNumbers = std::array<bool, LIST_LEVELS>;

/// The characters of Word's bullets (also those of Symbol and Wingdings) and the bullets they
/// show
constexpr std::array<std::pair<char16_t, char16_t>, 17> WORD_BULLETS{{
    {0xF0B7, BULLET_DISC},   {0xF0B6, BULLET_DISC},   {0x2022, BULLET_DISC},
    {u'o', BULLET_CIRCLE},   {0xF06F, BULLET_CIRCLE}, {0xF0A7, BULLET_SQUARE},
    {0xF06E, BULLET_SQUARE}, {0x25AA, BULLET_SQUARE}, {0x25A0, BULLET_SQUARE},
    {u'-', BULLET_DASH},     {0x2013, BULLET_DASH},   {0x2014, BULLET_DASH},
    {0xF02D, BULLET_DASH},   {0xF0FC, BULLET_CHECK},  {0x2713, BULLET_CHECK},
    {0xF0D8, BULLET_ARROW},  {0x27A2, BULLET_ARROW},
}};

/// The bullet of a list's level of Word: its text, the characters of Symbol and Wingdings as
/// the bullets they show
QString bulletOf(const QString& text) {
    if (text.isEmpty()) {
        return {QChar(BULLET_DISC)};
    }
    const char16_t ch = text.at(0).unicode();
    for (const auto& [word, bullet] : WORD_BULLETS) {
        if (word == ch) {
            return {QChar(bullet)};
        }
    }
    return {QChar(ch >= PRIVATE_USE_FIRST && ch <= PRIVATE_USE_LAST ? BULLET_DISC : ch)};
}

/// The prefix, the levels above shown and the suffix of a numbered level from Word's text of
/// it ("§ %1.%2."): the text before its first number, how many numbers go before its own and
/// the text after its own; a text without numbers gives the suffix "."
void readLevelText(const QString& text, int level, ListLevel& format) {
    static const QRegularExpression number(QStringLiteral("%[1-9]"));
    format.bullet.clear();
    format.prefix.clear();
    format.shownLevels = 0;
    qsizetype first = -1;
    qsizetype afterLast = -1;
    int numbers = 0;
    QRegularExpressionMatchIterator matches = number.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        if (first < 0) {
            first = match.capturedStart();
        }
        afterLast = match.capturedEnd();
        ++numbers;
    }
    if (numbers == 0) {
        format.suffix = QStringLiteral(".");
        return;
    }
    format.prefix = text.left(first);
    format.suffix = text.mid(afterLast);
    format.shownLevels = std::clamp(numbers - 1, 0, level);
}

/// The format of the numbers of Word's w:numFmt
ListNumberFormat numberFormatOf(const QString& format) {
    static const QHash<QString, ListNumberFormat> formats{
        {QStringLiteral("lowerLetter"), ListNumberFormat::LowerAlpha},
        {QStringLiteral("upperLetter"), ListNumberFormat::UpperAlpha},
        {QStringLiteral("lowerRoman"), ListNumberFormat::LowerRoman},
        {QStringLiteral("upperRoman"), ListNumberFormat::UpperRoman},
        {QStringLiteral("bullet"), ListNumberFormat::Bullet},
    };
    return formats.value(format, ListNumberFormat::Decimal);
}

/// A level of a list of its w:lvl
void readLevel(const Node& level, ListDefinition& definition, NoNumbers& noNumbers) {
    const int index = level.attr("ilvl"_L1).toInt();
    if (index < 0 || index >= LIST_LEVELS) {
        return;
    }
    ListLevel& format = definition.levels.at(static_cast<size_t>(index));
    const QString numberFormat = level.value("numFmt"_L1);
    const QString text = level.value("lvlText"_L1);
    if (const std::optional<double> start = numberOf(level.value("start"_L1))) {
        format.start = std::max(0, static_cast<int>(*start));
    }
    format.format = numberFormatOf(numberFormat);
    if (format.format == ListNumberFormat::Bullet) {
        format.bullet = bulletOf(text);
        return;
    }
    noNumbers.at(static_cast<size_t>(index)) = numberFormat == QLatin1String("none");
    readLevelText(text, index, format);
}

/// A level of a list of its w:lvlOverride: its own level, its own first number
void readLevelOverride(const Node& levelOverride, ListDefinition& definition,
                       NoNumbers& noNumbers) {
    if (const Node* level = levelOverride.child("lvl"_L1)) {
        readLevel(*level, definition, noNumbers);
    }
    const int index = levelOverride.attr("ilvl"_L1).toInt();
    if (const std::optional<double> start = numberOf(levelOverride.value("startOverride"_L1));
        start && index >= 0 && index < LIST_LEVELS) {
        definition.levels.at(static_cast<size_t>(index)).start =
            std::max(0, static_cast<int>(*start));
    }
}

/// The levels of Word's list: of its abstract list (nullptr: none), then its own
void readLevels(const Node* abstract, const Node& num, ListDefinition& definition,
                NoNumbers& noNumbers) {
    if (abstract != nullptr) {
        for (const Node& level : abstract->children) {
            if (level.is("lvl"_L1)) {
                readLevel(level, definition, noNumbers);
            }
        }
    }
    for (const Node& levelOverride : num.children) {
        if (levelOverride.is("lvlOverride"_L1)) {
            readLevelOverride(levelOverride, definition, noNumbers);
        }
    }
}

}  // namespace

void Lists::read(const Package& package, const Relationships& rels) {
    m_xml = package.readXml(
        partOfType(rels, "/numbering"_L1, QStringLiteral("word/numbering.xml")));
    if (!m_xml) {
        return;
    }
    for (const Node& node : m_xml->children) {
        if (node.is("abstractNum"_L1)) {
            m_abstractNums.insert(node.attr("abstractNumId"_L1), &node);
        } else if (node.is("num"_L1)) {
            m_nums.insert(node.attr("numId"_L1), &node);
        }
    }
}

void Lists::setList(ImportBlock& block, const QString& numId, int level,
                    std::vector<ListDefinition>& lists) {
    block.list = listOf(numId, lists);
    if (block.list >= 0) {
        block.listLevel = std::clamp(level, 0, LIST_LEVELS - 1);
        block.numbered = !m_noNumbers.at(static_cast<size_t>(block.list))
                              .at(static_cast<size_t>(block.listLevel));
    }
}

int Lists::listOf(const QString& numId, std::vector<ListDefinition>& lists) {
    if (numId.isEmpty() || numId == QLatin1String("0") || !m_nums.contains(numId)) {
        return -1;
    }
    if (const auto known = m_lists.constFind(numId); known != m_lists.constEnd()) {
        return known.value();
    }
    const Node* num = m_nums.value(numId);
    ListDefinition definition = ListDefinition::numbered();
    NoNumbers noNumbers{};
    readLevels(m_abstractNums.value(num->value("abstractNumId"_L1)), *num, definition, noNumbers);
    const int list = static_cast<int>(lists.size());
    lists.push_back(definition);
    m_noNumbers.push_back(noNumbers);
    m_lists.insert(numId, list);
    return list;
}

}  // namespace kalahari::editor::docx
