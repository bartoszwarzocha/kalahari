// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_formats.cpp
/// @brief Import of a Word document (DOCX): the formatting of its paragraphs and runs

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/paragraph_format.h>

#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QRegularExpression>
#include <QString>

#include <optional>
#include <utility>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr double SINGLE_LINE = 240.0;        ///< w:line of single line spacing
constexpr double HALF_POINTS_PER_POINT = 2.0;  ///< w:sz is in half points
constexpr int OUTLINE_BODY_TEXT = 9;         ///< w:outlineLvl of a paragraph that is no heading

/// A length of Word in points; std::nullopt without one
std::optional<qreal> pointsOf(const QString& twips) {
    const std::optional<double> value = numberOf(twips);
    return value ? std::optional<qreal>(*value / TWIPS_PER_POINT) : std::nullopt;
}

/// The attribute @p name of an element, else the older @p older ("start", "left")
QString attrOf(const Node& node, QLatin1StringView name, QLatin1StringView older) {
    return node.hasAttr(name) ? node.attr(name) : node.attr(older);
}

/// The indents of a paragraph's w:ind
void readIndents(const Node& indent, ParagraphFormat& own) {
    own.leftIndent = pointsOf(attrOf(indent, "start"_L1, "left"_L1));
    own.rightIndent = pointsOf(attrOf(indent, "end"_L1, "right"_L1));
    if (const std::optional<qreal> hanging = pointsOf(indent.attr("hanging"_L1))) {
        own.firstLineIndent = -*hanging;
    } else {
        own.firstLineIndent = pointsOf(indent.attr("firstLine"_L1));
    }
}

/// The line spacing of a paragraph's w:spacing; std::nullopt without one
std::optional<LineSpacing> lineSpacingOf(const Node& spacing) {
    const std::optional<double> line = numberOf(spacing.attr("line"_L1));
    if (!line) {
        return std::nullopt;
    }
    const QString rule = spacing.attr("lineRule"_L1);
    if (rule == QLatin1String("exact")) {
        return LineSpacing{.rule = LineSpacingRule::Exactly, .value = *line / TWIPS_PER_POINT};
    }
    if (rule == QLatin1String("atLeast")) {
        return LineSpacing{.rule = LineSpacingRule::AtLeast, .value = *line / TWIPS_PER_POINT};
    }
    return LineSpacing{.rule = LineSpacingRule::Multiple, .value = *line / SINGLE_LINE};
}

/// The capitals of a w:caps or a w:smallCaps: "all", "small"; empty: none
QString capsOf(const Node& node) {
    if (!isOn(&node)) {
        return {};
    }
    return node.is("caps"_L1) ? QStringLiteral("all") : QStringLiteral("small");
}

/// The emphasis of an element of a w:rPr over @p format; false: it is none
bool applyEmphasis(const Node& node, ImportCharFormat& format) {
    const QString& name = node.name;
    if (name == QLatin1String("b")) {
        format.bold = isOn(&node);
    } else if (name == QLatin1String("i")) {
        format.italic = isOn(&node);
    } else if (name == QLatin1String("u")) {
        format.underline = isOn(&node);
    } else if (name == QLatin1String("strike") || name == QLatin1String("dstrike")) {
        format.strike = isOn(&node);
    } else if (name == QLatin1String("vertAlign")) {
        const QString value = node.attr("val"_L1);
        format.superscript = value == QLatin1String("superscript");
        format.subscript = value == QLatin1String("subscript");
    } else if (name == QLatin1String("smallCaps") || name == QLatin1String("caps")) {
        format.caps = capsOf(node);
    } else {
        return false;
    }
    return true;
}

/// The highlight colors of Word
QString highlightColor(const QString& name) {
    static const QHash<QString, QString> colors{
        {QStringLiteral("yellow"), QStringLiteral("#ffff00")},
        {QStringLiteral("green"), QStringLiteral("#00ff00")},
        {QStringLiteral("cyan"), QStringLiteral("#00ffff")},
        {QStringLiteral("magenta"), QStringLiteral("#ff00ff")},
        {QStringLiteral("blue"), QStringLiteral("#0000ff")},
        {QStringLiteral("red"), QStringLiteral("#ff0000")},
        {QStringLiteral("darkBlue"), QStringLiteral("#000080")},
        {QStringLiteral("darkCyan"), QStringLiteral("#008080")},
        {QStringLiteral("darkGreen"), QStringLiteral("#008000")},
        {QStringLiteral("darkMagenta"), QStringLiteral("#800080")},
        {QStringLiteral("darkRed"), QStringLiteral("#800000")},
        {QStringLiteral("darkYellow"), QStringLiteral("#808000")},
        {QStringLiteral("darkGray"), QStringLiteral("#808080")},
        {QStringLiteral("lightGray"), QStringLiteral("#c0c0c0")},
        {QStringLiteral("black"), QStringLiteral("#000000")},
        {QStringLiteral("white"), QStringLiteral("#ffffff")},
    };
    return colors.value(name);
}

/// The colors of an element of a w:rPr over @p format; false: it is none
bool applyColors(const Node& node, ImportCharFormat& format) {
    const QString& name = node.name;
    if (name == QLatin1String("color")) {
        const QString color = colorOf(node.attr("val"_L1));
        format.color = color == QLatin1String("#000000") ? QString() : color;
    } else if (name == QLatin1String("highlight")) {
        format.background = highlightColor(node.attr("val"_L1));
    } else if (name == QLatin1String("shd")) {
        const QString fill = colorOf(node.attr("fill"_L1));
        if (!fill.isEmpty() && fill != QLatin1String("#ffffff")) {
            format.background = fill;
        }
    } else {
        return false;
    }
    return true;
}

/// The font of a w:rFonts: of its Latin text; empty: none
QString fontOf(const Node& fonts) {
    const QString font = fonts.attr("ascii"_L1);
    return font.isEmpty() ? fonts.attr("hAnsi"_L1) : font;
}

/// The font, the size and the letter spacing of an element of a w:rPr over @p format
void applyFont(const Node& node, ImportCharFormat& format) {
    const QString& name = node.name;
    if (name == QLatin1String("rFonts")) {
        if (const QString font = fontOf(node); !font.isEmpty()) {
            format.font = font;
        }
    } else if (name == QLatin1String("sz")) {
        if (const std::optional<double> halfPoints = numberOf(node.attr("val"_L1))) {
            format.size = *halfPoints / HALF_POINTS_PER_POINT;
        }
    } else if (name == QLatin1String("spacing")) {
        if (const std::optional<double> twips = numberOf(node.attr("val"_L1))) {
            format.spacing = *twips / TWIPS_PER_POINT;
        }
    }
}

}  // namespace

QString alignmentOf(const QString& jc) {
    if (jc == QLatin1String("left") || jc == QLatin1String("start")) {
        return QStringLiteral("left");
    }
    if (jc == QLatin1String("center")) {
        return QStringLiteral("center");
    }
    if (jc == QLatin1String("right") || jc == QLatin1String("end")) {
        return QStringLiteral("right");
    }
    if (jc == QLatin1String("both") || jc == QLatin1String("distribute")) {
        return QStringLiteral("justify");
    }
    return {};
}

int outlineOf(const Node& properties) {
    const std::optional<double> outline = numberOf(properties.value("outlineLvl"_L1));
    if (!outline) {
        return 0;
    }
    return *outline >= 0 && *outline < OUTLINE_BODY_TEXT ? static_cast<int>(*outline) + 1 : -1;
}

std::pair<QString, int> numberingOf(const Node& numbering) {
    return {numbering.value("numId"_L1), numbering.value("ilvl"_L1).toInt()};
}

ParagraphFormat ownFormatOf(const Node& properties) {
    ParagraphFormat own;
    if (const Node* indent = properties.child("ind"_L1)) {
        readIndents(*indent, own);
    }
    if (const Node* spacing = properties.child("spacing"_L1)) {
        own.spaceBefore = pointsOf(spacing->attr("before"_L1));
        own.spaceAfter = pointsOf(spacing->attr("after"_L1));
        own.lineSpacing = lineSpacingOf(*spacing);
    }
    own.keepWithNext = switchOf(properties.child("keepNext"_L1));
    own.keepTogether = switchOf(properties.child("keepLines"_L1));
    if (const Node* widows = properties.child("widowControl"_L1);
        widows != nullptr && !isOn(widows)) {
        own.widowControl = false;
    }
    return own;
}

void applyRunFormatting(const Node& properties, ImportCharFormat& format) {
    for (const Node& node : properties.children) {
        if (!applyEmphasis(node, format) && !applyColors(node, format)) {
            applyFont(node, format);
        }
    }
}

QString colorOf(const QString& value) {
    static const QRegularExpression hex(QStringLiteral("^[0-9A-Fa-f]{6}$"));
    return hex.match(value).hasMatch() ? QLatin1Char('#') + value.toLower() : QString();
}

}  // namespace kalahari::editor::docx
