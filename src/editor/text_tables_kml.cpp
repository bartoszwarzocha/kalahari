// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_tables_kml.cpp
/// @brief The properties of tables, their rows and cells in KML: written as attributes, read
///        from them

#include "kalahari/editor/text_tables.h"

#include "kalahari/editor/render_context.h"

#include <QColor>
#include <QString>
#include <QStringList>
#include <QXmlStreamAttributes>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The significant digits of a length written in KML
constexpr int LENGTH_DIGITS = 8;

/// The units of lengths of KML other than points, and their sizes in points
constexpr std::array<std::pair<const char*, double>, 5> LENGTH_UNITS{{
    {"cm", POINTS_PER_CENTIMETRE},
    {"mm", POINTS_PER_MILLIMETRE},
    {"in", POINTS_PER_INCH},
    {"px", POINTS_PER_PIXEL},
    {"pc", 12.0},
}};

/// Border widths closer than this, in points, are the same
constexpr double BORDER_WIDTH_EPSILON = 0.001;

/// The names of the lines of the borders in KML, in the order they are written
constexpr std::array<std::pair<TableBorderLine, const char*>, 6> BORDER_LINE_NAMES{{
    {BORDER_TOP, "top"},   {BORDER_BOTTOM, "bottom"}, {BORDER_LEFT, "left"},
    {BORDER_RIGHT, "right"}, {BORDER_ROWS, "rows"},   {BORDER_COLUMNS, "columns"},
}};

/// The value of an attribute, trimmed and in lower case
QString attributeValue(const QXmlStreamAttributes& attributes, const char* name)
{
    return attributes.value(QLatin1String(name)).toString().trimmed().toLower();
}

/// The names of the styles of the borders in KML, but the solid one's (none written)
constexpr std::array<std::pair<BorderStyle, const char*>, 3> BORDER_STYLE_NAMES{{
    {BorderStyle::Dashed, "dashed"}, {BorderStyle::Dotted, "dotted"}, {BorderStyle::Double, "double"},
}};

/// A color of KML: "#rrggbb"; not valid for anything else
QColor kmlColor(const QXmlStreamAttributes& attributes, const char* name)
{
    const QString value = attributeValue(attributes, name);
    const QColor color(value);
    return value.isEmpty() || !color.isValid() ? QColor() : color;
}

}  // anonymous namespace

QString kmlLength(double points)
{
    return QString::number(std::round(points * 100.0) / 100.0, 'g', LENGTH_DIGITS) +
           QStringLiteral("pt");
}

std::optional<double> pointsOfKmlLength(const QString& length)
{
    const QString value = length.trimmed().toLower();
    qsizetype digits = 0;
    while (digits < value.size() &&
           (value.at(digits).isDigit() || value.at(digits) == QLatin1Char('.'))) {
        ++digits;
    }
    bool ok = false;
    const double number = value.left(digits).toDouble(&ok);
    if (!ok || number < 0.0) {
        return std::nullopt;
    }
    const QString unit = value.mid(digits).trimmed();
    if (unit.isEmpty() || unit == QStringLiteral("pt")) {
        return number;
    }
    for (const auto& [name, points] : LENGTH_UNITS) {
        if (unit == QLatin1String(name)) {
            return number * points;
        }
    }
    return std::nullopt;
}

namespace {

/// The lines of a table's borders in KML ("none", "box", or the lines' names)
QString borderLinesKml(const TableBorders& borders)
{
    if (borders.lines == BORDER_NONE) {
        return QStringLiteral("none");
    }
    if (borders.lines == BORDER_BOX) {
        return QStringLiteral("box");
    }
    QStringList names;
    for (const auto& [line, name] : BORDER_LINE_NAMES) {
        if (borders.has(line)) {
            names << QLatin1String(name);
        }
    }
    return names.join(QLatin1Char(' '));
}

/// The attributes of a table's borders: their lines (but a grid's), and of the lines there
/// are their style, width and color (but the default ones)
void addBorderAttributes(std::vector<KmlAttribute>& attributes, const TableBorders& borders)
{
    if (borders.lines != BORDER_GRID) {
        attributes.emplace_back(QStringLiteral("borders"), borderLinesKml(borders));
    }
    if (borders.lines == BORDER_NONE) {
        return;
    }
    for (const auto& [style, name] : BORDER_STYLE_NAMES) {
        if (borders.style == style) {
            attributes.emplace_back(QStringLiteral("border-style"), QLatin1String(name));
        }
    }
    if (std::abs(borders.width - DEFAULT_BORDER_WIDTH) > BORDER_WIDTH_EPSILON) {
        attributes.emplace_back(QStringLiteral("border-width"), kmlLength(borders.width));
    }
    if (borders.color.isValid()) {
        attributes.emplace_back(QStringLiteral("border-color"), borders.color.name());
    }
}

}  // anonymous namespace

std::vector<KmlAttribute> tableKmlAttributes(const TableProperties& properties)
{
    std::vector<KmlAttribute> attributes;
    if (properties.width) {
        attributes.emplace_back(QStringLiteral("width"), kmlLength(*properties.width));
    }
    if (properties.alignment == TableAlignment::Center) {
        attributes.emplace_back(QStringLiteral("align"), QStringLiteral("center"));
    } else if (properties.alignment == TableAlignment::Right) {
        attributes.emplace_back(QStringLiteral("align"), QStringLiteral("right"));
    } else if (properties.indent > 0.0) {
        attributes.emplace_back(QStringLiteral("indent"), kmlLength(properties.indent));
    }
    addBorderAttributes(attributes, properties.borders);
    if (!qFuzzyCompare(properties.spaceAbove, DEFAULT_TABLE_SPACE_ABOVE)) {
        attributes.emplace_back(QStringLiteral("space-above"), kmlLength(properties.spaceAbove));
    }
    if (!qFuzzyCompare(properties.spaceBelow, DEFAULT_TABLE_SPACE_BELOW)) {
        attributes.emplace_back(QStringLiteral("space-below"), kmlLength(properties.spaceBelow));
    }
    return attributes;
}

namespace {

/// The lines of borders of KML's names of lines; unknown names alone: a grid
int borderLinesOfNames(const QString& lines)
{
    TableBorders known{.lines = BORDER_NONE};
    bool unknown = false;
    for (const QString& name : lines.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        // An iterator of std::array, which is not a pointer with every compiler
        // NOLINTNEXTLINE(readability-qualified-auto)
        const auto line = std::ranges::find_if(
            BORDER_LINE_NAMES, [&name](const auto& entry) { return name == QLatin1String(entry.second); });
        if (line == BORDER_LINE_NAMES.end()) {
            unknown = true;
        } else {
            known.set(line->first, true);
        }
    }
    return unknown && known.lines == BORDER_NONE ? BORDER_GRID : known.lines;
}

/// The lines of a table's borders read from KML's "borders"; none given: as they are
void readBorderLines(TableBorders& borders, const QString& lines)
{
    if (lines == QStringLiteral("none")) {
        borders.lines = BORDER_NONE;
    } else if (lines == QStringLiteral("box")) {
        borders.lines = BORDER_BOX;
    } else if (lines == QStringLiteral("grid")) {
        borders.lines = BORDER_GRID;
    } else if (!lines.isEmpty()) {
        borders.lines = borderLinesOfNames(lines);
    }
}

/// A table's borders read from KML
void readBorders(TableBorders& borders, const QXmlStreamAttributes& attributes)
{
    readBorderLines(borders, attributeValue(attributes, "borders"));
    const QString style = attributeValue(attributes, "border-style");
    for (const auto& [known, name] : BORDER_STYLE_NAMES) {
        if (style == QLatin1String(name)) {
            borders.style = known;
        }
    }
    if (const std::optional<double> lineWidth =
            pointsOfKmlLength(attributeValue(attributes, "border-width"));
        lineWidth && *lineWidth > 0.0) {
        borders.width = std::min(*lineWidth, MAX_BORDER_WIDTH);
    }
    borders.color = kmlColor(attributes, "border-color");
}

/// The width of a table in KML, in points; none for none and for one in percent
std::optional<double> tableWidthOfKml(const QXmlStreamAttributes& attributes)
{
    const QString width = attributeValue(attributes, "width");
    if (width.endsWith(QLatin1Char('%'))) {
        return std::nullopt;
    }
    const std::optional<double> points = pointsOfKmlLength(width);
    return points && *points > 0 ? points : std::nullopt;
}

}  // anonymous namespace

TableProperties tablePropertiesOfKml(const QXmlStreamAttributes& attributes)
{
    TableProperties properties;
    if (const std::optional<double> width = tableWidthOfKml(attributes)) {
        properties.width = width;
    }
    const QString align = attributeValue(attributes, "align");
    if (align == QStringLiteral("center")) {
        properties.alignment = TableAlignment::Center;
    } else if (align == QStringLiteral("right")) {
        properties.alignment = TableAlignment::Right;
    } else if (const std::optional<double> indent =
                   pointsOfKmlLength(attributeValue(attributes, "indent"))) {
        properties.indent = *indent;
    }
    readBorders(properties.borders, attributes);
    if (const std::optional<double> above = pointsOfKmlLength(attributeValue(attributes, "space-above"))) {
        properties.spaceAbove = std::min(*above, MAX_TABLE_SPACE);
    }
    if (const std::optional<double> below = pointsOfKmlLength(attributeValue(attributes, "space-below"))) {
        properties.spaceBelow = std::min(*below, MAX_TABLE_SPACE);
    }
    return properties;
}

std::vector<KmlAttribute> rowKmlAttributes(const TableRowProperties& properties)
{
    std::vector<KmlAttribute> attributes;
    if (properties.minHeight > 0.0) {
        attributes.emplace_back(QStringLiteral("height"), kmlLength(properties.minHeight));
    }
    if (properties.allowSplit) {
        attributes.emplace_back(QStringLiteral("split"), QStringLiteral("true"));
    }
    return attributes;
}

TableRowProperties rowPropertiesOfKml(const QXmlStreamAttributes& attributes)
{
    TableRowProperties properties;
    if (const std::optional<double> height =
            pointsOfKmlLength(attributeValue(attributes, "height"))) {
        properties.minHeight = std::min(*height, MAX_ROW_HEIGHT);
    }
    properties.allowSplit = attributeValue(attributes, "split") == QStringLiteral("true");
    return properties;
}

std::vector<KmlAttribute> cellKmlAttributes(const TableCellProperties& properties)
{
    std::vector<KmlAttribute> attributes;
    if (properties.alignment == CellAlignment::Middle) {
        attributes.emplace_back(QStringLiteral("valign"), QStringLiteral("middle"));
    } else if (properties.alignment == CellAlignment::Bottom) {
        attributes.emplace_back(QStringLiteral("valign"), QStringLiteral("bottom"));
    }
    if (properties.background.isValid()) {
        attributes.emplace_back(QStringLiteral("background"), properties.background.name());
    }
    return attributes;
}

TableCellProperties cellPropertiesOfKml(const QXmlStreamAttributes& attributes)
{
    TableCellProperties properties;
    const QString align = attributeValue(attributes, "valign");
    if (align == QStringLiteral("middle") || align == QStringLiteral("center")) {
        properties.alignment = CellAlignment::Middle;
    } else if (align == QStringLiteral("bottom")) {
        properties.alignment = CellAlignment::Bottom;
    }
    properties.background = kmlColor(attributes, "background");
    return properties;
}

int cellSpanOfKml(const QXmlStreamAttributes& attributes, const QString& name)
{
    bool ok = false;
    const int span = attributes.value(name).toString().trimmed().toInt(&ok);
    return ok ? std::clamp(span, 1, MAX_TABLE_SPAN) : 1;
}

}  // namespace kalahari::editor
