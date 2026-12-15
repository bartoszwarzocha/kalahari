// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_kml_formats.cpp
/// @brief Import of a file into a book: the formats of its text in KML (of its runs and its
///        paragraphs)

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/book_import_kml_internal.h"

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/paragraph_format.h>

#include <QLatin1String>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <utility>
#include <vector>

namespace kalahari::editor::import_kml {

namespace {

/// @brief Whether a run of text goes on the text of the run before it: the same format,
///        link and annotations
bool joins(const ImportRun& before, const ImportRun& run) {
    return run.kind == ImportRun::Kind::Text && before.kind == ImportRun::Kind::Text &&
           before.format == run.format && before.link == run.link &&
           before.annotations == run.annotations;
}

/// @brief The elements of the emphasis of a format, in their order
QStringList emphasisElements(const ImportCharFormat& format) {
    QStringList elements;
    if (format.bold) {
        elements << QStringLiteral("b");
    }
    if (format.italic) {
        elements << QStringLiteral("i");
    }
    if (format.underline) {
        elements << QStringLiteral("u");
    }
    if (format.strike) {
        elements << QStringLiteral("s");
    }
    if (format.subscript) {
        elements << QStringLiteral("sub");
    } else if (format.superscript) {
        elements << QStringLiteral("sup");
    }
    return elements;
}

/// @brief The attributes of the look of a format: its font, size, colors, capitals and
///        letter spacing
QString lookAttributes(const ImportCharFormat& format) {
    QString look;
    if (!format.font.isEmpty()) {
        look += attribute(QStringLiteral("font"), format.font);
    }
    if (format.size > 0.0) {
        look += attribute(QStringLiteral("size"), kmlNumber(format.size));
    }
    if (!format.color.isEmpty()) {
        look += attribute(QStringLiteral("color"), format.color);
    }
    if (!format.background.isEmpty()) {
        look += attribute(QStringLiteral("bg"), format.background);
    }
    if (!format.caps.isEmpty()) {
        look += attribute(QStringLiteral("caps"), format.caps);
    }
    if (format.spacing != 0.0) {
        const double spacing = std::clamp(format.spacing, MIN_LETTER_SPACING, MAX_LETTER_SPACING);
        look += attribute(QStringLiteral("spacing"), kmlNumber(spacing));
    }
    return look;
}

/// @brief Whether a paragraph's style is one of the headings of KML, which its element shows
///        (heading_1 is <h1>)
bool isKmlHeadingStyle(const QString& style) {
    const QLatin1String prefix("heading_");
    if (style.size() != prefix.size() + 1 || !style.startsWith(prefix)) {
        return false;
    }
    const QChar level = style.back();
    return level.isDigit() && level.digitValue() <= KML_HEADING_LEVELS;
}

/// @brief The alignment of a paragraph, when the file's differs from that of its style
QString alignmentAttribute(const ImportBlock& block, const ImportKmlOptions& options) {
    const bool own = options.formatting == ImportFormatting::All ||
                     block.align == QLatin1String("center") ||
                     block.align == QLatin1String("right");
    if (block.align.isEmpty() || !own) {
        return {};
    }
    QString shown =
        options.bookStyles.property(block.style, QStringLiteral("alignment")).toString();
    if (shown.isEmpty()) {
        shown = QStringLiteral("justify");  // the editor's default
    }
    return block.align == shown ? QString() : attribute(QStringLiteral("align"), block.align);
}

/// @brief The attributes of a paragraph's own formatting
/// @param item A list item: its indents are those of the list's level
QString ownFormatAttributes(const ImportBlock& block, bool item) {
    ParagraphFormat own = block.own;
    own.pageBreakBefore.reset();  // a block of its own
    if (item) {
        own.leftIndent.reset();
        own.firstLineIndent.reset();
    }
    QString kml;
    for (const auto& [name, value] : paragraphFormatToKml(own)) {
        kml += attribute(name, value);
    }
    return kml;
}

}  // namespace

QString attribute(const QString& name, const QString& value) {
    return QLatin1Char(' ') + name + QStringLiteral("=\"") + exporting::xmlEscaped(value) +
           QLatin1Char('"');
}

std::vector<ImportRun> merged(const std::vector<ImportRun>& runs) {
    std::vector<ImportRun> result;
    for (const ImportRun& run : runs) {
        if (run.kind == ImportRun::Kind::Text && run.text.isEmpty()) {
            continue;
        }
        if (!result.empty() && joins(result.back(), run)) {
            result.back().text += run.text;
            continue;
        }
        result.push_back(run);
    }
    return result;
}

ImportCharFormat keptFormat(const ImportCharFormat& format, ImportFormatting formatting,
                            bool inNote) {
    if (formatting == ImportFormatting::StylesOnly) {
        return {};
    }
    ImportCharFormat kept;
    kept.bold = format.bold;
    kept.italic = format.italic;
    kept.underline = format.underline;
    kept.strike = format.strike;
    kept.subscript = format.subscript;
    kept.superscript = format.superscript && !format.subscript;
    if (formatting == ImportFormatting::All && !inNote) {
        kept.font = format.font;
        kept.size = format.size;
        kept.color = format.color;
        kept.background = format.background;
        kept.caps = format.caps;
        kept.spacing = format.spacing;
    }
    return kept;
}

std::pair<QString, QString> formatElements(const ImportCharFormat& format) {
    QStringList elements = emphasisElements(format);
    const QString look = lookAttributes(format);
    if (elements.isEmpty() && !look.isEmpty()) {
        elements << QStringLiteral("span");
    }
    QString open;
    QString close;
    for (qsizetype i = 0; i < elements.size(); ++i) {
        open += QLatin1Char('<') + elements[i] + (i == 0 ? look : QString()) + QLatin1Char('>');
        close.prepend(QStringLiteral("</") + elements[i] + QLatin1Char('>'));
    }
    return {open, close};
}

QString paragraphAttributes(const ImportBlock& block, bool item,
                            const ImportKmlOptions& options) {
    QString kml;
    if (block.style != QLatin1String("normal") && (item || !isKmlHeadingStyle(block.style))) {
        kml += attribute(QStringLiteral("style"), block.style);
    }
    if (options.formatting == ImportFormatting::StylesOnly) {
        return kml;
    }
    kml += alignmentAttribute(block, options);
    if (options.formatting == ImportFormatting::All) {
        kml += ownFormatAttributes(block, item);
    }
    return kml;
}

}  // namespace kalahari::editor::import_kml
