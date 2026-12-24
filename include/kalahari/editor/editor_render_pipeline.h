// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_render_pipeline.h
/// @brief Unified rendering pipeline for BookEditor (OpenSpec #00043 Phase 12.1)
///
/// EditorRenderPipeline consolidates all rendering logic into a single class with
/// one entry point: render(painter, clipRect). This replaces the scattered rendering
/// paths in BookEditor, RenderEngine, and ViewportManager.
///
/// Pipeline stages:
/// 1. TEXT      - Get content from ITextSource (the QTextDocument)
/// 2. ATTRIBUTES - Apply RenderContext (font, colors, margins, scale)
/// 3. LAYOUT    - Calculate block positions (using KalahariTextDocumentLayout)
/// 4. RENDER    - Draw to painter (text, cursor, selection, overlays)

#ifndef KALAHARI_EDITOR_EDITOR_RENDER_PIPELINE_H
#define KALAHARI_EDITOR_EDITOR_RENDER_PIPELINE_H

#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_source_adapter.h>

#include <QHash>
#include <QIcon>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPolygonF>
#include <QRect>
#include <QTextLayout>

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

class QFontMetricsF;
class QPainter;
class QTextDocument;

namespace kalahari::editor {

// Forward declarations
class ViewportManager;
class SearchEngine;
class KalahariTextDocumentLayout;

/// @brief Unified rendering pipeline for the editor
///
/// EditorRenderPipeline provides a single entry point for all editor rendering.
/// It consolidates logic from RenderEngine, BookEditor::paintEvent, and ViewportManager
/// into a clean pipeline with defined stages.
///
/// Usage:
/// @code
/// // Setup pipeline
/// EditorRenderPipeline pipeline;
/// pipeline.setTextSource(std::make_unique<QTextDocumentSource>(doc));
///
/// RenderContext ctx;
/// ctx.colors.text = Qt::black;
/// pipeline.setContext(ctx);
///
/// // In paintEvent:
/// pipeline.render(&painter, event->rect());
/// @endcode
///
/// Key benefits:
/// - Single render() call replaces multiple painting paths
/// - All state centralized in RenderContext
/// - Clear separation of concerns (text source, attributes, layout, rendering)
/// - One mapping between document and widget coordinates for every view mode: the text
///   layout places the lines on the pages (page flow), the pipeline only offsets and
///   scales them (widget = origin + (document - scroll) * viewScale)
class EditorRenderPipeline : public QObject {
    Q_OBJECT

public:
    /// @brief Construct render pipeline
    /// @param parent Parent QObject
    explicit EditorRenderPipeline(QObject* parent = nullptr);

    /// @brief Destructor
    ~EditorRenderPipeline() override;

    EditorRenderPipeline(const EditorRenderPipeline&) = delete;
    EditorRenderPipeline& operator=(const EditorRenderPipeline&) = delete;
    EditorRenderPipeline(EditorRenderPipeline&&) = delete;
    EditorRenderPipeline& operator=(EditorRenderPipeline&&) = delete;

    // =========================================================================
    // Text Source (Stage 1)
    // =========================================================================

    /// @brief Set the text source
    /// @param source Text source adapter (takes ownership)
    void setTextSource(std::unique_ptr<ITextSource> source);

    /// @brief Get current text source
    /// @return Pointer to text source, or nullptr if not set
    [[nodiscard]] ITextSource* textSource() const { return m_textSource.get(); }

    // =========================================================================
    // Render Context (Stage 2)
    // =========================================================================

    /// @brief Set the complete render context
    /// @param context New rendering configuration
    void setContext(const RenderContext& context);

    /// @brief Get current render context
    /// @return Reference to current context
    [[nodiscard]] const RenderContext& context() const { return m_context; }

    /// @brief Get mutable context (for in-place modifications)
    /// @return Reference to context
    /// @note Call markDirty() after modifications
    RenderContext& context() { return m_context; }

    // =========================================================================
    // Context values, set as they are (applyInitialConfig() computes what depends on them)
    // =========================================================================

    /// @brief Get current zoom factor
    [[nodiscard]] double zoomFactor() const { return m_context.zoomFactor; }

    /// @brief Set view mode
    void setViewMode(ViewMode mode);

    /// @brief Set viewport size
    void setViewportSize(const QSizeF& size);

    /// @brief Set screen DPI for WYSIWYG page geometry
    /// @param dpi Logical screen DPI (from screen()->logicalDotsPerInch())
    void setScreenDpi(double dpi);

    // =========================================================================
    // Configuration (Phase 14: called when settings change)
    // =========================================================================

    /// @brief Configure pipeline with new context
    /// Called when view mode, zoom, appearance, or viewport changes.
    /// Performs ALL calculations once (DPI, margins, text width, page layout).
    /// @deprecated Use granular setters (Phase 15) for better performance
    void configure(const RenderContext& context);

    // =========================================================================
    // Granular Configuration (Phase 15: targeted updates)
    // =========================================================================
    // These setters update static configuration and recalculate ONLY
    // the values that depend on what changed. Much faster than configure().

    /// @brief Set base font (recalculates: typography; relayout)
    /// @param font User's selected font
    void setConfigFont(const QFont& font);

    /// @brief Set zoom level (recalculates: viewScale, view geometry; no relayout)
    /// @param factor Zoom factor (1.0 = 100%), clamped to [MIN_ZOOM_FACTOR, MAX_ZOOM_FACTOR]
    void setConfigZoom(double factor);

    /// @brief Set the widget pixels per layout pixel at zoom 100% (recalculates: viewScale;
    ///        see RenderContext::paperScale)
    void setConfigPaperScale(double scale);

    /// @brief Set the view typography (recalculates: typography)
    /// @param typography Line spacing, paragraph spacing and first-line indent; lengths
    ///                   in pixels at 100% zoom
    void setConfigTypography(const LayoutTypography& typography);

    /// @brief Set viewport size (recalculates: the page's place in the view; no relayout)
    /// @param size Widget size in pixels
    void setConfigViewportSize(const QSizeF& size);

    /// @brief Set page layout parameters (recalculates: pageLayout, textWidth)
    /// @param pageSize Page size in points (72 DPI)
    /// @param marginsMm Page margins in millimetres (of page 1)
    /// @param pageGap Gap between and around pages, in pixels at 100% zoom
    /// @param mirrorMargins Facing pages: in the page view pages 2, 4, ... have the left and
    ///        right margins of page 1 swapped
    void setConfigPageLayout(const QSizeF& pageSize, const QMarginsF& marginsMm, double pageGap,
                             bool mirrorMargins = false);

    /// @brief Make the page a text field, or a page again (PageModeConfig::fillsView;
    ///        recalculates: pageLayout, textWidth, and again whenever the view, the zoom or
    ///        the paper scale changes)
    void setConfigFillsView(bool fills);

    /// @brief Show or hide the page numbers (repaint only)
    void setConfigShowPageNumbers(bool show);

    /// @brief Set the number of the first page: its page in the whole book (repaint only)
    void setConfigFirstPageNumber(int number);

    /// @brief Set typewriter scrolling (recalculates: origin and scroll padding)
    /// @param enabled Keep the cursor line at a fixed height of the view
    /// @param focusPosition That height as a share of the view height (0 = top)
    void setConfigTypewriter(bool enabled, double focusPosition);

    /// @brief Turn Focus on or off: every paragraph but the cursor's is dimmed (repaint only)
    void setConfigFocus(bool enabled);

    /// @brief Show or hide the formatting marks over the text: ¶ · ° → ↵ ¬ (repaint only)
    void setConfigFormattingMarks(bool show);

    /// @brief Set the size of the annotations' marks (repaint only)
    /// @param scale 1: as the text's font asks; 2: twice as big
    void setConfigAnnotationMarkScale(double scale);

    /// @brief Set the numbers on the left margin (repaint only)
    void setConfigMarginNumbers(const MarginNumbers& numbers);

    /// @brief Whether the numbers on the margin painted last are out of date: blocks above
    ///        the view were laid out since (the numbers in the view go on from the lines
    ///        above it, estimated while they wait for layout)
    [[nodiscard]] bool marginNumbersOutdated() const;

    /// @brief Show or hide the frame around the text area of the pages (repaint only)
    /// @param show Whether the frame is drawn
    /// @param color Its color
    /// @param width Its width in pixels of the screen, at any zoom
    void setConfigTextFrameBorder(bool show, const QColor& color, int width);

    /// @brief Set the horizontal scroll offset in pixels (zoomed page wider than the view;
    ///        clamped to [0, maxScrollX()])
    void setConfigScrollX(double x);

    /// @brief Set the width of the vertical scroll bar over the view's right edge; the
    ///        page is centred, and scrolled sideways, in the width left of it
    void setConfigScrollBarWidth(double width);

    /// @brief Set the height of the bar over the view's top edge (the find/replace bar; 0
    ///        without one): the pages start below it, so that no line is hidden under it
    void setConfigTopBarHeight(double height);

    /// @brief Set colors (no recalculation, just marks dirty)
    /// @param colors Render colors (text, background, selection, etc.)
    void setConfigColors(const RenderColors& colors);

    /// @brief Set view mode (recalculates: page flow, view geometry)
    /// @param mode New view mode
    /// @note Every view has the page's width, margins and zoom, so the line breaks stay;
    ///       the text is laid out again for the page flow (lines placed on pages or not)
    void setConfigViewMode(ViewMode mode);

    /// @brief Apply initial configuration (called once after setup)
    /// Sets up initial state without full configure() overhead
    void applyInitialConfig();

    // =========================================================================
    // Lightweight updates (called frequently)
    // =========================================================================

    /// @brief Update scroll position only
    void updateScroll(double scrollY);

    // =========================================================================
    // Cursor & Selection
    // =========================================================================

    /// @brief Set cursor position
    void setCursorPosition(const CursorPosition& position);

    /// @brief Get cursor position
    [[nodiscard]] const CursorPosition& cursorPosition() const { return m_cursorPosition; }

    /// @brief Set cursor visibility
    void setCursorVisible(bool visible);

    /// @brief Set cursor blink state (BookEditor's blink timer drives it)
    void setCursorBlinkState(bool on);

    /// @brief Set cursor style (Line, Block, Underline)
    void setCursorStyle(CursorStyle style);

    /// @brief Set the width of the line cursor and the drop caret, in pixels
    ///
    /// The same at every zoom, like the caret of a word processor.
    void setCursorWidth(double width);

    /// @brief Set selection range
    void setSelection(const SelectionRange& selection);

    /// @brief Get selection range
    [[nodiscard]] const SelectionRange& selection() const { return m_selection; }

    /// @brief Check if there is an active selection
    [[nodiscard]] bool hasSelection() const;

    /// @brief Clear selection
    void clearSelection();

    /// @brief Get cursor rectangle in widget coordinates
    [[nodiscard]] QRectF cursorRect() const;

    /// @brief Rectangle of a caret line at a position, in widget coordinates
    [[nodiscard]] QRectF caretRect(const CursorPosition& position) const;

    /// @brief Rectangle of a place of the text, as tall as its line, in widget coordinates
    /// @param position The place
    /// @param afterText true: the place ends the text before it (as a fragment's end): at
    ///        the end of a wrapped line it is there, not at the start of the next line
    [[nodiscard]] QRectF placeRect(const CursorPosition& position, bool afterText) const;

    /// @brief The annotation whose mark is at a widget point (the visible paragraphs)
    /// @return Its id; empty when no mark is there
    [[nodiscard]] QString annotationMarkAt(const QPointF& point) const;

    /// @brief The mark at a widget point, with its annotation's text and author
    /// @return std::nullopt when no mark is there
    [[nodiscard]] std::optional<AnnotationMark> annotationMarkDetailsAt(const QPointF& point) const;

    /// @brief Set the marks beside the paragraphs and the icons they show, drawn in the color
    ///        of the text (repaint only)
    /// @param marks The marks; those of one paragraph side by side, the first nearest to the
    ///        text
    /// @param icons What the marks of each kind show (the paperclips, the scissors)
    /// @param cardIcons The signs of the cards, by ParagraphMark::icon (marks of the materials)
    void setParagraphMarks(std::vector<ParagraphMark> marks,
                           const QMap<ParagraphMarkKind, QIcon>& icons,
                           const QHash<QString, QIcon>& cardIcons = {});

    /// @brief The marks beside the paragraphs
    [[nodiscard]] const std::vector<ParagraphMark>& paragraphMarks() const {
        return m_paragraphMarks;
    }

    /// @brief The mark beside a paragraph at a widget point (the visible paragraphs)
    /// @return std::nullopt when no mark is there
    [[nodiscard]] std::optional<ParagraphMark> paragraphMarkAt(const QPointF& point) const;

    /// @brief Where the mark beside a paragraph is drawn, in widget coordinates: in the left
    ///        margin, beside its first line, left of the numbers on the margin when they are
    ///        shown (empty for a paragraph not laid out)
    /// @param slot Which of the marks of the paragraph: 0 nearest to the text, the next ones
    ///        further to the left
    [[nodiscard]] QRectF paragraphMarkRect(std::size_t paragraph, std::size_t slot = 0) const;

    /// @brief Show where dragged text would be dropped (std::nullopt hides it)
    ///
    /// Painted as a line caret in the cursor color, independent of the cursor's
    /// visibility and blinking.
    void setDropCaret(const std::optional<CursorPosition>& position);

    /// @brief Area the cursor is painted in (cursorRect() adjusted to the cursor style)
    ///
    /// Also the area to repaint when the cursor blinks or moves.
    [[nodiscard]] QRectF cursorPaintRect() const;

    // =========================================================================
    // Integration with other components
    // =========================================================================

    /// @brief Set viewport manager for scroll coordination
    /// @param viewport ViewportManager instance (not owned)
    void setViewportManager(ViewportManager* viewport);

    /// @brief Set search engine for highlight rendering
    /// @param engine SearchEngine instance (not owned)
    void setSearchEngine(SearchEngine* engine);

    /// @brief Highlight the word being read aloud
    /// @param paragraph Paragraph of the word
    /// @param offset First character of the word in the paragraph
    /// @param length Length of the word; 0 clears the highlight
    void setSpokenWord(int paragraph, int offset, int length);

    /// @brief Mark the repeated words the Repetitions panel finds
    /// @param marks The words, in any order; none clears the marks
    /// @param style A background under each word or a wave under it; the chosen ones are
    ///        framed as well
    void setRepetitionMarks(const std::vector<RepetitionMark>& marks, RepetitionMarkStyle style);

    // =========================================================================
    // What the view adds to the text
    // =========================================================================

    /// @brief Draws what a paragraph has in the room under its text (the cards of its
    ///        annotations)
    ///
    /// Called after the paragraph's text, with the painter in the paragraph's coordinates,
    /// zoomed as its text, and as faint as Focus makes the marks of a dimmed paragraph.
    using ParagraphDecorator = std::function<void(QPainter* painter, size_t paragraph)>;

    /// @brief Set what draws the room under the paragraphs (an empty one: nothing)
    void setParagraphDecorator(ParagraphDecorator decorator);

    /// @brief Draws what a page has besides its lines (its footnotes, the endnotes on it)
    ///
    /// Called after the text, in the page view only, with the painter at the top left of the
    /// page's text area, zoomed as its text.
    using PageDecorator = std::function<void(QPainter* painter, int page)>;

    /// @brief Set what draws on the pages besides their lines (an empty one: nothing)
    void setPageDecorator(PageDecorator decorator);

    /// @brief A fragment of the text shown in a color: a fill under it, a line along its
    ///        bottom (the fragment of the annotation whose card the mouse is on)
    struct FragmentHighlight {
        CursorPosition start;  ///< Where it starts
        CursorPosition end;    ///< Where it ends
        QColor fill;           ///< Under the text
        QColor line;           ///< Along its bottom

        bool operator==(const FragmentHighlight& other) const = default;
    };

    /// @brief Show a fragment of the text in a color (std::nullopt: none)
    void setFragmentHighlight(const std::optional<FragmentHighlight>& highlight);

    /// @brief A fragment of a text for publishers linked to a point of its template: a fill
    ///        under its text (the points shown in the text) and a bar beside its lines on the
    ///        left margin
    struct PointMark {
        CursorPosition start;  ///< Where it starts
        CursorPosition end;    ///< Where it ends
        QColor fill;           ///< Under the text; invalid: none
        QColor bar;            ///< Beside the lines; invalid: none
        int lane = 0;          ///< Of the bars side by side: 0 is next to the text

        bool operator==(const PointMark& other) const = default;
    };

    /// @brief Show the fragments linked to the points (none: no marks)
    void setPointMarks(std::vector<PointMark> marks);

    // =========================================================================
    // Main Render Entry Point (Stage 3+4)
    // =========================================================================

    /// @brief Lay out the paragraphs in view (the others keep estimated heights)
    ///
    /// The scroll position may move while it runs: scroll anchoring keeps the text at the
    /// top of the view in place.
    void ensureVisibleLaidOut();

    /// @brief Render the document
    /// @param painter QPainter to draw with
    /// @param clipRect Area to render (widget coordinates)
    ///
    /// This is the SINGLE entry point for all rendering.
    /// Pipeline stages:
    /// 1. Get visible paragraph range
    /// 2. Ensure layouts exist for visible paragraphs
    /// 3. Render background (and the pages in page mode)
    /// 4. Render the selection and the highlight backgrounds (search matches, spoken word)
    /// 5. Render paragraphs (text with formatting)
    /// 6. Render the highlight marks (spelling and grammar waves)
    /// 7. Render cursor
    void render(QPainter* painter, const QRect& clipRect);

    /// @brief Draw a page as it is printed (the page view; a book exported to PDF or printed):
    ///        its text, its tables with their header rows repeated and its notes (the page
    ///        decorator), without the desk, the sheet, its number and what only the screen
    ///        shows (the cursor, the selection, the highlights, the marks of the annotations and
    ///        the numbers on the margin)
    /// @param painter Its origin at the top left of the page's sheet, in document units
    /// @param page The page, from 0
    void renderPrintedPage(QPainter* painter, int page);

    // =========================================================================
    // Repaints
    // =========================================================================

    /// @brief Ask for the whole view to be painted again (the text, a color, a setting changed)
    void markAllDirty();

    /// @brief Ask for a region of the view to be painted again
    void markDirty(const QRect& region);

    /// @brief Ask for a paragraph's band of the view to be painted again
    void markParagraphDirty(size_t paragraphIndex);

    // =========================================================================
    // Geometry: document <-> widget, pages
    // =========================================================================

    /// @brief Widget position of a document position (scroll and zoom applied, and the
    /// shift of its page: see shiftAtY())
    [[nodiscard]] QPointF documentToWidget(const QPointF& point) const;

    /// @brief A rectangle of a paragraph, in its coordinates (as its lines are placed), in
    ///        the widget
    [[nodiscard]] QRectF paragraphRectToWidget(size_t paragraph, const QRectF& rect) const;

    /// @brief Document position shown at a widget position
    [[nodiscard]] QPointF widgetToDocument(const QPointF& point) const;

    /// @brief How far right of page 1's the text of a page is (document units)
    ///
    /// The document is one column of text. With mirror margins the page view's pages 2,
    /// 4, ... have the left and right margins of page 1 swapped: their text is shown by the
    /// difference of the two margins further right (or left). 0 in the other views.
    [[nodiscard]] double pageShiftX(int page) const;

    /// @brief pageShiftX() of the page whose sheet holds document y
    [[nodiscard]] double shiftAtY(double y) const;

    /// @brief Number of pages (page mode; 1 in the other modes)
    [[nodiscard]] int pageCount() const;

    /// @brief Page (0-based) whose sheet holds document y, or the nearest page
    [[nodiscard]] int pageAtDocumentY(double y) const;

    /// @brief Document y of the top of a page's text area
    [[nodiscard]] double pageTextTop(int page) const;

    /// @brief Largest horizontal scroll offset (pixels; 0 when the page fits the view)
    [[nodiscard]] double maxScrollX() const;

signals:
    /// @brief Emitted when repaint is needed
    /// @param region Area to repaint
    void repaintRequested(const QRegion& region);

private:
    // =========================================================================
    // What is drawn, in order (editor_render_pipeline.cpp)
    // =========================================================================

    /// @brief Render the visible text and what the view shows on it, in their order: the grids
    ///        of the tables, the highlights, the selection, the marks, the paragraphs, the
    ///        numbers on the margin, the cursor and the drop caret (only the visible
    ///        paragraphs: O(visible), not O(n))
    void renderText(QPainter* painter, const QRect& clipRect);

    /// @brief Calculate the visible paragraph range from the scroll position
    void updateVisibleRange();

    // =========================================================================
    // Where the text is in the widget (editor_render_pipeline_geometry.cpp)
    // =========================================================================

    /// @brief The widget y of the top of a paragraph
    [[nodiscard]] double paragraphWidgetY(size_t index) const;

    /// @brief Box of a laid out line of a paragraph: the line plus its share of the line
    ///        spacing of the paragraph's style
    [[nodiscard]] QRectF lineBox(size_t paraIndex, const QTextLine& line) const;

    // =========================================================================
    // The pages (editor_render_pipeline_pages.cpp)
    // =========================================================================

    /// @brief Render the desk around the pages, or the paper of a text field
    void renderBackground(QPainter* painter, const QRect& clipRect) const;

    /// @brief Render the sheets of the pages in the clip rect: shadow, paper, border, tab
    ///        guides, text frame and page number (page mode)
    void renderPages(QPainter* painter, const QRect& clipRect) const;

    /// @brief Render the number of a page at the bottom centre of its @p sheet
    void renderPageNumber(QPainter* painter, const QRectF& sheet, int page) const;

    /// @brief Render the endless page of the continuous views (the part in the clip rect): its
    ///        sheet (a text field is all paper), the frame and the tab guides of its text area
    void renderEndlessPage(QPainter* painter, const QRect& clipRect) const;

    /// @brief Render the sheet of the endless page: as wide as the page, from the top margin
    ///        above the text to the bottom margin below it
    void renderEndlessSheet(QPainter* painter, const QRect& clipRect) const;

    /// @brief The text area of the endless page in the widget: as tall as the text, and at
    ///        least as a page's text area
    [[nodiscard]] QRectF endlessTextArea() const;

    /// @brief Render a sheet of paper: its shadow, the paper and its edge
    void renderSheet(QPainter* painter, const QRectF& sheet) const;

    /// @brief Render the frame around the text area of the endless page (@p frame, widget
    ///        coordinates), where it reaches into the clip rect
    void renderTextFrameBorder(QPainter* painter, const QRectF& frame,
                               const QRect& clipRect) const;

    /// @brief Render the tab guides of the text (TextSource::tabGuidePositions()): dashed
    ///        lines down a text area (widget coordinates), where they reach into the clip rect;
    ///        none without their color (a printed page)
    void renderTabGuides(QPainter* painter, const QRectF& textArea, const QRect& clipRect) const;

    /// @brief Draw what the pages in the clip rect have besides their lines (the decorator)
    void renderPageDecorations(QPainter* painter, const QRect& clipRect);

    // =========================================================================
    // The text (editor_render_pipeline_text.cpp)
    // =========================================================================

    /// @brief Render the visible paragraphs: their text, formatting marks and decorations
    void renderParagraphs(QPainter* painter, const QRect& clipRect);

    /// @brief Render single paragraph
    /// @param copyShift A copy of it so far below it in the text (a repeated header row of
    ///        a table): drawn on the copy's page
    void renderParagraph(QPainter* painter, size_t index, double widgetY, double copyShift = 0.0);

    /// @brief The first and the last page a paragraph's lines are drawn on: one for each page
    ///        of its lines with mirror margins (the text of every other page further right or
    ///        left), else page 0 (no shift)
    [[nodiscard]] std::pair<int, int> pagesOfLines(const QTextLayout& layout,
                                                   double paragraphY) const;

    /// @brief The colors of a paragraph's text as shown (none on a printed page)
    [[nodiscard]] QList<QTextLayout::FormatRange> shownColors(size_t index) const;

    /// @brief Draw a paragraph's lines and the number or bullet of a list item, the painter in
    ///        its coordinates; on a printed page only its lines on the page
    void drawParagraphLines(QPainter* painter, const QTextLayout& layout, size_t index,
                            double paragraphY, const QList<QTextLayout::FormatRange>& colors);

    /// @brief Draw the formatting marks of a paragraph over its text, in their color
    void renderFormattingMarks(QPainter* painter, size_t index,
                               const std::vector<FormattingMark>& marks, double widgetY);

    /// @brief Draw what a paragraph has in the room under its text (the decorator)
    void renderParagraphDecoration(QPainter* painter, size_t index, double widgetY);

    /// @brief Whether Focus dims a paragraph: every one but the cursor's
    [[nodiscard]] bool isDimmed(int paragraph) const;

    /// @brief How opaque what the view adds beside a paragraph's text is (its marks, its
    ///        decorations): fainter when Focus dims it
    [[nodiscard]] double marksOpacity(int paragraph) const;

    // =========================================================================
    // The tables (editor_render_pipeline_tables.cpp)
    // =========================================================================

    /// @brief Render the grids of the visible tables: the backgrounds of their cells (of the
    ///        header rows: a shade of the settings), the selected cells, their borders and
    ///        the faint lines where they have none, and the copies of their header rows
    void renderTables(QPainter* painter, const std::vector<TableGrid>& tables,
                      const std::optional<TableCellSelection>& selected) const;

    /// @brief Render the text of the copies of the tables' header rows
    void renderHeaderCopies(QPainter* painter, const std::vector<TableGrid>& tables,
                            const QRect& clipRect);

    // =========================================================================
    // Ranges of the text and their highlights (editor_render_pipeline_highlights.cpp)
    // =========================================================================

    /// @brief The part of a range of the text in one paragraph: [start, end) of its characters
    struct TextPart {
        size_t paragraph = 0;
        int start = 0;
        int end = 0;
    };

    /// @brief The parts of the range [@p start, @p end) in the visible paragraphs, without the
    ///        empty ones
    [[nodiscard]] std::vector<TextPart> visibleParts(const CursorPosition& start,
                                                     const CursorPosition& end) const;

    /// @brief Part of a text range on one line: the line, and the part in the widget, as high
    ///        as the text of the line, on the page of the line
    struct LinePiece {
        QTextLine line;
        QRectF rect;
    };

    /// @brief Parts of a text range of one paragraph, one per line it runs on
    [[nodiscard]] std::vector<LinePiece> linePieces(size_t paraIndex, int startOffset,
                                                    int endOffset) const;

    /// @brief Fill the background of a text range of one paragraph, line by line
    /// @param lineBoxes Whole line boxes (lines join up) instead of the text height
    void fillTextRange(QPainter* painter, size_t paraIndex, int startOffset, int endOffset,
                       const QColor& color, bool lineBoxes) const;

    /// @brief Highlight of a paragraph (paragraph index, highlighted range)
    using ParagraphHighlight = std::pair<size_t, TextHighlight>;

    /// @brief Highlights of the visible paragraphs: the text source's check results (of the
    ///        paragraphs in the clip rect), search matches, spoken word, repeated words
    [[nodiscard]] std::vector<ParagraphHighlight> visibleHighlights(const QRect& clipRect) const;

    /// @brief Add the search matches in the visible paragraphs to @p highlights
    void addSearchMatches(std::vector<ParagraphHighlight>& highlights) const;

    /// @brief Fill the highlight backgrounds (under the text)
    void renderHighlightBackgrounds(QPainter* painter,
                                    const std::vector<ParagraphHighlight>& highlights) const;

    /// @brief Fill the backgrounds of the fields (under the selection)
    void renderFieldBackgrounds(QPainter* painter,
                                const std::vector<ParagraphHighlight>& highlights) const;

    /// @brief Draw the highlight marks (over the text): spelling and grammar waves, the waves
    ///        and the frames of the repeated words
    void renderHighlightMarks(QPainter* painter,
                              const std::vector<ParagraphHighlight>& highlights) const;

    /// @brief Draw the marks of a repeated word over the text: its wave (the wave style), and
    ///        the frame of a word of the repetition chosen in the panel
    void markRepetition(QPainter* painter, size_t paragraph, const TextHighlight& range) const;

    /// @brief Draw a wave under a text range of one paragraph, line by line
    void drawWave(QPainter* painter, size_t paragraph, const TextHighlight& range,
                  const QColor& color) const;

    /// @brief Draw the fragment shown in a color (under the text)
    void renderFragmentHighlight(QPainter* painter) const;

    /// @brief Draw the fills and the bars of the fragments linked to the points
    void renderPointMarks(QPainter* painter) const;

    /// @brief Draw the bars of @p mark beside each line of @p part, on the margin of the
    ///        line's page
    void renderPointBars(QPainter* painter, const PointMark& mark, const TextPart& part) const;

    // =========================================================================
    // The cursor and the selection (editor_render_pipeline_cursor.cpp)
    // =========================================================================

    /// @brief Ask for the area of the cursor to be painted again
    void markCursorDirty();

    /// @brief Ask for the paragraphs of the selection to be painted again
    void markSelectionDirty();

    /// @brief Render the selection in the visible paragraphs (whole line boxes)
    void renderSelection(QPainter* painter) const;

    /// @brief Render the cursor and the drop caret, where their paragraphs are in view
    void renderCarets(QPainter* painter) const;

    /// @brief Render cursor
    void renderCursor(QPainter* painter) const;

    /// @brief Width of the character at a position, in layout units
    ///
    /// Block and underline cursors are as wide. At the end of a line, where there is no
    /// character, the average character width.
    [[nodiscard]] double caretCharWidth(const CursorPosition& position) const;

    // =========================================================================
    // The marks of the annotations and of the paragraphs (editor_render_pipeline_marks.cpp)
    // =========================================================================

    /// @brief An annotation's mark on the screen
    struct AnnotationMarkShape {
        AnnotationMark mark;  ///< Whose mark it is
        QPolygonF triangle;   ///< The mark (widget coordinates)
        QRectF hitArea;       ///< Where a click or the mouse finds it, larger than the mark
    };

    /// @brief The marks of the annotations of a paragraph, as they are drawn
    [[nodiscard]] std::vector<AnnotationMarkShape> annotationMarkShapes(size_t paragraph) const;

    /// @brief The mark at a widget point (std::nullopt: none)
    [[nodiscard]] std::optional<AnnotationMarkShape> annotationMarkShapeAt(
        const QPointF& point) const;

    /// @brief Draw the marks of the annotations (under the text, which stays readable)
    void renderAnnotationMarks(QPainter* painter, const QRect& clipRect) const;

    /// @brief Draw the marks beside the paragraphs (in the left margin)
    void renderParagraphMarks(QPainter* painter, const QRect& clipRect) const;

    /// @brief Draw @p mark in @p rect, in the color of the text, for the screen's @p ratio;
    ///        dimmed beside a paragraph other than that of the cursor while the text has the
    ///        keys
    void drawParagraphMark(QPainter& painter, const ParagraphMark& mark, const QRectF& rect,
                           qreal ratio) const;

    // =========================================================================
    // The numbers on the margin (editor_render_pipeline_margin_numbers.cpp)
    // =========================================================================

    /// @brief Render the numbers on the left margin of the visible lines or paragraphs
    void renderMarginNumbers(QPainter* painter, const QRect& clipRect);

    /// @brief Render the numbers of the lines of a paragraph that has them (not one in a cell
    ///        of a table); @p pageFirstLines keeps the number of the first line of each page
    ///        met when they start from 1 on every page
    void renderLineNumbers(QPainter* painter, const QFontMetricsF& metrics, size_t paragraph,
                           const QRect& clipRect, std::map<int, int>& pageFirstLines) const;

    /// @brief Draw @p number beside @p line of the paragraph at document y @p paragraphY,
    ///        right-aligned left of the text of the line's page, where it is in the clip rect
    ///        (@p metrics: of the painter's font)
    void drawMarginNumber(QPainter* painter, const QFontMetricsF& metrics, int number,
                          double paragraphY, const QTextLine& line, const QRect& clipRect) const;

    /// @brief Number (from 1 in the chapter) of the first line of a page (page mode)
    [[nodiscard]] int firstLineOfPage(int page) const;

    /// @brief The largest number on the margin of the text: of its lines or its paragraphs
    [[nodiscard]] int largestMarginNumber() const;

    /// @brief The font of the numbers on the margin, in points (the painter zooms it)
    [[nodiscard]] QFont marginNumberFont() const;

    /// @brief The gap between the numbers on the margin and the text of a page, in document
    ///        units: MARGIN_NUMBER_GAP_MM, at most half the page's left margin, but never less
    ///        than MIN_MARGIN_NUMBER_GAP_MM (a narrow margin leaves the numbers on the desk)
    [[nodiscard]] double marginNumberGap(int page) const;

    /// @brief The gap of marginNumberGap() for a left margin of @p margin document units
    [[nodiscard]] double marginNumberGapFor(double margin) const;

    /// @brief The room the numbers on the margin need on the desk left of the page, in
    ///        document units: where the narrowest left margin is narrower than they are with
    ///        their gap; 0 without numbers
    [[nodiscard]] double marginNumbersRoom() const;

    /// @brief Where the column of the numbers on the margin starts at document y, in widget
    ///        x: as wide as the largest number of the text, right-aligned a gap before it
    [[nodiscard]] double marginNumbersLeft(double documentY) const;

    /// @brief The first paragraph to lay out for the view: @p first, or for the lines
    ///        numbered from 1 on every page the first one of its page
    [[nodiscard]] size_t firstParagraphToLayOut(size_t first) const;

    // =========================================================================
    // The settings and what they compute (editor_render_pipeline_settings.cpp)
    // =========================================================================

    /// @brief Calculate DPI-derived values
    void computeDpiScaling();

    /// @brief Calculate effective margins: the page's, in every view (SINGLE PLACE!)
    void computeMargins();

    /// @brief Calculate text width
    void computeTextWidth();

    /// @brief Calculate the page's size and margins (every view) and pitch (page mode)
    void computePageLayout();

    /// @brief Calculate the typography handed to the layout (reference font size)
    void computeTypography();

    /// @brief Calculate the view mapping: origin, page position, scroll padding; also
    ///        handed to the viewport manager (view scale and top inset)
    void computeViewGeometry();

    /// @brief Apply computed values to text source
    void applyComputedToSource();

    /// @brief Apply only font to text source (no width change)
    void applyFontToSource();

    /// @brief Apply only text width to text source (no font change)
    void applyWidthToSource();

    /// @brief Apply only the typography to the text source
    void applyTypographyToSource();

    /// @brief Apply the page flow (page mode: the text areas of the pages) to the source
    void applyPageFlowToSource();

    /// @brief Calculate the page and the view mapping anew and give the text its width and
    ///        page flow: the page's size or margins changed
    void recomputePage();

    /// @brief The view's size or scale changed: a text field's page takes the view again
    ///        (recomputePage()), another page only moves in it
    void fitPageToView();

    // =========================================================================
    // State
    // =========================================================================

    std::unique_ptr<ITextSource> m_textSource;  ///< Text content source
    RenderContext m_context;                     ///< All rendering configuration

    // Cursor and selection
    CursorPosition m_cursorPosition;             ///< Current cursor position
    SelectionRange m_selection;                  ///< Current selection
    std::optional<CursorPosition> m_dropCaret;   ///< Drop point of dragged text
    std::optional<ParagraphHighlight> m_spokenWord;  ///< Word being read aloud
    std::vector<ParagraphHighlight> m_repetitions;   ///< Repeated words, by paragraph
    RepetitionMarkStyle m_repetitionStyle = RepetitionMarkStyle::Background;
    std::optional<FragmentHighlight> m_fragmentHighlight;  ///< Fragment shown in a color
    std::vector<PointMark> m_pointMarks;  ///< Fragments linked to the points
    ParagraphDecorator m_paragraphDecorator;     ///< Draws the room under the paragraphs
    PageDecorator m_pageDecorator;               ///< Draws on the pages besides their lines
    /// While renderPrintedPage() draws: the page, the top and the bottom of its text area
    /// (document units), between which the lines are drawn
    struct PrintedArea {
        int page = 0;
        double top = 0.0;
        double bottom = 0.0;
    };
    std::optional<PrintedArea> m_printedArea;
    std::vector<ParagraphMark> m_paragraphMarks;     ///< Marks beside the paragraphs
    std::vector<size_t> m_paragraphMarkSlots;        ///< The slot of each (paragraphMarkRect())
    QMap<ParagraphMarkKind, QIcon> m_paragraphMarkIcons;  ///< What the marks of each kind show
    QHash<QString, QIcon> m_paragraphCardIcons;      ///< The signs of the cards

    // The numbers on the margin painted last: they went on from what was counted before
    // their first paragraph (marginNumbersOutdated())
    size_t m_paintedMarginFirst = 0;
    MarginCounts m_paintedMarginBase;

    // External components (not owned)
    ViewportManager* m_viewportManager = nullptr;
    SearchEngine* m_searchEngine = nullptr;

    CursorStyle m_cursorStyle = CursorStyle::Line;  ///< Cursor style
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_EDITOR_RENDER_PIPELINE_H
