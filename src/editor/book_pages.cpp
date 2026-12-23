// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_pages.cpp
/// @brief The pages of a book as the page view of the editor shows them, for a PDF file and
///        for a printer: the items laid out and put on the pages, the pages drawn

#include <kalahari/editor/book_pages.h>

#include "kalahari/editor/detail/book_pages_internal.h"
#include <kalahari/core/page_start.h>
#include <kalahari/editor/book_export.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_render_pipeline.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/image_store.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/spread_look.h>
#include <kalahari/editor/view_modes.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The running head and the page number are smaller than the text, as in the page view
constexpr double MARGIN_TEXT_SCALE = 0.8;

/// The letters of the running head (capitals) a little apart, in percent of their width
constexpr double RUNNING_HEAD_SPACING = 108.0;

/// A text goes on on the last page of the one before it when so many lines of Normal fit
/// under it
constexpr double LINES_TO_GO_ON = 3.0;

/// How often the pages are laid out again for the page numbers of the tables of contents:
/// the numbers move only when the table takes another number of pages
constexpr int CONTENTS_PASSES = 3;

/// The tab stops every so many centimetres, as Word has them
constexpr double TAB_CENTIMETRES = 1.25;

/// The progress of the layout, in percent, when its texts are laid out
constexpr int TEXTS_LAID_OUT = 60;

/// The progress of the layout, in percent, when the pages of its tables of contents are known
constexpr int CONTENTS_LAID_OUT = 90;

/// @brief A number of a style's properties; @p fallback when it has none
double numberOf(const QVariantMap& properties, const char* name, double fallback) {
    bool ok = false;
    const double value = properties.value(QLatin1String(name)).toDouble(&ok);
    return ok ? value : fallback;
}

/// @brief The typography of every paragraph: Normal's line height, space after and first-line
///        indent (the editor's settings play no part), the tab stops as Word has them
LayoutTypography bookTypography(const QVariantMap& normal, double dpi) {
    const double pixelsPerPoint = dpi / POINTS_PER_INCH;
    LayoutTypography typography;
    const double lineHeight = numberOf(normal, "lineHeight", 1.0);
    typography.lineSpacing = lineHeight > 0.0 ? lineHeight : 1.0;
    typography.paragraphSpacing =
        std::max(0.0, numberOf(normal, "spaceAfter", 0.0)) * pixelsPerPoint;
    typography.firstLineIndent = numberOf(normal, "firstLineIndent", 0.0) * pixelsPerPoint;
    typography.tabStops = TabStops::Indent;
    typography.tabIndent = TAB_CENTIMETRES / CENTIMETRES_PER_INCH * dpi;
    return typography;
}

/// @brief The colors a printed page is drawn in: the light paper's, without what only the
///        screen shows (the faint lines of a table without borders, the background of a field)
RenderColors printColors(const EditorColors& colors) {
    RenderColors result;
    const EditorColorMode light = EditorColorMode::Light;
    result.text = colors.textColor(light);
    result.background = colors.background(light);
    result.inactiveText = result.text;
    result.link = colors.linkColor(light);
    result.tableLines = colors.tables.linesLight;
    result.tableHeader = colors.tables.headerLight;
    result.tableGridlines = QColor(Qt::transparent);
    result.field = QColor(Qt::transparent);
    result.brokenField = QColor(Qt::transparent);
    return result;
}

/// @brief A line of text in the middle of an area of a margin (document coordinates), laid
///        out as the text of the page is: its size does not depend on the painter's device
void drawMarginLine(QPainter* painter, const QString& text, const QFont& font, const QRectF& area) {
    QTextLayout layout(text, font);
    QTextOption option(Qt::AlignHCenter);
    option.setWrapMode(QTextOption::NoWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    QTextLine line = layout.createLine();
    if (!line.isValid()) {
        layout.endLayout();
        return;
    }
    line.setLineWidth(area.width());
    layout.endLayout();
    layout.draw(painter, QPointF(area.left(), area.top() + ((area.height() - line.height()) / 2)));
}

/// @brief With mirror margins, whether a text that @p start says where it starts waits for
///        its side: the page of index @p page is not on it (a right page has an even index);
///        a text that starts on the next page waits for none
bool waitsForItsSide(core::PageStart start, int page) {
    return start != core::PageStart::Next && (page % 2 == 1) != (start == core::PageStart::Left);
}

/// @brief The running head of a page of an item: of the book (BookExport::runningHead), its
///        left and right pages alike or not
QString runningHeadOf(const BookExport& book, const ExportItem& item, bool leftPage) {
    switch (book.runningHead) {
        case RunningHead::None:
            break;
        case RunningHead::AuthorAndTitle:
            return (leftPage ? book.author : book.title).simplified();
        case RunningHead::TitleAndChapter:
            return (leftPage ? book.title : item.title).simplified();
        case RunningHead::Chapter:
            return item.title.simplified();
    }
    return {};
}

}  // namespace

// =============================================================================
// The pages
// =============================================================================

BookPages::BookPages(const BookExport& book, const Options& options)
    : m_book(book), m_options(options) {}

BookPages::~BookPages() = default;

void BookPages::layOut(const ExportProgress& progress) {
    m_items.clear();
    m_pages.clear();
    m_headings.clear();
    m_links.clear();
    m_comments.clear();
    setUpPages();
    m_store = std::make_shared<ImageStore>();
    m_store->setFolder(m_book.imagesFolder);
    m_store->setOutsideFiles(m_book.pictures);

    // The texts first, then the tables of contents with their headings
    for (const ExportItem& source : m_book.items) {
        auto item = std::make_unique<Item>();
        item->source = &source;
        m_items.push_back(std::move(item));
    }
    const size_t count = m_items.size();
    for (size_t index = 0; index < count; ++index) {
        if (m_items[index]->contents()) {
            continue;
        }
        build(index);
        if (progress) {
            progress(static_cast<int>(TEXTS_LAID_OUT * (index + 1) / std::max<size_t>(1, count)));
        }
    }
    findHeadings();
    buildContents();
    place();
    collect();
    // The tables of contents with the pages of the headings, until the pages stay
    const bool contents =
        std::ranges::any_of(m_items, [](const auto& item) { return item->contents(); });
    for (int pass = 1; contents && pass < CONTENTS_PASSES && headingPages() != m_contentsPages;
         ++pass) {
        m_contentsPages = headingPages();
        buildContents();
        place();
        collect();
    }
    if (progress) {
        progress(CONTENTS_LAID_OUT);
    }
}

void BookPages::setUpPages() {
    // The document units are the layout's pixels: those of the font's points
    QFont font(m_book.fontFamily.isEmpty() ? QFont().family() : m_book.fontFamily);
    const double normalPoints = numberOf(m_book.styles.normal().properties, "fontSize",
                                         DEFAULT_NORMAL_POINT_SIZE);
    font.setPointSizeF(normalPoints > 0.0 ? normalPoints : DEFAULT_NORMAL_POINT_SIZE);
    m_dpi = QFontMetricsF(font).fontDpi();

    // The page in every item's pipeline: the sheet at 100%, no gap, no shadow, no numbers
    RenderContext context;
    context.screenDpi = m_dpi;
    context.paperScale = 1.0;
    context.zoomFactor = 1.0;
    context.font = font;
    context.typography = bookTypography(m_book.styles.normal().properties, m_dpi);
    context.colors = printColors(m_book.colors);
    context.viewMode = ViewMode::Page;
    const ExportPage& page = m_book.page;
    context.pageMode.pageSize =
        QSizeF(page.width * POINTS_PER_MILLIMETRE, page.height * POINTS_PER_MILLIMETRE);
    context.pageMode.marginsMm = page.mirrored
                                     ? QMarginsF(page.inner, page.top, page.outer, page.bottom)
                                     : QMarginsF(page.left, page.top, page.right, page.bottom);
    context.pageMode.pageSpacing = 0.0;
    context.pageMode.showPageBreaks = false;
    context.pageMode.showPageNumbers = false;
    context.pageMode.mirrorMargins = page.mirrored;
    context.cursor.visible = false;
    context.viewportSize = QSizeF(context.pageMode.pageSize.width() * m_dpi / POINTS_PER_INCH,
                                  context.pageMode.pageSize.height() * m_dpi / POINTS_PER_INCH);
    EditorRenderPipeline probe;  // the page's sizes, as every item's pipeline has them
    probe.configure(context);
    m_context = probe.context();
    const RenderContext::Computed& computed = m_context.computed;
    m_pitch = computed.pagePitch;
    m_textHeight = computed.textAreaHeight;
    m_goOnRoom =
        LINES_TO_GO_ON * QFontMetricsF(font).lineSpacing() * m_context.typography.lineSpacing;
}

void BookPages::buildContents() {
    for (size_t index = 0; index < m_items.size(); ++index) {
        if (m_items[index]->contents()) {
            build(index);
        }
    }
}

std::vector<int> BookPages::headingPages() const {
    std::vector<int> pages;
    pages.reserve(m_headings.size());
    for (const PageHeading& heading : m_headings) {
        pages.push_back(heading.place.page);
    }
    return pages;
}

void BookPages::place() {
    m_pages.clear();
    m_spreads.clear();
    for (size_t index = 0; index < m_items.size(); ++index) {
        Item& item = *m_items[index];
        const std::optional<double> top = goOnTop(index);
        item.goesOn = top.has_value();
        int start = static_cast<int>(m_pages.size()) - (item.goesOn ? 1 : 0);

        // With mirror margins a text starts on a right page (an even index) or a left one: the
        // page before it is left empty when needed; or on the next page
        if (!item.goesOn && index > 0 && m_book.textsOnNewPage && m_book.page.mirrored &&
            waitsForItsSide(item.source->start, start)) {
            m_pages.push_back(Page{.parts = {}, .blank = true});
            ++start;
        }
        if (item.spread()) {
            placeSpread(index, start);
        } else {
            placeText(index, start, top.value_or(0.0));
        }
    }
}

std::optional<double> BookPages::goOnTop(size_t index) const {
    // A text goes on after the one before it on its last page (without new pages for the
    // texts), when the page has room for a few lines and no footnotes at its bottom
    if (index == 0 || m_book.textsOnNewPage || m_pages.empty() || m_items[index]->spread() ||
        m_items[index - 1]->spread()) {
        return std::nullopt;
    }
    const Item& before = *m_items[index - 1];
    const int last = before.pages - 1;
    const double bottom = before.layout->contentBottom() - (last * m_pitch);
    if (before.layout->pageNotesHeight(last) > 0.0 || bottom + m_goOnRoom > m_textHeight) {
        return std::nullopt;
    }
    return std::ceil(std::max(0.0, bottom));
}

void BookPages::placeSpread(size_t index, int start) {
    // A spread on a left page (an odd index) and the right one after it, always: its picture
    // goes across the fold
    Item& item = *m_items[index];
    if (start % 2 == 0) {
        m_pages.push_back(Page{.parts = {}, .blank = true});
        ++start;
    }
    item.firstPage = start;
    item.pages = 2;
    m_pages.push_back(Page{.parts = {{index, 0}}, .blank = false});
    m_pages.push_back(Page{.parts = {{index, 1}}, .blank = false});
    m_spreads.push_back(PageSpread{
        .elementId = item.source->elementId, .title = item.source->title, .page = start});
}

void BookPages::placeText(size_t index, int start, double top) {
    // The margins of its first page: the inner one on the left of a right page
    Item& item = *m_items[index];
    RenderContext context = item.pipeline->context();
    const ExportPage& page = m_book.page;
    if (page.mirrored) {
        const bool right = start % 2 == 0;
        context.pageMode.marginsMm = QMarginsF(right ? page.inner : page.outer, page.top,
                                               right ? page.outer : page.inner, page.bottom);
    }
    context.pageMode.firstPageTop = top;
    item.pipeline->configure(context);
    item.layout->layoutPendingBlocks();
    item.firstPage = start;
    item.pages = std::max(1, item.pipeline->pageCount());
    for (int itemPage = 0; itemPage < item.pages; ++itemPage) {
        if (itemPage == 0 && item.goesOn) {
            m_pages.back().parts.emplace_back(index, 0);
        } else {
            m_pages.push_back(Page{.parts = {{index, itemPage}}, .blank = false});
        }
    }
}

double BookPages::leftMarginOf(int page) const {
    // The pages of the probe: its first one is a right page
    const RenderContext::Computed& computed = m_context.computed;
    return m_book.page.mirrored && page % 2 == 1 ? computed.marginRight : computed.marginLeft;
}

// =============================================================================
// What the pages show
// =============================================================================

int BookPages::pageCount() const {
    return static_cast<int>(m_pages.size());
}

QSizeF BookPages::pageSize() const {
    return m_context.pageMode.pageSize;
}

bool BookPages::isBlank(int page) const {
    return page >= 0 && page < pageCount() && m_pages[static_cast<size_t>(page)].blank;
}

void BookPages::paint(QPainter* painter, int page) const {
    if (painter == nullptr || page < 0 || page >= pageCount()) {
        return;
    }
    painter->save();
    const double scale = POINTS_PER_INCH / m_dpi;
    painter->scale(scale, scale);
    for (const auto& [index, itemPage] : m_pages[static_cast<size_t>(page)].parts) {
        const Item& item = *m_items[index];
        if (item.spread()) {
            paintSpread(painter, item, itemPage == 1);
        } else {
            item.pipeline->renderPrintedPage(painter, itemPage);
        }
    }
    paintMargins(painter, page);
    painter->restore();
}

void BookPages::paintSpread(QPainter* painter, const Item& item, bool right) const {
    // The pages of the book in millimetres: the picture keeps within the top, bottom and outer
    // margins (without mirror margins the wider of the left and right ones)
    const ExportPage& page = m_book.page;
    SpreadPage pages;
    pages.size = QSizeF(page.width, page.height);
    pages.top = page.top;
    pages.bottom = page.bottom;
    pages.outer = page.mirrored ? page.outer : std::max(page.left, page.right);
    SpreadPaint paint;
    paint.dpi = m_dpi;
    paint.paper = m_context.colors.background;
    paint.text = m_context.colors.text;
    paint.font = m_context.font;
    paintSpreadPage(painter, item.source->spread, pages, item.picture, right, paint);
}

void BookPages::paintMargins(QPainter* painter, int page) const {
    const Page& shown = m_pages[static_cast<size_t>(page)];
    if (shown.blank || shown.parts.empty()) {
        return;
    }
    // The text the page shows last; its first page opens it (as when another text starts on it)
    const Item& item = *m_items[shown.parts.back().first];
    // Both pages of a spread are alike: its numbers and running head on both, or on neither
    const bool opening =
        !item.spread() &&
        std::ranges::any_of(shown.parts, [](const auto& part) { return part.second == 0; });
    // Neither on the pages of a part's title nor on those of a text without a title (the
    // title page, the copyright page, the dedication, the motto)
    const bool text = item.spread() ? item.source->spread.pageNumbers
                                    : item.source->kind != ExportItemKind::Group &&
                                          !item.source->title.trimmed().isEmpty();
    if (!text) {
        return;
    }

    const RenderContext::Computed& computed = m_context.computed;
    const double left = leftMarginOf(page);
    QFont font = m_context.font;
    font.setPointSizeF(font.pointSizeF() * MARGIN_TEXT_SCALE);
    painter->save();
    painter->setPen(m_context.colors.text);

    // The running head above the text, not on the first page of a text
    const QString head = runningHeadOf(m_book, *item.source, page % 2 == 1);
    if (!opening && !head.isEmpty()) {
        QFont headFont = font;
        headFont.setCapitalization(QFont::AllUppercase);
        headFont.setLetterSpacing(QFont::PercentageSpacing, RUNNING_HEAD_SPACING);
        const QRectF area(left, 0.0, computed.textWidth, computed.marginTop);
        drawMarginLine(painter,
                       QFontMetricsF(headFont).elidedText(head, Qt::ElideRight, area.width()),
                       headFont, area);
    }

    // The number of the page below the text
    if (m_book.page.pageNumbers) {
        const QRectF area(left, computed.marginTop + m_textHeight, computed.textWidth,
                          computed.pageHeightPixels - computed.marginTop - m_textHeight);
        drawMarginLine(painter, QString::number(page + 1), font, area);
    }
    painter->restore();
}

}  // namespace kalahari::editor
