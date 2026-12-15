// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_handler.cpp
/// @brief Clipboard operations implementation (OpenSpec #00042 Phase 4.13-4.16): the HTML of
///        KML for other programs, and the clipboard's data of text copied in Kalahari
///
/// The paste operations are in clipboard_paste.cpp, the reading of other programs' HTML in
/// clipboard_html_notes.cpp and clipboard_pasted_*.cpp, the plain text of KML in
/// clipboard_kml_text.cpp.

#include <kalahari/editor/clipboard_handler.h>

#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/core/settings_manager.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QColor>
#include <QDir>
#include <QHash>
#include <QLatin1Char>
#include <QLatin1String>
#include <QMimeData>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kalahari::editor {

using clipboard::sceneBreakText;
using clipboard::spanOf;

namespace {

/// @brief CSS for the inline style attributes (font, size, color, bg, caps, spacing) of a KML
///        tag
QString inlineStyleCss(const QXmlStreamAttributes& attrs)
{
    QStringList css;
    if (attrs.hasAttribute(QStringLiteral("font"))) {
        QString family = attrs.value(QStringLiteral("font")).toString();
        family.remove(QLatin1Char('\'')).remove(QLatin1Char(';'));
        if (!family.isEmpty()) {
            css << QStringLiteral("font-family:'%1'").arg(family);
        }
    }
    if (attrs.hasAttribute(QStringLiteral("size"))) {
        bool ok = false;
        const double size = attrs.value(QStringLiteral("size")).toDouble(&ok);
        if (ok && size > 0) {
            css << QStringLiteral("font-size:%1pt").arg(size);
        }
    }
    if (attrs.hasAttribute(QStringLiteral("color"))) {
        const QColor color(attrs.value(QStringLiteral("color")).toString());
        if (color.isValid()) {
            css << QStringLiteral("color:") + color.name();
        }
    }
    if (attrs.hasAttribute(QStringLiteral("bg"))) {
        const QColor color(attrs.value(QStringLiteral("bg")).toString());
        if (color.isValid()) {
            css << QStringLiteral("background-color:") + color.name();
        }
    }
    const QStringView caps = attrs.value(QStringLiteral("caps"));
    if (caps == u"small") {
        css << QStringLiteral("font-variant:small-caps");
    } else if (caps == u"all") {
        css << QStringLiteral("text-transform:uppercase");
    }
    if (attrs.hasAttribute(QStringLiteral("spacing"))) {
        bool ok = false;
        const double spacing = attrs.value(QStringLiteral("spacing")).toDouble(&ok);
        if (ok && spacing != 0.0) {
            css << QStringLiteral("letter-spacing:%1pt").arg(spacing);
        }
    }
    return css.join(QLatin1Char(';'));
}

}  // namespace

/// @brief The rows or columns a cell of KML spans (its rowspan or colspan attribute)
int clipboard::spanOf(const QXmlStreamAttributes& attrs, const QString& name)
{
    bool ok = false;
    const int span = attrs.value(name).toString().trimmed().toInt(&ok);
    return ok ? std::clamp(span, 1, MAX_TABLE_SPAN) : 1;
}

// =============================================================================
// Scene breaks, lines and page breaks for other programs
// =============================================================================

/// @brief The text of a scene break of a look ("asterisks", "asterism", "fleuron", "line",
///        "blank"; the asterisks for any other)
QString clipboard::sceneBreakText(const QString& style)
{
    if (style == QStringLiteral("asterism")) {
        return QString(QChar(0x2042));  // ⁂
    }
    if (style == QStringLiteral("fleuron")) {
        return QString(QChar(0x2766));  // ❦
    }
    if (style == QStringLiteral("line")) {
        return QString(3, QChar(0x2500));  // ───, a short line
    }
    if (style == QStringLiteral("blank")) {
        return QString();
    }
    return QStringLiteral("* * *");
}

namespace {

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

}  // namespace

// =============================================================================
// Format Conversion
// =============================================================================

PasteMode ClipboardHandler::pasteModeFromId(const QString& id)
{
    if (id == QLatin1String(PASTE_MODE_SOURCE)) {
        return PasteMode::Source;
    }
    if (id == QLatin1String(PASTE_MODE_TEXT)) {
        return PasteMode::Text;
    }
    return PasteMode::Merge;
}

QString ClipboardHandler::sceneBreakStyle()
{
    return QString::fromStdString(core::SettingsManager::getInstance().get<std::string>(
        "editor.sceneBreak.style", std::string("asterisks")));
}

QString ClipboardHandler::htmlDocument(const QString& fragment)
{
    return QStringLiteral("<html><head><meta charset=\"utf-8\"></head><body>"
                          "<!--StartFragment-->") +
           fragment + QStringLiteral("<!--EndFragment--></body></html>");
}

std::unique_ptr<QMimeData> ClipboardHandler::mimeDataOf(const QString& kml, const ListMarks* marks,
                                                        const QString& imagesFolder)
{
    auto mimeData = std::make_unique<QMimeData>();
    mimeData->setText(kmlToText(kml, QString(), marks));
    mimeData->setHtml(htmlDocument(kmlToHtml(kml, QString(), marks, imagesFolder)));
    mimeData->setData(QString::fromLatin1(MIME_KML), kml.toUtf8());
    if (!imagesFolder.isEmpty() && kml.contains(QStringLiteral("<img"))) {
        mimeData->setData(QString::fromLatin1(MIME_IMAGES_FOLDER), imagesFolder.toUtf8());
    }
    return mimeData;
}

QString ClipboardHandler::kmlToHtml(const QString& kml, const QString& sceneBreakStyle,
                                    const ListMarks* marks, const QString& imagesFolder)
{
    if (kml.isEmpty()) {
        return QString();
    }
    const ListMarks counted = marks != nullptr ? ListMarks{} : listMarksOf(kml);
    const ListMarks& items = marks != nullptr ? *marks : counted;
    size_t itemIndex = 0;   // of the next <li>
    size_t fieldIndex = 0;  // of the next field or list of figures
    size_t noteIndex = 0;   // of the next note

    // Plain HTML that other programs paste: paragraphs and headings with their alignment,
    // quotes, lines and page breaks, the basic formatting tags and the explicit inline
    // styles. Metadata (annotation anchors, the old footnotes), text runs and unknown elements
    // keep only their text; the annotations themselves stay out. A note is its number, a
    // link to its text after the text, as LibreOffice writes it (Word and LibreOffice paste
    // it as a note).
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
    std::vector<OpenElement> open;
    bool emptyParagraph = false;
    bool endsWithBreak = false;  ///< The paragraph's text so far ends with a line break
    bool inQuote = false;        ///< A blockquote is open, for paragraphs in a quote style
    bool pageBreak = false;      ///< A page break comes before the next element
    QString breakStyle = sceneBreakStyle;

    // The table written: the widths of its columns (in percent), its rows so far, the column
    // of the next cell of its first row, and whether its header (thead) is open
    struct OpenTable {
        std::vector<double> widths;
        int rows = 0;
        int column = 0;
        bool head = false;
        double rowHeight = 0.0;  ///< The least height of the row, in points
    };
    std::optional<OpenTable> table;

    // The notes, for their texts after the text: the name of each (sdfootnote1, sdendnote1),
    // its number and its text
    struct WrittenNote {
        QString name;
        QString number;
        QString content;
    };
    std::vector<WrittenNote> footnotes;
    std::vector<WrittenNote> endnotes;

    QString html;
    QXmlStreamWriter writer(&html);
    QXmlStreamReader reader(KmlFormatRegistry::withRootElement(kml));

    // The start of an element of the text's level: in a blockquote for a quote, after the
    // page break before it
    const auto startElement = [&](const QString& name, bool quote, const QString& align,
                                  const QString& style = QString()) {
        if (inQuote && !quote) {
            writer.writeEndElement();  // blockquote
            inQuote = false;
        }
        if (quote && !inQuote) {
            writer.writeStartElement(QStringLiteral("blockquote"));
            inQuote = true;
        }
        writer.writeStartElement(name);
        QStringList css;
        if (!style.isEmpty()) {
            css << style;
        }
        if (pageBreak) {
            css << QStringLiteral("page-break-before:always");
            pageBreak = false;
        }
        if (align == QStringLiteral("center") || align == QStringLiteral("right") ||
            align == QStringLiteral("justify")) {
            css << QStringLiteral("text-align:") + align;
        }
        if (!css.isEmpty()) {
            writer.writeAttribute(QStringLiteral("style"), css.join(QLatin1Char(';')));
        }
    };
    // An empty line on a page of its own, for a page break that nothing follows
    const auto writePendingPageBreak = [&]() {
        if (pageBreak) {
            startElement(QStringLiteral("p"), false, QString());
            writer.writeCharacters(QString(QChar(QChar::Nbsp)));
            writer.writeEndElement();
        }
    };

    while (!reader.atEnd()) {
        switch (reader.readNext()) {
            case QXmlStreamReader::StartElement: {
                const QString tag = reader.name().toString();
                if (tag == QStringLiteral("annotations")) {
                    reader.skipCurrentElement();
                    break;
                }
                if (tag == QStringLiteral("caption-number") ||
                    tag == QStringLiteral("cross-reference") ||
                    (tag == QStringLiteral("field") && textFieldOfKml(reader.attributes()))) {
                    // A field: the text the editor shows
                    if (fieldIndex < items.fields.size() && !items.fields[fieldIndex].isEmpty()) {
                        writer.writeCharacters(items.fields[fieldIndex]);
                        emptyParagraph = false;
                        endsWithBreak = false;
                    }
                    ++fieldIndex;
                    reader.skipCurrentElement();
                    break;
                }
                if ((tag == QStringLiteral("footnote") && !isOldFootnote(reader.attributes())) ||
                    tag == QStringLiteral("endnote")) {
                    // A note: its number, a link to its text (not in a link of the text)
                    const Footnote note = readNoteElement(reader);
                    const bool endnote = note.kind == NoteKind::Endnote;
                    std::vector<WrittenNote>& notes = endnote ? endnotes : footnotes;
                    const QString kind =
                        endnote ? QStringLiteral("sdendnote") : QStringLiteral("sdfootnote");
                    const int count = static_cast<int>(notes.size()) + 1;
                    WrittenNote written{kind + QString::number(count),
                                        noteIndex < items.notes.size() ? items.notes[noteIndex]
                                                                       : QString(),
                                        note.content};
                    ++noteIndex;
                    if (written.number.isEmpty()) {
                        const NoteNumberFormat numbering =
                            endnote ? NoteNumberFormat::LowerRoman : NoteNumberFormat::Decimal;
                        written.number = noteNumberText(count, numbering);
                    }
                    const bool inLink = std::any_of(open.begin(), open.end(),
                                                    [](const OpenElement& e) { return e.link; });
                    if (!inLink) {
                        writer.writeStartElement(QStringLiteral("a"));
                        writer.writeAttribute(QStringLiteral("class"),
                                              kind + QStringLiteral("anc"));
                        writer.writeAttribute(QStringLiteral("name"),
                                              written.name + QStringLiteral("anc"));
                        writer.writeAttribute(QStringLiteral("href"), QLatin1Char('#') +
                                                                          written.name +
                                                                          QStringLiteral("sym"));
                    }
                    writer.writeTextElement(QStringLiteral("sup"), written.number);
                    if (!inLink) {
                        writer.writeEndElement();  // a
                    }
                    notes.push_back(std::move(written));
                    emptyParagraph = false;
                    endsWithBreak = false;
                    break;
                }
                if (tag == QStringLiteral("br")) {
                    // A line break in the paragraph
                    writer.writeEmptyElement(QStringLiteral("br"));
                    reader.skipCurrentElement();
                    emptyParagraph = false;
                    endsWithBreak = true;
                    break;
                }
                if (tag == QStringLiteral("img")) {
                    // An image: the address of its file, its text and its width
                    const ImageProperties image = imagePropertiesOfKml(reader.attributes());
                    reader.skipCurrentElement();
                    if (imagesFolder.isEmpty() || !isSafeImageSource(image.source)) {
                        break;
                    }
                    const QString file = QDir::cleanPath(
                        imagesFolder + QLatin1Char('/') +
                        QString(image.source).replace(QLatin1Char('\\'), QLatin1Char('/')));
                    writer.writeEmptyElement(QStringLiteral("img"));
                    writer.writeAttribute(QStringLiteral("src"), QUrl::fromLocalFile(file).toString());
                    if (!image.alt.isEmpty()) {
                        writer.writeAttribute(QStringLiteral("alt"), image.alt);
                    }
                    if (image.unit == ImageWidthUnit::Percent) {
                        writer.writeAttribute(QStringLiteral("style"),
                                              QStringLiteral("width:%1%").arg(image.width));
                    } else if (image.unit == ImageWidthUnit::Centimeters) {
                        writer.writeAttribute(QStringLiteral("style"),
                                              QStringLiteral("width:%1cm").arg(image.width));
                    }
                    emptyParagraph = false;
                    endsWithBreak = false;
                    break;
                }
                const QXmlStreamAttributes attrs = reader.attributes();
                // The elements of the text's level: children of the root element
                if (open.size() == 1) {
                    if (tag == QStringLiteral("page-break")) {
                        writePendingPageBreak();  // two in a row: an empty page between
                        pageBreak = true;
                        reader.skipCurrentElement();
                        break;
                    }
                    if (tag == QStringLiteral("hr")) {
                        startElement(QStringLiteral("hr"), false, QString());
                        writer.writeEndElement();
                        reader.skipCurrentElement();
                        break;
                    }
                    if (tag == QStringLiteral("list-of-figures")) {
                        // Its rows, a paragraph each
                        if (fieldIndex < items.fields.size()) {
                            for (const QString& row :
                                 items.fields[fieldIndex].split(QLatin1Char('\n'))) {
                                startElement(QStringLiteral("p"), false, QString());
                                writer.writeCharacters(row.isEmpty() ? QString(QChar(QChar::Nbsp))
                                                                     : row);
                                writer.writeEndElement();
                            }
                        }
                        ++fieldIndex;
                        reader.skipCurrentElement();
                        break;
                    }
                    if (tag == QStringLiteral("scene-break")) {
                        // As it looks in the editor: a short line, an empty line, a symbol
                        if (breakStyle.isEmpty()) {
                            breakStyle = ClipboardHandler::sceneBreakStyle();
                        }
                        if (breakStyle == QStringLiteral("line")) {
                            startElement(QStringLiteral("hr"), false, QString());
                            writer.writeAttribute(QStringLiteral("width"), QStringLiteral("30%"));
                        } else {
                            const QString text = sceneBreakText(breakStyle);
                            startElement(QStringLiteral("p"), false,
                                         text.isEmpty() ? QString() : QStringLiteral("center"));
                            writer.writeCharacters(text.isEmpty() ? QString(QChar(QChar::Nbsp))
                                                                  : text);
                        }
                        writer.writeEndElement();
                        reader.skipCurrentElement();
                        break;
                    }
                }
                OpenElement element;
                if (tag == QStringLiteral("table")) {
                    if (table) {
                        reader.skipCurrentElement();  // a table holds none
                        break;
                    }
                    // As wide as the text or of its width, where it is, with its lines (a
                    // thin grid at first): Word, LibreOffice and the browsers show it as the
                    // editor does
                    const TableProperties properties = tablePropertiesOfKml(attrs);
                    QStringList css{QStringLiteral("border-collapse:collapse")};
                    if (properties.alignment == TableAlignment::Center) {
                        css << QStringLiteral("margin-left:auto;margin-right:auto");
                    } else if (properties.alignment == TableAlignment::Right) {
                        css << QStringLiteral("margin-left:auto;margin-right:0");
                    } else if (properties.indent > 0.0) {
                        css << QStringLiteral("margin-left:") + kmlLength(properties.indent);
                    }
                    startElement(QStringLiteral("table"), false, QString(),
                                 css.join(QLatin1Char(';')));
                    writer.writeAttribute(
                        QStringLiteral("border"),
                        properties.borders.lines == BORDER_NONE ? QStringLiteral("0")
                                                                : QStringLiteral("1"));
                    writer.writeAttribute(QStringLiteral("cellspacing"), QStringLiteral("0"));
                    writer.writeAttribute(QStringLiteral("cellpadding"), QStringLiteral("4"));
                    if (properties.alignment != TableAlignment::Left) {
                        writer.writeAttribute(QStringLiteral("align"),
                                              properties.alignment == TableAlignment::Center
                                                  ? QStringLiteral("center")
                                                  : QStringLiteral("right"));
                    }
                    writer.writeAttribute(
                        QStringLiteral("width"),
                        properties.width
                            ? QString::number(std::round(*properties.width * 4.0 / 3.0))
                            : QStringLiteral("100%"));
                    table = OpenTable{};
                    element.written = true;
                    element.table = true;
                    open.push_back(element);
                    break;
                }
                if (table && tag == QStringLiteral("col")) {
                    const QString width = attrs.value(QStringLiteral("width")).toString().trimmed();
                    bool ok = false;
                    const double percent =
                        width.endsWith(QLatin1Char('%')) ? width.chopped(1).toDouble(&ok) : 0.0;
                    table->widths.push_back(ok && percent > 0.0 ? percent : 0.0);
                    reader.skipCurrentElement();
                    break;
                }
                if (table && tag == QStringLiteral("tr")) {
                    ++table->rows;
                    table->column = 0;
                    table->rowHeight = rowPropertiesOfKml(attrs).minHeight;
                    element.row = true;
                    open.push_back(element);
                    break;
                }
                if (table && (tag == QStringLiteral("th") || tag == QStringLiteral("td")) &&
                    open.back().row) {
                    // The row starts with its first cell: the header rows at the top are the
                    // table's thead
                    const bool header = tag == QStringLiteral("th");
                    if (!open.back().written) {
                        if (header && table->rows == 1) {
                            writer.writeStartElement(QStringLiteral("thead"));
                            table->head = true;
                        } else if (!header && table->head) {
                            writer.writeEndElement();  // thead
                            table->head = false;
                        }
                        writer.writeStartElement(QStringLiteral("tr"));
                        if (table->rowHeight > 0.0) {
                            writer.writeAttribute(QStringLiteral("style"),
                                                  QStringLiteral("height:") +
                                                      kmlLength(table->rowHeight));
                        }
                        open.back().written = true;
                    }
                    writer.writeStartElement(tag);
                    const int columns = spanOf(attrs, QStringLiteral("colspan"));
                    const int rows = spanOf(attrs, QStringLiteral("rowspan"));
                    if (columns > 1) {
                        writer.writeAttribute(QStringLiteral("colspan"), QString::number(columns));
                    }
                    if (rows > 1) {
                        writer.writeAttribute(QStringLiteral("rowspan"), QString::number(rows));
                    }
                    // The widths of the columns on the cells of the first row, where all the
                    // programs read them
                    const auto first = static_cast<size_t>(table->column);
                    const size_t end = first + static_cast<size_t>(columns);
                    if (table->rows == 1 && end <= table->widths.size()) {
                        double width = 0.0;
                        for (size_t column = first; column < end; ++column) {
                            width += table->widths[column];
                        }
                        if (width > 0.0) {
                            writer.writeAttribute(
                                QStringLiteral("width"),
                                QString::number(std::round(width * 100.0) / 100.0, 'g', 6) +
                                    QLatin1Char('%'));
                        }
                    }
                    const TableCellProperties cellProperties = cellPropertiesOfKml(attrs);
                    writer.writeAttribute(QStringLiteral("valign"),
                                          cellProperties.alignment == CellAlignment::Middle
                                              ? QStringLiteral("middle")
                                          : cellProperties.alignment == CellAlignment::Bottom
                                              ? QStringLiteral("bottom")
                                              : QStringLiteral("top"));
                    if (cellProperties.background.isValid()) {
                        writer.writeAttribute(QStringLiteral("style"),
                                              QStringLiteral("background-color:") +
                                                  cellProperties.background.name());
                    }
                    table->column += columns;
                    element.written = true;
                    element.cell = true;
                    open.push_back(element);
                    break;
                }
                const int level = headingLevelOfTag(tag);
                if (tag == QStringLiteral("ol") || tag == QStringLiteral("ul")) {
                    // A list: of the text's level, or of a lower level in an item
                    const int listLevel = static_cast<int>(std::count_if(
                        open.begin(), open.end(), [](const OpenElement& e) { return e.list; }));
                    const bool numbered = tag == QStringLiteral("ol");
                    const ListLevel format = listLevelFromKml(
                        numbered, attrs, std::min(listLevel, LIST_LEVELS - 1));
                    if (open.size() == 1) {
                        startElement(format.isBullet() ? QStringLiteral("ul") : QStringLiteral("ol"),
                                     false, QString());
                    } else {
                        writer.writeStartElement(format.isBullet() ? QStringLiteral("ul")
                                                                   : QStringLiteral("ol"));
                    }
                    element = {true, false, true, !format.isBullet(), -1};
                    if (format.isBullet()) {
                        const QChar bullet = format.bullet.isEmpty() ? QChar() : format.bullet.at(0);
                        if (bullet == QChar(BULLET_CIRCLE)) {
                            writer.writeAttribute(QStringLiteral("type"), QStringLiteral("circle"));
                        } else if (bullet == QChar(BULLET_SQUARE)) {
                            writer.writeAttribute(QStringLiteral("type"), QStringLiteral("square"));
                        } else if (bullet != QChar(BULLET_DISC)) {
                            writer.writeAttribute(QStringLiteral("style"),
                                                  QStringLiteral("list-style-type:'%1 '")
                                                      .arg(format.bullet));
                        }
                    } else {
                        static const QHash<ListNumberFormat, QString> types = {
                            {ListNumberFormat::LowerAlpha, QStringLiteral("a")},
                            {ListNumberFormat::UpperAlpha, QStringLiteral("A")},
                            {ListNumberFormat::LowerRoman, QStringLiteral("i")},
                            {ListNumberFormat::UpperRoman, QStringLiteral("I")}};
                        if (types.contains(format.format)) {
                            writer.writeAttribute(QStringLiteral("type"), types.value(format.format));
                        }
                        // The number of its first item, as it is shown
                        const int first = itemIndex < items.numbers.size()
                                              ? items.numbers[itemIndex]
                                              : format.start;
                        element.nextNumber = first >= 0 ? first : format.start;
                        if (element.nextNumber != 1) {
                            writer.writeAttribute(QStringLiteral("start"),
                                                  QString::number(element.nextNumber));
                        }
                    }
                    open.push_back(element);
                    break;
                }
                if (tag == QStringLiteral("li")) {
                    // An item: its number when it does not go on from the one before it
                    writer.writeStartElement(QStringLiteral("li"));
                    const QString mark =
                        itemIndex < items.marks.size() ? items.marks[itemIndex] : QString();
                    const int number =
                        itemIndex < items.numbers.size() ? items.numbers[itemIndex] : -1;
                    ++itemIndex;
                    QStringList css;
                    if (mark.isEmpty() && itemIndex <= items.marks.size()) {
                        css << QStringLiteral("list-style-type:none");
                    }
                    const QString align = attrs.value(QStringLiteral("align")).toString().toLower();
                    if (align == QStringLiteral("center") || align == QStringLiteral("right") ||
                        align == QStringLiteral("justify")) {
                        css << QStringLiteral("text-align:") + align;
                    }
                    const auto list = std::find_if(open.rbegin(), open.rend(),
                                                   [](const OpenElement& e) { return e.list; });
                    if (list != open.rend() && list->numbered && number >= 0) {
                        if (number != list->nextNumber) {
                            writer.writeAttribute(QStringLiteral("value"), QString::number(number));
                        }
                        list->nextNumber = number + 1;
                    }
                    if (!css.isEmpty()) {
                        writer.writeAttribute(QStringLiteral("style"), css.join(QLatin1Char(';')));
                    }
                    element = {true, true};
                    emptyParagraph = true;
                    endsWithBreak = false;
                    open.push_back(element);
                    break;
                }
                if (tag == QStringLiteral("p") || tag == QStringLiteral("paragraph") ||
                    level > 0) {
                    startElement(level > 0 ? tag : QStringLiteral("p"),
                                 level == 0 &&
                                     isQuoteStyle(attrs.value(QStringLiteral("style")).toString()),
                                 attrs.value(QStringLiteral("align")).toString().toLower());
                    element = {true, true};
                    emptyParagraph = true;
                    endsWithBreak = false;
                } else if (tag == QStringLiteral("a")) {
                    // A link the other program may open: to a page or an e-mail address
                    const QString address = attrs.value(QStringLiteral("href")).toString().trimmed();
                    if (isOpenableLinkAddress(address)) {
                        writer.writeStartElement(QStringLiteral("a"));
                        writer.writeAttribute(QStringLiteral("href"), address);
                        element.written = true;
                        element.link = true;
                    }
                } else if (KmlFormatRegistry::isFormattingTag(tag)) {
                    const QString name = KmlFormatRegistry::canonicalFormattingTag(tag);
                    const QString style = inlineStyleCss(attrs);
                    if (!name.isEmpty() || !style.isEmpty()) {
                        writer.writeStartElement(name.isEmpty() ? QStringLiteral("span") : name);
                        if (!style.isEmpty()) {
                            writer.writeAttribute(QStringLiteral("style"), style);
                        }
                        element.written = true;
                    }
                }
                open.push_back(element);
                break;
            }

            case QXmlStreamReader::EndElement:
                if (!open.empty()) {
                    const OpenElement element = open.back();
                    open.pop_back();
                    if (element.paragraph && (emptyParagraph || endsWithBreak)) {
                        // Most programs drop an empty paragraph, and the empty line after a
                        // line break at a paragraph's end - a no-break space keeps the line
                        writer.writeCharacters(QString(QChar(QChar::Nbsp)));
                    }
                    if (element.cell && inQuote) {
                        writer.writeEndElement();  // the blockquote of the cell's last paragraph
                        inQuote = false;
                    }
                    if (element.table && table && table->head) {
                        writer.writeEndElement();  // thead: a table of header rows only
                    }
                    if (element.written) {
                        writer.writeEndElement();
                    }
                    if (element.table) {
                        table.reset();
                    }
                    if (open.empty()) {
                        // The end of the text
                        writePendingPageBreak();
                        if (inQuote) {
                            writer.writeEndElement();  // blockquote
                            inQuote = false;
                        }
                    }
                }
                break;

            case QXmlStreamReader::Characters: {
                // Whitespace outside paragraphs is only the indentation between them
                const bool inParagraph = std::any_of(open.begin(), open.end(),
                                                     [](const OpenElement& e) { return e.paragraph; });
                if (!reader.text().isEmpty() && (inParagraph || !reader.isWhitespace())) {
                    writer.writeCharacters(reader.text().toString());
                    emptyParagraph = false;
                    endsWithBreak = false;
                }
                break;
            }

            default:
                break;
        }
    }

    // The texts of the notes after the text, the footnotes first: each in a div of its name,
    // after a link back to its number
    for (const std::vector<WrittenNote>* notes : {&footnotes, &endnotes}) {
        for (const WrittenNote& note : *notes) {
            QString body = kmlToHtml(noteParagraphsKml(note.content), breakStyle);
            const QString kind = note.name.left(note.name.indexOf(QLatin1String("note")) + 4);
            const QString back =
                QStringLiteral("<a class=\"%1sym\" name=\"%2sym\" href=\"#%2anc\">%3</a>")
                    .arg(kind, note.name, note.number.toHtmlEscaped());
            const qsizetype paragraph = body.indexOf(QLatin1String("<p"));
            const qsizetype start = paragraph >= 0 ? body.indexOf(QLatin1Char('>'), paragraph) : -1;
            if (start >= 0) {
                body.insert(start + 1, back);
            } else {
                body.prepend(QStringLiteral("<p>") + back + QStringLiteral("</p>"));
            }
            html += QStringLiteral("<div id=\"") + note.name + QStringLiteral("\">") + body +
                    QStringLiteral("</div>");
        }
    }
    return html;
}

}  // namespace kalahari::editor
