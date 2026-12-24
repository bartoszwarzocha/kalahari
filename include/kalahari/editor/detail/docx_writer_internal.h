// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_writer_internal.h
/// @brief The writer of a Word document (WordprocessingML), shared by its sources: the values
///        and properties of the parts, the relationships of the package and the writer itself
///        (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_DOCX_WRITER_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_DOCX_WRITER_INTERNAL_H

#include "kalahari/editor/detail/book_export_internal.h"
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/paragraph_format.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QLatin1String>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QTextTable;

namespace kalahari::editor::exporting::docx {

/// @brief The declaration that starts each part of XML of the package
inline constexpr QLatin1StringView XML_HEAD{
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"};

/// @brief The namespaces of the parts of WordprocessingML: its own, the relationships' and
///        those of DrawingML (the images)
inline constexpr QLatin1StringView W_NAMESPACES{
    R"( xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main")"
    R"( xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships")"
    R"( xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing")"
    R"( xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main")"
    R"( xmlns:pic="http://schemas.openxmlformats.org/drawingml/2006/picture")"};

/// @brief The indents of a paragraph that has none, over those of its style
inline constexpr QLatin1StringView NO_INDENT{R"(<w:ind w:left="0" w:right="0" w:firstLine="0"/>)"};

/// @brief A run with a page break: what starts a new page where a paragraph's property cannot
inline constexpr QLatin1StringView PAGE_BREAK_RUN{R"(<w:r><w:br w:type="page"/></w:r>)"};

/// @brief The style of a link of the text (Word's own)
inline constexpr QLatin1StringView HYPERLINK_STYLE{"Hyperlink"};

// -----------------------------------------------------------------------------
// The values and the properties of runs and paragraphs (docx_writer_formats.cpp)
// -----------------------------------------------------------------------------

/// @brief Twentieths of a point (twips): the lengths of WordprocessingML
int twips(double points);

/// @brief Twentieths of a point of a length in millimetres (of the page)
int millimetreTwips(double millimetres);

/// @brief Half points: the sizes of the fonts of WordprocessingML, one point at least
int halfPoints(double points);

/// @brief A whole number as a value of XML
QString number(qint64 value);

/// @brief An empty element with one value: <w:name w:val="value"/>
QString valueElement(const char* name, const QString& value);

/// @brief A color as WordprocessingML writes it: RRGGBB
QString colorValue(const QColor& color);

/// @brief The fonts of a run: @p family for all its kinds of characters
QString fontsElement(const QString& family);

/// @brief The language of the book as Word names it ("pl-PL"); empty for none
QString wordLanguage(const QString& code);

/// @brief The value of an alignment of the properties: "left", "center", "right", "both"
QString alignmentValue(Qt::Alignment alignment);

/// @brief The run properties of a character format (the order of the schema), with a
///        character style; empty without any
/// @param noProof Without the check of the spelling
QString runProperties(const QTextCharFormat& format, const QString& characterStyle = QString(),
                      bool noProof = false);

/// @brief A run of text: its characters, its tabs and line breaks
QString textRun(const QString& text, const QString& properties);

/// @brief The properties of a paragraph, each part set or left to its style
struct ParagraphProperties {
    QString style;                          ///< Word's id of its style
    std::optional<bool> keepNext;           ///< On the page of the next paragraph
    std::optional<bool> keepLines;          ///< Its lines on one page
    std::optional<bool> pageBreakBefore;    ///< On a new page
    std::optional<bool> widowControl;       ///< No line alone at the top or the bottom of a page
    QString numbering;                      ///< <w:numPr>...</w:numPr>
    QString borders;                        ///< <w:pBdr>...</w:pBdr>
    QString tabs;                           ///< <w:tabs>...</w:tabs>
    std::optional<double> spaceBefore;      ///< Points
    std::optional<double> spaceAfter;       ///< Points
    std::optional<LineSpacing> lineSpacing;  ///< The height of its lines
    std::optional<double> leftIndent;       ///< Points
    std::optional<double> rightIndent;      ///< Points
    std::optional<double> firstLineIndent;  ///< Points; negative: hanging
    QString alignment;                      ///< "left", "center", "right", "both"
    std::optional<int> outlineLevel;        ///< Of a heading: its level from 0
    bool noProof = false;  ///< Of a style: no check of the spelling (in its run properties)

    /// @brief The parts of @p own that are set, over these
    void merge(const ParagraphFormat& own);

    /// @brief The elements inside <w:pPr>, in the order of the schema
    [[nodiscard]] QString xml() const;
};

// -----------------------------------------------------------------------------
// The package (docx_writer_package.cpp)
// -----------------------------------------------------------------------------

/// @brief A type of relationship between the parts of Office documents: @p name ("styles") in
///        the namespace of the relationships
QString officeRelationship(QLatin1StringView name);

/// @brief The relationships of a part of the package
struct Relationships {
    QStringList entries;                          ///< Its elements, in their order
    QHash<QPair<QString, QString>, QString> ids;  ///< The id of each type and target
    int next = 1;                                 ///< The number of the next id

    /// @brief The id of the relationship of @p type to @p target, added the first time
    /// @param external The target is outside the package (an address)
    QString add(const QString& type, const QString& target, bool external = false);

    /// @brief The part of the relationships, whole
    [[nodiscard]] QString xml() const;
};

// -----------------------------------------------------------------------------
// The lists, the notes, the comments, the bookmarks and the footer
// -----------------------------------------------------------------------------

/// @brief The hanging indent of the items of a list's level: from their mark to their text
///        (docx_writer_lists.cpp)
double hangingOf(const ListLevel& level);

/// @brief A list of a text: its numbering in Word and the numbers Word gives its levels
struct WordList {
    int abstractId = 0;                       ///< Its abstract numbering: the look of its levels
    int numId = 0;                            ///< The instance of it its items take now
    ListDefinition definition;                ///< The formats of its levels
    std::array<int, LIST_LEVELS> counters{};  ///< The last number of each level; -1: none

    /// @brief A list without a number given on any level
    WordList() { counters.fill(-1); }
};

/// @brief The format of the numbers of notes as WordprocessingML names it
///        (docx_writer_notes.cpp)
QString noteFormatValue(NoteNumberFormat format);

/// @brief The comment of an annotation
struct WordComment {
    int id = 0;             ///< Its number in the document
    Annotation annotation;  ///< What it says, its author and its state
};

/// @brief The bookmark of a caption's number, where its cross-references and the list of
///        figures go: at most 40 characters, a letter or "_" first, no spaces
///        (docx_writer_contents.cpp)
QString captionBookmark(const QString& id);

/// @brief The part of the footer of the pages: the page's number in the middle
///        (docx_writer_sections.cpp)
QString footerXml();

// -----------------------------------------------------------------------------
// The writer
// -----------------------------------------------------------------------------

/// @brief The writer of the document: the items of the book as the sections of its body, and
///        the parts its body takes (styles, lists, notes, comments, running heads)
class DocxWriter {
public:
    /// @brief The writer of @p book, which tells @p progress how far it is (0 to 100)
    DocxWriter(const BookExport& book, ExportProgress progress);

    /// @brief The files of the package, as they go to the archive
    std::vector<std::pair<QString, QByteArray>> build(ExportResult* result);

private:
    /// The parts with relationships of their own
    enum class Part { Document, Footnotes, Endnotes, Comments };

    /// A heading of the file: a line of the table of contents
    struct Heading {
        int level = 1;     ///< 1 to HEADING_LEVELS
        QString text;      ///< As the table of contents shows it
        QString bookmark;  ///< Where its line goes
    };

    // The order of the work (docx_writer.cpp)
    void reportProgress(int percent) const;
    void readTexts();
    void writeItem(size_t index);
    void writeText(const ExportText& text, size_t item);
    void writeBlock(const ExportText& text, size_t item, const QTextBlock& block,
                    double lineWidth, bool topLevel);

    // The styles (docx_writer_styles.cpp)
    void mapStyles();
    [[nodiscard]] QString wordStyleOf(const QString& id) const;
    [[nodiscard]] QString stylesXml() const;
    [[nodiscard]] QString bookStyleXml(const ParagraphStyle& style) const;
    [[nodiscard]] QString wordStylesXml(double normalSize) const;

    // The lists (docx_writer_lists.cpp)
    QString listNumbering(size_t item, const ListItem& listItem, int shownNumber);
    WordList& wordListOf(size_t item, const ListItem& listItem);
    int addNumbering(int abstractId, const QString& overrides);
    [[nodiscard]] QString numberingXml() const;

    // The paragraphs (docx_writer_paragraphs.cpp)
    void appendParagraph(const QString& properties, const QString& content, bool topLevel);
    void writeParagraph(const ExportText& text, size_t item, const QTextBlock& block,
                        double lineWidth, bool topLevel);
    ParagraphProperties paragraphProperties(const ExportText& text, size_t item,
                                            const QTextBlock& block, bool topLevel);
    QString paragraphContent(const ExportText& text, const QTextBlock& block, double lineWidth,
                             Part part);
    QString pieceContent(const Piece& piece, const QTextBlock& block, double lineWidth,
                         Part part, const QString& style);
    QString fieldContent(const Piece& piece, const QString& style);
    QString hyperlinkStart(const QString& address, Part part);
    void writeObject(TextObject object, const ExportText& text, bool topLevel);
    void writeSceneBreak(bool topLevel);

    // The tables (docx_writer_tables.cpp)
    void writeTable(const ExportText& text, size_t item, QTextTable& table);
    void writeCell(const ExportText& text, size_t item, const QTextTableCell& cell, double width);

    // The images (docx_writer_images.cpp)
    /// @param floating Where the text flows around the image (image.wrap, an image alone in
    ///        its paragraph outside a table): anchored to its paragraph; else in its line
    /// @param alignment The paragraph's own alignment: where an image above and below the
    ///        text goes across the column
    QString drawing(const ImageProperties& image, double lineWidth, Part part,
                    bool floating = false, Qt::Alignment alignment = Qt::AlignHCenter);
    QString mediaRelationship(const ExportPicture& picture, Part part);

    // The notes (docx_writer_notes.cpp)
    QString noteReference(const Footnote& note);
    QString noteXml(const Footnote& note, int id, bool endnote);
    QString noteRuns(const NoteParagraph& paragraph, Part part);
    QString linkedRun(const QString& text, const QTextCharFormat& format, Part part);
    [[nodiscard]] QString notesXml(bool endnotes) const;

    // The comments (docx_writer_comments.cpp)
    QString commentEvents(const ExportText& text, int upTo, Part part);
    [[nodiscard]] QString commentsXml() const;
    [[nodiscard]] QString commentXml(const WordComment& comment) const;
    [[nodiscard]] QString commentsExtendedXml() const;

    // The sections and the headers and footers of their pages (docx_writer_sections.cpp)
    void prepareHeaders();
    QString headerRelationship(const QString& text);
    [[nodiscard]] bool evenAndOddHeaders() const;
    void endSection(size_t index);
    [[nodiscard]] QString sectionProperties(size_t index) const;
    [[nodiscard]] QString headerReferences(size_t index) const;

    // The tables of contents and figures and their bookmarks (docx_writer_contents.cpp)
    void collectHeadings();
    void collectTextHeadings(const ExportText& text, size_t item);
    void addHeading(int level, const QString& text, size_t item, int block);
    void writeContents(const ExportItem& item);
    void writeFigureList(const ExportText& text, bool topLevel);
    QString bookmarked(const QString& name, const QString& content);

    // The package (docx_writer_package.cpp)
    Relationships& relationshipsOf(Part part);
    [[nodiscard]] QString settingsXml() const;
    [[nodiscard]] QString contentTypesXml() const;
    std::vector<std::pair<QString, QByteArray>> packageFiles();

    const BookExport& m_book;
    ExportProgress m_progress;
    ImageStore m_images;
    double m_textWidth = 0.0;
    double m_textHeight = 0.0;
    std::vector<std::unique_ptr<ExportText>> m_texts;
    std::vector<bool> m_withTitle;  ///< Of each item: its title goes to the file

    QHash<QString, QString> m_styleIds;    ///< Word's id of each style of the book
    QHash<QString, QString> m_styleNames;  ///< Word's name of each style of the book

    QString m_body;
    qsizetype m_lastParagraphProperties = -1;  ///< Where the pPr of the last paragraph ends
    bool m_lastIsParagraph = false;            ///< The body ends with a paragraph (not a table)
    bool m_pageBreakPending = false;           ///< The next paragraph starts on a new page

    Relationships m_documentRels;
    Relationships m_footnoteRels;
    Relationships m_endnoteRels;
    Relationships m_commentRels;
    QHash<QByteArray, QString> m_mediaByHash;  ///< The media file of each picture's data
    std::vector<std::pair<QString, QByteArray>> m_media;
    QSet<QString> m_extensions;                ///< Of the media files
    QString m_footerRelationship;              ///< The footer with the page numbers; empty: none
    /// The running heads: the parts of the headers (their names and their XML), the header of
    /// each text, the empty one (the first page of a text, the pages of a part)
    std::vector<std::pair<QString, QString>> m_headerParts;
    QHash<QString, QString> m_headerOfText;  ///< The relationship of the header of a text
    std::vector<std::pair<QString, QString>> m_itemHeaders;  ///< Of each item: right, left pages
    QString m_emptyHeader;
    int m_nextDrawing = 1;
    int m_imagesWritten = 0;
    int m_missingImages = 0;

    std::vector<QString> m_abstractNums;
    std::vector<QString> m_nums;
    std::map<std::pair<size_t, int>, WordList> m_lists;  ///< Of each item and list of its text

    QStringList m_footnotes;
    QStringList m_endnotes;
    int m_nextNote = 1;
    int m_footnotesWritten = 0;
    int m_endnotesWritten = 0;
    std::vector<int> m_footnotesBefore;  ///< Of each item: how many footnotes Word gives before it
    std::vector<int> m_endnotesBefore;
    std::vector<int> m_footnotesIn;      ///< Of each item: how many footnotes it has
    std::vector<int> m_endnotesIn;

    std::vector<WordComment> m_comments;
    QHash<QString, int> m_commentIds;  ///< The comment of each annotation started
    QSet<QString> m_commentsEnded;     ///< The annotations whose comments ended

    int m_nextBookmark = 1;
    QHash<QPair<int, int>, QString> m_headingBookmarks;  ///< (item, block; -1 its title)
    std::vector<Heading> m_headings;
    QSet<QString> m_captionIds;  ///< The captions of the file (cross-references go to them)
};

}  // namespace kalahari::editor::exporting::docx

#endif  // KALAHARI_EDITOR_DETAIL_DOCX_WRITER_INTERNAL_H
