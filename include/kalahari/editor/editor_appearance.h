// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_appearance.h
/// @brief Visual appearance configuration for BookEditor (OpenSpec #00042 Phase 5)
///
/// EditorAppearance holds what the editor shows the way the settings say: colors, the
/// text's font and typography, the page, the cursor and the writing modes. EditorPanel
/// fills it from the editor settings; the defaults here are those of an editor without
/// settings and match the settings schema.
///
/// Philosophy: "Pisarz, szklanka whisky, zanurzenie w procesie twórczym"
/// The visual environment should support deep focus and creative flow.

#ifndef KALAHARI_EDITOR_EDITOR_APPEARANCE_H
#define KALAHARI_EDITOR_EDITOR_APPEARANCE_H

#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_styles.h>

#include <QColor>
#include <QFont>
#include <QSizeF>
#include <QString>

namespace kalahari::editor {

enum class AnnotationKind;  // editor/annotation.h

// =============================================================================
// Editor Color Mode
// =============================================================================

/// @brief Editor color mode (independent from application theme)
///
/// The editor can have its own light/dark mode that user can toggle
/// independently from the application theme. This allows:
/// - Dark app theme with light editor (for distraction-free writing)
/// - Light app theme with dark editor (for eye comfort at night)
enum class EditorColorMode {
    Light,  ///< Light background, dark text
    Dark    ///< Dark background, light text
};

// =============================================================================
// The Theme's Editor Colors
// =============================================================================

/// @brief One value for each color of one paper: its name in the theme files' "editor"
/// sections, kept for each theme (core::ThemeManager::editorColor()), or its color
template <typename Value>
struct PaperColors {
    Value paper;            ///< The paper
    Value text;             ///< The text on it
    Value focusDimmed;      ///< The paragraphs Focus dims
    Value formattingMarks;  ///< The formatting marks
    Value link;             ///< The text of links, unless it has a color of its own
    Value desk;             ///< Around the paper: beside and between the sheets
    Value tableLines;       ///< The borders of tables of the color "Automatic"
    Value tableHeader;      ///< The background of the header rows of tables
    Value tableGridlines;   ///< The faint lines where a table has no border
    Value imageCropMarks;   ///< The marks of an image being cropped in the text
    Value imageMissing;     ///< The frame of an image whose file is missing
    Value field;            ///< The background of a caption's number, a cross-reference
    Value brokenField;      ///< The background of a cross-reference to a caption the
                            ///< book does not have
    Value noteLine;         ///< The line above the notes
    Value noteFrame;        ///< The frame a note's text is written in
    Value tabGuide;         ///< The dashed lines of the tab guides
    Value spreadFold;       ///< The band of the spine on the card of a spread
    Value spreadGuide;      ///< The frame of the picture's area on the card of a spread
};

/// @brief The names of the colors of one paper in the theme files' "editor" sections
using PaperColorKeys = PaperColors<const char*>;

/// @brief The names of the light paper's colors
inline constexpr PaperColorKeys LIGHT_PAPER_COLOR_KEYS{.paper = "paperLight",
                                                       .text = "textLight",
                                                       .focusDimmed = "focusDimmedLight",
                                                       .formattingMarks = "formattingMarksLight",
                                                       .link = "linkLight",
                                                       .desk = "deskLight",
                                                       .tableLines = "tableLinesLight",
                                                       .tableHeader = "tableHeaderLight",
                                                       .tableGridlines = "tableGridlinesLight",
                                                       .imageCropMarks = "imageCropMarksLight",
                                                       .imageMissing = "imageMissingLight",
                                                       .field = "fieldLight",
                                                       .brokenField = "brokenFieldLight",
                                                       .noteLine = "noteLineLight",
                                                       .noteFrame = "noteFrameLight",
                                                       .tabGuide = "tabGuideLight",
                                                       .spreadFold = "spreadFoldLight",
                                                       .spreadGuide = "spreadGuideLight"};

/// @brief The names of the dark paper's colors
inline constexpr PaperColorKeys DARK_PAPER_COLOR_KEYS{.paper = "paperDark",
                                                      .text = "textDark",
                                                      .focusDimmed = "focusDimmedDark",
                                                      .formattingMarks = "formattingMarksDark",
                                                      .link = "linkDark",
                                                      .desk = "deskDark",
                                                      .tableLines = "tableLinesDark",
                                                      .tableHeader = "tableHeaderDark",
                                                      .tableGridlines = "tableGridlinesDark",
                                                      .imageCropMarks = "imageCropMarksDark",
                                                      .imageMissing = "imageMissingDark",
                                                      .field = "fieldDark",
                                                      .brokenField = "brokenFieldDark",
                                                      .noteLine = "noteLineDark",
                                                      .noteFrame = "noteFrameDark",
                                                      .tabGuide = "tabGuideDark",
                                                      .spreadFold = "spreadFoldDark",
                                                      .spreadGuide = "spreadGuideDark"};

/// @brief The colors of the light paper until the theme gives them (EditorColors): those of
/// the themes' files
inline constexpr PaperColors<QRgb> LIGHT_PAPER_DEFAULT_COLORS{
    .paper = qRgb(255, 255, 255),
    .text = qRgb(30, 30, 30),
    .focusDimmed = qRgb(170, 170, 170),
    .formattingMarks = qRgb(91, 127, 192),
    .link = qRgb(5, 99, 193),
    .desk = qRgb(216, 216, 216),
    .tableLines = qRgb(154, 154, 154),
    .tableHeader = qRgb(242, 242, 242),
    .tableGridlines = qRgb(180, 198, 231),
    .imageCropMarks = qRgb(17, 17, 17),
    .imageMissing = qRgb(122, 122, 122),
    .field = qRgb(217, 217, 217),
    .brokenField = qRgb(255, 199, 199),
    .noteLine = qRgb(85, 85, 85),
    .noteFrame = qRgb(47, 127, 208),
    .tabGuide = qRgb(143, 168, 208),
    .spreadFold = qRgb(217, 72, 15),
    .spreadGuide = qRgb(29, 111, 196)};

/// @brief The colors of the dark paper until the theme gives them (EditorColors): those of
/// the themes' files
inline constexpr PaperColors<QRgb> DARK_PAPER_DEFAULT_COLORS{
    .paper = qRgb(35, 35, 40),
    .text = qRgb(224, 224, 224),
    .focusDimmed = qRgb(120, 120, 125),
    .formattingMarks = qRgb(122, 150, 208),
    .link = qRgb(138, 180, 248),
    .desk = qRgb(56, 56, 64),
    .tableLines = qRgb(120, 120, 123),
    .tableHeader = qRgb(46, 46, 51),
    .tableGridlines = qRgb(74, 88, 120),
    .imageCropMarks = qRgb(242, 242, 242),
    .imageMissing = qRgb(154, 154, 160),
    .field = qRgb(62, 62, 69),
    .brokenField = qRgb(110, 44, 44),
    .noteLine = qRgb(106, 106, 114),
    .noteFrame = qRgb(90, 155, 224),
    .tabGuide = qRgb(111, 134, 176),
    .spreadFold = qRgb(255, 138, 80),
    .spreadGuide = qRgb(108, 182, 255)};

/// @brief The name of the color of the selection, drawn under the text on both papers
inline constexpr const char* SELECTION_COLOR_KEY = "selection";
/// @brief The name of the color of the search's hits, drawn under the text on both papers
inline constexpr const char* SEARCH_MATCH_COLOR_KEY = "searchMatch";
/// @brief The name of the color of the current search hit, drawn under the text on both papers
inline constexpr const char* CURRENT_SEARCH_MATCH_COLOR_KEY = "currentSearchMatch";
/// @brief The name of the color of the word read aloud, drawn under the text on both papers;
/// Version History marks the change it shows with it (Settings > Versions)
inline constexpr const char* SPOKEN_WORD_COLOR_KEY = "spokenWord";
/// @brief The name of the color of the sheets' shadow in the page view, which darkens the sides
/// of the view in Distraction-Free too
inline constexpr const char* PAGE_SHADOW_COLOR_KEY = "pageShadow";

/// @brief The selection until the theme gives its color (EditorColors): that of the themes' files
inline constexpr QRgb DEFAULT_SELECTION_COLOR = qRgb(66, 133, 244);
/// @brief The search's hits until the theme gives their color: that of the themes' files
inline constexpr QRgb DEFAULT_SEARCH_MATCH_COLOR = qRgb(255, 214, 0);
/// @brief The current search hit until the theme gives its color: that of the themes' files
inline constexpr QRgb DEFAULT_CURRENT_SEARCH_MATCH_COLOR = qRgb(255, 140, 0);
/// @brief The word read aloud until the theme gives its color: that of the themes' files
inline constexpr QRgb DEFAULT_SPOKEN_WORD_COLOR = qRgb(0, 190, 170);
/// @brief The sheets' shadow until the theme gives its color: that of the themes' files
inline constexpr QRgb DEFAULT_PAGE_SHADOW_COLOR = qRgb(0, 0, 0);

/// @brief How opaque the selection is drawn under the text (0-255): its color tints the light and
/// the dark paper alike, and the text stays readable on it
inline constexpr int SELECTION_OPACITY = 80;
/// @brief How opaque the search's hits are drawn under the text (0-255)
inline constexpr int SEARCH_MATCH_OPACITY = 96;
/// @brief How opaque the current search hit is drawn under the text (0-255)
inline constexpr int CURRENT_SEARCH_MATCH_OPACITY = 140;
/// @brief How opaque the word read aloud is drawn under the text (0-255)
inline constexpr int SPOKEN_WORD_OPACITY = 96;
/// @brief How opaque the sheets' shadow is at the sheet (0-255); it fades away from it
inline constexpr int PAGE_SHADOW_OPACITY = 50;
/// @brief How opaque the shadow is at the edges of the view in Distraction-Free (0-255)
inline constexpr int DISTRACTION_FREE_SHADE_OPACITY = 60;

/// @brief A color as it is drawn under the text: with an opacity of the ones above
inline QColor underTextColor(QColor color, int opacity) {
    color.setAlpha(opacity);
    return color;
}

// =============================================================================
// Color Palette
// =============================================================================

/// @brief Colors of the editor, for the light and the dark paper
///
/// The defaults are those of the themes' files (LIGHT_PAPER_DEFAULT_COLORS,
/// DARK_PAPER_DEFAULT_COLORS, DEFAULT_SELECTION_COLOR...): EditorPanel sets the colors of the
/// theme in use.
struct EditorColors {
    /// Selection highlight
    QColor selection = underTextColor(DEFAULT_SELECTION_COLOR, SELECTION_OPACITY);
    /// The search's hits
    QColor searchMatch = underTextColor(DEFAULT_SEARCH_MATCH_COLOR, SEARCH_MATCH_OPACITY);
    /// The current hit
    QColor currentSearchMatch =
        underTextColor(DEFAULT_CURRENT_SEARCH_MATCH_COLOR, CURRENT_SEARCH_MATCH_OPACITY);
    /// The word read aloud
    QColor spokenWord = underTextColor(DEFAULT_SPOKEN_WORD_COLOR, SPOKEN_WORD_OPACITY);
    /// The sheets' shadow, also at the sides of the view in Distraction-Free: opaque, drawn at
    /// PAGE_SHADOW_OPACITY and DISTRACTION_FREE_SHADE_OPACITY
    QColor pageShadow{DEFAULT_PAGE_SHADOW_COLOR};

    /// @brief The paper, its text and the desk around it
    struct ContinuousColors {
        // Light mode
        /// Background - light mode
        QColor backgroundLight{LIGHT_PAPER_DEFAULT_COLORS.paper};
        /// Text - light mode
        QColor textLight{LIGHT_PAPER_DEFAULT_COLORS.text};
        /// Around the paper - light mode
        QColor deskLight{LIGHT_PAPER_DEFAULT_COLORS.desk};
        // Dark mode
        /// Background - dark mode
        QColor backgroundDark{DARK_PAPER_DEFAULT_COLORS.paper};
        /// Text - dark mode
        QColor textDark{DARK_PAPER_DEFAULT_COLORS.text};
        /// Around the paper - dark mode
        QColor deskDark{DARK_PAPER_DEFAULT_COLORS.desk};
    } continuous;

    /// @brief The paragraphs Focus dims
    struct FocusColors {
        // Inactive paragraph colors - must be between background and text for visibility
        // Light mode: text is dark (30), inactive should be lighter gray
        // Dark mode: text is light (224), inactive should be darker but still visible
        /// Inactive text - light mode
        QColor inactiveLight{LIGHT_PAPER_DEFAULT_COLORS.focusDimmed};
        /// Inactive text - dark mode (visible on dark bg)
        QColor inactiveDark{DARK_PAPER_DEFAULT_COLORS.focusDimmed};
    } focus;

    /// @brief Get background color for current mode
    [[nodiscard]] QColor background(EditorColorMode mode) const {
        return mode == EditorColorMode::Light
            ? continuous.backgroundLight
            : continuous.backgroundDark;
    }

    /// @brief Get text color for current mode
    [[nodiscard]] QColor textColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light
            ? continuous.textLight
            : continuous.textDark;
    }

    /// @brief The color around the paper of a mode
    [[nodiscard]] QColor desk(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? continuous.deskLight : continuous.deskDark;
    }

    /// @brief Get inactive text color for Focus mode
    [[nodiscard]] QColor focusInactiveColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light
            ? focus.inactiveLight
            : focus.inactiveDark;
    }

    /// @brief The formatting marks (View > Show Formatting Marks: ¶ · ° → ↵ ¬)
    struct FormattingMarkColors {
        QColor light{LIGHT_PAPER_DEFAULT_COLORS.formattingMarks};  ///< On the light paper
        QColor dark{DARK_PAPER_DEFAULT_COLORS.formattingMarks};    ///< On the dark paper
    } formattingMarks;

    /// @brief The formatting marks' color on the paper of a mode
    [[nodiscard]] QColor formattingMarksColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? formattingMarks.light : formattingMarks.dark;
    }

    /// @brief The text of links, unless it has a color of its own
    struct LinkColors {
        QColor light{LIGHT_PAPER_DEFAULT_COLORS.link};  ///< On the light paper (as in Word)
        QColor dark{DARK_PAPER_DEFAULT_COLORS.link};    ///< On the dark paper
    } links;

    /// @brief The links' color on the paper of a mode
    [[nodiscard]] QColor linkColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? links.light : links.dark;
    }

    /// @brief The tables: the lines of their borders (the color "Automatic"), the background
    ///        of their header rows, and the faint lines shown where a table has no border
    struct TableColors {
        /// Borders ("Automatic") on the light paper
        QColor linesLight{LIGHT_PAPER_DEFAULT_COLORS.tableLines};
        /// Borders ("Automatic") on the dark paper
        QColor linesDark{DARK_PAPER_DEFAULT_COLORS.tableLines};
        /// Header rows on the light paper
        QColor headerLight{LIGHT_PAPER_DEFAULT_COLORS.tableHeader};
        /// Header rows on the dark paper
        QColor headerDark{DARK_PAPER_DEFAULT_COLORS.tableHeader};
        /// Gridlines (no border) on the light paper
        QColor gridlinesLight{LIGHT_PAPER_DEFAULT_COLORS.tableGridlines};
        /// Gridlines (no border) on the dark paper
        QColor gridlinesDark{DARK_PAPER_DEFAULT_COLORS.tableGridlines};
    } tables;

    /// @brief The images: the marks at the sides of one being cropped in the text, the frame
    /// of one whose file is missing
    struct ImageColors {
        /// Crop marks on the light paper
        QColor cropMarksLight{LIGHT_PAPER_DEFAULT_COLORS.imageCropMarks};
        /// Crop marks on the dark paper
        QColor cropMarksDark{DARK_PAPER_DEFAULT_COLORS.imageCropMarks};
        /// The frame of a missing image on the light paper
        QColor missingLight{LIGHT_PAPER_DEFAULT_COLORS.imageMissing};
        /// The frame of a missing image on the dark paper
        QColor missingDark{DARK_PAPER_DEFAULT_COLORS.imageMissing};
    } images;

    /// @brief The color of the marks of an image being cropped, on the paper of a mode
    [[nodiscard]] QColor imageCropMarksColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? images.cropMarksLight : images.cropMarksDark;
    }

    /// @brief The color of the frame of an image whose file is missing, on the paper of a mode
    [[nodiscard]] QColor imageMissingColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? images.missingLight : images.missingDark;
    }

    /// @brief The backgrounds of the fields (a caption's number, a cross-reference) and of a
    /// cross-reference to a caption the book does not have
    struct FieldColors {
        /// A field on the light paper
        QColor light{LIGHT_PAPER_DEFAULT_COLORS.field};
        /// A field on the dark paper
        QColor dark{DARK_PAPER_DEFAULT_COLORS.field};
        /// A broken cross-reference on the light paper
        QColor brokenLight{LIGHT_PAPER_DEFAULT_COLORS.brokenField};
        /// A broken cross-reference on the dark paper
        QColor brokenDark{DARK_PAPER_DEFAULT_COLORS.brokenField};
    } fields;

    /// @brief The notes: the line above them, the frame a note's text is written in
    struct FootnoteColors {
        /// The line above the notes on the light paper
        QColor lineLight{LIGHT_PAPER_DEFAULT_COLORS.noteLine};
        /// The line above the notes on the dark paper
        QColor lineDark{DARK_PAPER_DEFAULT_COLORS.noteLine};
        /// The frame of a note's text on the light paper
        QColor frameLight{LIGHT_PAPER_DEFAULT_COLORS.noteFrame};
        /// The frame of a note's text on the dark paper
        QColor frameDark{DARK_PAPER_DEFAULT_COLORS.noteFrame};
    } footnotes;

    /// @brief The color of the line above the notes, on the paper of a mode
    [[nodiscard]] QColor noteLineColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? footnotes.lineLight : footnotes.lineDark;
    }

    /// @brief The color of the frame a note's text is written in, on the paper of a mode
    [[nodiscard]] QColor noteFrameColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? footnotes.frameLight : footnotes.frameDark;
    }

    /// @brief The dashed lines of the tab guides across the pages
    struct TabGuideColors {
        QColor light{LIGHT_PAPER_DEFAULT_COLORS.tabGuide};  ///< On the light paper
        QColor dark{DARK_PAPER_DEFAULT_COLORS.tabGuide};    ///< On the dark paper
    } tabGuides;

    /// @brief The tab guides' color on the paper of a mode
    [[nodiscard]] QColor tabGuideColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? tabGuides.light : tabGuides.dark;
    }

    /// @brief The hints of the card of a spread, which only the program shows: the band of the
    /// spine and the frame of the picture's area
    struct SpreadColors {
        /// The band of the spine on the light paper
        QColor foldLight{LIGHT_PAPER_DEFAULT_COLORS.spreadFold};
        /// The band of the spine on the dark paper
        QColor foldDark{DARK_PAPER_DEFAULT_COLORS.spreadFold};
        /// The frame of the area on the light paper
        QColor guideLight{LIGHT_PAPER_DEFAULT_COLORS.spreadGuide};
        /// The frame of the area on the dark paper
        QColor guideDark{DARK_PAPER_DEFAULT_COLORS.spreadGuide};
    } spreads;

    /// @brief The band of the spine of a spread on the paper of a mode
    [[nodiscard]] QColor spreadFoldColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? spreads.foldLight : spreads.foldDark;
    }

    /// @brief The frame of the area of a spread's picture on the paper of a mode
    [[nodiscard]] QColor spreadGuideColor(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? spreads.guideLight : spreads.guideDark;
    }

    /// @brief The marks of the annotations' kinds on one paper (the theme's colors, as shown on
    /// that paper; not valid: the text's color)
    struct AnnotationColors {
        QColor comment;  ///< Comments
        QColor todo;     ///< To-dos
        QColor note;     ///< Notes

        /// @brief The color of the marks of the kind @p kind
        [[nodiscard]] const QColor& of(AnnotationKind kind) const;
    };
    AnnotationColors annotationsLight;  ///< On the light paper
    AnnotationColors annotationsDark;   ///< On the dark paper

    /// @brief The marks' colors on the paper of a mode
    [[nodiscard]] const AnnotationColors& annotations(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? annotationsLight : annotationsDark;
    }

    /// @brief The waves under the misspelled words and the grammar issues on one paper (the
    /// theme's colors, as shown on that paper; not valid: those of RenderColors)
    struct IssueColors {
        QColor spelling;    ///< Misspelled words
        QColor grammar;     ///< Grammar, style and punctuation
        QColor repetition;  ///< Words repeated too close (the Repetitions panel)
        QColor bookRule;    ///< Places breaking a spelling rule of the book
    };
    IssueColors issuesLight;  ///< On the light paper
    IssueColors issuesDark;   ///< On the dark paper

    /// @brief The waves' colors on the paper of a mode
    [[nodiscard]] const IssueColors& issues(EditorColorMode mode) const {
        return mode == EditorColorMode::Light ? issuesLight : issuesDark;
    }
};

// =============================================================================
// Typography Configuration
// =============================================================================

/// @brief Canonical default editor text font. Single source of truth: the editor, the
/// settings (settings_schema.cpp), the settings dialog (SettingsCoordinator) and the toolbar
/// font combo all read their fallback from here. When these drifted apart (dialog defaulted
/// to Consolas 12 while the editor used Georgia 14), saving settings silently changed the
/// editor font, because the dialog persisted its own default on every save.
inline constexpr const char* DEFAULT_TEXT_FONT_FAMILY = "Georgia";
/// @brief The default size of the editor's text font, from the same single source
inline constexpr int DEFAULT_TEXT_FONT_SIZE = 14;

/// @brief The names the settings give the tab stops (editor.tabStops)
inline constexpr const char* TAB_STOPS_INDENT = "indent";  ///< TabStops::Indent
inline constexpr const char* TAB_STOPS_SPACES = "spaces";  ///< TabStops::Spaces

/// @brief Typography settings for the editor (by default those of the settings, which take
///        them from here)
struct EditorTypography {
    static constexpr qreal DEFAULT_LINE_HEIGHT = 1.6;         ///< lineHeight by default
    static constexpr qreal DEFAULT_PARAGRAPH_SPACING = 12.0;  ///< paragraphSpacing by default
    static constexpr qreal DEFAULT_INDENT_SIZE = 24.0;        ///< indentSize by default
    static constexpr int DEFAULT_TAB_SPACES = 4;              ///< tabSpaces by default

    // Main text
    QFont textFont{DEFAULT_TEXT_FONT_FAMILY, DEFAULT_TEXT_FONT_SIZE};  ///< Main text font
    qreal lineHeight{DEFAULT_LINE_HEIGHT};              ///< Line height multiplier
    qreal paragraphSpacing{DEFAULT_PARAGRAPH_SPACING};  ///< Space between paragraphs

    // First line indent
    bool firstLineIndent{true};                ///< Indent first line of paragraphs
    qreal indentSize{DEFAULT_INDENT_SIZE};     ///< First line indent in pixels

    // Tab stops: every first-line indent of the paragraph's style, or every few spaces
    TabStops tabStops{TabStops::Indent};       ///< How far apart the tab stops are
    int tabSpaces{DEFAULT_TAB_SPACES};         ///< Spaces between two tab stops

    QFont uiFont{"Segoe UI", 10};              ///< Font of the Distraction-Free texts (word count)
};

// =============================================================================
// Page Layout Configuration
// =============================================================================

/// @brief The page: its format, the gap around it and its numbers
struct PageLayout {
    /// @brief The format of the page
    enum class PageSize {
        A4,       ///< 210 x 297 mm
        A5,       ///< 148 x 210 mm
        Letter,   ///< 8.5 x 11 inch
        Legal,    ///< 8.5 x 14 inch
        Custom,   ///< Of customWidth and customHeight
        B5,       ///< 176 x 250 mm (ISO B5)
        Trade6x9  ///< 6 x 9 inch, a common book format
    };

    /// @brief A4 in millimetres, as Qt gives it (QPageSize): also a custom page by default
    static constexpr QSizeF A4_MM{210.0, 297.0};
    static constexpr int DEFAULT_PAGE_GAP = 20;  ///< pageGap by default

    PageSize pageSize{PageSize::A4};       ///< The format of the page
    qreal customWidth{A4_MM.width()};      ///< Custom width in mm
    qreal customHeight{A4_MM.height()};    ///< Custom height in mm

    // Display
    qreal zoomLevel{1.0};                      ///< Zoom of a newly opened document (1.0 = 100%)
    qreal pageGap{DEFAULT_PAGE_GAP};           ///< Gap between pages in pixels
    bool showPageNumbers{true};                ///< Page numbers at the bottom of the pages
    bool fillsView{false};                     ///< A text field: in the continuous view the
                                               ///< page fills the view, without the desk and
                                               ///< the sheet (the page size is not used)
    /// The number of the text's first page: 1, or its page in the whole book (set by the
    /// book: gui::BookPageNumbers)
    int firstPageNumber{1};

    /// @brief Page dimensions in millimetres
    [[nodiscard]] QSizeF pageSizeMm() const;

    /// @brief Page size from its id ("A4", "A5", "B5", "6x9", "Letter", "Legal", "Custom");
    ///        A4 for an unknown id
    static PageSize pageSizeFromId(const QString& id);

    /// @brief Id of a page size, as saved in the settings
    static QString pageSizeId(PageSize size);
};

// =============================================================================
// Mode-Specific Settings
// =============================================================================

/// @brief Typewriter scrolling (a toggle in every view mode)
struct TypewriterSettings {
    static constexpr qreal DEFAULT_FOCUS_POSITION = 0.5;  ///< focusPosition by default: the middle

    bool enabled{false};                       ///< Typewriter scrolling on
    qreal focusPosition{DEFAULT_FOCUS_POSITION};  ///< Height of the cursor line (0-1)
    bool smoothScroll{true};                   ///< Smooth scrolling animation
    // A value of the program, not a setting: the field names it (docs/QUALITY_GATE.md)
    // NOLINTNEXTLINE(*-magic-numbers)
    int scrollDuration{150};                   ///< Scroll animation duration in ms
};

/// @brief Focus: every paragraph but the cursor's is dimmed (a toggle in every view mode)
struct FocusModeSettings {
    bool enabled{false};                       ///< Focus mode active
};

/// @brief What Distraction-Free writing shows at the edges of the view
struct DistractionFreeSettings {
    bool showWordCount{true};                  ///< Show word count at bottom
    bool showClock{false};                     ///< Show clock
    // Values of the program, not settings: the fields name them (docs/QUALITY_GATE.md)
    // NOLINTNEXTLINE(*-magic-numbers)
    qreal textWidth{0.6};                      ///< Width of the undarkened middle (0-1 of the view)
    // NOLINTNEXTLINE(*-magic-numbers)
    int uiFadeTimeout{2000};                   ///< UI fade timeout in ms
    bool fadeOnMouseMove{true};                ///< Show UI on mouse move to edges
};

/// @brief The cards of the annotations under their paragraphs (View > Annotation Cards Under
/// Paragraphs, Settings > Annotations)
///
/// The continuous views show them; the page view shows the marks alone, so the pages keep
/// their lines as printed.
struct AnnotationCardSettings {
    static constexpr int DEFAULT_FONT_PERCENT = 70;         ///< fontPercent by default
    static constexpr int MIN_FONT_PERCENT = 60;             ///< The least fontPercent
    static constexpr int MAX_FONT_PERCENT = 130;            ///< The most fontPercent
    static constexpr qreal DEFAULT_SIDE_MARGIN_MM = 4.0;    ///< sideMarginMm by default
    static constexpr qreal MAX_SIDE_MARGIN_MM = 30.0;       ///< The most sideMarginMm
    static constexpr int USUAL_TINT_PERCENT = 100;          ///< tintPercent by default
    static constexpr int MIN_TINT_PERCENT = 50;             ///< The least tintPercent
    static constexpr int MAX_TINT_PERCENT = 200;            ///< The most tintPercent

    bool show{false};               ///< Cards under the paragraphs; else the marks alone
    bool comments{true};            ///< Cards of the comments...
    bool todos{true};               ///< ...of the to-dos...
    bool notes{true};               ///< ...and of the notes
    bool compact{false};            ///< The text alone, its author and date at its end; else
                                    ///< the kind, the author and the date over the text
    bool collapsedLine{false};      ///< A collapsed one is a line with the start of its text;
                                    ///< else its mark alone
    bool startCollapsed{false};     ///< Collapsed when the chapter opens
    int longLines{0};               ///< A longer text is cut to so many lines (0: whole)
    int fontPercent{DEFAULT_FONT_PERCENT};  ///< Size of the cards' text, in % of the text's
    qreal sideMarginMm{DEFAULT_SIDE_MARGIN_MM};  ///< The room on each side of the cards, from
                                                 ///< the edges of the text (millimetres)
    int tintPercent{USUAL_TINT_PERCENT};  ///< How much of the kind's color they have, in % of the usual
    bool highlightFragment{true};   ///< The fragment lights up while the mouse is on its card
    bool inDistractionFree{true};   ///< Shown in Distraction-Free writing too

    bool operator==(const AnnotationCardSettings& other) const = default;
};

/// @brief Text frame border settings
///
/// A frame around the text area of the pages, to show where the margins are.
struct TextFrameBorder {
    static constexpr QRgb DEFAULT_COLOR = qRgb(180, 180, 180);  ///< color by default: light grey

    bool show = false;              ///< Show border around text area
    QColor color{DEFAULT_COLOR};    ///< Border color
    int width = 1;                  ///< Border width in pixels of the screen, at any zoom

    bool operator==(const TextFrameBorder&) const = default;
};

/// @brief Cursor style enumeration
enum class CursorStyle {
    Line,       ///< Vertical line cursor (|)
    Block,      ///< Block cursor covering current character (█)
    Underline   ///< Underline cursor under current character (_)
};

/// @brief Settings for cursor appearance
struct CursorSettings {
    static constexpr QRgb DEFAULT_CUSTOM_COLOR = qRgb(255, 255, 255);  ///< customColor by default
    static constexpr int DEFAULT_BLINK_INTERVAL = 500;  ///< blinkInterval by default
    static constexpr int DEFAULT_LINE_WIDTH = 2;        ///< lineWidth by default

    CursorStyle style{CursorStyle::Line};      ///< Cursor shape
    bool useCustomColor{false};                ///< Use custom color instead of text color
    QColor customColor{DEFAULT_CUSTOM_COLOR};  ///< Custom cursor color (if useCustomColor)
    bool blinking{true};                       ///< Enable cursor blinking
    int blinkInterval{DEFAULT_BLINK_INTERVAL};  ///< Blink interval in milliseconds
    int lineWidth{DEFAULT_LINE_WIDTH};         ///< Width for Line cursor in pixels
};

// =============================================================================
// Margin Configuration
// =============================================================================

/// @brief Page margins configuration (every view: the continuous views are an endless page)
///
/// Mirror margins are those of a book's facing pages: the inner margin at the binding, the
/// outer one at the edge. The first page of a chapter is a right page (the binding on its
/// left), unless the chapter starts on a left page. The continuous views show the margins of
/// the chapter's first page.
struct PageMarginsConfig {
    static constexpr double DEFAULT_MARGIN = 25.4;  ///< Each side by default: an inch
    static constexpr double DEFAULT_INNER = 30.0;   ///< inner by default
    static constexpr double DEFAULT_OUTER = 20.0;   ///< outer by default

    double top = DEFAULT_MARGIN;     ///< Top margin in mm
    double bottom = DEFAULT_MARGIN;  ///< Bottom margin in mm
    double left = DEFAULT_MARGIN;    ///< Left margin in mm (without mirror margins)
    double right = DEFAULT_MARGIN;   ///< Right margin in mm (without mirror margins)
    bool mirrored = false;           ///< Mirror margins: inner and outer instead of left and right
    double inner = DEFAULT_INNER;    ///< Inner margin in mm (at the binding)
    double outer = DEFAULT_OUTER;    ///< Outer margin in mm (at the edge)
    bool firstPageLeft = false;      ///< The chapter starts on a left page (set by the chapter)
};

// =============================================================================
// The numbers on the margin
// =============================================================================

/// @brief What the numbers on the left margin count
enum class MarginNumbering {
    None,        ///< No numbers
    Lines,       ///< Every line: also of a heading, a scene break and an empty paragraph
    Paragraphs,  ///< Every paragraph with text, at its first line: no headings, objects or
                 ///< empty paragraphs
};

/// @brief The names the settings give the numbering (editor.marginNumbers.mode)
inline constexpr const char* MARGIN_NUMBERING_NONE = "none";              ///< MarginNumbering::None
inline constexpr const char* MARGIN_NUMBERING_LINES = "lines";            ///< MarginNumbering::Lines
inline constexpr const char* MARGIN_NUMBERING_PARAGRAPHS = "paragraphs";  ///< MarginNumbering::Paragraphs

/// @brief The numbering of a name of the settings (MarginNumbering::None for another name)
inline MarginNumbering marginNumberingFromName(const QString& name) {
    if (name == QLatin1String(MARGIN_NUMBERING_LINES)) {
        return MarginNumbering::Lines;
    }
    if (name == QLatin1String(MARGIN_NUMBERING_PARAGRAPHS)) {
        return MarginNumbering::Paragraphs;
    }
    return MarginNumbering::None;
}

/// @brief The working numbers of lines or paragraphs on the left margin (View > Margin
///        Numbering)
///
/// Only on the screen: the chapter's file, the print and the export have none. They are
/// counted from 1 in every chapter, the same in every view; with restartEachPage the lines
/// are counted from 1 on every page of the page view.
struct MarginNumbers {
    static constexpr const char* DEFAULT_FONT_FAMILY = "Courier New";  ///< fontFamily by default
    static constexpr int DEFAULT_POINT_SIZE = 8;  ///< pointSize by default (whole points)
    static constexpr QRgb DEFAULT_COLOR = qRgb(128, 128, 128);  ///< color by default: grey

    MarginNumbering numbering{MarginNumbering::None};  ///< What is numbered
    int interval{1};                   ///< A number every this many lines or paragraphs
    bool restartEachPage{false};       ///< Lines from 1 on every page (page view)
    QString fontFamily{QString::fromLatin1(DEFAULT_FONT_FAMILY)};  ///< Font of the numbers
    qreal pointSize{DEFAULT_POINT_SIZE};  ///< Size of the numbers at 100% zoom (they zoom with
                                          ///< the text)
    QColor color{DEFAULT_COLOR};       ///< The same on the light and the dark paper

    bool operator==(const MarginNumbers&) const = default;
};

// =============================================================================
// Editor Appearance (Main Class)
// =============================================================================

/// @brief Everything the editor shows the way the settings say
///
/// Usage:
/// @code
/// EditorAppearance appearance = editor->appearance();
/// appearance.typography.textFont = QFont("Literata", 16);
/// editor->setAppearance(appearance);
/// @endcode
class EditorAppearance {
public:
    /// @brief The size of the annotations' marks the text's font gives them, in percent: by
    ///        default (annotationMarkScale 1)
    static constexpr int USUAL_ANNOTATION_MARK_PERCENT = 100;
    /// @brief The least size of the annotations' marks, in percent
    static constexpr int MIN_ANNOTATION_MARK_PERCENT = 50;
    /// @brief The most size of the annotations' marks, in percent
    static constexpr int MAX_ANNOTATION_MARK_PERCENT = 300;

    /// @brief Current editor color mode (light/dark toggle)
    ///
    /// This is independent from the application theme. User can have:
    /// - Dark app theme with light editor
    /// - Light app theme with dark editor
    EditorColorMode colorMode{EditorColorMode::Dark};

    EditorColors colors;                       ///< Color palette
    EditorTypography typography;               ///< Typography settings
    PageLayout pageLayout;                     ///< Page mode layout
    TypewriterSettings typewriter;             ///< Typewriter mode settings
    FocusModeSettings focusMode;               ///< Focus mode settings
    DistractionFreeSettings distractionFree;   ///< Distraction-free mode settings
    CursorSettings cursor;                     ///< Cursor appearance settings
    TextFrameBorder textFrameBorder;           ///< Text frame border settings
    PageMarginsConfig pageMargins;             ///< The page's margins, in every view
    double annotationMarkScale{1.0};           ///< Size of the annotations' marks (1 = 100%)
    AnnotationCardSettings annotationCards;    ///< The annotations' cards under the paragraphs
    SceneBreakLook sceneBreakLook{SceneBreakLook::Asterisks};  ///< How the scene breaks look
    bool showFormattingMarks{false};           ///< View > Show Formatting Marks
    MarginNumbers marginNumbers;               ///< View > Margin Numbering
    /// The fields (the date, the book's title, a caption's number) on a gray background
    /// (Settings > Editor > General); without it a broken cross-reference keeps its own
    bool fieldShading{true};
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_EDITOR_APPEARANCE_H
