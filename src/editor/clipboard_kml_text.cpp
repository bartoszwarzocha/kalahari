// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_kml_text.cpp
/// @brief The plain text of KML for other programs, and the marks and numbers its list
///        items, fields and notes show

#include <kalahari/editor/clipboard_handler.h>

#include "kalahari/editor/detail/book_editor_internal.h"
#include "kalahari/editor/detail/clipboard_internal.h"
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/text_captions.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QChar>
#include <QLatin1Char>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::editor {

using clipboard::isFieldElement;
using clipboard::isNoteElement;

bool clipboard::isFieldElement(const QString& tag, const QXmlStreamAttributes& attrs)
{
    return tag == QStringLiteral("caption-number") || tag == QStringLiteral("cross-reference") ||
           (tag == QStringLiteral("field") && textFieldOfKml(attrs).has_value());
}

bool clipboard::isNoteElement(const QString& tag, const QXmlStreamAttributes& attrs)
{
    return (tag == QStringLiteral("footnote") && !isOldFootnote(attrs)) ||
           tag == QStringLiteral("endnote");
}

QString clipboard::noteNumberShown(const ListMarks& items, size_t index, NoteKind kind, int count)
{
    if (index < items.notes.size() && !items.notes[index].isEmpty()) {
        return items.notes[index];
    }
    return noteNumberText(count, kind == NoteKind::Endnote ? NoteNumberFormat::LowerRoman
                                                           : NoteNumberFormat::Decimal);
}

namespace {

/// @brief The characters of a horizontal line in plain text
constexpr int HORIZONTAL_LINE_LENGTH = 10;

/// @brief The character of a horizontal line in plain text: ──────────
constexpr char16_t BOX_LINE = u'─';

/// @brief The plain text of KML (ClipboardHandler::kmlToText())
///
/// A table: a tab before each cell but those of the first column, its rows on lines of their
/// own, the paragraphs of a cell separated by spaces (a line end would end the row).
class KmlPlainText {
public:
    /// @param items The marks of the list items, the texts of the fields and the numbers of
    ///        the notes
    /// @param sceneBreakStyle The look of the scene breaks; empty: the setting
    KmlPlainText(ListMarks items, QString sceneBreakStyle)
        : m_items(std::move(items))
        , m_breakStyle(std::move(sceneBreakStyle))
    {
    }

    /// @brief The text of @p kml, and after it and an empty line the texts of its notes
    QString textOf(const QString& kml);

private:
    void startElement(QXmlStreamReader& reader);
    void startInTable(const QString& tag, const QXmlStreamAttributes& attrs);
    void startCell(const QXmlStreamAttributes& attrs);
    void startCellParagraph(bool listItem);
    void startListItem();
    void startTextElement(const QString& tag);
    void endElement(QStringView name);
    void addCharacters(const QXmlStreamReader& reader);
    void startLine();
    void addListMark();
    void addFieldText();
    void addNote(const Footnote& note);
    QStringList& notesOf(NoteKind kind);

    ListMarks m_items;
    QString m_breakStyle;
    QString m_text;
    size_t m_itemIndex = 0;    ///< Of the next <li>
    size_t m_fieldIndex = 0;   ///< Of the next field or list of figures
    size_t m_noteIndex = 0;    ///< Of the next note
    int m_listLevel = 0;       ///< The lists open
    QStringList m_footnotes;   ///< The notes' texts after their numbers, for the end
    QStringList m_endnotes;    ///< The same of the endnotes
    int m_depth = 0;           ///< Of the element read: 1 for the root element
    bool m_firstLine = true;   ///< Nothing of the text's level written yet
    int m_tableDepth = 0;      ///< Of the table read; 0 outside tables
    int m_cellDepth = 0;       ///< Of its cell read; 0 outside cells
    int m_row = -1;            ///< Of the row read
    int m_column = 0;          ///< Of the next cell of the row
    std::vector<int> m_takenUntil;  ///< For each column, the row a cell above spans until
    bool m_firstInCell = true;      ///< No paragraph of the cell written yet
};

QString KmlPlainText::textOf(const QString& kml)
{
    QXmlStreamReader reader(KmlFormatRegistry::withRootElement(kml));
    while (!reader.atEnd() && !reader.hasError()) {
        switch (reader.readNext()) {
            case QXmlStreamReader::StartElement:
                startElement(reader);
                break;
            case QXmlStreamReader::EndElement:
                endElement(reader.name());
                break;
            case QXmlStreamReader::Characters:
                addCharacters(reader);
                break;
            default:
                break;
        }
    }

    // The texts of the notes after the text and an empty line, the footnotes first
    const QStringList notes = m_footnotes + m_endnotes;
    if (!notes.isEmpty()) {
        m_text += QStringLiteral("\n\n") + notes.join(QLatin1Char('\n'));
    }
    return m_text;
}

void KmlPlainText::startElement(QXmlStreamReader& reader)
{
    ++m_depth;
    const QString tag = reader.name().toString();
    const QXmlStreamAttributes attrs = reader.attributes();
    if (tag == QStringLiteral("annotations")) {
        reader.skipCurrentElement();  // Not part of the text
        --m_depth;
    } else if (isFieldElement(tag, attrs)) {
        addFieldText();
        reader.skipCurrentElement();
        --m_depth;
    } else if (isNoteElement(tag, attrs)) {
        addNote(readNoteElement(reader));
        --m_depth;
    } else if (tag == QStringLiteral("br")) {
        m_text += m_tableDepth > 0 ? QLatin1Char(' ') : QLatin1Char('\n');
    } else if (tag == QStringLiteral("ol") || tag == QStringLiteral("ul")) {
        ++m_listLevel;
    } else if (m_tableDepth > 0) {
        startInTable(tag, attrs);
    } else if (tag == QStringLiteral("li")) {
        startListItem();
    } else if (m_depth == 2) {
        startTextElement(tag);
    }
}

/// @brief The start of an element of a table: a row, a cell, or a paragraph or list item
///        of a cell
void KmlPlainText::startInTable(const QString& tag, const QXmlStreamAttributes& attrs)
{
    if (tag == QStringLiteral("tr")) {
        if (++m_row > 0) {
            m_text += QLatin1Char('\n');
        }
        m_column = 0;
    } else if (tag == QStringLiteral("th") || tag == QStringLiteral("td")) {
        startCell(attrs);
    } else if (m_cellDepth > 0 && (m_depth == m_cellDepth + 1 || tag == QStringLiteral("li"))) {
        startCellParagraph(tag == QStringLiteral("li"));
    }
}

/// @brief The start of a cell: a tab before it but in the first column the cells above do
///        not span into
void KmlPlainText::startCell(const QXmlStreamAttributes& attrs)
{
    while (static_cast<size_t>(m_column) < m_takenUntil.size() &&
           m_takenUntil[static_cast<size_t>(m_column)] > m_row) {
        ++m_column;
    }
    if (m_column > 0) {
        m_text += QLatin1Char('\t');
    }
    const int columns = cellSpanOfKml(attrs, QStringLiteral("colspan"));
    const int until = m_row + cellSpanOfKml(attrs, QStringLiteral("rowspan"));
    const size_t end = static_cast<size_t>(m_column) + static_cast<size_t>(columns);
    if (m_takenUntil.size() < end) {
        m_takenUntil.resize(end, 0);
    }
    for (auto taken = static_cast<size_t>(m_column); taken < end; ++taken) {
        m_takenUntil[taken] = until;
    }
    m_column += columns;
    m_firstInCell = true;
    m_cellDepth = m_depth;
}

/// @brief The start of a paragraph or a list item of a cell: a space before it but the
///        first one, and the mark of an item
void KmlPlainText::startCellParagraph(bool listItem)
{
    if (!m_firstInCell) {
        m_text += QLatin1Char(' ');
    }
    m_firstInCell = false;
    if (listItem) {
        addListMark();
    }
}

/// @brief The start of a list item: its number or bullet, after a tab for each lower level
void KmlPlainText::startListItem()
{
    startLine();
    m_text += QString(std::max(0, m_listLevel - 1), QLatin1Char('\t'));
    addListMark();
}

/// @brief The start of an element of the text's level: each starts a line
void KmlPlainText::startTextElement(const QString& tag)
{
    startLine();
    if (tag == QStringLiteral("hr")) {
        m_text += QString(HORIZONTAL_LINE_LENGTH, QChar(BOX_LINE));
    } else if (tag == QStringLiteral("scene-break")) {
        if (m_breakStyle.isEmpty()) {
            m_breakStyle = ClipboardHandler::sceneBreakStyle();
        }
        m_text += clipboard::sceneBreakText(m_breakStyle);
    } else if (tag == QStringLiteral("page-break")) {
        m_text += QLatin1Char('\f');  // the page break of plain text
    } else if (tag == QStringLiteral("list-of-figures")) {
        addFieldText();  // its rows, each on a line
    } else if (tag == QStringLiteral("table")) {
        m_tableDepth = m_depth;
        m_row = -1;
        m_takenUntil.clear();
    }
}

void KmlPlainText::endElement(QStringView name)
{
    --m_depth;
    if (name == u"ol" || name == u"ul") {
        --m_listLevel;
    }
    if (m_depth < m_cellDepth) {
        m_cellDepth = 0;
    }
    if (m_depth < m_tableDepth) {
        m_tableDepth = 0;
    }
}

/// @brief Add the characters read: white space between paragraphs is only their
///        indentation, and so is any text of a table outside its cells' paragraphs
void KmlPlainText::addCharacters(const QXmlStreamReader& reader)
{
    const bool inCellText = m_cellDepth > 0 && (m_depth > m_cellDepth || !reader.isWhitespace());
    if (m_depth >= 2 && (m_tableDepth == 0 || inCellText)) {
        m_text += reader.text().toString();
    }
}

void KmlPlainText::startLine()
{
    if (!m_firstLine) {
        m_text += QLatin1Char('\n');
    }
    m_firstLine = false;
}

/// @brief Add the number or bullet of the next list item and a space, when it has one
void KmlPlainText::addListMark()
{
    if (m_itemIndex < m_items.marks.size() && !m_items.marks[m_itemIndex].isEmpty()) {
        m_text += m_items.marks[m_itemIndex] + QLatin1Char(' ');
    }
    ++m_itemIndex;
}

/// @brief Add the text the editor shows of the next field or list of figures
void KmlPlainText::addFieldText()
{
    if (m_fieldIndex < m_items.fields.size()) {
        m_text += m_items.fields[m_fieldIndex];
    }
    ++m_fieldIndex;
}

/// @brief Add a note: its number, and its text for the end of the text
void KmlPlainText::addNote(const Footnote& note)
{
    QStringList& notes = notesOf(note.kind);
    const QString number = clipboard::noteNumberShown(m_items, m_noteIndex, note.kind,
                                                      static_cast<int>(notes.size()) + 1);
    ++m_noteIndex;
    m_text += number;
    notes << number + QLatin1Char(' ') + notePlainText(note.content);
}

/// @brief The texts of the notes of a kind, for the end of the text
QStringList& KmlPlainText::notesOf(NoteKind kind)
{
    return kind == NoteKind::Endnote ? m_endnotes : m_footnotes;
}

}  // namespace

QString ClipboardHandler::kmlToText(const QString& kml, const QString& sceneBreakStyle,
                                    const ListMarks* marks)
{
    if (kml.isEmpty()) {
        return {};
    }
    KmlPlainText text(marks != nullptr ? *marks : listMarksOf(kml), sceneBreakStyle);
    return text.textOf(kml);
}

ListMarks ClipboardHandler::listMarksOf(const QString& kml)
{
    ListMarks result;
    if (kml.isEmpty()) {
        return result;
    }
    // The items in a document of their own, as the editor counts them
    KmlDocumentModel model;
    model.loadKml(kml);
    QTextDocument document;
    QTextCursor cursor(&document);
    appendParagraphs(cursor, model);
    const std::vector<QString> marks = listMarkers(document);
    const std::vector<int> numbers = listNumbers(document);
    for (QTextBlock block = document.begin(); block.isValid(); block = block.next()) {
        if (isListItem(block.blockFormat())) {
            const auto index = static_cast<size_t>(block.blockNumber());
            result.marks.push_back(index < marks.size() ? marks[index] : QString());
            result.numbers.push_back(index < numbers.size() ? numbers[index] : -1);
        }
    }
    // The fields and the notes numbered in the text alone
    result.fields = fieldTexts(document, CaptionNumbers(document, CaptionContext{}), 0,
                               document.characterCount());
    const FootnoteNumbers notes(document, FootnoteContext{});
    for (size_t i = 0; i < notes.notes().size(); ++i) {
        result.notes.push_back(notes.number(i));
    }
    return result;
}

}  // namespace kalahari::editor
