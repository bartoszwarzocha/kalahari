// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_lists.cpp
/// @brief Bulleted and numbered lists: items, formats of the levels, numbers

#include <kalahari/editor/text_lists.h>

#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>

#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QXmlStreamAttributes>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace kalahari::editor {

namespace {

/// Letters of the alphabetic numbers
constexpr int ALPHABET_LETTERS = 26;

/// Roman numerals from the largest, with their values
struct RomanNumeral {
    int value;
    const char* lower;
};
constexpr std::array<RomanNumeral, 13> ROMAN_NUMERALS = {{
    {.value = 1000, .lower = "m"},
    {.value = 900, .lower = "cm"},
    {.value = 500, .lower = "d"},
    {.value = 400, .lower = "cd"},
    {.value = 100, .lower = "c"},
    {.value = 90, .lower = "xc"},
    {.value = 50, .lower = "l"},
    {.value = 40, .lower = "xl"},
    {.value = 10, .lower = "x"},
    {.value = 9, .lower = "ix"},
    {.value = 5, .lower = "v"},
    {.value = 4, .lower = "iv"},
    {.value = 1, .lower = "i"},
}};

/// Separators of the definition's text: of the levels and of the parts of a level
constexpr QChar LEVEL_SEPARATOR = QLatin1Char(';');
constexpr QChar PART_SEPARATOR = QLatin1Char(',');

/// Parts of a level in the definition's text, in their order; a level with a prefix or with
/// numbers of the levels above it has two more: the prefix and how many levels it shows
constexpr int FORMAT_PART = 0;
constexpr int TEXT_PART = 1;  ///< The bullet or the suffix
constexpr int START_PART = 2;
constexpr int MARKER_INDENT_PART = 3;
constexpr int TEXT_INDENT_PART = 4;
constexpr int ALIGNMENT_PART = 5;
constexpr int LEVEL_PARTS = 6;
constexpr int PREFIX_PART = 6;
constexpr int SHOWN_LEVELS_PART = 7;

/// What goes after the number of a level above in an item's number: 1.2.
constexpr QChar LEVEL_NUMBER_SEPARATOR = QLatin1Char('.');

/// How many levels make the name of a list (listDefinitionSummary())
constexpr int SUMMARY_LEVELS = 3;

/// The bullets of <ul type="...">, by name
struct BulletName {
    const char* name;
    char16_t bullet;
};
constexpr std::array<BulletName, 6> BULLET_NAMES = {{
    {.name = "disc", .bullet = BULLET_DISC},
    {.name = "circle", .bullet = BULLET_CIRCLE},
    {.name = "square", .bullet = BULLET_SQUARE},
    {.name = "dash", .bullet = BULLET_DASH},
    {.name = "check", .bullet = BULLET_CHECK},
    {.name = "arrow", .bullet = BULLET_ARROW},
}};

/// Code of a number format in the definition's text and in <ol type="...">
QString formatCode(ListNumberFormat format) {
    switch (format) {
        case ListNumberFormat::Decimal:
            return QStringLiteral("1");
        case ListNumberFormat::LowerAlpha:
            return QStringLiteral("a");
        case ListNumberFormat::UpperAlpha:
            return QStringLiteral("A");
        case ListNumberFormat::LowerRoman:
            return QStringLiteral("i");
        case ListNumberFormat::UpperRoman:
            return QStringLiteral("I");
        case ListNumberFormat::Bullet:
            return QStringLiteral("b");
    }
    return QStringLiteral("1");
}

/// The number format of a code; nothing for an unknown one
std::optional<ListNumberFormat> formatOfCode(const QString& code) {
    for (const ListNumberFormat format :
         {ListNumberFormat::Decimal, ListNumberFormat::LowerAlpha, ListNumberFormat::UpperAlpha,
          ListNumberFormat::LowerRoman, ListNumberFormat::UpperRoman, ListNumberFormat::Bullet}) {
        if (formatCode(format) == code) {
            return format;
        }
    }
    return std::nullopt;
}

QString alignmentCode(ListMarkerAlignment alignment) {
    switch (alignment) {
        case ListMarkerAlignment::Center:
            return QStringLiteral("center");
        case ListMarkerAlignment::Right:
            return QStringLiteral("right");
        case ListMarkerAlignment::Left:
            break;
    }
    return QStringLiteral("left");
}

ListMarkerAlignment alignmentOfCode(const QString& code) {
    if (code == QLatin1String("center")) {
        return ListMarkerAlignment::Center;
    }
    if (code == QLatin1String("right")) {
        return ListMarkerAlignment::Right;
    }
    return ListMarkerAlignment::Left;
}

/// The default indents of a level: the number one step further in than the level above,
/// the text one step further than the number
void setDefaultIndents(ListLevel& format, int level) {
    format.markerIndent = LIST_INDENT_STEP * (level + 1);
    format.textIndent = LIST_INDENT_STEP * (level + 2);
}

QString percentEncoded(const QString& text) {
    return QString::fromLatin1(QUrl::toPercentEncoding(text));
}

QString percentDecoded(const QString& text) {
    return QUrl::fromPercentEncoding(text.toLatin1());
}

/// A number of a part of the definition's text, or @p fallback
qreal numberOfPart(const QString& part, qreal fallback) {
    bool ok = false;
    const qreal value = part.toDouble(&ok);
    return ok && std::isfinite(value) ? value : fallback;
}

/// The first grapheme of a text: a bullet is one character, also one of a surrogate pair or
/// with combining marks
QString firstCharacter(const QString& text) {
    if (text.isEmpty()) {
        return text;
    }
    qsizetype length = text.at(0).isHighSurrogate() && text.size() > 1 ? 2 : 1;
    while (length < text.size() && text.at(length).isMark()) {
        ++length;
    }
    return text.left(length);
}

/// An attribute's value, or empty without one
QString attributeOf(const QXmlStreamAttributes& attributes, const char* name) {
    return attributes.value(QLatin1String(name)).toString();
}

/// The bullet of a level by its place @p cycle in each three levels: a disc, a circle, a square
char16_t cycleBullet(int cycle) {
    switch (cycle) {
        case 0:
            return BULLET_DISC;
        case 1:
            return BULLET_CIRCLE;
        default:
            return BULLET_SQUARE;
    }
}

/// The numbers of a level by its place @p cycle in each three levels: 1, a, i
ListNumberFormat cycleNumberFormat(int cycle) {
    switch (cycle) {
        case 0:
            return ListNumberFormat::Decimal;
        case 1:
            return ListNumberFormat::LowerAlpha;
        default:
            return ListNumberFormat::LowerRoman;
    }
}

}  // namespace

// =============================================================================
// Formats of the levels
// =============================================================================

ListLevel ListDefinition::defaultLevel(ListKind kind, int level) {
    ListLevel format;
    const int cycle = level % 3;
    if (kind == ListKind::Bulleted) {
        format.format = ListNumberFormat::Bullet;
        format.suffix.clear();
        format.bullet = QChar(cycleBullet(cycle));
    } else {
        format.format = cycleNumberFormat(cycle);
        format.suffix = cycle == 1 ? QStringLiteral(")") : QStringLiteral(".");
    }
    setDefaultIndents(format, level);
    return format;
}

ListDefinition ListDefinition::ofKind(ListKind kind) {
    ListDefinition definition;
    for (int level = 0; level < LIST_LEVELS; ++level) {
        definition.levels[static_cast<size_t>(level)] = defaultLevel(kind, level);
    }
    return definition;
}

ListDefinition ListDefinition::numbered() {
    return ofKind(ListKind::Numbered);
}

ListDefinition ListDefinition::bulleted() {
    return ofKind(ListKind::Bulleted);
}

ListKind ListDefinition::kind() const {
    return levels[0].isBullet() ? ListKind::Bulleted : ListKind::Numbered;
}

QString ListDefinition::toString() const {
    QStringList parts;
    parts.reserve(LIST_LEVELS);
    for (const ListLevel& level : levels) {
        const QString text = level.isBullet() ? level.bullet : level.suffix;
        QStringList levelParts{formatCode(level.format), percentEncoded(text),
                               QString::number(level.start), kmlNumber(level.markerIndent),
                               kmlNumber(level.textIndent), alignmentCode(level.alignment)};
        // The two more parts only when they say something: the texts of earlier lists stay
        if (!level.isBullet() && (!level.prefix.isEmpty() || level.shownLevels > 0)) {
            levelParts << percentEncoded(level.prefix) << QString::number(level.shownLevels);
        }
        parts.append(levelParts.join(PART_SEPARATOR));
    }
    return parts.join(LEVEL_SEPARATOR);
}

ListDefinition ListDefinition::fromString(const QString& text) {
    ListDefinition definition = numbered();
    const QStringList levels = text.split(LEVEL_SEPARATOR);
    for (qsizetype i = 0; i < levels.size() && i < LIST_LEVELS; ++i) {
        const QStringList parts = levels.at(i).split(PART_SEPARATOR);
        if (parts.size() < LEVEL_PARTS) {
            continue;
        }
        const std::optional<ListNumberFormat> format = formatOfCode(parts.at(FORMAT_PART));
        if (!format) {
            continue;
        }
        ListLevel& level = definition.levels[static_cast<size_t>(i)];
        level.format = *format;
        const QString textPart = percentDecoded(parts.at(TEXT_PART));
        level.prefix.clear();
        level.shownLevels = 0;
        if (level.isBullet()) {
            level.suffix.clear();
            level.bullet = textPart.isEmpty() ? QString(QChar(BULLET_DISC)) : firstCharacter(textPart);
        } else {
            level.suffix = textPart;
            level.bullet.clear();
            if (parts.size() > SHOWN_LEVELS_PART) {
                level.prefix = percentDecoded(parts.at(PREFIX_PART));
                level.shownLevels = std::clamp(static_cast<int>(numberOfPart(parts.at(SHOWN_LEVELS_PART), 0)),
                                               0, static_cast<int>(i));
            }
        }
        level.start = std::clamp(static_cast<int>(numberOfPart(parts.at(START_PART), 1)),
                                 MIN_LIST_NUMBER, MAX_LIST_NUMBER);
        level.markerIndent = std::clamp(
            numberOfPart(parts.at(MARKER_INDENT_PART), level.markerIndent), 0.0,
            MAX_PARAGRAPH_INDENT);
        level.textIndent = std::clamp(numberOfPart(parts.at(TEXT_INDENT_PART), level.textIndent),
                                      0.0, MAX_PARAGRAPH_INDENT);
        level.alignment = alignmentOfCode(parts.at(ALIGNMENT_PART));
    }
    return definition;
}

QString listNumberText(int number, ListNumberFormat format) {
    switch (format) {
        case ListNumberFormat::Bullet:
            return {};
        case ListNumberFormat::Decimal:
            return QString::number(number);
        case ListNumberFormat::LowerAlpha:
        case ListNumberFormat::UpperAlpha: {
            if (number < 1) {
                return QString::number(number);
            }
            // a ... z, aa ... zz, aaa ...
            const QChar letter(static_cast<char16_t>(u'a' + ((number - 1) % ALPHABET_LETTERS)));
            const QString text(1 + ((number - 1) / ALPHABET_LETTERS), letter);
            return format == ListNumberFormat::UpperAlpha ? text.toUpper() : text;
        }
        case ListNumberFormat::LowerRoman:
        case ListNumberFormat::UpperRoman: {
            if (number < 1) {
                return QString::number(number);
            }
            QString text;
            int rest = number;
            for (const RomanNumeral& numeral : ROMAN_NUMERALS) {
                while (rest >= numeral.value) {
                    text += QLatin1String(numeral.lower);
                    rest -= numeral.value;
                }
            }
            return format == ListNumberFormat::UpperRoman ? text.toUpper() : text;
        }
    }
    return QString::number(number);
}

namespace {

/// @brief A number a list can count to; none for another
std::optional<int> listNumberInRange(qint64 number) {
    if (number < MIN_LIST_NUMBER || number > MAX_LIST_NUMBER) {
        return std::nullopt;
    }
    return static_cast<int>(number);
}

/// @brief The number written in letters (a ... z, aa ... zz: the same letter again and again),
///        in small letters; none for another text
std::optional<qint64> alphaNumberOf(const QString& written) {
    const QChar letter = written.front();
    if (letter < QLatin1Char('a') || letter > QLatin1Char('z') ||
        written.count(letter) != written.size()) {
        return std::nullopt;
    }
    return (static_cast<qint64>(written.size() - 1) * ALPHABET_LETTERS) + (letter.unicode() - u'a') + 1;
}

/// @brief The number written in Roman numerals, in small letters, read from the largest
///        numerals down; only a number written as it is written back is one
std::optional<qint64> romanNumberOf(const QString& written) {
    qint64 value = 0;
    qsizetype at = 0;
    for (const RomanNumeral& numeral : ROMAN_NUMERALS) {
        const QLatin1String part(numeral.lower);
        while (written.mid(at).startsWith(part) && value <= MAX_LIST_NUMBER) {
            value += numeral.value;
            at += part.size();
        }
    }
    if (at != written.size() || value < 1 ||
        listNumberText(static_cast<int>(std::min<qint64>(value, MAX_LIST_NUMBER)),
                       ListNumberFormat::LowerRoman) != written) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

std::optional<int> listNumberFromText(const QString& text, ListNumberFormat format) {
    const QString written = text.trimmed().toLower();
    if (written.isEmpty()) {
        return std::nullopt;
    }
    bool digits = false;
    const qint64 number = written.toLongLong(&digits);
    if (digits) {
        return listNumberInRange(number);
    }
    std::optional<qint64> value;
    switch (format) {
        case ListNumberFormat::LowerAlpha:
        case ListNumberFormat::UpperAlpha:
            value = alphaNumberOf(written);
            break;
        case ListNumberFormat::LowerRoman:
        case ListNumberFormat::UpperRoman:
            value = romanNumberOf(written);
            break;
        case ListNumberFormat::Decimal:
        case ListNumberFormat::Bullet:
            break;
    }
    return value ? listNumberInRange(*value) : std::nullopt;
}

QString listMarkerText(const ListLevel& level, int number) {
    if (level.isBullet()) {
        return level.bullet;
    }
    return level.prefix + listNumberText(number, level.format) + level.suffix;
}

QString listMarkerText(const ListDefinition& definition, int level, const ListPath& numbers) {
    const int index = std::clamp(level, 0, LIST_LEVELS - 1);
    const ListLevel& format = definition.levels[static_cast<size_t>(index)];
    if (format.isBullet()) {
        return format.bullet;
    }
    QString mark = format.prefix;
    for (int above = index - std::clamp(format.shownLevels, 0, index); above < index; ++above) {
        const ListLevel& aboveFormat = definition.levels[static_cast<size_t>(above)];
        if (!aboveFormat.isBullet()) {
            mark += listNumberText(numbers[static_cast<size_t>(above)], aboveFormat.format) +
                    LEVEL_NUMBER_SEPARATOR;
        }
    }
    return mark + listNumberText(numbers[static_cast<size_t>(index)], format.format) + format.suffix;
}

QString listDefinitionSummary(const ListDefinition& definition) {
    // The first item of each level, under the first items of the levels above
    ListPath numbers{};
    QStringList marks;
    for (int level = 0; level < LIST_LEVELS; ++level) {
        numbers[static_cast<size_t>(level)] = definition.levels[static_cast<size_t>(level)].start;
    }
    for (int level = 0; level < SUMMARY_LEVELS; ++level) {
        marks << listMarkerText(definition, level, numbers).trimmed();
    }
    return marks.join(QStringLiteral(" – "));
}

// =============================================================================
// The items of a document
// =============================================================================

std::optional<ListItem> listItemOf(const QTextBlockFormat& format) {
    const int id = format.intProperty(LIST_ID_PROPERTY);
    if (id <= 0) {
        return std::nullopt;
    }
    ListItem item;
    item.id = id;
    item.level = std::clamp(format.intProperty(LIST_LEVEL_PROPERTY), 0, LIST_LEVELS - 1);
    item.definition = ListDefinition::fromString(format.stringProperty(LIST_DEFINITION_PROPERTY));
    if (format.hasProperty(LIST_VALUE_PROPERTY)) {
        item.value = std::clamp(format.intProperty(LIST_VALUE_PROPERTY), MIN_LIST_NUMBER,
                                MAX_LIST_NUMBER);
    }
    item.numbered = !format.boolProperty(LIST_UNNUMBERED_PROPERTY);
    return item;
}

bool isListItem(const QTextBlockFormat& format) {
    return format.intProperty(LIST_ID_PROPERTY) > 0;
}

void setListItem(QTextBlockFormat& format, const ListItem& item) {
    format.setProperty(LIST_ID_PROPERTY, item.id);
    format.setProperty(LIST_LEVEL_PROPERTY, std::clamp(item.level, 0, LIST_LEVELS - 1));
    format.setProperty(LIST_DEFINITION_PROPERTY, item.definition.toString());
    if (item.value.has_value()) {
        format.setProperty(LIST_VALUE_PROPERTY, std::clamp(*item.value, MIN_LIST_NUMBER, MAX_LIST_NUMBER));
    } else {
        format.clearProperty(LIST_VALUE_PROPERTY);
    }
    if (item.numbered) {
        format.clearProperty(LIST_UNNUMBERED_PROPERTY);
    } else {
        format.setProperty(LIST_UNNUMBERED_PROPERTY, true);
    }
}

void clearListItem(QTextBlockFormat& format) {
    for (const int property : {LIST_ID_PROPERTY, LIST_LEVEL_PROPERTY, LIST_DEFINITION_PROPERTY,
                               LIST_VALUE_PROPERTY, LIST_UNNUMBERED_PROPERTY}) {
        format.clearProperty(property);
    }
}

int newListId(const QTextDocument& document) {
    int largest = 0;
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        largest = std::max(largest, block.blockFormat().intProperty(LIST_ID_PROPERTY));
    }
    return largest + 1;
}

void giveListsNewIds(QTextDocument& content, const QTextDocument& target) {
    const int offset = newListId(target) - 1;
    if (offset <= 0) {
        return;
    }
    QTextCursor cursor(&content);
    for (QTextBlock block = content.begin(); block.isValid(); block = block.next()) {
        QTextBlockFormat format = block.blockFormat();
        const int id = format.intProperty(LIST_ID_PROPERTY);
        if (id > 0) {
            format.setProperty(LIST_ID_PROPERTY, id + offset);
            cursor.setPosition(block.position());
            cursor.setBlockFormat(format);
        }
    }
}

namespace {

/// The numbers of the items of a document, by block number, with those of the levels above
/// each item; nothing outside a list and for an item without a number
std::vector<std::optional<ListPath>> countListItems(const QTextDocument& document) {
    // The counters of each list, by level; a level without a counter starts at its start
    struct Counters {
        ListPath value{};
        std::array<bool, LIST_LEVELS> started{};
    };
    std::unordered_map<int, Counters> lists;
    // The items of a list share their definition: read once
    std::unordered_map<QString, ListDefinition> definitions;
    std::vector<std::optional<ListPath>> paths;
    paths.reserve(static_cast<size_t>(document.blockCount()));
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        const QTextBlockFormat format = block.blockFormat();
        const int id = format.intProperty(LIST_ID_PROPERTY);
        if (id <= 0 || format.boolProperty(LIST_UNNUMBERED_PROPERTY)) {
            paths.emplace_back();
            continue;
        }
        const int level = std::clamp(format.intProperty(LIST_LEVEL_PROPERTY), 0, LIST_LEVELS - 1);
        const QString text = format.stringProperty(LIST_DEFINITION_PROPERTY);
        auto definition = definitions.find(text);
        if (definition == definitions.end()) {
            definition = definitions.emplace(text, ListDefinition::fromString(text)).first;
        }
        Counters& counters = lists[id];
        const auto index = static_cast<size_t>(level);
        // A deeper level starts again after an item of this one
        std::ranges::fill(std::span(counters.started).subspan(index + 1), false);
        if (format.hasProperty(LIST_VALUE_PROPERTY)) {
            counters.value[index] =
                std::clamp(format.intProperty(LIST_VALUE_PROPERTY), MIN_LIST_NUMBER, MAX_LIST_NUMBER);
        } else if (counters.started[index]) {
            counters.value[index] = std::min(counters.value[index] + 1, MAX_LIST_NUMBER);
        } else {
            counters.value[index] = definition->second.levels[index].start;
        }
        counters.started[index] = true;
        ListPath path = counters.value;
        for (size_t above = 0; above < index; ++above) {
            if (!counters.started[above]) {
                path[above] = definition->second.levels[above].start;
            }
        }
        paths.emplace_back(path);
    }
    return paths;
}

}  // namespace

std::vector<int> listNumbers(const QTextDocument& document) {
    const std::vector<std::optional<ListPath>> paths = countListItems(document);
    std::vector<int> numbers;
    numbers.reserve(paths.size());
    QTextBlock block = document.begin();
    for (size_t i = 0; i < paths.size() && block.isValid(); ++i, block = block.next()) {
        const std::optional<ListPath>& path = paths[i];
        if (!path) {
            numbers.push_back(-1);
            continue;
        }
        const int level =
            std::clamp(block.blockFormat().intProperty(LIST_LEVEL_PROPERTY), 0, LIST_LEVELS - 1);
        numbers.push_back((*path)[static_cast<size_t>(level)]);
    }
    return numbers;
}

std::vector<std::optional<ListPath>> listPaths(const QTextDocument& document) {
    return countListItems(document);
}

std::vector<QString> listMarkers(const QTextDocument& document, bool* hasItems) {
    const std::vector<std::optional<ListPath>> paths = countListItems(document);
    std::vector<QString> markers(paths.size());
    // The items of a list share their definition: read once
    std::unordered_map<QString, ListDefinition> definitions;
    bool items = false;
    QTextBlock block = document.begin();
    for (size_t i = 0; i < paths.size() && block.isValid(); ++i, block = block.next()) {
        const std::optional<ListPath>& path = paths[i];
        if (!path) {
            items = items || isListItem(block.blockFormat());
            continue;
        }
        items = true;
        const QTextBlockFormat format = block.blockFormat();
        const QString text = format.stringProperty(LIST_DEFINITION_PROPERTY);
        auto definition = definitions.find(text);
        if (definition == definitions.end()) {
            definition = definitions.emplace(text, ListDefinition::fromString(text)).first;
        }
        const int level = std::clamp(format.intProperty(LIST_LEVEL_PROPERTY), 0, LIST_LEVELS - 1);
        markers[i] = listMarkerText(definition->second, level, *path);
    }
    if (hasItems != nullptr) {
        *hasItems = items;
    }
    return markers;
}

// =============================================================================
// KML
// =============================================================================

QString kmlListElementOf(const ListLevel& level) {
    return level.isBullet() ? QStringLiteral("ul") : QStringLiteral("ol");
}

namespace {

/// @brief The numbering of a numbered level read from KML (@p type: its format's code)
void readNumbering(ListLevel& format, const QXmlStreamAttributes& attributes, const QString& type,
                   int level) {
    const std::optional<ListNumberFormat> numberFormat = formatOfCode(type);
    format.format = numberFormat.has_value() && *numberFormat != ListNumberFormat::Bullet
                        ? *numberFormat
                        : ListNumberFormat::Decimal;
    if (attributes.hasAttribute(QStringLiteral("suffix"))) {
        format.suffix = attributeOf(attributes, "suffix");
    }
    bool ok = false;
    const int start = attributeOf(attributes, "start").trimmed().toInt(&ok);
    if (ok) {
        format.start = std::clamp(start, MIN_LIST_NUMBER, MAX_LIST_NUMBER);
    }
    format.prefix = attributeOf(attributes, "prefix");
    const int shown = attributeOf(attributes, "show-levels").trimmed().toInt(&ok);
    format.shownLevels = ok ? std::clamp(shown, 0, std::clamp(level, 0, LIST_LEVELS - 1)) : 0;
}

/// @brief The bullet of a bulleted level read from KML (@p type: its name, or the bullet)
void readBullet(ListLevel& format, const QString& type) {
    format.format = ListNumberFormat::Bullet;
    format.suffix.clear();
    format.bullet = QString(QChar(BULLET_DISC));
    const QString name = type.toLower();
    const auto known = std::ranges::find_if(
        BULLET_NAMES, [&name](const BulletName& bullet) { return name == QLatin1String(bullet.name); });
    if (known != BULLET_NAMES.end()) {
        format.bullet = QString(QChar(known->bullet));
    } else if (!type.isEmpty()) {
        format.bullet = firstCharacter(type);
    }
}

/// @brief An indent of a level read from KML; @p fallback for none
qreal indentOfKml(const QXmlStreamAttributes& attributes, const char* name, qreal fallback) {
    bool ok = false;
    const qreal value = attributeOf(attributes, name).trimmed().toDouble(&ok);
    return ok && std::isfinite(value) ? std::clamp(value, 0.0, MAX_PARAGRAPH_INDENT) : fallback;
}

}  // namespace

ListLevel listLevelFromKml(bool numbered, const QXmlStreamAttributes& attributes, int level) {
    ListLevel format;
    setDefaultIndents(format, level);
    const QString type = attributeOf(attributes, "type").trimmed();
    if (numbered) {
        readNumbering(format, attributes, type, level);
    } else {
        readBullet(format, type);
    }
    format.markerIndent = indentOfKml(attributes, "marker-indent", format.markerIndent);
    format.textIndent = indentOfKml(attributes, "text-indent", format.textIndent);
    format.alignment = alignmentOfCode(attributeOf(attributes, "marker-align").trimmed().toLower());
    return format;
}

namespace {

/// @brief An attribute of KML with a space before it
QString kmlAttribute(const char* name, const QString& value) {
    return QLatin1Char(' ') + QLatin1String(name) + QStringLiteral("=\"") +
           KmlFormatRegistry::escapeXmlAttribute(value) + QLatin1Char('"');
}

/// @brief The attributes of a bulleted level: its bullet, but the disc
QString bulletAttributes(const ListLevel& level) {
    const auto known = std::ranges::find_if(BULLET_NAMES, [&level](const BulletName& bullet) {
        return level.bullet == QString(QChar(bullet.bullet));
    });
    if (known == BULLET_NAMES.end()) {
        return kmlAttribute("type", level.bullet);
    }
    return known->bullet != BULLET_DISC ? kmlAttribute("type", QLatin1String(known->name))
                                        : QString();
}

/// @brief The attributes of a numbered level: its format, suffix, start, prefix and the
///        levels it shows, but the default ones
QString numberingAttributes(const ListLevel& level) {
    QString attributes;
    if (level.format != ListNumberFormat::Decimal) {
        attributes += kmlAttribute("type", formatCode(level.format));
    }
    if (level.suffix != QLatin1String(".")) {
        attributes += kmlAttribute("suffix", level.suffix);
    }
    if (level.start != 1) {
        attributes += kmlAttribute("start", QString::number(level.start));
    }
    if (!level.prefix.isEmpty()) {
        attributes += kmlAttribute("prefix", level.prefix);
    }
    if (level.shownLevels > 0) {
        attributes += kmlAttribute("show-levels", QString::number(level.shownLevels));
    }
    return attributes;
}

}  // namespace

QString listLevelToKml(const ListLevel& level, int levelIndex) {
    QString attributes = level.isBullet() ? bulletAttributes(level) : numberingAttributes(level);
    ListLevel defaults;
    setDefaultIndents(defaults, levelIndex);
    if (kmlNumber(level.markerIndent) != kmlNumber(defaults.markerIndent)) {
        attributes += kmlAttribute("marker-indent", kmlNumber(level.markerIndent));
    }
    if (kmlNumber(level.textIndent) != kmlNumber(defaults.textIndent)) {
        attributes += kmlAttribute("text-indent", kmlNumber(level.textIndent));
    }
    if (level.alignment != ListMarkerAlignment::Left) {
        attributes += kmlAttribute("marker-align", alignmentCode(level.alignment));
    }
    return attributes;
}

}  // namespace kalahari::editor
