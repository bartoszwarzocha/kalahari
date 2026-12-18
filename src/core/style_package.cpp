// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_package.cpp
/// @brief What a package of book types says of the styles: the styles file and the properties
/// of its styles

#include "kalahari/core/style_package.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/json_fields.h"
#include "kalahari/core/package_json.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1Char>
#include <QLatin1String>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>

namespace kalahari::core::style_package {

namespace {

using json_fields::pathOf;
using package_json::addProblem;
using package_json::checkKeys;
using package_json::isIdentifier;
using package_json::isWholeNumber;
using package_json::matches;
using package_json::readJsonObject;
using package_json::readText;

/// Value types of style properties
enum class PropertyType { Text, Size, Number, Distance, Factor, Flag, Color, Alignment };

/// A property of a style and the type of its value
struct PropertySpec {
    const char* name;   ///< Its key in "properties"
    PropertyType type;  ///< The type of its value
};

/// Properties that StyleResolver applies to paragraphs (sizes and distances in points)
constexpr auto PARAGRAPH_PROPERTIES = std::to_array<PropertySpec>({
    {.name = "fontFamily", .type = PropertyType::Text},
    {.name = "fontSize", .type = PropertyType::Size},
    {.name = "bold", .type = PropertyType::Flag},
    {.name = "italic", .type = PropertyType::Flag},
    {.name = "underline", .type = PropertyType::Flag},
    {.name = "textColor", .type = PropertyType::Color},
    {.name = "alignment", .type = PropertyType::Alignment},
    {.name = "firstLineIndent", .type = PropertyType::Number},
    {.name = "leftMargin", .type = PropertyType::Distance},
    {.name = "rightMargin", .type = PropertyType::Distance},
    {.name = "spaceBefore", .type = PropertyType::Distance},
    {.name = "spaceAfter", .type = PropertyType::Distance},
    {.name = "lineHeight", .type = PropertyType::Factor},
    // The heading stays on the page of the paragraph after it; spelling and grammar are not
    // checked in a paragraph of the style (true without it)
    {.name = "keepWithNext", .type = PropertyType::Flag},
    {.name = "spellCheck", .type = PropertyType::Flag},
});

/// Properties that StyleResolver applies to characters
constexpr auto CHARACTER_PROPERTIES = std::to_array<PropertySpec>({
    {.name = "fontFamily", .type = PropertyType::Text},
    {.name = "fontSize", .type = PropertyType::Size},
    {.name = "bold", .type = PropertyType::Flag},
    {.name = "italic", .type = PropertyType::Flag},
    {.name = "underline", .type = PropertyType::Flag},
    {.name = "strikethrough", .type = PropertyType::Flag},
    {.name = "textColor", .type = PropertyType::Color},
    {.name = "backgroundColor", .type = PropertyType::Color},
});

/// "#RRGGBB" or "#AARRGGBB", as StyleResolver reads them
bool isColor(const QString& text) {
    return matches(text, "^#([0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})$");
}

/// "left", "center", "right" or "justify", as StyleResolver reads them
bool isAlignment(const QString& text) {
    return text == QLatin1String("left") || text == QLatin1String("center") ||
           text == QLatin1String("right") || text == QLatin1String("justify");
}

/// Whether @p value is a value of a property of @p type
bool isValueOf(PropertyType type, const QJsonValue& value) {
    switch (type) {
        case PropertyType::Text:
            return value.isString() && !value.toString().isEmpty();
        case PropertyType::Size:
            return isWholeNumber(value) && value.toDouble() >= 1;
        case PropertyType::Number:
            return value.isDouble();
        case PropertyType::Distance:
            return value.isDouble() && value.toDouble() >= 0;
        case PropertyType::Factor:
            return value.isDouble() && value.toDouble() > 0;
        case PropertyType::Flag:
            return value.isBool();
        case PropertyType::Color:
            return value.isString() && isColor(value.toString());
        case PropertyType::Alignment:
            return value.isString() && isAlignment(value.toString());
    }
    return false;
}

/// What a value of a property of @p type must be
QString requirementOf(PropertyType type) {
    switch (type) {
        case PropertyType::Text:
            return QStringLiteral("must be a text that is not empty");
        case PropertyType::Size:
            return QStringLiteral("must be a whole number of points, at least 1");
        case PropertyType::Number:
            return QStringLiteral("must be a number of points");
        case PropertyType::Distance:
            return QStringLiteral("must be a number of points, at least 0");
        case PropertyType::Factor:
            return QStringLiteral("must be a number greater than 0");
        case PropertyType::Flag:
            return QStringLiteral("must be true or false");
        case PropertyType::Color:
            return QStringLiteral("must be a color \"#RRGGBB\" or \"#AARRGGBB\"");
        case PropertyType::Alignment:
            return QStringLiteral("must be \"left\", \"center\", \"right\" or \"justify\"");
    }
    return {};
}

/// The properties of a style, @p value, each one of @p specs with a value of its type
QVariantMap readProperties(const QJsonValue& value, const QString& field,
                           std::span<const PropertySpec> specs, QStringList& problems) {
    if (value.isUndefined()) {
        return {};
    }
    if (!value.isObject()) {
        addProblem(problems, field, QStringLiteral("must be an object of style properties"));
        return {};
    }
    const QJsonObject object = value.toObject();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        const QString key = it.key();
        const auto spec = std::ranges::find_if(specs, [&key](const PropertySpec& property) {
            return key == QLatin1String(property.name);
        });
        if (spec == specs.end()) {
            addProblem(problems, field, QStringLiteral("unknown property '%1'").arg(key));
            continue;
        }
        if (!isValueOf(spec->type, it.value())) {
            addProblem(problems, field + QLatin1Char('.') + key, requirementOf(spec->type));
        }
    }
    return object.toVariantMap();
}

/// Field of a style: "paragraph_styles.heading_1", or with its position while the id is wrong
QString styleField(const char* list, const QString& id, qsizetype index) {
    return isIdentifier(id) ? QStringLiteral("%1.%2").arg(QLatin1String(list), id)
                            : QStringLiteral("%1[%2]").arg(QLatin1String(list)).arg(index);
}

/// The styles of list @p list of @p object ("paragraph_styles"), each with the keys @p keys:
/// its id, once in the list, its name, its properties of @p properties, and what @p readOwn
/// reads of what only a style of the list has
template <typename Style, typename ReadOwn>
QList<Style> readStyleList(const QJsonObject& object, const char* list,
                           std::initializer_list<const char*> keys,
                           std::span<const PropertySpec> properties, ReadOwn readOwn,
                           QStringList& problems) {
    QList<Style> styles;
    const QJsonValue value = object.value(QLatin1String(list));
    if (!value.isUndefined() && !value.isArray()) {
        addProblem(problems, QLatin1String(list), QStringLiteral("must be a list of styles"));
    }
    const QJsonArray array = value.toArray();
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QJsonObject entry = array.at(i).toObject();
        Style style;
        style.id = entry.value(QStringLiteral("id")).toString();
        const QString field = styleField(list, style.id, i);
        if (!array.at(i).isObject()) {
            addProblem(problems, field, QStringLiteral("must be an object"));
            continue;
        }
        checkKeys(entry, field, keys, problems);
        if (!isIdentifier(style.id)) {
            addProblem(problems, field,
                       QStringLiteral("needs an id of lowercase letters, digits and _"));
        } else if (std::ranges::any_of(styles, [&style](const Style& other) {
                       return other.id == style.id;
                   })) {
            addProblem(problems, field, QStringLiteral("is defined twice"));
        }
        style.name = readText(entry.value(QStringLiteral("name")), pathOf(field, "name"), true,
                              problems);
        readOwn(entry, field, style, problems);
        style.properties = readProperties(entry.value(QStringLiteral("properties")),
                                          pathOf(field, "properties"), properties, problems);
        styles.append(style);
    }
    return styles;
}

/// The styles that paragraph style @p style of @p entry names: the one it inherits from and
/// the one of the paragraph after it
void readStyleReferences(const QJsonObject& entry, const QString& field,
                         PackageParagraphStyle& style, QStringList& problems) {
    for (const auto& [key, member] :
         {std::pair{"base_style", &PackageParagraphStyle::baseStyle},
          std::pair{"next_style", &PackageParagraphStyle::nextStyle}}) {
        const QJsonValue reference = entry.value(QLatin1String(key));
        if (reference.isUndefined()) {
            continue;
        }
        if (!reference.isString() || !isIdentifier(reference.toString())) {
            addProblem(problems, pathOf(field, key),
                       QStringLiteral("must be the id of a paragraph style"));
        } else {
            style.*member = reference.toString();
        }
    }
    if (!style.baseStyle.isEmpty() && style.baseStyle == style.id) {
        addProblem(problems, pathOf(field, "base_style"),
                   QStringLiteral("a style cannot inherit from itself"));
    }
}

/// A character style has nothing but what every style has
void readNothingMore(const QJsonObject& /*entry*/, const QString& /*field*/,
                     PackageCharacterStyle& /*style*/, QStringList& /*problems*/) {}

}  // namespace

void readStyles(BookTypePackage& package, QStringList& problems) {
    const QString& file = package.stylesFile;
    const std::optional<QJsonObject> object =
        readJsonObject(QDir(package.directory).filePath(file), file, problems);
    if (!object) {
        return;
    }
    checkKeys(*object, file, {"paragraph_styles", "character_styles"}, problems);
    package.paragraphStyles = readStyleList<PackageParagraphStyle>(
        *object, "paragraph_styles", {"id", "name", "base_style", "next_style", "properties"},
        PARAGRAPH_PROPERTIES, readStyleReferences, problems);
    package.characterStyles = readStyleList<PackageCharacterStyle>(
        *object, "character_styles", {"id", "name", "properties"}, CHARACTER_PROPERTIES,
        readNothingMore, problems);
}

}  // namespace kalahari::core::style_package
