// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_pages.h
/// @brief The pages of a book as the page view of the editor shows them, for a PDF file and
///        for a printer
///
/// Each item of the export (BookExport) is laid out as the editor lays out a text in the page
/// view (KalahariTextDocumentLayout with its page flow, EditorRenderPipeline): the same line
/// and page breaks, the footnotes at the bottom of the pages, the header rows of the tables
/// repeated, the mirror margins. The look comes from the book's styles, as in a Word document:
/// the font of Normal and its size, the sizes, spacing and indents of the styles; the colors
/// are those of the light paper (Settings > Editor > Colors), also when the editor shows the
/// dark one. The pages are numbered through the book, each text starts on a new page or goes
/// on after the one before it (BookExport::textsOnNewPage), with mirror margins on a right
/// page unless it starts on a left one (a page left empty before it). A spread takes a left
/// page and the right one after it, always (a page left empty before it when needed). Above
/// the text the running head, below it the number of the page.

#ifndef KALAHARI_EDITOR_BOOK_PAGES_H
#define KALAHARI_EDITOR_BOOK_PAGES_H

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/render_context.h>

#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <memory>
#include <optional>
#include <vector>

class QPainter;

namespace kalahari::editor {

class ImageStore;

/// @brief A place in the book: a page (from 0) and a point on it, in points from its top left
struct PagePlace {
    int page = -1;  ///< -1: none
    QPointF point;  ///< On the page
};

/// @brief A heading of the book: a bookmark of a PDF, a line of the table of contents
struct PageHeading {
    int level = 1;     ///< 1 to 3: the level of its style (a part's and a chapter's title too)
    QString text;      ///< As it reads
    PagePlace place;   ///< The top of its first line
};

/// @brief A link on a page to a place of the book: a line of the table of contents, a
///        cross-reference to a caption
struct PageLink {
    int page = 0;      ///< The page it is on
    QRectF rect;       ///< Where, in points from the page's top left
    PagePlace target;  ///< Where it goes
};

/// @brief An annotation on a page: a comment of a PDF
struct PageComment {
    int page = 0;           ///< The page of its fragment's start
    QPointF point;          ///< The top left of its fragment's start, in points
    Annotation annotation;  ///< Its kind, text, author and date
};

/// @brief A spread of the book: its two pages, a left and a right one
struct PageSpread {
    QString elementId;  ///< Its element
    QString title;      ///< As the Navigator gives it
    int page = 0;       ///< Its left page, from 0 (an odd index: page 1 is a right page)
};

/// @brief The pages of a book, laid out as the page view does
class BookPages {
public:
    /// @brief How the pages show the text
    struct Options {
        /// The links of the text stay links (a PDF to read or to archive); false: their text
        /// only, as on paper (a printer, a PDF for a print shop)
        bool links = true;
    };

    /// @brief The pages of @p book (which must outlive them); layOut() fills them
    explicit BookPages(const BookExport& book, const Options& options);
    /// @brief Frees the items of the pages
    ~BookPages();

    BookPages(const BookPages&) = delete;
    BookPages& operator=(const BookPages&) = delete;
    BookPages(BookPages&&) = delete;
    BookPages& operator=(BookPages&&) = delete;

    /// @brief Lay the book out on its pages (the numbers of the table of contents too)
    /// @param progress Reports the progress, 0-100; empty: none
    void layOut(const ExportProgress& progress = {});

    /// @brief The pages of the book
    [[nodiscard]] int pageCount() const;

    /// @brief The size of a page, in points
    [[nodiscard]] QSizeF pageSize() const;

    /// @brief Draw a page with its running head and its number
    /// @param painter Its origin at the top left of the page, its units points
    /// @param page From 0
    void paint(QPainter* painter, int page) const;

    /// @brief Whether a page is left empty: the next text starts on a right page
    [[nodiscard]] bool isBlank(int page) const;

    /// @brief The page a place of a text is on (the cursor's in its editor)
    /// @param elementId The text's element (empty: a file outside the book, the only item)
    /// @param position A position in the text as its editor has it
    /// @return From 0; -1 when the text is not in the book
    [[nodiscard]] int pageAt(const QString& elementId, int position) const;

    /// @brief The headings of the book in reading order: the titles of its items (without the
    ///        table of contents) and the headings of its texts
    [[nodiscard]] const std::vector<PageHeading>& headings() const { return m_headings; }

    /// @brief The links to places of the book (Options::links): the lines of the tables of
    ///        contents, the cross-references
    [[nodiscard]] const std::vector<PageLink>& links() const { return m_links; }

    /// @brief The annotations of the texts, in reading order
    [[nodiscard]] const std::vector<PageComment>& comments() const { return m_comments; }

    /// @brief The spreads of the book, in reading order
    [[nodiscard]] const std::vector<PageSpread>& spreads() const { return m_spreads; }

    /// @brief The number of images on the pages
    [[nodiscard]] int images() const { return m_images; }
    /// @brief The number of images whose files are missing (left out)
    [[nodiscard]] int missingImages() const { return m_missingImages; }

private:
    struct Item;
    class Collector;

    /// @brief A page of the book: the pages of the items on it (two when a text goes on
    ///        after another on its last page)
    struct Page {
        std::vector<std::pair<size_t, int>> parts;  ///< Item, its page
        bool blank = false;
    };

    /// @brief The pages: their font, their typography, their sizes and margins
    void setUpPages();

    /// @brief Build the document of an item with its title and its text (the table of
    ///        contents with the pages of the headings found so far)
    void build(size_t index);

    /// @brief build(): an item's document, its layout and its pipeline, without content
    void setUpDocument(Item& item) const;

    /// @brief Build the tables of contents again
    void buildContents();

    /// @brief The headings of the texts (their places come from collect())
    void findHeadings();

    /// @brief findHeadings(): the title of an item as a heading
    void addTitleHeading(size_t index);

    /// @brief findHeadings(): the headings of an item's text
    void addTextHeadings(size_t index);

    /// @brief The pages of the headings
    [[nodiscard]] std::vector<int> headingPages() const;

    /// @brief Put the items on the pages of the book, each laid out where it starts
    void place();

    /// @brief place(): where a text goes on on the last page of the item before it;
    ///        std::nullopt: it starts on a new page
    [[nodiscard]] std::optional<double> goOnTop(size_t index) const;

    /// @brief place(): a spread on a left page from @p start and the right one after it
    void placeSpread(size_t index, int start);

    /// @brief place(): a text on the pages from @p start, its first line at @p top
    void placeText(size_t index, int start, double top);

    /// @brief The headings, the links and the annotations on the pages
    void collect();

    /// @brief The KML of the table of contents: a table without borders, a heading a row, its
    ///        page on the right
    [[nodiscard]] QString contentsKml() const;

    /// @brief The place on the book's pages of a point of an item (document coordinates)
    [[nodiscard]] PagePlace placeOf(const Item& item, const QPointF& point) const;

    /// @brief The left margin of a page of the book, in document units
    [[nodiscard]] double leftMarginOf(int page) const;

    /// @brief Draw the running head and the number of a page
    void paintMargins(QPainter* painter, int page) const;

    /// @brief Draw a page of a spread: its half of the picture, its caption on the right one
    void paintSpread(QPainter* painter, const Item& item, bool right) const;

    const BookExport& m_book;
    Options m_options;
    std::shared_ptr<ImageStore> m_store;  ///< The files of the images, for every item
    RenderContext m_context;      ///< Of the pages, the first one a right page (computed)
    std::vector<std::unique_ptr<Item>> m_items;
    std::vector<Page> m_pages;
    std::vector<PageHeading> m_headings;
    std::vector<std::pair<size_t, int>> m_headingBlocks;  ///< Of each heading: item, block
    std::vector<int> m_contentsPages;  ///< The pages the tables of contents show
    std::vector<PageLink> m_links;
    std::vector<PageComment> m_comments;
    std::vector<PageSpread> m_spreads;
    int m_images = 0;
    int m_missingImages = 0;
    double m_dpi = DEFAULT_DPI;  ///< The document units of an inch (the layout's pixels)
    double m_pitch = 0.0;        ///< From the top of a page's text area to the next one's
    double m_textHeight = 0.0;   ///< Of a page's text area
    double m_goOnRoom = 0.0;     ///< A text goes on after another when so much room is left
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_BOOK_PAGES_H
