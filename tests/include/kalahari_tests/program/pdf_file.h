// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file pdf_file.h
/// @brief A PDF file as a reader of PDF shows it, for the tests of the whole program: its
///        pages, the letters on them with their look, the lines drawn, the colour behind the
///        letters, its bookmarks, its annotations, its properties and how the reader is to
///        show its pages
///
/// The file is read by PDFium, as the readers of PDF read it, independently of the program's
/// own PDF writer. What PDFium does not give, the reader reads in the file as it is written:
/// the dictionary of its catalog (how the reader shows the pages) and its XMP packet (the
/// standard of the file).

#ifndef KALAHARI_TESTS_PROGRAM_PDF_FILE_H
#define KALAHARI_TESTS_PROGRAM_PDF_FILE_H

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>

#include <memory>

namespace kalahari::test {

/// @brief A letter drawn on a page of a PDF file, as a reader of PDF draws it
struct PdfLetter {
    QChar letter;          ///< The letter
    int page = -1;         ///< The page it is on, from 0
    QRectF box;            ///< Where it is drawn, in points from the bottom left of the page
    double baseline = 0;   ///< The height of its baseline on the page, in points
    double start = 0;      ///< Where it starts along its baseline (its origin), in points
    double advance = 0;    ///< Its width in its font: where the next letter starts unspaced
    double size = 0;       ///< The size of its letters, in points
    QColor color;          ///< Its colour
    QString font;          ///< The name of its font, as the file has it ("DejaVuSerif-Bold")
    bool embedded = false; ///< Its font is in the file, so that every reader draws it alike
    bool bold = false;     ///< Drawn bold: in a bold font, or with the outline of its strokes
    bool slanted = false;  ///< Drawn slanted: in an italic or oblique font, or skewed
};

/// @brief A bookmark of a PDF file: a title of its outline, which a reader shows beside the
///        pages
struct PdfBookmark {
    QString title;  ///< Its title
    int level = 0;  ///< How deep it is: 0 at the top, 1 under a bookmark of the top
};

/// @brief What an annotation of a page is
enum class PdfAnnotationKind {
    Link,     ///< A link: an area of the page that goes to an address or a page
    Comment,  ///< A comment (a note, /Text) beside the text
    Other,    ///< Any other
};

/// @brief An annotation of a page of a PDF file
struct PdfAnnotation {
    int page = -1;  ///< Its page, from 0
    PdfAnnotationKind kind = PdfAnnotationKind::Other;  ///< What it is
    QString text;     ///< The text of a comment (/Contents)
    QString author;   ///< Who wrote a comment (/T)
    QString address;  ///< The address a link goes to; empty: none
    int target = -1;  ///< The page a link goes to, from 0; -1: none
};

/// @brief A PDF file as a reader of PDF shows it
class PdfFile {
public:
    /// @brief The file @p path, which a reader of PDF opens
    explicit PdfFile(const QString& path);
    /// @brief Closes the file
    ~PdfFile();
    PdfFile(const PdfFile&) = delete;
    PdfFile& operator=(const PdfFile&) = delete;
    PdfFile(PdfFile&&) = delete;
    PdfFile& operator=(PdfFile&&) = delete;

    /// @brief How many pages it has
    [[nodiscard]] int pageCount() const;

    /// @brief The text of page @p page as a reader copies it: its lines, ended by "\n"
    [[nodiscard]] QString text(int page) const;

    /// @brief The letters drawn on page @p page, in their order, without the spaces
    [[nodiscard]] QList<PdfLetter> letters(int page) const;

    /// @brief The letters @p text drawn right after the letters @p after, the first on the
    ///        pages, as a reader of PDF finds them: without the spaces of either, small and
    ///        capital letters alike; empty without them
    [[nodiscard]] QList<PdfLetter> lettersOf(const QString& text,
                                             const QString& after = QString()) const;

    /// @brief Whether a line is drawn along the whole of @p letters (letters of one line of
    ///        a page), between @p from and @p to of their height over their baseline: an
    ///        underline is under it (-0.5 to 0.15), a line through them in their middle
    [[nodiscard]] bool lined(const QList<PdfLetter>& letters, double from, double to) const;

    /// @brief The colour behind @p letters (letters of one page), as a reader draws the page:
    ///        that of most of the room of their boxes that their strokes leave; white on a
    ///        page without a colour of its own, invalid without letters
    [[nodiscard]] QColor behind(const QList<PdfLetter>& letters) const;

    /// @brief Its bookmarks, in their order: each one followed by those under it
    [[nodiscard]] QList<PdfBookmark> bookmarks() const;

    /// @brief The annotations of its pages, in their order
    [[nodiscard]] QList<PdfAnnotation> annotations() const;

    /// @brief Its property @p key ("Title", "Author"), as a reader shows it in the
    ///        properties of the file; empty without it
    [[nodiscard]] QString property(const char* key) const;

    /// @brief The language of its text (/Lang of its catalog); empty without one
    [[nodiscard]] QString language() const;

    /// @brief Page @p page drawn @p width pixels wide, as a reader shows it, on white
    [[nodiscard]] QImage picture(int page, int width) const;

    /// @brief The dictionary of its catalog as the file has it last (an update of a file
    ///        writes it anew at its end): "/PageLayout /TwoPageRight" says how a reader shows
    ///        the pages; empty when the file keeps it in a stream of objects
    [[nodiscard]] QByteArray catalog() const;

    /// @brief Its XMP packet (its metadata of the standards of PDF it keeps: PDF/A, PDF/X),
    ///        found as the XMP specification lets a reader find it in any file; empty
    ///        without one
    [[nodiscard]] QString xmp() const;

    /// @brief The name a PDF file gives the regular face of the font @p family the computer
    ///        has, as the letters drawn in it have it (PdfLetter::font): its PostScript name
    ///        (name 6 of its table "name"); empty without one
    [[nodiscard]] static QString fontName(const QString& family);

private:
    struct Private;
    std::unique_ptr<Private> m_pdf;  ///< The file, open in PDFium
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_PDF_FILE_H
