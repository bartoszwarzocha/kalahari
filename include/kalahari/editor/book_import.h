// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import.h
/// @brief Import of a Word document (DOCX), Markdown and plain text into a book
///
/// A reader reads the file into an ImportDocument: its paragraphs with their styles, headings,
/// lists, tables, images, notes and comments, as the file has them. splitDocument() divides it
/// into the texts and parts of the book (ImportPiece), at its headings, its page breaks or not
/// at all, and importKml() writes the KML of a text: the file's styles as the book's styles the
/// writer chose, as much of the file's own formatting as the writer keeps, with the cleanups of
/// the text (ImportCleanup). docs/kml_format.md says what each element of a file becomes.
///
/// The import is the reverse of the export (book_export.h): a file the program exported comes
/// back with its parts, texts, styles, notes and comments.

#ifndef KALAHARI_EDITOR_BOOK_IMPORT_H
#define KALAHARI_EDITOR_BOOK_IMPORT_H

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/auto_correct.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace kalahari::editor {

// =============================================================================
// Encodings of plain text
// =============================================================================

/// @brief The encodings a plain text or Markdown file is read in
enum class TextEncoding {
    Utf8,         ///< UTF-8 (also with a byte order mark)
    Utf16,        ///< UTF-16, little or big endian (the byte order mark tells; without one,
                  ///< the places of the zero bytes)
    Windows1250,  ///< Windows-1250, Central European
    Iso8859_2,    ///< ISO 8859-2, Latin-2
};

/// @brief The encoding of a file's bytes: its byte order mark, else UTF-16 when every other
///        byte is zero, UTF-8 when the bytes are valid UTF-8, else the one of the two 8-bit
///        encodings whose letters the bytes are (Windows-1250 when both fit)
TextEncoding detectTextEncoding(const QByteArray& data);

/// @brief The text of a file's bytes in @p encoding, without its byte order mark, its line
///        ends (CR LF, CR) as '\n'
QString decodeText(const QByteArray& data, TextEncoding encoding);

/// @brief The character of @p byte in Windows code page @p codePage: of 1250 (Central European)
///        and 1252 (Western); nullopt for another code page (ASCII is ASCII in every one)
std::optional<QChar> windowsCharacter(unsigned char byte, int codePage);

// =============================================================================
// The document read from a file
// =============================================================================

/// @brief The formatting of a run of text in the file
struct ImportCharFormat {
    bool bold = false;         ///< Bold
    bool italic = false;       ///< Italic
    bool underline = false;    ///< Underlined
    bool strike = false;       ///< Struck through
    bool subscript = false;    ///< Lowered (subscript)
    bool superscript = false;  ///< Raised (superscript)
    QString font;              ///< Its own font family; empty: none
    double size = 0.0;         ///< Its own size in points; 0: none
    QString color;             ///< #rrggbb; empty: none (black, automatic)
    QString background;        ///< #rrggbb; empty: none
    QString caps;              ///< "small", "all"; empty: none
    double spacing = 0.0;      ///< Letter spacing in points

    /// @brief Whether it has bold, italic, underline, strikethrough or a raised or lowered
    ///        position
    [[nodiscard]] bool hasEmphasis() const {
        return bold || italic || underline || strike || subscript || superscript;
    }

    bool operator==(const ImportCharFormat&) const = default;
};

/// @brief Whether a run of the file is in a tracked change
enum class ImportRevision {
    None,      ///< Not in a change
    Inserted,  ///< Inserted: in the text when the changes are accepted
    Deleted,   ///< Deleted: in the text when the changes are rejected
};

/// @brief A run of a paragraph: text in one format, or one object of the line
struct ImportRun {
    /// @brief What the run is
    enum class Kind {
        Text,           ///< Characters (text)
        LineBreak,      ///< A line break in the paragraph
        Tab,            ///< A tab
        Note,           ///< The number of a footnote or an endnote (index: in notes)
        Image,          ///< An image (index: in images)
        Field,          ///< A field of KML (text: its type, "page"; field: its format)
        CaptionNumber,  ///< The number of a caption (text: its label, "Figure")
        Annotation,     ///< The place of an annotation on no text (index: in annotations)
    };

    Kind kind = Kind::Text;  ///< What it is
    /// @brief Its characters; Kind::Field: the field's type; Kind::CaptionNumber: the label
    QString text;
    QString field;  ///< Kind::Field: its format; empty: the first of its type
    ImportCharFormat format;  ///< Its formatting
    QString link;   ///< The address of its link (a page or an e-mail address); empty: none
    int index = -1;  ///< Kind::Note, Image, Annotation: its place in its list; -1: none
    std::vector<int> annotations;  ///< The annotations whose fragment it is in
    ImportRevision revision = ImportRevision::None;  ///< The tracked change it is in
};

struct ImportTable;

/// @brief A block of the document: a paragraph, a line, a break or a table
struct ImportBlock {
    /// @brief What the block is
    enum class Kind {
        Paragraph,       ///< A paragraph (a heading, a list item)
        HorizontalLine,  ///< A horizontal line
        SceneBreak,      ///< A scene break
        PageBreak,       ///< A page break
        Table,           ///< A table (table)
    };

    Kind kind = Kind::Paragraph;  ///< What it is
    QString style;         ///< The key of its style (ImportDocument::styles); empty: the default
    int headingLevel = 0;  ///< 1 to 9: a heading of this level in the file; 0: none
    QString align;         ///< "left", "center", "right", "justify"; empty: its style's
    ParagraphFormat own;   ///< Its own formatting (ImportFormatting::All)
    std::vector<ImportRun> runs;  ///< Kind::Paragraph: its runs, in order

    int list = -1;         ///< A list item: its list (ImportDocument::lists); -1: none
    int listLevel = 0;     ///< 0 to LIST_LEVELS - 1
    bool numbered = true;  ///< The item shows its number or bullet
    std::optional<int> value;  ///< The item's own number

    bool startsText = false;  ///< A text starts here (SplitMode::Marks)
    ImportRevision revision = ImportRevision::None;  ///< Of its paragraph's end: an inserted
                                                     ///< or deleted paragraph
    std::shared_ptr<ImportTable> table;  ///< Kind::Table
};

/// @brief A cell of a table
struct ImportCell {
    int columnSpan = 1;               ///< The columns it spans
    int rowSpan = 1;                  ///< The rows it spans
    QString background;               ///< #rrggbb; empty: none
    QString valign;                   ///< "middle", "bottom"; empty: top
    std::vector<ImportBlock> blocks;  ///< Its paragraphs
};

/// @brief A row of a table
struct ImportRow {
    std::vector<ImportCell> cells;  ///< Without the places that cells above span into
    bool header = false;  ///< A header row (repeated at the top of each page)
    double height = 0.0;  ///< Its least height in points; 0: as high as its text
};

/// @brief A table
struct ImportTable {
    std::vector<double> columns;  ///< The widths of its columns, in any unit; empty: equal
    std::vector<ImportRow> rows;  ///< Its rows, from the top
    QString align;                ///< "center", "right"; empty: left
};

/// @brief A paragraph style of the file
struct ImportStyle {
    QString key;           ///< The file's id of it (Word's styleId; "heading_1" in Markdown)
    QString name;          ///< Its name in the file ("heading 1", "Tytuł rozdziału")
    QString basedOn;       ///< The key of its base style; empty: none
    QString next;          ///< The key of the style after it (Word's w:next); empty: the same
    int headingLevel = 0;  ///< 1 to 9: a heading of this level; 0: none
    int paragraphs = 0;    ///< The paragraphs of the text in it
    QVariantMap properties;  ///< Its own formatting, as the book's styles name it (fontFamily,
                             ///< fontSize, bold, italic, underline, alignment, firstLineIndent,
                             ///< leftMargin, rightMargin, spaceBefore, spaceAfter, lineHeight,
                             ///< keepWithNext, keepTogether, pageBreakBefore, widowControl;
                             ///< lengths in points): a new style of the book made of it has them
};

/// @brief A footnote or an endnote
struct ImportNote {
    bool endnote = false;                 ///< An endnote; false: a footnote
    std::vector<ImportBlock> paragraphs;  ///< Its paragraphs
};

/// @brief An image of the document
struct ImportImage {
    QByteArray data;   ///< The bytes of its file; empty: missing (missing) or to download (web)
    QString fileName;  ///< A name for its file in the book ("map.png"), with its extension
    QString address;   ///< Where the file named it (a path, an Internet address)
    ImageProperties look;  ///< Its size, crop, turn, text; without a source
    bool missing = false;  ///< The file names a file that cannot be read
    bool web = false;      ///< The file is on the Internet (address): not downloaded
};

/// @brief An annotation (a comment of Word)
struct ImportAnnotation {
    AnnotationKind kind = AnnotationKind::Comment;  ///< Its kind (a comment, a question, ...)
    QString author;                                 ///< Who wrote it; empty: unknown
    QDateTime created;                              ///< When it was written; invalid: unknown
    bool done = false;                              ///< It is marked as done
    QString text;                                   ///< Its text
};

/// @brief What the import leaves out of a file
enum class ImportOmission {
    TextBox,          ///< A text box: its text goes after its paragraph
    Shape,            ///< A drawing of shapes
    Chart,            ///< A chart
    Equation,         ///< An equation
    Object,           ///< An embedded object (a spreadsheet, a picture of a program)
    HeaderFooter,     ///< The headers and footers of the pages
    TableOfContents,  ///< Word's table of contents (the book has its own)
    Image,            ///< An image the program cannot read (EMF, WMF, TIFF)
    Html,             ///< Markdown: HTML other than <u>, <sup>, <sub> and <br>
};

/// @brief A document read from a file
struct ImportDocument {
    QString title;              ///< Of its properties (Word's, the YAML header of Markdown)
    QString author;             ///< Of its properties, like the title
    QString language;           ///< Its language code ("pl")
    bool fromKalahari = false;  ///< The program exported it

    std::vector<ImportBlock> blocks;    ///< Its blocks, in order
    std::vector<ImportStyle> styles;    ///< Its paragraph styles
    std::vector<ListDefinition> lists;  ///< Its lists (ImportBlock::list)
    std::vector<ImportNote> notes;      ///< Its footnotes and endnotes (ImportRun::index)
    std::vector<ImportImage> images;    ///< Its images (ImportRun::index)
    /// @brief Its annotations (ImportRun::index, ImportRun::annotations)
    std::vector<ImportAnnotation> annotations;
    int trackedChanges = 0;  ///< The tracked changes of the file
    QMap<ImportOmission, int> omissions;  ///< What was left out, how many times

    /// @brief Its style with @p key, or nullptr
    [[nodiscard]] const ImportStyle* style(const QString& key) const;

    /// @brief The level of the heading of a paragraph: its own, else of its style; 0: none
    [[nodiscard]] int headingLevelOf(const ImportBlock& block) const;
};

// A list of documents (the snapshots of a text, the binder of Scrivener) grows by moving them:
// with a member that may throw when it is moved, such as std::map of MSVC, it copies them all
static_assert(std::is_nothrow_move_constructible_v<ImportDocument>);

/// @brief The document with its tracked changes accepted (the inserted text stays, the deleted
///        goes) or rejected (the reverse); its paragraphs of no other text in a deleted
///        paragraph go with it
ImportDocument withChangesResolved(const ImportDocument& document, bool reject);

/// @brief Where the notes, images, annotations and lists of a document go when it is added
///        after another one: after those of the other document
struct ImportOffsets {
    int notes = 0;        ///< The notes of the other document
    int images = 0;       ///< Its images
    int annotations = 0;  ///< Its annotations
    int lists = 0;        ///< Its lists
};

/// @brief The offsets of a document added after @p document
ImportOffsets importOffsetsOf(const ImportDocument& document);

/// @brief The list, notes, images and annotations of @p block (not of the blocks in its table)
///        after those of the document it is added after
void shiftImportBlock(ImportBlock& block, const ImportOffsets& offsets);

/// @brief Change each of @p blocks with @p change, also the blocks in the cells of their
///        tables; the tables are copies first, as the document they came from may share them
void changeImportBlocks(std::vector<ImportBlock>& blocks,
                        const std::function<void(ImportBlock&)>& change);

// =============================================================================
// Readers
// =============================================================================

/// @brief What went wrong with the reading of a file
struct ImportProblem {
    /// @brief What went wrong
    enum class Kind {
        None,        ///< Nothing went wrong
        CannotOpen,  ///< The file cannot be opened
        NotDocx,     ///< The file is not a Word document (DOCX)
        NotScrivener,  ///< The folder or the file is not a project of Scrivener
        Damaged,     ///< A part of the document cannot be read
        Plugin,      ///< The plugin of its format could not read it (detail: what it said)
    };

    Kind kind = Kind::None;  ///< What went wrong
    QString detail;          ///< What went wrong, in English
};

/// @brief The heading level a style's name says: "heading 1" (Word, LibreOffice, Google Docs),
///        "Nagłówek 1"; 0: none
int headingLevelOfStyleName(const QString& name);

/// @brief Read a Word document (DOCX)
///
/// Its paragraphs with their styles (styles.xml), lists (numbering.xml), tables, images
/// (in the text and anchored to a paragraph), notes, comments (with their replies and whether
/// they are resolved), fields, links and tracked changes (both versions, withChangesResolved()).
/// The headings are the paragraphs of an outline level, of their own or of their style
/// (Word's Heading 1-9); the program's export's part and chapter titles (styles PartTitle and
/// ChapterTitle) are headings of levels 1 and 2. A page break (w:br, pageBreakBefore, a section
/// of a new page) is a block; an empty paragraph with only a bottom border a line.
/// @return false, with what went wrong in @p problem, when it cannot be read
bool readDocx(const QString& path, ImportDocument* document, ImportProblem* problem);

/// @brief Read Markdown (GitHub Flavored, as Qt reads it), with footnotes ([^1]) and a YAML
///        header (title, author, lang)
///
/// The styles are the book's own ids: normal, heading_1 to heading_3 (#### and further as
/// heading_3), quote (>) and code (``` and indented code). A line of asterisks alone ("***",
/// "* * *") is a scene break, a paragraph of only a no-break space too (the export's blank
/// scene break); another thematic break ("---") a line.
/// @param folder The folder the paths of the images are relative to; empty: the images are
///        missing
ImportDocument readMarkdown(const QString& text, const QString& folder);

/// @brief The styles of Markdown that @p paragraphs (by the key of the style) counts paragraphs
///        of, in Markdown's order: normal, heading_1 to heading_3, quote and code
std::vector<ImportStyle> markdownStyles(const QHash<QString, int>& paragraphs);

/// @brief A comment or a footnote that a text of Scrivener links to, kept beside its RTF
///        (a link scrivcmt://<id> on the text it is about)
struct LinkedNote {
    bool footnote = false;              ///< A footnote; else a comment
    std::vector<ImportBlock> paragraphs;  ///< Its text
};

/// @brief How an RTF document is read
struct RtfReadOptions {
    QString folder;  ///< The folder of the files its pictures name (TextEdit's attachments);
                     ///< empty: those pictures are missing
    QHash<QString, LinkedNote> linked;  ///< The comments and the footnotes of Scrivener the
                                        ///< text links to, by their ids
};

/// @brief Read RTF: the texts of Scrivener, the files of Word, WordPad and TextEdit
///
/// Its paragraphs with their styles (of its stylesheet: keys "s1", "s2"... with their names,
/// their headings of a name such as "Heading 1" or of an outline level), alignment, indents
/// and spacing; bold, italic, underline, strikethrough, raised and lowered text, small
/// capitals, fonts, sizes and colors; line breaks, tabs (also between the cells of a table:
/// each row a paragraph), page breaks; links; pictures in PNG and JPEG (\pict, TextEdit's
/// attachments in @p options' folder); footnotes and endnotes; Word's comments; Scrivener's
/// inline annotations and footnotes, and the comments and footnotes it links to. The text is
/// read in its code pages (1250 and 1252 always, others when the system has them) and
/// Unicode. Headers and footers, objects and shapes are left out (ImportDocument::omissions),
/// and the groups the program does not know are left out without their text when RTF marks
/// them so ({\*...}).
ImportDocument readRtf(const QByteArray& rtf, const RtfReadOptions& options = {});

/// @brief The titles a plain text marks as the starts of its texts
enum class TitlePattern {
    None,     ///< None
    Polish,   ///< "Rozdział 1", "Rozdział I", "Rozdział pierwszy"
    English,  ///< "Chapter 1", "Chapter I", "Chapter One"
    Number,   ///< A number alone: "1", "1.", "I", "I."
    Capitals, ///< A line in capitals ("BURZA")
    Prefix,   ///< A line that starts with TextReadOptions::prefix
};

/// @brief The titles a plain text marks as the starts of its parts
enum class PartPattern {
    None,     ///< None
    Polish,   ///< "Część pierwsza", "Część I", "Księga 1", "Tom drugi"
    English,  ///< "Part One", "Part I", "Book 1", "Volume Two"
};

/// @brief How a plain text is read
struct TextReadOptions {
    bool emptyLineParagraphs = false;  ///< An empty line ends a paragraph, whose lines are
                                       ///< joined; false: each line is a paragraph
    TitlePattern titles = TitlePattern::None;  ///< How the title of a text is recognised
    QString prefix;  ///< TitlePattern::Prefix
    PartPattern parts = PartPattern::None;  ///< How the title of a part is recognised
    QStringList kindTitles;  ///< A line that is one of these names alone ("Prolog") is a title
    int emptyLinesForText = 0;  ///< At least so many empty lines start a text (startsText);
                                ///< 0: none do
};

/// @brief Read plain text: its paragraphs in the style "normal"; the part titles are headings
///        of level 1 (heading_1) and the titles of texts headings of level 2 (heading_2), of
///        level 1 when the text has no part titles; a form feed is a page break, and an empty
///        line an empty paragraph (in TextReadOptions::emptyLineParagraphs those after the
///        first)
ImportDocument readPlainText(const QString& text, const TextReadOptions& options);

/// @brief Whether the paragraphs of a plain text are separated by empty lines: more than half
///        of its lines of text are followed by an empty line, and some lines are not
bool paragraphsByEmptyLines(const QString& text);

/// @brief Whether a title names a part, in Polish or in English ("Część pierwsza", "Part II",
///        "Księga 1", "Book One")
bool isPartTitle(const QString& title);

// =============================================================================
// Texts and parts
// =============================================================================

/// @brief Where a document is divided into texts
enum class SplitMode {
    Headings,    ///< At its headings of the levels of SplitOptions
    PageBreaks,  ///< At its page breaks
    Marks,       ///< At its blocks that start a text (ImportBlock::startsText)
    Whole,       ///< Not at all: one text
};

/// @brief How a document is divided
struct SplitOptions {
    SplitMode mode = SplitMode::Headings;  ///< Where the document is divided
    int partLevel = 0;  ///< A heading of this level with headings of textLevel after it before
                        ///< the next one of its level is a part; 0: no parts
    int textLevel = 1;  ///< A heading of this level starts a text (and one of partLevel
                        ///< without texts in it)
    bool headingAsTitle = true;  ///< The heading that starts a text is its title only: it is
                                 ///< not in its text
};

/// @brief A text or a part the document becomes
struct ImportPiece {
    bool part = false;          ///< A part (a group of texts): only its title
    bool inPart = false;        ///< A text of the part before it
    bool beforeTitles = false;  ///< The text before the first title (a title page)
    QString title;              ///< Its heading's text; empty: none
    size_t from = 0;            ///< Its blocks [from, to) of the document
    size_t to = 0;              ///< The end of its blocks, past the last (see from)
    int words = 0;              ///< The words of its text, with those of its notes
};

/// @brief The texts and parts of a document
///
/// With SplitMode::Headings the text before the first heading that starts a text is one of
/// its own (beforeTitles), and a heading of another level stays in the text it is in. A part's
/// text before its first text is a text of the part with the part's title. With the page
/// breaks and the marks a text's title is its first heading, else the start of its first
/// paragraph. A text with nothing in it is left out, but one of a heading.
std::vector<ImportPiece> splitDocument(const ImportDocument& document,
                                       const SplitOptions& options);

/// @brief The words of blocks [from, to) of a document, with those of their notes
int importWords(const ImportDocument& document, size_t from, size_t to);

/// @brief The number of the headings of each level of a document (of its body, not in tables)
std::map<int, int> headingCounts(const ImportDocument& document);

/// @brief The division a document suggests: at the headings when it has some (a part level
///        when the headings of the first level have those of the next under them), else at the
///        marks or its page breaks, else none
///
/// Chapters with the headings of their scenes look like parts with their chapters, so the
/// headings of the first level are parts only in the program's own file (its parts' titles)
/// and when one of them with headings of the next level under it names a part ("Część
/// pierwsza"). A single heading of the first level that names no part is the book's title,
/// and the texts start at the next level.
SplitOptions suggestedSplit(const ImportDocument& document);

/// @brief The names a kind of text has as a title, in any language ("Prolog", "Prologue")
struct KindTitle {
    QString kind;        ///< The kind's id
    QStringList titles;  ///< Its names
};

/// @brief The kind a title is the name of: a title that is a kind's name, alone or with a
///        title after it ("Prolog. Noc"), in any letter case; empty: none
QString kindOfTitle(const QString& title, const std::vector<KindTitle>& kinds);

// =============================================================================
// Styles
// =============================================================================

/// @brief The style of the book a style of the file becomes, as the program suggests it
///
/// The book's style it was exported from, a style of the book of the same name (in any letter
/// case), the book's style that Word's own style is (Normal, Heading 1-3, Quote, Caption,
/// Footnote Text, Plain Text...), the heading of its level (heading_3 below the third), else the
/// suggestion for its base style, else Normal.
QString suggestedBookStyle(const ImportDocument& document, const QString& key,
                           const ParagraphStyleSet& book);

// =============================================================================
// KML
// =============================================================================

/// @brief How much of the file's own formatting the text keeps
enum class ImportFormatting {
    All,       ///< Also the fonts, sizes, colors and the paragraphs' indents and spacing
    Emphasis,  ///< Bold, italic, underline, strikethrough, sub- and superscript, and the
               ///< paragraphs centered or aligned right (left and justified: the style's)
    StylesOnly,  ///< Only the styles
};

/// @brief What the empty paragraphs become
enum class EmptyParagraphs {
    Remove,      ///< They are left out
    Keep,        ///< They stay
    SceneBreak,  ///< Each run of them is a scene break (left out at the start and the end)
};

/// @brief The cleanups of the text; none in paragraphs in the style Code (or based on it)
struct ImportCleanup {
    bool typography = true;  ///< Quotation marks, apostrophes, dashes and ellipses as
                             ///< autocorrect makes them; double quotation marks of another
                             ///< language (“…”) as those of the book's language
    AutoCorrectOptions autoCorrect;  ///< Of typography: the dashes and what is changed
    QuoteMarks quoteMarks = QuoteMarks::forLanguage(QStringLiteral("en"));  ///< Of the book's
                                                                            ///< language
    bool doubleSpaces = true;   ///< Two and more spaces as one
    bool leadingSpaces = true;  ///< No spaces and tabs at the start of a paragraph
    bool sceneMarkers = true;   ///< A paragraph of "* * *", "***", "#", "⁂", "❦" or "───"
                                ///< alone is a scene break
    EmptyParagraphs empty = EmptyParagraphs::Remove;  ///< What becomes of the empty paragraphs
};

/// @brief How the KML of a text is written
struct ImportKmlOptions {
    /// @brief What of the file's formatting the text keeps
    ImportFormatting formatting = ImportFormatting::Emphasis;
    QHash<QString, QString> styles;  ///< The book's style of each style of the file (by its
                                     ///< key); one without: suggestedBookStyle()
    ParagraphStyleSet bookStyles;    ///< The styles of the book
    bool dialogueStyle = false;      ///< A paragraph in Normal that starts with a dash goes to the
                                     ///< style dialogue (when the book has it)
    ImportCleanup cleanup;           ///< The cleanups of the text
    bool annotations = true;         ///< The comments as annotations; false: left out
    /// The words a comment starts with that make it a to-do or a note ("Do zrobienia", "To
    /// do"; the export writes them with a colon): the comment is of that kind, without them
    std::vector<std::pair<AnnotationKind, QString>> annotationLabels;
    std::vector<QString> imageSources;  ///< The source of each image in the book
                                        ///< ("images/map.png"); empty: its text stays
                                        ///< ("[map]"), or nothing
};

/// @brief The KML of a text of the document (<kml>...</kml>)
QString importKml(const ImportDocument& document, const ImportPiece& piece,
                  const ImportKmlOptions& options);

/// @brief The plain text of a paragraph: its characters, a line break a space, its notes and
///        images left out
QString importPlainText(const ImportBlock& block);

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_BOOK_IMPORT_H
