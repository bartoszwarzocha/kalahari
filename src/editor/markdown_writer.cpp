// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file markdown_writer.cpp
/// @brief Export of a book to Markdown (GitHub Flavored Markdown)
///
/// The file reads as plain text too: headings with #, lists with their numbers, tables of
/// pipes, the notes as footnotes at its end. What Markdown has no way to write (the fonts and
/// sizes, the paragraphs' own spacing, the page breaks, the annotations) stays only in the
/// book; underlined, raised and lowered text is HTML (<u>, <sup>, <sub>), as GitHub shows it.

#include "kalahari/editor/detail/book_export_internal.h"
#include "kalahari/editor/detail/markdown_images.h"
#include "kalahari/editor/detail/markdown_text.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLatin1Char>
#include <QRegularExpression>
#include <QSet>
#include <QTextTable>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>


namespace kalahari::editor {

namespace {

using exporting::ExportText;
using exporting::headingLevelOfStyle;
using exporting::isStyleBasedOn;
using exporting::Piece;
using exporting::piecesOf;
using exporting::plainTextOf;
using exporting::shownStyleOf;
using exporting::startsWithHeading;
using exporting::titleStyleOf;
using exporting::writeExportFile;
using markdown::destination;
using markdown::escaped;
using markdown::escapedLineStarts;
using markdown::headingSlug;

/// The share of the texts in the progress of the export, in percent; the file has the rest
constexpr size_t TEXTS_SHARE = 95;

/// The formatting of a piece of text that Markdown writes
struct Marks {
    bool bold = false;
    bool italic = false;
    bool strike = false;
    bool underline = false;
    bool superscript = false;
    bool subscript = false;

    explicit Marks(const QTextCharFormat& format)
        : bold(format.fontWeight() > QFont::Normal), italic(format.fontItalic()),
          strike(format.fontStrikeOut()), underline(format.fontUnderline()),
          superscript(format.verticalAlignment() == QTextCharFormat::AlignSuperScript),
          subscript(format.verticalAlignment() == QTextCharFormat::AlignSubScript) {}

    [[nodiscard]] QString open() const {
        QString result;
        if (bold) {
            result += QStringLiteral("**");
        }
        if (italic) {
            result += QStringLiteral("*");
        }
        if (strike) {
            result += QStringLiteral("~~");
        }
        if (underline) {
            result += QStringLiteral("<u>");
        }
        if (superscript) {
            result += QStringLiteral("<sup>");
        }
        if (subscript) {
            result += QStringLiteral("<sub>");
        }
        return result;
    }

    [[nodiscard]] QString close() const {
        QString result;
        if (subscript) {
            result += QStringLiteral("</sub>");
        }
        if (superscript) {
            result += QStringLiteral("</sup>");
        }
        if (underline) {
            result += QStringLiteral("</u>");
        }
        if (strike) {
            result += QStringLiteral("~~");
        }
        if (italic) {
            result += QStringLiteral("*");
        }
        if (bold) {
            result += QStringLiteral("**");
        }
        return result;
    }
};

/// Text in its marks, the spaces at its ends outside them (Markdown does not take "** a**")
QString marked(const QString& text, const Marks& marks) {
    qsizetype start = 0;
    while (start < text.size() && text.at(start).isSpace()) {
        ++start;
    }
    qsizetype end = text.size();
    while (end > start && text.at(end - 1).isSpace()) {
        --end;
    }
    if (start == end) {
        return text;
    }
    return text.left(start) + marks.open() + text.mid(start, end - start) + marks.close() + text.mid(end);
}

/// How a block of the file is written: what separates it from the block before
enum class BlockKind { Paragraph, ListItem, Quote, Code, Table, Other };

/// A heading of the file with its anchor
struct Heading {
    int level = 1;
    QString text;
    QString slug;
    bool contents = false;  ///< The title of the table of contents (not in it)
};

/// The writer of the file
class MarkdownWriter {
public:
    MarkdownWriter(const BookExport& book, const QString& path, const QString& imagesFolderName,
                   ExportProgress progress)
        : m_book(book), m_progress(std::move(progress)),
          m_images(book, QFileInfo(path).absolutePath(), imagesFolderName) {}

    /// @brief The file's text, the images written to their folder
    bool build(QString* markdown, ExportResult* result, ExportProblem* problem);

private:
    /// The headings of the items, the labels of their notes
    void prepare();
    /// prepare(): whether an item's title is a heading of the file
    bool hasTitleHeading(size_t index) const;
    /// prepare(): a heading with its anchor (a number after it when another has it)
    void addHeading(int item, int block, int level, const QString& text, bool contents);
    /// prepare(): the headings of an item's text
    void addTextHeadings(size_t index);
    /// prepare(): the labels of the notes (item, note, number): their numbers when every one
    /// is unique and plain, else with the place of their text, else counted through the file
    void labelNotes(const std::vector<std::tuple<int, int, QString>>& notes);
    void writeItem(size_t index);
    void writeContents();
    void writeBlocks(const ExportText& text, size_t index);
    /// writeBlocks(): a page break, a rule, a scene break or a list of figures
    /// @return false when the block is no object
    bool writeObject(const ExportText& text, const QTextBlock& block);
    /// writeBlocks(): an item of a list, its number or a hyphen, its level by its indent
    void writeListItem(const ExportText& text, size_t index, const QTextBlock& block,
                       const ListItem& item);
    /// writeBlocks(): a heading, code, a quote or a paragraph
    void writeParagraph(const ExportText& text, size_t index, const QTextBlock& block);
    void writeTable(const ExportText& text, size_t index, const QTextTable& table);
    /// writeTable(): a row, its cells between pipes
    QString tableRowOf(const ExportText& text, size_t index, const QTextTable& table, int row,
                       int columns);
    /// writeTable(): a paragraph of a cell, on one line
    QString cellParagraph(const ExportText& text, size_t index, const QTextBlock& block);
    QString inlineOf(const ExportText& text, size_t index, const QTextBlock& block, bool code);
    /// inlineOf(): a piece of a paragraph as Markdown writes it
    QString partOf(const ExportText& text, size_t index, const Piece& piece);
    /// partOf(): the reference to a note, its text among the definitions at the end
    QString noteReference(const ExportText& text, size_t index, int position);
    static QString noteContent(const Footnote& note);
    /// @param newList An item that starts another list, though of the same list id (Markdown
    ///        numbers a list on from its first number only)
    void addBlock(BlockKind kind, const QString& text, int listId = 0, bool newList = false);
    void closeCode();

    const BookExport& m_book;
    ExportProgress m_progress;
    markdown::MarkdownImages m_images;

    std::vector<std::unique_ptr<ExportText>> m_texts;
    std::vector<bool> m_withTitle;
    std::vector<Heading> m_headings;
    QHash<QPair<int, int>, int> m_headingAt;  ///< (item, block; -1 its title): its heading
    QHash<QString, int> m_slugCounts;          ///< The headings of each anchor

    QString m_out;
    BlockKind m_last = BlockKind::Other;
    bool m_empty = true;
    bool m_inCode = false;
    int m_lastListId = 0;
    int m_lastTopNumber = 0;  ///< The number of the last item of a list at its first level

    struct ListLevelState {
        int level = 0;
        int indent = 0;  ///< Where its marker starts
        int width = 0;   ///< The width of its marker with the space after it
    };
    std::vector<ListLevelState> m_listStack;

    /// The labels of the notes of the file, by item and note
    QHash<QPair<int, int>, QString> m_noteLabels;
    QStringList m_definitions;  ///< The texts of the notes, in the order of the file
};

/// @brief A line of a table: its cells between pipes
QString tableLine(const QStringList& cells) {
    return QStringLiteral("| ") + cells.join(QStringLiteral(" | ")) + QStringLiteral(" |");
}

/// @brief The text of a paragraph of code: its text and its fields as they are
QString codeText(const std::vector<Piece>& pieces) {
    QString text;
    for (const Piece& piece : pieces) {
        if (piece.kind == Piece::Kind::Text) {
            text += QString(piece.text).replace(QChar::LineSeparator, QLatin1Char('\n'));
        } else if (piece.kind == Piece::Kind::Field) {
            text += piece.text;
        }
    }
    return text;
}

void MarkdownWriter::prepare() {
    std::vector<std::tuple<int, int, QString>> notes;  // item, note, number
    for (size_t index = 0; index < m_book.items.size(); ++index) {
        const ExportItem& item = m_book.items[index];
        m_texts.push_back(std::make_unique<ExportText>(item, exportFieldContext(m_book, item)));
        m_withTitle.push_back(hasTitleHeading(index));
        if (m_withTitle.back()) {
            const bool contents = item.kind == ExportItemKind::Contents;
            const int level = contents ? 1
                                       : std::max(1, headingLevelOfStyle(
                                                         m_book.styles,
                                                         titleStyleOf(item, m_book.styles)));
            addHeading(static_cast<int>(index), -1, level, item.title.simplified(), contents);
        }
        addTextHeadings(index);
        const FootnoteNumbers& numbers = m_texts.back()->notes();
        for (size_t note = 0; note < numbers.notes().size(); ++note) {
            notes.emplace_back(static_cast<int>(index), static_cast<int>(note),
                               numbers.number(note));
        }
    }
    labelNotes(notes);
}

bool MarkdownWriter::hasTitleHeading(size_t index) const {
    // The title of a table of contents always; of a text unless it starts with a heading
    const ExportItem& item = m_book.items[index];
    if (item.title.trimmed().isEmpty()) {
        return false;
    }
    if (item.kind == ExportItemKind::Contents) {
        return true;
    }
    return m_book.titleHeadings &&
           (item.kind != ExportItemKind::Text ||
             !startsWithHeading(m_texts[index]->document(), m_book.styles));
}

void MarkdownWriter::addHeading(int item, int block, int level, const QString& text,
                                bool contents) {
    QString slug = headingSlug(text);
    const int seen = m_slugCounts.value(slug, 0);
    m_slugCounts.insert(slug, seen + 1);
    if (seen > 0) {
        slug += QStringLiteral("-%1").arg(seen);
    }
    m_headingAt.insert(qMakePair(item, block), static_cast<int>(m_headings.size()));
    m_headings.push_back({.level = level, .text = text, .slug = slug, .contents = contents});
}

void MarkdownWriter::addTextHeadings(size_t index) {
    const ExportText& text = *m_texts[index];
    for (QTextBlock block = text.document().begin(); block.isValid(); block = block.next()) {
        if (tableOf(block) != nullptr || blockObject(block) != TextObject::None ||
            listItemOf(block.blockFormat())) {
            continue;
        }
        const int level = headingLevelOfStyle(m_book.styles, shownStyleOf(m_book.styles, block));
        const QString heading = level > 0 ? plainTextOf(block, text) : QString();
        if (!heading.isEmpty()) {
            addHeading(static_cast<int>(index), block.blockNumber(), level, heading, false);
        }
    }
}

void MarkdownWriter::labelNotes(const std::vector<std::tuple<int, int, QString>>& notes) {
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9-]+$"));
    using LabelOf = std::function<QString(int, int, const QString&)>;
    const auto unique = [&notes](const LabelOf& labelOf) {
        QSet<QString> labels;
        for (const auto& [item, note, shown] : notes) {
            const QString label = labelOf(item, note, shown);
            if (!plain.match(label).hasMatch() || labels.contains(label)) {
                return false;
            }
            labels.insert(label);
        }
        return true;
    };
    const LabelOf number = [](int, int, const QString& shown) { return shown; };
    const LabelOf placed = [](int item, int, const QString& shown) {
        return QStringLiteral("%1-%2").arg(item + 1).arg(shown);
    };
    LabelOf labelOf;
    if (unique(number)) {
        labelOf = number;
    } else if (unique(placed)) {
        labelOf = placed;
    }
    int counted = 0;
    for (const auto& [item, note, shown] : notes) {
        m_noteLabels.insert(qMakePair(item, note),
                            labelOf ? labelOf(item, note, shown) : QString::number(++counted));
    }
}

void MarkdownWriter::closeCode() {
    if (m_inCode) {
        m_out += QStringLiteral("\n```");
        m_inCode = false;
    }
}

void MarkdownWriter::addBlock(BlockKind kind, const QString& text, int listId, bool newList) {
    if (kind != BlockKind::ListItem) {
        m_listStack.clear();
    }
    if (kind != BlockKind::Code) {
        closeCode();
    }
    if (!m_empty) {
        const bool sameList = kind == BlockKind::ListItem && m_last == BlockKind::ListItem &&
                              listId == m_lastListId && !newList;
        if ((kind == BlockKind::Code && m_inCode) || sameList) {
            m_out += QLatin1Char('\n');
        } else if (kind == BlockKind::ListItem && m_last == BlockKind::ListItem) {
            m_out += QStringLiteral("\n\n<!-- -->\n\n");  // another list: not one with the one before
        } else if (kind == BlockKind::Quote && m_last == BlockKind::Quote) {
            m_out += QStringLiteral("\n>\n");
        } else {
            m_out += QStringLiteral("\n\n");
        }
    }
    if (kind == BlockKind::Code && !m_inCode) {
        m_out += QStringLiteral("```\n");
        m_inCode = true;
    }
    m_out += text;
    m_empty = false;
    m_last = kind;
    m_lastListId = listId;
}

QString MarkdownWriter::noteContent(const Footnote& note) {
    QStringList paragraphs;
    for (const NoteParagraph& paragraph : noteParagraphs(note.content)) {
        std::vector<FormatRun> runs = paragraph.formats;
        std::ranges::sort(runs,
                          [](const FormatRun& a, const FormatRun& b) { return a.start < b.start; });
        QString text;
        size_t at = 0;
        const auto length = static_cast<size_t>(paragraph.text.size());
        const auto write = [&](size_t from, size_t to, const QTextCharFormat& format) {
            if (to <= from) {
                return;
            }
            QString part = escaped(paragraph.text.mid(static_cast<qsizetype>(from), static_cast<qsizetype>(to - from)));
            part.replace(QChar::LineSeparator, QStringLiteral("\\\n"));
            text += marked(part, Marks(format));
        };
        for (const FormatRun& run : runs) {
            const size_t start = std::min(run.start, length);
            const size_t end = std::min(run.end, length);
            if (start < at) {
                continue;
            }
            write(at, start, QTextCharFormat());
            write(start, end, run.format);
            at = end;
        }
        write(at, length, QTextCharFormat());
        paragraphs << escapedLineStarts(text);
    }
    // The paragraphs after the first indented, as Markdown takes them into the note
    for (qsizetype i = 1; i < paragraphs.size(); ++i) {
        paragraphs[i] = QStringLiteral("    ") + QString(paragraphs[i]).replace(QLatin1Char('\n'), QStringLiteral("\n    "));
    }
    return paragraphs.join(QStringLiteral("\n\n"));
}

QString MarkdownWriter::inlineOf(const ExportText& text, size_t index, const QTextBlock& block,
                                 bool code) {
    const std::vector<Piece> pieces = piecesOf(block, text);
    if (code) {
        return codeText(pieces);
    }
    QString result;
    QString linkText;  // the text of the link open
    QString link;
    const auto closeLink = [&]() {
        if (!link.isEmpty()) {
            result += QLatin1Char('[') + linkText + QStringLiteral("](") + destination(link) +
                      QLatin1Char(')');
            link.clear();
            linkText.clear();
        }
    };
    for (const Piece& piece : pieces) {
        if (piece.link != link) {
            closeLink();
            link = piece.link;
        }
        const QString part = partOf(text, index, piece);
        if (link.isEmpty()) {
            result += part;
        } else {
            linkText += part;
        }
    }
    closeLink();
    return result;
}

QString MarkdownWriter::partOf(const ExportText& text, size_t index, const Piece& piece) {
    switch (piece.kind) {
        case Piece::Kind::Text: {
            QString characters = escaped(piece.text);
            characters.replace(QChar::LineSeparator, QStringLiteral("\\\n"));
            characters.replace(QLatin1Char('\t'), QLatin1Char(' '));
            return marked(characters, Marks(piece.format));
        }
        case Piece::Kind::Field:
            return marked(escaped(piece.text), Marks(piece.format));
        case Piece::Kind::Image:
            return m_images.reference(piece.image);
        case Piece::Kind::Note:
            return noteReference(text, index, piece.position);
    }
    return {};
}

QString MarkdownWriter::noteReference(const ExportText& text, size_t index, int position) {
    const std::vector<NotePlace>& notes = text.notes().notes();
    for (size_t i = 0; i < notes.size(); ++i) {
        if (notes[i].position == position) {
            const QString label =
                m_noteLabels.value(qMakePair(static_cast<int>(index), static_cast<int>(i)));
            m_definitions << QStringLiteral("[^") + label + QStringLiteral("]: ") +
                                 noteContent(notes[i].note);
            return QStringLiteral("[^") + label + QLatin1Char(']');
        }
    }
    return {};
}

void MarkdownWriter::writeTable(const ExportText& text, size_t index, const QTextTable& table) {
    const TableShape shape = tableShapeOf(table);
    const int columns = std::max(1, shape.columns);
    // Markdown's tables have a header: the first row, or an empty one
    QStringList lines;
    const int first = shape.headerRows > 0 ? 1 : 0;
    lines << (first > 0 ? tableRowOf(text, index, table, 0, columns)
                        : tableLine(QStringList(columns, QString())));
    lines << tableLine(QStringList(columns, QStringLiteral("---")));
    for (int row = first; row < shape.rows; ++row) {
        lines << tableRowOf(text, index, table, row, columns);
    }
    addBlock(BlockKind::Table, lines.join(QLatin1Char('\n')));
}

QString MarkdownWriter::tableRowOf(const ExportText& text, size_t index, const QTextTable& table,
                                   int row, int columns) {
    const QTextDocument& document = text.document();
    QStringList cells;
    for (int column = 0; column < columns; ++column) {
        const QTextTableCell cell = table.cellAt(row, column);
        if (!cell.isValid() || cell.row() != row || cell.column() != column) {
            cells << QString();  // covered by a merged cell: its text is in its first column
            continue;
        }
        QStringList paragraphs;
        for (QTextBlock block = document.findBlock(cell.firstPosition());
             block.isValid() && block.position() <= cell.lastPosition(); block = block.next()) {
            if (blockObject(block) == TextObject::None) {
                paragraphs << cellParagraph(text, index, block);
            }
        }
        while (!paragraphs.isEmpty() && paragraphs.constLast().isEmpty()) {
            paragraphs.removeLast();
        }
        cells << paragraphs.join(QStringLiteral("<br>"));
    }
    return tableLine(cells);
}

QString MarkdownWriter::cellParagraph(const ExportText& text, size_t index,
                                      const QTextBlock& block) {
    QString paragraph = inlineOf(text, index, block, false);
    paragraph.replace(QStringLiteral("\\\n"), QStringLiteral("<br>"));
    paragraph.replace(QLatin1Char('\n'), QLatin1Char(' '));
    if (const std::optional<ListItem> item = listItemOf(block.blockFormat());
        item && item->numbered) {
        const int number = text.listNumber(block);
        paragraph.prepend(item->levelFormat().isBullet()
                              ? QStringLiteral("• ")
                              : QStringLiteral("%1. ").arg(std::max(0, number)));
    }
    return paragraph.trimmed();
}

void MarkdownWriter::writeBlocks(const ExportText& text, size_t index) {
    const QTextDocument& document = text.document();
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (const QTextTable* table = tableOf(block)) {
            writeTable(text, index, *table);
            block = document.findBlock(table->lastPosition());
        } else if (writeObject(text, block)) {
            continue;
        } else if (const std::optional<ListItem> item = listItemOf(block.blockFormat())) {
            writeListItem(text, index, block, *item);
        } else {
            writeParagraph(text, index, block);
        }
    }
}

bool MarkdownWriter::writeObject(const ExportText& text, const QTextBlock& block) {
    switch (blockObject(block)) {
        case TextObject::PageBreak:
            return true;  // Markdown has no pages
        case TextObject::HorizontalRule:
            addBlock(BlockKind::Other, QStringLiteral("---"));
            return true;
        case TextObject::SceneBreak: {
            const QString symbol = sceneBreakText(m_book.sceneBreak);
            if (m_book.sceneBreak == SceneBreakLook::Line) {
                addBlock(BlockKind::Other, QStringLiteral("---"));
            } else {
                addBlock(BlockKind::Paragraph,
                         symbol.isEmpty() ? QStringLiteral("&nbsp;") : escaped(symbol));
            }
            return true;
        }
        case TextObject::FigureList: {
            QStringList rows;
            for (const FigureListRow& row : text.captions().figureList()) {
                rows << QStringLiteral("- ") + escaped(row.text);
            }
            if (!rows.isEmpty()) {
                addBlock(BlockKind::Other, rows.join(QLatin1Char('\n')));
            }
            return true;
        }
        case TextObject::None:
            break;
    }
    return false;
}

void MarkdownWriter::writeListItem(const ExportText& text, size_t index, const QTextBlock& block,
                                   const ListItem& item) {
    while (!m_listStack.empty() && m_listStack.back().level >= item.level &&
           (m_listStack.back().level != item.level || item.numbered)) {
        m_listStack.pop_back();
    }
    const int indent =
        m_listStack.empty() ? 0 : m_listStack.back().indent + m_listStack.back().width;
    QString paragraph = escapedLineStarts(inlineOf(text, index, block, false));
    if (!item.numbered) {
        // Without a number: a paragraph of the item before, at its text
        paragraph.replace(QLatin1Char('\n'), QLatin1Char('\n') + QString(indent, QLatin1Char(' ')));
        if (m_last == BlockKind::ListItem) {
            m_out += QStringLiteral("\n\n") + QString(indent, QLatin1Char(' ')) + paragraph;
        } else {
            addBlock(BlockKind::Paragraph, paragraph);
        }
        return;
    }
    const int number = text.listNumber(block);
    const bool numbered = !item.levelFormat().isBullet();
    const QString marker =
        numbered ? QStringLiteral("%1. ").arg(std::max(0, number)) : QStringLiteral("- ");
    const auto width = static_cast<int>(marker.size());
    paragraph.replace(QLatin1Char('\n'),
                      QLatin1Char('\n') + QString(indent + width, QLatin1Char(' ')));
    // An item of the first level numbered other than on from the one before starts a list of
    // its own number
    const bool topNumbered = m_listStack.empty() && numbered;
    const bool newList = topNumbered && m_last == BlockKind::ListItem &&
                         item.id == m_lastListId && number != m_lastTopNumber + 1;
    if (topNumbered) {
        m_lastTopNumber = number;
    }
    const std::vector<ListLevelState> stack = m_listStack;
    addBlock(BlockKind::ListItem, QString(indent, QLatin1Char(' ')) + marker + paragraph, item.id,
             newList);
    m_listStack = stack;
    m_listStack.push_back({.level = item.level, .indent = indent, .width = width});
}

void MarkdownWriter::writeParagraph(const ExportText& text, size_t index,
                                    const QTextBlock& block) {
    const QString style = shownStyleOf(m_book.styles, block);
    if (const int level = headingLevelOfStyle(m_book.styles, style); level > 0) {
        QString heading = inlineOf(text, index, block, false);
        heading.replace(QStringLiteral("\\\n"), QStringLiteral(" "));
        if (!heading.trimmed().isEmpty()) {
            addBlock(BlockKind::Paragraph,
                     QString(level, QLatin1Char('#')) + QLatin1Char(' ') + heading.trimmed());
        }
        return;
    }
    if (isStyleBasedOn(m_book.styles, style, QStringLiteral("code"))) {
        addBlock(BlockKind::Code, inlineOf(text, index, block, true));
        return;
    }
    QString paragraph = escapedLineStarts(inlineOf(text, index, block, false));
    if (paragraph.trimmed().isEmpty()) {
        return;  // an empty paragraph: nothing in Markdown
    }
    if (isStyleBasedOn(m_book.styles, style, QStringLiteral("quote")) ||
        isStyleBasedOn(m_book.styles, style, QStringLiteral("block_quote"))) {
        addBlock(BlockKind::Quote,
                 QStringLiteral("> ") + paragraph.replace(QLatin1Char('\n'), QStringLiteral("\n> ")));
        return;
    }
    addBlock(BlockKind::Paragraph, paragraph);
}

void MarkdownWriter::writeContents() {
    QStringList lines;
    for (const Heading& heading : m_headings) {
        if (heading.contents) {
            continue;
        }
        lines << QStringLiteral("  ").repeated(std::clamp(heading.level, 1, HEADING_LEVELS) - 1) +
                     QStringLiteral("- [") + escaped(heading.text) + QStringLiteral("](#") +
                     heading.slug + QLatin1Char(')');
    }
    if (!lines.isEmpty()) {
        addBlock(BlockKind::Other, lines.join(QLatin1Char('\n')));
    }
}

void MarkdownWriter::writeItem(size_t index) {
    const ExportItem& item = m_book.items[index];
    if (m_withTitle[index]) {
        const int heading = m_headingAt.value(qMakePair(static_cast<int>(index), -1), -1);
        const int level = heading >= 0 ? m_headings[static_cast<size_t>(heading)].level : 1;
        addBlock(BlockKind::Paragraph, QString(level, QLatin1Char('#')) + QLatin1Char(' ') + escaped(item.title.simplified()));
    }
    if (item.kind == ExportItemKind::Contents) {
        writeContents();
    } else if (item.kind == ExportItemKind::Text) {
        writeBlocks(*m_texts[index], index);
    }
}

bool MarkdownWriter::build(QString* markdown, ExportResult* result, ExportProblem* problem) {
    prepare();
    const size_t count = m_book.items.size();
    for (size_t index = 0; index < count && !m_images.failed(); ++index) {
        writeItem(index);
        if (m_progress) {
            m_progress(static_cast<int>(TEXTS_SHARE * (index + 1) / std::max<size_t>(1, count)));
        }
    }
    closeCode();
    if (m_images.failed()) {
        *problem = m_images.problem();
        return false;
    }
    if (!m_definitions.isEmpty()) {
        m_out += QStringLiteral("\n\n") + m_definitions.join(QStringLiteral("\n\n"));
    }
    m_out += QLatin1Char('\n');
    *markdown = m_out;
    if (result != nullptr) {
        result->images = m_images.written();
        result->missingImages = m_images.missing();
        result->imagesFolder = m_images.madeFolder();
    }
    return true;
}

}  // namespace

bool exportMarkdown(const BookExport& book, const QString& path, const QString& imagesFolderName,
                    const ExportProgress& progress, ExportResult* result, ExportProblem* problem) {
    ExportProblem ignored;
    ExportProblem* reported = problem != nullptr ? problem : &ignored;
    *reported = ExportProblem();
    ExportResult written;
    MarkdownWriter writer(book, path, imagesFolderName, progress);
    QString markdown;
    if (!writer.build(&markdown, &written, reported)) {
        return false;
    }
    if (!writeExportFile(path, markdown.toUtf8(), reported)) {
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
