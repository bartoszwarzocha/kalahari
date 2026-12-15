// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file clipboard_internal.h
/// @brief The parts of the clipboard's conversions their sources share: the looks of KML for
///        other programs and the reading of their HTML into KML (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_CLIPBOARD_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_CLIPBOARD_INTERNAL_H

#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_lists.h>

#include <QString>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QUrl>
#include <QVariant>
#include <QXmlStreamAttributes>

#include <map>
#include <optional>
#include <utility>
#include <vector>

class QTextBlock;
class QTextBlockFormat;
class QTextList;
class QTextTable;
class QTextTableCell;

namespace kalahari::editor::clipboard {

// =============================================================================
// The looks of KML for other programs
// =============================================================================

/// @brief The text of a scene break of a look ("asterisks", "asterism", "fleuron", "line",
///        "blank"; the asterisks for any other)
QString sceneBreakText(const QString& style);

/// @brief The rows or columns a cell of KML spans (its rowspan or colspan attribute)
int spanOf(const QXmlStreamAttributes& attrs, const QString& name);

// =============================================================================
// Reading HTML of other programs
// =============================================================================

/// @brief The character Qt's document has at the start of a frame, as of a table's cell
///        (QTextBeginningOfFrame, not in Qt's public headers)
inline constexpr char16_t FRAME_START = 0xFDD0;

/// @brief The character Qt's document has at the end of a frame (QTextEndOfFrame)
inline constexpr char16_t FRAME_END = 0xFDD1;

/// @brief U+FFFE, which XML cannot hold: a byte order mark read the wrong way round
inline constexpr char16_t REVERSED_BYTE_ORDER_MARK = 0xFFFE;

/// @brief U+FFFF, which XML cannot hold: no character at all
inline constexpr char16_t NO_CHARACTER = 0xFFFF;

/// @brief Whether XML, and so KML, can hold a character: not a control character other than
///        a tab, not U+FFFE or U+FFFF
bool xmlCanHold(QChar ch);

/// @brief A document that loads nothing an HTML text refers to: a style sheet or an image
///        of a pasted page may be a file of the computer or of a network share
class ResourcelessDocument : public QTextDocument {
protected:
    /// @brief Nothing: no style sheet, image or other resource of the HTML is loaded
    QVariant loadResource(int /*type*/, const QUrl& /*name*/) override { return {}; }
};

/// @brief The block indent the marks give a quote: Qt's reading of HTML keeps no class
///        names (Word's quote styles), and a blockquote only on its first paragraph
inline constexpr int QUOTE_MARK = 9701;

/// @brief The font family the marks give a page break of Word, a <br> with
///        page-break-before: Qt reads the <br> as a line break
inline constexpr const char* PAGE_BREAK_MARK = "kalahari-page-break";

/// @brief The start of the font family the marks give the number or bullet of a list item of
///        Word: Word writes a list item as a paragraph with its list and level in its style
///        (mso-list:l0 level1 lfo1) and its number in a span of its own (mso-list:Ignore).
///        The span gets the family "kalahari-list-<lfo>-<level>": Qt's reading keeps a font
///        family, and not the styles of Word.
inline constexpr const char* WORD_LIST_MARK = "kalahari-list-";

/// @brief The HTML with the marks of what Qt's reading of it does not keep: the paragraphs
///        of quotes (in a blockquote, in Word's quote styles), Word's page breaks and the
///        numbers of Word's list items
/// @param styleSheets Qt reads the HTML's style sheets too (the source's styles, as Word
///        writes them): not the ones Qt's reading leaves out otherwise
QString withMarks(const QString& html, bool styleSheets);

/// @brief The note pasted: its kind, its number as the other program showed it and its text
struct PastedNote {
    NoteKind kind = NoteKind::Footnote;  ///< A footnote or an endnote
    QString number;                      ///< As the other program showed it
    QString content;                     ///< KML of a note's text
};

/// @brief The notes of HTML of Word or LibreOffice taken out of it: their texts (a mark at
///        the place of each number in @p html), in the order of the numbers
///
/// LibreOffice writes a note's number as a link to its text (<a class="sdfootnoteanc"
/// href="#sdfootnote1sym">) and the text after the text, in a <div id="sdfootnote1">
/// (sdendnote for an endnote) that starts with a link back to the number. Word writes the
/// number as a link with the note's id in its style (mso-footnote-id:ftn1) and the texts in
/// <div style="mso-element:footnote" id="ftn1">, in a list of them
/// (mso-element:footnote-list); mso-endnote-id, edn1 and endnote for an endnote. Only the
/// texts of the numbers found are taken: no text is lost, a number without its note's text
/// (or without the end of its link) and a note's text without its number stay as they are.
std::vector<PastedNote> takeHtmlNotes(QString& html, PasteMode mode);

/// @brief The KML of text pasted with the notes in their places: each mark of a number the
///        note (in PasteMode::Text its number, and the notes' texts after the text, a paragraph
///        each)
QString withPastedNotes(const QString& kml, const std::vector<PastedNote>& notes, PasteMode mode);

/// @brief The number or bullet a list item of HTML starts with: a list in a list has the
///        circle and then the square of a browser
QString listMarker(const QTextList& list, const QTextBlock& block);

/// @brief The format of a level of Word's list from the number or bullet of an item, and the
///        number (-1 for a bullet): "1." "a)" "iv." or a bullet of Symbol, Wingdings or
///        Courier New
/// @param known The format the level had at an item before, which tells "i." of roman
///        numbers from "i." of letters
std::pair<ListLevel, int> wordListLevelOf(const QString& mark, ListKind kind, int level,
                                          const std::optional<ListLevel>& known);

/// @brief The text of a paragraph read from HTML, with the format of each character
struct PastedText {
    QString text;                          ///< The characters
    std::vector<QTextCharFormat> formats;  ///< One for each character of the text
    std::vector<qsizetype> pageBreaks;     ///< Where Word's page breaks were in the text
    QString wordMark;    ///< The number or bullet of Word's list item (WORD_LIST_MARK)
    int wordList = -1;   ///< Its list (lfo)
    int wordLevel = -1;  ///< Its level, from 0

    /// @brief Add a character with its format
    void append(QChar ch, const QTextCharFormat& format);

    /// @brief Add the characters of @p part, each with @p format
    void append(const QString& part, const QTextCharFormat& format);

    /// @brief Add the characters of @p part with their formats
    void append(const PastedText& part);

    /// @brief The characters [from, to) of the text, with their formats
    [[nodiscard]] PastedText mid(qsizetype from, qsizetype to) const;

    /// @brief Whether a browser shows anything of the text: a character other than a
    ///        space, which HTML leaves out where nothing else shows
    [[nodiscard]] bool shows() const;

    /// @brief Leave out what a browser does not show: the spaces at the start and the end of
    ///        each line, the line break that ends the text, and the no-break spaces that end
    ///        it (Word's and Kalahari's mark of an empty paragraph or last line)
    void trim();

private:
    void keep(const std::vector<bool>& kept);
};

/// @brief The list elements open while PastedKml writes its KML, from the first level, as
///        KmlSerializer writes them
class PastedLists {
public:
    /// @brief Write the start of a list item: the end of the lists and of the item it does
    ///        not go on in, the start of the lists of its levels, and its <li> with
    ///        @p attributes
    void startItem(const ListItem& item, const QString& attributes, QString& kml);

    /// @brief Write the ends of all the lists open
    void closeAll(QString& kml);

private:
    /// @brief A list element open
    struct Open {
        int level = 0;          ///< Its level, from 0
        ListLevel format;       ///< The format of its level
        bool itemOpen = false;  ///< An item of it is open
    };

    void closeLast(QString& kml);
    void closeUntil(const ListItem& item, QString& kml);
    void openLevels(const ListItem& item, QString& kml);

    std::vector<Open> m_open;
    int m_listId = 0;  ///< The list of the items open
};

/// @brief The KML of HTML that Qt has read into a document: its paragraphs and tables, as a
///        paste mode keeps them
class PastedKml {
public:
    /// @param inCell The KML of a cell of a table: only its text, without lines, page breaks
    ///        and tables (a table in it is its rows of text)
    explicit PastedKml(PasteMode mode, bool inCell = false);

    /// @brief Add the paragraphs and tables of a frame, with those of the frames in it
    void addFrame(const QTextFrame& frame);

    /// @brief Add the paragraphs of a cell of a table; a table in it is its rows of text
    /// @param header The cell is in the table's header row, which is bold in the editor
    void addCell(const QTextTableCell& cell, bool header);

    /// @brief The KML; empty without paragraphs and tables
    [[nodiscard]] QString kml() const;

    /// @brief The elements of the KML, without its root element; empty without paragraphs
    ///        and tables
    [[nodiscard]] QString body() const;

private:
    /// @brief An element of the KML: a paragraph, whose text is the next block of
    ///        m_paragraphs, an empty element (a line, a page break), or a table
    struct Item {
        QString element;               ///< Its name
        QString attributes;            ///< Its attributes, each after a space
        bool paragraph = false;        ///< A paragraph, with a block of m_paragraphs
        std::optional<ListItem> list;  ///< A list item: its list, level and number
        QString content;               ///< The KML of a table, written whole
    };

    /// @brief What Word's list has had on each level: its format and the number its next
    ///        item has
    struct WordLevels {
        std::map<int, ListLevel> formats;  ///< By level
        std::map<int, int> next;           ///< By level
    };

    /// @brief The way a part adds a table of its content: whole, or as its rows of text
    using TableAdder = void (PastedKml::*)(const QTextTable&);

    [[nodiscard]] bool keepsStructure() const;
    void addContent(QTextFrame::iterator it, TableAdder addTableOf);
    void addBlock(const QTextBlock& block);
    void addParagraphs(const QTextBlock& block, const QTextBlockFormat& format);
    void addTable(const QTextTable& table);
    [[nodiscard]] QString cellKml(const QTextTableCell& cell, bool header) const;
    static bool firstRowIsHeader(const QTextTable& table);
    static std::vector<double> columnWidthsOf(const QTextTable& table);
    void addTableRows(const QTextTable& table);
    [[nodiscard]] PastedText cellText(const QTextTableCell& cell) const;
    void addPageBreak();
    void addParagraph(const QString& element, const QString& attributes, PastedText text,
                      bool preformatted, const std::optional<ListItem>& list = std::nullopt);
    [[nodiscard]] QString alignmentAttribute(const QTextBlockFormat& format) const;

    std::optional<ListItem> listItemOf(const QTextBlock& block, const PastedText& text);
    ListItem htmlListItem(const QTextList& list);
    ListItem wordListItem(const PastedText& text);
    ListDefinition& definitionOf(int id, std::optional<ListKind> kind);

    [[nodiscard]] PastedText textOf(const QTextBlock& block, bool heading) const;
    [[nodiscard]] QTextCharFormat keptFormat(const QTextCharFormat& source, bool heading) const;

    PasteMode m_mode;
    bool m_inCell = false;       ///< The KML of a cell of a table
    bool m_headerCell = false;   ///< Of a cell of the header row
    QTextDocument m_paragraphs;  ///< The text of the paragraphs, a block for each
    QTextCursor m_cursor;
    int m_paragraphCount = 0;
    std::vector<Item> m_items;
    int m_listCount = 0;                            ///< The lists so far: their ids
    int m_topListId = 0;                            ///< The list of HTML of the first level
    std::map<const QTextList*, int> m_htmlListIds;  ///< The ids of the lists of HTML
    std::map<int, int> m_wordListIds;               ///< The ids of Word's lists, by lfo
    std::map<int, WordLevels> m_wordLevels;         ///< Of Word's lists, by id
    std::map<int, ListDefinition> m_definitions;    ///< The formats of the lists, by id
};

}  // namespace kalahari::editor::clipboard

#endif  // KALAHARI_EDITOR_DETAIL_CLIPBOARD_INTERNAL_H
