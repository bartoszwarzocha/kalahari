// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_pasted_kml.cpp
/// @brief The KML of HTML that Qt has read: its paragraphs, lines, page breaks and tables, as
///        a paste mode keeps them

#include "kalahari/editor/detail/clipboard_internal.h"
#include "kalahari/editor/detail/kml_list_elements.h"
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/text_lists.h>

#include <QLatin1Char>
#include <QList>
#include <QString>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextFormat>
#include <QTextFrame>
#include <QTextLength>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace kalahari::editor::clipboard {

namespace {

/// @brief The significant digits of the width of a table's column in percent
constexpr int WIDTH_DIGITS = 6;

}  // namespace

PastedKml::PastedKml(PasteMode mode, bool inCell)
    : m_mode(mode)
    , m_inCell(inCell)
    , m_cursor(&m_paragraphs)
{
}

void PastedKml::addFrame(const QTextFrame& frame)
{
    addContent(frame.begin(), &PastedKml::addTable);
}

void PastedKml::addCell(const QTextTableCell& cell, bool header)
{
    m_headerCell = header;
    addContent(cell.begin(), &PastedKml::addTableRows);
}

QString PastedKml::kml() const
{
    const QString elements = body();
    return elements.isEmpty() ? QString()
                              : QStringLiteral("<kml>") + elements + QStringLiteral("</kml>");
}

QString PastedKml::body() const
{
    if (m_items.empty()) {
        return {};
    }
    const KmlSerializer serializer;
    QString kml;
    QTextBlock block = m_paragraphs.begin();
    KmlListElements lists;
    for (const Item& item : m_items) {
        if (!item.list) {
            lists.closeAll(kml);
        }
        if (!item.paragraph) {
            kml += item.content.isEmpty() ? QLatin1Char('<') + item.element + QStringLiteral("/>")
                                          : item.content;
            continue;
        }
        if (item.list) {
            lists.closeUntil(*item.list, kml);
            lists.startItem(*item.list, item.attributes, item.list->value, kml);
            kml += serializer.blockToKml(block);
        } else {
            kml += QLatin1Char('<') + item.element + item.attributes + QLatin1Char('>') +
                   serializer.blockToKml(block) + QStringLiteral("</") + item.element +
                   QLatin1Char('>');
        }
        block = block.next();
    }
    lists.closeAll(kml);
    return kml;
}

bool PastedKml::keepsStructure() const
{
    return m_mode != PasteMode::Text;
}

/// @brief Add the paragraphs and tables from an iterator of a frame or a cell, with those of
///        the frames in it
/// @param addTableOf How a table is added: whole, or as its rows of text
void PastedKml::addContent(QTextFrame::iterator it, TableAdder addTableOf)
{
    // Where the content of each frame around the frame read goes on
    std::vector<QTextFrame::iterator> around;
    while (!it.atEnd() || !around.empty()) {
        if (it.atEnd()) {
            it = around.back();
            around.pop_back();
            continue;
        }
        const QTextFrame* child = it.currentFrame();
        const QTextBlock block = it.currentBlock();
        ++it;
        if (const auto* table = qobject_cast<const QTextTable*>(child)) {
            (this->*addTableOf)(*table);
        } else if (child != nullptr) {
            around.push_back(it);
            it = child->begin();
        } else if (block.isValid()) {
            addBlock(block);
        }
    }
}

void PastedKml::addBlock(const QTextBlock& block)
{
    const QTextBlockFormat format = block.blockFormat();
    if (format.pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysBefore)) {
        addPageBreak();
    }
    if (!format.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
        addParagraphs(block, format);
    } else if (keepsStructure() && !m_inCell) {
        m_items.push_back({.element = QStringLiteral("hr"),
                           .attributes = QString(),
                           .paragraph = false,
                           .list = std::nullopt,
                           .content = QString()});
    }
    if (format.pageBreakPolicy().testFlag(QTextFormat::PageBreak_AlwaysAfter)) {
        addPageBreak();
    }
}

/// @brief Add the paragraphs of a block of text: a paragraph, a heading or a list item, which
///        Word's page breaks end, and which goes on after them
void PastedKml::addParagraphs(const QTextBlock& block, const QTextBlockFormat& format)
{
    const int level = keepsStructure() ? std::min(format.headingLevel(), 3) : 0;
    QString element = QStringLiteral("p");
    QString attributes;
    if (level > 0) {
        element = QStringLiteral("h") + QString::number(level);
    } else if (keepsStructure() && format.indent() == QUOTE_MARK) {
        attributes = QStringLiteral(" style=\"quote\"");
    }
    attributes += alignmentAttribute(format);

    const PastedText text = textOf(block, level > 0 || m_headerCell);
    const bool preformatted = format.nonBreakableLines();
    std::optional<ListItem> list = keepsStructure() ? listItemOf(block, text) : std::nullopt;
    if (list) {
        element = QStringLiteral("li");
        attributes = alignmentAttribute(format);
    }
    qsizetype from = 0;
    for (const qsizetype pageBreak : text.pageBreaks) {
        addParagraph(element, attributes, text.mid(from, pageBreak), false, list);
        addPageBreak();
        from = pageBreak;
        if (list) {
            // The rest of the item, after the page, without its number
            list->value.reset();
            list->numbered = false;
        }
    }
    addParagraph(element, attributes, text.mid(from, text.text.size()), preformatted, list);
}

/// @brief Add a table: in PasteMode::Merge and PasteMode::Source a table of KML with its
///        columns, their widths, its header row and its merged cells, each cell with its
///        paragraphs as the mode keeps them; in PasteMode::Text its rows of text
///        (addTableRows())
void PastedKml::addTable(const QTextTable& table)
{
    if (!keepsStructure()) {
        addTableRows(table);
        return;
    }
    const int headerRows = firstRowIsHeader(table) ? 1 : 0;
    QString kml = QStringLiteral("<table>");
    for (const double width : columnWidthsOf(table)) {
        kml += QStringLiteral("<col width=\"%1%\"/>")
                   .arg(QString::number(std::round(width * 100.0) / 100.0, 'g', WIDTH_DIGITS));
    }
    for (int row = 0; row < table.rows(); ++row) {
        kml += QStringLiteral("<tr>");
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (cell.row() == row && cell.column() == column) {  // not a part of a merged cell
                kml += cellKml(cell, row < headerRows);
            }
        }
        kml += QStringLiteral("</tr>");
    }
    kml += QStringLiteral("</table>");
    m_items.push_back({.element = QStringLiteral("table"),
                       .attributes = QString(),
                       .paragraph = false,
                       .list = std::nullopt,
                       .content = kml});
}

/// @brief The KML of a cell of a table: its element, its merged rows and columns and its
///        paragraphs (an empty one without them)
QString PastedKml::cellKml(const QTextTableCell& cell, bool header) const
{
    const QString element = header ? QStringLiteral("th") : QStringLiteral("td");
    QString kml = QLatin1Char('<') + element;
    if (cell.columnSpan() > 1) {
        kml += QStringLiteral(" colspan=\"%1\"").arg(cell.columnSpan());
    }
    if (cell.rowSpan() > 1) {
        kml += QStringLiteral(" rowspan=\"%1\"").arg(cell.rowSpan());
    }
    PastedKml content(m_mode, true);
    content.addCell(cell, header);
    const QString paragraphs = content.body();
    return kml + QLatin1Char('>') +
           (paragraphs.isEmpty() ? QStringLiteral("<p></p>") : paragraphs) +
           QStringLiteral("</") + element + QLatin1Char('>');
}

/// @brief Whether the first row of a table is its header: in a thead, or of th cells,
///        whose paragraphs Qt centers both ways (Qt::AlignCenter), as no paragraph of a
///        page is
bool PastedKml::firstRowIsHeader(const QTextTable& table)
{
    if (table.format().headerRowCount() > 0) {
        return true;
    }
    for (int column = 0; column < table.columns(); ++column) {
        const QTextTableCell cell = table.cellAt(0, column);
        const Qt::Alignment alignment =
            cell.firstCursorPosition().block().blockFormat().alignment();
        if ((alignment & Qt::AlignCenter) != Qt::AlignCenter) {
            return false;
        }
    }
    return true;
}

/// @brief The widths of a table's columns in percent, from those of the HTML: all of them
///        in percent or all in pixels; empty (equal columns) when one is not known
std::vector<double> PastedKml::columnWidthsOf(const QTextTable& table)
{
    const QList<QTextLength> lengths = table.format().columnWidthConstraints();
    if (lengths.isEmpty() || lengths.size() != table.columns()) {
        return {};
    }
    const QTextLength::Type type = lengths.front().type();
    double sum = 0.0;
    for (const QTextLength& length : lengths) {
        if (length.type() != type || type == QTextLength::VariableLength ||
            length.rawValue() <= 0.0) {
            return {};
        }
        sum += length.rawValue();
    }
    std::vector<double> widths;
    for (const QTextLength& length : lengths) {
        widths.push_back(length.rawValue() * 100.0 / sum);
    }
    return widths;
}

/// @brief Add the rows of a table as text: each row a paragraph, its cells separated by
///        tabs, the paragraphs of a cell by line breaks
void PastedKml::addTableRows(const QTextTable& table)
{
    for (int row = 0; row < table.rows(); ++row) {
        PastedText text;
        for (int column = 0; column < table.columns(); ++column) {
            const QTextTableCell cell = table.cellAt(row, column);
            if (cell.row() != row || cell.column() != column) {
                continue;  // a part of a merged cell
            }
            if (column > 0) {
                text.append(QLatin1Char('\t'), QTextCharFormat());
            }
            text.append(cellText(cell));
        }
        addParagraph(QStringLiteral("p"), QString(), text, false);
    }
}

/// @brief The text of a cell of a table: its paragraphs, separated by line breaks
PastedText PastedKml::cellText(const QTextTableCell& cell) const
{
    PastedText text;
    const QTextBlock first = cell.firstCursorPosition().block();
    const QTextBlock last = cell.lastCursorPosition().block();
    for (QTextBlock block = first; block.isValid(); block = block.next()) {
        PastedText line = textOf(block, false);
        line.trim();
        if (block != first) {
            text.append(QChar(QChar::LineSeparator), QTextCharFormat());
        }
        text.append(line);
        if (block == last) {
            break;
        }
    }
    return text;
}

void PastedKml::addPageBreak()
{
    // Two in a row (a paragraph's break after it, the next one's before it) are one
    if (keepsStructure() && !m_inCell &&
        (m_items.empty() || m_items.back().paragraph ||
         m_items.back().element != QStringLiteral("page-break"))) {
        m_items.push_back({.element = QStringLiteral("page-break"),
                           .attributes = QString(),
                           .paragraph = false,
                           .list = std::nullopt,
                           .content = QString()});
    }
}

/// @brief Add a paragraph of the text that a browser shows
/// @param preformatted The text keeps its white space, and a line shows even when empty
/// @param list The paragraph is a list item
void PastedKml::addParagraph(const QString& element, const QString& attributes, PastedText text,
                             bool preformatted, const std::optional<ListItem>& list)
{
    if (!preformatted) {
        if (!text.shows()) {
            return;  // an empty element, or white space between elements
        }
        text.trim();
    }
    if (m_paragraphCount > 0) {
        m_cursor.insertBlock();
    }
    qsizetype runStart = 0;
    for (qsizetype i = 1; i <= text.text.size(); ++i) {
        if (i == text.text.size() || text.formats[i] != text.formats[runStart]) {
            m_cursor.insertText(text.text.mid(runStart, i - runStart), text.formats[runStart]);
            runStart = i;
        }
    }
    ++m_paragraphCount;
    m_items.push_back({.element = element,
                       .attributes = attributes,
                       .paragraph = true,
                       .list = list,
                       .content = QString()});
}

/// @brief The align attribute the mode keeps: Merge only center and right, as the book's
///        paragraphs are justified (left in the last line), but not the centering of a th
///        cell of the header row (Qt::AlignCenter), which is its look, as its bold
QString PastedKml::alignmentAttribute(const QTextBlockFormat& format) const
{
    const Qt::Alignment own = ownAlignment(format);
    if (!keepsStructure()) {
        return {};
    }
    if (m_headerCell && m_mode == PasteMode::Merge &&
        (format.alignment() & Qt::AlignCenter) == Qt::AlignCenter) {
        return {};
    }
    if (own.testFlag(Qt::AlignHCenter)) {
        return QStringLiteral(" align=\"center\"");
    }
    if (own.testFlag(Qt::AlignRight)) {
        return QStringLiteral(" align=\"right\"");
    }
    if (m_mode == PasteMode::Source) {
        if (own.testFlag(Qt::AlignJustify)) {
            return QStringLiteral(" align=\"justify\"");
        }
        if (own.testFlag(Qt::AlignLeft)) {
            return QStringLiteral(" align=\"left\"");
        }
    }
    return {};
}

}  // namespace kalahari::editor::clipboard
