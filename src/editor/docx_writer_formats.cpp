// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_formats.cpp
/// @brief Export to a Word document: the values of WordprocessingML (its lengths, numbers,
///        colors, languages and alignments) and the properties of the runs and paragraphs

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_units.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QLatin1Char>
#include <QLatin1String>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextFormat>

#include <algorithm>
#include <cmath>
#include <optional>

namespace kalahari::editor::exporting::docx {

using editor::docx::HALF_POINTS_PER_POINT;
using editor::docx::SINGLE_LINE;
using editor::docx::TWIPS_PER_POINT;

namespace {

/// A switch of the properties: <w:name/> on, <w:name w:val="0"/> off
QString flagElement(const char* name, bool on) {
    return on ? QStringLiteral("<w:") + QLatin1String(name) + QStringLiteral("/>")
              : valueElement(name, QStringLiteral("0"));
}

/// A switch of a paragraph's properties when it is set; empty when its style decides
QString optionalFlag(const char* name, const std::optional<bool>& on) {
    return on ? flagElement(name, *on) : QString();
}

/// An attribute of a length in points when it is set; empty when its style decides
QString optionalLength(const char* name, const std::optional<double>& points) {
    return points ? attribute(name, number(twips(*points))) : QString();
}

/// The attribute of the indent of a paragraph's first line when it is set: hanging when it is
/// negative
QString firstLineAttribute(const std::optional<double>& indent) {
    if (!indent) {
        return {};
    }
    return *indent < 0 ? attribute("w:hanging", number(twips(-*indent)))
                       : attribute("w:firstLine", number(twips(*indent)));
}

/// @p value over @p target when it is set
template <typename T>
void takeSet(std::optional<T>& target, const std::optional<T>& value) {
    if (value) {
        target = value;
    }
}

/// The family of the font of a character format; empty: none
QString fontFamilyOf(const QTextCharFormat& format) {
    const QStringList families = format.fontFamilies().toStringList();
    if (!families.isEmpty()) {
        return families.constFirst();
    }
    return format.hasProperty(QTextFormat::FontFamily)
               ? format.stringProperty(QTextFormat::FontFamily)
               : QString();
}

/// The bold, italic, capitals and strike-through of a run
QString emphasisElements(const QTextCharFormat& format) {
    QString elements;
    if (format.hasProperty(QTextFormat::FontWeight)) {
        const bool bold = format.fontWeight() > QFont::Normal;
        elements += flagElement("b", bold) + flagElement("bCs", bold);
    }
    if (format.hasProperty(QTextFormat::FontItalic)) {
        elements += flagElement("i", format.fontItalic()) + flagElement("iCs", format.fontItalic());
    }
    if (format.fontCapitalization() == QFont::AllUppercase) {
        elements += QStringLiteral("<w:caps/>");
    } else if (format.fontCapitalization() == QFont::SmallCaps) {
        elements += QStringLiteral("<w:smallCaps/>");
    }
    if (format.hasProperty(QTextFormat::FontStrikeOut)) {
        elements += flagElement("strike", format.fontStrikeOut());
    }
    return elements;
}

/// The color, the spacing of the letters, the size and the underline of a run
QString lookElements(const QTextCharFormat& format) {
    QString elements;
    if (format.foreground().style() != Qt::NoBrush && format.foreground().color().isValid()) {
        elements += valueElement("color", colorValue(format.foreground().color()));
    }
    if (const double spacing = format.doubleProperty(KmlPropLetterSpacing); spacing != 0.0) {
        elements += valueElement("spacing", number(twips(spacing)));
    }
    if (format.fontPointSize() > 0) {
        const QString size = number(halfPoints(format.fontPointSize()));
        elements += valueElement("sz", size) + valueElement("szCs", size);
    }
    if (format.hasProperty(QTextFormat::TextUnderlineStyle) ||
        format.hasProperty(QTextFormat::FontUnderline)) {
        elements += valueElement("u", format.fontUnderline() ? QStringLiteral("single")
                                                             : QStringLiteral("none"));
    }
    return elements;
}

/// The background and the superscript or subscript of a run
QString backgroundAndPosition(const QTextCharFormat& format) {
    QString elements;
    const QBrush background = format.background();
    if (background.style() != Qt::NoBrush && background.color().isValid() &&
        background.color().alpha() > 0) {
        elements += QStringLiteral("<w:shd w:val=\"clear\" w:color=\"auto\"") +
                    attribute("w:fill", colorValue(background.color())) + QStringLiteral("/>");
    }
    if (format.verticalAlignment() == QTextCharFormat::AlignSuperScript) {
        elements += valueElement("vertAlign", QStringLiteral("superscript"));
    } else if (format.verticalAlignment() == QTextCharFormat::AlignSubScript) {
        elements += valueElement("vertAlign", QStringLiteral("subscript"));
    }
    return elements;
}

/// The attributes of a paragraph's line spacing
QString lineSpacingAttributes(const LineSpacing& spacing) {
    switch (spacing.rule) {
        case LineSpacingRule::Multiple:
            return attribute("w:line", number(std::lround(spacing.value * SINGLE_LINE))) +
                   attribute("w:lineRule", QStringLiteral("auto"));
        case LineSpacingRule::AtLeast:
            return attribute("w:line", number(twips(spacing.value))) +
                   attribute("w:lineRule", QStringLiteral("atLeast"));
        case LineSpacingRule::Exactly:
            break;
    }
    return attribute("w:line", number(twips(spacing.value))) +
           attribute("w:lineRule", QStringLiteral("exact"));
}

}  // namespace

int twips(double points) {
    return static_cast<int>(std::lround(points * TWIPS_PER_POINT));
}

int millimetreTwips(double millimetres) {
    return twips(millimetres * POINTS_PER_MILLIMETRE);
}

int halfPoints(double points) {
    return std::max(2, static_cast<int>(std::lround(points * HALF_POINTS_PER_POINT)));
}

QString number(qint64 value) {
    return QString::number(value);
}

QString valueElement(const char* name, const QString& value) {
    return QStringLiteral("<w:") + QLatin1String(name) + attribute("w:val", value) +
           QStringLiteral("/>");
}

QString colorValue(const QColor& color) {
    return color.name(QColor::HexRgb).mid(1).toUpper();
}

QString fontsElement(const QString& family) {
    return QStringLiteral("<w:rFonts") + attribute("w:ascii", family) +
           attribute("w:hAnsi", family) + attribute("w:eastAsia", family) +
           attribute("w:cs", family) + QStringLiteral("/>");
}

QString wordLanguage(const QString& code) {
    if (code.isEmpty()) {
        return {};
    }
    const QLocale locale(code);
    if (locale.language() == QLocale::C) {
        return code;
    }
    return locale.name().replace(QLatin1Char('_'), QLatin1Char('-'));
}

QString alignmentValue(Qt::Alignment alignment) {
    QString name = styleAlignmentName(alignment);
    if (name == QLatin1String("justify")) {
        return QStringLiteral("both");
    }
    return name;
}

QString runProperties(const QTextCharFormat& format, const QString& characterStyle,
                      bool noProof) {
    QString properties;
    if (!characterStyle.isEmpty()) {
        properties += valueElement("rStyle", characterStyle);
    }
    if (const QString family = fontFamilyOf(format); !family.isEmpty()) {
        properties += fontsElement(family);
    }
    properties += emphasisElements(format);
    if (noProof) {
        properties += QStringLiteral("<w:noProof/>");
    }
    properties += lookElements(format) + backgroundAndPosition(format);
    return properties.isEmpty()
               ? QString()
               : QStringLiteral("<w:rPr>") + properties + QStringLiteral("</w:rPr>");
}

QString textRun(const QString& text, const QString& properties) {
    QString run = QStringLiteral("<w:r>") + properties;
    QString characters;
    const auto flush = [&run, &characters]() {
        if (!characters.isEmpty()) {
            run += QStringLiteral("<w:t xml:space=\"preserve\">") + xmlEscaped(characters) +
                   QStringLiteral("</w:t>");
            characters.clear();
        }
    };
    for (const QChar ch : text) {
        if (ch == u'\t') {
            flush();
            run += QStringLiteral("<w:tab/>");
        } else if (ch == QChar::LineSeparator || ch == u'\n' || ch == u'\r' || ch == u'\v') {
            flush();
            run += QStringLiteral("<w:br/>");
        } else if (ch != QChar::ParagraphSeparator && ch != QChar::ObjectReplacementCharacter) {
            characters += ch;
        }
    }
    flush();
    return run + QStringLiteral("</w:r>");
}

void ParagraphProperties::merge(const ParagraphFormat& own) {
    takeSet(leftIndent, own.leftIndent);
    takeSet(rightIndent, own.rightIndent);
    takeSet(firstLineIndent, own.firstLineIndent);
    takeSet(spaceBefore, own.spaceBefore);
    takeSet(spaceAfter, own.spaceAfter);
    takeSet(lineSpacing, own.lineSpacing);
    takeSet(keepNext, own.keepWithNext);
    takeSet(keepLines, own.keepTogether);
    takeSet(pageBreakBefore, own.pageBreakBefore);
    takeSet(widowControl, own.widowControl);
}

QString ParagraphProperties::xml() const {
    QString result;
    if (!style.isEmpty()) {
        result += valueElement("pStyle", style);
    }
    result += optionalFlag("keepNext", keepNext) + optionalFlag("keepLines", keepLines) +
              optionalFlag("pageBreakBefore", pageBreakBefore) +
              optionalFlag("widowControl", widowControl) + numbering + borders + tabs;
    if (spaceBefore || spaceAfter || lineSpacing) {
        result += QStringLiteral("<w:spacing") + optionalLength("w:before", spaceBefore) +
                  optionalLength("w:after", spaceAfter) +
                  (lineSpacing ? lineSpacingAttributes(*lineSpacing) : QString()) +
                  QStringLiteral("/>");
    }
    if (leftIndent || rightIndent || firstLineIndent) {
        result += QStringLiteral("<w:ind") + optionalLength("w:left", leftIndent) +
                  optionalLength("w:right", rightIndent) + firstLineAttribute(firstLineIndent) +
                  QStringLiteral("/>");
    }
    if (!alignment.isEmpty()) {
        result += valueElement("jc", alignment);
    }
    if (outlineLevel) {
        result += valueElement("outlineLvl", number(*outlineLevel));
    }
    return result;
}

}  // namespace kalahari::editor::exporting::docx
