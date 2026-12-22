// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_styles.cpp
/// @brief Import of RTF: the stylesheet, and the formatting of the styles taken out of the
///        paragraphs and their text

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/detail/rtf_reader_internal.h"
#include "kalahari/editor/detail/word_units.h"
#include "kalahari/editor/paragraph_format.h"

#include <QByteArray>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

namespace {

constexpr double SAME = 0.01;          ///< Lengths closer than this are the same

/// The value most of the text has
template <typename Key>
Key mostCommon(const std::map<Key, qsizetype>& counts) {
    const auto best = std::ranges::max_element(
        counts, [](const auto& a, const auto& b) { return a.second < b.second; });
    return best == counts.end() ? Key() : best->first;
}

/// The paragraphs of @p from, also those in the cells of its tables, in the order of the text
void collectParagraphs(std::vector<ImportBlock>& from, std::vector<ImportBlock*>& into) {
    std::vector<ImportBlock*> waiting;  // the next block at the back
    const auto wait = [&waiting](std::vector<ImportBlock>& blocks) {
        for (ImportBlock& block : std::views::reverse(blocks)) {
            waiting.push_back(&block);
        }
    };
    wait(from);
    while (!waiting.empty()) {
        ImportBlock* block = waiting.back();
        waiting.pop_back();
        if (block->kind != ImportBlock::Kind::Table || !block->table) {
            into.push_back(block);
            continue;
        }
        for (ImportRow& row : std::views::reverse(block->table->rows)) {
            for (ImportCell& cell : std::views::reverse(row.cells)) {
                wait(cell.blocks);
            }
        }
    }
}

/// The length of a paragraph's own formatting without the style's (@p name in its properties)
void resetSame(std::optional<qreal>& value, const QVariantMap& properties, const char* name) {
    if (value && std::abs(*value - properties.value(QLatin1String(name), 0.0).toDouble()) < SAME) {
        value.reset();
    }
}

/// A switch of a paragraph's own formatting without the style's
void resetSame(std::optional<bool>& value, const QVariantMap& properties, const char* name,
               bool byDefault = false) {
    if (value && *value == properties.value(QLatin1String(name), byDefault).toBool()) {
        value.reset();
    }
}

/// The paragraph's formatting without what its style has
void withoutStyleFormatting(ImportBlock& block, const QVariantMap& properties) {
    const QString font = properties.value(QStringLiteral("fontFamily")).toString();
    const double size = properties.value(QStringLiteral("fontSize")).toDouble();
    for (ImportRun& run : block.runs) {
        ImportCharFormat& format = run.format;
        if (!font.isEmpty() && format.font == font) {
            format.font.clear();
        }
        if (size > 0.0 && std::abs(format.size - size) < SAME) {
            format.size = 0.0;
        }
        format.bold = format.bold && !properties.value(QStringLiteral("bold")).toBool();
        format.italic = format.italic && !properties.value(QStringLiteral("italic")).toBool();
        format.underline =
            format.underline && !properties.value(QStringLiteral("underline")).toBool();
    }
    ParagraphFormat& own = block.own;
    resetSame(own.leftIndent, properties, "leftMargin");
    resetSame(own.rightIndent, properties, "rightMargin");
    resetSame(own.firstLineIndent, properties, "firstLineIndent");
    resetSame(own.spaceBefore, properties, "spaceBefore");
    resetSame(own.spaceAfter, properties, "spaceAfter");
    resetSame(own.keepWithNext, properties, "keepWithNext");
    resetSame(own.keepTogether, properties, "keepTogether");
    resetSame(own.pageBreakBefore, properties, "pageBreakBefore");
    resetSame(own.widowControl, properties, "widowControl", true);
    if (own.lineSpacing && own.lineSpacing->rule == LineSpacingRule::Multiple &&
        std::abs(own.lineSpacing->value -
                 properties.value(QStringLiteral("lineHeight"), 1.0).toDouble()) < SAME) {
        own.lineSpacing.reset();
    }
    const QString align = properties.value(QStringLiteral("alignment")).toString();
    if (block.align == align || (block.align == QLatin1String("left") && align.isEmpty())) {
        block.align.clear();
    }
}

/// The font and the size of most of the text of @p body taken out of the runs of @p all: the
/// text has the font and the size of the book
void withoutCommonFont(const std::vector<ImportBlock*>& body,
                       const std::vector<ImportBlock*>& all) {
    std::map<QString, qsizetype> fonts;
    std::map<double, qsizetype> sizes;
    for (const ImportBlock* block : body) {
        for (const ImportRun& run : block->runs) {
            fonts[run.format.font] += run.text.size();
            sizes[run.format.size] += run.text.size();
        }
    }
    const QString font = mostCommon(fonts);
    const double size = mostCommon(sizes);
    for (ImportBlock* block : all) {
        for (ImportRun& run : block->runs) {
            if (!font.isEmpty() && run.format.font == font) {
                run.format.font.clear();
            }
            if (size > 0.0 && std::abs(run.format.size - size) < SAME) {
                run.format.size = 0.0;
            }
        }
    }
}

}  // namespace

bool RtfReader::readStyleWord(const QByteArray& word, std::optional<int> parameter) {
    if (word == "s" && parameter) {
        m_style.key = QStringLiteral("s%1").arg(*parameter);
    } else if (word == "cs" || word == "ds" || word == "ts") {
        m_style.paragraph = false;
    } else if (word == "sbasedon" && parameter) {
        m_style.basedOn = QStringLiteral("s%1").arg(*parameter);
    } else if (word == "snext" && parameter) {
        m_style.next = QStringLiteral("s%1").arg(*parameter);
    } else {
        return false;
    }
    return true;
}

QString RtfReader::styleOf(const QString& key) const {
    if (m_styleNames.contains(key)) {
        return key;
    }
    const QString normal = QStringLiteral("s0");
    return m_styleNames.contains(normal) ? normal : QString();
}

void RtfReader::endStyle(const State& ended) {
    if (!m_style.paragraph) {
        return;
    }
    ImportStyle style;
    style.key = m_style.key.isEmpty() ? QStringLiteral("s0") : m_style.key;  // \s0: default
    style.name = m_style.name.trimmed();
    if (style.name.endsWith(QLatin1Char(';'))) {
        style.name.chop(1);
    }
    style.name = style.name.trimmed();
    style.basedOn = m_style.basedOn == style.key ? QString() : m_style.basedOn;
    style.next = m_style.next == style.key ? QString() : m_style.next;
    style.headingLevel = ended.paragraph.outline > 0 ? ended.paragraph.outline
                                                     : headingLevelOfStyleName(style.name);
    style.properties = propertiesOf(ended);
    m_styleNames.insert(style.key);
    m_styles.push_back(std::move(style));
}

QVariantMap RtfReader::propertiesOf(const State& style) {
    QVariantMap properties;
    const ParagraphState& paragraph = style.paragraph;
    const ParagraphFormat& own = paragraph.own;
    const auto put = [&properties](const char* name, const auto& value) {
        if (value) {
            properties.insert(QLatin1String(name), *value);
        }
    };
    put("leftMargin", own.leftIndent);
    put("rightMargin", own.rightIndent);
    put("firstLineIndent", own.firstLineIndent);
    put("spaceBefore", own.spaceBefore);
    put("spaceAfter", own.spaceAfter);
    put("keepWithNext", own.keepWithNext);
    put("keepTogether", own.keepTogether);
    put("pageBreakBefore", own.pageBreakBefore);
    if (own.widowControl == std::optional<bool>(false)) {
        properties.insert(QStringLiteral("widowControl"), false);
    }
    if (paragraph.line && paragraph.lineMultiple) {
        properties.insert(QStringLiteral("lineHeight"), std::abs(*paragraph.line) / SINGLE_LINE);
    }
    if (paragraph.align != QLatin1String("left")) {
        properties.insert(QStringLiteral("alignment"), paragraph.align);
    }
    const ImportCharFormat& format = style.format;
    if (!format.font.isEmpty()) {
        properties.insert(QStringLiteral("fontFamily"), format.font);
    }
    if (format.size > 0.0) {
        properties.insert(QStringLiteral("fontSize"), format.size);
    }
    const auto putSwitch = [&properties](const char* name, bool value) {
        if (value) {
            properties.insert(QLatin1String(name), true);
        }
    };
    putSwitch("bold", format.bold);
    putSwitch("italic", format.italic);
    putSwitch("underline", format.underline);
    return properties;
}

void RtfReader::cleanUpFormatting() {
    std::vector<ImportBlock*> body;
    collectParagraphs(m_document.blocks, body);
    std::vector<ImportBlock*> all = body;
    for (ImportNote& note : m_document.notes) {
        collectParagraphs(note.paragraphs, all);
    }
    static const QVariantMap none;
    for (ImportBlock* block : all) {
        const ImportStyle* style = m_document.style(block->style);
        withoutStyleFormatting(*block, style != nullptr ? style->properties : none);
    }
    withoutCommonFont(body, all);
}

}  // namespace kalahari::editor::rtf
