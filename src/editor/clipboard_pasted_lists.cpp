// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_pasted_lists.cpp
/// @brief The lists of HTML that Qt has read, and Word's list items: the lists of the editor
///        they are, and their KML

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/text_lists.h>

#include <QChar>
#include <QHash>
#include <QLatin1Char>
#include <QString>
#include <QTextBlock>
#include <QTextList>
#include <QTextListFormat>

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::clipboard {

namespace {

/// @brief The bullet of a list of bullets of HTML: a list of discs in a list has the circle
///        and then the square of a browser
QChar bulletOf(const QTextListFormat& format)
{
    switch (format.style()) {
        case QTextListFormat::ListCircle:
            return BULLET_CIRCLE;
        case QTextListFormat::ListSquare:
            return BULLET_SQUARE;
        default:
            break;
    }
    if (format.indent() == 2) {
        return BULLET_CIRCLE;
    }
    return format.indent() > 2 ? BULLET_SQUARE : BULLET_DISC;
}

/// @brief The format of the numbers or bullets of a level of a list read from HTML
ListNumberFormat numberFormatOf(QTextListFormat::Style style)
{
    switch (style) {
        case QTextListFormat::ListDisc:
        case QTextListFormat::ListCircle:
        case QTextListFormat::ListSquare:
            return ListNumberFormat::Bullet;
        case QTextListFormat::ListLowerAlpha:
            return ListNumberFormat::LowerAlpha;
        case QTextListFormat::ListUpperAlpha:
            return ListNumberFormat::UpperAlpha;
        case QTextListFormat::ListLowerRoman:
            return ListNumberFormat::LowerRoman;
        case QTextListFormat::ListUpperRoman:
            return ListNumberFormat::UpperRoman;
        default:
            return ListNumberFormat::Decimal;
    }
}

/// @brief The kind of a level of a list of HTML
ListKind levelKindOf(QTextListFormat::Style style)
{
    return numberFormatOf(style) == ListNumberFormat::Bullet ? ListKind::Bulleted
                                                             : ListKind::Numbered;
}

/// @brief The format of a level of a list read from HTML: the format of a QTextList
ListLevel listLevelOf(const QTextListFormat& format, ListKind kind, int level)
{
    ListLevel result = ListDefinition::defaultLevel(kind, level);
    result.format = numberFormatOf(format.style());
    if (result.isBullet()) {
        result.bullet = QString(bulletOf(format));
    } else {
        const QString suffix = format.numberSuffix();
        result.suffix = suffix == QStringLiteral(")") ? suffix : QStringLiteral(".");
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        result.start = std::clamp(format.start(), MIN_LIST_NUMBER, MAX_LIST_NUMBER);
#endif
    }
    return result;
}

/// @brief Whether a level had roman numbers
bool hadRomanNumbers(const std::optional<ListLevel>& known)
{
    return known && (known->format == ListNumberFormat::LowerRoman ||
                     known->format == ListNumberFormat::UpperRoman);
}

/// @brief Whether a level had letters
bool hadLetters(const std::optional<ListLevel>& known)
{
    return known && (known->format == ListNumberFormat::LowerAlpha ||
                     known->format == ListNumberFormat::UpperAlpha);
}

/// @brief The formats the number of Word's list item may have, in the order they are tried:
///        roman numbers before letters where the level had them, or where it had no letters
///        and the number looks roman: "i", "ii", "iv" (a single "v" or "x" is a letter)
std::vector<ListNumberFormat> numberFormatsFor(const QString& number,
                                               const std::optional<ListLevel>& known)
{
    const bool romanLooks = number.size() > 1 || number.compare(u"i", Qt::CaseInsensitive) == 0;
    if (hadRomanNumbers(known) || (!hadLetters(known) && romanLooks)) {
        return {ListNumberFormat::Decimal, ListNumberFormat::LowerRoman,
                ListNumberFormat::UpperRoman, ListNumberFormat::LowerAlpha,
                ListNumberFormat::UpperAlpha};
    }
    return {ListNumberFormat::Decimal, ListNumberFormat::LowerAlpha, ListNumberFormat::UpperAlpha,
            ListNumberFormat::LowerRoman, ListNumberFormat::UpperRoman};
}

/// @brief The number of Word's list item: its format, its value and the text after it
struct WordNumber {
    ListNumberFormat format = ListNumberFormat::Decimal;  ///< Digits, letters, roman numbers
    int value = 0;                                        ///< The number
    QString suffix;                                       ///< "." or ")"
};

/// @brief The number a mark of Word's list item is: "1." "a)" "iv." "(1)"; nothing for a
///        bullet
std::optional<WordNumber> wordNumberOf(const QString& mark, const std::optional<ListLevel>& known)
{
    QString number = mark.trimmed();
    if (!number.endsWith(u'.') && !number.endsWith(u')')) {
        return std::nullopt;
    }
    const QString suffix = number.right(1);
    number.chop(1);
    if (number.startsWith(u'(')) {
        number.remove(0, 1);
    }
    if (number.isEmpty()) {
        return std::nullopt;
    }
    for (const ListNumberFormat format : numberFormatsFor(number, known)) {
        if (const std::optional<int> value = listNumberFromText(number, format);
            value && listNumberText(*value, format) == number) {
            return WordNumber{.format = format, .value = *value, .suffix = suffix};
        }
    }
    return std::nullopt;
}

/// @brief The bullet a mark of Word's list item shows: Word writes the characters of Symbol
///        and Wingdings in their fonts
QString wordBulletOf(const QString& mark)
{
    static const QHash<QString, QChar> bullets = {
        {QStringLiteral("·"), QChar(BULLET_DISC)},   {QStringLiteral("•"), QChar(BULLET_DISC)},
        {QStringLiteral("o"), QChar(BULLET_CIRCLE)}, {QStringLiteral("◦"), QChar(BULLET_CIRCLE)},
        {QStringLiteral("§"), QChar(BULLET_SQUARE)}, {QStringLiteral("▪"), QChar(BULLET_SQUARE)},
        {QStringLiteral("-"), QChar(BULLET_DASH)},   {QStringLiteral("–"), QChar(BULLET_DASH)},
        {QStringLiteral("ü"), QChar(BULLET_CHECK)},  {QStringLiteral("✓"), QChar(BULLET_CHECK)},
        {QStringLiteral("Ø"), QChar(BULLET_ARROW)},  {QStringLiteral("➢"), QChar(BULLET_ARROW)}};
    const QString bullet = mark.trimmed();
    if (bullets.contains(bullet)) {
        return {bullets.value(bullet)};
    }
    return bullet.isEmpty() ? QString(QChar(BULLET_DISC)) : bullet;
}

/// @brief The first item of a level of Word's list: the level's format, which starts at the
///        item's number (-1 for a bullet); the first level's sets the kind of the levels
///        below that the list has not had yet
void setFirstWordLevel(std::map<int, ListLevel>& seen, ListDefinition& definition, int level,
                       ListLevel format, int number)
{
    if (number >= 0) {
        format.start = number;
    }
    seen[level] = format;
    definition.levels.at(static_cast<size_t>(level)) = format;
    if (level > 0) {
        return;
    }
    const ListKind kind = format.isBullet() ? ListKind::Bulleted : ListKind::Numbered;
    for (int below = 1; below < LIST_LEVELS; ++below) {
        if (!seen.contains(below)) {
            definition.levels.at(static_cast<size_t>(below)) =
                ListDefinition::defaultLevel(kind, below);
        }
    }
}

}  // namespace

QString listMarker(const QTextList& list, const QTextBlock& block)
{
    if (levelKindOf(list.format().style()) == ListKind::Bulleted) {
        return {bulletOf(list.format())};
    }
    return list.itemText(block);  // "1.", "a.", "i."...
}

std::pair<ListLevel, int> wordListLevelOf(const QString& mark, ListKind kind, int level,
                                          const std::optional<ListLevel>& known)
{
    ListLevel result = known.value_or(ListDefinition::defaultLevel(kind, level));
    if (const std::optional<WordNumber> number = wordNumberOf(mark, known)) {
        result.format = number->format;
        result.suffix = number->suffix;
        result.bullet.clear();
        return {result, number->value};
    }
    result.format = ListNumberFormat::Bullet;
    result.suffix = QStringLiteral(".");
    result.bullet = wordBulletOf(mark);
    return {result, -1};
}

// =============================================================================
// The lists of the KML written
// =============================================================================

void PastedLists::startItem(const ListItem& item, const QString& attributes, QString& kml)
{
    closeUntil(item, kml);
    openLevels(item, kml);
    m_listId = item.id;
    kml += QStringLiteral("<li") + attributes;
    if (const std::optional<int> value = item.value) {
        kml += QStringLiteral(" value=\"") + QString::number(*value) + QLatin1Char('"');
    }
    kml += QLatin1Char('>');
    m_open.back().itemOpen = true;
}

void PastedLists::closeAll(QString& kml)
{
    while (!m_open.empty()) {
        closeLast(kml);
    }
}

void PastedLists::closeLast(QString& kml)
{
    if (m_open.back().itemOpen) {
        kml += QStringLiteral("</li>");
    }
    kml += QStringLiteral("</") + kmlListElementOf(m_open.back().format) + QLatin1Char('>');
    m_open.pop_back();
}

/// @brief Close the lists an item does not go on in: those of another list, of the levels
///        below its own, and of its own level in another format; the item of its own level
void PastedLists::closeUntil(const ListItem& item, QString& kml)
{
    if (!m_open.empty() && m_listId != item.id) {
        closeAll(kml);
    }
    while (!m_open.empty() && m_open.back().level > item.level) {
        closeLast(kml);
    }
    if (m_open.empty() || m_open.back().level != item.level) {
        return;
    }
    if (m_open.back().format != item.levelFormat()) {
        closeLast(kml);
    } else if (m_open.back().itemOpen) {
        kml += QStringLiteral("</li>");
        m_open.back().itemOpen = false;
    }
}

/// @brief Open the lists of an item's levels that are not open
void PastedLists::openLevels(const ListItem& item, QString& kml)
{
    const int first = m_open.empty() ? 0 : m_open.back().level + 1;
    for (int level = first; level <= item.level; ++level) {
        const ListLevel& format = item.definition.levels.at(static_cast<size_t>(level));
        kml += QLatin1Char('<') + kmlListElementOf(format) + listLevelToKml(format, level) +
               QLatin1Char('>');
        m_open.push_back({.level = level, .format = format, .itemOpen = false});
    }
}

// =============================================================================
// The list items of the HTML read
// =============================================================================

/// @brief The list item a block of HTML is: an item of a list of HTML, or of Word's list
///        (PastedText::wordMark)
std::optional<ListItem> PastedKml::listItemOf(const QTextBlock& block, const PastedText& text)
{
    if (const QTextList* list = block.textList()) {
        return htmlListItem(*list);
    }
    if (text.wordList < 0) {
        return std::nullopt;
    }
    return wordListItem(text);
}

/// @brief An item of a list of HTML: a list in an item of another one (indent 2 and more)
///        is a level of that one
ListItem PastedKml::htmlListItem(const QTextList& list)
{
    ListItem item;
    const QTextListFormat format = list.format();
    item.level = std::clamp(format.indent() - 1, 0, LIST_LEVELS - 1);
    if (item.level == 0 || m_topListId == 0) {
        auto known = m_htmlListIds.find(&list);
        if (known == m_htmlListIds.end()) {
            known = m_htmlListIds.emplace(&list, ++m_listCount).first;
        }
        m_topListId = known->second;
    }
    item.id = m_topListId;
    const std::optional<ListKind> kind =
        item.level == 0 ? std::optional<ListKind>(levelKindOf(format.style())) : std::nullopt;
    ListDefinition& definition = definitionOf(item.id, kind);
    definition.levels.at(static_cast<size_t>(item.level)) =
        listLevelOf(format, definition.kind(), item.level);
    item.definition = definition;
    return item;
}

/// @brief An item of Word's list: its format and number from its number or bullet
ListItem PastedKml::wordListItem(const PastedText& text)
{
    ListItem item;
    item.level = std::clamp(text.wordLevel, 0, LIST_LEVELS - 1);
    auto known = m_wordListIds.find(text.wordList);
    if (known == m_wordListIds.end()) {
        known = m_wordListIds.emplace(text.wordList, ++m_listCount).first;
    }
    item.id = known->second;
    WordLevels& levels = m_wordLevels[item.id];
    const auto seen = levels.formats.find(item.level);
    const std::optional<ListLevel> before =
        seen != levels.formats.end() ? std::optional<ListLevel>(seen->second) : std::nullopt;
    const std::optional<ListKind> firstKind =
        m_definitions.contains(item.id) ? std::nullopt
                                        : std::optional<ListKind>(ListKind::Numbered);
    ListDefinition& definition = definitionOf(item.id, firstKind);
    const auto [format, number] =
        wordListLevelOf(text.wordMark, definition.kind(), item.level, before);
    // The items of the levels below start their numbers again
    std::erase_if(levels.next, [&item](const auto& next) { return next.first > item.level; });
    if (!before) {
        setFirstWordLevel(levels.formats, definition, item.level, format, number);
    }
    const ListLevel& levelFormat = definition.levels.at(static_cast<size_t>(item.level));
    if (number >= 0 && !levelFormat.isBullet()) {
        const auto next = levels.next.find(item.level);
        const int expected = next != levels.next.end() ? next->second : levelFormat.start;
        if (number != expected) {
            item.value = number;
        }
        levels.next[item.level] = number + 1;
    }
    item.definition = definition;
    return item;
}

/// @brief The formats of the levels of a pasted list; a new list of @p kind (numbered
///        without one) gets the default formats of its kind
ListDefinition& PastedKml::definitionOf(int id, std::optional<ListKind> kind)
{
    auto known = m_definitions.find(id);
    if (known == m_definitions.end()) {
        known = m_definitions
                    .emplace(id, ListDefinition::ofKind(kind.value_or(ListKind::Numbered)))
                    .first;
    }
    return known->second;
}

}  // namespace kalahari::editor::clipboard
