// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel.h
/// @brief Navigator panel for project structure navigation (Qt6)
///
/// This file defines the NavigatorPanel class, displaying the project
/// structure tree with icons and element selection support.
///
/// OpenSpec #00033 Phase D: Enhanced with icons, element IDs, and theme refresh.
/// OpenSpec #00033 Phase F: Added "Other Files" section for standalone files.
/// OpenSpec #00034 Phase F: Added expansion state persistence between sessions.

#ifndef KALAHARI_GUI_PANELS_NAVIGATOR_PANEL_H
#define KALAHARI_GUI_PANELS_NAVIGATOR_PANEL_H

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/material_source.h"

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QKeyCombination>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QMenu;
class QTreeWidget;
class QTreeWidgetItem;
class QLineEdit;
class QMimeData;
class QToolButton;
class QTimer;
class QComboBox;
class QHBoxLayout;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari {
namespace core {
    struct BookProject;
    struct PackageCard;
    struct ProjectElement;
    struct UnassignedFile;
    class BookTypeRegistry;
    enum class IconContext;
} // namespace core

namespace gui {

/// @brief Navigator panel showing project structure tree
///
/// Displays a QTreeWidget for the project, named after the title of its book. Under it are the
/// book ("Book") and the Workshop, which the writer can name (core::ProjectBook::name,
/// core::ProjectWorkshop::name). The book has its front, main and back sections with the
/// book's names and their elements, and the elements inside groups (parts). A book without
/// sections shows the elements of the three sections one after another under the book's item.
/// Supports icons, element selection, and automatic theme refresh.
/// OpenSpec #00034 Phase C: Added editor synchronization (highlight current chapter).
///
/// A series (more than one book in the project) has the name of the series on its project
/// node, "Series Structure" in the header, and a node for each volume in their order ("Volume
/// 1: Sand"), each with its sections, elements and files; the current volume
/// (core::ProjectManager::book()) is bold, and a node chosen in a volume makes that volume the
/// current one. The node of a book keeps the id of the book.
///
/// The Workshop, which the finished book does not have, has a group for each of its kinds in
/// the order of the book's type, named after the kind ("Working notes"), with the elements in
/// alphabetical order of their titles. A kind whose elements the program can make has its
/// group always, also empty, so that an element can be added to it; the other kinds when they
/// have elements. The groups of the working notes and of the kinds of materials are always in
/// "Materials", each with its number of elements, and Materials with the number of all of
/// them; a grouped Workshop (core::ProjectWorkshop::grouped) has the groups of cards in
/// "Libraries". The elements of the Workshop have no status in the tree, and are not dragged:
/// their place is that of their title.
///
/// The chapter files in the folders of the book and of the Workshop that no element has (the
/// files of elements deleted without their files) are listed, grey, under "Unassigned Files"
/// at the end of the project, from where they go back to the book or are deleted.
///
/// "Add..." on a node (its menu, the "+" button of the bar, Insert or Ctrl+Shift+Enter) asks
/// for the Add Element window, which starts at that node (requestAdd()); with a choice at the
/// top of the window ("navigator.addWindow") also on the project's node and with no node
/// chosen, at the book. The menu of a node also names the kinds most added there ("Add
/// Chapter...", "Add Part..."), unless the setting "navigator.addCommands" is "single". F2
/// renames the node and Delete deletes the element.
///
/// An element is dragged to any place of the book its kind can have (dropPlaceOf()), also in
/// another group or section; a collapsed group or section under it opens after a moment, so
/// that it can go inside. In a series it also goes to the places of another volume. The drop
/// asks for the move (elementMovedTo()), and the tree shows the book as it is once it is
/// loaded again. A volume of a series is dragged above or below another one
/// (volumeDropIndexOf(), requestMoveVolume()).
///
/// The files of the book outside its text, such as notes, which the finished book does not
/// have, are in a group of their own after the sections, "Other Files" (core::ProjectBook::files).
/// Every file open outside the book is listed under "Files Outside the Book", a node of its own
/// after the project, also a new file that has no file yet (addNewFile()).
///
/// Item data: Qt::UserRole holds the element ID (the path of a standalone file or the key of a
/// new one, the file of an unassigned file relative to the project folder, "workshop:" and the
/// kind or the shelf for a group of the Workshop), Qt::UserRole + 1 the item type: "document"
/// (the project), "book", "section_frontmatter", "section_body", "section_backmatter",
/// "text_element", "group_element", "window_element", "book_files", "book_file", "workshop",
/// "workshop_shelf", "workshop_group", "unassigned_files", "unassigned_file", "other_files" or
/// "standalone_file". The elements of the Workshop are "text_element" and "window_element"
/// items, which isWorkshopItem() tells apart.
class NavigatorPanel : public QWidget {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param book The book of its window
    /// @param parent Parent widget
    explicit NavigatorPanel(core::ProjectManager& book, QWidget* parent = nullptr);

    /// @brief Highlight element in tree by ID (OpenSpec #00034 Phase C)
    /// @param elementId Element ID to highlight
    /// @note Scrolls to the item and expands parent nodes
    /// @note Uses theme-aware highlight color (QPalette::Highlight with alpha)
    void highlightElement(const QString& elementId);

    /// @brief Clear current highlight (OpenSpec #00034 Phase C)
    void clearHighlight();

    /// @brief Load a project into the tree: its book, or the volumes of its series
    /// @param project Project to display
    /// @param registry Packages whose kinds give the elements their form and icon
    /// @note The files that no element has come with setUnassignedFiles()
    void loadProject(const core::BookProject& project, const core::BookTypeRegistry& registry);

    /// @brief List the chapter files that no element has under "Unassigned Files", after the
    /// sections of the book; without files the tree has no such item
    ///
    /// The item opens when it gets more files than it had, so that the writer sees the files of
    /// the elements just deleted from the book; else it stays as the writer left it.
    /// @param files The files (core::ProjectManager::unassignedFiles())
    /// @param projectFolder Folder of the project: the files are relative to it
    void setUnassignedFiles(const QList<core::UnassignedFile>& files,
                            const QString& projectFolder);

    /// @brief ArtProvider id of the icon of @p element: of its kind or, when @p registry does
    /// not have its kind, of the kind on @p card, the book's card of its package, else of its
    /// form; that of a file for a file of the book outside its text
    static QString iconIdOf(const core::BookTypeRegistry& registry,
                            const core::ProjectElement& element,
                            const core::PackageCard* card = nullptr);

    /// @brief The icon of @p element of the book open in @p book: of its kind, as the program
    /// has it or, for a kind the program does not have, as the book's card of its package shows
    /// it (core::ProjectManager::packageCard()); else of its form
    static QIcon iconOf(const core::ProjectManager& book, const core::ProjectElement& element,
                        core::IconContext context);

    /// @brief Show the book as one open read-only (core::ProjectManager::isReadOnly()), or as
    /// one that can be changed
    ///
    /// Read-only, the icons of the book are grey, nothing is dragged or dropped, and the
    /// commands of the context menu that would change the book are greyed out, their tooltips
    /// and the status bar saying why. The files open outside the book stay as they are.
    void setReadOnly(bool readOnly);

    /// @brief Whether it shows the book as one open read-only (setReadOnly())
    [[nodiscard]] bool isReadOnly() const { return m_readOnly; }

    /// @brief ArtProvider id of the icon of the elements of @p kind: its own, or that of its
    /// form; that of a text without a kind
    static QString iconIdOf(const core::KindRef& kind);

    /// @brief The setting of the commands that add on a node: "named" (variant A: "Add..." and
    /// the kinds most added there, "Add Chapter...") or "single" (variant B: only "Add...")
    static constexpr const char* ADD_COMMANDS_SETTING = "navigator.addCommands";

    /// @brief The setting of what the top of the Add Element window chooses from: "sections"
    /// (the usual one), "book" or "place" (AddChooser)
    static constexpr const char* ADD_WINDOW_SETTING = "navigator.addWindow";

    /// @brief What the top of the Add Element window chooses from, as ADD_WINDOW_SETTING says
    static AddChooser addChooser();

    /// @brief The setting of how a material opens: "card" (its picture on a preview tab of the
    /// program, the usual one) or "system" (in the program the system gives its file); set in
    /// Settings > Materials > Opening
    static constexpr const char* OPEN_MATERIALS_SETTING = "navigator.openMaterials";

    /// @brief The setting of how a material with the address of a page opens: "browser" (in
    /// the system's browser, the usual one) or "card" (its card in the middle of the window);
    /// set in Settings > Materials > Opening
    static constexpr const char* OPEN_PAGES_SETTING = "navigator.openPages";

    /// @brief The setting of what a file, a web address or a picture dropped on the Navigator
    /// or pasted in it gives: "link" (a material at once, linked with the chapter, part or
    /// section it was dropped or pasted on; the usual one), "add" (a material at once, without
    /// links) or "window" (the Add Element window with it)
    static constexpr const char* QUICK_MATERIALS_SETTING = "navigator.quickMaterials";

    /// @brief What QUICK_MATERIALS_SETTING says: "link", "add" or "window"
    static QString quickMaterials();

    /// @brief The setting of what the Materials of the Workshop show: "types" (their kinds,
    /// each with its number of materials, whose lists open on tabs; the usual one) or "expand"
    /// (the kinds with their materials under them, collapsed at first)
    static constexpr const char* MATERIALS_TREE_SETTING = "materials.navigatorTree";

    /// @brief Whether the kinds of the Materials have their materials under them
    /// (MATERIALS_TREE_SETTING)
    static bool materialsExpandable();

    /// @brief The setting of how the cards of a kind with a field that names a card of the same
    /// kind (the locations, by their part) are in the Workshop: "tree" (each under the card it
    /// names; the usual one) or "list" (all of them in alphabetical order)
    static constexpr const char* CARDS_TREE_SETTING = "cards.navigatorTree";

    /// @brief Whether the cards are in trees (CARDS_TREE_SETTING)
    static bool cardsInTrees();

    /// @brief The element of the current item; empty for none and for the other nodes
    [[nodiscard]] QString currentElementId() const;

    /// @brief Make the item of element @p elementId current again after the tree was built
    /// again, asking for nothing: neither its properties nor its tab; nothing for none
    void restoreCurrentElement(const QString& elementId);

    /// @brief Whether a card would stand elsewhere in its tree than the Navigator shows it:
    /// the relations of the cards changed since it was built (CARDS_TREE_SETTING)
    [[nodiscard]] bool cardTreesChanged() const;

    /// @brief The cards under other cards in their trees, as the Navigator shows them: the id
    /// of the card above by the id of the card
    [[nodiscard]] const QHash<QString, QString>& cardTrees() const { return m_cardTrees; }

    /// @brief Open the cards above each card that stands under another card than in @p before
    /// (cardTrees() before the tree was built again), so that it shows
    void showMovedCards(const QHash<QString, QString>& before);

    /// @brief The list of materials that @p item opens (MaterialList): MaterialList::ALL for
    /// Materials, the kind of a kind of the Materials; none for the other nodes
    static std::optional<QString> materialListOf(const QTreeWidgetItem* item);

    /// @brief The list of cards that @p item opens (CardList): the kind of a group of cards
    /// (characters, locations, items); none for the other nodes
    [[nodiscard]] static std::optional<QString> cardListOf(const QTreeWidgetItem* item);

    /// @brief The list that @p item opens on a tab: of materials (materialListOf()) or of cards
    /// (cardListOf()); none for the other nodes
    [[nodiscard]] static std::optional<QString> listOf(const QTreeWidgetItem* item);

    /// @brief The name of the node of @p book: the writer's own, or "Book"
    static QString bookName(const core::ProjectBook& book);

    /// @brief The name of the node of the volume @p book of a series, at place @p index of its
    /// volumes (from 0): "Volume 1: Sand", or "Volume 1" for a volume without a title
    [[nodiscard]] static QString volumeName(const core::ProjectBook& book, qsizetype index);

    /// @brief The name of the series of @p project: the writer's own, or the title of its
    /// first book (core::ProjectManager::seriesName())
    [[nodiscard]] static QString seriesName(const core::BookProject& project);

    /// @brief The id of the book of @p item: of the node of a book or of a node inside it;
    /// empty for the project, the Workshop and the other nodes
    [[nodiscard]] static QString bookIdOf(const QTreeWidgetItem* item);

    /// @brief The node of book @p bookId; nullptr when the tree has none
    [[nodiscard]] QTreeWidgetItem* bookItem(const QString& bookId) const;

    /// @brief Show the current volume of a series (core::ProjectManager::book()) in bold, and
    /// the other volumes not
    void showCurrentBook();

    /// @brief Choose the node of book @p bookId and show it, open
    void revealBook(const QString& bookId);

    /// @brief The name of the node of the Workshop of @p project: the writer's own, or
    /// "Workshop"
    static QString workshopName(const core::BookProject& project);

    /// @brief Whether @p item is an element of the Workshop
    static bool isWorkshopItem(const QTreeWidgetItem* item);

    /// @brief Whether @p item is a material of the Workshop of the book open in @p book
    static bool isMaterialItem(const core::ProjectManager& book, const QTreeWidgetItem* item);

    /// @brief The color of the dot of a card at the right of @p item; invalid when it shows
    /// none (another element, or the setting core::CardColors::NAVIGATOR_DOT_SETTING)
    [[nodiscard]] static QColor cardColorOf(const QTreeWidgetItem* item);

    /// @brief The format of the dragged nodes of the tree that a material can be linked with:
    /// their links, one in a line (linkOf())
    static constexpr const char* LINKS_MIME_TYPE = "application/x-kalahari-links";

    /// @brief The link of the node of @p item (core::ProjectElement::links): the id of an
    /// element of the book or of the Workshop, or the section of the book open in @p book
    /// (core::BookProject::sectionLink()); empty for another node
    static QString linkOf(const core::ProjectManager& book, const QTreeWidgetItem* item);

    /// @brief The links of the nodes of the tree in @p data (LINKS_MIME_TYPE); empty for other
    /// data
    static QStringList linksOf(const QMimeData* data);

    /// @brief Where Add Element adds an element when it is opened on @p item, with the kinds
    /// it offers there; none for the files and the nodes of a book that is not open. The
    /// project's node and no node (nullptr) give the book when the window has a choice at its
    /// top (addChooser()), else none.
    std::optional<AddTarget> addTargetOf(const QTreeWidgetItem* item) const;

    /// @brief New settings: the "+" button follows what the Add Element window can be opened
    /// on (addChooser()), and the cards show their colors or not
    /// (core::CardColors::NAVIGATOR_DOT_SETTING)
    void onSettingsChanged();

    /// @brief The tree of the project
    [[nodiscard]] QTreeWidget* tree() const { return m_treeWidget; }

    /// @brief The "+" button of the bar: Add... on the current node
    [[nodiscard]] QToolButton* addButton() const { return m_addButton; }

    /// @brief Where an element is dropped, as the line or the frame of the tree shows it
    enum class DropSpot {
        Above,  ///< Above an item
        Below,  ///< Below an item
        On,     ///< On an item that takes elements: a section of the book or a group
    };

    /// @brief The place of the element of item @p dragged when it is dropped at @p spot of item
    /// @p target, in @p project without the element (core::ProjectManager::moveElementTo())
    ///
    /// Above or below an element, the element goes to the line between the items, also in
    /// another group or section; below a group that shows its elements, first in the group,
    /// else after it. On a section or a group, it goes where an element of its kind is added
    /// there: a chapter before the epilogue. In a book without sections, the line between the
    /// last element of a section and the first one of the next is in both of them: the
    /// element goes to the first one that can have it. The element goes only where its kind can
    /// be (core::BookProject::movePlacesOf()). In another volume of a series, it goes to the
    /// places of that volume (core::BookProject::movePlacesIn()).
    /// @param registry Kinds of the elements
    /// @return The place; none when the element cannot go there or stays where it is
    static std::optional<core::ElementPlace> dropPlaceOf(const core::BookProject& project,
                                                         const core::BookTypeRegistry& registry,
                                                         const QTreeWidgetItem* dragged,
                                                         const QTreeWidgetItem* target,
                                                         DropSpot spot);

    /// @brief The new index of the volume of item @p dragged among the volumes of a series when
    /// it is dropped at @p spot of the volume of item @p target
    /// (core::ProjectManager::moveBook()): above it, the place of the target; below it, the
    /// place after the target
    /// @return The index; none when the items are not volumes, or the volume stays where it is
    static std::optional<qsizetype> volumeDropIndexOf(const core::BookProject& project,
                                                      const QTreeWidgetItem* dragged,
                                                      const QTreeWidgetItem* target,
                                                      DropSpot spot);

    /// @brief Clear tree (when no document is loaded)
    void clearDocument();

    /// @brief Add a standalone file to the "Other Files" section
    /// @param path Absolute file path
    /// @note Creates "Other Files" section if not exists
    /// @note The name has "*" before it while the file has unsaved changes (setFileModified())
    void addStandaloneFile(const QString& path);

    /// @brief Add a new file that has no file yet to the "Other Files" section, named as its
    /// tab ("Untitled 1"), so that the section lists every file open outside the book
    /// @param key Key of the file, which no path has ("untitled:1"): the id of its item, which
    /// standaloneFileSelected(), setFileModified() and removeStandaloneFile() take
    /// @param name Name of the file: the title of its tab
    void addNewFile(const QString& key, const QString& name);

    /// @brief Remove a standalone file from the "Other Files" section
    /// @param path Absolute file path, or the key of a new file (addNewFile())
    /// @note Hides "Other Files" section if empty after removal
    void removeStandaloneFile(const QString& path);

    /// @brief Clear all standalone files from the "Other Files" section
    void clearStandaloneFiles();

    /// @brief Check if there are any standalone files
    /// @return True if there are standalone files
    [[nodiscard]] bool hasStandaloneFiles() const;

    /// @brief Save expansion state for a project (OpenSpec #00034 Phase F)
    /// @param projectId Unique identifier for the project (e.g., manifest path hash)
    /// @note Stores expanded item IDs in SettingsManager under navigator.expansion.<projectId>
    /// @note For sections without IDs, uses format "type:<elementType>:<text>"
    void saveExpansionState(const QString& projectId) const;

    /// @brief Restore expansion state for a project (OpenSpec #00034 Phase F)
    /// @param projectId Unique identifier for the project
    /// @note Call after loadProject() to restore tree expansion state
    void restoreExpansionState(const QString& projectId);

    /// @brief Get IDs of all expanded items
    /// @return Item IDs, "type:<elementType>:<text>" for sections without IDs
    [[nodiscard]] QStringList expandedItemIds() const;

    /// @brief Expand exactly the given items and collapse all others
    /// @param ids Item IDs as returned by expandedItemIds()
    void setExpandedItemIds(const QStringList& ids);

    /// @brief Show an element: expand the items above it, make it the current item and
    /// scroll to it
    ///
    /// A material that its kind does not show (MATERIALS_TREE_SETTING) shows its kind, and its
    /// card shows in the Properties panel.
    /// @param elementId Element ID; nothing happens when the tree has no such element
    void revealElement(const QString& elementId);

    /// @brief Show section @p place of the book as revealElement() shows an element; nothing
    /// happens when the tree does not show it
    void revealSection(core::BookPlace place);

    /// @brief Refresh a single item's display text by element ID
    /// @param elementId Element ID of the item to refresh
    /// @note Updates the display title (including status suffix) from ProjectManager
    /// @note Does nothing if element not found in tree
    /// @note In a group of the Workshop the element goes to the place of its title
    /// @note The number of the sources follows the descriptions
    void refreshItem(const QString& elementId);

    /// @brief Give Sources in Materials the number of the materials with a bibliographic
    /// description
    void refreshSourcesCount();

    /// @brief Set modified indicator for a chapter element (OpenSpec #00042 Phase 7.5)
    /// @param elementId Element ID of the chapter
    /// @param isModified True to show modified indicator, false to hide
    /// @note Shows asterisk (*) prefix when modified
    void setElementModified(const QString& elementId, bool isModified);

    /// @brief Clear all modified indicators (OpenSpec #00042 Phase 7.5)
    /// @note Call after project save or close
    /// @note The files outside the book keep theirs: they are not saved or closed with the book
    void clearAllModifiedIndicators();

    /// @brief Show whether file @p path outside the book has unsaved changes: "*" before its
    /// name. The mark stays when the tree is built again (a book opened or closed), and goes
    /// when the file leaves the list.
    void setFileModified(const QString& path, bool isModified);

    /// @brief Destructor
    ~NavigatorPanel() override = default;

signals:
    /// @brief Emitted when user double-clicks a selectable element in tree
    /// @param elementId Unique ID of the element
    /// @param elementTitle Title of the element, without the status and modified marks
    /// @note Only emitted for text elements (chapters, front and back matter items)
    /// @note Sections, groups (parts) and window elements do not emit this signal
    void elementSelected(const QString& elementId, const QString& elementTitle);

    /// @brief Request to rename an element
    /// @param elementId Element ID
    /// @param currentTitle Current title for edit dialog
    void requestRename(const QString& elementId, const QString& currentTitle);

    /// @brief Request to delete an element
    /// @param elementId Element ID
    void requestDelete(const QString& elementId);

    /// @brief Request to add an element in the Add Element window, with the kinds of
    /// @p target and the kind it names chosen at the start
    void requestAdd(const kalahari::gui::AddTarget& target);

    /// @brief Request to name the node of the book or of the Workshop
    /// @param itemType "book" or "workshop"
    void requestRenameNode(const QString& itemType);

    /// @brief Request to group the cards of the Workshop in Libraries or not
    void requestWorkshopGrouped(bool grouped);

    /// @brief Request to open material @p elementId of the Workshop as the settings say: its
    /// picture on a preview tab or its file in the program the system gives it
    void requestOpenMaterial(const QString& elementId);

    /// @brief Request to open the card of material @p elementId in the middle of the window
    void requestOpenMaterialCard(const QString& elementId);

    /// @brief Request to show list @p list of the materials (MaterialList) on its tab: a click
    /// on Materials or on one of its kinds, or Enter on it
    /// @param keys The list gets the keys (Enter), else the Navigator keeps them (a click)
    void requestOpenMaterialList(const QString& list, bool keys);

    /// @brief Request to show the book's dictionary on its tab: a click on Book Dictionary at
    /// the top of the Workshop, or Enter on it
    /// @param keys The page gets the keys (Enter), else the Navigator keeps them (a click)
    void requestOpenBookDictionary(bool keys);

    /// @brief Request to show the plan of the book (the plot board) on its tab: a click on
    /// Book Plan at the top of the Workshop, or Enter on it
    /// @param keys The plan gets the keys (Enter), else the Navigator keeps them (a click)
    void requestOpenBookPlan(bool keys);

    /// @brief Request to give text in the plan @p elementId its chapter file (Create the
    /// Chapter File in its menu)
    void requestCreateTextFile(const QString& elementId);

    /// @brief Request to show the card For Publishers on its tab: a click on For Publishers at
    /// the top of the Workshop, or Enter on it
    /// @param keys The card gets the keys (Enter), else the Navigator keeps them (a click)
    void requestOpenPublishing(bool keys);

    /// @brief Request to hide kind @p list of the materials (MaterialList::HIDDEN_SETTING) in
    /// the Navigator of every book: Hide Kind in the menu of the kind
    void requestHideKind(const QString& list);

    /// @brief Request to open the settings of the kinds of materials (Settings > Navigator):
    /// Kind Settings... in the menu of Materials and of its kinds
    void requestMaterialSettings();

    /// @brief Request to open the settings of the sources (Settings > Materials): Source
    /// Settings... in the menu of Sources
    void requestSourceSettings();

    /// @brief Request to add the materials @p incoming, dropped on the Navigator from outside
    /// the program or pasted in it; @p link: the node they are linked with (empty: none), as
    /// QUICK_MATERIALS_SETTING says
    void requestAddMaterials(const kalahari::gui::IncomingMaterials& incoming,
                             const QString& link);

    /// @brief Request to show the sections of the book, or to hide them
    /// @param shown Whether the Navigator shows the sections
    void requestShowSections(bool shown);

    /// @brief New Volume... on the node of a series or of a volume, as Book > New Volume...
    void requestNewVolume();

    /// @brief Volume Earlier (@p step -1, Alt+Up) or Volume Later (@p step 1, Alt+Down) on
    /// volume @p bookId of a series
    void requestMoveVolume(const QString& bookId, int step);

    /// @brief Delete Volume... (Delete) on volume @p bookId of a series
    void requestDeleteVolume(const QString& bookId);

    /// @brief Take Out as a Book... on volume @p bookId of a series
    void requestTakeOutVolume(const QString& bookId);

    /// @brief Series Properties... on the node of a series, and a click on it: its name and
    /// its volumes in the Properties panel
    void requestSeriesProperties();

    /// @brief Request to rename a section of the book
    /// @param sectionType "section_frontmatter", "section_body" or "section_backmatter"
    void requestRenameSection(const QString& sectionType);

    /// @brief Request to move an element up or down
    /// @param elementId Element ID
    /// @param direction -1 for up, +1 for down
    void requestMoveElement(const QString& elementId, int direction);

    /// @brief Emitted when an element is moved to the start or the end of its list (Move to
    /// Start, Move to End)
    /// @param elementId Element ID
    /// @param index Its new index in its list (a part of the book or a group)
    void elementMoved(const QString& elementId, int index);

    /// @brief Emitted when an element is dragged to another place of the book, or to another
    /// volume of a series
    /// @param elementId Element ID
    /// @param place Its new place, in the book without it or in volume @p bookId
    ///        (dropPlaceOf())
    /// @param bookId Id of the volume the element was dropped in; empty: its own book
    /// @note The tree does not change; it shows the new order once it is loaded again
    void elementMovedTo(const QString& elementId, const kalahari::core::ElementPlace& place,
                        const QString& bookId = QString());

    /// @brief A command of a module that adds elements of its kinds was chosen in the menu of a
    /// node where they are added (core::WindowEditorCommand: New Relation Map...)
    void moduleCommandRequested(const QString& commandId);

    /// @brief Request to choose a new place of an element in the book (Move...)
    /// @param elementId Element ID
    void requestMoveTo(const QString& elementId);

    /// @brief Request to show properties dialog
    /// @param elementId Element ID (empty for document properties)
    void requestProperties(const QString& elementId);

    /// @brief Request to show the versions of the text of an element (Version History...)
    /// @param elementId Element ID
    void requestVersionHistory(const QString& elementId);

    /// @brief Request to show element @p elementId of the main section on the plot board
    /// (Show on the Plot Board): a text, a part, or the book (empty)
    void requestShowOnPlotBoard(const QString& elementId);

    /// @brief Request to show section properties (aggregate statistics)
    /// @param sectionType Section type ("section_frontmatter", "section_body", "section_backmatter")
    void requestSectionProperties(const QString& sectionType);

    /// @brief Request to show part properties (aggregate statistics)
    /// @param partId Group (part) ID
    void requestPartProperties(const QString& partId);

    /// @brief Request to bring the Properties panel to the front
    /// @note The Properties command of the context menu and Alt+Enter ask for it, and choosing
    ///       a material, whose card is in the panel. Choosing another element only fills the
    ///       panel, so the tab on top of its group stays there.
    void requestPropertiesPanel();

    /// @brief Request to give the keys to the first field of the Properties panel (Alt+Enter),
    /// after requestPropertiesPanel()
    void requestPropertiesFocus();

    /// @brief Emitted when a file of the "Other Files" section is opened
    /// @param filePath Absolute file path
    void standaloneFileSelected(const QString& filePath);

    /// @brief Request to add a standalone file to the project
    /// @param filePath Absolute file path
    void requestAddToProject(const QString& filePath);

    /// @brief Request to remove a standalone file from the list
    /// @param filePath Absolute file path
    void requestRemoveStandaloneFile(const QString& filePath);

    /// @brief Request to show the text of a file of "Unassigned Files"
    /// @param file The file, relative to the project folder
    void requestPreviewUnassigned(const QString& file);

    /// @brief Request to add a file of "Unassigned Files" to the book
    /// @param file The file, relative to the project folder
    void requestAddUnassigned(const QString& file);

    /// @brief Request to delete a file of "Unassigned Files"
    /// @param file The file, relative to the project folder
    void requestDeleteUnassigned(const QString& file);

    /// @brief Request to delete all the files of "Unassigned Files"
    void requestDeleteAllUnassigned();

private slots:
    /// @brief Refresh icons when theme/colors change
    void refreshIcons();

    /// @brief Update highlight color when theme changes (OpenSpec #00034 Phase C)
    void updateHighlightColor();

    /// @brief Filter tree based on search text
    /// @param text Filter text (case-insensitive match)
    void filterTree(const QString& text);

    /// @brief Clear filter and show all items
    void clearFilter();

    /// @brief Handle type filter change
    /// @param index New combo box index
    void onTypeFilterChanged(int index);

    /// @brief Show context menu at position
    /// @param pos Position in widget coordinates
    void showContextMenu(const QPoint& pos);

    /// @brief Add Rename... of a node to @p menu, which runs @p rename; it works in an open
    /// project
    QAction* addRenameAction(QMenu& menu, const std::function<void()>& rename);

    /// @brief A click on @p item: its page on a tab, or its properties (a material brings the
    /// Properties panel to the front)
    void onItemClicked(const QTreeWidgetItem* item);

    /// @brief The current node is @p current, chosen with the keys or by the program: its
    /// properties
    void onCurrentItemChanged(const QTreeWidgetItem* current);

    /// @brief Enter or a double click on @p item: it opens
    void onItemActivated(const QTreeWidgetItem* item);

protected:
    /// @brief The keys of the tree: Insert and Ctrl+Shift+Enter add, F2 renames, Delete deletes,
    /// Alt+Enter gives the keys to the properties of the node, Alt+Shift+H shows the versions of
    /// a text
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// The context menu of a node (navigator_panel_menu.cpp)
    class NodeMenu;

    /// @brief The bar above the tree: the filters, Add... and Expand All and Collapse All
    QHBoxLayout* createFilterBar();

    /// @brief The tree, with its drops, its keys and its menu
    void createTree();

    /// @brief Add the node of @p project, named after the title of its book or after its
    /// series, at the top of the tree
    QTreeWidgetItem* addProjectItem(const core::BookProject& project);

    /// @brief Open @p elementId, an element of the Workshop that opens in a window: a material
    /// as the settings say, another one (titled @p title) on the tab of its module
    void openWindowElement(const QString& elementId, const QString& title);

    /// @brief Give element @p elementId status @p status ("draft", "revision", "final"), or
    /// say that it could not be saved
    void setStatusOf(const QString& elementId, const QString& status);

    /// @brief Add... on @p item: the Add Element window with its kinds; with a kind @p kind
    /// chosen by its name (Add Chapter...), the small window of that kind
    /// (AddTarget::byName); nothing when nothing can be added there
    void addOn(const QTreeWidgetItem* item, const core::KindRef& kind = {});

    /// @brief Rename @p item: an element, a section, the book or the Workshop; nothing for the
    /// other items
    void renameItem(const QTreeWidgetItem* item);

    /// @brief Fill the Properties panel with the properties of @p item: of the book for the
    /// project and the book, the statistics of a section or a group, those of an element
    /// @return Whether the node has properties
    bool requestPropertiesOf(const QTreeWidgetItem* item);

    /// @brief Delete @p item: an element, a file of the book or one that no element has;
    /// nothing for the other items
    void deleteItem(const QTreeWidgetItem* item);

    /// @brief The element of @p item when its text has versions (a text of the book, or a
    /// file of the book with a text); empty for the other items
    QString versionsElementOf(const QTreeWidgetItem* item) const;

    /// @brief Why the command of @p item cannot change the book; empty when it can
    [[nodiscard]] QString changeRefusal() const;

    /// @brief The "+" button can add on the current node
    void updateAddButton();

    /// @brief The modules whose kinds are the only ones added at @p item of the Workshop, each
    /// once: the mind maps at their group and at a map
    std::vector<std::shared_ptr<core::IWindowEditorProvider>> windowEditorsAddedAt(
        const QTreeWidgetItem* item) const;

    /// @brief The kinds the menu of @p item names in its own commands ("Add Chapter..."),
    /// those most added there; none in variant "single" of "navigator.addCommands"
    QList<core::KindRef> namedKindsOf(const QTreeWidgetItem* item) const;

    /// @brief Gives @p item, Materials or a group of it, its number of elements @p count,
    /// which the tree shows at the right of its name and a screen reader reads with it
    static void setCount(QTreeWidgetItem* item, qsizetype count);

    /// @brief Ask for the page that @p item shows on a tab: the book's dictionary, a list of
    /// materials or of cards (listOf())
    /// @param keys The page gets the keys (Enter), else the Navigator keeps them (a click)
    /// @return Whether @p item has a page
    bool requestPageOf(const QTreeWidgetItem* item, bool keys);

    /// @brief Add the node of the Workshop of @p project under @p rootItem: Book Plan, Book
    /// Dictionary and For Publishers at its top, then its groups (addWorkshopItems())
    void addWorkshopItem(QTreeWidgetItem* rootItem, const core::BookProject& project,
                         const core::BookTypeRegistry& registry);

    /// @brief Add a node of the Workshop under @p parent (none: added later), with id @p id,
    /// type @p type and icon @p iconId
    QTreeWidgetItem* addWorkshopNode(QTreeWidgetItem* parent, const QString& id,
                                     const QString& type, const QString& iconId);

    /// @brief The node of the groups of the kinds of @p shelf in the Workshop (@p
    /// workshopItem): the Workshop itself, Materials, or Libraries while the Workshop is
    /// grouped (@p grouped); a shelf is added where its first group goes
    QTreeWidgetItem* shelfOf(QTreeWidgetItem* workshopItem, core::WorkshopGroup shelf,
                             bool grouped);

    /// @brief Add Libraries (@p library) or Materials to the Workshop (@p workshopItem)
    QTreeWidgetItem* addShelfItem(QTreeWidgetItem* workshopItem, bool library);

    /// @brief Give Materials (@p materials) the number of all of them, with @p hiddenCount of
    /// the kinds hidden in the settings, and Sources at its top
    void addSourcesItem(QTreeWidgetItem* materials, qsizetype hiddenCount);

    /// @brief Add the groups of the kinds of the Workshop of @p project with their elements
    /// under @p workshopItem
    void addWorkshopItems(QTreeWidgetItem* workshopItem, const core::BookProject& project,
                          const core::BookTypeRegistry& registry);

    /// @brief Refresh the icons of @p item and of all the nodes under it
    void refreshItemIcons(QTreeWidgetItem* item);

    /// @brief Get icon ID for item type
    /// @param elementType Type string stored in Qt::UserRole + 1
    /// @return Icon ID for ArtProvider (e.g., "common.folder", "template.chapter")
    [[nodiscard]] static QString getIconIdForType(const QString& elementType);

    /// @brief The icon @p iconId of @p item: from the book's card of the package of its kind
    /// when the program does not have the kind; grey for the files that are not in the book,
    /// and for the items of a book open read-only (setReadOnly())
    QIcon itemIcon(const QTreeWidgetItem* item, const QString& iconId) const;

    /// @brief Add the items of @p elements, and of the elements inside them, under @p parent
    /// @param workshop The elements are of the Workshop: no status, not dragged
    void addElementItems(QTreeWidgetItem* parent, const QList<core::ProjectElement>& elements,
                         const core::BookTypeRegistry& registry, bool workshop = false);

    /// @brief Add the item of @p element, and of the elements inside it, under @p parent
    /// @param workshop The element is of the Workshop: no status, not dragged
    /// @return The item
    QTreeWidgetItem* addElementItem(QTreeWidgetItem* parent, const core::ProjectElement& element,
                                    const core::BookTypeRegistry& registry, bool workshop);

    /// @brief Add the elements @p elements of kind @p kind under @p item, its group of the
    /// Workshop: the cards in their trees, the materials of a kind of the Materials
    /// (@p material) only when the settings say so (materialsExpandable())
    void addGroupElements(QTreeWidgetItem* item, const core::KindRef& kind,
                          const QList<core::ProjectElement>& elements, bool material,
                          const core::BookTypeRegistry& registry);

    /// @brief Add the items of the cards @p cards of a group of the Workshop, in alphabetical
    /// order, under @p parent: each under the card it stands under in its tree (m_cardTrees)
    void addCardItems(QTreeWidgetItem* parent, const QList<core::ProjectElement>& cards,
                      const core::BookTypeRegistry& registry);

    /// @brief The card each card of the Workshop stands under in the tree of its kind
    /// (core::CardRelations::treeOf()); none when the setting says "list"
    [[nodiscard]] QHash<QString, QString> cardTreesOf(const core::BookProject& project) const;

    /// @brief Add the node of @p book (none: of a book not open yet) under @p rootItem, with its
    /// sections, elements and files; @p index is its place among the volumes of a series, -1
    /// in a project with one book
    QTreeWidgetItem* addBookItem(QTreeWidgetItem* rootItem, const core::ProjectBook* book,
                                 qsizetype index, const core::BookTypeRegistry& registry);

    /// @brief Make the book of @p item the current book of the series; nothing for a node
    /// outside the books
    void chooseBookOf(const QTreeWidgetItem* item);

    /// @brief The index of the book whose places a drop on @p target gives element
    /// @p elementId (dropPlaceOf()): the book of @p target, or of the element for a target in
    /// no book; -1 when neither is in @p project
    [[nodiscard]] static qsizetype dropBookOf(const core::BookProject& project,
                                              const QString& elementId,
                                              const QTreeWidgetItem* target);

    /// @brief The properties of the node @p type ("document" or "book"): of the series for
    /// the node of a series, else of the book
    void requestBookProperties(const QString& type);

    /// @brief Whether the tree shows the volumes of a series: more than one node of a book
    [[nodiscard]] bool showsVolumes() const;

    /// @brief Add New Volume... to @p menu
    QAction* addNewVolumeAction(QMenu& menu) const;

    /// @brief Add the commands of the volume of @p item to @p menu: Volume Earlier and Volume
    /// Later (New Volume... is in the menu of the project)
    /// @return The commands, which change the book
    QList<QAction*> addVolumeActions(QMenu& menu, const QTreeWidgetItem* item);

    /// @brief Add Delete Volume... of the volume of @p item to @p menu
    QAction* addDeleteVolumeAction(QMenu& menu, const QTreeWidgetItem* item);

    /// @brief Add Take Out as a Book... of the volume of @p item to @p menu; it does not change
    /// the series, so a book open read-only has it too
    void addTakeOutVolumeAction(QMenu& menu, const QTreeWidgetItem* item);

    /// @brief Add the commands of the node of the book @p item to @p menu: Rename... of a
    /// book, the commands of the volume (addVolumeActions()) in a series
    /// @return The commands, which change the book
    QList<QAction*> addBookActions(QMenu& menu, const QTreeWidgetItem* item);

    /// @brief The text of the properties of the node of a book: Volume Properties... in a
    /// series, else Book Properties...
    [[nodiscard]] QString bookPropertiesText() const;

    /// @brief Add the commands that take the volume of @p item out of its series to @p menu:
    /// Take Out as a Book... and Delete Volume...; none for a book
    /// @return The commands that change the book: Delete Volume...
    QList<QAction*> addVolumeRemovalActions(QMenu& menu, const QTreeWidgetItem* item);

    /// @brief Add the properties of the project's node to @p menu: Series Properties... of a
    /// series, else Project Properties..., which waits for the types of books (New Volume...
    /// comes before them in the menu)
    void addProjectActions(QMenu& menu);

    /// @brief The keys of a volume of a series on its node @p item: Alt+Up and Alt+Down move
    /// it, Delete deletes it; run only when @p run
    /// @return Whether the keys are those of a volume there
    bool runVolumeKey(QKeyCombination keys, const QTreeWidgetItem* item, bool run);

    /// @brief @p text of a command of a context menu with its keys @p keys in the column of
    /// the keys, unless the program shows no keys in menus
    [[nodiscard]] static QString menuText(const QString& text, QKeyCombination keys);

    /// @brief The key of @p item among the open nodes (expandedItemIds()) when it is a volume
    /// of a series or a node of it without an id (a section): "book:<book id>:<type>"; empty
    /// for the other nodes
    [[nodiscard]] QString bookNodeKey(const QTreeWidgetItem* item) const;

    /// @brief The node of @p key (bookNodeKey()); nullptr when the tree has none
    [[nodiscard]] QTreeWidgetItem* itemOfBookNodeKey(const QString& key) const;

    /// @brief Add the group "Other Files" with the files of the book outside its text, @p files,
    /// under @p parent; nothing when the book has none
    void addBookFileItems(QTreeWidgetItem* parent, const QList<core::ProjectElement>& files);

    /// @brief Title of an element as the tree shows it: "*" when it has unsaved changes, and
    /// for a text element its status when it is not final ("Chapter 1 [Draft]")
    static QString getDisplayTitle(const core::ProjectElement& element, bool isText,
                                   bool isModified);

    /// @brief Add a section of the book (front, body, back) under @p parent
    static QTreeWidgetItem* addSectionItem(QTreeWidgetItem* parent, const QString& title,
                                           const QString& sectionType);

    /// @brief Get icon ID for file based on extension
    /// @param path File path
    /// @return Icon ID for ArtProvider
    [[nodiscard]] static QString getIconIdForFile(const QString& path);

    /// @brief Ensure "Files Outside the Book" exists, after the project
    void ensureOtherFilesSection();

    /// @brief Give the items of "Unassigned Files" their grey look in the colors of the
    /// current theme
    void updateUnassignedLook();

    /// @brief Show @p path (absolute) in the file manager of the system, or say that it could
    /// not be shown
    void showInFileManager(const QString& path);

    /// @brief Show or hide @p item by the filters, the nodes under it filtered before it: a
    /// container while a node under it is shown, another node when it matches the text
    /// @p filterText (lowercase) and the type; a node with shown nodes under it opens
    void filterItem(QTreeWidgetItem* item, const QString& filterText) const;

    /// @brief Check if item matches the current type filter
    /// @param item Item to check
    /// @return True if item matches type filter or type filter is "All"
    [[nodiscard]] bool matchesTypeFilter(const QTreeWidgetItem* item) const;

    /// @brief Find tree item by element ID (OpenSpec #00034 Phase C)
    /// @param elementId Element ID to find
    /// @return Tree item or nullptr if not found
    [[nodiscard]] QTreeWidgetItem* findItemByElementId(const QString& elementId) const;

    /// @brief The node of a material @p elementId that its kind does not show: the node of
    /// its kind in the Materials; nullptr for another element
    [[nodiscard]] QTreeWidgetItem* materialKindItemOf(const QString& elementId) const;

    /// @brief Collect the ids of @p item and of the nodes under it that are open
    /// @param item Starting item
    /// @param expandedIds Output list of IDs for expanded items
    /// @note For sections without IDs, stores "type:<elementType>:<text>"
    void collectExpandedIds(QTreeWidgetItem* item, QStringList& expandedIds) const;

    /// @brief Expand items by their IDs (OpenSpec #00034 Phase F)
    /// @param ids List of item IDs to expand
    /// @note Handles both regular IDs and "type:<elementType>:<text>" format
    void expandItemsById(const QStringList& ids);

    /// @brief The node of @p id of the list of open nodes (expandedItemIds()): of an element,
    /// of a volume or a node of it (bookNodeKey()), "type:<type>:<text>"; nullptr when the tree
    /// has none
    [[nodiscard]] QTreeWidgetItem* itemOfExpandedId(const QString& id) const;

    /// @brief The dot of the color of card @p element at the right of @p item, while the
    /// setting shows it; none for another element
    static void showCardColor(QTreeWidgetItem* item, const core::ProjectElement& element);

    /// @brief Move @p item of a group of the Workshop, or of a card above it in a tree, to the
    /// place of its title among the others; the tree keeps its current item, the items open
    /// under it and its scroll, and asks for no properties
    void placeInWorkshopGroup(QTreeWidgetItem* item);

    /// @brief Find item by type-text identifier (OpenSpec #00034 Phase F)
    /// @param elementType Element type stored in Qt::UserRole + 1
    /// @param text Item text; not compared for the items the tree has one of: the document,
    ///        its sections and "Other Files", whose names change
    /// @return Tree item or nullptr if not found
    [[nodiscard]] QTreeWidgetItem* findItemByTypeAndText(const QString& elementType,
                                                         const QString& text) const;

    /// @brief Document type filter options
    enum class FilterType {
        All,          ///< Show all items
        TextFiles,    ///< Show text elements: chapters, front and back matter items
        MindMaps,     ///< Show mind maps (elements and .kmap files)
        Timelines,    ///< Show timelines (elements and .ktl files)
        OtherFiles    ///< Show items in "Other Files" section
    };

    QTreeWidget* m_treeWidget = nullptr;
    QTreeWidgetItem* m_otherFilesItem = nullptr;  ///< "Other Files" section (always at bottom)
    QMap<QString, QTreeWidgetItem*> m_standaloneFiles;  ///< path -> tree item
    /// Key -> name of the new files that have no file yet (addNewFile())
    QHash<QString, QString> m_newFileNames;

    // Unassigned files
    QTreeWidgetItem* m_unassignedItem = nullptr;  ///< "Unassigned Files"; nullptr: no files
    int m_unassignedCount = 0;                    ///< Files it listed last
    bool m_unassignedExpanded = true;             ///< Whether it was open before a reload
    QString m_projectFolder;                      ///< The files are relative to it

    // Search/filter components
    QComboBox* m_typeFilter = nullptr;                 ///< Type filter combo box
    FilterType m_currentFilterType = FilterType::All;  ///< Current type filter
    QLineEdit* m_searchEdit = nullptr;                 ///< Filter input field
    QToolButton* m_clearButton = nullptr;              ///< Clear filter button
    QToolButton* m_addButton = nullptr;                ///< Add... on the current node
    QToolButton* m_expandAllButton = nullptr;          ///< Expand all tree items button
    QToolButton* m_collapseAllButton = nullptr;        ///< Collapse all tree items button
    QTimer* m_filterDebounceTimer = nullptr;           ///< Debounce timer for filter (300ms)

    // Editor synchronization (OpenSpec #00034 Phase C)
    QTreeWidgetItem* m_highlightedItem = nullptr;  ///< Currently highlighted item (nullptr if none)
    QColor m_highlightColor;                       ///< Theme-aware highlight color (with alpha)

    // Icon size tracking for dynamic updates
    int m_currentIconSize = 0;           ///< Current icon size (to detect changes)

    bool m_readOnly = false;             ///< The book is open read-only (setReadOnly())

    // Modified state tracking (OpenSpec #00042 Phase 7.5)
    QHash<QString, QString> m_cardTrees; ///< The cards under other cards: the id of the card
                                         ///< above by the id of the card (cardTreesOf())
    QSet<QString> m_modifiedElements;    ///< Set of element IDs with unsaved changes
    QSet<QString> m_modifiedFiles;       ///< Paths of the files outside the book with changes
    core::ProjectManager& m_book;  ///< The book of its window
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_PANELS_NAVIGATOR_PANEL_H
