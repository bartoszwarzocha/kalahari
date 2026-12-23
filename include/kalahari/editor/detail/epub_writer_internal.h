// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file epub_writer_internal.h
/// @brief The writer of the files of an EPUB e-book, shared by its sources: the documents of
///        the texts, their look, and the package (not part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_EPUB_WRITER_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_EPUB_WRITER_INTERNAL_H

#include "kalahari/editor/detail/book_export_internal.h"
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_tables.h>

#include <QByteArray>
#include <QHash>
#include <QLatin1StringView>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTextBlock>
#include <QTextCharFormat>

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

class QTextTable;
class QTextTableCell;

namespace kalahari::editor::exporting::epub {

/// @brief The folder of the documents of the texts in the publication; the others (the
///        navigation document, the images, the styles) are in the folder of the publication
inline constexpr QLatin1StringView TEXTS_FOLDER{"text/"};

/// @brief A number of CSS: at most three decimals, without trailing zeros
QString cssNumber(double value);

/// @brief A length of CSS in em: @p points of a text of @p size points
QString emOf(double points, double size);

/// @brief A name of a font as a string of CSS
QString cssString(const QString& text);

/// @brief A name of XML (an id, a class) from a text: its letters and digits of ASCII, hyphens
///        and underscores, the other characters underscores
QString xmlName(const QString& prefix, const QString& text);

/// @brief The language of the book as a tag of XML; "und" (undetermined) for none
QString languageTag(const QString& code);

/// @brief A heading of the book: a line of the table of contents
struct NavHeading {
    int level = 1;   ///< 1 to HEADING_LEVELS
    QString text;    ///< As the table of contents shows it
    QString target;  ///< Its document and its id: "text/item-003.xhtml#h4"
};

/// @brief A note written after its text or at the end of the book
struct WrittenNote {
    NoteKind kind = NoteKind::Footnote;  ///< A footnote or an endnote
    QString id;                          ///< Its id
    QString reference;                   ///< Its number in the text: "text/item-003.xhtml#r4"
    QString number;                      ///< As the text shows it
    QStringList content;                 ///< Its paragraphs as XHTML
};

/// @brief A list open while the paragraphs are written
struct OpenList {
    int id = 0;            ///< The list of the editor
    int level = 0;         ///< Its level, from 0
    bool numbered = true;  ///< <ol>; false: <ul>

    /// @brief Whether a numbered item (@p itemNumbered: not a bullet) goes in this list or in
    ///        one inside it: at its level of the same list and kind, or deeper
    [[nodiscard]] bool holds(const ListItem& item, bool itemNumbered) const {
        return level < item.level ||
               (level == item.level && numbered == itemNumbered && id == item.id);
    }
};

/// @brief A file of the publication besides its documents: an image, a font
struct Resource {
    QString id;          ///< Its id in the manifest
    QString href;        ///< From the folder of the publication
    QString mediaType;   ///< "image/png", "font/ttf"...
    QString properties;  ///< Of its item of the manifest ("cover-image"); empty: none
};

/// @brief A variant of a font of the book: regular, bold, italic or both
struct FontVariant {
    bool bold = false;     ///< Its weight bold; false: normal
    bool italic = false;   ///< Its style italic; false: normal
    const char* name = "";  ///< In the name of its file: "bold-italic"
};

/// @brief A number in the name of a file: three digits at least, zeros before it ("007")
QString fileNumber(size_t number);

/// @brief The writer of the files of the e-book
class EpubWriter {
public:
    /// @param fallbackTitle The title of a book without one: the name of the file
    EpubWriter(const BookExport& book, const QString& fallbackTitle, ExportProgress progress);

    /// @brief The files of the archive in their order
    std::vector<std::pair<QString, QByteArray>> build(ExportResult* result);

private:
    void prepare();
    /// @brief prepare(): a heading of an item (@p block -1: its title) in its document
    void addHeading(size_t index, int block, int level, const QString& heading);
    /// @brief prepare(): the headings of a text
    void addTextHeadings(size_t index);
    /// @brief prepare(): the documents of the numbers of the captions of a block
    void addCaptionFiles(const ExportText& text, const QTextBlock& block, const QString& file);
    QString fileOf(size_t index) const;
    QString href(const QString& target) const;
    QString document(const QString& title, const QString& body, const QString& file) const;
    double styleSize(const QString& style) const;
    QString styleCss() const;
    QString styleRules(const ParagraphStyle& style) const;
    QString contentsList() const;

    QString itemDocument(size_t index);
    /// @brief The blocks of a text: its tables, lists, objects, headings and paragraphs
    void writeText(const ExportText& text, size_t index, QString& out);
    /// @brief The blocks of a cell of a table: its lists, objects and paragraphs
    void writeCellBlocks(const ExportText& text, size_t index, const QTextTableCell& cell,
                         QString& out);
    /// @brief A block that is not in a table of the text (@p topLevel) or of a cell: an object,
    ///        a list item, a heading (of the text only) or a paragraph
    void writeBlock(const ExportText& text, size_t index, const QTextBlock& block, bool topLevel,
                    QString& out);
    void writeListItem(const ExportText& text, const QTextBlock& block, const ListItem& item,
                       QString& out);
    void writeObject(const ExportText& text, TextObject object, QString& out);
    void writeTable(const ExportText& text, size_t index, const QTextTable& table, QString& out);
    /// @brief writeTable(): the cell at @p row and @p column, unless another covers it
    /// @return The column after it
    int writeCell(const ExportText& text, size_t index, const QTextTable& table,
                  const TableShape& shape, int row, int column, QString& out);
    void closeLists(QString& out);
    QString paragraphOf(const ExportText& text, const QTextBlock& block, const QString& tag,
                        const QString& attributes, bool inList, const QString& lead = QString());
    QString inlineOf(const ExportText& text, const QTextBlock& block, double size, bool code);
    QString fieldOf(const Piece& piece, const QString& shown, bool ownLink);
    QString runOf(const QString& characters, const QTextCharFormat& format, double size,
                  bool code) const;
    QString noteReference(const Piece& piece);
    QStringList noteContent(const Footnote& note) const;
    QString notesOf(const std::vector<WrittenNote>& notes) const;
    QString imageOf(const ImageProperties& image);

    QString navDocument() const;
    QString ncx() const;
    QString packageDocument() const;
    QString packageMetadata() const;
    QString accessibilityMetadata() const;
    QString packageManifest() const;
    void addCover();
    void addFonts();
    bool addFont(const QString& family, const FontVariant& variant, QSet<QByteArray>& written);
    QString identifier() const;

    const BookExport& m_book;
    QString m_title;
    ExportProgress m_progress;
    ImageStore m_images;
    double m_textWidth = 0.0;
    double m_normalSize = DEFAULT_NORMAL_POINT_SIZE;

    std::vector<std::unique_ptr<ExportText>> m_texts;
    std::vector<bool> m_withTitle;
    std::vector<NavHeading> m_headings;
    QHash<QPair<int, int>, int> m_headingAt;  ///< (item, block; -1 its title): its heading
    QHash<QString, QString> m_captionFiles;   ///< The id of a caption's number: its document
    int m_contentsItem = -1;                  ///< The table of contents (the navigation document)

    QString m_file;                           ///< The document written now
    QSet<QString> m_ids;                      ///< The ids given in it
    std::vector<OpenList> m_lists;            ///< The lists open, the innermost last
    std::vector<WrittenNote> m_notes;         ///< The notes after the text written now
    std::vector<WrittenNote> m_bookEndnotes;  ///< The endnotes at the end of the book
    int m_nextNote = 1;

    std::vector<std::pair<QString, QByteArray>> m_files;  ///< From the folder of the publication
    std::vector<Resource> m_resources;
    std::vector<std::pair<QString, QString>> m_documents;  ///< Id and file of the spine's documents
    QHash<QByteArray, QString> m_imageByHash;              ///< A picture's file
    QString m_coverFile;
    QString m_fontCss;

    int m_imagesWritten = 0;
    int m_missingImages = 0;
    bool m_imagesWithoutText = false;  ///< An image (not an ornament) without alternative text
    bool m_coverMissing = false;
    bool m_fontNotEmbedded = false;
};

}  // namespace kalahari::editor::exporting::epub

#endif  // KALAHARI_EDITOR_DETAIL_EPUB_WRITER_INTERNAL_H
