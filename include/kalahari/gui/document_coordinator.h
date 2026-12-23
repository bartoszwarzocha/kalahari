// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator.h
/// @brief Document lifecycle and file operations coordination for MainWindow
///
/// OpenSpec #00038 - Phase 7: Extract Document Operations from MainWindow
/// This class manages document lifecycle, project operations, and archive import/export.

#ifndef KALAHARI_GUI_DOCUMENT_COORDINATOR_H
#define KALAHARI_GUI_DOCUMENT_COORDINATOR_H

#include "kalahari/core/standalone_file.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari::gui::dialogs {
enum class NewBookOpening;
}  // namespace kalahari::gui::dialogs

namespace kalahari::core {

class ProjectManager;
struct KindWords;
struct NewProject;
struct ProjectElement;
enum class OpenFailure;
} // namespace kalahari::core

namespace kalahari::editor {
class StyleResolver;
class StatisticsCollector;
} // namespace kalahari::editor

class QMainWindow;
class QTabWidget;
class QStatusBar;
class QWidget;

namespace kalahari::gui {

class NavigatorPanel;
class NavigatorCoordinator;
class StandaloneInfoBar;
class EditorPanel;

/// @brief Coordinates document lifecycle and file operations
///
/// Manages:
/// - New document/project creation
/// - Open/Save/SaveAs operations
/// - Recent files handling
/// - Standalone file operations
/// - Archive import/export
/// - Project open/close lifecycle
///
/// Example usage:
/// @code
/// auto coordinator = new DocumentCoordinator(
///     book, commands,
///     {mainWindow, centralTabs, navigatorPanel, navigatorCoordinator, standaloneInfoBar,
///      statusBar},
///     [this]() { updateWindowTitle(); },
///     [this]() { return hasUnsavedChanges(); },
///     this
/// );
/// @endcode
///
/// Its source files: construction (document_coordinator.cpp), new files and books (_new),
/// opening and closing books (_books) and why a book does not open (_open_errors), saving
/// (_saving), the files outside the book (_standalone_files) and saving them
/// (_standalone_saving), the info bar and its notices (_info_bar), adding files to the book
/// (_add_to_book), the archives (_archives) and the book opened and closed (_lifecycle).
class DocumentCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief Callback type for updating window title
    using WindowTitleUpdater = std::function<void()>;

    /// @brief Callback type for the single unsaved-changes predicate
    ///
    /// Returns true if there are ANY unsaved changes anywhere (content, structure,
    /// standalone tabs). Provided by MainWindow::hasUnsavedChanges() so every save
    /// prompt path in this coordinator consults one coherent source of truth.
    using HasUnsavedChangesGetter = std::function<bool()>;

    /// @brief The parts of its window that it works with
    struct WindowParts {
        QMainWindow* mainWindow = nullptr;                     ///< Parent of its dialogs
        QTabWidget* centralTabs = nullptr;                     ///< The tabs of the texts
        NavigatorPanel* navigatorPanel = nullptr;              ///< The structure of the book
        NavigatorCoordinator* navigatorCoordinator = nullptr;  ///< Opens the elements, keeps
                                                               ///< their changes
        StandaloneInfoBar* standaloneInfoBar = nullptr;        ///< The info bar under the tabs
        QStatusBar* statusBar = nullptr;                       ///< For the messages of the
                                                               ///< commands
    };

    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param parts The parts of its window
    /// @param updateTitle Callback to update window title
    /// @param hasUnsavedChanges Callback that tells whether anything has unsaved changes
    /// @param parent Parent QObject
    explicit DocumentCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                 const WindowParts& parts, WindowTitleUpdater updateTitle,
                                 HasUnsavedChangesGetter hasUnsavedChanges,
                                 QObject* parent = nullptr);

    /// @brief Destructor
    ~DocumentCoordinator() override = default;

    // =========================================================================
    // Document state accessors
    // =========================================================================

    /// @brief Get the files of the navigator's "Other Files" (opened outside the project)
    [[nodiscard]] const QStringList& standaloneFilePaths() const { return m_standaloneFilePaths; }

    /// @brief Let the info bar of a standalone file show, or keep it hidden
    ///
    /// Distraction-Free writing keeps it hidden with the window's other bars.
    /// @param allowed false to hide it until it is allowed again
    void setInfoBarAllowed(bool allowed);

    /// @brief Say @p message under the text of @p editor, of what was just done to it, with a
    /// button @p actionText that does @p action (e.g. undoes it)
    ///
    /// The info bar shows it while the tab of the editor is in front, until the text changes,
    /// the writer closes it or another notice comes.
    /// @param editor The tab of the text
    /// @param message The notice
    /// @param actionText Its button, with a mnemonic; empty: none
    /// @param actionToolTip The tooltip of its button
    /// @param action What the button does; the notice goes before it
    void showNotice(EditorPanel* editor, const QString& message, const QString& actionText,
                    const QString& actionToolTip, std::function<void()> action);

    /// @brief A button of a notice (showNotice())
    struct NoticeAction {
        QString text;                  ///< With a mnemonic; empty: no button
        QString toolTip;               ///< Its tooltip
        std::function<void()> action;  ///< What it does; the notice goes before it
    };

    /// @brief As showNotice() above, with two buttons; without @p editor the notice is under
    ///        any tab, until another one comes, the writer closes it or the book closes
    void showNotice(EditorPanel* editor, const QString& message, const NoticeAction& first,
                    const NoticeAction& second);

    /// @brief Whether a notice is shown under the text of @p editor (showNotice())
    [[nodiscard]] bool hasNotice(const EditorPanel* editor) const;

    // =========================================================================
    // The other book windows of the program
    // =========================================================================

    /// @brief Where a book opened while another one is open in the window goes: "ask" (the
    /// question Opening a Book), "new" (a new window) or "this" (in place of the open one)
    static constexpr const char* OTHER_BOOK_KEY = "window.otherBook";

    /// @brief The other book windows of the program, as the book window gives them
    struct OtherWindows {
        /// Bring the other window that has the book of @p manifest (its .klh file) open to the
        /// front, saying so in its info bar; false: no other window has it open
        std::function<bool(const QString& manifest)> showBook;
        /// Open the book of @p manifest in a new window, laid out as this one
        std::function<void(const QString& manifest)> openInNewWindow;
    };

    /// @brief Open the books in the other windows as @p windows gives them: without them a book
    /// opens in this window, in place of the open one, and is never looked for elsewhere
    void setOtherWindows(OtherWindows windows) { m_otherWindows = std::move(windows); }

    /// @brief Say in the info bar that the open book is the one the writer wanted to open again
    /// (from another window), whatever tab is in front, until the bar is closed, another notice
    /// comes or the book closes
    void showBookOpenHere();

    // =========================================================================
    // Per-editor save state
    // =========================================================================

    /// @brief Check whether one editor tab has unsaved changes
    /// @param editor Editor tab: a chapter of the book or a file outside it
    [[nodiscard]] bool isEditorDirty(const EditorPanel* editor) const;

    /// @brief Save one editor tab
    /// @param editor Editor tab to save
    /// @return true when its content is saved; false when saving failed, was cancelled or
    ///         is not possible - the tab then keeps its unsaved changes
    bool saveEditor(EditorPanel* editor);

    /// @brief Drop one editor tab's unsaved changes (it is about to close)
    /// @param editor Editor tab
    void discardEditorChanges(EditorPanel* editor);

    /// @brief Save all unsaved changes: the project and every editor tab
    /// @return true when nothing is left unsaved
    bool saveAllChanges();

    /// @brief Names of what has unsaved changes, for the question whether to save them
    /// @return The book's title (for its chapters and structure) and the name of every
    ///         other editor tab with unsaved changes; empty when nothing is known
    [[nodiscard]] QStringList unsavedDocumentNames() const;

    /// @brief Why Save has nothing to save now: neither a book is open nor a file outside it
    /// is in front
    /// @return The reason, for its tooltip and the status bar; empty while Save saves
    [[nodiscard]] QString whyNotSave() const;

    /// @brief Why Save As has nothing to save under another name now: no file outside the
    /// book is in front, or a chapter of the book is, which is saved with the book
    /// @return The reason, for its tooltip and the status bar; empty while Save As saves
    [[nodiscard]] QString whyNotSaveAs() const;

    /// @brief Why Save All has nothing to save now: neither a book is open nor a file outside
    /// it, in any tab
    /// @return The reason, for its tooltip and the status bar; empty while Save All saves
    [[nodiscard]] QString whyNotSaveAll() const;

public slots:
    // =========================================================================
    // Document operations
    // =========================================================================

    /// @brief New File: with a book open, a new element of the book or an empty text file in
    /// the New File window, with the book (in "Other Files") or outside it; without one, an
    /// empty file outside a book. A file outside the book is listed in the Navigator at once
    /// and saved where and as the writer chooses when it is saved for the first time.
    void onNewDocument();

    /// @brief Create new project
    void onNewProject();

    /// @brief Open document via file dialog
    void onOpenDocument();

    /// @brief Open a recent file: a book, or another file outside a book
    /// @param filePath Path to the file to open
    void onOpenRecentFile(const QString& filePath);

    /// @brief Save current document
    void onSaveDocument();

    /// @brief Save the file of the current tab under a name the writer chooses; a chapter of
    /// the book is saved with the book, and the status bar says so
    void onSaveAsDocument();

    /// @brief Save the book: its changed chapters and its data; what cannot be saved is
    /// reported in a window
    void onSaveBook();

    /// @brief Save all: the book and every open file outside it that has unsaved changes
    ///
    /// A file that cannot be saved is reported and does not stop the others; without a
    /// document, or with nothing changed, the status bar says so.
    void onSaveAll();

    /// @brief Close the book: its chapters close with it, and the files open outside it stay
    /// open with their changes, so only the book's unsaved changes are asked about
    void onCloseDocument();

    // =========================================================================
    // Standalone file operations
    // =========================================================================

    /// @brief Open standalone file via file dialog
    void onOpenStandaloneFile();

    /// @brief Open a chapter (.kchapter) or text file (.txt) outside the project
    /// @param path Absolute path to the file
    ///
    /// A file already open in a tab is shown there, and the file of an element of the open
    /// book opens as the element; other files get a message.
    void openStandaloneFile(const QString& path);

    /// @brief Add the standalone file of the info bar (the current tab's) to the project: a new
    /// file that has no file yet at once, any other file in the Add to Book window
    void onAddToProject();

    /// @brief Add a standalone file to the project, saving its tab's changes first
    /// @param filePath Absolute path to the file
    void addToProject(const QString& filePath);

    /// @brief Remove a file from the navigator's "Other Files" (its tab stays open)
    /// @param path Absolute path to the file
    void removeStandaloneFile(const QString& path);

    // =========================================================================
    // Archive operations
    // =========================================================================

    /// @brief Export the open book to an archive, in the Export Project Archive window
    void onExportArchive();

    /// @brief Import a book from an archive, in the Import Project Archive window
    void onImportArchive();

    // =========================================================================
    // Project lifecycle
    // =========================================================================

    /// @brief Handle project opened event
    /// @param projectPath Path to the opened project
    void onProjectOpened(const QString& projectPath);

    /// @brief Prepare services for project close (before database is destroyed)
    ///
    /// Connected to ProjectManager::projectAboutToClose, so StatisticsCollector
    /// and other services flush data before the database closes.
    void prepareForProjectClose();

    /// @brief Keep which items of the Navigator are expanded, for the next time the open book
    ///        opens
    /// @return false without an open book: nothing was kept
    bool saveNavigatorState();

    /// @brief Handle project closed event
    void onProjectClosed();

    // =========================================================================
    // Style Resolver Access (OpenSpec #00042 Task 7.6)
    // =========================================================================

    /// @brief Get the project's style resolver
    /// @return Pointer to StyleResolver (nullptr if no project open)
    ///
    /// The StyleResolver is connected to the project's database when a project
    /// is opened. It provides paragraph and character style resolution with
    /// inheritance support. When styles change in the database, the resolver
    /// emits stylesChanged() which can be connected to refresh editors.
    [[nodiscard]] editor::StyleResolver* styleResolver() const { return m_styleResolver.get(); }

    // =========================================================================
    // Statistics Collector Access (OpenSpec #00042 Task 7.7)
    // =========================================================================

    /// @brief Get the project's statistics collector
    /// @return Pointer to StatisticsCollector (nullptr if no project open)
    ///
    /// The StatisticsCollector tracks writing statistics (words written/deleted,
    /// active time) and saves them to the project database. It automatically
    /// starts a session when a project is opened and ends it when closed.
    [[nodiscard]] editor::StatisticsCollector* statisticsCollector() const {
        return m_statisticsCollector.get();
    }

signals:
    /// @brief Emitted when a document is opened
    void documentOpened();

    /// @brief Emitted when a document is closed
    void documentClosed();

    /// @brief Emitted when document is modified
    void documentModified();

    /// @brief Emitted when recent files list is updated
    void recentFilesUpdated();

    /// @brief Emitted when window title should be updated
    /// @param title New window title
    void windowTitleChanged(const QString& title);

private:
    /// @brief The id under which the Navigator keeps the expanded items of the book in
    ///        @p projectPath
    [[nodiscard]] static QString navigatorStateId(const QString& projectPath);

    /// @brief Before a command that puts another book in the place of the open one: asks
    /// whether to save the book's changes or, without changes, whether to close it
    /// @param saveQuestion The question with unsaved changes; "%1" is the book's title
    /// @param closeQuestion The question without them; "%1" is the book's title
    /// @return true when no book is open or the writer agreed; false: the command stops
    bool agreeToCloseBook(const QString& saveQuestion, const QString& closeQuestion);

    /// @brief The title of the open book; without one, the name of its folder
    [[nodiscard]] QString openBookTitle() const;

    /// @brief Open the book of @p manifest (its .klh file) in this window or in another one:
    /// the window that has it open comes to the front; with a book open here, the settings or
    /// the writer say where it goes (placeForBook())
    void openBook(const QString& manifest);

    /// @brief Whether the book of @p manifest opens in this window, with another book open in
    /// it: a book that cannot be opened is reported, one for a new window opens there, and the
    /// open book closes, its changes handled, when the writer agrees
    /// @return false: nothing more is to be done here
    bool opensHere(const QString& manifest);

    /// @brief Where a book goes while another one is open in the window
    enum class Place {
        NewWindow,        ///< A new window: the open book stays
        ThisWindowAsked,  ///< In place of the open book, as the writer answered the question
        ThisWindow,       ///< In place of the open book, as the settings say (or one window)
        Cancel            ///< Nowhere
    };

    /// @brief Where the book named @p name goes while a book is open in the window: as the
    /// settings say (OTHER_BOOK_KEY), or as the writer answers the question Opening a Book over
    /// @p parent (none: the window); ThisWindow without other windows
    Place placeForBook(const QString& name, QWidget* parent = nullptr);

    /// @brief Before the open book closes for another one: asks about its unsaved changes, over
    /// @p parent
    /// @param saveQuestion The question; "%1" is the book's title
    /// @return false: the writer cancelled, or the changes could not be saved (it is said)
    bool saveBookBeforeClosing(QWidget* parent, const QString& saveQuestion);

    /// @brief What the writer chose to do with the open book when another book comes
    enum class OpenBookChoice {
        Close,     ///< The open book closes, with its changes saved or not, as the writer said
        KeepOpen,  ///< The open book stays open, and the other book does not open
        Cancel     ///< Nothing happens; the writer returns to the window that asked
    };

    /// @brief Before another book comes while a book is open: asks whether the open book
    /// closes and the other one opens, or the open book stays and the other one does not open;
    /// before the open book closes, asks about its unsaved changes
    /// @param parent The window that asks
    /// @param description Sentence under the heading: what can happen to the other book
    /// @param note Where the book that does not open is found, and where Cancel returns
    /// @param closeText Text of the button that closes the open book and opens the other one
    /// @param keepText Text of the button that keeps the open book open
    /// @param saveQuestion The question about the unsaved changes; "%1" is the book's title
    /// @return The choice; Close when no book is open
    OpenBookChoice askAboutOpenBook(QWidget* parent, const QString& description,
                                    const QString& note, const QString& closeText,
                                    const QString& keepText, const QString& saveQuestion);

    /// @brief Whether the open book has unsaved changes: the text of its chapters open in
    /// tabs, or the book's data; the standalone files are not the book's
    [[nodiscard]] bool bookHasUnsavedChanges() const;

    /// @brief Save the text of the book's chapters open in tabs and the book's data
    /// @return false when some changes could not be saved
    bool saveBook();

    /// @brief The tabs of the chapters of the open book whose texts differ from their saved
    /// texts, in the book window and in windows of their own
    [[nodiscard]] QList<EditorPanel*> unsavedChapters() const;

    /// @brief The other tabs with unsaved changes: of the files outside the book
    [[nodiscard]] QList<EditorPanel*> unsavedFiles() const;

    /// @brief Tell the writer why the book of @p path cannot be opened, in plain words, with
    /// the path and @p problems under Show Details. A book that another program has open
    /// can be tried again, and a book of an older version converted (offerConversion()).
    void showOpenError(const QString& path, const QStringList& problems,
                       core::OpenFailure failure);

    /// @brief Ask the writer whether to convert the book of @p path, saved by an older version
    /// of Kalahari, to the format of this version, and open it when it is converted
    /// (core::ProjectManager::convertOlderBook())
    void offerConversion(const QString& path);

    /// @brief Tell the writer why the book of @p path cannot be opened, when something keeps
    /// it from opening (core::ProjectManager::openFailure()), before the open book is closed
    /// for it
    /// @return true when the book cannot be opened
    bool reportOpenFailure(const QString& path);

    /// @brief Open the first text of the book's body in the editor, e.g. Chapter 1 of a new
    /// book; nothing when the body has no text
    void openFirstText();

    /// @brief Get currently active EditorPanel tab
    /// @return Active EditorPanel or nullptr if not an editor tab
    [[nodiscard]] EditorPanel* getCurrentEditor() const;

    /// @brief Tab of a standalone file, or nullptr when the file is not open
    /// @param path The file, or the key of a new file in the Navigator (openNewFile())
    [[nodiscard]] EditorPanel* findStandaloneEditor(const QString& path) const;

    /// @brief Show the info bar for the current tab's standalone file, or why the open book is
    /// read-only under any other tab (until the writer closes it), or hide it
    void updateStandaloneInfoBar();

    /// @brief No notice under a text any more (showNotice())
    void clearNotice();

    /// @brief List the standalone files in the navigator again after it was cleared, with the
    /// new files that have no file yet
    void relistStandaloneFiles();

    /// @brief A new tab, in front, for a file outside the book, before its text comes
    /// @param file The file; empty for a new file that has no file yet
    /// @param path Its path; empty for a new file
    /// @param iconId The icon of the tab
    /// @param title The text of the tab
    EditorPanel* addFileTab(const core::StandaloneFile& file, const QString& path,
                            const QString& iconId, const QString& title);

    /// @brief Write a standalone file tab's content in the file's own format
    ///
    /// A plain text file keeps the text only: a content with formatting or annotations is
    /// written only after the writer agrees (agreeToSaveAsText()), and then the tab shows
    /// the text of the file.
    /// @param path The tab's file (Save) or a new file the tab moves to (Save As)
    /// @return true when the file was written
    bool writeStandaloneFile(EditorPanel* editor, const QString& path);

    /// @brief Whether to write to the plain text file @p path a content that loses @p lost
    /// there: the writer is asked
    bool agreeToSaveAsText(const core::StandaloneFile::TextLoss& lost, const QString& path);

    /// @brief Save a standalone file tab under a name the user chooses (chapter or text file);
    /// a new file starts in the folder of Open File
    /// @return true when the file was written
    bool saveStandaloneFileAs(EditorPanel* editor);

    /// @brief The element @p elementId, just added to the book with @p title, shown in the
    /// Navigator and, in place of @p fileTab (none: no tab), in the editor; the status bar says
    /// that it was added, as an element of @p kind
    void showAddedElement(const QString& elementId, const QString& title,
                          const core::KindWords& kind, EditorPanel* fileTab);

    /// @brief Add the text of the new file of @p editor, which has no file yet, to the open
    /// book, asking nothing: an element of the main text kind of the book, at the place of its
    /// kind and with the title of a new element of it, whose file is in the book's folder; the
    /// element takes the place of the file's tab
    void addNewFileToProject(EditorPanel* editor);

    /// @brief Mark a standalone file tab and the file in the Navigator as changed, with "*"
    /// before its name, while its text differs from the saved text
    void trackStandaloneChanges(EditorPanel* editor);

    /// @brief Asks in @p window, with a book open, whether the new book @p title takes its
    /// place or is created without opening; Cancel returns to @p window
    dialogs::NewBookOpening askAboutNewBook(QWidget* window, const QString& title);

    /// @brief Create the book of @p request without opening it: the open book stays, the new
    /// one is on the Dashboard and in Recent Books
    /// @param problems What kept it from being created
    /// @return false when it could not be created
    bool createBookWithoutOpening(const core::NewProject& request, QStringList* problems);

    /// @brief Create the book of @p request in place of the open one and open its first text
    /// @param problems What kept it from being created
    /// @return false when it could not be created
    bool createAndOpenBook(const core::NewProject& request, QStringList* problems);

    /// @brief Tell the writer why the book of @p request, made from the template
    /// @p templateId, could not be created: a type that is not installed is named, the rest is
    /// in the details
    void showNewBookFailure(const core::NewProject& request, const QString& templateId,
                            const QStringList& problems);

    /// @brief An empty file outside a book in a new tab named @p title, listed at once in the
    /// Navigator under "Files Outside the Book"; its first save asks where to save it, as a
    /// Kalahari document or a text file
    void openNewFile(const QString& title);

    /// @brief The files of the open book that are open outside it become the tabs of their
    /// elements, in their places and with their unsaved changes: one file is edited in one tab
    void adoptBookFiles();

    /// @brief The text element of the open book whose file the tab of @p file has open, when
    /// its tab can take the file's place: not with changes in a book open read-only
    [[nodiscard]] const core::ProjectElement* elementToOpen(const EditorPanel* file) const;

    /// @brief The tab of @p element opens with the changes of the tab of @p file and takes its
    /// place, and the tab of the file closes
    /// @return The tab of the element; nullptr when it could not be opened (the file stays)
    EditorPanel* openAsElement(EditorPanel* file, const core::ProjectElement& element);

    /// @brief The style resolver and the statistics collector on the database of the open
    /// book, a writing session started
    void connectBookDatabase();

    /// @brief The statistics of the session written and the style resolver and the statistics
    /// collector off the database of the book, before it closes; again after it is harmless
    void disconnectBookDatabase();

    QMainWindow* m_mainWindow;
    QTabWidget* m_centralTabs;
    NavigatorPanel* m_navigatorPanel;
    NavigatorCoordinator* m_navigatorCoordinator;
    StandaloneInfoBar* m_standaloneInfoBar;
    bool m_infoBarAllowed{true};    ///< The info bar may show (not in Distraction-Free)
    bool m_readOnlyBarDismissed{false};  ///< The writer closed the message of the book open
                                         ///< read-only; it shows again with the next book

    /// @brief A notice under a text (showNotice()), or under any tab (showBookOpenHere())
    struct Notice {
        EditorPanel* editor = nullptr;  ///< The tab of the text; null: none, or under any tab
        bool anyTab = false;            ///< Under any tab, whatever is in front
        QString message;
        NoticeAction first;               ///< Its button; without its text none
        NoticeAction second;              ///< Its second button; without its text none
        QMetaObject::Connection changed;  ///< The first change of the text ends it
        QMetaObject::Connection closed;   ///< So does closing its tab
    };
    Notice m_notice;
    OtherWindows m_otherWindows;  ///< The other book windows (setOtherWindows()); none at first
    QStatusBar* m_statusBar;

    WindowTitleUpdater m_updateWindowTitle;
    HasUnsavedChangesGetter m_hasUnsavedChanges;

    /// @brief Files of the navigator's "Other Files" (opened outside the project)
    QStringList m_standaloneFilePaths;

    /// @brief Empty text files made so far, outside a book or with it, for the number in the
    /// names they are given ("Untitled 2")
    int m_newFiles{0};

    /// @brief New files that got a key in the Navigator so far ("untitled:3", openNewFile())
    int m_newFileKeys{0};

    /// @brief Style resolver for the current project (OpenSpec #00042 Task 7.6)
    std::unique_ptr<editor::StyleResolver> m_styleResolver;

    /// @brief Statistics collector for session tracking (OpenSpec #00042 Task 7.7)
    std::unique_ptr<editor::StatisticsCollector> m_statisticsCollector;
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_DOCUMENT_COORDINATOR_H
