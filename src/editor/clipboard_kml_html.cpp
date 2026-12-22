// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_kml_html.cpp
/// @brief The HTML of KML for other programs: its paragraphs, lists, tables, images, links,
///        formatting and notes

#include <kalahari/editor/clipboard_handler.h>

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QChar>
#include <QColor>
#include <QDir>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::editor {

using clipboard::isFieldElement;
using clipboard::isNoteElement;

namespace {

/// @brief A number of an attribute of KML, when it is one other than 0
std::optional<double> nonZeroNumberOf(const QXmlStreamAttributes& attrs, const QString& name)
{
    bool ok = false;
    const double value = attrs.value(name).toDouble(&ok);
    return ok && value != 0.0 ? std::optional<double>(value) : std::nullopt;
}

/// @brief The name of a color of an attribute of KML for CSS, when it is a color
std::optional<QString> colorNameOf(const QXmlStreamAttributes& attrs, const QString& name)
{
    const QColor color(attrs.value(name).toString());
    return color.isValid() ? std::optional<QString>(color.name()) : std::nullopt;
}

/// @brief CSS for the inline style attributes (font, size, color, bg, caps, spacing) of a KML
///        tag
QString inlineStyleCss(const QXmlStreamAttributes& attrs)
{
    QStringList css;
    QString family = attrs.value(QStringLiteral("font")).toString();
    family.remove(QLatin1Char('\'')).remove(QLatin1Char(';'));
    if (!family.isEmpty()) {
        css << QStringLiteral("font-family:'%1'").arg(family);
    }
    if (const auto size = nonZeroNumberOf(attrs, QStringLiteral("size")); size && *size > 0) {
        css << QStringLiteral("font-size:%1pt").arg(*size);
    }
    if (const auto color = colorNameOf(attrs, QStringLiteral("color"))) {
        css << QStringLiteral("color:") + *color;
    }
    if (const auto background = colorNameOf(attrs, QStringLiteral("bg"))) {
        css << QStringLiteral("background-color:") + *background;
    }
    const QStringView caps = attrs.value(QStringLiteral("caps"));
    if (caps == u"small") {
        css << QStringLiteral("font-variant:small-caps");
    } else if (caps == u"all") {
        css << QStringLiteral("text-transform:uppercase");
    }
    if (const auto spacing = nonZeroNumberOf(attrs, QStringLiteral("spacing"))) {
        css << QStringLiteral("letter-spacing:%1pt").arg(*spacing);
    }
    return css.join(QLatin1Char(';'));
}

/// @brief Whether a paragraph of KML in a style is a quote in HTML
bool isQuoteStyle(const QString& style)
{
    return style == QStringLiteral("quote") || style == QStringLiteral("block_quote");
}

/// @brief The level of a KML heading element (h1-h3), 0 for any other element
int headingLevelOfTag(const QString& tag)
{
    if (tag.size() == 2 && tag.at(0) == u'h' && tag.at(1) >= u'1' && tag.at(1) <= u'3') {
        return tag.at(1).digitValue();
    }
    return 0;
}

/// @brief The CSS of an alignment of KML that HTML writes (the left one is the default)
std::optional<QString> alignmentCss(const QString& align)
{
    if (align == QStringLiteral("center") || align == QStringLiteral("right") ||
        align == QStringLiteral("justify")) {
        return QStringLiteral("text-align:") + align;
    }
    return std::nullopt;
}

/// @brief The width of a column of KML in percent of the table's; 0 for a width of another
///        unit
double columnPercentOf(const QXmlStreamAttributes& attrs)
{
    const QString width = attrs.value(QStringLiteral("width")).toString().trimmed();
    if (!width.endsWith(QLatin1Char('%'))) {
        return 0.0;
    }
    bool ok = false;
    const double percent = width.chopped(1).toDouble(&ok);
    return ok && percent > 0.0 ? percent : 0.0;
}

/// @brief The type attribute of a list of numbers of a format; empty for the decimal numbers
QString listTypeOf(ListNumberFormat format)
{
    static const QHash<ListNumberFormat, QString> types = {
        {ListNumberFormat::LowerAlpha, QStringLiteral("a")},
        {ListNumberFormat::UpperAlpha, QStringLiteral("A")},
        {ListNumberFormat::LowerRoman, QStringLiteral("i")},
        {ListNumberFormat::UpperRoman, QStringLiteral("I")}};
    return types.value(format);
}

/// @brief The no-break space: a paragraph or line that other programs keep although it is
///        empty
QString keptEmptyLine()
{
    return {QChar(QChar::Nbsp)};
}

/// @brief Plain HTML of KML that other programs paste (ClipboardHandler::kmlToHtml())
///
/// Paragraphs and headings with their alignment, quotes, lines and page breaks, the basic
/// formatting tags and the explicit inline styles. Metadata (annotation anchors, the old
/// footnotes), text runs and unknown elements keep only their text; the annotations
/// themselves stay out. A note is its number, a link to its text after the text, as
/// LibreOffice writes it (Word and LibreOffice paste it as a note).
class KmlHtml {
public:
    /// @param items The marks of the list items, the texts of the fields and the numbers of
    ///        the notes
    /// @param sceneBreakStyle The look of the scene breaks; empty: the setting
    /// @param imagesFolder The folder of the images; empty: the images are left out
    KmlHtml(ListMarks items, QString sceneBreakStyle, QString imagesFolder)
        : m_items(std::move(items))
        , m_breakStyle(std::move(sceneBreakStyle))
        , m_imagesFolder(std::move(imagesFolder))
        , m_writer(&m_html)
    {
    }

    /// @brief The HTML of @p kml, and after it the texts of its notes
    QString htmlOf(const QString& kml);

private:
    /// @brief Write the HTML of @p kml, its notes by their numbers
    void writeBody(const QString& kml);

    /// @brief An element of KML read and not ended yet
    struct OpenElement {
        bool written = false;    ///< The element wrote an HTML element to close
        bool paragraph = false;  ///< The element is a paragraph, a heading or a list item
        bool list = false;       ///< The element is a list (ol or ul)
        bool numbered = false;   ///< A list of numbers
        int nextNumber = -1;     ///< The number its next item has without a value of its own
        bool row = false;        ///< A row of a table (its tr is written with its first cell)
        bool cell = false;       ///< A cell of a table
        bool table = false;      ///< A table
        bool link = false;       ///< A link (a)
    };

    /// @brief The table written: the widths of its columns (in percent), its rows so far, the
    ///        column of the next cell of its first row, and whether its header (thead) is open
    struct OpenTable {
        std::vector<double> widths;
        int rows = 0;
        int column = 0;
        bool head = false;
        double rowHeight = 0.0;  ///< The least height of the row, in points
    };

    /// @brief A note written, for its text after the text: its name (sdfootnote1,
    ///        sdendnote1), its number and its text
    struct WrittenNote {
        QString name;
        QString number;
        QString content;
    };

    void startElement();
    bool writeInlineObject(const QString& tag);
    void writeField();
    void writeNote();
    void writeImage();
    bool writeTextLevelElement(const QString& tag);
    void writeListOfFigures();
    void writeSceneBreak();
    bool startTablePart(const QString& tag, const QXmlStreamAttributes& attrs);
    void startTable(const QXmlStreamAttributes& attrs);
    void startRowOfCell(OpenTable& table, bool header);
    void startCell(OpenTable& table, const QString& tag, const QXmlStreamAttributes& attrs);
    void writeColumnsWidth(const OpenTable& table, int columns);
    void startList(const QString& tag, const QXmlStreamAttributes& attrs);
    void writeBulletType(const QString& bullet);
    int writeNumbering(const ListLevel& format);
    void startListItem(const QXmlStreamAttributes& attrs);
    OpenElement startTextElement(const QString& tag, const QXmlStreamAttributes& attrs);
    void endElement();
    void writeText();
    void writeNotes();
    void startBlock(const QString& name, bool quote, const QString& align,
                    const QString& style = QString());
    void writePendingPageBreak();
    void wroteText(bool endsWithBreak = false);

    ListMarks m_items;
    QString m_breakStyle;
    QString m_imagesFolder;
    QString m_html;
    QXmlStreamWriter m_writer;
    QXmlStreamReader m_reader;
    size_t m_itemIndex = 0;   ///< Of the next <li>
    size_t m_fieldIndex = 0;  ///< Of the next field or list of figures
    size_t m_noteIndex = 0;   ///< Of the next note
    std::vector<OpenElement> m_open;
    bool m_emptyParagraph = false;
    bool m_endsWithBreak = false;  ///< The paragraph's text so far ends with a line break
    bool m_inQuote = false;        ///< A blockquote is open, for paragraphs in a quote style
    bool m_pageBreak = false;      ///< A page break comes before the next element
    std::optional<OpenTable> m_table;
    std::vector<WrittenNote> m_footnotes;
    std::vector<WrittenNote> m_endnotes;
};

QString KmlHtml::htmlOf(const QString& kml)
{
    writeBody(kml);
    writeNotes();
    return m_html;
}

void KmlHtml::writeBody(const QString& kml)
{
    m_reader.addData(KmlFormatRegistry::withRootElement(kml));
    while (!m_reader.atEnd()) {
        switch (m_reader.readNext()) {
            case QXmlStreamReader::StartElement:
                startElement();
                break;
            case QXmlStreamReader::EndElement:
                endElement();
                break;
            case QXmlStreamReader::Characters:
                writeText();
                break;
            default:
                break;
        }
    }
}

void KmlHtml::startElement()
{
    const QString tag = m_reader.name().toString();
    if (writeInlineObject(tag)) {
        return;
    }
    const QXmlStreamAttributes attrs = m_reader.attributes();
    // The elements of the text's level: children of the root element
    if ((m_open.size() == 1 && writeTextLevelElement(tag)) || startTablePart(tag, attrs)) {
        return;
    }
    if (tag == QStringLiteral("ol") || tag == QStringLiteral("ul")) {
        startList(tag, attrs);
    } else if (tag == QStringLiteral("li")) {
        startListItem(attrs);
    } else {
        m_open.push_back(startTextElement(tag, attrs));
    }
}

/// @brief Write an element of KML that holds no text of its own: the annotations (left
///        out), a field, a note, a line break or an image
/// @return Whether @p tag is one
bool KmlHtml::writeInlineObject(const QString& tag)
{
    const QXmlStreamAttributes attrs = m_reader.attributes();
    if (tag == QStringLiteral("annotations")) {
        m_reader.skipCurrentElement();
    } else if (isFieldElement(tag, attrs)) {
        writeField();
    } else if (isNoteElement(tag, attrs)) {
        writeNote();
    } else if (tag == QStringLiteral("br")) {
        // A line break in the paragraph
        m_writer.writeEmptyElement(QStringLiteral("br"));
        m_reader.skipCurrentElement();
        wroteText(true);
    } else if (tag == QStringLiteral("img")) {
        writeImage();
    } else {
        return false;
    }
    return true;
}

/// @brief Write a field: the text the editor shows
void KmlHtml::writeField()
{
    if (m_fieldIndex < m_items.fields.size() && !m_items.fields[m_fieldIndex].isEmpty()) {
        m_writer.writeCharacters(m_items.fields[m_fieldIndex]);
        wroteText();
    }
    ++m_fieldIndex;
    m_reader.skipCurrentElement();
}

/// @brief Write a note: its number, a link to its text (not in a link of the text)
void KmlHtml::writeNote()
{
    const Footnote note = readNoteElement(m_reader);
    std::vector<WrittenNote>& notes = note.kind == NoteKind::Endnote ? m_endnotes : m_footnotes;
    const QString kind = note.kind == NoteKind::Endnote ? QStringLiteral("sdendnote")
                                                        : QStringLiteral("sdfootnote");
    const int count = static_cast<int>(notes.size()) + 1;
    WrittenNote written{
        .name = kind + QString::number(count),
        .number = clipboard::noteNumberShown(m_items, m_noteIndex, note.kind, count),
        .content = note.content};
    ++m_noteIndex;
    const bool inLink =
        std::ranges::any_of(m_open, [](const OpenElement& e) { return e.link; });
    if (!inLink) {
        m_writer.writeStartElement(QStringLiteral("a"));
        m_writer.writeAttribute(QStringLiteral("class"), kind + QStringLiteral("anc"));
        m_writer.writeAttribute(QStringLiteral("name"), written.name + QStringLiteral("anc"));
        m_writer.writeAttribute(QStringLiteral("href"),
                                QLatin1Char('#') + written.name + QStringLiteral("sym"));
    }
    m_writer.writeTextElement(QStringLiteral("sup"), written.number);
    if (!inLink) {
        m_writer.writeEndElement();  // a
    }
    notes.push_back(std::move(written));
    wroteText();
}

/// @brief Write an image: the address of its file, its text and its width
void KmlHtml::writeImage()
{
    const ImageProperties image = imagePropertiesOfKml(m_reader.attributes());
    m_reader.skipCurrentElement();
    if (m_imagesFolder.isEmpty() || !isSafeImageSource(image.source)) {
        return;
    }
    const QString file =
        QDir::cleanPath(m_imagesFolder + QLatin1Char('/') +
                        QString(image.source).replace(QLatin1Char('\\'), QLatin1Char('/')));
    m_writer.writeEmptyElement(QStringLiteral("img"));
    m_writer.writeAttribute(QStringLiteral("src"), QUrl::fromLocalFile(file).toString());
    if (!image.alt.isEmpty()) {
        m_writer.writeAttribute(QStringLiteral("alt"), image.alt);
    }
    if (image.unit == ImageWidthUnit::Percent) {
        m_writer.writeAttribute(QStringLiteral("style"),
                                QStringLiteral("width:%1%").arg(image.width));
    } else if (image.unit == ImageWidthUnit::Centimeters) {
        m_writer.writeAttribute(QStringLiteral("style"),
                                QStringLiteral("width:%1cm").arg(image.width));
    }
    wroteText();
}

/// @brief Write an element only the text's level has: a page break, a line, a list of
///        figures or a scene break
/// @return Whether @p tag is one
bool KmlHtml::writeTextLevelElement(const QString& tag)
{
    if (tag == QStringLiteral("page-break")) {
        writePendingPageBreak();  // two in a row: an empty page between
        m_pageBreak = true;
    } else if (tag == QStringLiteral("hr")) {
        startBlock(QStringLiteral("hr"), false, QString());
        m_writer.writeEndElement();
    } else if (tag == QStringLiteral("list-of-figures")) {
        writeListOfFigures();
    } else if (tag == QStringLiteral("scene-break")) {
        writeSceneBreak();
    } else {
        return false;
    }
    m_reader.skipCurrentElement();
    return true;
}

/// @brief Write a list of figures: its rows, a paragraph each
void KmlHtml::writeListOfFigures()
{
    if (m_fieldIndex < m_items.fields.size()) {
        for (const QString& row : m_items.fields[m_fieldIndex].split(QLatin1Char('\n'))) {
            startBlock(QStringLiteral("p"), false, QString());
            m_writer.writeCharacters(row.isEmpty() ? keptEmptyLine() : row);
            m_writer.writeEndElement();
        }
    }
    ++m_fieldIndex;
}

/// @brief Write a scene break as it looks in the editor: a short line, an empty line, a
///        symbol
void KmlHtml::writeSceneBreak()
{
    if (m_breakStyle.isEmpty()) {
        m_breakStyle = ClipboardHandler::sceneBreakStyle();
    }
    if (m_breakStyle == QStringLiteral("line")) {
        startBlock(QStringLiteral("hr"), false, QString());
        m_writer.writeAttribute(QStringLiteral("width"), QStringLiteral("30%"));
    } else {
        const QString text = clipboard::sceneBreakText(m_breakStyle);
        startBlock(QStringLiteral("p"), false,
                   text.isEmpty() ? QString() : QStringLiteral("center"));
        m_writer.writeCharacters(text.isEmpty() ? keptEmptyLine() : text);
    }
    m_writer.writeEndElement();
}

/// @brief Start an element of a table: the table, a column, a row or a cell
/// @return Whether @p tag is one, where it may be (a table holds none)
bool KmlHtml::startTablePart(const QString& tag, const QXmlStreamAttributes& attrs)
{
    if (tag == QStringLiteral("table")) {
        if (m_table) {
            m_reader.skipCurrentElement();  // a table holds none
        } else {
            startTable(attrs);
        }
        return true;
    }
    if (!m_table) {
        return false;
    }
    OpenTable& table = *m_table;
    if (tag == QStringLiteral("col")) {
        table.widths.push_back(columnPercentOf(attrs));
        m_reader.skipCurrentElement();
    } else if (tag == QStringLiteral("tr")) {
        ++table.rows;
        table.column = 0;
        table.rowHeight = rowPropertiesOfKml(attrs).minHeight;
        m_open.push_back(OpenElement{.row = true});
    } else if ((tag == QStringLiteral("th") || tag == QStringLiteral("td")) &&
               m_open.back().row) {
        startCell(table, tag, attrs);
    } else {
        return false;
    }
    return true;
}

/// @brief Start a table: as wide as the text or of its width, where it is, with its lines (a
///        thin grid at first): Word, LibreOffice and the browsers show it as the editor does
void KmlHtml::startTable(const QXmlStreamAttributes& attrs)
{
    const TableProperties properties = tablePropertiesOfKml(attrs);
    QStringList css{QStringLiteral("border-collapse:collapse")};
    if (properties.alignment == TableAlignment::Center) {
        css << QStringLiteral("margin-left:auto;margin-right:auto");
    } else if (properties.alignment == TableAlignment::Right) {
        css << QStringLiteral("margin-left:auto;margin-right:0");
    } else if (properties.indent > 0.0) {
        css << QStringLiteral("margin-left:") + kmlLength(properties.indent);
    }
    startBlock(QStringLiteral("table"), false, QString(), css.join(QLatin1Char(';')));
    m_writer.writeAttribute(QStringLiteral("border"), properties.borders.lines == BORDER_NONE
                                                          ? QStringLiteral("0")
                                                          : QStringLiteral("1"));
    m_writer.writeAttribute(QStringLiteral("cellspacing"), QStringLiteral("0"));
    m_writer.writeAttribute(QStringLiteral("cellpadding"), QStringLiteral("4"));
    if (properties.alignment != TableAlignment::Left) {
        m_writer.writeAttribute(QStringLiteral("align"),
                                properties.alignment == TableAlignment::Center
                                    ? QStringLiteral("center")
                                    : QStringLiteral("right"));
    }
    m_writer.writeAttribute(QStringLiteral("width"),
                            properties.width
                                ? QString::number(std::round(*properties.width / POINTS_PER_PIXEL))
                                : QStringLiteral("100%"));
    m_table = OpenTable{};
    m_open.push_back(OpenElement{.written = true, .table = true});
}

/// @brief Write the tr of the row of the cell started, when it is its first cell: the header
///        rows at the top are the table's thead
void KmlHtml::startRowOfCell(OpenTable& table, bool header)
{
    if (m_open.back().written) {
        return;
    }
    if (header && table.rows == 1) {
        m_writer.writeStartElement(QStringLiteral("thead"));
        table.head = true;
    } else if (!header && table.head) {
        m_writer.writeEndElement();  // thead
        table.head = false;
    }
    m_writer.writeStartElement(QStringLiteral("tr"));
    if (table.rowHeight > 0.0) {
        m_writer.writeAttribute(QStringLiteral("style"),
                                QStringLiteral("height:") + kmlLength(table.rowHeight));
    }
    m_open.back().written = true;
}

/// @brief Start a cell of a table, and its row with its first cell
void KmlHtml::startCell(OpenTable& table, const QString& tag, const QXmlStreamAttributes& attrs)
{
    startRowOfCell(table, tag == QStringLiteral("th"));
    m_writer.writeStartElement(tag);
    const int columns = cellSpanOfKml(attrs, QStringLiteral("colspan"));
    const int rows = cellSpanOfKml(attrs, QStringLiteral("rowspan"));
    if (columns > 1) {
        m_writer.writeAttribute(QStringLiteral("colspan"), QString::number(columns));
    }
    if (rows > 1) {
        m_writer.writeAttribute(QStringLiteral("rowspan"), QString::number(rows));
    }
    writeColumnsWidth(table, columns);
    const TableCellProperties cellProperties = cellPropertiesOfKml(attrs);
    QString valign = QStringLiteral("top");
    if (cellProperties.alignment == CellAlignment::Middle) {
        valign = QStringLiteral("middle");
    } else if (cellProperties.alignment == CellAlignment::Bottom) {
        valign = QStringLiteral("bottom");
    }
    m_writer.writeAttribute(QStringLiteral("valign"), valign);
    if (cellProperties.background.isValid()) {
        m_writer.writeAttribute(QStringLiteral("style"), QStringLiteral("background-color:") +
                                                             cellProperties.background.name());
    }
    table.column += columns;
    m_open.push_back(OpenElement{.written = true, .cell = true});
}

/// @brief Write the width of the columns a cell of the first row spans, where all the
///        programs read the widths of the columns
void KmlHtml::writeColumnsWidth(const OpenTable& table, int columns)
{
    const auto first = static_cast<size_t>(table.column);
    const size_t end = first + static_cast<size_t>(columns);
    if (table.rows != 1 || end > table.widths.size()) {
        return;
    }
    double width = 0.0;
    for (size_t column = first; column < end; ++column) {
        width += table.widths[column];
    }
    if (width > 0.0) {
        m_writer.writeAttribute(QStringLiteral("width"),
                                QString::number(std::round(width * 100.0) / 100.0) +
                                    QLatin1Char('%'));
    }
}

/// @brief Start a list: of the text's level, or of a lower level in an item
void KmlHtml::startList(const QString& tag, const QXmlStreamAttributes& attrs)
{
    const int listLevel = static_cast<int>(
        std::count_if(m_open.begin(), m_open.end(), [](const OpenElement& e) { return e.list; }));
    const ListLevel format = listLevelFromKml(tag == QStringLiteral("ol"), attrs,
                                              std::min(listLevel, LIST_LEVELS - 1));
    const QString name = format.isBullet() ? QStringLiteral("ul") : QStringLiteral("ol");
    if (m_open.size() == 1) {
        startBlock(name, false, QString());
    } else {
        m_writer.writeStartElement(name);
    }
    OpenElement element{.written = true, .list = true, .numbered = !format.isBullet()};
    if (format.isBullet()) {
        writeBulletType(format.bullet);
    } else {
        element.nextNumber = writeNumbering(format);
    }
    m_open.push_back(element);
}

/// @brief Write the type of a list of bullets: the circle, the square, or the bullet in its
///        style (the disc is the default)
void KmlHtml::writeBulletType(const QString& bullet)
{
    const QChar first = bullet.isEmpty() ? QChar() : bullet.at(0);
    if (first == QChar(BULLET_CIRCLE)) {
        m_writer.writeAttribute(QStringLiteral("type"), QStringLiteral("circle"));
    } else if (first == QChar(BULLET_SQUARE)) {
        m_writer.writeAttribute(QStringLiteral("type"), QStringLiteral("square"));
    } else if (first != QChar(BULLET_DISC)) {
        m_writer.writeAttribute(QStringLiteral("style"),
                                QStringLiteral("list-style-type:'%1 '").arg(bullet));
    }
}

/// @brief Write the type of a list of numbers and the number of its first item, when it is
///        not 1
/// @return The number of its first item, as it is shown
int KmlHtml::writeNumbering(const ListLevel& format)
{
    if (const QString type = listTypeOf(format.format); !type.isEmpty()) {
        m_writer.writeAttribute(QStringLiteral("type"), type);
    }
    const int shown =
        m_itemIndex < m_items.numbers.size() ? m_items.numbers[m_itemIndex] : format.start;
    const int first = shown >= 0 ? shown : format.start;
    if (first != 1) {
        m_writer.writeAttribute(QStringLiteral("start"), QString::number(first));
    }
    return first;
}

/// @brief Start a list item: its number when it does not go on from the one before it
void KmlHtml::startListItem(const QXmlStreamAttributes& attrs)
{
    m_writer.writeStartElement(QStringLiteral("li"));
    const QString mark =
        m_itemIndex < m_items.marks.size() ? m_items.marks[m_itemIndex] : QString();
    const int number = m_itemIndex < m_items.numbers.size() ? m_items.numbers[m_itemIndex] : -1;
    ++m_itemIndex;
    QStringList css;
    if (mark.isEmpty() && m_itemIndex <= m_items.marks.size()) {
        css << QStringLiteral("list-style-type:none");
    }
    if (const auto align =
            alignmentCss(attrs.value(QStringLiteral("align")).toString().toLower())) {
        css << *align;
    }
    const auto list = std::ranges::find_if(std::views::reverse(m_open),
                                           [](const OpenElement& e) { return e.list; });
    if (list != m_open.rend() && list->numbered && number >= 0) {
        if (number != list->nextNumber) {
            m_writer.writeAttribute(QStringLiteral("value"), QString::number(number));
        }
        list->nextNumber = number + 1;
    }
    if (!css.isEmpty()) {
        m_writer.writeAttribute(QStringLiteral("style"), css.join(QLatin1Char(';')));
    }
    m_emptyParagraph = true;
    m_endsWithBreak = false;
    m_open.push_back(OpenElement{.written = true, .paragraph = true});
}

/// @brief Start an element of the text: a paragraph or a heading, a link the other program
///        may open (to a page or an e-mail address), a formatting tag, or any other element,
///        which keeps only its text
/// @return The element started
KmlHtml::OpenElement KmlHtml::startTextElement(const QString& tag,
                                               const QXmlStreamAttributes& attrs)
{
    const int level = headingLevelOfTag(tag);
    if (tag == QStringLiteral("p") || tag == QStringLiteral("paragraph") || level > 0) {
        startBlock(level > 0 ? tag : QStringLiteral("p"),
                   level == 0 && isQuoteStyle(attrs.value(QStringLiteral("style")).toString()),
                   attrs.value(QStringLiteral("align")).toString().toLower());
        m_emptyParagraph = true;
        m_endsWithBreak = false;
        return OpenElement{.written = true, .paragraph = true};
    }
    if (tag == QStringLiteral("a")) {
        const QString address = attrs.value(QStringLiteral("href")).toString().trimmed();
        if (!isOpenableLinkAddress(address)) {
            return {};
        }
        m_writer.writeStartElement(QStringLiteral("a"));
        m_writer.writeAttribute(QStringLiteral("href"), address);
        return OpenElement{.written = true, .link = true};
    }
    if (!KmlFormatRegistry::isFormattingTag(tag)) {
        return {};
    }
    const QString name = KmlFormatRegistry::canonicalFormattingTag(tag);
    const QString style = inlineStyleCss(attrs);
    if (name.isEmpty() && style.isEmpty()) {
        return {};
    }
    m_writer.writeStartElement(name.isEmpty() ? QStringLiteral("span") : name);
    if (!style.isEmpty()) {
        m_writer.writeAttribute(QStringLiteral("style"), style);
    }
    return OpenElement{.written = true};
}

void KmlHtml::endElement()
{
    if (m_open.empty()) {
        return;
    }
    const OpenElement element = m_open.back();
    m_open.pop_back();
    if (element.paragraph && (m_emptyParagraph || m_endsWithBreak)) {
        // Most programs drop an empty paragraph, and the empty line after a line break at a
        // paragraph's end - a no-break space keeps the line
        m_writer.writeCharacters(keptEmptyLine());
    }
    if (element.cell && m_inQuote) {
        m_writer.writeEndElement();  // the blockquote of the cell's last paragraph
        m_inQuote = false;
    }
    if (element.table && m_table && m_table->head) {
        m_writer.writeEndElement();  // thead: a table of header rows only
    }
    if (element.written) {
        m_writer.writeEndElement();
    }
    if (element.table) {
        m_table.reset();
    }
    if (m_open.empty()) {
        // The end of the text
        writePendingPageBreak();
        if (m_inQuote) {
            m_writer.writeEndElement();  // blockquote
            m_inQuote = false;
        }
    }
}

/// @brief Write the characters read: whitespace outside paragraphs is only the indentation
///        between them
void KmlHtml::writeText()
{
    const bool inParagraph =
        std::ranges::any_of(m_open, [](const OpenElement& e) { return e.paragraph; });
    if (!m_reader.text().isEmpty() && (inParagraph || !m_reader.isWhitespace())) {
        m_writer.writeCharacters(m_reader.text().toString());
        wroteText();
    }
}

/// @brief Add the texts of the notes after the text, the footnotes first: each in a div of
///        its name, after a link back to its number
void KmlHtml::writeNotes()
{
    for (const std::vector<WrittenNote>* notes : {&m_footnotes, &m_endnotes}) {
        for (const WrittenNote& note : *notes) {
            // A note's text has no notes of its own (noteFormatOf() keeps none)
            const QString noteKml = noteParagraphsKml(note.content);
            KmlHtml text(ClipboardHandler::listMarksOf(noteKml), m_breakStyle, QString());
            text.writeBody(noteKml);
            QString body = std::move(text.m_html);
            const QString kind = note.name.left(note.name.indexOf(QLatin1String("note")) + 4);
            const QString back =
                QStringLiteral("<a class=\"%1sym\" name=\"%2sym\" href=\"#%2anc\">%3</a>")
                    .arg(kind, note.name, note.number.toHtmlEscaped());
            const qsizetype paragraph = body.indexOf(QLatin1String("<p"));
            const qsizetype start =
                paragraph >= 0 ? body.indexOf(QLatin1Char('>'), paragraph) : -1;
            if (start >= 0) {
                body.insert(start + 1, back);
            } else {
                body.prepend(QStringLiteral("<p>") + back + QStringLiteral("</p>"));
            }
            m_html += QStringLiteral("<div id=\"") + note.name + QStringLiteral("\">") + body +
                    QStringLiteral("</div>");
        }
    }
}

/// @brief Start an element of the text's level: in a blockquote for a quote, after the page
///        break before it
void KmlHtml::startBlock(const QString& name, bool quote, const QString& align,
                         const QString& style)
{
    if (m_inQuote != quote) {
        if (m_inQuote) {
            m_writer.writeEndElement();  // blockquote
        } else {
            m_writer.writeStartElement(QStringLiteral("blockquote"));
        }
        m_inQuote = quote;
    }
    m_writer.writeStartElement(name);
    QStringList css;
    if (!style.isEmpty()) {
        css << style;
    }
    if (m_pageBreak) {
        css << QStringLiteral("page-break-before:always");
        m_pageBreak = false;
    }
    if (const auto alignment = alignmentCss(align)) {
        css << *alignment;
    }
    if (!css.isEmpty()) {
        m_writer.writeAttribute(QStringLiteral("style"), css.join(QLatin1Char(';')));
    }
}

/// @brief Write an empty line on a page of its own, for a page break that nothing follows
void KmlHtml::writePendingPageBreak()
{
    if (m_pageBreak) {
        startBlock(QStringLiteral("p"), false, QString());
        m_writer.writeCharacters(keptEmptyLine());
        m_writer.writeEndElement();
    }
}

/// @brief Note that the paragraph has text now
/// @param endsWithBreak The text written is a line break
void KmlHtml::wroteText(bool endsWithBreak)
{
    m_emptyParagraph = false;
    m_endsWithBreak = endsWithBreak;
}

}  // namespace

QString ClipboardHandler::kmlToHtml(const QString& kml, const QString& sceneBreakStyle,
                                    const ListMarks* marks, const QString& imagesFolder)
{
    if (kml.isEmpty()) {
        return {};
    }
    KmlHtml html(marks != nullptr ? *marks : listMarksOf(kml), sceneBreakStyle, imagesFolder);
    return html.htmlOf(kml);
}

}  // namespace kalahari::editor
