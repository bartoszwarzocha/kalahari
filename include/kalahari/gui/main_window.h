// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window.h
/// @brief Main application window (Qt6 QMainWindow subclass)
///
/// This file defines the MainWindow class, which is the primary GUI window
/// for Kalahari Writer's IDE. It manages menus, toolbars, status bar, and
/// dockable panels.
///
/// OpenSpec #00038 Phase 4: Dock/panel management delegated to DockCoordinator.
/// OpenSpec #00038 Phase 7: Document operations delegated to DocumentCoordinator.

#ifndef KALAHARI_GUI_MAIN_WINDOW_H
#define KALAHARI_GUI_MAIN_WINDOW_H

#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/edit_target.h"
#include "kalahari/gui/toolbar_manager.h"

#include <QAction>
#include <QByteArray>
#include <QLabel>
#include <QList>
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <QTabWidget>
#include <QToolBar>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

class QColor;
class QDockWidget;
class QCloseEvent;
class QShowEvent;
class QTimer;
class QToolButton;

namespace kalahari {

namespace core {
    class ProjectManager;
    struct Theme;  // Forward declaration for Theme (Task #00023)
} // namespace core

namespace editor {
class BookEditor;
struct TabGuideOutcome;
} // namespace editor

namespace gui {

enum class TableCommand;  // The commands of the Table menu (command_registrar.h)
enum class ImageCommand;  // The commands of the Image menu (command_registrar.h)
enum class TabGuideCommand;  // The commands of the tab guides (command_registrar.h)

// Forward declarations for panels
class DashboardPanel;
class EditorPanel;
class PreviewPanel;
class NavigatorPanel;
class PropertiesPanel;
class LogPanel;
class MenuBuilder;      // Task #00025
class BusyIndicator;    // Reusable spinner overlay
class StatusBarStatistics;  // Counts of the document in front in the status bar
class DiagnosticController;  // OpenSpec #00038 - Diagnostic/dev mode controller
class DockCoordinator;  // OpenSpec #00038 Phase 4 - Dock/panel management
class PluginCoordinator;  // The commands and panels of the plugins
class SettingsCoordinator;  // OpenSpec #00038 Phase 5 - Settings management
class NavigatorCoordinator;  // OpenSpec #00038 Phase 6 - Navigator handlers
class DocumentCoordinator;  // OpenSpec #00038 Phase 7 - Document operations
class AnnotationsCoordinator;
class ParagraphMarksCoordinator;
class MaterialListCoordinator;
class PlotBoardCoordinator;
class EditCoordinator;
class SpecialCharacterCoordinator;
class VersionsCoordinator;
class StyleCoordinator;
class BookExportCoordinator;
class BookImportCoordinator;
class CaptionCoordinator;
class FootnoteCoordinator;
class ChapterBreakCoordinator;
class ClippingsCoordinator;
class FieldCoordinator;
class GoToCoordinator;
class BookSearchCoordinator;
class ImageFilterCoordinator;
class SpellingCoordinator;
class GrammarCoordinator;
class SpellingPanelCoordinator;
class BookDictionaryCoordinator;
class CardNamesCoordinator;
class CardsInTextCoordinator;
class RepetitionsCoordinator;
class DocumentWindows;
class WritingStatsCoordinator;
class NotificationCoordinator;
class ColorMenu;
class ListSetsMenu;
namespace utils {
class DistractionFreeLayout;  // The window's layout for Distraction-Free writing
} // namespace utils

/// @brief Main application window
///
/// MainWindow is the top-level QMainWindow subclass for Kalahari.
/// It provides:
/// - File and Edit menus
/// - Toolbar with common actions
/// - Status bar
/// - Signal/slot connections for actions
///
/// Example usage:
/// @code
/// QApplication app(argc, argv);
/// MainWindow window;
/// window.show();
/// return app.exec();
/// @endcode
class MainWindow : public QMainWindow {
    Q_OBJECT  // Required for signals/slots!

public:
    /// @brief Constructor
    /// @param parent Parent widget (nullptr for top-level window)
    explicit MainWindow(QWidget* parent = nullptr);

    /// @brief Destructor - disconnects signals, then destroys the parts of the window before its
    ///        book and its commands, which they use
    ~MainWindow() override;

    /// @brief The book of this window, open in it or not: each window has its own, and the
    ///        objects of the window are given it
    [[nodiscard]] core::ProjectManager& book() const { return *m_book; }

    /// @brief The commands of this window: its menus, toolbars and keys run them, on its texts
    [[nodiscard]] CommandRegistry& commands() const { return *m_commands; }

    /// @brief Enable diagnostic mode (show Diagnostics menu)
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    void enableDiagnosticMode();

    /// @brief Disable diagnostic mode (hide Diagnostics menu)
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    void disableDiagnosticMode();

    /// @brief Check if diagnostic mode is enabled
    /// @return true if diagnostic mode is active, false otherwise
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    [[nodiscard]] bool isDiagnosticMode() const;

    /// @brief Enable dev mode (show Dev Tools menu) - Task #00020
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    void enableDevMode();

    /// @brief Disable dev mode (hide Dev Tools menu) - Task #00020
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    void disableDevMode();

    /// @brief Check if dev mode is enabled - Task #00020
    /// @return true if dev mode is active, false otherwise
    /// @note Delegates to DiagnosticController (OpenSpec #00038)
    [[nodiscard]] bool isDevMode() const;

    /// @brief Get current active editor panel
    /// @return Active EditorPanel if current tab is an editor, nullptr otherwise
    /// @note Returns nullptr if current tab is Dashboard or other panel type
    /// @note Made public for diagnostic/benchmark access (OpenSpec #00043)
    EditorPanel* getCurrentEditor();

    /// @brief The preview of a material in front, or nullptr
    PreviewPanel* currentPreview();

    /// @brief Open a chapter/element by ID (OpenSpec #00043 - Benchmark CLI)
    /// @param elementId Element ID to open (ProjectElement::id)
    /// @param elementTitle Display title of the element
    /// @note Public wrapper for onNavigatorElementSelected for CLI/benchmark use
    void openChapter(const QString& elementId, const QString& elementTitle);

    /// @brief The menu of the menu bar and of the panels' titles: Qt's panels and toolbars,
    ///        each with an access key
    QMenu* createPopupMenu() override;

    /// @brief The book or the other file to open when the window is shown first, given on the
    /// command line; it takes the place of the last book
    void setStartupFile(const QString& path);

    // =========================================================================
    // The book windows of the program
    // =========================================================================

    /// @brief The first window of the program: shown first, it opens the file of the command
    /// line (setStartupFile()) or, when the settings say so, the books of the last work, the
    /// first one in it and each other one in a window of its own. The other windows open
    /// nothing by themselves.
    void setFirstWindow(bool first) { m_firstWindow = first; }

    /// @brief The book windows of the program, in the order they were made
    static QList<MainWindow*> windows();

    /// @brief The book window that has @p widget (itself, a window of its own of its tabs or a
    /// dialog over it); none: no book window has it
    static MainWindow* windowOf(const QWidget* widget);

    /// @brief The book window that has the book of @p manifest (its .klh file) open; none:
    /// no window has it open
    static MainWindow* windowOfBook(const QString& manifest);

    /// @brief The book window in front, or the one in front last when the program is not in
    /// front (a window of its own of its tabs counts as it); none: no window
    static MainWindow* frontWindow();

    /// @brief File > Export: the texts of the book as the window has them (also for the
    ///        plugins)
    [[nodiscard]] BookExportCoordinator* bookExportCoordinator() const
    {
        return m_bookExportCoordinator;
    }

    /// @brief The commands and panels of the plugins in the window
    [[nodiscard]] PluginCoordinator* pluginCoordinator() const { return m_pluginCoordinator; }

    /// @brief The notifications of this window (Settings > Notifications)
    [[nodiscard]] NotificationCoordinator* notifications() const
    {
        return m_notificationCoordinator;
    }

    /// @brief Window > New Window: a new book window with the Dashboard, its panels and bars
    /// as in this one, a little lower and to the right; it closes and is deleted on its own
    MainWindow* openNewWindow();

    /// @brief Open the book of @p manifest in a new window (openNewWindow())
    MainWindow* openBookInNewWindow(const QString& manifest);

    /// @brief File > Exit: close every book window, asking once about the unsaved changes of
    /// all of them, over @p asking; the books open then are the books of the last work
    /// @return false: the writer cancelled, or something could not be saved, and every window
    ///         stays open
    static bool closeAllWindows(MainWindow* asking);

public slots:
    /// @brief A later start of the program handed over its request: the window comes to the
    /// front, as it was, and opens @p path (a book or another file; empty: nothing). While a
    /// window that asks something is open, it comes to the front and nothing is opened.
    void onLaterStart(const QString& path);

private:
    /// @brief Register all commands in CommandRegistry
    ///
    /// Registers core commands (File, Edit, Help) with:
    /// - Command IDs (e.g., "file.new", "edit.undo")
    /// - Display names and tooltips
    /// - Keyboard shortcuts
    /// - Execute callbacks
    /// - Enable/disable state callbacks
    /// @note Must be called BEFORE createMenus() and createToolbars()
    void registerCommands();

    /// @brief Book > Join Book as Volume...: NavigatorCoordinator::onRequestJoinVolume(), with
    /// the changes of the book saved first when another window has it open
    void joinBookAsVolume();

    /// @brief Create menu bar from CommandRegistry
    ///
    /// Uses MenuBuilder to dynamically build menus from registered commands.
    void createMenus();

    /// @brief Create main toolbar from CommandRegistry
    ///
    /// Uses ToolbarManager to build the toolbars from registered commands.
    void createToolbars();

    /// @brief Create status bar
    ///
    /// Shows "Ready" message on application start.
    void createStatusBar();

    /// @brief Create dockable panels
    ///
    /// Delegates to DockCoordinator (OpenSpec #00038 Phase 4).
    void createDocks();

    /// @brief The cards of characters, locations and items: Open Card of the short card opens
    /// the full card on a tab, the gears of both open Settings > Cards, a portrait from a file
    /// shows in the Navigator as a new material
    void connectCards();

    /// @brief Open the full card of card @p cardId on a tab, as the Navigator opens it
    void openCard(const QString& cardId);

    /// @brief Book > Link Paragraph with Card... and Book > Open Card at Cursor
    ///        (CardsInTextCoordinator), with their states following the text with the keys
    void createCardsInText();

    /// @brief Reset the layout to default: the toolbars (ToolbarManager) and the panels
    /// @note Delegates to DockCoordinator (OpenSpec #00038 Phase 4).
    void resetLayout();

    /// @brief Book > Book Properties...: the Properties panel in front with the book's
    /// properties, its first field ready for typing
    void showBookProperties();

    /// @brief The book's dictionary: its page on a tab (Book > Book Dictionary..., Book
    /// Dictionary in the Navigator) and its windows (Add Name... and Edit Rule... of the text
    /// and of the Spelling and Grammar panel)
    /// @note Call after the spelling and its panel are made
    void createBookDictionary();

    /// @brief The names of the cards in the book's dictionary (CardNamesCoordinator): Create
    /// Card of the texts and the declension of the cards
    /// @note Call after the book's dictionary and the Navigator's coordinator are made
    void createCardNames();

    /// @brief Make the Book menu and the commands of the open book follow it
    ///
    /// New Chapter... is named after the texts it adds (New Story... in a collection of short
    /// stories) and, like Book Properties..., Close Book and the export of the book's archive,
    /// works only with a book open.
    void updateBookCommands();

    // NOTE: createDiagnosticMenu, removeDiagnosticMenu, createDevToolsMenu, removeDevToolsMenu
    // moved to DiagnosticController (OpenSpec #00038)

    // NOTE: setupDockTitleBar, refreshDockIcons moved to DockCoordinator (OpenSpec #00038 Phase 4)

protected:
    /// @brief Save perspective on close
    /// @param event Close event
    void closeEvent(QCloseEvent* event) override;

    /// @brief Restore perspective on show
    /// @param event Show event
    void showEvent(QShowEvent* event) override;

private slots:
    // NOTE: Document operations (onNewDocument, onNewProject, onOpenDocument, onSaveDocument,
    // onSaveAsDocument, onSaveAll, onOpenRecentFile, onOpenStandaloneFile, openStandaloneFile,
    // onAddToProject, onExportArchive, onImportArchive, onProjectOpened, onProjectClosed)
    // moved to DocumentCoordinator (OpenSpec #00038 Phase 7)

    /// @brief Slot for File > Exit action
    void onExit();

    /// @brief Slot for Edit > Undo action
    void onUndo();

    /// @brief Slot for Edit > Redo action
    void onRedo();

    /// @brief Slot for Edit > Cut action
    void onCut();

    /// @brief Slot for Edit > Copy action
    void onCopy();

    /// @brief Slot for Edit > Paste action
    void onPaste();

    /// @brief Slot for Edit > Select All action
    void onSelectAll();

    /// @brief Do @p edit on the element with the keys
    /// @return Whether the status bar is to say what it did: it did something, and not in a
    ///         view that says it itself (the plot board)
    bool editToTell(EditCommand edit);

    /// @brief Slot for Edit > Find... (search bar of the current editor)
    void onFind();

    /// @brief Slot for Edit > Find Next
    void onFindNext();

    /// @brief Slot for Edit > Find Previous
    void onFindPrevious();

    /// @brief Slot for Edit > Find & Replace... (search bar with replacing)
    void onFindReplace();

    /// @brief Slot for Edit > Settings action
    void onSettings();

    // =========================================================================
    // Format Actions (OpenSpec #00042 Phase 7.2)
    // =========================================================================

    /// @brief Slot for Format > Bold action
    void onFormatBold();

    /// @brief Slot for Format > Italic action
    void onFormatItalic();

    /// @brief Slot for Format > Underline action
    void onFormatUnderline();

    /// @brief Slot for Format > Strikethrough action
    void onFormatStrikethrough();

    /// @brief Slot for Format > Align Left action
    /// @brief Format > Font Color or Highlight Color: give the selection in the editor in
    ///        front, or the text typed next, a color (invalid: automatic, or no highlight)
    void applyColor(const QColor& color, bool highlight);

    void onAlignLeft();

    /// @brief Slot for Format > Align Center action
    void onAlignCenter();

    /// @brief Slot for Format > Align Right action
    void onAlignRight();

    /// @brief Slot for Format > Justify action
    void onAlignJustify();

    // =========================================================================
    // View Mode Actions (OpenSpec #00042 Phase 7.3)
    // =========================================================================

    /// @brief Set editor view mode to Continuous
    void onViewModeContinuous();

    /// @brief Set editor view mode to Page Layout
    void onViewModePage();

    /// @brief Turn typewriter scrolling on or off in every editor (remembered)
    void onTypewriterToggle();

    /// @brief Show the cursor's page and the zoom of the editor in front in the status bar, or
    /// the zoom of the preview of a material in front
    void updatePageStatus();

    /// @brief A command of the tab guides in the text in front (Format > Align Text), what
    ///        it did in the status bar
    void onTabGuide(TabGuideCommand command);

    /// @brief What a command of the tab guides did, as the status bar says it; empty when it
    ///        changed nothing in a text only read (the text says so itself)
    [[nodiscard]] static QString tabGuideMessage(const editor::TabGuideOutcome& outcome);

    /// @brief Show "Read-only" with a lock in the status bar while the open book is
    /// read-only, its tooltip saying why
    void updateReadOnlyStatus();

    /// @brief Turn Focus on or off in every editor (remembered; the view mode stays)
    void onFocusToggle();

    /// @brief Turn the dark paper of every editor on or off (remembered)
    void onDarkPaperToggle();

    /// @brief Show or hide the border around the text of every editor (remembered)
    void onTextFrameBorderToggle();

    /// @brief Show or hide the cards of the annotations under the paragraphs of every editor
    ///        (remembered)
    void onAnnotationCardsToggle();

    /// @brief Show or hide the formatting marks of every editor (remembered)
    void onFormattingMarksToggle();

    /// @brief Number the lines or the paragraphs of every editor on the margin, or not
    ///        (remembered); the numbering on chosen again turns it off
    /// @param mode A name of the settings: editor::MARGIN_NUMBERING_NONE, ..._LINES, ..._PARAGRAPHS
    void onMarginNumbering(const QString& mode);

    /// @brief Turn Distraction-Free writing on or off (the view mode stays)
    void onDistractionFreeToggle();

    /// @brief Give every editor Distraction-Free, or take it back, as the window lays out
    void onDistractionFreeChanged(bool enabled);

    /// @brief The commands of the Table menu in the book's text with the keys: greyed out
    ///        where they do nothing, saying why (EditCoordinator::addTextCommands())
    void addTableCommands();

    /// @brief Do a command of the Table menu in @p text: its window, of the text's panel,
    ///        or the change itself
    void onTableCommand(editor::BookEditor& text, TableCommand command);

    /// @brief The commands of the Image menu on the selected image of the book's text with
    ///        the keys: greyed out where they do nothing, saying why; its filter checked
    void addImageCommands();

    /// @brief Do a command of the Image menu on the selected image of @p text: its window,
    ///        of the text's panel, or the change itself
    void onImageCommand(editor::BookEditor& text, ImageCommand command);

    /// @brief Update action states based on editor state
    ///
    /// Called when cursor position or selection changes in BookEditor, and when the tab
    /// in front changes. Updates enabled/checked state for Edit and Format menu actions;
    /// without a document in front the commands of the document are greyed out.
    void updateEditorActionStates();

    /// @brief Whether a document (a chapter or a text file) is in front
    [[nodiscard]] bool hasDocumentInFront();

    /// @brief Slot for Help > About action
    void onAbout();

    /// @brief Slot for Navigator element selection (Task #00015, OpenSpec #00033)
    /// @param elementId Unique ID of the selected element (ProjectElement::id)
    /// @param elementTitle Display title of the element
    /// @note Delegates to NavigatorCoordinator (OpenSpec #00038 Phase 6)
    void onNavigatorElementSelected(const QString& elementId, const QString& elementTitle);

    // NOTE: onDiagModeChanged moved to DiagnosticController (OpenSpec #00038)
    // MainWindow forwards to controller

    /// @brief Slot for theme changed (Task #00023)
    /// @param theme New theme to apply to IconRegistry
    void onThemeChanged(const kalahari::core::Theme& theme);

    // NOTE: onApplySettings moved to SettingsCoordinator (OpenSpec #00038 Phase 5)
    // NOTE: Navigator context menu handlers moved to NavigatorCoordinator (OpenSpec #00038 Phase 6)
    // NOTE: All diagnostic tool slots (onDiag*) moved to DiagnosticController (OpenSpec #00038)
    // NOTE: All dev tools slots (onDevTools*) moved to DiagnosticController (OpenSpec #00038)

private:
    // The book and the commands of the window: made first, destroyed after its parts
    std::unique_ptr<core::ProjectManager> m_book;
    std::unique_ptr<CommandRegistry> m_commands;

    // Actions removed - now managed by CommandRegistry
    // All actions are dynamically created from Command structs

    // Menus
    QMenu* m_fileMenu = nullptr;
    QMenu* m_editMenu = nullptr;
    QMenu* m_viewMenu = nullptr;
    QMenu* m_helpMenu = nullptr;

    // Toolbars (Task #00019)
    std::unique_ptr<ToolbarManager> m_toolbarManager;

    // Menu builder (Task #00025 - centralized icon refresh)
    std::unique_ptr<MenuBuilder> m_menuBuilder;

    // Dock/panel coordinator (OpenSpec #00038 Phase 4)
    DockCoordinator* m_dockCoordinator = nullptr;  ///< Manages dock widgets and panels

    // First show flag (for geometry restore)
    bool m_firstShow = true;

    /// The first window of the program (setFirstWindow())
    bool m_firstWindow = false;

    /// @brief The layout of the window a new window came from (openNewWindow()): taken in place
    /// of the saved one when it is shown first
    struct Layout {
        QByteArray geometry;
        QByteArray state;
    };
    std::optional<Layout> m_layoutFrom;

    /// @brief Restore the size and place of the window and its panels and bars when it is shown
    /// first: those of the window it came from, or the saved ones
    void restoreLayout();

    /// @brief When shown first: the file of the command line, or the books of the last work
    void openAtStart();

    /// @brief Keep the annotation or the note being written
    void finishWriting();

    /// The book or file given on the command line, opened at the first show
    QString m_startupFile;

    // Diagnostic/Dev mode controller (OpenSpec #00038)
    DiagnosticController* m_diagnosticController = nullptr;  ///< Manages diagnostic/dev mode
                                                             ///< and menus

    // Settings coordinator (OpenSpec #00038 Phase 5)
    SettingsCoordinator* m_settingsCoordinator = nullptr;  ///< Manages settings dialog and
                                                           ///< application

    // Navigator coordinator (OpenSpec #00038 Phase 6)
    NavigatorCoordinator* m_navigatorCoordinator = nullptr;  ///< Manages navigator panel
                                                             ///< interactions

    // Document coordinator (OpenSpec #00038 Phase 7)
    DocumentCoordinator* m_documentCoordinator = nullptr;  ///< Manages document lifecycle and
                                                           ///< file operations

    /// @brief The annotation commands and the Annotations panel
    AnnotationsCoordinator* m_annotationsCoordinator{nullptr};
    /// @brief The paperclips beside the paragraphs that materials are linked with
    ParagraphMarksCoordinator* m_paragraphMarksCoordinator{nullptr};
    /// @brief The lists of the kinds of materials on their tabs
    MaterialListCoordinator* m_materialListCoordinator{nullptr};
    /// @brief The plot board of the book and its outline on their tab
    PlotBoardCoordinator* m_plotBoardCoordinator{nullptr};
    /// @brief What the program tells the writer on its own, where the settings say
    NotificationCoordinator* m_notificationCoordinator{nullptr};
    /// @brief The statistics bar and the goals of writing
    WritingStatsCoordinator* m_writingStatsCoordinator{nullptr};
    SpellingCoordinator* m_spellingCoordinator{nullptr};
    /// Insert > Special Character... and Insert > Quick Character
    SpecialCharacterCoordinator* m_specialCharacterCoordinator{nullptr};
    GrammarCoordinator* m_grammarCoordinator{nullptr};

    /// @brief The Spelling and Grammar panel and when it shows
    SpellingPanelCoordinator* m_spellingPanelCoordinator{nullptr};

    /// @brief The book's dictionary on its tab and its windows
    BookDictionaryCoordinator* m_bookDictionaryCoordinator{nullptr};

    /// @brief The names of the cards in the book's dictionary
    CardNamesCoordinator* m_cardNamesCoordinator{nullptr};

    /// @brief Book > Link Paragraph with Card... and Book > Open Card at Cursor
    CardsInTextCoordinator* m_cardsInTextCoordinator{nullptr};

    /// @brief The Repetitions panel, the marks of the repeated words and Next Repetition
    RepetitionsCoordinator* m_repetitionsCoordinator{nullptr};

    /// @brief Undo, Redo, Cut, Copy, Paste and Select All on the element with the keys
    EditCoordinator* m_editCoordinator{nullptr};

    /// @brief The submenus of Format > Font Color and Highlight Color
    ColorMenu* m_fontColorMenu{nullptr};
    ColorMenu* m_highlightColorMenu{nullptr};
    ListSetsMenu* m_listSetsMenu{nullptr};  ///< Format > Pick List Set

    /// @brief Save Version and Version History of the texts of the book
    VersionsCoordinator* m_versionsCoordinator{nullptr};

    /// @brief New, changed and deleted paragraph styles of the book
    StyleCoordinator* m_styleCoordinator{nullptr};

    /// @brief The numbered captions of the book, cross-references and lists of figures
    CaptionCoordinator* m_captionCoordinator{nullptr};

    /// @brief Insert > Footnote and Endnote, and the frame of a note's text
    FootnoteCoordinator* m_footnoteCoordinator{nullptr};

    /// @brief File > Export > DOCX and Markdown
    BookExportCoordinator* m_bookExportCoordinator{nullptr};
    /// @brief File > Import > DOCX, Markdown and Plain Text
    BookImportCoordinator* m_bookImportCoordinator{nullptr};

    /// @brief The commands and panels of the plugins
    PluginCoordinator* m_pluginCoordinator{nullptr};

    /// @brief Edit > Find in Book... and Replace All in Book, in the Search panel
    BookSearchCoordinator* m_bookSearchCoordinator{nullptr};
    ChapterBreakCoordinator* m_chapterBreakCoordinator{nullptr};
    /// Insert > Date && Time..., Insert > Field... and what the fields of the texts show
    FieldCoordinator* m_fieldCoordinator{nullptr};
    /// Edit > Go To...
    GoToCoordinator* m_goToCoordinator{nullptr};

    /// @brief Edit > Cut to Clippings and Insert > Clipping from the Workshop
    ClippingsCoordinator* m_clippingsCoordinator{nullptr};

    /// @brief Image > Filter > Same Filter for All Images...
    ImageFilterCoordinator* m_imageFilterCoordinator{nullptr};

    // Fullscreen mode (OpenSpec #00040)
    QByteArray m_savedGeometryBeforeFullscreen;       ///< Saved geometry before entering fullscreen

    // Distraction-Free writing: full screen with the bars, panels and tabs hidden
    utils::DistractionFreeLayout* m_distractionFreeLayout{nullptr};

    /// @brief The texts of the tabs, also in the windows of their own the tabs are moved to
    DocumentWindows* m_documentWindows{nullptr};

    /// @brief Whether Distraction-Free writing is on
    [[nodiscard]] bool isDistractionFree() const;

    // Status bar: the counts, the page and the zoom of the document in front
    StatusBarStatistics* m_statusBarStatistics{nullptr};  ///< Words, characters, reading time
    QLabel* m_pageLabel{nullptr};                     ///< Page of the cursor (Page Layout view)
    QLabel* m_zoomLabel{nullptr};                     ///< Zoom of the editor in front
    QToolButton* m_readOnlyStatus{nullptr};           ///< "Read-only" with a lock, while the
                                                      ///< open book is read-only

    // OpenSpec #00043: Debounce timer for action state updates
    QTimer* m_actionStateDebounceTimer{nullptr};      ///< Debounce rapid cursor changes

    // NOTE: m_standaloneFilePaths moved to DocumentCoordinator (OpenSpec #00038 Phase 7)
    // NOTE: m_dirtyChapters and m_currentElementId moved to NavigatorCoordinator (OpenSpec #00038 Phase 6)

    /// @brief Single source-of-truth predicate for unsaved changes
    /// @return true if there are any unsaved changes anywhere
    ///
    /// What DocumentCoordinator::unsavedDocumentNames() names, as the questions do:
    /// - book open: the open elements whose texts differ from their saved texts, or the
    ///   data of the book (ProjectManager::isDirty)
    /// - always: the files outside the book whose texts differ from their saved texts
    [[nodiscard]] bool hasUnsavedChanges() const;

    /// @brief The title of the window: the open book, "Rain - Kalahari"; without a book,
    /// "Kalahari"
    void updateWindowTitle();

    /// @brief Toggle fullscreen mode (OpenSpec #00040)
    void toggleFullScreen();

    /// @brief Run @p open, which may open a document or bring one to the front; the document
    ///        then in front gets the keys
    void openGivingKeys(const std::function<void()>& open);

    /// @brief Give the keys to the text of the document in front, opened or brought to the
    ///        front: its cursor shows, and what is typed next goes there, as in Word and
    ///        LibreOffice
    void focusCurrentText();

    /// @brief Put the cursor of the chapter @p elementId, just opened, where it was when the
    ///        chapter was closed last, unless the settings say that a chapter opens at its start
    void placeOpenedChapterCursor(const QString& elementId);

    /// @brief Keep in the book where the cursor of @p editor is, when it shows a chapter
    void rememberChapterCursor(const EditorPanel* editor);

    /// @brief Keep in the book where the cursor of every open chapter is
    void rememberChapterCursors();

    // NOTE: collectCurrentSettings moved to SettingsCoordinator (OpenSpec #00038 Phase 5)
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_MAIN_WINDOW_H
