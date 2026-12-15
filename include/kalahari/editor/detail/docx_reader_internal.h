// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_reader_internal.h
/// @brief The parts of the import of a Word document (DOCX) the docx_reader sources share
///        (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_DOCX_READER_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_DOCX_READER_INTERNAL_H

#include <kalahari/editor/book_import.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>

#include <zip.h>

#include <QByteArray>
#include <QHash>
#include <QLatin1String>
#include <QSet>
#include <QString>
#include <QXmlStreamAttributes>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::docx {

/// @brief Twentieths of a point (twips) in a point
inline constexpr double TWIPS_PER_POINT = 20.0;

/// @brief The first character of the Private Use Area of Unicode, where Word has the
///        characters of the fonts Symbol and Wingdings
inline constexpr char16_t PRIVATE_USE_FIRST = 0xE000;
/// @brief The last character of the Private Use Area of Unicode
inline constexpr char16_t PRIVATE_USE_LAST = 0xF8FF;

// -----------------------------------------------------------------------------
// The package and its parts (docx_reader_package.cpp)
// -----------------------------------------------------------------------------

/// @brief An element of a part, read whole (with the white space of its text, which a DOM of
///        Qt 6.4 would drop)
struct Node {
    QString name;  ///< Its local name
    QString ns;    ///< Its namespace
    QXmlStreamAttributes attributes;  ///< Its attributes, as the file has them
    std::vector<Node> children;       ///< Its elements, in the order of the file
    QString text;  ///< Its own characters

    Node() = default;
    Node(const Node&) = delete;
    Node& operator=(const Node&) = delete;
    Node(Node&&) noexcept = default;
    Node& operator=(Node&&) noexcept = default;
    ~Node() = default;

    /// @brief Whether its local name is @p local
    [[nodiscard]] bool is(QLatin1StringView local) const;

    /// @brief An attribute of WordprocessingML (w:val), or one without a namespace
    [[nodiscard]] QString attr(QLatin1StringView local) const;

    /// @brief Whether it has an attribute of the local name @p local, in any namespace
    [[nodiscard]] bool hasAttr(QLatin1StringView local) const;

    /// @brief An attribute of the relationships (r:id, r:embed)
    [[nodiscard]] QString relationship(QLatin1StringView local) const;

    /// @brief An attribute of a namespace
    [[nodiscard]] QString attrIn(QLatin1StringView uri, QLatin1StringView local) const;

    /// @brief Its first element of the local name @p local; null: none
    [[nodiscard]] const Node* child(QLatin1StringView local) const;

    /// @brief The first element of this name at any depth, in the order of the file
    [[nodiscard]] const Node* find(QLatin1StringView local) const;

    /// @brief The w:val of a child; empty without it
    [[nodiscard]] QString value(QLatin1StringView local) const;
};

/// @brief A test of an element
using NodeTest = bool (*)(const Node&);

/// @brief The elements under @p node in the order of the file: its children and the elements
///        under each child @p into accepts
std::vector<const Node*> descendantsOf(const Node& node, NodeTest into);

/// @brief The elements of a name under @p node, under the children @p into accepts
std::vector<const Node*> elementsOf(const Node& node, QLatin1StringView name, NodeTest into);

/// @brief The elements of a run, with the content Word chose of each alternative
///        (mc:AlternateContent)
std::vector<const Node*> runContentOf(const Node& run);

/// @brief A switch of the properties: <w:b/> on, <w:b w:val="0"/> off
bool isOn(const Node* node);

/// @brief A switch of the properties; std::nullopt without it
std::optional<bool> switchOf(const Node* node);

/// @brief A number of an attribute; std::nullopt without one
std::optional<double> numberOf(const QString& text);

/// @brief The ZIP package of the document
class Package {
public:
    Package() = default;
    Package(const Package&) = delete;
    Package& operator=(const Package&) = delete;
    Package(Package&&) = delete;
    Package& operator=(Package&&) = delete;
    /// @brief Closes the package
    ~Package();

    /// @brief Open the package of the file at @p path; false: it is not a ZIP package
    bool open(const QString& path);

    /// @brief The bytes of a part; std::nullopt when the package has none of this name (or
    ///        the name is empty)
    [[nodiscard]] std::optional<QByteArray> read(const QString& name) const;

    /// @brief A part read into its elements; std::nullopt when the package has none of this
    ///        name, or it is not XML
    [[nodiscard]] std::optional<Node> readXml(const QString& name) const;

private:
    zip_t* m_zip = nullptr;
};

/// @brief A relationship of a part: its type and target
struct Relationship {
    QString type;    ///< Its type, an address ending with what it is ("/image")
    QString target;  ///< A part of the package, or an address (external)
    bool external = false;  ///< Its target is outside the package (TargetMode="External")
};

/// @brief The relationships of a part, by their ids
using Relationships = QHash<QString, Relationship>;

/// @brief The relationships of a part
Relationships relationshipsOf(const Package& package, const QString& part);

/// @brief The part a relationship of a type ("…/footnotes") points to; empty: none
QString targetOfType(const Relationships& rels, QLatin1StringView typeEnd);

/// @brief The part a relationship of a type points to, else @p fallback
QString partOfType(const Relationships& rels, QLatin1StringView typeEnd, const QString& fallback);

/// @brief The title, the author and the language of the document's properties, and whether
///        the program exported it
void readProperties(const Package& package, const Relationships& packageRels,
                    ImportDocument& document);

// -----------------------------------------------------------------------------
// Formatting (docx_reader_formats.cpp)
// -----------------------------------------------------------------------------

/// @brief The alignment of a paragraph's w:jc: "left", "center", "right", "justify"; empty:
///        none
QString alignmentOf(const QString& jc);

/// @brief The outline level of a w:pPr: 1-9 a heading, -1 body text, 0 none
int outlineOf(const Node& properties);

/// @brief The list of a w:numPr: Word's numId and the level
std::pair<QString, int> numberingOf(const Node& numbering);

/// @brief The own formatting of a paragraph's or a style's w:pPr
ParagraphFormat ownFormatOf(const Node& properties);

/// @brief The formatting of a w:rPr over @p format, without its character style
void applyRunFormatting(const Node& properties, ImportCharFormat& format);

/// @brief A color of Word (RRGGBB) as #rrggbb; empty for "auto" or none
QString colorOf(const QString& value);

// -----------------------------------------------------------------------------
// Styles (docx_reader_styles.cpp)
// -----------------------------------------------------------------------------

/// @brief A paragraph style of the file, as the reader needs it
struct WordStyle {
    QString name;     ///< As Word names it ("heading 1")
    QString basedOn;  ///< The id of the style it is based on; empty: none
    QString next;     ///< The id of the style of the paragraph after it; empty: none
    int outline = 0;  ///< Its own outline level 1-9; -1: body text; 0: none
    QString numId;    ///< Its own list; empty: none
    int numLevel = 0;  ///< The level of its own list, from 0
    const Node* paragraphProperties = nullptr;  ///< Its w:pPr
    const Node* runProperties = nullptr;        ///< Its w:rPr
};

/// @brief A character style: its emphasis
struct CharacterStyle {
    QString basedOn;  ///< The id of the style it is based on; empty: none
    const Node* properties = nullptr;  ///< Its w:rPr
};

/// @brief The formatting of a run and what the reader counts of it
struct RunLook {
    ImportCharFormat format;  ///< Its formatting: of its character style, then its own
    bool hidden = false;     ///< Hidden text
    int trackedChanges = 0;  ///< Its change of formatting
};

/// @brief The styles of the file and the paragraphs of the text in each
class Styles {
public:
    /// @brief Read the styles' part; the language of its defaults is the document's when the
    ///        document has none
    void read(const Package& package, const Relationships& rels, ImportDocument& document);

    /// @brief The paragraph style of a paragraph without one
    [[nodiscard]] const QString& defaultStyle() const { return m_defaultStyle; }

    /// @brief Whether a paragraph style is the heading of Word's table of contents
    [[nodiscard]] bool isContentsHeading(const QString& id) const;

    /// @brief The list of a paragraph style, through its base styles: Word's numId and the
    ///        level
    [[nodiscard]] std::pair<QString, int> listOf(const QString& id) const;

    /// @brief The formatting of a run's w:rPr: of its character style through its base
    ///        styles, then its own
    [[nodiscard]] RunLook runLookOf(const Node* properties) const;

    /// @brief The paragraphs among the blocks from @p first on counted in their styles
    void countParagraphs(const std::vector<ImportBlock>& blocks, size_t first);

    /// @brief The styles the text uses, with their paragraphs, in the order of the file's
    ///        styles
    void finish(ImportDocument& document) const;

private:
    void readStyle(const Node& node);
    [[nodiscard]] int headingLevelOf(const QString& id) const;
    /// The w:rPr of a character style and its base styles, from the first base on
    [[nodiscard]] std::vector<const Node*> characterStylesOf(const QString& id) const;
    /// The styles the text uses and their base styles
    [[nodiscard]] QSet<QString> usedWithBases() const;
    [[nodiscard]] std::vector<QString> usedInOrder() const;
    [[nodiscard]] ImportStyle styleOf(const QString& key, bool parts) const;

    std::optional<Node> m_xml;
    QHash<QString, WordStyle> m_styles;
    QHash<QString, CharacterStyle> m_characterStyles;
    QString m_defaultStyle;
    QHash<QString, int> m_used;  ///< The paragraphs of each style
};

// -----------------------------------------------------------------------------
// Lists (docx_reader_lists.cpp)
// -----------------------------------------------------------------------------

/// @brief The lists of the file and the lists of the document made of them
class Lists {
public:
    /// @brief Read the numbering's part
    void read(const Package& package, const Relationships& rels);

    /// @brief A block an item of Word's list @p numId on @p level: its list in @p lists (added
    ///        there with the first item), its level and whether it shows its number; a block
    ///        of no list for none
    void setList(ImportBlock& block, const QString& numId, int level,
                 std::vector<ListDefinition>& lists);

private:
    [[nodiscard]] int listOf(const QString& numId, std::vector<ListDefinition>& lists);

    std::optional<Node> m_xml;
    QHash<QString, const Node*> m_abstractNums;
    QHash<QString, const Node*> m_nums;
    QHash<QString, int> m_lists;  ///< The document's list of each numId
    std::vector<std::array<bool, LIST_LEVELS>> m_noNumbers;  ///< The levels without numbers
};

// -----------------------------------------------------------------------------
// Notes and comments (docx_reader_notes.cpp)
// -----------------------------------------------------------------------------

/// @brief The notes of a part of footnotes or endnotes
class NotesPart {
public:
    /// @brief Read the part; a part of no name has no notes
    void read(const Package& package, const QString& part);

    /// @brief The note of an id; nullptr: none
    [[nodiscard]] const Node* noteOf(const QString& id) const { return m_notes.value(id); }

private:
    std::optional<Node> m_xml;
    QHash<QString, const Node*> m_notes;
};

/// @brief The comments of the document as its annotations, the replies in the text of the
///        comments they answer; the annotation of each comment's id
QHash<QString, int> readComments(const Package& package, const Relationships& rels,
                                 std::vector<ImportAnnotation>& annotations);

// -----------------------------------------------------------------------------
// Paragraphs (docx_reader_paragraphs.cpp)
// -----------------------------------------------------------------------------

/// @brief The properties of a paragraph (its w:pPr)
struct ParagraphProperties {
    ImportBlock model;  ///< Its style, alignment, heading level, formatting and change
    std::optional<std::pair<QString, int>> numbering;  ///< Its own list: numId and level
    bool pageBreakBefore = false;  ///< It starts on a new page
    bool bottomBorder = false;  ///< A line below it
    bool sideIndents = false;   ///< Indented on both sides
    bool sectionBreak = false;  ///< A section that starts on a new page ends with it
    const Node* section = nullptr;  ///< Its w:sectPr
    int trackedChanges = 0;     ///< The changes of its mark and of its properties
};

/// @brief The properties of a paragraph's w:pPr; @p defaultStyle without its own style
ParagraphProperties paragraphPropertiesOf(const Node* properties, const QString& defaultStyle);

/// @brief The paragraph being read: its blocks (a page break in it ends one) and the
///        paragraphs of its text boxes
struct ParagraphState {
    ImportBlock* block = nullptr;                ///< The block its runs go to now
    std::vector<ImportBlock>* blocks = nullptr;  ///< Where its blocks go
    std::vector<ImportBlock> textBoxes;          ///< The paragraphs of its text boxes
    ImportBlock model;  ///< The properties of its blocks
    QString link;       ///< The address of the link its runs are in; empty: none
    ImportRevision revision = ImportRevision::None;  ///< The change its runs are in
    bool inNote = false;  ///< A paragraph of a footnote or an endnote
    bool horizontalRule = false;  ///< A shape of a horizontal line (Word's, Pandoc's)
};

/// @brief Whether a block from @p first on has text other than white space or an object
bool hasAnyContent(const std::vector<ImportBlock>& blocks, size_t first);

/// @brief A page break after the blocks, unless one ends them
void addPageBreak(std::vector<ImportBlock>& blocks);

/// @brief A block of the paragraph being read
void startBlock(ParagraphState& state);

/// @brief A page break in a paragraph: the paragraph goes on after it, without its number;
///        the paragraph before it is left out when it has nothing in it
void breakPage(ParagraphState& state);

/// @brief The blocks of a paragraph read, from @p first on, as Word shows them: a page break
///        at its end takes its mark with it; an empty paragraph with only a bottom border is a
///        line (between margins drawn in: the export's scene break of a line), as one with the
///        shape of a line alone. Whether they are paragraphs (not a line)
bool finishParagraph(std::vector<ImportBlock>& blocks, size_t first,
                     const ParagraphProperties& properties, bool horizontalRule);

// -----------------------------------------------------------------------------
// Fields and runs (docx_reader_fields.cpp, docx_reader_runs.cpp)
// -----------------------------------------------------------------------------

/// @brief What a field of Word becomes
struct FieldKind {
    /// @brief What it becomes
    enum class Type {
        Text,          ///< Its result stays as text
        Skip,          ///< Nothing of it: the table of contents
        Link,          ///< Its result is the text of a link
        KmlField,      ///< A field of KML
        CaptionNumber  ///< A caption's number
    };
    Type type = Type::Text;  ///< What it becomes
    QString value;   ///< Link: its address; KmlField: its type; CaptionNumber: its label
    QString format;  ///< KmlField: its format
};

/// @brief A complex field of Word open at the place being read
struct OpenField {
    QString instruction;     ///< Its instruction (PAGE, HYPERLINK "..."), as read so far
    bool separated = false;  ///< Its result is being read
    FieldKind kind;          ///< What it becomes, once its instruction is whole
    bool written = false;    ///< Its KML field or number is in the text

    /// @brief Whether its result is being read and left out (the program writes its own)
    [[nodiscard]] bool hidesResult() const;
};

/// @brief The runs the reader writes into the paragraphs, with the fields and the comments
///        open at the place being read
class RunWriter {
public:
    /// @brief A writer of the runs of @p document
    explicit RunWriter(ImportDocument& document) : m_document(document) {}
    RunWriter(const RunWriter&) = delete;
    RunWriter& operator=(const RunWriter&) = delete;
    RunWriter(RunWriter&&) = delete;
    RunWriter& operator=(RunWriter&&) = delete;
    ~RunWriter() = default;

    /// @brief The annotation of each comment's id
    void setComments(QHash<QString, int> comments) { m_comments = std::move(comments); }

    // Fields (docx_reader_fields.cpp)

    /// @brief Whether the place being read is in a result of a field left out
    [[nodiscard]] bool skippingResult() const;

    /// @brief Whether the place being read is in the instruction of a field
    [[nodiscard]] bool inInstruction() const;

    /// @brief A part of a complex field (w:fldChar, w:instrText); false: none
    bool addFieldPart(const Node& node, ParagraphState& state, const ImportCharFormat& format);

    /// @brief A simple field (w:fldSimple) opened; false: one left out with its result
    bool openSimpleField(const QString& instruction, ParagraphState& state);

    /// @brief The simple field opened last closed
    void closeField() { m_fields.pop_back(); }

    /// @brief The open fields, set aside while a note or a text box is read
    std::vector<OpenField> setFieldsAside() { return std::exchange(m_fields, {}); }

    /// @brief The fields set aside, open again
    void restoreFields(std::vector<OpenField> fields) { m_fields = std::move(fields); }

    /// @brief A paragraph starts: whether it starts in a result of a field left out
    bool startParagraph();

    /// @brief Whether text of the paragraph being read was left out with a field
    [[nodiscard]] bool textLeftOut() const { return m_skipped; }

    // Runs (docx_reader_runs.cpp)

    /// @brief An element of a run: text, a tab, a break, a symbol, a comment's reference
    void addContent(const Node& node, ParagraphState& state, const ImportCharFormat& format);

    /// @brief A mark of the inline content: the start or the end of a comment's text, an
    ///        equation (left out)
    void addMark(const Node& node, ParagraphState& state);

    /// @brief An object of the text of kind @p kind (a tab, a line break, an image, a note's
    ///        number) with its run's formatting; @p index: its place in its list (images,
    ///        notes)
    void addObject(ParagraphState& state, ImportRun::Kind kind, const ImportCharFormat& format,
                   int index = -1);

    /// @brief The reference of a note (in notes; -1: none) with its run's formatting
    void addNote(ParagraphState& state, const ImportCharFormat& format, int note);

private:
    [[nodiscard]] QString fieldLink() const;
    void fieldCharacter(const Node& node, ParagraphState& state, const ImportCharFormat& format);
    void separateField(ParagraphState& state, const ImportCharFormat& format);
    void endField(ParagraphState& state, const ImportCharFormat& format);
    void writeField(OpenField& field, ParagraphState& state, const ImportCharFormat& format);

    void addRun(ParagraphState& state, ImportRun run);
    void addText(ParagraphState& state, const QString& text, const ImportCharFormat& format);
    void addBreak(const QString& type, ParagraphState& state, const ImportCharFormat& format);

    /// The annotation of a comment's mark or reference; -1: none
    [[nodiscard]] int commentOf(const Node& node) const;
    /// Whether the text being read is in the text of a comment
    [[nodiscard]] bool isActive(int index) const;
    void startComment(int index);
    void endComment(int index, ParagraphState& state);
    void pointComment(int index, ParagraphState& state);

    ImportDocument& m_document;
    QHash<QString, int> m_comments;  ///< The annotation of each comment's id
    std::vector<int> m_activeAnnotations;
    QSet<int> m_annotationsUsed;
    QSet<int> m_pointed;
    std::vector<OpenField> m_fields;
    bool m_tocNoted = false;
    bool m_skipped = false;  ///< Text of the paragraph being read was left out with a field
};

/// @brief The element whose inline content is read in place of @p node (a smart tag, a
///        content control, an alternative...); nullptr: none
const Node* inlineContentOf(const Node& node);

/// @brief The change an element of the inline content is (w:ins, w:del...); std::nullopt:
///        none
std::optional<ImportRevision> revisionOf(const Node& node);

/// @brief The address of a link (w:hyperlink): the external target of its relationship, else
///        @p outer
QString linkTarget(const Relationships& rels, const QString& id, const QString& outer);

/// @brief The base text of a ruby (w:ruby); nullptr: none
const Node* rubyBaseOf(const Node& node);

/// @brief Whether an element of a run is the reference of a footnote or an endnote
bool isNoteReference(const Node& node);

// -----------------------------------------------------------------------------
// Images and shapes (docx_reader_images.cpp)
// -----------------------------------------------------------------------------

/// @brief What a drawing (its a:graphicData) is
enum class DrawingKind {
    Picture,  ///< An image
    Chart,    ///< A chart or SmartArt: left out
    Shape     ///< A shape, with text boxes or without
};

/// @brief What a drawing of its a:graphicData (nullptr: none) is
DrawingKind drawingKindOf(const Node* data);

/// @brief The relationship of a drawing's image: the copy in the file, else the file it links
///        to (Insert Picture > Link to File)
QString pictureIdOf(const Node& data);

/// @brief The size, the text, the crop and the turn of a drawing's image
ImageProperties pictureLookOf(const Node& frame, const Node& data);

/// @brief The relationship of a VML image (v:imagedata)
QString vmlImageIdOf(const Node& image);

/// @brief The size and the text of a VML picture's image
ImageProperties vmlLookOf(const Node& picture);

/// @brief Whether a VML picture is a horizontal line
bool isHorizontalRule(const Node& picture);

/// @brief The text boxes of a shape
std::vector<const Node*> textBoxesOf(const Node& shape);

/// @brief An image of the document of the target of the relationship @p id: its index in the
///        document's images; -1 when it is left out (counted)
int readImage(const Package& package, const Relationships& rels, const QString& id,
              const ImageProperties& look, ImportDocument& document);

// -----------------------------------------------------------------------------
// Tables (docx_reader_tables.cpp)
// -----------------------------------------------------------------------------

/// @brief The rows of a table, also in content controls
std::vector<const Node*> tableRowsOf(const Node& table);

/// @brief The cells of a row, also in content controls
std::vector<const Node*> rowCellsOf(const Node& row);

/// @brief A table as it is read: its rows and cells, with the vertical merges of its grid
class TableBuilder {
public:
    /// @brief A table of the properties and the grid of @p table
    explicit TableBuilder(const Node& table);

    /// @brief A row of the properties of @p row
    void startRow(const Node& row);

    /// @brief A cell of the properties of @p cell in the row: the cell to read its content
    ///        into; nullptr when it goes on the merge above it
    ImportCell* addCell(const Node& cell);

    /// @brief The block of the table, only its first rows header rows; the builder is done
    ImportBlock block();

private:
    std::shared_ptr<ImportTable> m_table;
    int m_column = 0;  ///< The column of the grid of the next cell in the row
    /// The cell that starts a vertical merge in each column of the grid: its row and cell
    std::vector<std::pair<int, int>> m_merges;
};

}  // namespace kalahari::editor::docx

#endif  // KALAHARI_EDITOR_DETAIL_DOCX_READER_INTERNAL_H
