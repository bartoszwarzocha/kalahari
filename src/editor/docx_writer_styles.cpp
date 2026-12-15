// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_styles.cpp
/// @brief Export to a Word document: its styles – the book's paragraph styles with Word's ids
///        and names (Word's own for Normal, the headings, Quote, Caption and the footnotes),
///        and Word's styles the document uses

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/docx_style_ids.h"
#include "kalahari/editor/detail/docx_writer_internal.h"
#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QColor>
#include <QFont>
#include <QLatin1String>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextCharFormat>
#include <QVariant>
#include <QVariantMap>

#include <array>
#include <optional>

namespace kalahari::editor::exporting::docx {

namespace {

/// The running head: its letters a share of Normal's size, a little apart (twentieths of a
/// point), as on the pages of a PDF (BookPages)
constexpr double RUNNING_HEAD_SCALE = 0.8;
constexpr int RUNNING_HEAD_SPACING_TWIPS = 16;

/// The indent of each level of the table of contents below the first
constexpr int CONTENTS_INDENT_TWIPS = 220;

constexpr QLatin1StringView PARAGRAPH{"paragraph"};
constexpr QLatin1StringView CHARACTER{"character"};
constexpr QLatin1StringView DEFAULT_FONT{"DefaultParagraphFont"};

/// The elements of a style Word hides until a document uses it
constexpr QLatin1StringView HIDDEN{
    "<w:uiPriority w:val=\"99\"/><w:semiHidden/><w:unhideWhenUsed/>"};

/// Word's own styles a style of the book becomes: its id and its name (Word shows the name in
/// its language)
struct BuiltInStyle {
    const char* bookId;
    const char* wordId;
    const char* wordName;
};

constexpr std::array<BuiltInStyle, 7> BUILT_IN_STYLES{{
    {.bookId = "normal", .wordId = "Normal", .wordName = "Normal"},
    {.bookId = "heading_1", .wordId = "Heading1", .wordName = "heading 1"},
    {.bookId = "heading_2", .wordId = "Heading2", .wordName = "heading 2"},
    {.bookId = "heading_3", .wordId = "Heading3", .wordName = "heading 3"},
    {.bookId = "quote", .wordId = "Quote", .wordName = "Quote"},
    {.bookId = "caption", .wordId = "Caption", .wordName = "caption"},
    {.bookId = "footnote", .wordId = "FootnoteText", .wordName = "footnote text"},
}};

/// The ids of Word's styles the writer adds itself, in lower case
QSet<QString> reservedStyleIds() {
    QSet<QString> ids;
    for (const char* id :
         {"DefaultParagraphFont", "TableNormal", "NoList", "FootnoteReference", "EndnoteText",
          "EndnoteReference", "Hyperlink", "Footer", "Header", "TOCHeading", "TOC1", "TOC2",
          "TOC3", "TableofFigures", "CommentText", "CommentReference"}) {
        ids.insert(QString::fromLatin1(id).toLower());
    }
    for (const BuiltInStyle& style : BUILT_IN_STYLES) {
        ids.insert(QString::fromLatin1(style.wordId).toLower());
    }
    return ids;
}

/// The names of Word's styles the writer adds itself, in lower case
QSet<QString> reservedStyleNames() {
    QSet<QString> names;
    for (const char* name :
         {"Normal", "heading 1", "heading 2", "heading 3", "Quote", "caption", "footnote text",
          "footnote reference", "endnote text", "endnote reference", "Hyperlink", "footer",
          "TOC Heading", "toc 1", "toc 2", "toc 3", "table of figures", "annotation text",
          "annotation reference", "Default Paragraph Font", "Normal Table", "No List"}) {
        names.insert(QString::fromLatin1(name).toLower());
    }
    return names;
}

/// Word's own style a style of the book is; null: none
const BuiltInStyle* builtInStyleOf(const QString& bookId) {
    for (const BuiltInStyle& style : BUILT_IN_STYLES) {
        if (bookId == QLatin1String(style.bookId)) {
            return &style;
        }
    }
    return nullptr;
}

/// Word's id @p base, numbered when it is one of @p taken (in lower case), which it joins
QString uniqueStyleId(const QString& base, QSet<QString>& taken) {
    QString id = base;
    for (int n = 2; taken.contains(id.toLower()); ++n) {
        id = base + QString::number(n);
    }
    taken.insert(id.toLower());
    return id;
}

/// Word's name of a style of the book: its own, none of Word's or of @p taken (in lower case),
/// which it joins
QString uniqueStyleName(const ParagraphStyle& style, QSet<QString>& taken) {
    const QString wanted = style.name.trimmed().isEmpty() ? style.id : style.name.trimmed();
    QString name = wanted;
    for (int n = 2; taken.contains(name.toLower()); ++n) {
        name = QStringLiteral("%1 (%2)").arg(wanted).arg(n);
    }
    taken.insert(name.toLower());
    return name;
}

/// A number of a style's properties; std::nullopt without one
std::optional<double> numberProperty(const QVariantMap& properties, const char* name) {
    const QVariant value = properties.value(QLatin1String(name));
    bool ok = false;
    const double result = value.toDouble(&ok);
    return value.isValid() && ok ? std::optional<double>(result) : std::nullopt;
}

/// A switch of a style's properties; std::nullopt without one
std::optional<bool> flagProperty(const QVariantMap& properties, const char* name) {
    const QVariant value = properties.value(QLatin1String(name));
    return value.isValid() ? std::optional<bool>(value.toBool()) : std::nullopt;
}

/// The paragraph properties of a style's properties (as its package names them)
ParagraphProperties paragraphPropertiesOf(const QVariantMap& properties) {
    ParagraphProperties paragraph;
    paragraph.leftIndent = numberProperty(properties, "leftMargin");
    paragraph.rightIndent = numberProperty(properties, "rightMargin");
    paragraph.firstLineIndent = numberProperty(properties, "firstLineIndent");
    paragraph.spaceBefore = numberProperty(properties, "spaceBefore");
    paragraph.spaceAfter = numberProperty(properties, "spaceAfter");
    if (const std::optional<double> lineHeight = numberProperty(properties, "lineHeight");
        lineHeight && *lineHeight > 0) {
        paragraph.lineSpacing = LineSpacing{.rule = LineSpacingRule::Multiple, .value = *lineHeight};
    }
    paragraph.keepNext = flagProperty(properties, "keepWithNext");
    paragraph.keepLines = flagProperty(properties, "keepTogether");
    paragraph.pageBreakBefore = flagProperty(properties, "pageBreakBefore");
    paragraph.widowControl = flagProperty(properties, "widowControl");
    if (const Qt::Alignment alignment =
            styleAlignmentOf(properties.value(QStringLiteral("alignment")).toString());
        alignment.toInt() != 0) {
        paragraph.alignment = alignmentValue(alignment);
    }
    paragraph.noProof = flagProperty(properties, "spellCheck") == std::optional<bool>(false);
    return paragraph;
}

/// The character format of a style's properties (as its package names them)
QTextCharFormat charFormatOf(const QVariantMap& properties) {
    QTextCharFormat format;
    if (const QString family = properties.value(QStringLiteral("fontFamily")).toString();
        !family.isEmpty()) {
        format.setFontFamilies(QStringList{family});
    }
    if (const std::optional<double> size = numberProperty(properties, "fontSize"); size && *size > 0) {
        format.setFontPointSize(*size);
    }
    if (const std::optional<bool> bold = flagProperty(properties, "bold")) {
        format.setFontWeight(*bold ? QFont::Bold : QFont::Normal);
    }
    if (const std::optional<bool> italic = flagProperty(properties, "italic")) {
        format.setFontItalic(*italic);
    }
    if (const std::optional<bool> underline = flagProperty(properties, "underline")) {
        format.setFontUnderline(*underline);
    }
    if (const QColor color(properties.value(QStringLiteral("textColor")).toString());
        color.isValid()) {
        format.setForeground(color);
    }
    return format;
}

/// The size of Normal's letters in points
double normalSizeOf(const ParagraphStyle& normal) {
    const std::optional<double> size = numberProperty(normal.properties, "fontSize");
    return size && *size > 0 ? *size : DEFAULT_NORMAL_POINT_SIZE;
}

/// The defaults of the document: the export's font, Normal's size, the book's language; single
/// lines, no spacing, justified, no widows (as the editor) where a style has none of its own
QString documentDefaults(const QString& font, double normalSize, const QString& language) {
    QString xml = QStringLiteral("<w:docDefaults><w:rPrDefault><w:rPr>");
    if (!font.isEmpty()) {
        xml += fontsElement(font);
    }
    const QString size = number(halfPoints(normalSize));
    xml += valueElement("sz", size) + valueElement("szCs", size);
    if (!language.isEmpty()) {
        xml += QStringLiteral("<w:lang") + attribute("w:val", language) +
               attribute("w:eastAsia", language) + attribute("w:bidi", language) +
               QStringLiteral("/>");
    }
    return xml + QStringLiteral(
                     "</w:rPr></w:rPrDefault><w:pPrDefault><w:pPr><w:widowControl/>"
                     "<w:spacing w:after=\"0\" w:line=\"240\" w:lineRule=\"auto\"/>"
                     "<w:jc w:val=\"both\"/></w:pPr></w:pPrDefault></w:docDefaults>");
}

/// A style of the part of the styles
struct StyleXml {
    QLatin1StringView type;  ///< "paragraph", "character"
    QString id;              ///< Word's id
    QString name;            ///< Word's name
    QString basedOn{};       ///< The id of its base style; empty: none
    QString next{};          ///< The id of the style of the paragraph after it; empty: itself
    QString extra{};         ///< The elements after them: whether Word shows it, its priority
    QString paragraph{};     ///< The elements of its pPr
    QString run{};           ///< Its rPr, whole
    bool isDefault = false;  ///< The default style of its type
};

QString styleElement(const StyleXml& style) {
    QString result = QStringLiteral("<w:style") + attribute("w:type", style.type) +
                     (style.isDefault ? QStringLiteral(" w:default=\"1\"") : QString()) +
                     attribute("w:styleId", style.id) + QStringLiteral(">") +
                     valueElement("name", style.name);
    if (!style.basedOn.isEmpty()) {
        result += valueElement("basedOn", style.basedOn);
    }
    if (!style.next.isEmpty()) {
        result += valueElement("next", style.next);
    }
    result += style.extra;
    if (!style.paragraph.isEmpty()) {
        result += QStringLiteral("<w:pPr>") + style.paragraph + QStringLiteral("</w:pPr>");
    }
    return result + style.run + QStringLiteral("</w:style>");
}

/// The styles of the table, the list and the characters without a style of their own
QString defaultStyles() {
    return styleElement({.type = CHARACTER,
                         .id = DEFAULT_FONT,
                         .name = QStringLiteral("Default Paragraph Font"),
                         .extra = QStringLiteral(
                             "<w:uiPriority w:val=\"1\"/><w:semiHidden/><w:unhideWhenUsed/>"),
                         .isDefault = true}) +
           QStringLiteral(
               "<w:style w:type=\"table\" w:default=\"1\" w:styleId=\"TableNormal\">"
               "<w:name w:val=\"Normal Table\"/>"
               "<w:uiPriority w:val=\"99\"/><w:semiHidden/><w:unhideWhenUsed/>"
               "<w:tblPr><w:tblInd w:w=\"0\" w:type=\"dxa\"/><w:tblCellMar>"
               "<w:top w:w=\"0\" w:type=\"dxa\"/><w:left w:w=\"108\" w:type=\"dxa\"/>"
               "<w:bottom w:w=\"0\" w:type=\"dxa\"/><w:right w:w=\"108\" w:type=\"dxa\"/>"
               "</w:tblCellMar></w:tblPr></w:style>"
               "<w:style w:type=\"numbering\" w:default=\"1\" w:styleId=\"NoList\">"
               "<w:name w:val=\"No List\"/>"
               "<w:uiPriority w:val=\"99\"/><w:semiHidden/><w:unhideWhenUsed/></w:style>");
}

/// The styles of the table of contents and of the list of figures
QString contentsStyles(bool headingOne) {
    const QString normal = QStringLiteral("Normal");
    QString xml = styleElement(
        {.type = PARAGRAPH,
         .id = QStringLiteral("TOCHeading"),
         .name = QStringLiteral("TOC Heading"),
         .basedOn = headingOne ? QStringLiteral("Heading1") : normal,
         .next = normal,
         .extra = QStringLiteral("<w:uiPriority w:val=\"39\"/><w:unhideWhenUsed/><w:qFormat/>"),
         .paragraph = QStringLiteral("<w:outlineLvl w:val=\"9\"/>")});
    for (int level = 1; level <= HEADING_LEVELS; ++level) {
        xml += styleElement(
            {.type = PARAGRAPH,
             .id = QStringLiteral("TOC%1").arg(level),
             .name = QStringLiteral("toc %1").arg(level),
             .basedOn = normal,
             .next = normal,
             .extra = QStringLiteral("<w:uiPriority w:val=\"39\"/><w:unhideWhenUsed/>"),
             .paragraph = QStringLiteral("<w:spacing w:after=\"100\"/>"
                                         "<w:ind w:left=\"%1\" w:right=\"0\" w:firstLine=\"0\"/>"
                                         "<w:jc w:val=\"left\"/>")
                              .arg((level - 1) * CONTENTS_INDENT_TWIPS)});
    }
    return xml + styleElement({.type = PARAGRAPH,
                               .id = QStringLiteral("TableofFigures"),
                               .name = QStringLiteral("table of figures"),
                               .basedOn = normal,
                               .next = normal,
                               .extra = HIDDEN,
                               .paragraph = NO_INDENT + QStringLiteral("<w:jc w:val=\"left\"/>")});
}

/// The styles of the comments
QString commentStyles() {
    return styleElement({.type = PARAGRAPH,
                         .id = QStringLiteral("CommentText"),
                         .name = QStringLiteral("annotation text"),
                         .basedOn = QStringLiteral("Normal"),
                         .extra = HIDDEN,
                         .paragraph = NO_INDENT + QStringLiteral("<w:jc w:val=\"left\"/>"),
                         .run = QStringLiteral(
                             "<w:rPr><w:sz w:val=\"20\"/><w:szCs w:val=\"20\"/></w:rPr>")}) +
           styleElement({.type = CHARACTER,
                         .id = QStringLiteral("CommentReference"),
                         .name = QStringLiteral("annotation reference"),
                         .basedOn = DEFAULT_FONT,
                         .extra = HIDDEN,
                         .run = QStringLiteral(
                             "<w:rPr><w:sz w:val=\"16\"/><w:szCs w:val=\"16\"/></w:rPr>")});
}

}  // namespace

QString wordStyleId(const QString& bookId) {
    if (const BuiltInStyle* word = builtInStyleOf(bookId)) {
        return QString::fromLatin1(word->wordId);
    }
    QString id;
    bool upper = true;
    for (const QChar ch : bookId) {
        if (core::isAsciiLetterOrNumber(ch)) {
            id += upper ? ch.toUpper() : ch;
            upper = false;
        } else {
            upper = true;
        }
    }
    if (id.isEmpty() || !id.at(0).isLetter()) {
        id.prepend(QStringLiteral("Style"));
    }
    return id;
}

void DocxWriter::mapStyles() {
    QSet<QString> ids = reservedStyleIds();
    QSet<QString> names = reservedStyleNames();
    for (const ParagraphStyle& style : m_book.styles.styles()) {
        if (const BuiltInStyle* word = builtInStyleOf(style.id)) {
            m_styleIds.insert(style.id, QString::fromLatin1(word->wordId));
            m_styleNames.insert(style.id, QString::fromLatin1(word->wordName));
        } else {
            m_styleIds.insert(style.id, uniqueStyleId(wordStyleId(style.id), ids));
            m_styleNames.insert(style.id, uniqueStyleName(style, names));
        }
    }
}

QString DocxWriter::wordStyleOf(const QString& id) const {
    return m_styleIds.value(id, QStringLiteral("Normal"));
}

QString DocxWriter::stylesXml() const {
    const double normalSize = normalSizeOf(m_book.styles.normal());
    QString xml = XML_HEAD + QStringLiteral("<w:styles") + W_NAMESPACES + QStringLiteral(">") +
                  documentDefaults(m_book.fontFamily, normalSize, wordLanguage(m_book.language));
    for (const ParagraphStyle& style : m_book.styles.styles()) {
        xml += bookStyleXml(style);
    }
    return xml + wordStylesXml(normalSize) + QStringLiteral("</w:styles>");
}

QString DocxWriter::bookStyleXml(const ParagraphStyle& style) const {
    const bool isNormal = style.id == QLatin1String(NORMAL_STYLE_ID);
    const bool hasBase =
        !isNormal && !style.baseStyle.isEmpty() && m_book.styles.contains(style.baseStyle);
    QVariantMap properties = hasBase ? style.ownProperties : style.properties;
    if (isNormal && !m_book.fontFamily.isEmpty()) {
        properties.remove(QStringLiteral("fontFamily"));  // the export's font, in the defaults
    }
    ParagraphProperties paragraph = paragraphPropertiesOf(properties);
    const int level = headingLevelOf(style.id);
    if (level > 0) {
        paragraph.outlineLevel = level - 1;
    }
    QString extra = QStringLiteral("<w:qFormat/>");
    if (isNormal) {
        extra.prepend(QStringLiteral("<w:uiPriority w:val=\"0\"/>"));
    } else if (level > 0) {
        extra.prepend(QStringLiteral("<w:uiPriority w:val=\"9\"/>"));
    }
    const bool hasNext = !style.nextStyle.isEmpty() && m_book.styles.contains(style.nextStyle);
    return styleElement({.type = PARAGRAPH,
                         .id = wordStyleOf(style.id),
                         .name = m_styleNames.value(style.id),
                         .basedOn = hasBase ? wordStyleOf(style.baseStyle) : QString(),
                         .next = hasNext ? wordStyleOf(style.nextStyle) : QString(),
                         .extra = extra,
                         .paragraph = paragraph.xml(),
                         .run = runProperties(charFormatOf(properties), QString(), paragraph.noProof),
                         .isDefault = isNormal});
}

QString DocxWriter::wordStylesXml(double normalSize) const {
    const QString normal = QStringLiteral("Normal");
    const QString superscript = QStringLiteral("<w:rPr><w:vertAlign w:val=\"superscript\"/></w:rPr>");
    const bool ownFootnoteStyle = m_styleIds.contains(QStringLiteral("footnote"));
    QString xml = defaultStyles();
    xml += styleElement({.type = CHARACTER,
                         .id = QStringLiteral("FootnoteReference"),
                         .name = QStringLiteral("footnote reference"),
                         .basedOn = DEFAULT_FONT,
                         .extra = HIDDEN,
                         .run = superscript});
    xml += styleElement({.type = PARAGRAPH,
                         .id = QStringLiteral("EndnoteText"),
                         .name = QStringLiteral("endnote text"),
                         .basedOn = ownFootnoteStyle ? QStringLiteral("FootnoteText") : normal,
                         .extra = HIDDEN});
    xml += styleElement({.type = CHARACTER,
                         .id = QStringLiteral("EndnoteReference"),
                         .name = QStringLiteral("endnote reference"),
                         .basedOn = DEFAULT_FONT,
                         .extra = HIDDEN,
                         .run = superscript});
    if (!ownFootnoteStyle) {
        xml += styleElement({.type = PARAGRAPH,
                             .id = QStringLiteral("FootnoteText"),
                             .name = QStringLiteral("footnote text"),
                             .basedOn = normal,
                             .extra = HIDDEN,
                             .paragraph = NO_INDENT,
                             .run = QStringLiteral(
                                 "<w:rPr><w:sz w:val=\"20\"/><w:szCs w:val=\"20\"/></w:rPr>")});
    }
    if (!m_styleIds.contains(QStringLiteral("caption"))) {
        xml += styleElement({.type = PARAGRAPH,
                             .id = QStringLiteral("Caption"),
                             .name = QStringLiteral("caption"),
                             .basedOn = normal,
                             .next = normal,
                             .extra = QStringLiteral("<w:qFormat/>"),
                             .paragraph = NO_INDENT,
                             .run = QStringLiteral("<w:rPr><w:i/><w:iCs/></w:rPr>")});
    }
    xml += styleElement({.type = CHARACTER,
                         .id = HYPERLINK_STYLE,
                         .name = HYPERLINK_STYLE,
                         .basedOn = DEFAULT_FONT,
                         .extra = HIDDEN,
                         .run = QStringLiteral(
                             "<w:rPr><w:color w:val=\"0563C1\"/><w:u w:val=\"single\"/></w:rPr>")});
    xml += styleElement({.type = PARAGRAPH,
                         .id = QStringLiteral("Footer"),
                         .name = QStringLiteral("footer"),
                         .basedOn = normal,
                         .extra = HIDDEN,
                         .paragraph = NO_INDENT + QStringLiteral("<w:jc w:val=\"center\"/>")});
    if (m_book.runningHead != RunningHead::None) {
        // The running head: smaller capitals a little apart, as on the pages of a PDF
        const QString size = number(halfPoints(RUNNING_HEAD_SCALE * normalSize));
        xml += styleElement({.type = PARAGRAPH,
                             .id = QStringLiteral("Header"),
                             .name = QStringLiteral("header"),
                             .basedOn = normal,
                             .extra = HIDDEN,
                             .paragraph = QStringLiteral("<w:spacing w:before=\"0\" w:after=\"0\"/>") +
                                          NO_INDENT + QStringLiteral("<w:jc w:val=\"center\"/>"),
                             .run = QStringLiteral("<w:rPr><w:caps/>") +
                                    valueElement("spacing", number(RUNNING_HEAD_SPACING_TWIPS)) +
                                    valueElement("sz", size) + valueElement("szCs", size) +
                                    QStringLiteral("</w:rPr>")});
    }
    return xml + contentsStyles(m_styleIds.contains(headingStyleId(1))) + commentStyles();
}

}  // namespace kalahari::editor::exporting::docx
