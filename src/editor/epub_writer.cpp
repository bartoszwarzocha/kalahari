// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file epub_writer.cpp
/// @brief Export of a book to an EPUB 3 e-book
///
/// Each item of the export is a document of XHTML (a part, a text, the title page...), the
/// table of contents the navigation document, in the reading order where the book has it. The
/// reader divides the texts into its pages, so there are no page sizes, margins or numbers.
/// The look comes from the book's styles as CSS in units relative to the reader's letters, or
/// a simple one (the reader chooses the font and its size; the indents and spacing stay). The
/// footnotes are notes the reader shows over the text (EPUB 3), listed after their text; the
/// endnotes after their text or at the end of the book. An NCX table of contents serves the
/// readers of EPUB 2. The annotations stay in the book.

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/epub_writer_internal.h"
#include <kalahari/core/ascii_characters.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QFileInfo>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QTextTable>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace exporting::epub {

/// A number of CSS: at most three decimals, without trailing zeros
QString cssNumber(double value) {
    QString text = QString::number(value, 'f', 3);
    while (text.contains(QLatin1Char('.')) &&
           (text.endsWith(QLatin1Char('0')) || text.endsWith(QLatin1Char('.')))) {
        text.chop(1);
    }
    return text == QLatin1String("-0") ? QStringLiteral("0") : text;
}

/// A length of CSS in em: @p points of a text of @p size points
QString emOf(double points, double size) {
    return cssNumber(points / std::max(1.0, size)) + QStringLiteral("em");
}

/// A name of a font as a string of CSS
QString cssString(const QString& text) {
    QString escaped = text;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
        .replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

/// A name of XML (an id, a class) from a text: its letters and digits of ASCII, hyphens and
/// underscores, the other characters underscores
QString xmlName(const QString& prefix, const QString& text) {
    QString name = prefix;
    for (const QChar ch : text) {
        const bool kept = core::isAsciiLetterOrNumber(ch) || ch == u'-' || ch == u'_';
        name += kept ? ch : QChar(u'_');
    }
    return name;
}

namespace {

/// The width of a table's line in pixels of CSS for a width in points
constexpr double CSS_PIXELS_PER_POINT = 96.0 / 72.0;

/// The deepest heading of HTML (h6)
constexpr int HTML_HEADING_LEVELS = 6;

/// The type of an ordered list (the attribute of <ol>) of a list's numbers
QString listType(ListNumberFormat format) {
    switch (format) {
        case ListNumberFormat::LowerAlpha: return QStringLiteral("a");
        case ListNumberFormat::UpperAlpha: return QStringLiteral("A");
        case ListNumberFormat::LowerRoman: return QStringLiteral("i");
        case ListNumberFormat::UpperRoman: return QStringLiteral("I");
        case ListNumberFormat::Decimal:
        case ListNumberFormat::Bullet: break;
    }
    return QString();
}

/// Whether the items of a level need their marks written out: HTML lists have no text around
/// their numbers, no numbers of the levels above and no bullets but •, ◦ and ▪
bool writesOwnMarks(const ListLevel& level) {
    if (level.isBullet()) {
        return level.bullet != QString(QChar(BULLET_DISC)) &&
               level.bullet != QString(QChar(BULLET_CIRCLE)) &&
               level.bullet != QString(QChar(BULLET_SQUARE));
    }
    return level.suffix != QLatin1String(".") || !level.prefix.isEmpty() || level.shownLevels > 0;
}

/// The CSS of a border line of a table
QString borderCss(const TableBorders& borders) {
    QString style = QStringLiteral("solid");
    switch (borders.style) {
        case BorderStyle::Dashed: style = QStringLiteral("dashed"); break;
        case BorderStyle::Dotted: style = QStringLiteral("dotted"); break;
        case BorderStyle::Double: style = QStringLiteral("double"); break;
        case BorderStyle::Solid: break;
    }
    const double least = borders.style == BorderStyle::Double ? 3.0 : 1.0;
    const double width = std::max(least, std::round(borders.width * CSS_PIXELS_PER_POINT));
    return cssNumber(width) + QStringLiteral("px ") + style + QLatin1Char(' ') +
           (borders.color.isValid() ? borders.color.name(QColor::HexRgb)
                                    : QStringLiteral("currentColor"));
}

/// The end of an item and of its list
QString listEnd(bool numbered) {
    return numbered ? QStringLiteral("</li>\n</ol>\n") : QStringLiteral("</li>\n</ul>\n");
}

/// The start of a list of an item: with the marks written out (writesOwnMarks()), numbered of
/// the type of its numbers, or of bullets
QString listStart(const ListItem& item, bool numbered, bool ownMarks) {
    if (ownMarks) {
        return (numbered ? QStringLiteral("<ol") : QStringLiteral("<ul")) +
               attribute("class", QStringLiteral("marks")) + QStringLiteral(">\n");
    }
    if (!numbered) {
        return QStringLiteral("<ul>\n");
    }
    const QString type = listType(item.levelFormat().format);
    return QStringLiteral("<ol") + (type.isEmpty() ? QString() : attribute("type", type)) +
           QStringLiteral(">\n");
}

/// The CSS of a table @p width wide: its share of the text's width, where it is
QString tableCss(const TableProperties& properties, double width, double textWidth,
                 double normalSize) {
    QStringList css{QStringLiteral("width: ") +
                    cssNumber(std::min(100.0, width / textWidth * 100.0)) + QLatin1Char('%')};
    switch (properties.alignment) {
        case TableAlignment::Center:
            css << QStringLiteral("margin-left: auto") << QStringLiteral("margin-right: auto");
            break;
        case TableAlignment::Right:
            css << QStringLiteral("margin-left: auto");
            break;
        case TableAlignment::Left:
            if (properties.indent != 0.0) {
                css << QStringLiteral("margin-left: ") + emOf(properties.indent, normalSize);
            }
            break;
    }
    return css.join(QStringLiteral("; "));
}

/// The CSS of a cell of a table at @p row and @p column: its borders, its background and its
/// vertical alignment
QString cellCss(const TableShape& shape, const QTextTableCell& cell, int row, int column) {
    const TableBorders& borders = shape.properties.borders;
    const QString line = borderCss(borders);
    const int rowSpan = std::max(1, cell.rowSpan());
    const int columnSpan = std::max(1, cell.columnSpan());
    QStringList css;
    const auto edge = [&](const char* side, bool outer, TableBorderLine outerLine,
                          TableBorderLine innerLine) {
        const bool drawn = borders.has(outer ? outerLine : innerLine);
        css << QStringLiteral("border-") + QLatin1String(side) + QStringLiteral(": ") +
                   (drawn ? line : QStringLiteral("none"));
    };
    edge("top", row == 0, BORDER_TOP, BORDER_ROWS);
    edge("bottom", row + rowSpan >= shape.rows, BORDER_BOTTOM, BORDER_ROWS);
    edge("left", column == 0, BORDER_LEFT, BORDER_COLUMNS);
    edge("right", column + columnSpan >= shape.columns, BORDER_RIGHT, BORDER_COLUMNS);
    const TableCellProperties properties = cellPropertiesOf(cell);
    if (properties.background.isValid() && properties.background.alpha() > 0) {
        css << QStringLiteral("background-color: ") + properties.background.name(QColor::HexRgb);
    }
    if (properties.alignment == CellAlignment::Middle) {
        css << QStringLiteral("vertical-align: middle");
    } else if (properties.alignment == CellAlignment::Bottom) {
        css << QStringLiteral("vertical-align: bottom");
    }
    return css.join(QStringLiteral("; "));
}

/// What starts before a row of a table: its header rows, or the rows after them
QString rowGroupStart(const TableShape& shape, int row) {
    if (row == 0 && shape.headerRows > 0) {
        return QStringLiteral("<thead>\n");
    }
    if (row != shape.headerRows) {
        return {};
    }
    return (row > 0 ? QStringLiteral("</thead>\n") : QString()) + QStringLiteral("<tbody>\n");
}

}  // namespace

/// The language of the book as a tag of XML; "und" (undetermined) for none
QString languageTag(const QString& code) {
    static const QRegularExpression tag(QStringLiteral("^[A-Za-z]{2,8}(-[A-Za-z0-9]{1,8})*$"));
    return tag.match(code).hasMatch() ? code : QStringLiteral("und");
}

QString fileNumber(size_t number) {
    return QString::number(number).rightJustified(3, QLatin1Char('0'));
}

EpubWriter::EpubWriter(const BookExport& book, const QString& fallbackTitle,
                       ExportProgress progress)
    : m_book(book),
      m_title(book.title.simplified().isEmpty() ? fallbackTitle : book.title.simplified()),
      m_progress(std::move(progress)) {
    m_images.setFolder(book.imagesFolder);
    m_images.setOutsideFiles(book.pictures);
    m_textWidth = std::max(1.0, book.page.textWidthPoints());
    const double normal =
        book.styles.normal().properties.value(QStringLiteral("fontSize")).toDouble();
    m_normalSize = normal > 0.0 ? normal : DEFAULT_NORMAL_POINT_SIZE;
}

QString EpubWriter::fileOf(size_t index) const {
    if (static_cast<int>(index) == m_contentsItem) {
        return QStringLiteral("nav.xhtml");
    }
    return QStringLiteral("text/item-") + fileNumber(index + 1) + QStringLiteral(".xhtml");
}

QString EpubWriter::href(const QString& target) const {
    // From the document written now: the documents of the texts are in text/, the others
    // (the navigation document, the images, the styles) in the folder of the publication
    const QString path = target.section(QLatin1Char('#'), 0, 0);
    QString anchor = target.contains(QLatin1Char('#'))
                         ? QLatin1Char('#') + target.section(QLatin1Char('#'), 1)
                         : QString();
    if (path == m_file && !anchor.isEmpty()) {
        return anchor;
    }
    if (!m_file.startsWith(TEXTS_FOLDER)) {
        return path + anchor;
    }
    return (path.startsWith(TEXTS_FOLDER) ? path.mid(TEXTS_FOLDER.size())
                                          : QStringLiteral("../") + path) +
           anchor;
}

double EpubWriter::styleSize(const QString& style) const {
    const double size = m_book.styles.property(style, QStringLiteral("fontSize")).toDouble();
    return size > 0.0 ? size : m_normalSize;
}

void EpubWriter::prepare() {
    for (size_t index = 0; index < m_book.items.size(); ++index) {
        const ExportItem& item = m_book.items[index];
        m_texts.push_back(std::make_unique<ExportText>(item, exportFieldContext(m_book, item)));
        if (item.kind == ExportItemKind::Contents && m_contentsItem < 0) {
            m_contentsItem = static_cast<int>(index);
        }
        // The title of a text that starts with a heading of its own stays out, as in DOCX
        const bool titled = m_book.titleHeadings && !item.title.trimmed().isEmpty() &&
                            (item.kind != ExportItemKind::Text ||
                             !startsWithHeading(m_texts.back()->document(), m_book.styles));
        m_withTitle.push_back(titled);
        if (titled && item.kind != ExportItemKind::Contents) {
            addHeading(
                index, -1,
                std::max(1, headingLevelOfStyle(m_book.styles, titleStyleOf(item, m_book.styles))),
                item.title.simplified());
        }
        if (item.kind == ExportItemKind::Text) {
            addTextHeadings(index);
        }
    }
}

void EpubWriter::addHeading(size_t index, int block, int level, const QString& heading) {
    const int number = static_cast<int>(m_headings.size()) + 1;
    m_headingAt.insert(qMakePair(static_cast<int>(index), block), number - 1);
    m_headings.push_back({.level = level,
                          .text = heading,
                          .target = fileOf(index) + QStringLiteral("#h%1").arg(number)});
}

void EpubWriter::addTextHeadings(size_t index) {
    const ExportText& text = *m_texts[index];
    const QString file = fileOf(index);
    for (QTextBlock block = text.document().begin(); block.isValid(); block = block.next()) {
        if (tableOf(block) == nullptr && blockObject(block) == TextObject::None &&
            !listItemOf(block.blockFormat())) {
            const int level =
                headingLevelOfStyle(m_book.styles, shownStyleOf(m_book.styles, block));
            if (const QString heading = level > 0 ? plainTextOf(block, text) : QString();
                !heading.isEmpty()) {
                addHeading(index, block.blockNumber(), level, heading);
            }
        }
        if (block.text().contains(QChar::ObjectReplacementCharacter)) {
            addCaptionFiles(text, block, file);
        }
    }
}

void EpubWriter::addCaptionFiles(const ExportText& text, const QTextBlock& block,
                                 const QString& file) {
    for (const Piece& piece : piecesOf(block, text)) {
        if (piece.captionNumber && !piece.captionNumber->id.isEmpty() &&
            !m_captionFiles.contains(piece.captionNumber->id)) {
            m_captionFiles.insert(piece.captionNumber->id, file);
        }
    }
}

// =============================================================================
// The documents of the texts
// =============================================================================

void EpubWriter::closeLists(QString& out) {
    while (!m_lists.empty()) {
        out += listEnd(m_lists.back().numbered);
        m_lists.pop_back();
    }
}

void EpubWriter::writeListItem(const ExportText& text, const QTextBlock& block,
                               const ListItem& item, QString& out) {
    if (!item.numbered) {
        // Without a number: a paragraph of the item before, at its text
        out += paragraphOf(text, block, QStringLiteral("p"), QString(), !m_lists.empty()) +
               QLatin1Char('\n');
        return;
    }
    // The lists deeper than its level end, and one of its level of another list or kind
    const bool numbered = !item.levelFormat().isBullet();
    const bool ownMarks = writesOwnMarks(item.levelFormat());
    while (!m_lists.empty() && !m_lists.back().holds(item, numbered)) {
        out += listEnd(m_lists.back().numbered);
        m_lists.pop_back();
    }
    if (!m_lists.empty() && m_lists.back().level == item.level) {
        out += QStringLiteral("</li>\n");
    } else {
        // A list of its own, in the item of the level above when one is open
        out += listStart(item, numbered, ownMarks);
        m_lists.push_back({.id = item.id, .level = item.level, .numbered = numbered});
    }
    // The mark written out, in the place of the list's own
    if (ownMarks) {
        out += QStringLiteral("<li>") +
               paragraphOf(text, block, QStringLiteral("p"), QString(), true,
                           QStringLiteral("<span class=\"list-mark\">") +
                               xmlEscaped(text.listMarker(block)) + QStringLiteral("</span> "));
        return;
    }
    out += numbered ? QStringLiteral("<li") +
                          attribute("value", QString::number(std::max(0, text.listNumber(block)))) +
                          QLatin1Char('>')
                    : QStringLiteral("<li>");
    out += paragraphOf(text, block, QStringLiteral("p"), QString(), true);
}

void EpubWriter::writeObject(const ExportText& text, TextObject object, QString& out) {
    closeLists(out);
    switch (object) {
        case TextObject::PageBreak:
            out += QStringLiteral("<div class=\"page-break\"></div>\n");
            return;
        case TextObject::HorizontalRule:
            out += QStringLiteral("<hr/>\n");
            return;
        case TextObject::SceneBreak: {
            if (m_book.sceneBreak == SceneBreakLook::Line) {
                out += QStringLiteral("<hr class=\"scene-break\"/>\n");
                return;
            }
            const QString symbol = sceneBreakText(m_book.sceneBreak);
            out += QStringLiteral("<p class=\"scene-break\">") +
                   (symbol.isEmpty() ? QStringLiteral("<br/>") : xmlEscaped(symbol)) +
                   QStringLiteral("</p>\n");
            return;
        }
        case TextObject::FigureList: {
            QString rows;
            for (const FigureListRow& row : text.captions().figureList()) {
                const QString file = m_captionFiles.value(row.id);
                rows +=
                    QStringLiteral("<li>") +
                    (file.isEmpty()
                         ? xmlEscaped(row.text)
                         : QStringLiteral("<a") +
                               attribute("href", href(file + QLatin1Char('#') +
                                                      xmlName(QStringLiteral("cap-"), row.id))) +
                               QLatin1Char('>') + xmlEscaped(row.text) + QStringLiteral("</a>")) +
                    QStringLiteral("</li>\n");
            }
            if (!rows.isEmpty()) {
                out += QStringLiteral("<ul class=\"figure-list\">\n") + rows +
                       QStringLiteral("</ul>\n");
            }
            return;
        }
        case TextObject::None:
            return;
    }
}

void EpubWriter::writeTable(const ExportText& text, size_t index, const QTextTable& table,
                            QString& out) {
    const TableShape shape = tableShapeOf(table);
    const double width = tableWidthPoints(shape, m_textWidth);
    out += QStringLiteral("<table") +
           attribute("style", tableCss(shape.properties, width, m_textWidth, m_normalSize)) +
           QStringLiteral(">\n<colgroup>");
    for (const double column : columnWidthsPoints(shape, width)) {
        out += QStringLiteral("<col") +
               attribute("style", QStringLiteral("width: ") + cssNumber(column / width * 100.0) +
                                      QLatin1Char('%')) +
               QStringLiteral("/>");
    }
    out += QStringLiteral("</colgroup>\n");
    const std::vector<OpenList> lists = m_lists;  // the lists of the cells are their own
    m_lists.clear();
    for (int row = 0; row < shape.rows; ++row) {
        out += rowGroupStart(shape, row) + QStringLiteral("<tr>");
        for (int column = 0; column < shape.columns;) {
            column = writeCell(text, index, table, shape, row, column, out);
        }
        out += QStringLiteral("</tr>\n");
    }
    if (shape.rows > 0) {
        out += shape.headerRows >= shape.rows ? QStringLiteral("</thead>\n")
                                              : QStringLiteral("</tbody>\n");
    }
    out += QStringLiteral("</table>\n");
    m_lists = lists;
}

int EpubWriter::writeCell(const ExportText& text, size_t index, const QTextTable& table,
                          const TableShape& shape, int row, int column, QString& out) {
    const QTextTableCell cell = table.cellAt(row, column);
    if (!cell.isValid()) {
        return column + 1;
    }
    const int columnSpan = std::max(1, cell.columnSpan());
    if (cell.row() != row || cell.column() != column) {
        return cell.column() + columnSpan;  // covered by a cell above it
    }
    const int rowSpan = std::max(1, cell.rowSpan());
    const QString tag = row < shape.headerRows ? QStringLiteral("th") : QStringLiteral("td");
    out += QLatin1Char('<') + tag +
           (columnSpan > 1 ? attribute("colspan", QString::number(columnSpan)) : QString()) +
           (rowSpan > 1 ? attribute("rowspan", QString::number(rowSpan)) : QString()) +
           attribute("style", cellCss(shape, cell, row, column)) + QLatin1Char('>');
    writeCellBlocks(text, index, cell, out);
    closeLists(out);
    out += QStringLiteral("</") + tag + QLatin1Char('>');
    return column + columnSpan;
}

void EpubWriter::writeText(const ExportText& text, size_t index, QString& out) {
    const QTextDocument& document = text.document();
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (const QTextTable* table = tableOf(block)) {
            closeLists(out);
            writeTable(text, index, *table, out);
            block = document.findBlock(table->lastPosition());  // its last paragraph
            continue;
        }
        writeBlock(text, index, block, true, out);
    }
}

void EpubWriter::writeCellBlocks(const ExportText& text, size_t index, const QTextTableCell& cell,
                                 QString& out) {
    const QTextDocument& document = text.document();
    const int last = document.findBlock(cell.lastPosition()).blockNumber();
    for (QTextBlock block = document.findBlock(cell.firstPosition());
         block.isValid() && block.blockNumber() <= last; block = block.next()) {
        writeBlock(text, index, block, false, out);
    }
}

void EpubWriter::writeBlock(const ExportText& text, size_t index, const QTextBlock& block,
                            bool topLevel, QString& out) {
    if (const TextObject object = blockObject(block); object != TextObject::None) {
        writeObject(text, object, out);
        return;
    }
    if (const std::optional<ListItem> item = listItemOf(block.blockFormat())) {
        writeListItem(text, block, *item, out);
        return;
    }
    closeLists(out);
    const int level = headingLevelOfStyle(m_book.styles, shownStyleOf(m_book.styles, block));
    const int heading =
        m_headingAt.value(qMakePair(static_cast<int>(index), block.blockNumber()), -1);
    if (topLevel && level > 0 && heading >= 0) {
        out += paragraphOf(text, block, QStringLiteral("h%1").arg(std::clamp(level, 1, HTML_HEADING_LEVELS)),
                           attribute("id", QStringLiteral("h%1").arg(heading + 1)), false) +
               QLatin1Char('\n');
    } else {
        out +=
            paragraphOf(text, block, QStringLiteral("p"), QString(), false) + QLatin1Char('\n');
    }
}

QString EpubWriter::itemDocument(size_t index) {
    const ExportItem& item = m_book.items[index];
    m_file = fileOf(index);
    m_ids.clear();
    m_notes.clear();
    m_lists.clear();

    QString type;
    switch (item.kind) {
        case ExportItemKind::Group:
            type = QStringLiteral(" epub:type=\"part\" role=\"doc-part\"");
            break;
        case ExportItemKind::Contents:
            type = QStringLiteral(" epub:type=\"toc\" role=\"doc-toc\"");
            break;
        case ExportItemKind::Text:
            if (!item.title.trimmed().isEmpty()) {
                type = QStringLiteral(" epub:type=\"chapter\" role=\"doc-chapter\"");
            }
            break;
        case ExportItemKind::Spread:
            break;  // an e-book has it as a text (spreadsAsTexts())
    }
    QString body = QStringLiteral("<section") + type + QStringLiteral(">\n");
    if (m_withTitle[index]) {
        const QString style = titleStyleOf(item, m_book.styles);
        const int heading = m_headingAt.value(qMakePair(static_cast<int>(index), -1), -1);
        const int level =
            std::clamp(heading >= 0 ? m_headings[static_cast<size_t>(heading)].level : 1, 1,
                       HTML_HEADING_LEVELS);
        body +=
            QStringLiteral("<h%1").arg(level) +
            (heading >= 0 ? attribute("id", QStringLiteral("h%1").arg(heading + 1)) : QString()) +
            attribute("class", xmlName(QStringLiteral("s-"), style)) + QLatin1Char('>') +
            xmlEscaped(item.title.simplified()) + QStringLiteral("</h%1>\n").arg(level);
    }
    if (item.kind == ExportItemKind::Text) {
        const ExportText& text = *m_texts[index];
        writeText(text, index, body);
        closeLists(body);
    } else if (item.kind == ExportItemKind::Contents) {
        body += contentsList();
    }
    body += notesOf(m_notes);
    body += QStringLiteral("</section>\n");
    return document(item.title.simplified().isEmpty() ? m_title : item.title.simplified(), body,
                    m_file);
}

}  // namespace exporting::epub

using exporting::writeExportFile;
using exporting::zipped;
using exporting::epub::EpubWriter;

namespace {

/// The value of the check digit X of an ISBN of 10 digits
constexpr int ISBN_X = 10;

/// The digits of an ISBN of 13 digits
constexpr int ISBN13_DIGITS = 13;

/// The digits of an ISBN of 10 digits
constexpr int ISBN10_DIGITS = 10;

/// The sum of the weighted digits of an ISBN of 13 digits is divisible by it
constexpr int ISBN13_MODULUS = 10;

/// The sum of the weighted digits of an ISBN of 10 digits is divisible by it
constexpr int ISBN10_MODULUS = 11;

/// The digits of an ISBN, its hyphens and spaces left out (ISBN_X: the check digit X);
/// std::nullopt: another character
std::optional<QList<int>> isbnDigits(const QString& text) {
    QList<int> digits;
    const QString trimmed = text.trimmed();
    for (qsizetype i = 0; i < trimmed.size(); ++i) {
        const QChar ch = trimmed.at(i);
        if (ch.isDigit() && ch.unicode() < core::ASCII_END) {
            digits << ch.digitValue();
        } else if ((ch == u'X' || ch == u'x') && i + 1 == trimmed.size()) {
            digits << ISBN_X;
        } else if (ch != u'-' && ch != u' ') {
            return std::nullopt;
        }
    }
    return digits;
}

/// An ISBN of 13 digits: 978 or 979, the digits by 1 and 3 in turn, a sum divisible by 10
bool isIsbn13(const QList<int>& digits) {
    int sum = 0;
    for (qsizetype i = 0; i < digits.size(); ++i) {
        if (digits.at(i) == ISBN_X) {
            return false;
        }
        sum += digits.at(i) * (i % 2 == 0 ? 1 : 3);
    }
    return sum % ISBN13_MODULUS == 0;
}

/// An ISBN of 10 digits: the digits by 10, 9... 1, a sum divisible by 11; X only as the last
/// one
bool isIsbn10(const QList<int>& digits) {
    int sum = 0;
    for (qsizetype i = 0; i < digits.size(); ++i) {
        if (digits.at(i) == ISBN_X && i + 1 < digits.size()) {
            return false;
        }
        sum += digits.at(i) * static_cast<int>(ISBN10_DIGITS - i);
    }
    return sum % ISBN10_MODULUS == 0;
}

}  // namespace

bool isIsbn(const QString& text) {
    const std::optional<QList<int>> digits = isbnDigits(text);
    if (!digits) {
        return false;
    }
    if (digits->size() == ISBN13_DIGITS) {
        return isIsbn13(*digits);
    }
    return digits->size() == ISBN10_DIGITS && isIsbn10(*digits);
}

bool exportEpub(const BookExport& book, const QString& path, const ExportProgress& progress,
                ExportResult* result, ExportProblem* problem) {
    ExportProblem ignored;
    ExportProblem* reported = problem != nullptr ? problem : &ignored;
    *reported = ExportProblem();
    ExportResult written;
    EpubWriter writer(book, QFileInfo(path).completeBaseName(), progress);
    const QByteArray data = zipped(writer.build(&written), reported);
    if (data.isEmpty()) {
        return false;
    }
    if (!writeExportFile(path, data, reported)) {
        return false;
    }
    written.file = path;
    if (result != nullptr) {
        *result = written;
    }
    if (progress) {
        progress(PROGRESS_DONE);
    }
    return true;
}

}  // namespace kalahari::editor
