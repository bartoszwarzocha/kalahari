// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_coordinator.h
/// @brief Navigator panel interaction coordination for MainWindow
///
/// OpenSpec #00038 - Phase 6: Extract Navigator Handlers from MainWindow
/// This class manages navigator panel signals and coordinates UI responses.

#ifndef KALAHARI_GUI_NAVIGATOR_COORDINATOR_H
#define KALAHARI_GUI_NAVIGATOR_COORDINATOR_H

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_source.h"

#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

#include <functional>
#include <optional>
#include <string>

class QTabWidget;
class QStatusBar;
class QTimer;
class QWidget;

namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari {
namespace core {
    struct ProjectElement;
    struct UnassignedFile;
} // namespace core

namespace editor {
    class StatisticsCollector;
} // namespace editor

namespace gui {

class NavigatorPanel;
class PropertiesPanel;
class BookPageNumbers;
class CardPanel;
class PublishingCardPanel;
class SpreadCard;
class EditorPanel;
class MaterialCardPanel;
class NotificationCoordinator;
class PreviewPanel;
class RelationsBox;

namespace dialogs {
class NewFileDialog;
struct NewFileKind;
class NewQuoteDialog;
} // namespace dialogs

/// @brief Saves the changes of the book of the .klh file it gets when another window has it
/// open; false when some could not be saved (NavigatorCoordinator::onRequestJoinVolume())
using BookSaver = std::function<bool(const QString&)>;

/// @brief Coordinates navigator panel interactions
///
/// Manages:
/// - Element selection (opening chapters in editor tabs)
/// - Rename, delete, move operations
/// - Properties display (element, section, part)
/// - Drag & drop reordering
/// - Per-chapter dirty state tracking
///
/// Example usage:
/// @code
/// auto coordinator = new NavigatorCoordinator(
///     navigatorPanel, propertiesPanel, centralTabs, statusBar, this);
/// connect(coordinator, &NavigatorCoordinator::documentModified,
///         this, &MainWindow::onDocumentModified);
/// @endcode
class NavigatorCoordinator : public QObject {
    Q_OBJECT
    Q_MOC_INCLUDE("kalahari/gui/widgets/relations_box.h")

public:
    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param navigatorPanel Navigator panel instance
    /// @param propertiesPanel Properties panel instance
    /// @param centralTabs Central tab widget for editor tabs
    /// @param statusBar Status bar for feedback messages
    /// @param parent Parent QObject
    explicit NavigatorCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                  NavigatorPanel* navigatorPanel, PropertiesPanel* propertiesPanel,
                                  QTabWidget* centralTabs, QStatusBar* statusBar,
                                  QObject* parent = nullptr);

    /// @brief Destructor
    ~NavigatorCoordinator() override;

    NavigatorCoordinator(const NavigatorCoordinator&) = delete;
    NavigatorCoordinator& operator=(const NavigatorCoordinator&) = delete;
    NavigatorCoordinator(NavigatorCoordinator&&) = delete;
    NavigatorCoordinator& operator=(NavigatorCoordinator&&) = delete;

    /// @brief The Properties panel of its window
    [[nodiscard]] PropertiesPanel* propertiesPanel() const { return m_propertiesPanel; }

    /// @brief Get the current element ID being edited
    [[nodiscard]] QString currentElementId() const { return m_currentElementId; }

    /// @brief Get dirty state for a chapter
    /// @param elementId Element ID to check
    /// @return true if chapter has unsaved changes
    [[nodiscard]] bool isChapterDirty(const QString& elementId) const;

    /// @brief Get all dirty chapter states
    [[nodiscard]] const QMap<QString, bool>& dirtyChapters() const { return m_dirtyChapters; }

    /// @brief Set dirty state for a chapter
    /// @param elementId Element ID
    /// @param dirty Dirty state
    void setChapterDirty(const QString& elementId, bool dirty);

    /// @brief Clear all dirty chapter states
    void clearDirtyChapters();

    /// @brief Discard unsaved changes for a single chapter
    /// @param elementId Element ID whose changes should be discarded
    ///
    /// Clears the chapter dirty state everywhere so nothing goes stale:
    /// - the unsaved text ProjectManager keeps (single source of truth)
    /// - the m_dirtyChapters display cache
    /// - the navigator "*" indicator (via chapterDirtyStateChanged)
    /// Does NOT persist any content. Used by the tab-close discard path, and when the text
    /// of the chapter's tab is the saved text again.
    void discardChapterChanges(const QString& elementId);

    /// @brief A text not open changed in the book (Replace All in Book) or back to its file:
    /// the Navigator shows a "*" while it is not saved, and the counts of the book its words
    void showUnsavedText(const QString& elementId);

    /// @brief Clear current element ID (on project close)
    void clearCurrentElement() { m_currentElementId.clear(); }

    /// @brief Give ProjectManager the words of the chapters changed in their tabs since they
    /// were counted, for the counts of the book, and show them in the Properties panel
    ///
    /// A change in a chapter's editor does it a moment after the last change.
    void countWords();

    /// @brief Refresh navigator with the open project, keeping its expanded items
    void refreshNavigator();

    /// @brief The Navigator built again when a card stands under another card in its tree
    /// now, or no longer, or the setting of the trees changed (NavigatorPanel::cardTreesChanged()),
    /// keeping its current item; invokable, as the settings may change on another thread
    Q_INVOKABLE void refreshCardTrees();

    /// @brief Close the editor tabs of @p element and of the elements inside it
    void closeTabsOf(const core::ProjectElement& element);

    /// @brief Write the unsaved text of @p element and of the elements inside it to their
    /// chapter files, with the changes of their open tabs; a tab whose text is written no
    /// longer shows changes. The files get the titles, the statuses and the notes of the
    /// elements, for the files that stay when the elements leave the book.
    /// @return The elements whose text could not be written: @p element or elements inside it
    QList<const core::ProjectElement*> saveTextsOf(const core::ProjectElement& element);

    /// @brief What the window gives the module of editor @p editorId for element
    /// @p elementId (empty: for a command of the module)
    [[nodiscard]] core::WindowEditorContext windowEditorContext(const QString& editorId,
                                                                const QString& elementId);

    /// @brief Run command @p commandId of a module (core::WindowEditorCommand): New Relation
    /// Map... of the mind maps
    void runWindowEditorCommand(const std::string& commandId);

    /// @brief Show under @p box what a module offers after relation @p relationId of card
    /// @p cardId with card @p otherId was added: a map of relations after the first relation
    void offerAfterRelation(kalahari::gui::RelationsBox* box, const QString& cardId,
                            const QString& otherId, const QString& relationId);

    /// @brief The new element @p elementId with @p title is shown in the Navigator; a text
    /// element opens in the editor with the cursor at the start of its text, a card on its
    /// form with the name selected
    void showAdded(const QString& elementId, const QString& title);

    /// @brief Show the title of element @p elementId on its open tab, with the "*" of its
    /// unsaved changes
    void refreshTabTitle(const QString& elementId);

    /// @brief Give the open tab of element @p elementId its first page again: the page it
    /// starts on changed in the Properties panel, and the pages of the book after it
    void refreshFirstPage(const QString& elementId);

    /// @brief The first pages of the texts in the whole book, which the editors show
    [[nodiscard]] BookPageNumbers& pageNumbers() { return *m_pageNumbers; }

    // =========================================================================
    // Statistics Integration (OpenSpec #00042 Task 7.7)
    // =========================================================================

    /// @brief Set the statistics collector for new editor panels
    /// @param collector Pointer to shared StatisticsCollector (nullptr to disable)
    ///
    /// When set, new EditorPanel instances created for chapters will be connected
    /// to this collector for statistics tracking.
    void setStatisticsCollector(editor::StatisticsCollector* collector) { m_statisticsCollector = collector; }

    /// @brief Get the current statistics collector
    /// @return Pointer to StatisticsCollector, or nullptr if not set
    [[nodiscard]] editor::StatisticsCollector* statisticsCollector() const {
        return m_statisticsCollector;
    }

    /// @brief What New File made with a book open
    struct NewFile {
        /// What it is
        enum class Made {
            Nothing,      ///< The writer cancelled, or it could not be made
            Element,      ///< An element of the book, open in the editor
            BookFile,     ///< An empty text file of the book outside its text, open in the editor
            OutsideFile,  ///< An empty text file outside the book, which the caller opens
        };
        Made made = Made::Nothing;
        QString title;  ///< Its title
    };

public slots:
    /// @brief Handle element selection in navigator
    /// @param elementId Element ID of selected item
    /// @param elementTitle Display title of selected item
    void onElementSelected(const QString& elementId, const QString& elementTitle);

    /// @brief Handle rename request from navigator
    /// @param elementId Element ID to rename
    /// @param currentTitle Current title (for edit dialog)
    void onRequestRename(const QString& elementId, const QString& currentTitle);

    /// @brief Delete an element from the book, with the elements inside it, after asking
    ///
    /// The window lists what goes and says where the files go: by default they stay in the
    /// book's folder, with the changes of their open tabs, and the Navigator lists them under
    /// "Unassigned Files"; the writer can delete them too, to the system's Trash, or for good
    /// from a folder without one.
    /// @param elementId Element ID to delete
    void onRequestDelete(const QString& elementId);

    /// @brief Show the text of a file of "Unassigned Files", read-only; from there the writer
    /// can add it to the book or delete it
    /// @param file The file, relative to the project folder
    void onRequestPreviewUnassigned(const QString& file);

    /// @brief Add a file of "Unassigned Files" to the book, as a new element of the kind, with
    /// the title and at the place the writer chooses; it takes the status and the notes of
    /// the file
    /// @param file The file, relative to the project folder
    void onRequestAddUnassigned(const QString& file);

    /// @brief Delete a file of "Unassigned Files" after asking: to the system's Trash, or for
    /// good from a folder without one
    /// @param file The file, relative to the project folder
    void onRequestDeleteUnassigned(const QString& file);

    /// @brief Delete all files of "Unassigned Files" after asking
    void onRequestDeleteAllUnassigned();

    /// @brief Handle move request from navigator
    /// @param elementId Element ID to move
    /// @param direction -1 for up, +1 for down
    void onRequestMove(const QString& elementId, int direction);

    /// @brief Handle properties request from navigator
    /// @param elementId Element ID (empty for document properties)
    void onRequestProperties(const QString& elementId);

    /// @brief Show in the Properties how the endpaper of @p side is filled, chosen on the plan
    /// of the cover (CoverPlan::FRONT_ENDPAPER, BACK_ENDPAPER)
    void onRequestEndpaperProperties(const QString& side);

    /// @brief Handle section properties request from navigator
    /// @param sectionType Section type ("section_frontmatter", "section_body", "section_backmatter")
    void onRequestSectionProperties(const QString& sectionType);

    /// @brief Handle part properties request from navigator
    /// @param partId Group (part) ID
    void onRequestPartProperties(const QString& partId);

    /// @brief Move an element to another place of its list: Move to Start, Move to End
    /// @param elementId Element ID
    /// @param index Its new index in its list
    void onElementMoved(const QString& elementId, int index);

    /// @brief Ask for a new place of an element in the book in the Move dialog, and move it
    /// there with the elements inside it; saves the .klh file
    /// @param elementId Element ID
    void onRequestMoveTo(const QString& elementId);

    /// @brief Move an element dragged in the Navigator to another place of the book, or to
    /// another volume of a series, with the elements inside it; saves the .klh file
    /// @param elementId Element ID
    /// @param place Its new place, in the book without it or in volume @p bookId
    /// @param bookId Id of the volume of @p place; empty: the element's own book
    void onElementMovedTo(const QString& elementId, const kalahari::core::ElementPlace& place,
                          const QString& bookId = QString());

    /// @brief Add an element in the Add Element window, with the kinds of @p target, the
    /// place of the Navigator or of the editor it was opened on; saves the .klh file
    ///
    /// The new element is selected in the Navigator; a text element opens in the editor with
    /// the cursor at the start of its text, and a material is a copy of the file the writer
    /// chooses.
    void onRequestAdd(const kalahari::gui::AddTarget& target);

    /// @brief Book > Add...: Add Element for what is in front (addTargetHere())
    void onRequestAddHere();

    /// @brief Create Card in the context menu of a word or a selection of a text: a card of
    /// kind @p kind named @p title added at once, its form open (the book's dictionary gives
    /// the new card its name, ProjectManager::cardAdded())
    /// @return false when no card was added
    bool onRequestAddCard(const QString& title, const core::KindRef& kind);

    /// @brief Book > New Chapter...: the small window of the title of a new element of the
    /// main text kind of the book, for what is in front; the whole book when the list of the
    /// element in front cannot have it
    void onRequestNewChapter();

    /// @brief Book > New Spread...: a spread right after the element in front, else the one
    /// chosen in the Navigator, when its list can have one there; else at the end of the main
    /// part. The small window of its title, then its card
    void onRequestNewSpread();

    /// @brief Where Book > Add... adds: right after the element of the editor's tab in front,
    /// with its kind (in the Workshop, in the group of its kind); the whole book for any other
    /// tab and for the Dashboard
    [[nodiscard]] AddTarget addTargetHere() const;

    /// @brief Book > New Volume...: the New Volume window, and the volume added with it
    /// (core::ProjectManager::addBook()), which becomes the current one with its first chapter
    /// open; in a project with one book the window also names the series
    /// (navigator_coordinator_series.cpp)
    void onRequestNewVolume();

    /// @brief Volume Earlier and Volume Later: volume @p bookId goes @p step places up (-1) or
    /// down (1) the list of the volumes (core::ProjectManager::moveBook())
    void onRequestMoveVolume(const QString& bookId, int step);

    /// @brief Open of the page of the series: volume @p bookId becomes the current one, with
    /// its first chapter open; the volume is shown in the Navigator
    void onRequestOpenVolume(const QString& bookId);

    /// @brief Delete Volume...: after a question, volume @p bookId goes from the series
    /// (core::ProjectManager::removeBook()), its tabs close and its files go to the system's
    /// Trash, or for good when the writer says so
    void onRequestDeleteVolume(const QString& bookId);

    /// @brief Take Out as a Book...: the open texts of volume @p bookId and of the Workshop
    /// are saved, and the window TakeOutVolumeDialog writes the new book
    /// (core::ProjectManager::takeOutBook()), deletes the volume from the series when the
    /// writer checks it (as onRequestDeleteVolume() without its question), and puts the book on
    /// the Dashboard; then the book opens in a new window (requestOpenBookInNewWindow()), unless
    /// the writer unchecked it
    void onRequestTakeOutVolume(const QString& bookId);

    /// @brief Book > Join Book as Volume...: the window JoinBookDialog joins the book chosen as
    /// a new volume (core::ProjectManager::joinBook()), which the Navigator then shows
    /// @param saveBook Saves the changes of the book chosen when another window has it open;
    /// when it cannot, the book does not join
    void onRequestJoinVolume(const BookSaver& saveBook);

    /// @brief Ask for a new name of the node of the book or of the Workshop and give it; saves
    /// the .klh file
    ///
    /// The default name ("Book", "Workshop") is no name of the writer's own: the node keeps
    /// following the language of the program.
    /// @param itemType "book" or "workshop"
    void onRequestRenameNode(const QString& itemType);

    /// @brief Group the cards of the Workshop in Libraries or not; saves the .klh file
    void onRequestWorkshopGrouped(bool grouped);

    /// @brief Open material @p elementId of the Workshop as its source and the settings say: a
    /// PDF file on its preview tab or in the system program (PdfFiles::opensInPreview()); a
    /// picture, also the copy of a picture from the web, on its preview tab or in the program
    /// the system gives its file (NavigatorPanel::OPEN_MATERIALS_SETTING); another file in the
    /// system program; a web page, and a picture on the web without a copy, in the browser or
    /// on its card (NavigatorPanel::OPEN_PAGES_SETTING); a material without a file and an
    /// address on its card
    void onRequestOpenMaterial(const QString& elementId);

    /// @brief Show the card For Publishers on its tab, in front (Workshop > For Publishers, Book
    /// > For Publishers, a text for publishers opened anywhere)
    /// @param elementId The version it shows; empty: the one it shows
    /// @param keys The card gets the keys
    /// @return The card; nullptr without an open book
    PublishingCardPanel* openPublishingCard(const QString& elementId, bool keys);

    /// @brief Show the card of material @p elementId on a tab of its own in the middle of the
    /// window, or bring its tab to the front
    /// @param description The description gets the keys, at its end, else the title
    void onRequestOpenMaterialCard(const QString& elementId, bool description = false);

    /// @brief Open the web address of material @p elementId in the system's browser; the
    /// writer is told when it cannot be opened
    void onRequestOpenInBrowser(const QString& elementId);

    /// @brief Download the picture at the address of material @p elementId for the copy it
    /// has not got (Save Copy on its card); the writer is told when it does not come
    void onRequestSaveCopy(const QString& elementId);

    /// @brief Material @p elementId changed on one of its cards: the others, its tabs and its
    /// node in the Navigator show it; a quote's source shows it among its quotes
    void onMaterialChanged(const QString& elementId);

    /// @brief A new quote from source @p sourceId in the Workshop, at the page of the source
    /// shown last; its card opens with the keys in its words
    void onRequestNewQuote(const QString& sourceId);

    /// @brief The New Quote window for words @p text selected on page @p page of the file of
    /// source @p sourceId: the quote is made in the Workshop, linked as the writer chooses, and
    /// with Create and Insert into Chapter its words with the reference go into the chapter
    /// open last, which comes to the front
    void onRequestQuoteFromPreview(const QString& sourceId, const QString& text,
                                   const QString& page);

    /// @brief Show page @p page of the file of material @p elementId in its preview; without
    /// the preview of PDF files the file opens in the system program
    void onRequestShowPage(const QString& elementId, const QString& page);

    /// @brief Add the materials @p incoming, dropped on the Navigator from outside the program
    /// or pasted in it, as NavigatorPanel::QUICK_MATERIALS_SETTING says: at once, linked with
    /// @p link when it is not empty, or each in the Add Element window; the Navigator shows the
    /// new ones and the status bar says what was added. A text that is no file and no address
    /// adds nothing, and the status bar says why.
    void onRequestAddMaterials(const kalahari::gui::IncomingMaterials& incoming,
                               const QString& link);

    /// @brief The downloads for the materials with an address, for tests
    [[nodiscard]] MaterialDownloader* materialDownloader() const { return m_downloader; }

    /// @brief Where a download nobody asked for says that nothing was downloaded: the
    ///        notifications of the window; without them, the status bar
    void setNotifications(NotificationCoordinator* notifications);

    /// @brief Show the preview of material @p elementId on a tab of its own beside the
    /// chapters, or bring its tab to the front, with the keys in it: of a picture, or of a PDF
    /// file (which opens in the system program without the preview of PDF files)
    void onRequestPreview(const QString& elementId);

    /// @brief Open material @p elementId in the program the system gives its file; the writer
    /// is told when it cannot be opened
    void onRequestOpenWithSystem(const QString& elementId);

    /// @brief Open what link @p link of a material names: a text in the editor, a material as
    /// the settings say; a section or another element is shown in the Navigator
    void onRequestOpenLink(const QString& link);

    /// @brief New File with a book open: a new element of the kind, with the title and at the
    /// place the writer chooses in the New File window, or an empty text file of the book
    /// outside its text (in "Other Files"), which opens in the editor; saves the .klh file. An
    /// empty text file outside the book is the caller's to open in a tab of its own.
    /// @param untitled Title of an empty text file the window proposes
    NewFile onRequestNewFile(const QString& untitled);

    /// @brief Show the sections of the book in the Navigator, or hide them; saves the .klh
    /// file
    /// @param shown Whether the Navigator shows the sections
    void onRequestShowSections(bool shown);

    /// @brief Show the sections of the book in the Navigator or not, and name them; saves the
    /// .klh file, and refreshes the Navigator and the Properties panel
    /// @param sections Whether the Navigator shows the sections, and their names
    void onRequestSections(const kalahari::core::BookSections& sections);

    /// @brief Ask for a new name of a section of the book and give it; saves the .klh file
    ///
    /// The section gets the writer's own name, and the other two keep the names they have.
    /// @param sectionType "section_frontmatter", "section_body" or "section_backmatter"
    void onRequestRenameSection(const QString& sectionType);

signals:
    /// @brief Emitted when an element is selected/opened
    /// @param elementId Element ID that was opened
    void elementOpened(const QString& elementId);

    /// @brief Emitted when document is modified (needs save)
    void documentModified();

    /// @brief The book of @p manifest (its .klh file) opens in a new window, as a volume taken
    /// out of the series does
    void requestOpenBookInNewWindow(const QString& manifest);

    /// @brief Text @p elementId is in the plan, without a file: it opens on its card of the
    /// Book Plan, where Create gives it its file
    void requestShowPlanned(const QString& elementId);

    /// @brief Emitted when navigator should be refreshed
    void refreshNavigatorRequested();

    /// @brief Material @p elementId changed on one of its cards (onMaterialChanged()): the
    /// lists of the materials show it
    void materialChanged(const QString& elementId);

    /// @brief The gear of a full card of a character, a location or an item: Settings > Cards
    void cardSettingsRequested();

    /// @brief The gear of the tab of a module (a mind map, a timeline): its page of Settings,
    /// which SettingsDialog::openPage() opens by @p editorId
    void windowEditorSettingsRequested(const QString& editorId);

    /// @brief The card For Publishers @p card is on its tab now: the window connects its
    /// export, print, settings and the Cover
    void publishingCardCreated(kalahari::gui::PublishingCardPanel* card);
    /// @brief The card of a spread @p card is on its tab now: the window connects its print,
    /// its gear and the numbers of its caption
    void spreadCardCreated(kalahari::gui::SpreadCard* card);
    /// @brief Find in Book of a full card: the texts of the book searched for the name of card
    /// @p cardId, all its forms and its other names
    void findInBookRequested(const QString& cardId);
    /// @brief The window "Name" of the book's dictionary for the name of card @p cardId, from
    /// its full card
    void nameWindowRequested(const QString& cardId);
    /// @brief Another name for card @p cardId, from its full card in window @p window
    void otherNameRequested(const QString& cardId, QWidget* window);
    /// @brief The gear of the entry of a source on a card, or of the preview of a PDF file:
    /// open Settings > Materials
    void sourceSettingsRequested();

    /// @brief Emitted when chapter dirty state changes (OpenSpec #00042 Phase 7.5)
    /// @param elementId Element ID of the chapter
    /// @param isDirty True if chapter has unsaved changes
    void chapterDirtyStateChanged(const QString& elementId, bool isDirty);

private:
    /// @brief How long a short message stays in the status bar
    static constexpr int STATUS_MESSAGE_MS = 2000;

    /// @brief Get currently active EditorPanel tab
    /// @return Active EditorPanel or nullptr if not an editor tab
    [[nodiscard]] EditorPanel* getCurrentEditor() const;

    /// @brief The tab @p editor of element @p elementId and the Navigator show whether its
    /// text differs from the saved text; back to the saved text, it has no changes to keep
    void showChapterModified(const QString& elementId, EditorPanel* editor, bool modified);

    /// @brief Delete @p files: to the system's Trash when @p trash, else for good
    ///
    /// When the Trash does not take a file, the writer chooses whether it goes for good; the
    /// writer is told about the files that could not be deleted. The versions of the texts of
    /// the files deleted go as the files went (ProjectManager::deleteVersionsOf()).
    /// @param forGood Set to whether a file was deleted for good; nullptr: not wanted
    /// @return The files that are still on the disk
    QStringList deleteFiles(const QStringList& files, bool trash, bool* forGood = nullptr);

    /// @brief Write the unsaved text of text @p text, with the changes of its open tab, to its
    /// chapter file, with its title, its status and its notes (saveTextsOf())
    /// @return false when the text could not be written
    bool saveText(const core::ProjectElement& text);

    /// @brief Save the open texts of volume @p book; when some cannot be saved, ask whether
    /// to delete the volume anyway
    /// @return Whether the volume can be deleted
    bool saveTextsOfVolume(const core::ProjectBook& book);

    /// @brief Save the open texts of volume @p book and of the Workshop before Take Out as a
    /// Book...; when some cannot be saved, ask whether to take the volume out anyway
    /// @return Whether the volume can be taken out
    bool saveTextsForTakeOut(const core::ProjectBook& book);

    /// @brief Save the open texts of @p elements and of the elements inside them (saveTextsOf())
    /// @return The titles of the texts whose changes could not be saved
    QStringList saveOpenTexts(const QList<const core::ProjectElement*>& elements);

    /// @brief Volume @p bookId goes from the series (core::ProjectManager::removeBook()), its
    /// tabs close and its files go to the system's Trash, or for good when the writer says so
    /// @return false when the project could not be saved: the volume stays
    bool removeVolume(const QString& bookId);

    /// @brief Ask whether to delete @p files of "Unassigned Files", and delete them
    void deleteUnassigned(const QList<core::UnassignedFile>& files);

    /// @brief Move element @p elementId to @p place of the book without it, or of volume
    /// @p bookId of a series, and show it there; the writer is told when the book cannot be
    /// saved
    void moveElementTo(const QString& elementId, const core::ElementPlace& place,
                       const QString& bookId = QString());

    /// @brief The Add Element window on @p target, which @p prepare fills before it opens (a
    /// material dropped on the Navigator), and the element added with it: a material opens on
    /// its card in the middle of the window, with the keys in its description
    ///
    /// A kind chosen by its name (AddTarget::byName) has the small window of its title; a card
    /// chosen so has none: it is added at once and its form opens.
    /// @param title The title the window starts with, or of a card added at once (Create Card);
    /// empty: the proposed one ("Character 3")
    /// @return false when the writer closed the window without adding
    bool addWithWindow(const AddTarget& target,
                       const std::function<void(dialogs::NewFileDialog&)>& prepare = {},
                       const QString& title = QString());

    /// @brief Element @p elementId of @p kind, just added with @p title, shown as showAdded()
    /// shows it, with a message in the status bar; without it (an empty @p elementId) the
    /// writer is told that it could not be added, and @p why, or that the changes could not
    /// be saved
    /// @return Whether the element was added
    bool showAddedOrWhy(const QString& elementId, const core::KindRef& kind, const QString& title,
                        const QString& why = QString());

    /// @brief Add a card chosen by its name at once, without the window (addWithWindow()):
    ///        @p entry with @p title, else its proposed name ("Character 3")
    /// @return Whether it was added
    bool addCardByName(const dialogs::NewFileKind& entry, const QString& title);

    /// @brief Add what the writer chose in the window of a new element (addWithWindow()): a
    ///        material, a text for publishers or another element; a new material's card opens
    /// @return Whether it was added
    bool addChosen(const dialogs::NewFileDialog& dialog);

    /// @brief Add the text for publishers or the element with its chapter file that the window
    ///        of a new element chose; its id, empty when it could not be added
    QString addTextChosen(const dialogs::NewFileDialog& dialog, const core::KindRef& kind,
                          const QString& title);

    /// @brief Why a new material of the window could not be added: the copy of its file or
    ///        its picture; empty: no more to say than that the changes were not saved
    [[nodiscard]] static QString whyMaterialFailed(const dialogs::NewFileDialog& dialog);

    /// @brief The element of the book chosen for Book > New Spread...: the one in front, else
    ///        the one chosen in the Navigator; empty: none, or one of the Workshop
    [[nodiscard]] QString chosenBookElement(const core::BookProject& project) const;

    /// @brief Download what material @p elementId needs from its address: the title of its
    /// page, or the copy of its picture; @p asked: the writer asked for it, so a failure is
    /// told in a window, else as a notification (on the status bar without notifications)
    void download(const QString& elementId, bool asked);

    /// @brief A download for a material ended with @p result: the title of its page replaces
    /// the title its address gave, unless the writer changed it, and the picture is its copy
    void onDownloadFinished(const MaterialDownloader::Result& result);

    /// @brief The picture of download @p result is the copy of material @p title, which has
    /// none; the writer is told when it cannot be saved
    /// @return Whether the material has the copy
    bool keepPictureCopy(const MaterialDownloader::Result& result, const QString& title);

    /// @brief The title of the page of download @p result replaces title @p title of the
    /// material, the one its address gave; not the writer's own. The status bar says when the
    /// page has none and the writer asked (@p asked).
    /// @return Whether the material has the title of the page
    bool takePageTitle(const MaterialDownloader::Result& result, const QString& title,
                       bool asked);

    /// @brief Nothing was downloaded for @p material because of @p error: in a window when
    ///        the writer asked for it (@p asked), else as a notification
    void sayDownloadFailed(const core::ProjectElement& material, const QString& error,
                           bool asked);

    /// @brief The cards of material @p elementId show whether a download for it is on its way
    void showDownloading(const QString& elementId);

    /// @brief The tabs of the cards of materials
    [[nodiscard]] QList<MaterialCardPanel*> materialCards() const;

    /// @brief The card of material @p material on a new tab of its own, not yet in front, with
    /// its requests connected
    MaterialCardPanel* newMaterialCard(const core::ProjectElement& material);

    /// @brief Each of the materials @p incoming in the Add Element window, linked with @p links;
    /// Cancel stops the rest (onRequestAddMaterials())
    void addEachWithWindow(const IncomingMaterials& incoming, const QStringList& links);

    /// @brief The materials @p incoming added at once, linked with @p links; the Navigator shows
    /// them and the status bar says what was added (onRequestAddMaterials())
    void addAtOnce(const IncomingMaterials& incoming, const QStringList& links);

    /// @brief Element @p element (@p elementId) with @p title on a new tab in front, with its
    /// text: a character, a location or an item on its full card, a text in the editor; its
    /// changes not saved yet are an edit of the tab (Replace All in Book)
    void openTextTab(const core::ProjectElement* element, const QString& elementId,
                     const QString& title);

    /// @brief The new tab of element @p element (@p elementId) with @p title, in front, without
    /// its text: the full card of a character, a location or an item, the editor of a text
    /// otherwise, with the pages and the icon of the element
    EditorPanel* addTextTab(const core::ProjectElement* element, const QString& elementId,
                            const QString& title);

    /// @brief The tab @p editor of element @p elementId shows its changes, counts its words for
    /// the book and keeps the text before Replace All as a version
    void connectTextTab(EditorPanel* editor, const QString& elementId);

    /// @brief The full card of character, location or item @p elementId, for its tab: its
    /// name shows on the tab and in the Navigator, its gear opens Settings > Cards
    CardPanel* createCardPanel(const QString& elementId);

    /// @brief Element @p element of a window kind on a new tab of the module that edits it
    /// (core::IWindowEditorProvider), in front; the status bar says when no module edits it
    void openWindowEditor(const core::ProjectElement& element);
    /// @brief Spread @p element on a new tab of its card (SpreadCard), in front
    void openSpreadCard(const core::ProjectElement& element);
    /// @brief The previews of the materials, in the book window and in windows of their own
    [[nodiscard]] QList<PreviewPanel*> previews() const;

    /// @brief The preview of material @p elementId brought to the front: the one open, else a
    /// new tab; nullptr when the program has none for its file (a PDF file then opens in the
    /// system program)
    PreviewPanel* openPreview(const QString& elementId);

    /// @brief A new quote of words @p text from page @p page of source @p sourceId, linked with
    /// @p links, shown in the Navigator, and its source shows it among its quotes
    /// @return Its id; empty when it could not be made (the writer is told why)
    QString addQuote(const QString& sourceId, const QString& text, const QString& page,
                     const QStringList& links);

    /// @brief The quote the writer described in @p dialog, from source @p sourceId: linked
    /// with chapter @p chapter (of element @p chapterElement; both nullptr when no chapter is
    /// open) or with what the writer chooses, and typed into that chapter when asked
    void addQuoteFrom(const dialogs::NewQuoteDialog& dialog, const QString& sourceId,
                      EditorPanel* chapter, const core::ProjectElement* chapterElement);

    /// @brief The editor of the chapter in front last, while it is open; none when it is closed
    [[nodiscard]] EditorPanel* lastChapter() const;

    NavigatorPanel* m_navigatorPanel;
    PropertiesPanel* m_propertiesPanel;
    QTabWidget* m_centralTabs;
    QStatusBar* m_statusBar;
    QPointer<NotificationCoordinator> m_notifications;  ///< The notifications of its window

    /// @brief Tracks dirty state per chapter elementId
    QMap<QString, bool> m_dirtyChapters;

    /// @brief Currently active element in editor
    QString m_currentElementId;

    /// @brief Statistics collector for editor panels (OpenSpec #00042 Task 7.7)
    editor::StatisticsCollector* m_statisticsCollector{nullptr};

    /// @brief Counts the words of the changed chapters a moment after the last change
    QTimer* m_wordCountTimer{nullptr};

    /// @brief The first pages of the texts in the whole book
    BookPageNumbers* m_pageNumbers{nullptr};

    /// @brief Chapters changed since their words were counted
    QSet<QString> m_uncountedChapters;

    /// @brief The title of the page or the copy of the picture of a material with an address
    MaterialDownloader* m_downloader{nullptr};

    /// @brief The materials whose downloads the writer asked for: a failure is told in a
    /// window
    QSet<QString> m_askedDownloads;

    /// @brief The element of the chapter in front last: New Quote links the quote with it and
    /// inserts it there
    QString m_lastChapterId;

    int m_settingsListener = 0;    ///< core::SettingsManager::subscribe() id
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_NAVIGATOR_COORDINATOR_H
