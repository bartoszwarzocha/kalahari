// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_styles.cpp
/// @brief Import of a Word document (DOCX): its paragraph and character styles

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/detail/docx_reader_internal.h>
#include <kalahari/editor/paragraph_format.h>

#include <QLatin1Char>
#include <QLatin1String>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QVariantMap>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr int MAX_HEADING_LEVEL = 9;

/// The heading level of a style's name: "heading 1" (Word, LibreOffice, Google Docs),
/// "Nagłówek 1"
int headingLevelOfName(const QString& name) {
    static const QRegularExpression heading(
        QStringLiteral("^(?:heading|nagłówek|überschrift|titre)\\s*([1-9])$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = heading.match(name.trimmed());
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

/// A property of a style that has a value
template <typename T>
void putValue(QVariantMap& properties, QLatin1StringView name, const std::optional<T>& value) {
    if (value) {
        properties.insert(QString(name), *value);
    }
}

/// The own formatting of a style's w:pPr, as the book's styles name it
void putParagraphProperties(const Node& paragraph, QVariantMap& properties) {
    const ParagraphFormat own = ownFormatOf(paragraph);
    putValue(properties, "leftMargin"_L1, own.leftIndent);
    putValue(properties, "rightMargin"_L1, own.rightIndent);
    putValue(properties, "firstLineIndent"_L1, own.firstLineIndent);
    putValue(properties, "spaceBefore"_L1, own.spaceBefore);
    putValue(properties, "spaceAfter"_L1, own.spaceAfter);
    if (own.lineSpacing && own.lineSpacing->rule == LineSpacingRule::Multiple) {
        properties.insert(QStringLiteral("lineHeight"), own.lineSpacing->value);
    }
    putValue(properties, "keepWithNext"_L1, own.keepWithNext);
    putValue(properties, "keepTogether"_L1, own.keepTogether);
    putValue(properties, "widowControl"_L1, own.widowControl);
    putValue(properties, "pageBreakBefore"_L1, switchOf(paragraph.child("pageBreakBefore"_L1)));
    if (const QString align = alignmentOf(paragraph.value("jc"_L1)); !align.isEmpty()) {
        properties.insert(QStringLiteral("alignment"), align);
    }
}

/// The own formatting of a style's w:rPr, as the book's styles name it
void putRunProperties(const Node& run, QVariantMap& properties) {
    ImportCharFormat format;
    applyRunFormatting(run, format);
    if (!format.font.isEmpty()) {
        properties.insert(QStringLiteral("fontFamily"), format.font);
    }
    if (format.size > 0.0) {
        properties.insert(QStringLiteral("fontSize"), format.size);
    }
    putValue(properties, "bold"_L1, switchOf(run.child("b"_L1)));
    putValue(properties, "italic"_L1, switchOf(run.child("i"_L1)));
    putValue(properties, "underline"_L1, switchOf(run.child("u"_L1)));
}

/// The own formatting of a style, as the book's styles name it
QVariantMap stylePropertiesOf(const WordStyle& style) {
    QVariantMap properties;
    if (style.paragraphProperties != nullptr) {
        putParagraphProperties(*style.paragraphProperties, properties);
    }
    if (style.runProperties != nullptr) {
        putRunProperties(*style.runProperties, properties);
    }
    return properties;
}

/// A paragraph style of its w:style
WordStyle paragraphStyleOf(const Node& node) {
    WordStyle style;
    style.name = node.value("name"_L1);
    style.basedOn = node.value("basedOn"_L1);
    style.next = node.value("next"_L1);
    style.paragraphProperties = node.child("pPr"_L1);
    style.runProperties = node.child("rPr"_L1);
    if (const Node* properties = style.paragraphProperties) {
        style.outline = outlineOf(*properties);
        if (const Node* numbering = properties->child("numPr"_L1)) {
            std::tie(style.numId, style.numLevel) = numberingOf(*numbering);
        }
    }
    return style;
}

}  // namespace

void Styles::read(const Package& package, const Relationships& rels, ImportDocument& document) {
    m_xml = package.readXml(partOfType(rels, "/styles"_L1, QStringLiteral("word/styles.xml")));
    if (!m_xml) {
        return;
    }
    for (const Node& node : m_xml->children) {
        if (node.is("style"_L1)) {
            readStyle(node);
        } else if (node.is("docDefaults"_L1) && document.language.isEmpty()) {
            if (const Node* language = node.find("lang"_L1)) {
                document.language =
                    language->attr("val"_L1).section(QLatin1Char('-'), 0, 0).toLower();
            }
        }
    }
    if (m_defaultStyle.isEmpty() && m_styles.contains(QStringLiteral("Normal"))) {
        m_defaultStyle = QStringLiteral("Normal");
    }
}

void Styles::readStyle(const Node& node) {
    const QString type = node.attr("type"_L1);
    const QString id = node.attr("styleId"_L1);
    if (type == QLatin1String("character")) {
        m_characterStyles.insert(id, CharacterStyle{.basedOn = node.value("basedOn"_L1),
                                                    .properties = node.child("rPr"_L1)});
    } else if (type == QLatin1String("paragraph")) {
        if (node.attr("default"_L1) == QLatin1String("1")) {
            m_defaultStyle = id;
        }
        m_styles.insert(id, paragraphStyleOf(node));
    }
}

bool Styles::isContentsHeading(const QString& id) const {
    return id.compare(QLatin1String("TOCHeading"), Qt::CaseInsensitive) == 0 ||
           m_styles.value(id).name.compare(QLatin1String("TOC Heading"), Qt::CaseInsensitive) == 0;
}

std::pair<QString, int> Styles::listOf(const QString& id) const {
    QSet<QString> seen;
    for (QString current = id; !current.isEmpty() && !seen.contains(current) &&
                               m_styles.contains(current);
         current = m_styles.value(current).basedOn) {
        seen.insert(current);
        const WordStyle style = m_styles.value(current);
        if (!style.numId.isEmpty()) {
            return {style.numId, style.numLevel};
        }
    }
    return {QString(), 0};
}

int Styles::headingLevelOf(const QString& id) const {
    QSet<QString> seen;
    for (QString current = id; !current.isEmpty() && !seen.contains(current) &&
                               m_styles.contains(current);
         current = m_styles.value(current).basedOn) {
        seen.insert(current);
        const WordStyle style = m_styles.value(current);
        if (style.outline != 0) {
            return std::max(0, style.outline);
        }
        if (const int level = headingLevelOfName(style.name); level > 0) {
            return level;
        }
        if (current.compare(QLatin1String("Title"), Qt::CaseInsensitive) == 0) {
            return 0;
        }
    }
    return 0;
}

std::vector<const Node*> Styles::characterStylesOf(const QString& id) const {
    std::vector<const Node*> chain;
    QSet<QString> seen;
    for (QString current = id; !current.isEmpty() && !seen.contains(current) &&
                               m_characterStyles.contains(current);
         current = m_characterStyles.value(current).basedOn) {
        seen.insert(current);
        chain.push_back(m_characterStyles.value(current).properties);
    }
    std::ranges::reverse(chain);
    return chain;
}

RunLook Styles::runLookOf(const Node* properties) const {
    RunLook look;
    if (properties == nullptr) {
        return look;
    }
    for (const Node* style : characterStylesOf(properties->value("rStyle"_L1))) {
        if (style != nullptr) {
            applyRunFormatting(*style, look.format);
        }
    }
    applyRunFormatting(*properties, look.format);
    look.hidden =
        isOn(properties->child("vanish"_L1)) || isOn(properties->child("specVanish"_L1));
    look.trackedChanges = properties->child("rPrChange"_L1) != nullptr ? 1 : 0;
    return look;
}

void Styles::countParagraphs(const std::vector<ImportBlock>& blocks, size_t first) {
    for (const ImportBlock& block : blocks | std::views::drop(first)) {
        if (block.kind == ImportBlock::Kind::Paragraph) {
            ++m_used[block.style];
        }
    }
}

QSet<QString> Styles::usedWithBases() const {
    QSet<QString> keys;
    const QList<QString> used = m_used.keys();
    for (const QString& key : used) {
        keys.insert(key);
        // Their base styles too, for the suggestions of the book's styles
        for (QString base = m_styles.value(key).basedOn; !base.isEmpty() && !keys.contains(base);
             base = m_styles.value(base).basedOn) {
            keys.insert(base);
        }
    }
    return keys;
}

std::vector<QString> Styles::usedInOrder() const {
    const QSet<QString> keys = usedWithBases();
    std::vector<QString> order;
    if (m_xml) {
        for (const Node& node : m_xml->children) {
            if (const QString id = node.attr("styleId"_L1);
                node.is("style"_L1) && keys.contains(id)) {
                order.push_back(id);
            }
        }
    }
    for (const QString& key : keys) {
        if (std::ranges::find(order, key) == order.end()) {
            order.push_back(key);
        }
    }
    return order;
}

ImportStyle Styles::styleOf(const QString& key, bool parts) const {
    const WordStyle style = m_styles.value(key);
    ImportStyle result;
    result.key = key;
    result.name = m_styles.contains(key) ? style.name : key;
    result.basedOn = style.basedOn;
    result.next = style.next == key ? QString() : style.next;
    result.properties = stylePropertiesOf(style);
    result.headingLevel = headingLevelOf(key);
    if (parts && key == QLatin1String("PartTitle")) {
        result.headingLevel = 1;
    } else if (parts && result.headingLevel > 0) {
        result.headingLevel = std::min(MAX_HEADING_LEVEL, result.headingLevel + 1);
    }
    result.paragraphs = m_used.value(key);
    return result;
}

void Styles::finish(ImportDocument& document) const {
    // The program's export: the parts' titles over the texts' titles
    const bool parts = document.fromKalahari && m_used.contains(QStringLiteral("PartTitle"));
    for (const QString& key : usedInOrder()) {
        document.styles.push_back(styleOf(key, parts));
    }
}

}  // namespace kalahari::editor::docx
