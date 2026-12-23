// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager.h
/// @brief The book project open in the program: its .klh file, its files and their state
///
/// ProjectManager creates, opens, saves and closes a book project: each book window has one
/// (gui::MainWindow::book()), so each window has a book of its own. The
/// project is a BookProject (book_project.h): the .klh file with the type, the books and the
/// Workshop. The text of each element is in a chapter file of its own (.kchapter) in the
/// book's folder; the program keeps the text of open chapters, their word counts and notes
/// while it works, and saves them to these files.
///
/// @example
/// @code
/// ProjectManager pm;
///
/// // Create a new novel and open it
/// pm.createProject({.parentDir = "E:/Books", .title = "My Novel", .author = "John Doe",
///                   .language = "en", .typeId = "kalahari.novel"});
///
/// // Open an existing project
/// pm.openProject("E:/Books/My Novel/My Novel.klh");
///
/// // Add a chapter and save its text
/// const QString id = pm.addElement(pm.chapterKindFor(BookPlace::Main), "Chapter 1",
///                                  BookPlace::Main);
/// pm.setChapterContent(id, kml);
/// pm.saveChapterContent(id);
///
/// pm.closeProject();
/// @endcode

#ifndef KALAHARI_CORE_PROJECT_MANAGER_H
#define KALAHARI_CORE_PROJECT_MANAGER_H

#include "kalahari/core/archive_problem.h"
#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_field_set.h"
#include "kalahari/core/card_name_index.h"
#include "kalahari/core/card_relations.h"
#include "kalahari/core/chapter_document.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/clipping.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/page_start.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
// OpenSpec #00041: SQLite Project Database
#include "kalahari/core/backup_manager.h"
#include "kalahari/core/project_database.h"
#include "kalahari/core/project_lock.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/core/source_description.h"
#include "kalahari/core/standalone_file.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/core/volume_copies.h"

namespace kalahari::core {

/// @brief Work mode enumeration for application state
///
/// Defines what type of document is currently active:
/// - NoDocument: Nothing open, welcome screen
/// - ProjectMode: .klh project open with full features
/// - StandaloneMode: Single file without project context
enum class WorkMode {
    NoDocument,      ///< Nothing open - show welcome/dashboard
    ProjectMode,     ///< Full project open (.klh manifest)
    StandaloneMode   ///< Single file without project - limited features
};

/// @brief Why a book cannot be opened
enum class OpenFailure {
    None,           ///< Nothing keeps it from opening
    Missing,        ///< There is no such .klh file
    NotBook,        ///< The file is not a .klh file
    Newer,          ///< A newer version of the program saved it
    Older,          ///< An older version of the program saved it, in a format it cannot read
    Unreadable,     ///< The .klh file is damaged or incomplete
    OpenElsewhere,  ///< Another program that is running has it open
    Database,       ///< The database of the book cannot be opened
    CloseFailed     ///< The open book cannot be closed for it
};

/// @brief Words and statuses of the text elements of a list, with those inside its groups
struct TextStatistics {
    int elements = 0;                 ///< Text elements (chapters, prefaces, poems...)
    int words = 0;                    ///< Their words
    std::map<QString, int> statuses;  ///< Status ("draft", "revision", "final") -> elements
    std::map<QString, int> kinds;     ///< Kind ("kalahari.base:chapter", KindRef::reference())
                                      ///< -> elements

    /// @brief The main texts among them: the elements of the main kind @p mainKind of the book
    ///        (chapters, stories...), or all of them for a book without a main kind
    [[nodiscard]] int mainTexts(const KindRef& mainKind) const;
};

/// @brief A chapter file in the folder of the book or of the Workshop that no element has: the
/// file of an element deleted from the book without its file, or a file the writer put there
struct UnassignedFile {
    QString file;   ///< File, relative to the project folder: "book/chapter_004.kchapter"
    QString title;  ///< Title the file keeps; empty when it has none or cannot be read
};

/// @brief What the writer chose in the palette for a user project: the kinds the project
/// offers and the elements it starts with
struct PaletteChoice {
    QList<KindRef> kinds;          ///< Kinds of the project, in the order of the palette
    QList<StartElement> elements;  ///< Elements it starts with ("Create now"), each of one of
                                   ///< the kinds, in a place of the book the kind allows
};

/// @brief A new project, as ProjectManager::createProject() makes it
struct NewProject {
    QString parentDir{};          ///< Folder of the project, or the folder it is made in
    QString title{};              ///< Title of the book; it also names the folder and the file
    QString author{};             ///< Author of the book
    QString language{};           ///< Language code of the text (e.g., "en", "pl")
    bool createSubfolder = true;  ///< Make the project's folder, named after the title, in
                                  ///< parentDir
    QString typeId{};             ///< Package of the book type, e.g. "kalahari.novel"; empty: a
                                  ///< user project
    /// Whether the Navigator shows the sections of the book, and their names; none: as the
    /// type says (a user project shows none), with the first set of names
    std::optional<BookSections> sections{};
    /// A user project's kinds and the elements it starts with; none: the kinds of the base
    /// package, and no elements
    std::optional<PaletteChoice> palette{};
};

/// @brief A new book of a series, as ProjectManager::addBook() makes it
struct NewBook {
    QString title;     ///< Its title
    QString author;    ///< Its author
    QString language;  ///< Language code of its text; empty: that of the current book
    /// Its place in the list of books; -1: after the current book
    qsizetype index = -1;
    /// Whether it starts with the elements of the front and back sections of the book before
    /// it, besides its first chapter
    bool pagesOfPrevious = false;
};

/// @brief What a new element holds at first, as ProjectManager::addElement() takes it
struct NewElementContent {
    /// Ids of elements of the book that a new group takes inside it, at its end, in this order
    QStringList takeInside{};
    /// The text of a text element (KML), such as the text of a new file that the writer adds
    /// to the book; none: the text of its kind's template
    std::optional<QString> text{};
    /// The status of a text element ("draft", "revision" or "final"); empty: "draft"
    QString status{};
};

/// @brief A new material of the Workshop, as ProjectManager::addMaterial() adds it: a copy of
/// a file, a picture or a web address, or none of them (a paper book, a talk, a quotation)
struct NewMaterial {
    QString title;       ///< Title
    QString filePath;    ///< A file whose copy goes to the Workshop's folder; empty: none
    QByteArray data;     ///< Else the contents of the material's file, such as a picture from
                         ///< the clipboard; empty: none
    QString fileName;    ///< Name of the file with @c data: "picture.png"
    QString url;         ///< Web address of a page or of a picture; empty: none
    QStringList links;   ///< What it is about (ProjectElement::links); each link gets the
                         ///< role of its kind (newLink())
    CoverData cover;     ///< Of a material of the cover: what it is and where it goes
    PublishingData publishing;    ///< Of a text for publishers: what it is, its template
    QString description;          ///< Its description: the words of a quote; empty: none
    SourceDescription source;     ///< Its bibliographic description; empty: none
    QuoteSource quote;            ///< Of a quote: its source and page; empty: none
};

/// @brief The book project open in a book window
///
/// Each book window has its own (gui::MainWindow::book()); the objects of the window are given
/// it. The packages of book types and kinds installed with the program are the same for all of
/// them (installedBookTypes()), so a kind (KindRef) of one book window is valid in another.
///
/// Signals:
/// - projectOpened: Emitted when project is successfully opened (also a new one)
/// - projectAboutToClose: Emitted before the project database is closed
/// - projectClosed: Emitted when project is closed
/// - workModeChanged: Emitted when work mode changes
/// - dirtyStateChanged: Emitted when project dirty state changes
class ProjectManager : public QObject {
    Q_OBJECT

public:
    /// @brief No book is open in it at first
    explicit ProjectManager(QObject* parent = nullptr);

    /// @brief Saves the .klh file when it has unsaved changes and lets the book go (its lock and
    /// its database); the owner closes the book first (closeProject()), while the objects that
    /// follow its signals are still there
    ~ProjectManager() override;

    /// @brief Package whose kinds a user project has when the writer skips the palette
    static constexpr const char* BASE_PACKAGE = "kalahari.base";

    // Prevent copy and move
    ProjectManager(const ProjectManager&) = delete;
    ProjectManager& operator=(const ProjectManager&) = delete;
    ProjectManager(ProjectManager&&) = delete;
    ProjectManager& operator=(ProjectManager&&) = delete;

    // =========================================================================
    // Project Lifecycle
    // =========================================================================

    /// @brief Create a new project and open it
    /// @param project The project; a book of a type takes no palette
    /// @param problems Gets what is wrong when the project cannot be created, one line each
    /// @return false when the project cannot be created: the folder exists and is not empty,
    ///         the type is not installed or a file cannot be written; the open project stays
    ///         open when the project is wrong (newProjectProblems())
    ///
    /// A book of a type starts with the elements the type names, titled in the language of
    /// the book: a novel with a title page and Chapter 1, a screenplay with a title page and
    /// Act I. A kind's template gives a new element its text, with the book's title and author
    /// in place of "{title}" and "{author}". A user project starts with the kinds and the
    /// elements of its palette, or empty. The folders of the other files are made when they
    /// are needed.
    ///
    /// The elements of the palette are made in its order: the groups first, then the text
    /// elements, each in its place of the book where its kind puts a new element (a prologue
    /// at the start). A text element that can be inside a group made with it goes into the
    /// first such group of its place ("Part I" with "Chapter 1"); one that stands at the start
    /// or at the end of its place (a prologue, an epilogue) does not. Elements of kinds that
    /// open in a window of their own wait until the program has the window.
    bool createProject(const NewProject& project, QStringList* problems = nullptr);

    /// @brief Create a new project without opening it: the open project stays open
    /// @param request The project, as createProject() takes it
    /// @param problems Gets what is wrong when the project cannot be created, one line each
    /// @return The project's .klh file; empty when the project cannot be created, and then
    ///         nothing of it is left in the folder
    static QString createProjectWithoutOpening(const NewProject& request,
                                               QStringList* problems = nullptr);

    /// @brief What keeps @p project from being created: the book has no title, the type is
    /// not installed, the palette is wrong or the folder exists and is not empty
    /// @return One line per problem; empty when the project can be created
    [[nodiscard]] static QStringList newProjectProblems(const NewProject& project);

    /// @brief Folder that createProject() makes the project in
    /// @param parentDir Folder of the project, or the folder it is made in (createSubfolder)
    /// @param title Title of the book, which names the subfolder
    /// @param createSubfolder The project's folder is named after the title, in parentDir
    /// @return The folder; empty when the title gives no name, so no project can be made
    static QString newProjectFolder(const QString& parentDir, const QString& title,
                                    bool createSubfolder);

    /// @brief Whether createProject() can make a project in @p folder: the folder does not
    /// exist yet or it is empty
    static bool canHoldNewProject(const QString& folder);

    /// @brief What keeps openProject() from reading the project file @p manifestPath: the
    /// file does not exist, it is not a .klh file or its content is wrong (e.g. an older
    /// format)
    /// @return One line per problem; empty when the file can be read
    static QStringList projectFileProblems(const QString& manifestPath);

    /// @brief What keeps openProject() from opening the book @p manifestPath, checked before
    /// the open book is closed for it: the problems of its file (projectFileProblems()), or
    /// another program that is running and has the book open
    /// @param problems Gets what is wrong, one line each
    static OpenFailure openFailure(const QString& manifestPath, QStringList* problems = nullptr);

    /// @brief Open an existing project from its .klh file
    /// @param manifestPath Path to the .klh file
    /// @param problems Gets what is wrong when the project cannot be opened, one line each
    /// @return true if project opened successfully, false otherwise (lastOpenFailure() says
    ///         why); the open project stays open when the file cannot be read or another
    ///         program has the book open (openFailure())
    bool openProject(const QString& manifestPath, QStringList* problems = nullptr);

    /// @brief Why the last openProject() did not open the book; None after it opened it
    [[nodiscard]] OpenFailure lastOpenFailure() const { return m_lastOpenFailure; }

    /// @brief Convert the book @p manifestPath, saved by an older version of Kalahari in the
    /// first format (OpenFailure::Older), to the format of this version (OldBookConversion)
    ///
    /// Only the .klh file changes, and the old one stays beside it as a copy
    /// (OldBookConversion::copyPathFor()). Nothing changes when the book cannot be converted
    /// or another program that is running has it open. The book is not opened.
    /// @param copyPath Gets the copy of the old .klh file
    /// @param otherFiles Gets the titles of the elements that went among the files of the
    ///        book outside its text
    /// @param problems Gets why the book cannot be converted, one line each
    /// @return true when the book is converted
    static bool convertOlderBook(const QString& manifestPath, QString* copyPath = nullptr,
                                 QStringList* otherFiles = nullptr,
                                 QStringList* problems = nullptr);

    /// @brief Close the current project
    /// @param promptSave If true, saves the .klh file when it has unsaved changes
    /// @return true if project closed (or no project open), false if user cancelled
    bool closeProject(bool promptSave = true);

    /// @brief Save the project to its .klh file
    /// @return true if the file was written; false also when the book is open read-only
    bool saveManifest();

    /// @brief Check if a project is currently open
    /// @return true if a project is open (ProjectMode), false otherwise
    [[nodiscard]] bool isProjectOpen() const;

    /// @brief Whether the open book is open read-only: the program does not have a package it
    /// uses (missingPackages())
    ///
    /// The book can be read and exported (exportArchive()), but not changed: the methods that
    /// change it do nothing and report so, and nothing is written into its folder, neither
    /// its .klh file nor its chapters nor the cards of its packages.
    [[nodiscard]] bool isReadOnly() const;

    /// @brief Whether a book is open that can be changed: open, and not read-only
    [[nodiscard]] bool canChange() const;

    /// @brief Packages of the open book that the program does not have, or has without a kind
    /// the book names (BookProject::missingPackages()), sorted; empty when it has them all or
    /// no book is open
    [[nodiscard]] const QStringList& missingPackages() const;

    /// @brief The card of package @p packageId that the open book keeps (package_card.h), or
    /// nullptr when it has none or no book is open
    [[nodiscard]] const PackageCard* packageCard(const QString& packageId) const;

    // =========================================================================
    // Paths
    // =========================================================================

    /// @brief Get project root path
    /// @return Absolute path to project folder, empty if no project open
    [[nodiscard]] QString getProjectPath() const;

    /// @brief Get path to .klh manifest file
    /// @return Absolute path to manifest file, empty if no project open
    [[nodiscard]] QString getManifestPath() const;

    /// @brief The book's main folder (absolute): the images of the texts of the book and of
    ///        the Workshop name their files relative to it, and new ones go into its folder of
    ///        images (editor::IMAGES_FOLDER); empty when no project is open
    [[nodiscard]] QString imagesBaseFolder() const;

    /// @brief Absolute path of the file of @p element; empty when it has none
    [[nodiscard]] QString filePathOf(const ProjectElement& element) const;

    // =========================================================================
    // State Accessors
    // =========================================================================

    /// @brief Get current work mode
    /// @return Current WorkMode (NoDocument, ProjectMode, StandaloneMode)
    [[nodiscard]] WorkMode getWorkMode() const;

    /// @brief The open project, or nullptr
    BookProject* project();
    /// @copydoc project()
    [[nodiscard]] const BookProject* project() const;

    /// @brief The current book of the open project, or nullptr: the book the writer works on,
    /// the first one until setCurrentBook() chooses another book of a series
    ProjectBook* book();
    /// @copydoc book()
    [[nodiscard]] const ProjectBook* book() const;

    /// @brief Index of the current book in the list of books; -1 while no project is open
    [[nodiscard]] qsizetype currentBookIndex() const;

    /// @brief Make book @p bookId the current book (currentBookChanged()); a project opened
    /// again starts with its first book
    /// @return false when the project has no such book
    bool setCurrentBook(const QString& bookId);

    /// @brief Whether the open project is a series: it has more than one book
    [[nodiscard]] bool isSeries() const;

    /// @brief The book that has element @p elementId in one of its sections; nullptr for an
    /// element of the Workshop, a file of a book outside its text, or no such element
    [[nodiscard]] const ProjectBook* bookOf(const QString& elementId) const;

    /// @brief Check if the project's .klh file has unsaved changes
    ///
    /// This tracks the structure and the data of the project ONLY (add/rename/move/delete
    /// of elements and changes of the book's data). It is reset by saveManifest(). Unsaved
    /// text of chapters is tracked per element (getDirtyElements()).
    [[nodiscard]] bool isDirty() const;

    /// @brief Set the dirty state of the .klh file
    /// @param dirty true to mark it as dirty, false to mark it as clean
    void setDirty(bool dirty);

    // =========================================================================
    // Book Types
    // =========================================================================

    /// @brief Packages of book types and kinds installed with the program
    ///
    /// The built-in packages of the resources folder, loaded the first time they are needed,
    /// the same for every book window. The New Book window, the palette, new books and the open
    /// books take their types and kinds from here. Where the program does not have a package of
    /// the book, the book opens read-only (isReadOnly()) and shows its type and kinds after its
    /// cards (packageCard()).
    [[nodiscard]] static const BookTypeRegistry& installedBookTypes();

    /// @brief Load the packages in @p folders instead of the built-in ones, for every book window
    ///
    /// Kinds of the packages loaded before (KindRef) are no longer valid. Whether an open book
    /// is read-only is decided when it opens.
    static void loadBookTypes(const QStringList& folders);

    /// @brief Kind of @p element; none when its package is not installed
    [[nodiscard]] static KindRef kindOf(const ProjectElement& element);

    /// @brief Form of @p element: of its kind, or, when its package is not installed, a text
    /// element for a chapter file, a group for no file and a window element for other files
    [[nodiscard]] static ElementForm formOf(const ProjectElement& element);

    /// @brief Whether @p element is the table of contents of its book: a window element of
    /// the kind "toc"
    [[nodiscard]] static bool isContents(const ProjectElement& element);

    /// @brief Status of @p element, "draft" when it has none
    static QString statusOf(const ProjectElement& element);

    /// @brief Whether @p status is a status of text elements ("draft", "revision", "final"):
    /// an element added from a chapter file takes the file's status only then
    static bool isTextStatus(const QString& status);

    /// @brief Kinds that can be added to @p place of the book, or inside group @p groupId
    ///
    /// The kinds the project offers there, without those whose elements reached the kind's
    /// limit in the book.
    [[nodiscard]] QList<KindRef> kindsFor(BookPlace place,
                                          const QString& groupId = QString()) const;

    /// @brief Text kinds of kindsFor()
    [[nodiscard]] QList<KindRef> textKindsFor(BookPlace place,
                                              const QString& groupId = QString()) const;

    /// @brief Kind of a new chapter in @p place, or inside group @p groupId: the main text kind
    /// of the type when it can be there, else the first of textKindsFor()
    [[nodiscard]] KindRef chapterKindFor(BookPlace place, const QString& groupId = QString()) const;

    /// @brief Kind of a new part: the first group kind the project offers in the main part
    [[nodiscard]] KindRef partKind() const;

    /// @brief The main text kind of the book (chapter, story, poem, act): the main text kind of
    /// its type; in a project without a type, the first text kind it offers in the main part
    ///
    /// The program's sentences name the texts of the book after it ("Stories: 12").
    [[nodiscard]] KindRef mainTextKind() const;

    /// @brief Title of a new element of @p kind: its default title in the language of the
    /// book, numbered after the elements of the kind the project has
    [[nodiscard]] QString defaultTitle(const KindRef& kind) const;

    /// @brief A free chapter file for a new element of @p kind in @p place, relative to the
    /// project: <book folder>/<kind>_001.kchapter, or workshop/<kind>_001.kchapter; the file
    /// that addElement() gives it
    [[nodiscard]] QString newChapterFile(const KindRef& kind, BookPlace place) const;

    /// @brief A free chapter file for a new file of the book outside its text, relative to the
    /// project: <book folder>/file_001.kchapter; the file that addBookFile() gives it
    [[nodiscard]] QString newBookFile() const;

    // =========================================================================
    // Elements
    // =========================================================================

    /// @brief Element @p elementId of the project, or nullptr
    ProjectElement* findElement(const QString& elementId);
    /// @copydoc findElement(const QString&)
    [[nodiscard]] const ProjectElement* findElement(const QString& elementId) const;

    /// @brief The titles of the elements @p elementIds of the project, those it has, in their
    /// order
    [[nodiscard]] QStringList titlesOf(const QStringList& elementIds) const;

    /// @brief The element of the project whose file is @p path (absolute), also when the path
    /// names it in another way (another case of letters on Windows, a link); nullptr when no
    /// element has it
    [[nodiscard]] const ProjectElement* elementWithFile(const QString& path) const;

    /// @brief Add a new element of @p kind with @p title to @p place of the book, or to group
    /// @p groupId
    ///
    /// A text element gets a chapter file of its own in the book's folder, with the text of
    /// @p content or else the text of its kind's template, and its status. A group can take
    /// elements of the book inside it, at its end, in the order given: a new part takes the
    /// epilogue from the end of the last part, so that the chapters added to the new part go
    /// before it. An element of a window kind whose editor a module brings gets the file that
    /// the module writes (IWindowEditorProvider::newFile()) in the Workshop's folder:
    /// workshop/mindmap.kmap, workshop/mindmap_2.kmap... Saves the .klh file.
    /// @param index Place of the element in its list; -1: the place of its kind, newPlaceOf(),
    ///        which can be in a group of the body of the book
    /// @param content The elements a new group takes inside it, the text and the status of a
    ///        new text element
    /// @return The new element's id; empty when the kind cannot be there or is a window kind
    ///         that no module edits, the project has no group @p groupId, @p index is beyond
    ///         the list, an element that the group takes cannot be inside it, the status is not
    ///         a status of text elements, or a file cannot be written
    QString addElement(const KindRef& kind, const QString& title, BookPlace place,
                       const QString& groupId = QString(), qsizetype index = -1,
                       const NewElementContent& content = {});

    /// @brief Whether the program can add elements of @p kind: text kinds, group kinds, the
    /// kinds of materials (ElementKind::isMaterial()) and the window kinds whose editor a
    /// module brings (windowEditorProvider()); elements of the other kinds that open in a
    /// window of their own wait until the program has their windows. A retired kind
    /// (ElementKind::retired) gets no new elements.
    static bool canAdd(const KindRef& kind);

    /// @brief Place that a new element of @p kind takes right after element @p elementId, as
    /// adding after an element offers it (Ctrl+Shift+Enter in its editor)
    ///
    /// The next place in the element's list. A kind of the start or of the end (a prologue, an
    /// epilogue) gets the place of its kind in that list (newIndexIn()), and any other kind
    /// does not go between the elements of the end: a new chapter after the epilogue goes
    /// before it.
    /// @return The place; nullopt when the project has no element @p elementId, it is a file of
    ///         the book outside its text, or @p kind cannot be added to its list
    [[nodiscard]] std::optional<ElementPlace> newPlaceAfter(const QString& elementId,
                                                            const KindRef& kind) const;

    /// @brief A free file for a copy of file @p sourcePath in the Workshop, relative to the
    /// project: workshop/<its name>, or workshop/<its base name>_2.<its suffix>, _3... when an
    /// element or a file there has the name; the file that addMaterial() gives the copy
    [[nodiscard]] QString newMaterialFile(const QString& sourcePath) const;

    /// @brief Add a copy of file @p sourcePath (a picture, a PDF file...) to the Workshop as a
    /// new material of @p kind with @p title
    ///
    /// The copy goes to the Workshop's folder, named as the file (newMaterialFile()); the file
    /// itself does not change. A material has no status, and its place in the Workshop is at
    /// the end. Saves the .klh file.
    /// @return The new material's id; empty when @p kind is not a kind of materials that can
    ///         be added to the Workshop, @p sourcePath is not a file that can be read, or the
    ///         copy or the .klh file cannot be written; no copy stays then
    QString addMaterial(const QString& sourcePath, const KindRef& kind, const QString& title);

    /// @brief Add @p material to the Workshop as a new material of @p kind
    ///
    /// A copy of its file, or a file with its data, goes to the Workshop's folder, named as the
    /// file (newMaterialFile()); a material with neither has no file. Its links are those of
    /// @p material that the project has. Otherwise as addMaterial() of a file.
    /// @return The new material's id; empty when @p kind is not a kind of materials that can
    ///         be added to the Workshop, its file cannot be read, or a file cannot be written
    QString addMaterial(const NewMaterial& material, const KindRef& kind);

    /// @brief Give material @p elementId, which has no file, a copy of its picture: a file
    /// named @p fileName (newMaterialFile()) in the Workshop's folder with @p data; saves the
    /// .klh file
    /// @return false when the project has no such element, it has a file already, or a file
    ///         cannot be written; no file stays then
    bool setMaterialCopy(const QString& elementId, const QByteArray& data,
                         const QString& fileName);

    /// @brief Whether @p elementId is a file of the book outside its text (ProjectBook::files)
    [[nodiscard]] bool isBookFile(const QString& elementId) const;

    /// @brief Add an empty text file with @p title to the files of the book outside its text
    ///
    /// The file, such as notes or a text pasted from elsewhere, gets a chapter file of its own
    /// in the book's folder (newBookFile()), but no kind and no status: it is not an element of
    /// the text, and the finished book does not have it. Saves the .klh file.
    /// @return The new file's id; empty when no project is open or a file cannot be written
    QString addBookFile(const QString& title);

    /// @brief Place in @p elements that a new element of @p kind takes when the writer does not
    /// choose it
    ///
    /// A kind of the start (a prologue) goes first, a kind of the end (an epilogue) last, and
    /// any other kind last before the elements of the kinds of the end: a new chapter goes
    /// before the epilogue.
    [[nodiscard]] static qsizetype newIndexIn(const QList<ProjectElement>& elements,
                                              const KindRef& kind);

    /// @brief Place that a new element of @p kind takes in @p place of the book, or in group
    /// @p groupId, when the writer does not choose it
    ///
    /// The place of its kind in the list, newIndexIn(). In the body of the book, an element of
    /// a kind with no position that is not a group goes before the elements that close the
    /// body, also when they are at the end of a part: a new chapter goes before the epilogue
    /// that ends the last part, if the chapter can be in that part.
    [[nodiscard]] ElementPlace newPlaceOf(const KindRef& kind, BookPlace place,
                                          const QString& groupId = QString()) const;

    /// @brief Add a chapter or text file as a new text element of @p kind
    ///
    /// The file goes to the book's folder, named after its kind and a number; a text file
    /// (.txt) becomes a chapter, its lines the paragraphs. Saves the .klh file.
    /// @param sourcePath The chapter (.kchapter) or text file
    /// @param copy true to copy the file, false to move it
    /// @param index Place of the element in its list; -1: the place of its kind, newPlaceOf(),
    ///        which can be in a group of the body of the book
    /// @return The new element's id; empty when it cannot be added
    QString addFile(const QString& sourcePath, bool copy, const KindRef& kind,
                    const QString& title, BookPlace place, const QString& groupId = QString(),
                    qsizetype index = -1);

    /// @brief Give element @p elementId the title @p title and save the .klh file
    /// @return false when the project has no such element or the file cannot be written
    bool renameElement(const QString& elementId, const QString& title);

    /// @brief Show the sections of the book in the Navigator or not, and name them
    /// (ProjectBook::setSections()); saves the .klh file
    /// @return false when no project is open or the file cannot be written; the book keeps
    ///         its sections then
    bool setSections(const BookSections& sections);

    /// @brief The labels and the numbering of the book's captions (ProjectBook::captions);
    ///        std::nullopt without a project or while the book has none of its own
    [[nodiscard]] std::optional<BookCaptions> bookCaptions() const;

    /// @brief Give the book its labels and numbering of captions and save the .klh file
    ///        (bookCaptionsChanged())
    /// @return false when no project is open, it is read-only or the file cannot be written;
    ///         the book keeps its captions then
    bool setBookCaptions(const BookCaptions& captions);

    /// @brief How the book numbers its notes and where its endnotes are
    ///        (ProjectBook::footnotes); std::nullopt without a project or while the book has
    ///        none of its own (the defaults)
    [[nodiscard]] std::optional<BookFootnotes> bookFootnotes() const;

    /// @brief Give the book its numbering of notes and save the .klh file
    ///        (bookFootnotesChanged())
    /// @return false when no project is open, it is read-only or the file cannot be written;
    ///         the book keeps its numbering then
    bool setBookFootnotes(const BookFootnotes& footnotes);

    /// @brief Name the node of the book in the Navigator (ProjectBook::name) and save the .klh
    /// file; the name loses the spaces at its ends, and an empty one gives the node its
    /// default name back ("Book" in the user's language)
    /// @return false when no project is open or the file cannot be written; the book keeps
    ///         its name then
    bool setBookName(const QString& name);

    /// @brief Name the node of the Workshop in the Navigator (ProjectWorkshop::name) and save
    /// the .klh file, as setBookName() does for the book ("Workshop")
    bool setWorkshopName(const QString& name);

    /// @brief Group the Workshop or not (ProjectWorkshop::grouped): cards go to Libraries and
    /// materials to Resources; saves the .klh file
    /// @return false when no project is open or the file cannot be written; the Workshop stays
    ///         as it was then
    bool setWorkshopGrouped(bool grouped);

    /// @brief Take element @p elementId, with the elements inside it, out of the project and
    /// save the .klh file
    ///
    /// Their files stay in the project's folder: unassignedFiles() has their chapter files,
    /// and filesOf() of the element gives them to whoever deletes them. The names of removed
    /// cards stay in the book's dictionary, without the cards (DictionaryName::card).
    /// @return The element; nullopt when the project has no such element or the file cannot be
    ///         written
    std::optional<ProjectElement> removeElement(const QString& elementId);

    /// @brief Files of @p element and of the elements inside it that are on the disk, as
    /// absolute paths in reading order
    ///
    /// A file that an element outside them also has is left out, so deleting the files
    /// deletes no file of another element.
    [[nodiscard]] QStringList filesOf(const ProjectElement& element) const;

    /// @brief Put @p element, with the elements inside it, back at @p place, as
    /// removeElement() gave it: its id, its title, its links, its plot; saves the .klh file
    ///
    /// A text with a file gets its chapter file back with @p kml when it is given (Undo of
    /// the removal of a new text, whose file went to the Trash); else the files stay as they
    /// are.
    /// @return false when no project is open, the project has an element of one of its ids
    ///         already, the place is beyond its list, or a file cannot be written (the project
    ///         stays as it was then)
    bool insertElement(const ProjectElement& element, const ElementPlace& place,
                       const std::optional<QString>& kml = std::nullopt);

    // =========================================================================
    // Texts in the plan of the book
    // =========================================================================

    /// @brief Whether @p element is a text in the plan: a text element without a chapter file
    ///
    /// The plan of the book shows it in a dashed frame with its scenes in the plan; it has no
    /// words and no state, and the finished book (the export, the print) does not have it
    /// until createTextFile() gives it its file.
    [[nodiscard]] static bool isPlannedText(const ProjectElement& element);

    /// @brief Whether element @p elementId is a text in the plan (isPlannedText())
    [[nodiscard]] bool isPlannedText(const QString& elementId) const;

    /// @brief Add a text in the plan of @p kind with @p title, as addElement() adds a text,
    /// but without a file and without a state; saves the .klh file
    /// @return The new element's id; empty when @p kind is not a text kind or cannot be
    ///         there, or the file cannot be written
    QString addPlannedText(const KindRef& kind, const QString& title, BookPlace place,
                           const QString& groupId = QString(), qsizetype index = -1);

    /// @brief Give text in the plan @p elementId its chapter file in the folder of its part
    /// (newChapterFile()) with @p kml, else the text of its kind's template, and the state
    /// "draft"; saves the .klh file
    /// @return The path of the new file; empty when the element is not a text in the plan, or
    ///         a file cannot be written (the element stays in the plan then)
    QString createTextFile(const QString& elementId,
                           const std::optional<QString>& kml = std::nullopt);

    /// @brief Put text @p elementId back into the plan: its chapter file goes to the Trash of
    /// the system (for good, @p trash false), and the element keeps its title, its description
    /// and its plot, without a file and a state; saves the .klh file
    /// @return false when the element is not a text with a file in the book, its file cannot
    ///         go, or the .klh file cannot be written (the text keeps its file then)
    bool returnToPlan(const QString& elementId, bool trash = true);

    /// @brief Chapter files (.kchapter) in the folders of the book and of the Workshop that no
    /// element of the project has, by folder and name
    ///
    /// Other files there (pictures, materials) are the writer's, and so are the folders in
    /// them: they are left out.
    [[nodiscard]] QList<UnassignedFile> unassignedFiles() const;

    /// @brief Whether unassignedFiles() lists file @p path (absolute) when no element has it:
    /// a chapter file in the folder of the book or of the Workshop
    [[nodiscard]] bool listsAsUnassigned(const QString& path) const;

    /// @brief Add the chapter file @p file, which no element has, as a new text element of
    /// @p kind with @p title in @p place of the book, or in group @p groupId
    ///
    /// The file stays where it is and takes the title; the element takes the status and the
    /// notes of the file. Saves the .klh file.
    /// @param file The file, relative to the project folder (UnassignedFile::file)
    /// @param index Place of the element in its list; -1: the place of its kind, newPlaceOf(),
    ///        which can be in a group of the body of the book
    /// @return The new element's id; empty when the file is not one of unassignedFiles() or
    ///         cannot be read, the kind cannot be there or is not a text kind, or the .klh file
    ///         cannot be written. The file is never removed.
    QString addUnassignedFile(const QString& file, const KindRef& kind, const QString& title,
                              BookPlace place, const QString& groupId = QString(),
                              qsizetype index = -1);

    /// @brief Move element @p elementId to place @p index of its list and save the .klh file
    /// @return false when the element or the place does not exist, its kind cannot be there
    ///         (before the title page, BookProject::canBeAt()) or the file cannot be written
    bool moveElement(const QString& elementId, qsizetype index);

    /// @brief Places that element @p elementId can be moved to, in reading order
    /// (BookProject::movePlacesOf()): wherever its kind can be in the book, in the book without
    /// the element; the place it has now is one of them
    [[nodiscard]] QList<ElementPlace> movePlacesOf(const QString& elementId) const;

    /// @brief Whether element @p elementId can be moved to @p to, one of movePlacesOf(), or to
    /// @p to in book @p bookId of a series, one of movePlacesIn()
    /// @param bookId Id of the book of @p to; empty: the element's own book
    [[nodiscard]] bool canMoveTo(const QString& elementId, const ElementPlace& to,
                                 const QString& bookId = QString()) const;

    /// @brief Move element @p elementId, with the elements inside it, to @p to and save the
    /// .klh file
    ///
    /// The element goes to another section of the book or into another group, or to another
    /// place of its list, wherever its kind can be, or to another book of a series. Its files
    /// stay where they are.
    /// @param to A place in the book without the element, one of movePlacesOf(), or a place
    ///        in book @p bookId, one of movePlacesIn()
    /// @param bookId Id of the book of @p to; empty: the element's own book
    /// @return false when the element cannot go there or the file cannot be written; the
    ///         project stays as it was then
    bool moveElementTo(const QString& elementId, const ElementPlace& to,
                       const QString& bookId = QString());

    /// @brief Place in its list that Move to Start gives element @p elementId
    ///
    /// The first place after the title page (BookProject::canBeAt()), which is first itself;
    /// an element of a kind that is not of the start goes after the elements of the kinds of
    /// the start, so a chapter moved to the start stays after the prologue.
    /// @return The index; -1 when the project has no such element
    [[nodiscard]] qsizetype startIndexOf(const QString& elementId) const;

    /// @brief Place in its list that Move to End gives element @p elementId
    ///
    /// The last place; an element of a kind that is not of the end goes before the elements of
    /// the kinds of the end, so a chapter moved to the end stays before the epilogue. The title
    /// page keeps its place.
    /// @return The index; -1 when the project has no such element
    [[nodiscard]] qsizetype endIndexOf(const QString& elementId) const;

    /// @brief Set the status of a text element or a spread ("draft", "revision" or "final")
    ///
    /// Saves the .klh file and writes the status to the element's chapter file (a spread has
    /// none). A file of the book outside its text has no status.
    bool setStatus(const QString& elementId, const QString& status);

    /// @brief Whether @p element is a spread: an element of a window kind whose editor is
    /// SpreadData::EDITOR (spread.h)
    [[nodiscard]] static bool isSpread(const ProjectElement& element);

    /// @brief The settings of spread @p element; those of SpreadData{} when it has none
    [[nodiscard]] static SpreadData spreadOf(const ProjectElement& element);

    /// @brief Give spread @p elementId the settings @p spread (clamped to what they allow) and
    /// save the .klh file (spreadChanged())
    /// @return false when it is not a spread, the project is read-only or the file cannot be
    ///         written; the spread keeps its settings then
    bool setSpread(const QString& elementId, const SpreadData& spread);

    /// @brief Set the page a text element starts on in a printed book (page_start.h): with
    ///        mirror margins the inner margin of a left page is on its right
    ///
    /// Saves the .klh file. A file of the book outside its text has no pages of its own.
    /// PageStart::Auto: as its kind says.
    bool setFirstPage(const QString& elementId, PageStart start);

    /// @brief The page @p element starts on in a printed book: its own choice, else its
    ///        kind's, else the setting's (editor.page.textsStart)
    /// @return PageStart::Right, PageStart::Left or PageStart::Next
    [[nodiscard]] static PageStart pageStartOf(const ProjectElement& element);

    /// @brief The page a text of @p element's kind starts on when it says nothing itself
    ///        (the kind's, else the setting's): what "Auto" means in the Properties panel
    [[nodiscard]] static PageStart kindPageStartOf(const ProjectElement& element);

    /// @brief Notes of a text element, from its chapter file; of an element without a chapter
    /// file (a card of the Workshop), its description (ProjectElement::description)
    [[nodiscard]] QString notes(const QString& elementId) const;

    /// @brief Set the notes of a text element and write them to its chapter file; an element
    /// without a chapter file takes them as its description (setDescription())
    bool setNotes(const QString& elementId, const QString& notes);

    // =========================================================================
    // Materials and Their Details
    // =========================================================================

    /// @brief Whether @p element is a material: a file the writer keeps in the Workshop, of a
    /// kind of materials (ElementKind::isMaterial())
    [[nodiscard]] static bool isMaterial(const ProjectElement& element);

    /// @brief Give element @p elementId the description @p description and save the .klh file;
    /// for a card, its short description, cardChanged() tells of a change
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its description then
    bool setDescription(const QString& elementId, const QString& description);

    /// @brief Give text element @p elementId of a book its short description on the plot board
    /// and its plot (point of view, place and time of the action, color of its card), and save
    /// the .klh file once
    /// @return false when the project has no such element, it is no text of a book, or the
    ///         file cannot be written; the element keeps its description and plot then
    bool setPlot(const QString& elementId, const QString& description, const ElementPlot& plot);

    /// @brief The scenes of text element @p elementId of a book (ChapterDocument::kmlScenes()),
    /// the first with the plot of the .klh file (ElementPlot::opening)
    /// @param kml The text with changes its file does not have (an editor's); none: the text
    ///        of its chapter file
    /// @return None for another element
    [[nodiscard]] QList<KmlScene> scenesOf(const QString& elementId,
                                           const std::optional<QString>& kml = std::nullopt) const;

    /// @brief Give scene @p scene (from 0) of text element @p elementId of a book the plot
    /// @p plot: the first scene in the .klh file, another in the chapter file, at its break
    ///
    /// The text of an open editor changes there (editor::BookEditor), not here: its file
    /// would lose it when the editor saves its text.
    /// @return false when the project has no such text or scene, the text has changes its
    ///         file does not have (setChapterContent()), or a file cannot be written
    bool setScenePlot(const QString& elementId, int scene, const ScenePlot& plot);

    /// @brief Give text element @p elementId of a book the text and the first scene of
    /// @p text: its scenes moved, added or deleted (ChapterDocument::withSceneMoved()...); the
    /// text goes to its chapter file at once, the first scene to the .klh file
    ///
    /// The text of an open editor changes there (editor::BookEditor::replaceWithKml()).
    /// @return false when the project has no such text, the text has changes its file does
    ///         not have (setChapterContent()), or a file cannot be written
    bool setSceneText(const QString& elementId, const SceneText& text);

    /// @brief Give element @p elementId the writer's own fields @p fields, in this order, and
    /// save the .klh file; for a card, cardChanged() tells of a change
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its fields then
    bool setFields(const QString& elementId, const QList<ElementField>& fields);

    /// @brief Link element @p elementId with @p links, in this order, and save the .klh file
    ///
    /// A link names an element of the project or a section of its book
    /// (BookProject::sectionLink()); a link that names nothing of the project, or the element
    /// itself, is left out, and each one is kept once (the first). A card keeps one link with
    /// another card for each relation (CardRelations), as its role.
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its links then
    bool setLinks(const QString& elementId, const QList<ElementLink>& links);

    /// @brief Link element @p elementId with the elements and sections @p targets, in this
    /// order: a link it has keeps its role, paragraph and note, a new one is newLink()
    bool setLinks(const QString& elementId, const QStringList& targets);

    /// @brief A new link of element @p linkedId with @p target: with the role that the kind
    /// of a material suggests (LinkRoles::suggestedFor()), or of a card in a chapter
    /// (LinkRoles::suggestedForCard()), else without a role
    [[nodiscard]] ElementLink newLink(const QString& linkedId, const QString& target) const;

    /// @brief Link element @p linkedId (a card, a material) with paragraph @p paragraph (from
    /// 1) of text element @p elementId, whose text is @p paragraphText now, in role @p role
    ///
    /// The link it has with the text names the paragraph from then on, its note staying; else
    /// it gets a new one (newLink()). The excerpt of the link is the beginning of the
    /// paragraph (LinkRoles::excerptOf()). Saved in the .klh file, as setLinks().
    /// @return false without such elements or paragraph, or when the file cannot be written
    bool linkParagraph(const QString& linkedId, const QString& elementId, int paragraph,
                       const QString& paragraphText, const QString& role);

    /// @brief The link of element @p linkedId with text element @p elementId names no paragraph
    /// any more: it stays a link with the whole text, with its role and note
    /// @return false without such a link, or when the .klh file cannot be written
    bool unlinkParagraph(const QString& linkedId, const QString& elementId);

    /// @brief The paragraphs of the text of text element @p elementId, one per entry, as the
    /// editor has them (ChapterDocument::kmlToPlainText()): the text kept with its changes
    /// (setChapterContent()), else that of its chapter file; empty for another element
    [[nodiscard]] QStringList paragraphsOf(const QString& elementId) const;

    /// @brief Turn the picture of element @p elementId in its preview to @p rotation degrees
    /// clockwise (0, 90, 180 or 270) and save the .klh file
    /// @return false for another angle, when the project has no such element or the file
    ///         cannot be written
    bool setRotation(const QString& elementId, int rotation);

    /// @brief Give material @p elementId of the cover the data @p cover (what it is and where
    /// it goes) and save the .klh file
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its data then
    bool setCover(const QString& elementId, const CoverData& cover);

    /// @brief Give material @p elementId of the cover the state @p state
    /// (CoverMaterial::CHOSEN, REJECTED; empty: a draft) and save the .klh file once
    ///
    /// A description, a tagline or a design chosen (CoverMaterial::choosesOne()) takes the
    /// place of the one chosen before for the same part and place: that one is a draft again.
    /// @param drafts Gets the materials that are drafts again; may be nullptr
    /// @return false when the project has no such element or the file cannot be written; the
    ///         materials keep their states then
    bool setCoverState(const QString& elementId, const QString& state,
                       QStringList* drafts = nullptr);

    // =========================================================================
    // A Series: Several Books with One Workshop (project_manager_series.cpp)
    // =========================================================================

    /// @brief Name of the series: the writer's own, or else the title of the first book;
    /// empty while no project is open
    [[nodiscard]] QString seriesName() const;

    /// @brief Give the series the name @p name, without the spaces at its ends (empty: the
    /// title of the first book), and save the .klh file
    /// @return false when no project is open or the file cannot be written
    bool setSeriesName(const QString& name);

    /// @brief Add a new book to the project, which makes it a series, and save the .klh file
    ///
    /// The book gets a folder of its own, the first free one of book2, book3... It starts with
    /// the elements the main section of a new book of the type starts with (its first
    /// chapter), with the text of their kinds' templates. With NewBook::pagesOfPrevious it also
    /// gets the text elements of the front and back sections of the book before it, in their
    /// sections: an element whose kind's template has the title or the author of the book (the
    /// title page) is made anew from the template, with the data of the new book; the others
    /// get a copy of their text. The current book stays the current one. When a book becomes a
    /// series, its materials of the cover and its texts for publishers are for its first
    /// volume (VolumeMaterials::toFirstVolume()).
    /// @return The id of the new book; empty when no project is open, the book is read-only,
    ///         its title is empty or a file cannot be written (the project stays as it was)
    QString addBook(const NewBook& request);

    /// @brief Move book @p bookId to place @p index of the list of books and save the .klh
    /// file
    /// @return false when the project has no such book or place, or the file cannot be written
    bool moveBook(const QString& bookId, qsizetype index);

    /// @brief Take book @p bookId out of the series and save the .klh file
    ///
    /// The links to its elements and to its sections go with it, as removeElement() takes
    /// them; the files of its elements stay on the disk (filesOf() lists them). Its materials
    /// of the cover and texts for publishers are for the whole series then, as drafts
    /// (VolumeMaterials::release()). The first book becomes the current one when the current
    /// book goes.
    /// @return The book; nullopt for the last book of the project, a book the project does not
    ///         have, or when the file cannot be written
    std::optional<ProjectBook> removeBook(const QString& bookId);

    /// @brief Write book @p bookId of the series as a book of its own, in a new project that
    /// is not opened; the series stays as it is
    ///
    /// The new project is made as createProject() makes one, in @p parentDir or in its folder
    /// named after the title of the book there (@p createSubfolder), with a .klh file named
    /// after it. It has the book as VolumeCopies::takeOut() gives it, the files of its elements
    /// with their versions, the images of the book, the copies of the packages of the type, the
    /// book dictionary and the goals of the book (BookGoals). The record of writing stays with
    /// the series. The texts are copied as their files have them: save them first.
    /// @param problems Gets what went wrong; may be nullptr
    /// @return The path of the .klh file of the new project; empty when the project has no
    ///         such book or no other one, the folder cannot hold a new project or a file
    ///         cannot be written (what was written is removed then)
    QString takeOutBook(const QString& bookId, const QString& parentDir, bool createSubfolder,
                        QStringList* problems = nullptr);

    /// @brief Why @p book, read from its .klh file (BookProject::load()), cannot join the open
    /// project as a volume (VolumeCopies::joinProblem()); JoinProblem::Series without one
    [[nodiscard]] JoinProblem joinProblemOf(const BookProject& book) const;

    /// @brief The cards of the Workshop of @p book that have the kind and the title of a card
    /// of the open project (VolumeCopies::sameCards())
    [[nodiscard]] QList<CardPair> sameCardsOf(const BookProject& book) const;

    /// @brief Join the book of the .klh file @p manifestPath to the open project as a volume,
    /// and save the .klh file; the book stays as it is, and the current book stays current
    ///
    /// The volume is the book as VolumeCopies::join() gives it, in the first free folder of
    /// "book2", "book3"..., with the files of its elements and their versions and its images;
    /// the copies of the packages the open project lacks come along. Its book dictionary joins
    /// that of the project (VolumeCopies::joinDictionary()), and its goals become those of the
    /// volume (BookGoals); its record of writing stays in its own folder. The texts are copied
    /// as their files have them.
    /// @param index Its place among the volumes; -1: the last
    /// @param sameCards The cards of the book that are cards of the open project
    /// @param problems Gets what went wrong; may be nullptr
    /// @return The id of the volume; empty when no book that can be changed is open, the book
    ///         cannot be read or cannot join it, or a file cannot be written (what was written
    ///         is removed then, and the project stays as it was)
    QString joinBook(const QString& manifestPath, qsizetype index,
                     const QList<CardPair>& sameCards, QStringList* problems = nullptr);

    /// @brief Give material @p elementId of the cover, or text @p elementId for publishers, to
    /// volume @p bookId of the series, or to the whole series (empty), and save the .klh file
    ///
    /// One chosen stays chosen: the others chosen for its place in the volume it goes to
    /// become drafts (VolumeMaterials::unchooseOthers()).
    /// @param drafts Gets the materials that are drafts again; may be nullptr
    /// @return false for an element that is no such material, a book the project does not
    ///         have, or when the file cannot be written; the materials stay as they were then
    bool setMaterialBook(const QString& elementId, const QString& bookId,
                         QStringList* drafts = nullptr);

    /// @brief Places in book @p bookId that element @p elementId of another book can be moved
    /// to (BookProject::movePlacesIn())
    [[nodiscard]] QList<ElementPlace> movePlacesIn(const QString& elementId,
                                                   const QString& bookId) const;

    // =========================================================================
    // Texts for Publishers
    // =========================================================================

    /// @brief The kind of the texts for publishers: PublishingTexts::KIND of the base package;
    /// none when the installed base package does not have it
    [[nodiscard]] static KindRef publishingKind();

    /// @brief Whether @p element is a text for publishers: it has a part
    /// (PublishingData::part)
    [[nodiscard]] static bool isPublishingText(const ProjectElement& element);

    /// @brief Add a text for publishers of @p part (PublishingTexts::PITCH, SYNOPSIS) with
    /// @p title and the template @p templateReference (PublishingTemplate::reference(); empty:
    /// none) to the Workshop: a text element of publishingKind() with an empty text, where
    /// the place of its kind is
    ///
    /// Every book can have texts for publishers: a book whose kinds do not have them takes
    /// their kind with the first one. Saves the .klh file.
    /// @return The id of the new text; empty when no book is open or it is read-only, @p part
    ///         is not a part of a text, the base package has no texts for publishers, or a
    ///         file cannot be written; the book stays as it was then
    QString addPublishingText(const QString& part, const QString& templateReference,
                              const QString& title);

    /// @brief Give text @p elementId for publishers the data @p data (what it is, its template
    /// and its state) and save the .klh file
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its data then
    bool setPublishing(const QString& elementId, const PublishingData& data);

    /// @brief Tick off the points @p done of the template of text @p elementId for publishers
    /// (PublishingData::done)
    ///
    /// While its text has changes not saved (@p textChanged: those of its editor; or
    /// hasUnsavedText()), the points wait for them: saveChapterContent() saves them with the
    /// text, discardChapterContent() and closing the book without saving drop them with it,
    /// so the points ticked off are always those of the text saved. Otherwise the .klh file
    /// is saved at once.
    /// @return false when the project has no such text, it is read-only or the file cannot be
    ///         written; the text keeps its points then
    bool setPublishingPoints(const QString& elementId, const QStringList& done, bool textChanged);

    /// @brief The points ticked off of text @p elementId for publishers, also those waiting
    ///        for its text (setPublishingPoints())
    [[nodiscard]] QStringList publishingPointsOf(const QString& elementId) const;

    /// @brief Whether points ticked off of text @p elementId wait for its text to be saved
    [[nodiscard]] bool hasWaitingPoints(const QString& elementId) const;

    /// @brief Save the points ticked off of text @p elementId that wait for its text to the
    ///        .klh file: its text is the saved text again, so they are its points
    /// @return true when they are saved or none wait; false when the file cannot be written,
    ///         and the points wait then
    bool saveWaitingPoints(const QString& elementId);

    /// @brief Give text @p elementId for publishers the state @p state
    /// (PublishingTexts::CHOSEN, REJECTED; empty: a draft) and save the .klh file once
    ///
    /// A text chosen for the set takes the place of the one of its part chosen before: that
    /// one is a draft again, and the set takes the text chosen in place of a version it picked
    /// for the part (PublishingSet::picks).
    /// @param drafts Gets the texts that are drafts again; may be nullptr
    /// @return false when the project has no such text or the file cannot be written; the
    ///         texts keep their states then
    bool setPublishingState(const QString& elementId, const QString& state,
                            QStringList* drafts = nullptr);

    /// @brief Make @p elementId, a text for publishers or a description or a tagline of the
    /// cover, the version of its part in the set of its book (setBookOf()): the set picks it,
    /// or takes it without a pick when it is the version chosen (setPublishingSet())
    /// @return false for an element that is no version of a part of the set, or when the file
    ///         cannot be written; the set stays as it was then
    bool pickForPublishingSet(const QString& elementId);

    /// @brief The book's set of texts for publishers: its own, else that of the Settings
    /// (PublishingSet::defaults()); the Settings' one without a project
    [[nodiscard]] PublishingSet publishingSet() const;

    /// @brief Give the book the set of texts for publishers @p set and save the .klh file
    /// (publishingSetChanged())
    /// @return false when no project is open, it is read-only or the file cannot be written;
    ///         the book keeps its set then
    bool setPublishingSet(const PublishingSet& set);

    /// @brief The parts of the cover of the current book besides the cover itself (its flaps,
    /// a jacket, endpapers) and how its endpapers are filled: its own, else the flaps of the
    /// cover only (CoverParts{}); that also without a project
    [[nodiscard]] CoverParts coverParts() const;

    /// @brief Give the current book the parts of the cover @p parts and save the .klh file
    /// (coverPartsChanged()); the materials of a part turned off keep their places
    /// @return false when no project is open, it is read-only or the file cannot be written;
    ///         the book keeps its parts then
    bool setCoverParts(const CoverParts& parts);

    /// @brief The parts of the set of book @p volume of the project (nullptr: of the current
    /// book), each with the element of its text (PublishingTexts::resolveSet()); none without
    /// a project
    [[nodiscard]] QList<PublishingSetPart> publishingSetParts(
        const ProjectBook* volume = nullptr) const;

    /// @brief The book whose set material @p elementId of the cover, or text @p elementId for
    /// publishers, is a version for: the volume of the series it is for, else (a material of
    /// the whole series, a book that is no series) the current book; nullptr without a project
    [[nodiscard]] const ProjectBook* setBookOf(const QString& elementId) const;

    /// @brief The parts of the set of the book of material @p elementId (setBookOf()), each
    /// with the element of its text; none without a project
    [[nodiscard]] QList<PublishingSetPart> publishingSetPartsOf(const QString& elementId) const;

    /// @brief The text of text @p elementId for publishers or of another element of the set: its
    /// paragraphs, one per line, for an element with a text of its own (a chapter file), else
    /// its description; empty for no element. A text open in its editor has its changes not
    /// saved (setEditorText()), as File > Export has the open texts.
    [[nodiscard]] QString publishingTextOf(const QString& elementId) const;

    /// @brief The points of the template of synopsis @p elementId that its text, as in its
    ///        editor, has no fragment of (PublishingTexts::linkedPointsOf()); none for another
    ///        element and without a template with points
    [[nodiscard]] QList<PublishingTemplatePoint> unlinkedPublishingPointsOf(
        const QString& elementId) const;

    /// @brief Give text @p elementId for publishers the text @p kml of its editor, with changes
    ///        not saved, which the set has (publishingTextOf()); saving or dropping the changes
    ///        forgets it. Emits publishingTextChanged().
    void setEditorText(const QString& elementId, const QString& kml);

    /// @brief The templates of the texts for publishers of the book: those of its type and of
    /// the packages the type uses (of all types for a book without a type), then the writer's
    /// own templates for its type (PublishingTemplate::isFor())
    [[nodiscard]] QList<PublishingTemplate> publishingTemplates() const;

    /// @brief The template that @p reference names (PublishingTemplate::reference()): of a
    /// package, or the writer's own one; nullopt for none
    [[nodiscard]] static std::optional<PublishingTemplate> publishingTemplate(
        const QString& reference);

    /// @brief The texts of the main part of the book, in reading order, as their ids and
    /// titles: the points of a template of each text (PublishingTemplate::pointsFor())
    [[nodiscard]] QList<std::pair<QString, QString>> mainTexts() const;

    /// @brief The target length of text @p elementId for publishers in words or in characters
    /// (PublishingTexts::targetOf()); 0 for no element or no target
    [[nodiscard]] int publishingTargetOf(const QString& elementId, bool words) const;

    // =========================================================================
    // Clippings (Edit > Cut to Clippings)
    // =========================================================================

    /// @brief The kind of the clippings: Clippings::KIND of the base package; none when the
    /// installed base package does not have it
    [[nodiscard]] static KindRef clippingKind();

    /// @brief Whether @p element is a clipping
    [[nodiscard]] static bool isClipping(const ProjectElement& element);

    /// @brief Add a clipping to the Workshop: a text element of clippingKind() with @p title,
    /// the text @p kml (KML) and @p data, where the place of its kind is
    ///
    /// Every book can have clippings: a book whose kinds do not have them (a user project, a
    /// type of another package) takes their kind with the first one. Saves the .klh file.
    /// @return The id of the new clipping; empty when no book is open or it is read-only, the
    ///         base package has no clippings, or a file cannot be written
    QString addClipping(const QString& title, const QString& kml, const ClippingData& data);

    /// @brief Give clipping @p elementId the data @p data (where it was cut from and where it
    /// was inserted) and save the .klh file
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its data then
    bool setClipping(const QString& elementId, const ClippingData& data);

    // =========================================================================
    // Cards of the Workshop (characters, locations, items)
    // =========================================================================

    /// @brief Whether @p element is a card: a text element of a kind of cards
    /// (ElementKind::isCard())
    [[nodiscard]] static bool isCard(const ProjectElement& element);

    /// @brief Give card @p elementId the data @p card (the values of its fields, its color and
    /// its portraits) and save the .klh file; cardChanged() tells of a change
    /// @return false when the project has no such card or the file cannot be written; the
    ///         card keeps its data then
    bool setCard(const QString& elementId, const CardData& card);

    /// @brief Give field @p fieldId of card @p elementId the value @p value (empty: none) and
    /// save the .klh file, as setCard()
    bool setCardValue(const QString& elementId, const QString& fieldId, const QString& value);

    /// @brief The color of a new card: the next of the palette of the Settings
    /// (CardColors::next()) after the colors of the cards of the project
    [[nodiscard]] QString newCardColor() const;

    /// @brief The titles of the cards of kind @p kindId of package @p packageId, each once and
    /// sorted, without card @p exceptId: what a field of the type "card" suggests
    [[nodiscard]] QStringList cardTitles(const QString& packageId, const QString& kindId,
                                         const QString& exceptId = QString()) const;

    /// @brief The materials of the Workshop whose file is a picture (MaterialKinds::
    /// isPictureName()), in the order of the Workshop: what a card can have as its portrait
    [[nodiscard]] QList<const ProjectElement*> pictureMaterials() const;

    /// @brief The relations between the cards of the open book
    [[nodiscard]] CardRelations cardRelations() const { return CardRelations(*this); }

    /// @brief Give card @p cardId relation @p relationId with card @p otherId and the note
    /// @p note, and save the .klh file (card_links::addRelation()); both cards tell of the
    /// change (cardChanged())
    /// @return false when one of them is no card, the relation is not one between their kinds
    ///         (CardRelations::between()) or the file cannot be written
    bool addRelation(const QString& cardId, const QString& otherId, const QString& relationId,
                     const QString& note);

    /// @brief Take relation @p relation (CardRelations::of()) out of the links of its card and
    /// save the .klh file
    bool removeRelation(const ShownRelation& relation);

    /// @brief Put relation @p relationId with card @p otherId and the note @p note in place of
    /// relation @p relation of card @p cardId, in one save
    bool replaceRelation(const QString& cardId, const ShownRelation& relation,
                         const QString& otherId, const QString& relationId, const QString& note);

    /// @brief The id of the relation of the writer named @p name, of a card of kind @p kind
    /// with a card of kind @p otherKind, whose inverse is named @p inverseName (the same name:
    /// the same both ways): one the Workshop has, or a new one with its inverse, saved
    /// @return Empty when a name is empty or the file cannot be written
    QString ownRelation(const QString& kind, const QString& otherKind, const QString& name,
                        const QString& inverseName);

    /// @brief The text of field @p fieldId of card @p cardId: the title of the card that a field
    /// with a relation names (CardRelations::fieldCard()), else the value of the field
    [[nodiscard]] QString cardFieldText(const QString& cardId, const QString& fieldId) const;

    /// @brief Give field @p fieldId of card @p cardId the text @p text and save the .klh file
    ///
    /// A field with a relation (CardField::relation) whose text is the title of a card of its
    /// kind names that card by the relation, in place of the card it named; another text is its
    /// value, as setCardValue() saves it.
    bool setCardFieldText(const QString& cardId, const QString& fieldId, const QString& text);

    // =========================================================================
    // Fields of the cards (project_manager_card_fields.cpp)
    // =========================================================================

    /// @brief The fields of the cards of kind @p kind in the open book, in the order of the
    /// card: the book's own set (setCardFields()), else the fields of the kind; empty for a
    /// kind that is no kind of cards
    ///
    /// The list stays while the book keeps the set; a new set gives a new list.
    [[nodiscard]] const QList<CardField>& cardFields(const KindRef& kind) const;

    /// @brief Field @p fieldId of the cards of kind @p kind (cardFields()); nullptr when they
    /// have none
    [[nodiscard]] const CardField* cardField(const KindRef& kind, const QString& fieldId) const;

    /// @brief The field whose value stands beside the kind under the name of a card of kind
    /// @p kind (ElementKind::subtitleField()), while the book shows it somewhere; nullptr: none
    [[nodiscard]] const CardField* subtitleField(const KindRef& kind) const;

    /// @brief Every field of the cards of kind @p kind, as the window Card Fields changes them
    /// (card_fields::complete())
    [[nodiscard]] QList<BookCardField> cardFieldSet(const KindRef& kind) const;

    /// @brief Whether the book has fields of the cards of kind @p kind of its own, not those of
    /// the package
    [[nodiscard]] bool hasOwnCardFields(const KindRef& kind) const;

    /// @brief The ids of the fields that the cards of kind @p kind have values of, also of the
    /// fields that went: a new field of the writer does not take them
    /// (card_fields::newOwnId())
    [[nodiscard]] QStringList cardValueIds(const KindRef& kind) const;

    /// @brief Give the cards of kind @p kind the fields @p fields and save the .klh file
    /// (cardFieldsChanged())
    ///
    /// The fields of the package (an empty list, or the same fields shown in the same places)
    /// leave the book without a set of its own. A field of the writer that names a card gets
    /// its relation (ownRelation()), named after it; a new name of the field renames the
    /// relation. The values of the cards stay, also those of the fields that go; a value that
    /// goes from the list of a field of the writer stays on the cards that have it as its name
    /// (cardChanged()).
    /// @return false for a kind that is no kind of cards, or when the file cannot be written
    bool setCardFields(const KindRef& kind, const QList<BookCardField>& fields);

    /// @brief Make own field @p index of card @p cardId (ProjectElement::fields) a field of all
    /// the cards of its kind, and save the .klh file
    ///
    /// The field of the cards with its name (a text field) takes it, else a new field of the
    /// writer, shown on the card; each card of the kind gives it the value of its own field
    /// with that name, which goes, unless the card has a value there already.
    /// @return The id of the field of the cards; empty when the card has no such field or the
    ///         file cannot be written
    QString addFieldToKind(const QString& cardId, int index);

    // =========================================================================
    // Sources, Bookmarks and Quotes
    // =========================================================================

    /// @brief Give material @p elementId the bibliographic description @p source (empty: it is
    /// no source) and save the .klh file (sourcesChanged())
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element keeps its description then
    bool setSource(const QString& elementId, const SourceDescription& source);

    /// @brief Give material @p elementId the bookmarks @p bookmarks and save the .klh file
    /// @return false when the project has no such element or the file cannot be written
    bool setBookmarks(const QString& elementId, const QList<PageBookmark>& bookmarks);

    /// @brief Give material @p elementId the highlights @p highlights of its PDF file and save
    /// the .klh file
    /// @return false when the project has no such element or the file cannot be written
    bool setHighlights(const QString& elementId, const QList<PdfHighlight>& highlights);

    /// @brief Note page @p page (from 1; 0: none) as the page of the file of material
    /// @p elementId shown last and save the .klh file
    /// @return false for a page below 0, when the project has no such element or the file
    ///         cannot be written
    bool setLastPage(const QString& elementId, int page);

    /// @brief Give quote @p elementId its source and page @p quote and save the .klh file
    /// (sourcesChanged())
    /// @return false when the project has no such element or the file cannot be written
    bool setQuoteSource(const QString& elementId, const QuoteSource& quote);

    /// @brief The materials with a bibliographic description, in the order of the Workshop
    [[nodiscard]] QList<const ProjectElement*> sources() const;

    /// @brief The quotes of the Workshop whose source is material @p elementId, in its order
    [[nodiscard]] QList<const ProjectElement*> quotesOf(const QString& elementId) const;

    /// @brief How many links with elements of the book material @p elementId and the quotes
    /// from it have: the places of the text where it is used
    [[nodiscard]] int placesInText(const QString& elementId) const;

    /// @brief The style of the book's bibliography: its own (ProjectBook::bibliographyStyle),
    /// else the Settings' one (Bibliography::settingsStyle())
    [[nodiscard]] QString bibliographyStyle() const;

    /// @brief The book's own style of bibliography; empty: none, or no project
    [[nodiscard]] QString bookBibliographyStyle() const;

    /// @brief Give the book its own style of bibliography (empty: the Settings' one) and save
    /// the .klh file (sourcesChanged())
    /// @return false when no project is open, it is read-only or the file cannot be written
    bool setBookBibliographyStyle(const QString& style);

    /// @brief The language of the text of the book ("pl"); empty without a project
    [[nodiscard]] QString bookLanguage() const;

    /// @brief Give the book the ISBN and the publisher of its e-book (ProjectBook::isbn,
    /// ProjectBook::publisher; empty: none) and save the .klh file
    /// @param bookId The book of a series; empty: the current book
    /// @return false when no project is open, it has no such book, it is read-only or the
    ///         file cannot be written
    bool setBookPublication(const QString& isbn, const QString& publisher,
                            const QString& bookId = QString());

    // =========================================================================
    // Paragraph Styles of the Books
    // =========================================================================

    /// @brief The project's own paragraph styles and the styles of its type it changes
    ///        (BookProject::paragraphStyles); none without a project
    [[nodiscard]] QList<BookParagraphStyle> paragraphStyles() const;

    /// @brief Give the project these paragraph styles and save its .klh file; the editors show
    ///        them at once (paragraphStylesChanged())
    /// @return false without a project, in a book open read-only, or when the file cannot be
    ///         saved (the styles stay as they were)
    bool setParagraphStyles(const QList<BookParagraphStyle>& styles);

    // =========================================================================
    // Sets of List Formats and Own Fields
    // =========================================================================

    /// @brief The writer's own sets of list formats of the project (BookProject::listSets);
    ///        none without a project
    [[nodiscard]] QList<BookListSet> listSets() const;

    /// @brief Give the project these sets of list formats and save its .klh file
    ///        (listSetsChanged())
    /// @return false without a project, in a book open read-only, or when the file cannot be
    ///         saved (the sets stay as they were)
    bool setListSets(const QList<BookListSet>& sets);

    /// @brief The writer's own fields of a book (ProjectBook::customFields)
    /// @param bookId The book of a series; empty: the current book
    [[nodiscard]] QList<BookCustomField> bookCustomFields(const QString& bookId = QString()) const;

    /// @brief The writer's own fields of all the volumes (BookProject::seriesFields)
    [[nodiscard]] QList<BookCustomField> seriesCustomFields() const;

    /// @brief The values a book gives the fields of the series (ProjectBook::seriesFieldValues)
    /// @param bookId The book of a series; empty: the current book
    [[nodiscard]] QMap<QString, QString> seriesFieldValues(const QString& bookId = QString()) const;

    /// @brief Give a book its own fields and the values of the fields of the series, the
    ///        series its fields, and save the .klh file (customFieldsChanged())
    /// @param bookId The book of a series; empty: the current book
    /// @return false without a project, without such a book, in a book open read-only, or
    ///         when the file cannot be saved (the fields stay as they were)
    bool setCustomFields(const QList<BookCustomField>& bookFields,
                         const QList<BookCustomField>& seriesFields,
                         const QMap<QString, QString>& seriesValues,
                         const QString& bookId = QString());

    // =========================================================================
    // Dictionary of the Book
    // =========================================================================

    /// @brief The dictionary of the open book: the names of the book with their forms, the
    ///        author's spelling rules and the words right only in this book (book_dictionary.h);
    ///        empty without a book
    [[nodiscard]] const BookDictionary& bookDictionary() const;

    /// @brief Change the dictionary of the book with @p change and save it in the book's
    ///        folder (bookDictionaryPath()); the editors check with it at once
    ///        (bookDictionaryChanged())
    /// @return false without a book, in a book open read-only, when the file of the dictionary
    ///         could not be read when the book opened (it is not written over), or when it
    ///         cannot be written; the dictionary stays as it was then
    bool changeBookDictionary(const std::function<void(BookDictionary&)>& change);

    /// @brief The file of the dictionary of the open book (BookDictionary::fileName() in its
    ///        folder); empty without a book
    [[nodiscard]] QString bookDictionaryPath() const;

    /// @brief Which card a name at a place of a text of the book is: the names of the cards
    ///        in the book's dictionary in all their forms, as it has them now (made the first
    ///        time it is asked after a change of the dictionary)
    [[nodiscard]] const CardNameIndex& cardNames() const;

    /// @brief Materials linked with @p link, an element or a section of the book
    /// (BookProject::sectionLink()), in the order of the Workshop
    [[nodiscard]] QList<const ProjectElement*> materialsLinkedTo(const QString& link) const;

    /// @brief The cards of characters, locations and items linked with @p link, an element of
    /// the book, in the order of the Workshop (their relations with other cards left out)
    QList<const ProjectElement*> cardsLinkedTo(const QString& link) const;

    /// @brief Names of the writer's own fields of the elements of the project, each once and
    /// sorted, for the names of new fields
    [[nodiscard]] QStringList fieldNames() const;

    /// @brief Words of a text element under the rules of the settings (wordCountRules()):
    /// of its text in the editor while its changes are not saved (setEditorWords()), else of
    /// the text of its chapter file; new rules count at once, without reading the file again
    [[nodiscard]] int wordCount(const QString& elementId) const;

    /// @brief Words of the text of a text element in its editor, with changes that are not
    /// saved: the counts of the book show them until the text is saved or its changes are
    /// discarded
    void setEditorWords(const QString& elementId, const WordTally& words);

    /// @brief Words and statuses of the text elements of @p elements and of their groups
    [[nodiscard]] TextStatistics statisticsOf(const QList<ProjectElement>& elements) const;

    // =========================================================================
    // Text of Chapters
    // =========================================================================

    /// @brief Read the text (KML) of a text element from its chapter file
    /// @return The text; empty when the element or its file cannot be read
    QString loadChapterContent(const QString& elementId);

    /// @brief Keep @p kml as the unsaved text of a text element
    void setChapterContent(const QString& elementId, const QString& kml);

    /// @brief The ids of the text elements of the project, each with its file: the texts of
    ///        the books in reading order with their files outside the text, then the texts
    ///        of the Workshop
    [[nodiscard]] QStringList textElementIds() const;

    /// @brief The text (KML) of a text element as the program has it: the unsaved text kept
    ///        with setChapterContent(), else the text of its chapter file; it keeps nothing
    /// @return Empty when the element is not a text element or its file cannot be read
    [[nodiscard]] QString chapterText(const QString& elementId) const;

    /// @brief The text (KML) of the chapter file of a text element, whatever unsaved text it
    ///        has (setChapterContent())
    /// @return Empty when the element is not a text element or its file cannot be read
    [[nodiscard]] QString savedChapterText(const QString& elementId) const;

    /// @brief Whether a text element has a text not saved yet (setChapterContent()), which
    ///        the book saves with the rest (saveAllDirty(), getDirtyElements())
    [[nodiscard]] bool hasUnsavedText(const QString& elementId) const;

    /// @brief Forget the unsaved text of a text element, and the points of its template
    ///        waiting for it (setPublishingPoints()); it is read from its file again
    void discardChapterContent(const QString& elementId);

    /// @brief Write the unsaved text of a text element to its chapter file, and the points of
    ///        its template waiting for it (setPublishingPoints()) to the .klh file
    ///
    /// The text written is kept as a version of the file too (VersionOrigin::Save), when the
    /// settings editor.versions.enabled and editor.versions.onSave say so and no version kept
    /// on saving is newer than editor.versions.onSaveMinutes; keepVersion() says when it is
    /// not kept.
    /// @return true when it is written or there is nothing to write
    bool saveChapterContent(const QString& elementId);

    /// @brief Write the title, the status and the notes of a text element to its chapter file
    /// when the file has others, keeping its text
    ///
    /// A book made before Kalahari wrote them to the files has others there; the file that
    /// stays when the element leaves the book takes the element's own.
    /// @return true when they are written, the file has them or the element has no file
    bool saveChapterDetails(const QString& elementId);

    // =========================================================================
    // Versions of the Texts
    // =========================================================================

    /// @brief What keepVersion() did
    enum class VersionKept {
        Added,   ///< A new version has the text
        Same,    ///< The newest version has the text already, so there is no new one
        NoText,  ///< The text has no characters other than whitespace: no version
        Failed   ///< No version: the book is read-only, the element has no text file in the
                 ///< folder of the book, or the version cannot be written
    };

    /// @brief The versions of the text of element @p elementId: those of its file
    /// @return nullopt when the element is not a text element whose file is in the folder of
    ///         the book
    [[nodiscard]] std::optional<ChapterVersions> versionsOf(const QString& elementId) const;

    /// @brief Keep @p kml, the text of element @p elementId, as a version of its file
    ///
    /// The writer's own version (VersionOrigin::Manual) is always kept. A version that the
    /// program keeps by itself is not kept when the text has no characters other than
    /// whitespace (NoText) or when the newest version has the same text (Same); after a new
    /// one, the oldest of them beyond the setting editor.versions.keepAutomatic go.
    /// @param about Why it is kept and what is said about it (ChapterVersions::add())
    /// @param version Gets the version that has the text: the new one, or the newest one when
    ///        it has the same text; may be nullptr
    VersionKept keepVersion(const QString& elementId, const QString& kml,
                            const ChapterVersion& about, ChapterVersion* version = nullptr);

    /// @brief Give the version of the text of element @p elementId kept in .kml file
    /// @p versionFile the writer's description @p name (empty: none)
    /// @return false when the book is read-only, there is no such version or it cannot be
    ///         written (ChapterVersions::rename())
    bool renameVersion(const QString& elementId, const QString& versionFile, const QString& name);

    /// @brief Delete the version of the text of element @p elementId kept in .kml file
    /// @p versionFile
    /// @return false when the book is read-only, there is no such version or the list of the
    ///         versions cannot be written (ChapterVersions::remove())
    bool removeVersion(const QString& elementId, const QString& versionFile);

    /// @brief Number of the versions of all the texts of the book, which its archive takes
    /// (ChapterVersions::countAll()); 0 without a book
    [[nodiscard]] int versionCount() const;

    /// @brief Folders of the versions of @p files (absolute paths of files of the book, as
    /// filesOf() gives them) that are on the disk, so that they go with the files
    [[nodiscard]] QStringList versionFoldersOf(const QStringList& files) const;

    /// @brief Delete the versions of @p files, which are deleted (absolute paths of files of
    /// the book): to the Trash of the system when @p trash, as the files went, else for good
    /// (ChapterVersions::removeFolder())
    /// @return The folders of the versions that stay on the disk
    QStringList deleteVersionsOf(const QStringList& files, bool trash);

    /// @brief Get all dirty elements
    /// @return IDs of the text elements whose text is not saved, or whose points ticked off
    ///         wait for it (setPublishingPoints())
    [[nodiscard]] std::vector<QString> getDirtyElements() const;

    /// @brief Save all dirty elements
    /// @return true if all saved successfully
    bool saveAllDirty();

    /// @brief Get the text elements of the current book whose status is not "final"
    /// @return Pairs (element ID, status), in the reading order of the book
    [[nodiscard]] std::vector<std::pair<QString, QString>> getIncompleteElements() const;

    /// @brief Get the text elements of the current book by status
    /// @return Map of status -> count
    [[nodiscard]] std::map<QString, int> getStatusStatistics() const;

    // =========================================================================
    // Archive Operations
    // =========================================================================

    /// @brief The backups of the database of the open project, newest first: those where
    /// the Folders page of the Settings keeps them, and those that stayed in the project's own
    /// .backups folder before a common folder was chosen
    [[nodiscard]] QStringList databaseBackups() const;

    /// @brief Write the open project to a .klh.zip archive
    ///
    /// The archive has the files of the project's folder, with "/" in their names, so that it
    /// opens on every system. The database is brought up to date first, so its log files stay
    /// out (a log that cannot be written to the database goes with it), and so does the lock
    /// of the open project, which serves the project only here. The backups of the database
    /// go only when @p withBackups says so, to the .backups folder of the archive, wherever
    /// they are kept (databaseBackups()). The versions of the texts (ChapterVersions, the
    /// folder versions/) go unless @p withVersions says no.
    /// @param outputPath Path of the .klh.zip file
    /// @param progressCallback Optional callback for progress (0-100)
    /// @param problem Gets what went wrong; may be nullptr
    /// @param withBackups Whether the backups of the database go to the archive
    /// @param withVersions Whether the versions of the texts go to the archive
    /// @return true if the archive was written
    bool exportArchive(const QString& outputPath,
                       const std::function<void(int)>& progressCallback = nullptr,
                       ArchiveProblem* problem = nullptr, bool withBackups = false,
                       bool withVersions = true);

    /// @brief Read the project of a .klh.zip archive without unpacking it: its .klh file, the
    /// one unpackArchive() finds at the top of the project
    /// @param archivePath Path of the .klh.zip file
    /// @param problem Gets what went wrong, e.g. that the book of the archive is of a newer
    /// format, saved by a newer version of Kalahari; may be nullptr
    /// @param backups Gets the number of the backups of the database in the archive; may be
    /// nullptr
    /// @return The project, or nullopt when the archive or its .klh file cannot be read
    static std::optional<BookProject> readArchive(const QString& archivePath,
                                                  ArchiveProblem* problem = nullptr,
                                                  int* backups = nullptr);

    /// @brief Unpack the cards of the packages of the book of a .klh.zip archive (its folder
    /// types/) to folder @p targetDir, as the folder of the book has them
    ///
    /// The book of the archive is shown before it is imported with these cards where the
    /// program does not have its packages (PackageCards::read()). An archive of an earlier
    /// version has none. Entries that would land outside @p targetDir are skipped.
    /// @return false when the archive cannot be read or a file cannot be written
    static bool unpackArchiveCards(const QString& archivePath, const QString& targetDir);

    /// @brief Unpack a .klh.zip archive to a new folder, without opening the project in it
    ///
    /// The project goes to targetDir/<archiveProjectName()>, which must not exist yet. Entries
    /// that would land outside that folder are skipped, and so are the lock and the database's
    /// shared memory file that archives of earlier versions have. When the project cannot be
    /// unpacked or its .klh file cannot be read, the new folder is removed. The backups of the
    /// database in the archive keep their times and go where the Folders page of the Settings
    /// keeps the backups of the project.
    /// @param archivePath Path of the .klh.zip file
    /// @param targetDir Folder in which the project's folder is made
    /// @param progressCallback Optional callback for progress (0-100)
    /// @param problem Gets what went wrong; may be nullptr
    /// @return Path of the .klh file of the unpacked project; empty when it was not unpacked
    static QString unpackArchive(const QString& archivePath,
                                 const QString& targetDir,
                                 const std::function<void(int)>& progressCallback = nullptr,
                                 ArchiveProblem* problem = nullptr);

    /// @brief Unpack a .klh.zip archive to a new folder and open the project in it
    ///
    /// The project is unpacked as unpackArchive() does it. When it cannot be opened, the new
    /// folder is removed.
    /// @param archivePath Path of the .klh.zip file
    /// @param targetDir Folder in which the project's folder is made
    /// @param progressCallback Optional callback for progress (0-100)
    /// @param problem Gets what went wrong; may be nullptr
    /// @return true if the project was unpacked and opened
    bool importArchive(const QString& archivePath,
                       const QString& targetDir,
                       const std::function<void(int)>& progressCallback = nullptr,
                       ArchiveProblem* problem = nullptr);

    /// @brief Name of the folder that unpackArchive() makes for @p archivePath: the archive's
    /// name without ".klh.zip"
    static QString archiveProjectName(const QString& archivePath);

    /// @brief Extension of the archives of books
    static constexpr const char* ARCHIVE_EXTENSION = ".klh.zip";

    /// @brief Name of the archive of book @p title: the title, without the characters that file
    /// systems do not allow, and ".klh.zip"
    static QString archiveFileName(const QString& title);

signals:
    /// @brief Emitted when a project is successfully opened
    /// @param projectPath Absolute path to the project folder
    void projectOpened(const QString& projectPath);

    /// @brief Emitted when a project is about to close, while its database is still open
    ///
    /// Services holding the project database detach from it here.
    void projectAboutToClose();

    /// @brief Emitted when a project is closed
    void projectClosed();

    /// @brief Emitted when work mode changes
    /// @param mode New work mode
    void workModeChanged(WorkMode mode);

    /// @brief Emitted when dirty state changes
    /// @param dirty true if project has unsaved changes
    void dirtyStateChanged(bool dirty);

    /// @brief The .klh file was saved after a change of the project: its elements, their
    /// order, titles, states or details may be other than before (saveManifest())
    void projectChanged();

    /// @brief Another book of the series became the current book (setCurrentBook(),
    /// removeBook())
    void currentBookChanged();

    /// @brief Emitted when the links of elements change (ProjectElement::links): set, added
    /// with a material, taken out with an element, or following the paragraphs of a text that
    /// was saved
    void linksChanged();
    /// @brief The paragraph styles of the project changed (setParagraphStyles())
    void paragraphStylesChanged();
    /// @brief The writer's own sets of list formats changed (setListSets())
    void listSetsChanged();
    /// @brief The writer's own fields of a book or of the series changed (setCustomFields())
    void customFieldsChanged();
    /// @brief The labels and the numbering of the book's captions changed (setBookCaptions())
    void bookCaptionsChanged();

    /// @brief The numbering of the book's notes changed (setBookFootnotes())
    void bookFootnotesChanged();
    /// @brief The book's set of texts for publishers changed (setPublishingSet())
    void publishingSetChanged();
    /// @brief The parts of the cover of the current book changed (setCoverParts())
    void coverPartsChanged();
    /// @brief The settings of spread @p elementId changed (setSpread())
    void spreadChanged(const QString& elementId);
    /// @brief The text of text @p elementId for publishers changed in its editor, or its
    ///        changes not saved were dropped (setEditorText(), discardChapterContent())
    void publishingTextChanged(const QString& elementId);
    /// @brief A bibliographic description, the source of a quote or the style of the book's
    /// bibliography changed (setSource(), setQuoteSource(), setBookBibliographyStyle())
    void sourcesChanged();

    /// @brief Element @p elementId got another title (renameElement())
    void elementRenamed(const QString& elementId);

    /// @brief Card @p elementId of the Workshop was added (addElement()): the book's dictionary
    /// can get its name (card_names.h)
    void cardAdded(const QString& elementId);

    /// @brief What card @p elementId has beside its text changed: its short description
    /// (setDescription()), the values of its fields, its color or its portraits (setCard(), or
    /// a picture of a portrait deleted)
    void cardChanged(const QString& elementId);

    /// @brief The fields of the cards of kind @p kind ("kalahari.base:character") changed
    /// (setCardFields(), addFieldToKind()): what they show, in what order, and where
    void cardFieldsChanged(const QString& kind);

    /// @brief The dictionary of the book changed (changeBookDictionary()), or another book with
    ///        its own dictionary opened
    void bookDictionaryChanged();

    /// @brief The versions of the text of element @p elementId changed: one was kept (and the
    /// oldest that the program kept by itself may have gone), renamed or deleted
    void versionsChanged(const QString& elementId);

private:
    /// @brief What the program keeps of a text element while it works, outside the .klh file
    struct ElementState {
        QString content;       ///< Text (KML) read from the file or set by the editor
        bool loaded = false;   ///< content holds the text
        bool dirty = false;    ///< content is not saved
        WordTally words;       ///< Words of the text of the chapter file
        QList<KmlScene> scenes;  ///< Scenes of the text of the chapter file, with their words
        /// Words of the text in its editor, with changes that are not saved
        std::optional<WordTally> editorWords;
        QString notes;         ///< Notes of the chapter file
        /// The points ticked off of a text for publishers while its text had changes not
        /// saved: saved and dropped with them (setPublishingPoints())
        std::optional<QStringList> waitingPoints;
        /// The text (KML) of a text for publishers in its editor, with changes not saved
        /// (setEditorText())
        std::optional<QString> editorText;
    };

    /// @brief Set work mode and emit signal
    /// @param mode New work mode
    void setWorkMode(WorkMode mode);

    /// @brief Fail the opening of a book (openProject()) with @p failure: its problems,
    /// @p found, go to the log and to @p problems
    /// @return false
    bool openingFailed(OpenFailure failure, const QStringList& found, QStringList* problems);

    /// @brief Open the database of the book in @p projectDir; of a book open read-only
    /// (@p readOnly), a copy of it
    /// @return false when that fails: nothing of the database stays, the lock of the book is
    /// released and @p problem says why
    bool openDatabase(const QString& projectDir, bool readOnly, QString& problem);

    /// @brief Gives the materials of the one kind of earlier versions (MaterialKinds::
    /// OLD_MATERIAL) the kinds of their sources, and saves the book
    ///
    /// A material with a file or an address gets the kind they give (MaterialKinds::ofSource());
    /// one with neither becomes a working note, whose text is its description. The kinds that
    /// a book of its own type takes get the kinds of materials and the working notes in place
    /// of the old kind. A book that cannot be saved stays as it was.
    void convertOldMaterials();

    /// @brief Give the materials of the old kind in the Workshop the kinds of their sources,
    /// or make them working notes (convertOldMaterials()); the files of the notes go to
    /// @p noteFiles
    /// @return How many materials got the kinds of their sources
    int convertOldMaterialElements(QStringList& noteFiles);

    /// @brief Read the word counts and notes of the text elements from their chapter files
    void loadElementStates();

    /// @brief Read the word counts and notes of the text elements that have none yet, as a
    /// book joined as a volume brings them (loadElementStates())
    void loadNewElementStates();

    /// @brief State of text element @p elementId; nullptr when it is not one
    ElementState* stateOf(const QString& elementId);

    /// @brief The links that name paragraphs of text element @p elementId follow them after
    /// its text is saved: a paragraph that moved, found by its excerpt
    /// (LinkRoles::paragraphOf()), gives the link its new number, and the excerpt is the
    /// beginning of the paragraph as it is now
    void followLinkedParagraphs(const QString& elementId);

    /// @brief Change the details of element @p elementId with @p change (its description, fields,
    /// links or turn) and save the .klh file; @p what names the change in the log
    /// @return false when the project has no such element or the file cannot be written; the
    ///         element stays as it was then
    bool changeDetails(const char* what, const QString& elementId,
                       const std::function<void(ProjectElement&)>& change);

    /// @brief Element @p elementId of kind @p kind was added: cardAdded() for a card
    void sayIfCard(const KindRef& kind, const QString& elementId);

    /// @brief The names of the book's dictionary of the removed elements @p removedIds lose
    /// their cards (removeElement())
    void releaseCardNames(const QSet<QString>& removedIds);

    /// @brief The links of @p links that element @p elementId keeps (setLinks()): only to what
    /// the project has, not to the element itself, each once (the first); between two cards
    /// each relation once
    [[nodiscard]] QList<ElementLink> linksToKeep(const QString& elementId,
                                                 const QList<ElementLink>& links) const;

    /// @brief Change the open project with @p change and save the .klh file; @p what names the
    /// change in the log
    /// @return false when no project is open, the book is open read-only or the file cannot be
    ///         written; the project stays as it was then
    bool changeProject(const char* what, const std::function<void(BookProject&)>& change);

    /// @brief Give new project @p project the fields of the cards that the Settings give new
    /// books (card_fields::defaults()), with the relations of the fields of the writer that
    /// name cards
    static void giveDefaultCardFields(BookProject& project);

    /// @brief Cards @p cardIds tell of a change of their relations (cardChanged()), and the
    /// links changed (linksChanged())
    void relationsChanged(const QStringList& cardIds);

    /// @brief Words of text element @p elementId under @p rules, as wordCount() gives them
    [[nodiscard]] int wordsUnder(const QString& elementId, const WordCountRules& rules) const;

    /// @brief The KML of text element @p elementId: the text kept with its changes
    /// (setChapterContent()), else that of its chapter file; none for another element and an
    /// unreadable file
    [[nodiscard]] std::optional<QString> textKmlOf(const QString& elementId) const;

    /// @brief Write the title, status and notes of @p element to its chapter file, and
    /// @p kml when given; the file keeps its other data
    bool writeChapterFile(const ProjectElement& element, const std::optional<QString>& kml);

    /// @brief The list of elements that @p place names (a part of the current book or a group)
    /// when @p element can go into it at the place's index; none, with the reason in the log,
    /// when the project has an id of @p element already, the group is not there or the index
    /// is out of the list (insertElement())
    QList<ProjectElement>* insertionListOf(const ProjectElement& element,
                                           const ElementPlace& place);

    /// @brief Write the chapter file of @p element put back with @p kml (insertElement());
    /// false, with the reason in the log, when its file is there already or cannot be written
    bool writeReturnedFile(const ProjectElement& element, const std::optional<QString>& kml);

    /// @brief The list a new text in the plan of @p kind goes into at @p at (of @p place, which
    ///        the kind may have a list of its own in), when it can be at its index there; none,
    ///        with the reason in the log, otherwise (addPlannedText())
    QList<ProjectElement>* plannedTextList(const KindRef& kind, BookPlace place,
                                           const ElementPlace& at);

    /// @brief Keep @p kml, the text of element @p elementId just saved, as a version
    /// (VersionOrigin::Save) when the settings say so (saveChapterContent())
    void keepVersionOnSave(const QString& elementId, const QString& kml);

    /// @brief Folders of the files of unassignedFiles(): of each book and of the Workshop, as
    /// absolute paths
    [[nodiscard]] QStringList unassignedFolders() const;

    /// @brief Absolute paths of the files of unassignedFiles()
    [[nodiscard]] QStringList unassignedPaths() const;

    /// @brief The .klh file of a new project in @p projectDir, named after @p title
    static QString manifestPathOf(const QString& projectDir, const QString& title);

    /// @brief The folder of the project of book @p bookId taken out of the series
    /// (takeOutBook()): its title in @p parentDir, or @p parentDir itself
    /// @return The folder; empty, with what is wrong in @p problems, when the series has no
    ///         such book or the folder exists and is not empty
    [[nodiscard]] QString takeOutFolder(const QString& bookId, const QString& parentDir,
                                        bool createSubfolder, QStringList& problems) const;

    /// @brief Write the project of book @p bookId taken out of the series (takeOutBook()) to
    /// the folder @p projectDir, which can hold a new project
    /// @return The path of its .klh file; empty, with what failed in @p problems, when a file
    ///         cannot be written
    QString writeTakenOut(const QString& bookId, const QString& projectDir,
                          QStringList& problems);

    /// @brief Join @p book, read from the folder @p bookDir, to the open project as @p request
    /// says (joinBook()); what was written is removed when a file cannot be written
    /// @return The id of the volume; empty, with what failed in @p problems, when it cannot
    QString writeJoined(const BookProject& book, const QString& bookDir,
                        const JoinRequest& request, QStringList& problems);

    /// @brief The book dictionary of the book in folder @p bookDir joins that of the open
    /// project, the names of its cards of @p cards naming the project's cards
    void joinDictionaryOf(const QString& bookDir, const QHash<QString, QString>& cards);

    /// @brief The goals of the book in folder @p bookDir become those of book @p bookId of the
    /// open project
    void joinGoalsOf(const QString& bookDir, const QString& bookId);

    /// @brief Remove the files @p written of a book that could not join, and the folders they
    /// leave empty; the folder of the volume @p folder goes whole
    void removeJoined(const QStringList& written, const QString& folder) const;

    /// @brief Remove what was made of a new project that cannot be created: its folder goes
    /// back to how it was, empty when it existed (@p folderExisted), else it is removed
    static void removeNewProject(const QString& projectDir, bool folderExisted);

    /// @brief Whether the open book is read-only, so that @p what does not change it; the log
    /// says so
    bool refusesChange(const char* what) const;

    /// @brief @p bookId, or empty when it names the book of element @p elementId: the book of
    /// a move to another book of a series (moveElementTo())
    [[nodiscard]] QString otherBookThan(const QString& elementId, const QString& bookId) const;

    /// @brief The first folder of book2, book3... that no book of the project has and that is
    /// not on the disk, for a new book of a series
    [[nodiscard]] QString freeBookFolder() const;

    /// @brief The volume new material @p element is for: the current book of a series for a
    /// material of the cover or a text for publishers (VolumeMaterials), else none
    [[nodiscard]] QString volumeOfNew(const ProjectElement& element) const;

    /// @brief Give book @p book of the project the set @p set and save the .klh file
    /// (publishingSetChanged()); false when the file cannot be written
    bool setPublishingSetOf(ProjectBook& book, const PublishingSet& set);

    /// @brief Give new book @p book the elements it starts with (addBook()): the pages of the
    /// front and back sections of @p source when @p pages, then its first chapter
    /// @param written Gets the absolute paths of the files written
    /// @return false when a file cannot be written
    bool addStartingElements(ProjectBook& book, const ProjectBook& source, bool pages,
                             QStringList& written) const;

    /// @brief Give new book @p book copies of the text elements of section @p place of
    /// @p source (addBook())
    bool copyPages(ProjectBook& book, const ProjectBook& source, BookPlace place,
                   QStringList& written) const;

    /// @brief Kinds of the elements the main section of a new book starts with: those of the
    /// type, or in a project without a type the kind of the first text of @p source
    [[nodiscard]] QList<KindRef> firstKinds(const ProjectBook& source) const;

    /// @brief A new text element of @p kind titled @p title for book @p book, with its chapter
    /// file of text @p kml written in the folder of the book
    /// @param written Gets the absolute path of the file
    /// @return The element; nullopt when the file cannot be written
    std::optional<ProjectElement> newTextIn(const ProjectBook& book, const KindRef& kind,
                                            const QString& title, const QString& kml,
                                            QStringList& written) const;

    /// @brief A free chapter file for a new element of kind @p kindId in folder @p folder,
    /// relative to the project (newChapterFile())
    [[nodiscard]] QString newChapterFileIn(const QString& folder, const QString& kindId) const;

    /// @brief Text element @p elementId of a book (not of the Workshop); nullptr: none
    [[nodiscard]] const ProjectElement* bookTextOf(const QString& elementId) const;

    /// @brief Whether @p what can write the chapter file of text @p element: the book is not
    /// read-only and the text has no changes its file does not have; the log says why not
    [[nodiscard]] bool canWriteText(const char* what, const ProjectElement& element) const;

    /// @brief Write @p kml to the chapter file of text @p element, and keep it as the text
    /// loaded
    bool writeText(const ProjectElement& element, const QString& kml);

    /// @brief List that a new element of @p kind goes to: @p place of the book, or group
    /// @p groupId; nullptr, with the reason in the log, when the kind cannot be there
    QList<ProjectElement>* listForNew(const KindRef& kind, BookPlace place,
                                      const QString& groupId);

    /// @brief The place of a new element of @p kind: index @p index of @p place of the book or
    /// of group @p groupId, which the writer chose, or, with a negative index, the place of its
    /// kind there (newPlaceOf())
    [[nodiscard]] ElementPlace placeOfNew(const KindRef& kind, BookPlace place,
                                          const QString& groupId, qsizetype index) const;

    /// @brief A new element of @p kind for addElement(), with its file written: the chapter file
    /// of a text (@p text, else the template of its kind), the new file of a window of a module;
    /// none, with the reason in the log, when its file cannot be written
    std::optional<ProjectElement> newElementOf(const KindRef& kind, const QString& title,
                                               BookPlace place, const std::optional<QString>& text,
                                               const QString& status);

    /// @brief Put new element @p element at @p at of @p place, with the elements @p takeInside
    /// inside it in their order, for addElement()
    void insertTaking(const ProjectElement& element, BookPlace place, const ElementPlace& at,
                      const QStringList& takeInside);

    /// @brief Add an element of @p kind to the Workshop, as addElement() does with @p text; a
    /// book without the kind among its kinds takes it, saved with the new element
    /// @return The id of the new element; empty when it cannot be added, and the book stays as
    /// it was
    QString addToWorkshop(const KindRef& kind, const QString& title,
                          const std::optional<QString>& text);

    /// @brief Write the chapter file of new element @p element from file @p sourcePath of type
    /// @p type, for addFile(): the lines of a text file as paragraphs, or a copy of a chapter
    /// with its notes and its status
    bool writeAddedFile(ProjectElement& element, const QString& sourcePath,
                        StandaloneFile::Type type);

    // =========================================================================
    // Member Variables
    // =========================================================================

    WorkMode m_workMode = WorkMode::NoDocument;    ///< Current work mode
    std::unique_ptr<BookProject> m_project;        ///< Open project
    QString m_currentBook;                         ///< Id of book(); empty: the first book
    QHash<QString, ElementState> m_elementStates;  ///< Text element id -> its state
    std::filesystem::path m_projectPath;           ///< Project root folder path
    std::filesystem::path m_manifestPath;          ///< Path to .klh manifest file
    bool m_isDirty = false;                        ///< The .klh file has unsaved changes
    OpenFailure m_lastOpenFailure = OpenFailure::None;  ///< Of the last openProject()

    QStringList m_missingPackages;                ///< Of the open book: it is read-only
    QHash<QString, PackageCard> m_packageCards;   ///< Cards of the open book, by package id
    BookDictionary m_bookDictionary;              ///< Of the open book
    mutable std::optional<CardNameIndex> m_cardNames;  ///< cardNames() of m_bookDictionary

    /// @brief The fields of the cards of a kind, computed from the set they were computed from
    struct ShownCardFields {
        const ElementKind* kind = nullptr;  ///< The kind of the package
        QList<BookCardField> set;           ///< The set of the book; empty: none
        QList<CardField> fields;            ///< card_fields::effective()
    };
    mutable std::map<QString, ShownCardFields> m_cardFields;  ///< cardFields(), by the kind
    bool m_bookDictionaryRead = false;            ///< Its file was read (or there is none)

    // OpenSpec #00041: SQLite Project Database. A book open read-only has no lock and no
    // backups, and its database is a copy in a temporary folder: nothing is written into its
    // folder (the temporary folder goes after the database, which is declared after it)
    std::unique_ptr<ProjectLock> m_projectLock;      ///< Project lock (prevents multiple instances)
    std::unique_ptr<QTemporaryDir> m_databaseCopy;   ///< Of a book open read-only: its database
    std::unique_ptr<ProjectDatabase> m_database;     ///< SQLite database for metadata
    std::unique_ptr<BackupManager> m_backupManager;  ///< Database backup manager

public:
    /// @brief Get project database (OpenSpec #00041)
    /// @return Pointer to database, nullptr if no project open
    ProjectDatabase* getDatabase() { return m_database.get(); }
    /// @copydoc getDatabase()
    [[nodiscard]] const ProjectDatabase* getDatabase() const { return m_database.get(); }
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_PROJECT_MANAGER_H
