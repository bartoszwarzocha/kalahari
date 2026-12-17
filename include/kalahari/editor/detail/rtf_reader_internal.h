// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file rtf_reader_internal.h
/// @brief The reader of RTF the rtf_reader sources share (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_RTF_READER_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_RTF_READER_INTERNAL_H

#include "kalahari/editor/book_import.h"
#include "kalahari/editor/paragraph_format.h"

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringDecoder>
#include <QVariantMap>

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::rtf {

/// @brief The twips of a point: RTF's lengths are in twips
inline constexpr double TWIPS_PER_POINT = 20.0;
/// @brief \sl of single spacing with \slmult1
inline constexpr double SINGLE_LINE = 240.0;
/// @brief The code page of a document without \ansicpg: Windows-1252
inline constexpr int DEFAULT_CODE_PAGE = 1252;
/// @brief The code page of Mac OS Roman (\mac, \fcharset77)
inline constexpr int MAC_ROMAN = 10000;
/// @brief The code page of the OEM United States (\pc, \fcharset255)
inline constexpr int OEM_UNITED_STATES = 437;
/// @brief The bullet of the font Symbol
inline constexpr char16_t SYMBOL_BULLET = 0x00B7;
/// @brief The base of the hexadecimal numbers of RTF (\'hh, the colours)
inline constexpr int HEX_BASE = 16;
/// @brief A whole in percent: \picscalex of a picture in its own size
inline constexpr int PERCENT = 100;

/// @brief Whether @p ch is a digit
inline bool isDigit(char ch) {
    return ch >= '0' && ch <= '9';
}

/// @brief The destinations the reader leaves out with their text (also those without \*)
bool isSkippedDestination(const QByteArray& word);

/// @brief Whether @p word starts a header or a footer of the pages
bool isHeaderOrFooter(const QByteArray& word);

/// @brief Whether @p word starts a part of its own: a destination
bool isDestination(const QByteArray& word);

/// @brief What the text of a group is
enum class Destination {
    Body,              ///< Text of the document, of a note or of an annotation
    Skip,              ///< Left out, with its groups
    Info,              ///< \info: its groups are the properties of the document
    FontTable,         ///< \fonttbl: \fN and the names
    ColorTable,        ///< \colortbl: \red, \green, \blue and ';'
    StyleSheet,        ///< \stylesheet: its groups are the styles
    Style,             ///< One style of the stylesheet: its formatting and its name
    Title,             ///< \info \title
    Author,            ///< \info \author
    Picture,           ///< \pict: the bytes of a picture
    FieldInstruction,  ///< \fldinst: HYPERLINK "address"
    ListText,          ///< \listtext, \pntext: the number or the bullet of a list item
    Attachment,        ///< TextEdit's \NeXTGraphic: the name of the file
    AnnotationAuthor,  ///< Word's \atnauthor
};

/// @brief What the end of a group does
enum class GroupEnd {
    Nothing,           ///< Only the formatting of the group around it comes back
    Note,              ///< A note ends: its number goes into the text
    Annotation,        ///< An annotation ends: its place goes into the text
    Picture,           ///< A picture ends: it goes into the text
    Style,             ///< A style of the stylesheet ends
    Field,             ///< The result of a field ends: no more link, no more linked comment
    FieldInstruction,  ///< The instruction of a field ends
    ListText,          ///< The number of a list item ends
    Attachment,        ///< TextEdit's attachment ends
};

/// @brief The paragraph's formatting while it is written
struct ParagraphState {
    QString style;                     ///< "s<N>"; empty: none
    int outline = 0;                   ///< \outlinelevel + 1; 0: none
    QString align = QStringLiteral("left");  ///< RTF's paragraph is aligned left unless it says
    ParagraphFormat own;               ///< Its indents, spacing and breaks
    std::optional<int> line;           ///< \sl
    bool lineMultiple = false;         ///< \slmult1
    bool inTable = false;              ///< \intbl
    int list = 0;                      ///< \ls: its list; 0: none
    int listLevel = 0;                 ///< \ilvl
};

/// @brief The state of an open group
struct State {
    Destination destination = Destination::Body;  ///< What its text is
    GroupEnd end = GroupEnd::Nothing;             ///< What its end does
    ImportCharFormat format;                      ///< The formatting of its characters
    ParagraphState paragraph;                     ///< The formatting of its paragraph
    int font = -1;          ///< \f: its font of the font table; -1: none
    bool hidden = false;    ///< \v
    int unicodeSkip = 1;    ///< \uc: the characters after \u that stand for it
    QString link;           ///< The address the text links to
    int annotation = -1;    ///< The comment the text is in (a linked comment); -1: none
    QString linkedFootnote; ///< GroupEnd::Field: the id of the footnote of Scrivener after it
};

/// @brief A font of the font table
struct Font {
    QString name;      ///< Its family
    int charset = -1;  ///< \fcharset; -1: none
    int codePage = 0;  ///< \cpg; 0: of the charset
};

/// @brief A place the paragraphs go: the document, a note or an annotation
struct Sink {
    /// @brief Where its paragraphs go
    enum class Target {
        Body,       ///< The document
        Note,       ///< A note
        Annotation  ///< An annotation
    };
    Target target = Target::Body;     ///< Where its paragraphs go
    std::vector<ImportBlock> blocks;  ///< Of a note or an annotation: its paragraphs
    ImportBlock paragraph;            ///< The paragraph being written
    bool endnote = false;             ///< A note of \ftnalt
    bool scrivener = false;           ///< Scrivener's inline note or annotation
    bool marker = false;              ///< Scrivener's group only starts it: a group
                                      ///< \Scrv_..._end ends it
};

/// @brief A picture of \pict: its format, its size and its bytes
struct PictureEntry {
    QString suffix;      ///< "png", "jpg"; empty: a format the program does not read
    int goalWidth = 0;   ///< \picwgoal, twips
    int scale = PERCENT;  ///< \picscalex, percent
    QByteArray hex;      ///< Its bytes as hexadecimal digits
    QByteArray binary;   ///< Its bytes of \bin
};

/// @brief A style of the stylesheet while it is read
struct StyleEntry {
    QString key;            ///< \s: "s<N>"
    QString name;           ///< Its name
    QString basedOn;        ///< \sbasedon: the key of its parent; empty: none
    QString next;           ///< \snext: the key of the style of the next paragraph
    bool paragraph = true;  ///< A style of paragraphs, not of characters or tables
};

/// @brief A cell of a row's definition (\clvmgf ... \cellx)
struct CellDefinition {
    int right = 0;                ///< \cellx: its right edge, twips
    bool merged = false;          ///< \clmrg: a part of the cell before it
    bool verticalFirst = false;   ///< \clvmgf: the first of cells merged down
    bool verticalMerged = false;  ///< \clvmrg: a part of the cell above it
    QString background;           ///< \clcbpat: its color; empty: none
    QString valign;               ///< \clvertalc, \clvertalb: "middle", "bottom"; empty: top
};

/// @brief A row's definition (\trowd)
struct RowDefinition {
    int left = 0;                       ///< \trleft
    bool header = false;                ///< \trhdr: a row of the table's header
    double height = 0.0;                ///< \trrh, in points; 0: as its text
    QString align;                      ///< \trqc, \trqr: "center", "right"; empty: left
    std::vector<CellDefinition> cells;  ///< Its cells
    CellDefinition next;                ///< Of the cell the next \cellx ends
};

/// @brief The reader of one RTF document
class RtfReader {
public:
    /// @brief A reader of @p data, with the folder of its pictures and Scrivener's linked
    ///        notes in @p options
    RtfReader(QByteArray data, RtfReadOptions options);

    /// @brief The document: its paragraphs, styles, lists, notes, annotations and images
    [[nodiscard]] ImportDocument read();

private:
    // Groups and destinations (rtf_reader.cpp)

    State& state() { return m_states.back(); }

    Sink& sink() { return m_sinks.back(); }

    void openGroup();

    void closeGroup();

    void endGroup(const State& ended);

    /// The title, the author of the document or of a comment ends
    void endInformation(Destination ended);

    /// The group starts a destination @p word: what its text is
    void startDestination(const QByteArray& word, bool ignorable);

    /// The tables and the properties of the document
    bool startDocumentPart(const QByteArray& word, State& now);

    /// The parts of the text: notes, annotations, pictures, fields, list items
    bool startTextPart(const QByteArray& word, State& now);

    /// Scrivener's inline notes and annotations: groups with their text, or groups that
    /// start them and groups \Scrv_..._end that end them; its other groups are left out
    void startScrivenerPart(const QByteArray& word);

    void finish();

    // Control words and symbols (rtf_reader_controls.cpp)

    void readControl();

    QByteArray readWord();

    std::optional<int> readParameter();

    void readSymbol(char symbol);

    /// Whether the character stands for the \u before it (and so is left out)
    bool skipUnicodeFallback();

    void readHexByte();

    void handleWord(const QByteArray& word, std::optional<int> parameter);

    /// \u, \uc and \bin, in every destination
    bool handleUnicodeWord(const QByteArray& word, std::optional<int> parameter);

    // The formatting (rtf_reader_formatting.cpp)

    void readFontWord(const QByteArray& word, std::optional<int> parameter);

    void readColorWord(const QByteArray& word, int value);

    /// The words of the whole document: its code page and its default font
    bool handleDocumentWord(const QByteArray& word, std::optional<int> parameter);

    bool handleCharacterWord(const QByteArray& word, std::optional<int> parameter, bool on);
    /// A switch of the characters' formatting (\b, \ul, \plain); false: not one
    bool handleCharacterSwitch(const QByteArray& word, bool on);
    /// A value of the characters' formatting (\f, \fs, \cf); false: not one
    bool handleCharacterValue(const QByteArray& word, int value);

    /// Raised and lowered text, capitals
    bool handlePositionWord(const QByteArray& word, std::optional<int> parameter, bool on);

    bool handleParagraphWord(const QByteArray& word, std::optional<int> parameter, bool on);

    /// The paragraph's words with numbers: its style, outline level, indents and spacing
    bool handleParagraphValue(const QByteArray& word, int value);

    /// The words that write something: breaks, tabs, the characters with names
    void handleTextWord(const QByteArray& word);

    // Text (rtf_reader_text.cpp)

    /// A character of the text between the control words
    void addText(char ch);

    /// A byte of the text, in the code page of its font or of the document
    void addByte(unsigned char byte);

    /// The text of @p byte in @p codePage: the program's own tables, else the system's, else
    /// Latin-1; empty for the first byte of a character of two
    QString textOf(unsigned char byte, int codePage);

    void addCharacter(QChar ch);

    /// A character of a destination other than the text; true: of the text
    bool addToDestination(QChar ch);

    [[nodiscard]] std::vector<int> annotationsNow() const;

    void addTab();

    void addRun(ImportRun::Kind kind, int index = -1);

    // Paragraphs, lists, breaks and sections (rtf_reader_paragraphs.cpp)

    /// The paragraph ends: it goes into the document, a cell, a note or an annotation
    void endParagraph();

    /// The paragraph being written, with its formatting
    ImportBlock finishParagraph(const ParagraphState& paragraph);

    /// The index in the document of the list of @p key (\ls; 0: of a \pntext), whose level
    /// @p level the mark of the list item says, when it is its first item of the level
    int listOf(int key, int level);

    /// Puts @p block in the document, or in the cell or note being read
    void pushBlock(ImportBlock block);

    /// \page or \pagebb: a page break, which first ends the paragraph being read
    void addPageBreak();

    /// A page break after the paragraph that ended: the table before it ends, and two page
    /// breaks in a row stay one
    void pushPageBreak();

    /// \sect: a page break, unless the next section continues on the page (\sbknone)
    void endSection();

    void continueSection();

    // Tables (rtf_reader_tables.cpp)

    /// The rows and cells of a table
    bool handleTableWord(const QByteArray& word, std::optional<int> parameter);
    /// A switch of the definition of a row or of its next cell (\trowd, \clmrg); false: not one
    bool handleDefinitionWord(const QByteArray& word);

    bool handleTableValue(const QByteArray& word, int value);

    void endCell();

    void endRow();

    /// The cells of the row go into the table, with the row's definition
    void finishRow();

    /// The widths of the columns of a row's definition, in twips; empty: equal
    static std::vector<double> columnsOf(const RowDefinition& row);

    /// The table being read goes into the document (a paragraph after it is not in it)
    void flushTable();

    // Notes, annotations and fields (rtf_reader_notes.cpp)

    void startSink(Sink::Target target, bool scrivener);

    /// The group of a note or an annotation ends; Scrivener's group without text only
    /// starts it
    void endNoteGroup();

    /// Scrivener's group \Scrv_..._end: the note or the annotation its group started ends
    void endMarker(Sink::Target target);

    /// The note or the annotation goes into the text
    void endSink();

    void addNote(ImportNote note);

    /// The space or the tab after Word's number of a note (\chftn writes no number)
    static void dropNoteMark(ImportNote& note);

    /// A note or an annotation of Scrivener that its end marker did not end: its text goes
    /// back into the text around it, so that nothing of the text is lost
    void restoreMarker();

    void startFieldResult(const QString& instruction);

    int addLinkedComment(const LinkedNote& note);

    void endField(const State& ended);

    // Pictures (rtf_reader_pictures.cpp)

    void readPictureWord(const QByteArray& word, std::optional<int> parameter);

    void readBinary(int size);

    void endPicture();

    /// TextEdit's attachment: a file beside the text (in an RTFD folder)
    void endAttachment();

    // The stylesheet and the formatting (rtf_reader_styles.cpp)

    bool readStyleWord(const QByteArray& word, std::optional<int> parameter);

    /// The key of a paragraph's style: its own, else the default one (\s0)
    [[nodiscard]] QString styleOf(const QString& key) const;

    void endStyle(const State& ended);

    /// The own formatting of a style, as the book's styles name it
    static QVariantMap propertiesOf(const State& style);

    /// The text keeps only the formatting of its own: without its styles' and without the
    /// font and the size of most of it
    void cleanUpFormatting();

    QByteArray m_data;
    RtfReadOptions m_options;
    qsizetype m_pos = 0;
    bool m_finished = false;    ///< The group of the document ended
    ImportDocument m_document;
    std::vector<State> m_states;
    std::vector<Sink> m_sinks;
    int m_tooDeep = 0;          ///< The groups deeper than MAX_DEPTH that are open
    bool m_ignorable = false;   ///< After \*: the destination may be left out
    int m_unicodeLeft = 0;      ///< The characters after \u that stand for it

    int m_codePage = DEFAULT_CODE_PAGE;
    int m_defaultFont = -1;
    QHash<int, Font> m_fonts;
    int m_font = -1;            ///< The font of the font table being read
    QString m_fontName;
    QHash<int, QString> m_colors;
    int m_colorIndex = 0;
    int m_red = -1;
    int m_green = -1;
    int m_blue = -1;
    std::map<int, QStringDecoder> m_decoders;

    std::vector<ImportStyle> m_styles;
    QSet<QString> m_styleNames;
    QHash<QString, int> m_used;  ///< The paragraphs of each style
    StyleEntry m_style;

    QString m_info;              ///< Of the title, the author, a comment's author
    QString m_annotationAuthor;
    QString m_text;              ///< Of a field's instruction, a list item's mark, an attachment
    QString m_fieldInstruction;
    QString m_listText;          ///< The mark of the list item being written
    bool m_hasListText = false;
    QHash<int, int> m_lists;     ///< \ls: the index of its list in the document
    QSet<qint64> m_listLevels;   ///< The levels of the lists whose format is known
    PictureEntry m_picture;
    int m_attachmentWidth = 0;
    bool m_afterAttachment = false;
    bool m_sectionBreak = false;  ///< The last block is the page break of a \sect

    RowDefinition m_row;
    ImportCell m_cell;                  ///< The cell being written
    std::vector<ImportCell> m_rowCells; ///< The cells of the row being written
    std::shared_ptr<ImportTable> m_table;
    std::map<size_t, std::pair<size_t, size_t>> m_verticalStarts;  ///< Column: the row and
                                                                    ///< the cell merged down
};

}  // namespace kalahari::editor::rtf

#endif  // KALAHARI_EDITOR_DETAIL_RTF_READER_INTERNAL_H
