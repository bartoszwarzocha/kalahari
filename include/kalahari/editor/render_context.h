// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file render_context.h
/// @brief RenderContext - Pure data structure for rendering attributes
///
/// RenderContext is a pure data container with no logic.
/// All computation is done in Pipeline::configure().
///
/// Contains:
/// - INPUT PARAMETERS: Set by BookEditor based on user settings
/// - COMPUTED VALUES: Calculated by EditorRenderPipeline

#ifndef KALAHARI_EDITOR_RENDER_CONTEXT_H
#define KALAHARI_EDITOR_RENDER_CONTEXT_H

#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/view_modes.h>

#include <QColor>
#include <QFont>
#include <QMargins>
#include <QSizeF>

namespace kalahari::editor {

/// @brief Default screen DPI (standard 96 DPI display)
constexpr double DEFAULT_DPI = 96.0;

/// @brief Typographic points per inch (page sizes are given in points)
constexpr double POINTS_PER_INCH = 72.0;

/// @brief Millimetres per inch (page margins are given in millimetres)
constexpr double MM_PER_INCH = 25.4;

/// @brief A4 in points, as Qt gives it (QPageSize: whole points)
constexpr QSizeF A4_POINTS{595.0, 842.0};

/// @brief Centimetres per inch
constexpr double CENTIMETRES_PER_INCH = 2.54;

/// @brief Typographic points per centimetre (the sizes of images are given in centimetres)
constexpr double POINTS_PER_CENTIMETRE = POINTS_PER_INCH / CENTIMETRES_PER_INCH;

/// @brief Typographic points per millimetre (the sizes and margins of pages)
constexpr double POINTS_PER_MILLIMETRE = POINTS_PER_INCH / MM_PER_INCH;

/// @brief Typographic points per pixel of a screen of DEFAULT_DPI (CSS's pixel)
constexpr double POINTS_PER_PIXEL = POINTS_PER_INCH / DEFAULT_DPI;

/// @brief The middle of a pixel: a line one pixel wide drawn through it is sharp, not spread
///        over two pixels (a frame lies half a pixel inside the edge of its rectangle)
constexpr double HALF_PIXEL = 0.5;

/// @brief A quarter of a turn, in degrees (of a picture turned clockwise)
constexpr int QUARTER_TURN = 90;
/// @brief A whole turn, in degrees
constexpr int FULL_TURN = 360;

/// @brief Narrowest wrap width (pixels), for a page whose margins leave less to the text
constexpr double MIN_TEXT_WIDTH = 100.0;

/// @brief The smallest zoom of the editor views (1.0 = 100%: the page at its size on paper)
constexpr double MIN_ZOOM_FACTOR = 0.25;
/// @brief The largest zoom of the editor views
constexpr double MAX_ZOOM_FACTOR = 4.0;

/// @brief Smallest share of a page's width and of its height left for the text; margins
/// that would take more are scaled down
constexpr double MIN_PAGE_TEXT_SHARE = 0.2;

/// @brief Document positions closer than this are the same place: the layout puts the lines
/// on whole pixels, so a line this little above the top of a page's text area is on that page
constexpr double SAME_PLACE = 0.5;

/// @brief The wave under a place breaking a spelling rule of the book's dictionary until the
/// theme gives its color (RenderColors::bookRule): that of the light theme
constexpr QRgb DEFAULT_BOOK_RULE_COLOR = qRgb(130, 80, 223);
/// @brief The wave under the misspelled words until the theme gives its color
/// (RenderColors::spellError): that of both themes
constexpr QRgb DEFAULT_SPELLING_COLOR = qRgb(255, 0, 0);
/// @brief The wave under the grammar issues until the theme gives its color
/// (RenderColors::grammarWarning): that of both themes
constexpr QRgb DEFAULT_GRAMMAR_COLOR = qRgb(0, 100, 255);
/// @brief The wave of the repeated words until the theme gives its color
/// (RenderColors::repetition)
constexpr QRgb DEFAULT_REPETITION_COLOR = qRgb(230, 130, 40);

/// @brief Color scheme for text rendering
///
/// Defines all colors used in text rendering.
/// Colors are applied in the render stage of the pipeline. By default those of the light paper
/// as EditorColors has them (LIGHT_PAPER_DEFAULT_COLORS, DEFAULT_SELECTION_COLOR...) until the
/// editor and the print give the theme's.
struct RenderColors {
    QColor text{LIGHT_PAPER_DEFAULT_COLORS.text};          ///< Default text color
    QColor background{LIGHT_PAPER_DEFAULT_COLORS.paper};   ///< Background color
    QColor desk;                               ///< Around the paper (not valid: a shade of it)
    QColor cursor{LIGHT_PAPER_DEFAULT_COLORS.text};        ///< Cursor color
    /// Selection highlight color
    QColor selection = underTextColor(DEFAULT_SELECTION_COLOR, SELECTION_OPACITY);
    QColor inactiveText{LIGHT_PAPER_DEFAULT_COLORS.focusDimmed};  ///< Dimmed text (focus mode)

    /// @brief Search match background (translucent: drawn under the text, it suits light and
    /// dark backgrounds alike)
    QColor searchHighlight = underTextColor(DEFAULT_SEARCH_MATCH_COLOR, SEARCH_MATCH_OPACITY);
    /// @brief Current search match background, translucent as well
    QColor currentMatch =
        underTextColor(DEFAULT_CURRENT_SEARCH_MATCH_COLOR, CURRENT_SEARCH_MATCH_OPACITY);

    /// @brief Spell/grammar check colors
    QColor spellError{DEFAULT_SPELLING_COLOR};    ///< Spelling error underline
    QColor grammarWarning{DEFAULT_GRAMMAR_COLOR};  ///< Grammar warning underline
    QColor bookRule{DEFAULT_BOOK_RULE_COLOR};  ///< Underline of a place breaking a book rule

    /// @brief Word being read aloud (background)
    QColor spokenWord = underTextColor(DEFAULT_SPOKEN_WORD_COLOR, SPOKEN_WORD_OPACITY);

    /// @brief The sheets' shadow in the page view: opaque, drawn at PAGE_SHADOW_OPACITY and
    /// fading away from the sheet
    QColor pageShadow{DEFAULT_PAGE_SHADOW_COLOR};

    /// @brief Repeated words (the Repetitions panel): their wave and the frame of the chosen
    /// ones; their background is this color made translucent
    QColor repetition{DEFAULT_REPETITION_COLOR};

    /// @brief The marks of the annotations, by kind (the theme's colors for the paper; not
    /// valid: the text color)
    QColor annotationComment;  ///< Of a comment
    QColor annotationTodo;     ///< Of a to-do
    QColor annotationNote;     ///< Of a note

    /// @brief The formatting marks (¶ · ° → ↵ ¬)
    QColor formattingMarks{LIGHT_PAPER_DEFAULT_COLORS.formattingMarks};

    /// @brief The text of links (underlined in it), unless it has a color of its own
    QColor link{LIGHT_PAPER_DEFAULT_COLORS.link};

    /// @brief The lines of the tables' borders (of the color "Automatic"), the background of
    ///        their header rows, and the faint lines shown where a table has no border
    QColor tableLines{LIGHT_PAPER_DEFAULT_COLORS.tableLines};          ///< Of the borders
    QColor tableHeader{LIGHT_PAPER_DEFAULT_COLORS.tableHeader};        ///< Of the header rows
    QColor tableGridlines{LIGHT_PAPER_DEFAULT_COLORS.tableGridlines};  ///< Without borders

    /// @brief The background of the fields (a caption's number, a cross-reference) and of a
    ///        cross-reference to a caption the book does not have
    QColor field{LIGHT_PAPER_DEFAULT_COLORS.field};              ///< Of the fields
    QColor brokenField{LIGHT_PAPER_DEFAULT_COLORS.brokenField};  ///< Of a broken cross-reference

    /// @brief The dashed lines of the tab guides across the pages (not valid: none drawn, as on
    ///        the printed pages)
    QColor tabGuide;

    /// @brief Check if colors are equal
    bool operator==(const RenderColors& other) const = default;
};

/// @brief Cursor rendering configuration
struct CursorConfig {
    double width = CursorSettings::DEFAULT_LINE_WIDTH;  ///< Cursor width in pixels
    bool visible = true;                       ///< Whether cursor is visible
    bool blinkState = true;                    ///< Current blink state (for rendering)
};

/// @brief The page: its size, margins and gap in every view (the continuous views are an
///        endless page as wide as the page), and what the page view draws on it
struct PageModeConfig {
    QSizeF pageSize{A4_POINTS};                ///< Page size (in points)
    /// Page margins (millimetres)
    QMarginsF marginsMm{PageMarginsConfig::DEFAULT_MARGIN, PageMarginsConfig::DEFAULT_MARGIN,
                        PageMarginsConfig::DEFAULT_MARGIN, PageMarginsConfig::DEFAULT_MARGIN};
    /// Gap between and around pages (pixels at 100%)
    double pageSpacing = PageLayout::DEFAULT_PAGE_GAP;
    bool showPageBreaks = true;                ///< Draw page shadows
    bool showPageNumbers = true;               ///< Page numbers at the bottom centre (page view)
    int firstPageNumber = 1;                   ///< The number of page 1: its page in the book
    bool mirrorMargins = false;                ///< Facing pages (page view): pages 2, 4, ... have
                                               ///< the left and right margins of page 1 swapped
    double firstPageTop = 0.0;                 ///< Where the text starts on page 1, below the top
                                               ///< of its text area (pixels at 100%): it goes on
                                               ///< after another text (PageFlow::firstPageTop)
    bool fillsView = false;                    ///< A text field (the continuous view only): the
                                               ///< page is as wide and at least as high as the
                                               ///< view, without the desk, the sheet's edge and
                                               ///< its shadow; pageSize is not used
};

/// @brief Typewriter scrolling configuration
///
/// The line with the cursor stays at a fixed height of the view. Extra room above the
/// first line and below the last one lets those lines reach it too.
struct TypewriterConfig {
    bool enabled = false;                      ///< Whether typewriter scrolling is on
    /// Height of the cursor line (0 = top, 1 = bottom)
    double focusPosition = TypewriterSettings::DEFAULT_FOCUS_POSITION;
};

/// @brief Complete rendering context - pure data structure
///
/// Contains:
/// - INPUT PARAMETERS: Set by BookEditor based on user settings
/// - COMPUTED VALUES: Calculated by EditorRenderPipeline
///
/// Usage:
/// @code
/// RenderContext ctx;
/// ctx.pageMode.marginsMm = QMarginsF(30.0, 25.0, 30.0, 25.0);
/// ctx.colors.text = Qt::black;
/// ctx.zoomFactor = 1.25;  // 125% zoom
///
/// pipeline.configure(ctx);  // Fills ctx.computed
/// pipeline.render(painter, clipRect);
/// @endcode
struct RenderContext {
    // =========================================================================
    // INPUT PARAMETERS (set by BookEditor)
    // =========================================================================

    // -------------------------------------------------------------------------
    // Core Layout Parameters
    // -------------------------------------------------------------------------

    double zoomFactor = 1.0;                   ///< User's zoom level (1.0 = 100%); every view
                                               ///< zooms the page with the painter, so the
                                               ///< line breaks stay

    // -------------------------------------------------------------------------
    // DPI Scaling (for WYSIWYG rendering)
    // -------------------------------------------------------------------------

    /// Logical screen DPI (QScreen::logicalDotsPerInch()) - the DPI Qt converts font points
    /// to pixels with, so page sizes in points and margins in mm match the text
    double screenDpi = DEFAULT_DPI;

    /// Widget pixels per layout pixel at zoom 100%. The screen's physical DPI over its
    /// logical DPI shows the page at its size on paper; 1 gives the size of the system's
    /// display scaling.
    double paperScale = 1.0;

    // -------------------------------------------------------------------------
    // Typography
    // -------------------------------------------------------------------------

    // Stands in until the editor or BookPages sets the text's font (docs/QUALITY_GATE.md)
    // NOLINTNEXTLINE(*-magic-numbers)
    QFont font{"Segoe UI", 11};               ///< Base font for text

    /// Line spacing, paragraph spacing and first-line indent; lengths in pixels at 100% zoom
    LayoutTypography typography;

    // -------------------------------------------------------------------------
    // Colors
    // -------------------------------------------------------------------------

    RenderColors colors;                       ///< All rendering colors

    // -------------------------------------------------------------------------
    // View Mode
    // -------------------------------------------------------------------------

    ViewMode viewMode = ViewMode::Continuous;  ///< Current view mode

    // -------------------------------------------------------------------------
    // Mode-specific Configuration
    // -------------------------------------------------------------------------

    CursorConfig cursor;                       ///< Cursor rendering config
    PageModeConfig pageMode;                   ///< The page (every view) and page view options
    TypewriterConfig typewriter;               ///< Typewriter scrolling config
    bool focus = false;                        ///< Focus: every paragraph but the cursor's
                                               ///< is dimmed (in any view mode)
    double annotationMarkScale = 1.0;          ///< Size of the annotations' marks (1 = as
                                               ///< the text's font asks)
    bool showFormattingMarks = false;          ///< ¶ · ° → ↵ ¬ over the text (in any view
                                               ///< mode)
    MarginNumbers marginNumbers;               ///< The numbers on the left margin (in any
                                               ///< view mode)

    // -------------------------------------------------------------------------
    // Text Frame Border
    // -------------------------------------------------------------------------

    TextFrameBorder textFrameBorder;           ///< The frame around the text area

    // -------------------------------------------------------------------------
    // Scroll State
    // -------------------------------------------------------------------------

    double scrollY = 0.0;                      ///< Vertical scroll offset (document units)
    double scrollX = 0.0;                      ///< Horizontal scroll offset (pixels; while the
                                               ///< zoomed page is wider than the view)

    // -------------------------------------------------------------------------
    // Viewport Info
    // -------------------------------------------------------------------------

    QSizeF viewportSize;                       ///< Viewport dimensions
    double scrollBarWidth = 0.0;               ///< Width of the vertical scroll bar over the
                                               ///< view's right edge (the page keeps clear of it)
    double topBarHeight = 0.0;                 ///< Height of the bar over the view's top edge
                                               ///< (find/replace): the pages start below it

    // =========================================================================
    // COMPUTED VALUES (set by Pipeline::configure())
    // =========================================================================

    /// @brief Pre-computed values for rendering
    ///
    /// These values are calculated by Pipeline::configure() based on input parameters.
    /// They should not be set directly - always call configure() after changing inputs.
    struct Computed {
        // ---------------------------------------------------------------------
        // DPI-derived values
        // ---------------------------------------------------------------------

        double mmToPixels = DEFAULT_DPI / MM_PER_INCH;  ///< Conversion factor (dpi / 25.4)

        /// Typography handed to the layout: the input with the base font size as the
        /// reference size of its lengths
        LayoutTypography typography;

        // The numbers from here to the end of the view mapping stand in until configure()
        // computes the values; the tests that lay out a text without an editor use them
        // (docs/QUALITY_GATE.md)
        // NOLINTBEGIN(*-magic-numbers)

        // ---------------------------------------------------------------------
        // Effective margins (document units: pixels at 100% zoom): the page's, in every view
        // ---------------------------------------------------------------------

        double marginLeft = 50.0;               ///< Left margin (of page 1)
        double marginTop = 30.0;                ///< Top margin
        double marginRight = 50.0;              ///< Right margin (of page 1)
        double marginBottom = 30.0;             ///< Bottom margin

        // ---------------------------------------------------------------------
        // Effective text width in pixels
        // ---------------------------------------------------------------------

        double textWidth = 700.0;               ///< Wrap width: the page width minus the margins

        // ---------------------------------------------------------------------
        // The page (document units unless noted)
        // ---------------------------------------------------------------------

        double pageWidthPixels = 0.0;           ///< Page width
        double pageHeightPixels = 0.0;          ///< Page height
        QMarginsF pageMargins;                  ///< Page margins (fitted to the page)
        double textAreaHeight = 0.0;            ///< Height of the text area of a page
        double pagePitch = 0.0;                 ///< Page height plus the gap between pages
        double pageCenterOffset = 0.0;          ///< Widget x of the left edge of the page
        double contentWidth = 0.0;              ///< Zoomed width of the page with the gaps
                                                ///< around it (widget pixels)
        double deskLeft = 20.0;                 ///< The desk left of the page: the gap, and
                                                ///< room for the numbers on the margin where
                                                ///< the margin is narrower than they are

        // ---------------------------------------------------------------------
        // View mapping: widget = origin + (document - (0, scrollY)) * viewScale
        // ---------------------------------------------------------------------

        double originX = 50.0;                  ///< Widget x of document x = 0 (on page 1:
                                                ///< see EditorRenderPipeline::shiftAtY())
        double originY = 30.0;                  ///< Widget y of document y = scrollY
        double scrollPaddingTop = 30.0;         ///< Scroll room above the text (document units)
        double scrollPaddingBottom = 30.0;      ///< Scroll room below the text (document units)

        // NOLINTEND(*-magic-numbers)

        // ---------------------------------------------------------------------
        // Unified scale factor for rendering
        // ---------------------------------------------------------------------

        double viewScale = 1.0;                 ///< Painter scale: zoom times the paper scale
        double totalScale = 1.0;                ///< Zoom scale (DPI needs none: see screenDpi)

        // ---------------------------------------------------------------------
        // Visible range
        // ---------------------------------------------------------------------

        size_t firstVisibleParagraph = 0;       ///< First visible paragraph index
        size_t lastVisibleParagraph = 0;        ///< Last visible paragraph index

    } computed;
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_RENDER_CONTEXT_H
