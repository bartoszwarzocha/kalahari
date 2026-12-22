// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kml_document_model.h
/// @brief KML reader: the paragraphs of a chapter with their text and formatting
///
/// KmlDocumentModel reads KML into paragraphs: plain text, format runs (formatting,
/// metadata and annotations as QTextCharFormat), alignment, style, the paragraph's own
/// formatting, its place in a list and its cell in a table, the tables, and the objects
/// between the paragraphs (a horizontal line, the scene and page breaks). BookEditor builds
/// its
/// QTextDocument from it, both when loading a chapter and when pasting Kalahari content.

#ifndef KALAHARI_EDITOR_KML_DOCUMENT_MODEL_H
#define KALAHARI_EDITOR_KML_DOCUMENT_MODEL_H

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QHash>
#include <QSet>
#include <QString>
#include <QTextCharFormat>

#include <optional>
#include <utility>
#include <variant>
#include <vector>

class QXmlStreamAttributes;
class QXmlStreamReader;

namespace kalahari::editor {

/// @brief KML reader: the paragraphs of a chapter with their text and formatting
///
/// Usage:
/// @code
/// KmlDocumentModel content;
/// content.loadKml(kmlString);
/// for (size_t i = 0; i < content.paragraphCount(); ++i) {
///     QString text = content.paragraphText(i);
///     const std::vector<FormatRun>& formats = content.paragraphFormats(i);
///     Qt::Alignment alignment = content.paragraphAlignment(i);
///     QString style = content.paragraphStyle(i);       // empty: Normal
///     TextObject object = content.paragraphObject(i);  // None: a paragraph of text
/// }
/// @endcode
class KmlDocumentModel {
public:
    // =========================================================================
    // Document Loading
    // =========================================================================

    /// @brief Read KML, replacing the previous content
    /// @param kml KML markup string (a fragment without a root element gets one)
    /// @return false if the KML is not well-formed; the paragraphs read before the error
    ///         are kept
    bool loadKml(const QString& kml);

    /// @brief Clear document
    void clear();

    /// @brief Check if document is empty
    /// @return true if no paragraphs
    [[nodiscard]] bool isEmpty() const;

    // =========================================================================
    // Paragraph Access
    // =========================================================================

    /// @brief Get paragraph count
    /// @return Number of paragraphs
    [[nodiscard]] size_t paragraphCount() const;

    /// @brief Get plain text of paragraph
    /// @param index Paragraph index (0-based)
    /// @return Plain text content
    [[nodiscard]] QString paragraphText(size_t index) const;

    /// @brief Get format runs for paragraph
    /// @param index Paragraph index (0-based)
    /// @return Vector of format runs
    [[nodiscard]] const std::vector<FormatRun>& paragraphFormats(size_t index) const;

    /// @brief Get the paragraph's own alignment
    /// @param index Paragraph index (0-based)
    /// @return The alignment its align attribute sets; none without one (it is shown with
    ///         DEFAULT_PARAGRAPH_ALIGNMENT) or if index is out of range
    [[nodiscard]] Qt::Alignment paragraphAlignment(size_t index) const;

    /// @brief The paragraph's style: <h1>-<h3> are the headings, <p style="..."> names one
    /// @param index Paragraph index (0-based)
    /// @return The id of its style; empty for Normal (a <p> without one), an object, or if
    ///         index is out of range
    [[nodiscard]] QString paragraphStyle(size_t index) const;

    /// @brief The object the paragraph is: <hr/>, <scene-break/> or <page-break/>
    /// @param index Paragraph index (0-based)
    /// @return The object; None for a paragraph of text or if index is out of range
    [[nodiscard]] TextObject paragraphObject(size_t index) const;

    /// @brief What a scene break says of the scene after it: its attributes (title,
    ///        description...; sceneBreakAttributeNames())
    /// @param index Paragraph index (0-based)
    /// @return None for a break without them, any other paragraph, or if index is out of range
    [[nodiscard]] SceneBreakAttributes paragraphSceneAttributes(size_t index) const;

    /// @brief The paragraph's own formatting: indents, spacing, line spacing, breaks
    /// @param index Paragraph index (0-based)
    /// @return The parts its attributes set; none if index is out of range
    [[nodiscard]] ParagraphFormat paragraphOwnFormat(size_t index) const;

    /// @brief Whether the paragraph is a caption above its image (caption="above")
    /// @param index Paragraph index (0-based)
    [[nodiscard]] bool paragraphCaptionAbove(size_t index) const;

    /// @brief The paragraph's place in a list: an item of <ol> or <ul>
    /// @param index Paragraph index (0-based)
    /// @return The item, its list numbered from 1 in the order of the lists of the KML
    ///         (a list with continue="true" has the number of the list before it); nothing
    ///         for a paragraph outside a list or if index is out of range
    [[nodiscard]] std::optional<ListItem> paragraphList(size_t index) const;

    /// @brief The annotations on the place where the paragraph starts
    /// @param index Paragraph index (0-based)
    /// @return Annotations on a place (the annotations inside the paragraph are in its
    ///         format runs); none if index is out of range
    [[nodiscard]] AnnotationList paragraphStartAnnotations(size_t index) const;

    /// @brief The cell of a table the paragraph is in: a paragraph of <td> or <th>
    /// @param index Paragraph index (0-based)
    /// @return Its cell; nothing for a paragraph outside a table or if index is out of range
    ///
    /// The paragraphs of a table follow one another, row by row and each row from left to
    /// right, as in the document. A cell without paragraphs (one under a cell spanning more
    /// rows or columns) has none here.
    [[nodiscard]] std::optional<TableCellPlace> paragraphCell(size_t index) const;

    // =========================================================================
    // Tables
    // =========================================================================

    /// @brief The number of tables, in the order of the KML
    [[nodiscard]] size_t tableCount() const;

    /// @brief The shape of a table: its rows, columns, their widths, header and spans
    /// @param index Table index (0-based), as paragraphCell() gives it
    /// @return Its shape; an empty one if index is out of range
    [[nodiscard]] TableShape table(size_t index) const;

    // =========================================================================
    // Tab guides
    // =========================================================================

    /// @brief The tab guides of the text (<tab-guides>; tab_guides.h): millimetres from the
    ///        left edge of the text, as normalizedTabGuides() keeps them; none without them
    [[nodiscard]] const std::vector<double>& tabGuides() const { return m_tabGuides; }

    // =========================================================================
    // Annotations of a chapter
    // =========================================================================

    /// @brief The annotations of a chapter's KML, without reading its paragraphs
    ///
    /// They come from the <annotations> section before the paragraphs, in its order: the
    /// order of their anchors in the text. An annotation without an id or with an unknown
    /// kind is left out, and so is a repeated id.
    /// @param kml KML markup string
    static AnnotationList readAnnotations(const QString& kml);

private:
    /// @brief Internal paragraph storage
    struct Paragraph {
        QString text;                           ///< Plain text content
        std::vector<FormatRun> formats;         ///< Format runs within paragraph, in text order
        Qt::Alignment alignment;                ///< Own alignment (none: the default)
        AnnotationList startAnnotations;        ///< Annotations on the paragraph's start
        QString style;                          ///< Id of its style (empty: Normal)
        TextObject object = TextObject::None;   ///< The object it is (None: text)
        SceneBreakAttributes sceneAttributes;   ///< Of a scene break: what it says of its scene
        ParagraphFormat format;                 ///< Its own formatting
        std::optional<ListItem> list;           ///< Its place in a list
        std::optional<TableCellPlace> cell;     ///< Its cell in a table
        bool captionAbove = false;              ///< A caption above its image
    };

    /// @brief The table being read: its shape, its rows so far, and the columns taken in
    ///        the next rows by cells spanning more than one row
    struct TableReading {
        int index = 0;
        TableShape shape;
        std::vector<int> takenUntil;  ///< For each column, the first row it is free in
        std::vector<double> widths;   ///< The widths of its <col> elements, in any unit
        bool knownWidths = true;      ///< Each of them with a width
        bool headerCells = false;     ///< The row read has header cells
        bool dataCells = false;       ///< The row read has data cells
    };

    /// @brief The list being read: its number, and the formats of its levels read so far
    struct ListReading {
        int id = 0;
        ListDefinition definition;
        /// The paragraphs of the list's element, each with the levels known when it was read
        std::vector<std::pair<size_t, unsigned>> items;
        unsigned knownLevels = 0;  ///< Bit of each level whose element was read
    };

    // The text's level is read without recursion: the elements open around the place read
    // are on a stack, and the innermost of them reads on, up to an element inside it, which
    // opens on top of it, or up to its end, which closes it

    /// @brief The root element: the text's level
    struct RootElement {};

    /// @brief An element of a list's level (<ol>, <ul>): the list's own, of the level 0, or
    ///        one of a deeper level inside it
    struct ListElement {
        int level = 0;  ///< Its level in the list
    };

    /// @brief An item <li> of a list's level
    struct ItemElement {
        ListItem place;           ///< Its place in its list
        Paragraph paragraph;      ///< Its text read since its start or the last block in it
        bool afterBlock = false;  ///< A paragraph, a list or a table in it was read
    };

    /// @brief An element of the rows of the table: the table's own <table>, or a group of
    ///        its rows (<colgroup>, <thead>, <tbody>, <tfoot>)
    struct RowsElement {
        bool table = false;  ///< The table's own element: its end ends the table
    };

    /// @brief A row <tr> of the table
    struct RowElement {
        int row = 0;     ///< Its index in the table
        int column = 0;  ///< The first column its next cell may go in
    };

    /// @brief A cell (<td>, <th>) of the table: its paragraphs and lists; text outside a
    ///        paragraph is a paragraph of its own
    struct CellElement {
        QString tag;                ///< Its element, whose end ends its text
        TableCellPlace place;       ///< Its place in the table
        size_t firstParagraph = 0;  ///< Its first paragraph
    };

    /// @brief An element of a table inside a cell (<table>, <tr>, <thead>, <tbody>,
    ///        <tfoot>): the paragraphs of its cells are the cell's
    struct InnerTableElement {};

    /// @brief A cell of a table inside a cell: its text is read as the cell's
    struct InnerCellElement {
        QString tag;  ///< Its element, whose end ends its text
    };

    /// @brief An element of the text's level open while the text is read
    using BlockElement = std::variant<RootElement, ListElement, ItemElement, RowsElement,
                                      RowElement, CellElement, InnerTableElement,
                                      InnerCellElement>;

    /// @brief The text being read: the elements open, the outermost first, with the lists
    ///        and the table they are in
    struct TextReading {
        std::vector<BlockElement> open;  ///< The elements open, the innermost last
        std::vector<ListReading> lists;  ///< The lists open, the innermost last
        TableReading table;              ///< The table open (one inside its cell is not a
                                         ///< table of its own)
        bool inCell = false;             ///< A cell of the table is open
    };

    /// @brief What the innermost element open read up to: an element inside it, its end, or
    ///        (empty) a part of it read whole, after which it reads on
    struct BlockStep {
        std::optional<BlockElement> inner;  ///< The element that opens inside it
        bool ended = false;                 ///< Its end: it is read whole

        /// @brief An element inside it, which opens on top of it
        static BlockStep into(BlockElement block) {
            BlockStep step;
            step.inner = std::move(block);
            return step;
        }

        /// @brief Its end: it closes
        static BlockStep end() {
            BlockStep step;
            step.ended = true;
            return step;
        }
    };

    /// @brief An element of a paragraph's inline content open while it is read
    struct InlineElement {
        QString tag;             ///< The element, whose end ends it
        QTextCharFormat format;  ///< The format of its text
        /// Of an anchor: the annotation on its text
        std::optional<Annotation> anchored = std::nullopt;
        qsizetype start = 0;  ///< Of an anchor: where its text starts in the paragraph
    };

    /// @brief Whether an element at the top level of KML is a paragraph or an object
    static bool isBlockElement(QStringView tag);

    /// @brief Whether an element is a list: <ol> or <ul>
    static bool isListElement(QStringView tag);

    /// @brief Read the text's level: the elements of the root element
    /// @param reader XML reader positioned at the root element's start; on return it is
    ///               positioned at its end element
    void parseText(QXmlStreamReader& reader);

    /// @brief Skip the text between the elements of a block (the indentation of KML): the
    ///        reader stops on the start of the next element in it, or on its end
    /// @return Whether it stopped on the start of an element
    static bool toNextElement(QXmlStreamReader& reader);

    /// @brief Read the end of a block: the reader goes on after its end element (at the end
    ///        of the document it stays)
    static void readEnd(QXmlStreamReader& reader);

    /// @brief Skip an element a block does not hold, with its end
    static void skipElement(QXmlStreamReader& reader);

    /// @brief Read on in the text's level: an object, a paragraph and a section are read
    ///        whole, a list and a table open (an unknown element is skipped)
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, const RootElement& root);

    /// @brief Read on in a list's level: its items, and the lists of a deeper level without
    ///        an item of their own, open; other elements are skipped
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, const ListElement& element);

    /// @brief Read on in a list item: its text, up to a paragraph, a list or a table in it;
    ///        after it, the item's text goes on in a paragraph of its level without a number
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, ItemElement& item);

    /// @brief Read on in an element of the table's rows: its rows and groups of rows open,
    ///        a column gives its width
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, const RowsElement& rows);

    /// @brief Read on in a row of the table: its cells open
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, RowElement& row);

    /// @brief Read on in a cell of the table: its text, up to a paragraph, a list or a
    ///        table in it
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, const CellElement& cell);

    /// @brief Read on in an element of a table inside a cell: its cells and the elements of
    ///        its rows open
    static BlockStep readIn(QXmlStreamReader& reader, TextReading& text,
                            const InnerTableElement& element);

    /// @brief Read on in a cell of a table inside a cell: its text, up to a paragraph, a list
    ///        or a table in it
    BlockStep readIn(QXmlStreamReader& reader, TextReading& text, const InnerCellElement& cell);

    /// @brief Add a block of a horizontal line or a break, without content (a scene break
    ///        with what it says of its scene)
    void appendObjectBlock(QXmlStreamReader& reader, TextObject object);

    /// @brief Read a section of the text that is not a paragraph: <annotations> or
    ///        <tab-guides>
    /// @param reader XML reader positioned at the section's start element; on return it is
    ///               positioned at its end element
    /// @return Whether @p tag is such a section (else the reader has not moved)
    bool parseSection(QStringView tag, QXmlStreamReader& reader);

    /// @brief Read the <tab-guides> section: a <guide at="..."/> for each guide
    /// @param reader XML reader positioned at the section's start element; on return it is
    ///               positioned at its end element
    void parseTabGuides(QXmlStreamReader& reader);

    /// @brief Read the <annotations> section: the annotations the anchors refer to
    /// @param reader XML reader positioned at the section's start element; on return it is
    ///               positioned at its end element
    void parseAnnotations(QXmlStreamReader& reader);

    /// @brief Parse a paragraph element: <p>, <paragraph> or a heading <h1>-<h3>
    /// @param reader XML reader positioned at the paragraph's start element; on return it
    ///               is positioned after the matching end element
    /// @param para Output paragraph structure
    void parseParagraphElement(QXmlStreamReader& reader, Paragraph& para);

    /// @brief Read the attributes of a paragraph element: its style, alignment and own
    ///        formatting
    static void readParagraphAttributes(QXmlStreamReader& reader, Paragraph& para);

    /// @brief Open a list (<ol>, <ul>) outside a list: it goes on with the number of the one
    ///        before it, or gets a new one
    /// @param reader XML reader positioned at the list's start element; on return it is
    ///               positioned after it
    ListElement openList(QXmlStreamReader& reader, TextReading& text);

    /// @brief Open an element of a list's level: the format of the level
    static ListElement openListLevel(QXmlStreamReader& reader, ListReading& list, int level);

    /// @brief Open an item <li> of a list's level: its place, and the attributes of its
    ///        paragraph
    static ItemElement openItem(QXmlStreamReader& reader, const ListReading& list, int level);

    /// @brief Read a paragraph, a list or a table inside a list item: a first paragraph is the
    ///        item's own text when it has none, else the item's text before it ends
    BlockStep readBlockInItem(QXmlStreamReader& reader, TextReading& text, ItemElement& item);

    /// @brief Read a paragraph, a list or a table @p tag inside a list item at @p place, after
    ///        the item's own text
    BlockStep readBlockAfterItemText(QXmlStreamReader& reader, TextReading& text,
                                     const ListItem& place, const QString& tag);

    /// @brief End the list open: the items read before the element of a deeper level take
    ///        its format, and the next list may go on with its number
    void endList(TextReading& text);

    /// @brief Parse a paragraph inside a list item into @p para, which keeps its place in
    ///        the list
    void parseItemParagraph(QXmlStreamReader& reader, Paragraph&& para, const QString& tag,
                            ListReading& list);

    /// @brief Add a paragraph of a list's element
    void appendListParagraph(Paragraph&& para, ListReading& list);

    /// @brief Remove the indentation at the end of a paragraph's text before a list or a
    ///        paragraph inside its element: white space with a line end, which indented KML
    ///        puts there
    static void trimIndentation(Paragraph& para);

    /// @brief Remove the indentation at the start of a paragraph's text after a list or a
    ///        paragraph inside its element: white space with a line end
    static void trimLeadingIndentation(Paragraph& para);

    /// @brief Open a table: <table> with <col>, <tr>, and <th> and <td> cells; a table
    ///        inside a cell gives the paragraphs of its cells to the cell
    /// @param reader XML reader positioned at the table's start element; on return it is
    ///               positioned after it
    BlockElement openTable(QXmlStreamReader& reader, TextReading& text);

    /// @brief End the table open: a table without cells is nothing
    void endTable(TextReading& text);

    /// @brief Open a row <tr> of a table: its properties
    static RowElement openRow(QXmlStreamReader& reader, TableReading& table);

    /// @brief End a row: the first rows of header cells only are the table's header, with a
    ///        row the cells of the header span whole
    static void endRow(TableReading& table, int row);

    /// @brief Open a cell (<td>, <th>) of a row: its place, spans and properties
    CellElement openCell(QXmlStreamReader& reader, TextReading& text, RowElement& row);

    /// @brief Read the text of a cell outside a paragraph (between its paragraphs: the
    ///        indentation of KML), up to a paragraph, a list or a table in it
    /// @return Whether it read up to the cell's end
    bool readCellText(QXmlStreamReader& reader, const QString& tag);

    /// @brief Read a paragraph, a list or a table inside a cell, after its text before it
    BlockStep readBlockInCell(QXmlStreamReader& reader, TextReading& text);

    /// @brief End a cell of the table: its paragraphs are in it, and an empty cell has an
    ///        empty paragraph
    void endCell(TextReading& text, const CellElement& cell);

    /// @brief Parse inline content, with the elements open in it on a stack
    /// @param reader XML reader positioned at content
    /// @param para Output paragraph: its text and format runs (accumulated)
    /// @param format The format of its text
    /// @param endTag Tag name to stop at
    /// @param stopAtBlocks Stop at a paragraph or list element (in a list item), without
    ///        reading it
    /// @return false when it stopped at a paragraph or list element, else true
    bool parseInlineContent(QXmlStreamReader& reader,
                            Paragraph& para,
                            const QTextCharFormat& format,
                            const QString& endTag,
                            bool stopAtBlocks = false);

    /// @brief End an element of inline content at its end or at the end of the document:
    ///        the reader goes past its end element; the annotation of an anchor without
    ///        text is on its place
    void endInlineElement(QXmlStreamReader& reader, Paragraph& para,
                          const InlineElement& element);

    /// @brief Whether an element ends the inline content of a list item: a paragraph, a
    ///        heading, a list or a table in it (not an object of the text's level)
    static bool isBlockInItem(QStringView tag);

    /// @brief Parse an element of inline content: a note, an element that formats its text,
    ///        an anchor of an annotation or an object of the line
    /// @param reader XML reader positioned at the element's start; on return it is
    ///               positioned after its end, or after its start when it has text to read
    /// @return The element, when its text is to be read in it
    std::optional<InlineElement> parseInlineElement(QXmlStreamReader& reader, Paragraph& para,
                                                    const QTextCharFormat& format);

    /// @brief Parse a note: its number in the format of its place, its text inside it; one
    ///        without an id, or with the id of a note read before, gets one of its own
    /// @return The old footnote on a range of the text, whose text is read in it
    std::optional<InlineElement> parseNote(QXmlStreamReader& reader, Paragraph& para,
                                           const QTextCharFormat& format, const QString& tag);

    /// @brief Open an anchor of an annotation: the annotation is on the text inside the
    ///        anchor; the text of an anchor of an unknown annotation stays plain
    InlineElement openAnchor(QXmlStreamReader& reader, const Paragraph& para,
                             const QTextCharFormat& format) const;

    /// @brief Parse an object of the line (an image, a line break, a field) or an unknown
    ///        element, which is skipped
    void parseInlineObject(QXmlStreamReader& reader, Paragraph& para,
                           const QTextCharFormat& format, const QString& tag);

    /// @brief The format of a field of the line in the format of its place: a caption's
    ///        number (one without a label is nothing, one without an id gets one, which
    ///        cross-references cannot name yet), a cross-reference to a caption (one without
    ///        a target is nothing) or a field of the book, the page, the words or the date
    ///        (one of a type the program does not know is nothing)
    std::optional<QTextCharFormat> fieldFormatOf(const QString& tag,
                                                 const QXmlStreamAttributes& attrs,
                                                 QTextCharFormat format);

    /// @brief Anchor an annotation to the place after the paragraph's text read so far
    ///
    /// It goes on the last character read, or on the paragraph's start.
    static void anchorAfterText(Paragraph& para, const Annotation& annotation);

    /// @brief Append text read in a format to a paragraph: a format run when the format
    ///        has any property
    static void appendText(Paragraph& para, const QString& source, const QTextCharFormat& format);

    /// @brief Append an image read in a format to a paragraph: its character, with a format
    ///        run of the format and the image's properties
    static void appendImage(Paragraph& para, const ImageProperties& image,
                            const QTextCharFormat& format);

    /// @brief Append an object of the line read in a format to a paragraph (a field): its
    ///        character, with a format run of the format, which has the object's properties
    static void appendObject(Paragraph& para, const QTextCharFormat& format);

    std::vector<Paragraph> m_paragraphs;    ///< All paragraphs
    std::vector<TableShape> m_tables;       ///< The tables, in the order of the KML
    std::vector<double> m_tabGuides;        ///< The tab guides, millimetres
    int m_lastListId = 0;                   ///< The number of the last list read
    ListDefinition m_lastListDefinition;    ///< The formats of its levels at its end
    QHash<QString, Annotation> m_annotations;  ///< The annotations of the section, by id
    QSet<QString> m_anchoredIds;            ///< Ids of the annotations anchored in the text
    QSet<QString> m_captionIds;             ///< Ids of the caption numbers read
    QSet<QString> m_noteIds;                ///< Ids of the notes read

    static const std::vector<FormatRun> s_emptyFormats;  ///< Empty format vector
};

} // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_KML_DOCUMENT_MODEL_H
