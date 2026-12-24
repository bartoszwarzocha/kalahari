// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file import_book_dialog.h
/// @brief File > Import > DOCX, Markdown, Plain Text and Scrivener Project: the files, the place
/// in the book, the texts they become and how, and the progress and the result of the import in
/// one window

#ifndef KALAHARI_GUI_DIALOGS_IMPORT_BOOK_DIALOG_H
#define KALAHARI_GUI_DIALOGS_IMPORT_BOOK_DIALOG_H

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/editor/book_import.h"
#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/archive_dialogs.h"
#include "kalahari/gui/widgets/element_place_picker.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <array>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QEvent;
class QGridLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QShowEvent;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace kalahari {
namespace gui {
namespace dialogs {

class RowList;

/// @brief Import of Word documents (DOCX), Markdown, plain text and projects of Scrivener into
///        a book
///
/// The command of the menu opens the window of its format at once; Add... on the tab of the
/// files chooses the files of the format (of a project of Scrivener: Choose..., the project),
/// and the window shows what is in them and the texts they become. The options are on tabs as
/// high as the highest, so the window keeps its size: the files, the place in the book, the
/// division into texts (the list of the texts, their titles and kinds), the styles, the
/// cleanups of the text, and the annotations and the images (of a project of Scrivener: its
/// notes and its research). The progress and the result show
/// under the tabs, with Show in Navigator, Open First Text and Undo Import. The window keeps
/// its choices in the settings (import.*), each format its own, for the next import.
class ImportBookDialog : public ArchiveDialog {
    Q_OBJECT

   public:
    /// @brief Where the texts go
    enum class Target {
        Book,        ///< The open book, at the place chosen in its list
        NewBook,     ///< A new book
        OtherFiles,  ///< The open book's group Other Files, outside its text
    };

    /// @brief A book type of a new book
    struct BookType {
        QString id;    ///< Its package
        QString name;  ///< Its name in the program's language
    };

    /// @brief What the window says about the open book
    struct Book {
        QString title;                     ///< Its title; empty: no book is open
        QString language;                  ///< Its language code
        QList<PickerSection> sections;     ///< Its parts, for the list of the place
        core::ElementPlace place;          ///< The place the texts go to at first
        ImportKinds kinds;                 ///< The kinds of its texts
        editor::ParagraphStyleSet styles;  ///< Its paragraph styles
        bool readOnly = false;             ///< It cannot be changed: only a new book
    };

    /// @brief A new book
    struct NewBook {
        QString title;     ///< Its title
        QString author;    ///< Its author
        QString language;  ///< Its language code
        QString typeId;    ///< Its book type
        QString folder;    ///< The folder its folder is made in
    };

    /// @brief The choices of the window
    struct Choice {
        ImportFormat format = ImportFormat::Docx;  ///< The format of the files
        QStringList files;  ///< In the order of the texts
        ImportReading reading;         ///< How the files are read
        Target target = Target::Book;  ///< Where the texts go
        core::ElementPlace place;  ///< Target::Book
        NewBook newBook;           ///< Target::NewBook
        bool wholeFiles = false;   ///< Each file one text
        editor::SplitOptions split;      ///< How a file is divided into texts, unless wholeFiles
        editor::ImportKmlOptions kml;    ///< How the texts are written, without the sources of
                                         ///< the images and the mapping of the styles
        QHash<QString, QString> styles;  ///< The book's style of each style of the files, by
                                         ///< its name; NEW_STYLE_PREFIX: a new style of the
                                         ///< book; empty: suggestedBookStyle()
        ImportDetails details;  ///< What of a project of Scrivener goes with its texts
        bool research = true;   ///< The research of a project to the Workshop
    };

    /// @brief What the import added, as the window says it and Undo Import takes it out
    struct Outcome {
        int texts = 0;            ///< The texts it added
        int parts = 0;            ///< The parts it added
        int images = 0;           ///< The image files it wrote
        int styles = 0;           ///< The new styles of the book
        int versions = 0;         ///< The versions of the texts (snapshots of Scrivener)
        int materials = 0;        ///< The materials it added to the Workshop
        int lostMaterials = 0;    ///< The materials it could not add
        QString firstText;        ///< The element of its first text; empty: none
        QString bookFile;         ///< Of a new book: its .klh file
        bool bookOpened = false;  ///< The new book opened in the window
        ImportedElements added;   ///< What Undo Import takes out
    };

    /// @brief What an import tells: what it added, and when it failed, what went wrong
    struct Report {
        Outcome outcome;      ///< What it added
        QString problem;      ///< What went wrong, in the program's language
        QStringList details;  ///< How it went wrong
    };

    /// @brief Adds the texts of the checked @p rows of @p files to the book as @p choice says,
    /// what it added in @p report; false, with what went wrong in @p report, when it cannot
    using Importer = std::function<bool(const Choice& choice, const std::vector<ImportFile>& files,
                                        const std::vector<ImportRow>& rows,
                                        const ImportKinds& kinds, const Progress& progress,
                                        Report* report)>;

    /// @brief What the window does with the book after the import
    struct Actions {
        /// @brief Adds the texts to the book (Importer)
        Importer import;
        std::function<bool(const Outcome&)> undo;             ///< Undo Import
        std::function<void(const Outcome&)> showInNavigator;  ///< Show in Navigator
        std::function<void(const Outcome&)> openFirstText;    ///< Open First Text
    };

    /// @brief Create the window
    /// @param book What the window says about the open book
    /// @param registry The installed book types, for the list of the place and a new book
    /// @param format The format of the command of the menu
    /// @param files The files of the list at first; empty: Add... chooses them
    /// @param actions What the window does with the book
    /// @param parent Parent widget
    ImportBookDialog(const Book& book, const core::BookTypeRegistry& registry, ImportFormat format,
                     const QStringList& files, Actions actions, QWidget* parent = nullptr);

    /// @brief Create the window of the format @p plugin of a plugin (File > Import > Other
    ///        Formats)
    /// @param book What the window says about the open book
    /// @param registry The installed book types, for the list of the place and a new book
    /// @param plugin The id of the format (PluginImportFormat::id)
    /// @param files The files of the list at first; empty: Add... chooses them
    /// @param actions What the window does with the book
    /// @param parent Parent widget
    ImportBookDialog(const Book& book, const core::BookTypeRegistry& registry,
                     const QString& plugin, const QStringList& files, Actions actions,
                     QWidget* parent = nullptr);

    ~ImportBookDialog() override;

    ImportBookDialog(const ImportBookDialog&) = delete;
    ImportBookDialog& operator=(const ImportBookDialog&) = delete;
    ImportBookDialog(ImportBookDialog&&) = delete;
    ImportBookDialog& operator=(ImportBookDialog&&) = delete;

    /// @brief The choices of the window now
    [[nodiscard]] Choice choice() const;

    /// @brief The book types of a new book, in the program's language
    static QList<BookType> bookTypes(const core::BookTypeRegistry& registry);

    /// @brief The files of the import as the window read them, in the order of the list
    [[nodiscard]] const std::vector<ImportFile>& files() const { return m_files; }

    /// @brief The texts and parts of the files, as the list of the texts shows them
    [[nodiscard]] const std::vector<ImportRow>& rows() const { return m_rows; }

    /// @brief The kinds of the texts of the book the texts go to
    [[nodiscard]] const ImportKinds& kinds() const { return m_kinds; }

    /// @brief Choose the format, as its list does: the files stay in the list, read again
    void setFormat(ImportFormat format);

    /// @brief Choose the format @p id of a plugin, as its list does
    void setPluginFormat(const QString& id);

    /// @brief The id of the format of a plugin chosen in the list; empty: one of the program's
    [[nodiscard]] QString pluginFormat() const;

    /// @brief The files of the list, in place of those it has
    void setFiles(const QStringList& paths);

    /// @brief Add files to the list, as Add... does: each one once, in the order of the names
    void addFiles(const QStringList& paths);

    /// @brief Move the file chosen in the list up (-1) or down (1), as the buttons do
    void moveFile(int step);

    /// @brief Take the file chosen in the list out of it, as Remove from List does
    void removeFile();

    /// @brief Choose where the texts go, as the radio buttons of the place do
    void setTarget(Target target);

    /// @brief Choose the folder a new book is made in, as Browse... does
    void setNewBookFolder(const QString& folder);

    /// @brief The tabs: the files, the place, the division, the styles, the cleanups, and the
    /// annotations and the images
    [[nodiscard]] QTabWidget* tabs() const { return m_tabs; }

    /// @brief The list of the formats
    [[nodiscard]] QComboBox* formatBox() const { return m_formatBox; }

    /// @brief The list of the files
    [[nodiscard]] QTreeWidget* fileList() const;

    /// @brief Add..., which chooses the files of the format in the system window
    [[nodiscard]] QPushButton* addButton() const { return m_addButton; }

    /// @brief The list of the encodings of Markdown and plain text
    [[nodiscard]] QComboBox* encodingBox() const { return m_encodingBox; }

    /// @brief The start of the first file as the encoding reads it
    [[nodiscard]] QString previewText() const;

    /// @brief What is in the files, as the window says it under them
    [[nodiscard]] QString contentsText() const;

    /// @brief The line under the files: what could not be read
    [[nodiscard]] QString filesNote() const { return noteText(m_filesNote); }

    /// @brief The radio button of the place: the open book
    [[nodiscard]] QRadioButton* bookButton() const { return m_bookButton; }
    /// @brief The radio button of the place: a new book
    [[nodiscard]] QRadioButton* newBookButton() const { return m_newBookButton; }
    /// @brief The radio button of the place: the group Other Files
    [[nodiscard]] QRadioButton* otherFilesButton() const { return m_otherFilesButton; }

    /// @brief The place in the open book
    [[nodiscard]] ElementPlacePicker* picker() const { return m_picker; }

    /// @brief The field of the title of a new book
    [[nodiscard]] QLineEdit* titleField() const { return m_titleField; }
    /// @brief The field of the author of a new book
    [[nodiscard]] QLineEdit* authorField() const { return m_authorField; }
    /// @brief The list of the languages of a new book
    [[nodiscard]] QComboBox* languageBox() const { return m_languageBox; }
    /// @brief The list of the book types of a new book
    [[nodiscard]] QComboBox* typeBox() const { return m_typeBox; }

    /// @brief The line under the folder of a new book: where it goes, or why it cannot
    [[nodiscard]] QString newBookNote() const { return noteText(m_newBookNote); }

    /// @brief The radio button of the division at the headings (at the titles of plain text)
    [[nodiscard]] QRadioButton* headingsButton() const { return m_headingsButton; }
    /// @brief The radio button of the division at the page breaks (after empty lines of plain text)
    [[nodiscard]] QRadioButton* pagesButton() const { return m_pagesButton; }
    /// @brief The radio button of the whole file as one text
    [[nodiscard]] QRadioButton* wholeButton() const { return m_wholeButton; }

    /// @brief The level of the headings that start a part
    [[nodiscard]] QComboBox* partLevelBox() const { return m_partLevelBox; }
    /// @brief The level of the headings that start a text
    [[nodiscard]] QComboBox* textLevelBox() const { return m_textLevelBox; }

    /// @brief The pattern of the titles of the texts of plain text
    [[nodiscard]] QComboBox* titlePatternBox() const { return m_titlePatternBox; }
    /// @brief The pattern of the titles of the parts of plain text
    [[nodiscard]] QComboBox* partPatternBox() const { return m_partPatternBox; }
    /// @brief The field of the start of a title (TitlePattern::Prefix)
    [[nodiscard]] QLineEdit* prefixField() const { return m_prefixField; }

    /// @brief The empty lines that start a text of plain text
    [[nodiscard]] QSpinBox* emptyLinesBox() const { return m_emptyLinesBox; }

    /// @brief Each file as one text (more files)
    [[nodiscard]] QCheckBox* wholeFilesBox() const { return m_wholeFilesBox; }

    /// @brief The heading is the title only
    [[nodiscard]] QCheckBox* headingAsTitleBox() const { return m_headingAsTitleBox; }

    /// @brief The line of the division of a format of a plugin: the plugin gives the texts
    [[nodiscard]] QLabel* pluginNote() const { return m_pluginNote; }

    /// @brief The tab of the options of the format @p id of a plugin; nullptr: none (yet)
    [[nodiscard]] QWidget* pluginPage(const QString& id) const { return m_pluginPages.value(id); }

    /// @brief The list of the texts, with their check boxes, titles, kinds and words
    [[nodiscard]] QTreeWidget* textList() const;

    /// @brief The kind of the text chosen in the list
    [[nodiscard]] QComboBox* kindBox() const { return m_kindBox; }

    /// @brief The sentences under the list: how many texts go, and the kinds the book cannot
    /// have more of
    [[nodiscard]] QString textsNote() const;

    /// @brief Check every text of the list, as the button beside it does
    void checkAll();
    /// @brief Uncheck every text of the list, as the button beside it does
    void checkNone();

    /// @brief How much of the file's formatting the texts keep
    [[nodiscard]] QComboBox* formattingBox() const { return m_formattingBox; }

    /// @brief The list of the styles of the files, with the book's style of each
    [[nodiscard]] QTreeWidget* styleList() const;

    /// @brief The choice of the book's style of the file's style @p name; nullptr: none
    [[nodiscard]] QComboBox* styleChoice(const QString& name) const;

    /// @brief The radio button of the paragraphs of plain text: each line
    [[nodiscard]] QRadioButton* linesButton() const { return m_linesButton; }
    /// @brief The radio button of the paragraphs of plain text: those an empty line separates
    [[nodiscard]] QRadioButton* emptyLineButton() const { return m_emptyLineButton; }

    /// @brief The style of the paragraphs of plain text
    [[nodiscard]] QComboBox* textStyleBox() const { return m_textStyleBox; }

    /// @brief The paragraphs that start with a dash in the style Dialogue
    [[nodiscard]] QCheckBox* dialogueBox() const { return m_dialogueBox; }

    /// @brief The check box of the typography of the cleanups
    [[nodiscard]] QCheckBox* typographyBox() const { return m_typographyBox; }
    /// @brief The check box of two and more spaces as one
    [[nodiscard]] QCheckBox* doubleSpacesBox() const { return m_doubleSpacesBox; }
    /// @brief The check box of no spaces and tabs at the start of a paragraph
    [[nodiscard]] QCheckBox* leadingSpacesBox() const { return m_leadingSpacesBox; }
    /// @brief The check box of the scene markers as scene breaks
    [[nodiscard]] QCheckBox* sceneMarkersBox() const { return m_sceneMarkersBox; }
    /// @brief What the empty paragraphs become
    [[nodiscard]] QComboBox* emptyBox() const { return m_emptyBox; }

    /// @brief The comments of Word as annotations
    [[nodiscard]] QCheckBox* commentsBox() const { return m_commentsBox; }

    /// @brief A project of Scrivener: only the documents Included in Compile
    [[nodiscard]] QCheckBox* compiledOnlyBox() const { return m_compiledOnlyBox; }

    /// @brief A project of Scrivener: what divides the scenes of a text
    [[nodiscard]] QComboBox* scenesBox() const { return m_scenesBox; }

    /// @brief A project of Scrivener: the synopses in the notes
    [[nodiscard]] QCheckBox* synopsesBox() const { return m_synopsesBox; }

    /// @brief A project of Scrivener: its notes as notes
    [[nodiscard]] QCheckBox* projectNotesBox() const { return m_projectNotesBox; }

    /// @brief A project of Scrivener: the comments and annotations as annotations
    [[nodiscard]] QCheckBox* projectCommentsBox() const { return m_projectCommentsBox; }

    /// @brief A project of Scrivener: the snapshots as versions of the texts
    [[nodiscard]] QCheckBox* snapshotsBox() const { return m_snapshotsBox; }

    /// @brief A project of Scrivener: the research to the Workshop
    [[nodiscard]] QCheckBox* researchBox() const { return m_researchBox; }

    /// @brief The tracked changes rejected
    [[nodiscard]] QRadioButton* rejectButton() const { return m_rejectButton; }

    /// @brief The sentence of the images and the notes of the files
    [[nodiscard]] QString imagesText() const;

    /// @brief Download the images of Internet addresses when the import starts; shown while
    /// the files have them
    [[nodiscard]] QCheckBox* webImagesBox() const { return m_webImagesBox; }

    /// @brief The link Show in Navigator under the result
    [[nodiscard]] QLabel* showLink() const { return m_showInNavigatorLink; }
    /// @brief The link Open First Text under the result
    [[nodiscard]] QLabel* openTextLink() const { return m_openTextLink; }
    /// @brief The link Undo Import under the result
    [[nodiscard]] QLabel* undoLink() const { return m_undoLink; }

    /// @brief Undo the import, as Undo Import does
    void undoImport();

    /// @brief What the import added; empty before it
    [[nodiscard]] const Outcome& outcome() const { return m_outcome; }

   protected:
    /// @brief Import the texts
    void run() override;

    /// @brief F2 in the list of the texts changes the title of the text, F4 its kind
    bool eventFilter(QObject* watched, QEvent* event) override;

    /// @brief The window opens EXTRA_HEIGHT higher than its content asks for, within the
    /// screen: the lists take the room
    void showEvent(QShowEvent* event) override;

   private:
    /// @brief Create the window of @p format; of ImportFormat::Plugin, of the format @p plugin
    ImportBookDialog(const Book& book, const core::BookTypeRegistry& registry, ImportFormat format,
                     const QString& plugin, const QStringList& files, Actions actions,
                     QWidget* parent);

    // The window (import_book_dialog.cpp)

    /// @brief The fields of the window follow the writer's changes
    void connectFields();

    /// @brief The format chosen in its list: its choices, its fields and its files read again
    void formatChanged();

    /// @brief The fields of the format on each tab, and the tabs it has
    void showFormat();

    /// @brief The tab of the options of the format of a plugin chosen, made when it is first
    ///        chosen; the tabs of the other formats hidden
    void showPluginPage();

    /// @brief The notes of the tabs, and the accept button
    void updateFields();

    /// @brief The format of the list of the formats
    [[nodiscard]] ImportFormat format() const;

    // The tab File (import_book_dialog_files.cpp, import_book_dialog_contents.cpp)

    /// @brief The tab of the format and the files
    void buildFileTab();

    /// @brief The fields of the tab File follow the writer's changes
    void connectFileFields();

    /// @brief The fields of the tab File of format @p now: the encoding and the preview of text,
    ///        the buttons of the list of the files or of the one project of Scrivener
    void showFileFormat(ImportFormat now);

    /// @brief The buttons of the list of the files follow the file chosen in it
    void showFileButtons();

    /// @brief Read the files again, unless the window fills its fields
    void readAgain();

    /// @brief Read the files again, as the format and the reading of plain text say
    void readFiles();

    /// @brief Show the files in their list, and what is in them
    void showFiles();

    /// @brief What is in the files, as the tab File says it under them
    [[nodiscard]] QString filesContents() const;

    /// @brief Choose the files in the system window; of a project of Scrivener, the project
    void browseFiles();

    /// @brief Choose a project of Scrivener in the system window, which opens at @p start
    void browseProject(const QString& start);

    // The tab Place (import_book_dialog_place.cpp)

    /// @brief The tab of the place the texts go to
    void buildPlaceTab();

    /// @brief The fields of a new book: its title, author, language, type and folder
    void buildNewBookPage();

    /// @brief The fields of the tab Place follow the writer's changes
    void connectPlaceFields();

    /// @brief The open book, or that the import makes a new one, and the place of the last
    ///        import
    void showBook();

    /// @brief The fields of the place, and the kinds of the book the texts go to
    void showTarget();

    /// @brief The buttons of the place of the texts, each with the target it chooses
    [[nodiscard]] std::array<std::pair<QRadioButton*, Target>, 3> targetButtons() const;

    /// @brief A new book takes its title, author and language from @p first (nullptr: no file
    ///        was read), until the writer types its title
    void suggestNewBook(const ImportFile* first);

    /// @brief Whether the texts can go to the place chosen; of a new book, the note says where
    ///        it is made or what keeps it from being made
    bool checkPlace();

    /// @brief What keeps a new book in folder @p bookFolder from being made, in the program's
    ///        language; empty: nothing
    [[nodiscard]] QString newBookProblem(const QString& bookFolder) const;

    /// @brief Choose the folder of a new book in the system window
    void browseFolder();

    // The tab Division (import_book_dialog_division.cpp)

    /// @brief The tab of the division into texts
    void buildDivisionTab();

    /// @brief The division of a project of Scrivener, in grid @p split of its tab
    void buildProjectDivision(QGridLayout* split);

    /// @brief The patterns of the titles of plain text, in grid @p split of its tab
    void buildTitlePatterns(QGridLayout* split);

    /// @brief The list of the texts with its buttons, on @p parent
    QWidget* newTextList(QWidget* parent);

    /// @brief The fields of the tab Division follow the writer's changes
    void connectDivisionFields();

    /// @brief The ways of the division format @p now has, and their names
    void showDivisionFormat(ImportFormat now);

    /// @brief Divide the files into texts again, unless the window fills its fields
    void splitAgain();

    /// @brief The texts of the files again, as the division says
    void splitFiles();

    /// @brief The lists of the levels of the headings with @p levels (the headings of each
    ///        level); at the first division of the files the one @p first suggests
    void showLevels(const std::map<int, int>& levels, const ImportFile* first);

    /// @brief The button of division @p mode is chosen
    void chooseSplitMode(editor::SplitMode mode);

    /// @brief The buttons of the division into texts, each with its name in the settings
    [[nodiscard]] std::array<std::pair<QRadioButton*, const char*>, 3> splitButtons() const;

    /// @brief Whether each file is one text: checked, with files to join, of a format that
    ///        divides its texts
    [[nodiscard]] bool wholeFiles() const;

    /// @brief Show the texts in their list
    void showRows();

    /// @brief A check box or a title of the list changed
    void rowChanged(QTreeWidgetItem* item, int column);

    /// @brief The kind of the text chosen in the list shows in the list of the kinds
    void showKindOfCurrent();

    /// @brief The writer chose a kind for the text chosen in the list
    void kindChosen();

    /// @brief The sentence of the texts that go to the book, and of the kinds it has no room for
    void showTextsNotes();

    // The tabs Styles and Cleanup (import_book_dialog_styles.cpp)

    /// @brief The tab of the styles
    void buildStylesTab();

    /// @brief The paragraphs of plain text and their style, on @p parent
    QWidget* newTextParagraphs(QWidget* parent);

    /// @brief The list of the styles takes the height of its tab; without it (plain text) the
    /// paragraphs stay at the top
    void stretchStyles();

    /// @brief The tab of the cleanups of the text
    void buildCleanupTab();

    /// @brief The fields of the tabs Styles and Cleanup follow the writer's changes
    void connectStyleFields();

    /// @brief The tabs Styles and Cleanup of format @p now and their fields
    void showStylesFormat(ImportFormat now);

    /// @brief What makes the paragraphs of plain text file @p first, as its note says it
    void showParagraphsFound(const ImportFile& first);

    /// @brief Show the styles of the files in their list
    void showStyles();

    // The tab Annotations and Images (import_book_dialog_extras.cpp)

    /// @brief The tab of the annotations and the images
    void buildExtrasTab();

    /// @brief The group of the annotations: the comments and the tracked changes
    QGroupBox* newNotesGroup();

    /// @brief The group of what the documents of a project of Scrivener say of themselves
    QGroupBox* newProjectGroup();

    /// @brief The fields of the tab Annotations and Images follow the writer's changes
    void connectExtrasFields();

    /// @brief The tab Annotations and Images of format @p now and its groups
    void showExtrasFormat(ImportFormat now);

    /// @brief The sentences of the annotations and the images
    void showExtras();

    // The choices (import_book_dialog_choices.cpp)

    /// @brief The place of the last import, as the settings keep it
    static Target rememberedTarget();

    /// @brief The split options of the window
    [[nodiscard]] editor::SplitOptions splitOptions() const;

    /// @brief The split options of plain text, with @p options of the other formats
    [[nodiscard]] editor::SplitOptions textSplitOptions(editor::SplitOptions options) const;

    /// @brief How the files are read
    [[nodiscard]] ImportReading reading() const;

    /// @brief How the texts of files of @p format are written in a book in @p language
    [[nodiscard]] editor::ImportKmlOptions kmlOptions(ImportFormat format,
                                                      const QString& language) const;

    /// @brief The settings' prefix of the format: "import.docx."
    [[nodiscard]] std::string settingsPrefix() const;

    /// @brief The writer's last choices of the format
    void loadChoices();

    /// @brief The writer's last choices of a project of Scrivener, under @p prefix
    void loadProjectChoices(const std::string& prefix);

    /// @brief The writer's last choices of plain text, under @p prefix
    void loadTextChoices(const std::string& prefix);

    /// @brief Keep the choices of the window for the next import
    void rememberChoices() const;

    /// @brief Keep choices @p now of a project of Scrivener under @p prefix
    void rememberProjectChoices(const std::string& prefix, const Choice& now) const;

    /// @brief Keep the choices of plain text under @p prefix
    void rememberTextChoices(const std::string& prefix) const;

    // The import (import_book_dialog_run.cpp)

    /// @brief The links under the result: Show in Navigator, Open First Text and Undo Import
    void buildResultLinks();

    /// @brief What import @p now added to the book, as @p outcome says, in the first sentence
    ///        of the result
    [[nodiscard]] QString outcomeText(const Choice& now, const Outcome& outcome) const;

    Book m_book;
    const core::BookTypeRegistry& m_registry;
    Actions m_actions;
    QList<BookType> m_types;
    std::vector<ImportFile> m_files;
    std::vector<ImportRow> m_rows;
    ImportKinds m_kinds;
    editor::ParagraphStyleSet m_styles;  ///< The styles of the book the texts go to
    Outcome m_outcome;
    bool m_filling = false;       ///< The window fills its fields: no reaction to them
    bool m_newBookTyped = false;  ///< The writer typed the title of a new book
    bool m_suggestSplit = true;   ///< The division the files suggest, at the next split
    int m_settingsListener = -1;

    QTabWidget* m_tabs = nullptr;
    QComboBox* m_formatBox = nullptr;
    RowList* m_fileList = nullptr;
    QPushButton* m_addButton = nullptr;
    QPushButton* m_upButton = nullptr;
    QPushButton* m_downButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QLabel* m_filesLabel = nullptr;
    QLabel* m_orderRemark = nullptr;
    QComboBox* m_encodingBox = nullptr;
    QLabel* m_previewLabel = nullptr;
    QLabel* m_contentsLabel = nullptr;
    FieldNote m_filesNote;

    QRadioButton* m_bookButton = nullptr;
    QRadioButton* m_newBookButton = nullptr;
    QRadioButton* m_otherFilesButton = nullptr;
    QLabel* m_noBookNote = nullptr;
    QStackedWidget* m_targetPages = nullptr;
    ElementPlacePicker* m_picker = nullptr;
    QWidget* m_newBookPage = nullptr;
    QLineEdit* m_titleField = nullptr;
    QLineEdit* m_authorField = nullptr;
    QComboBox* m_languageBox = nullptr;
    QComboBox* m_typeBox = nullptr;
    QLineEdit* m_folderField = nullptr;
    QString m_newBookFolder;
    FieldNote m_newBookNote;
    QLabel* m_otherFilesNote = nullptr;

    QRadioButton* m_headingsButton = nullptr;
    QRadioButton* m_pagesButton = nullptr;
    QRadioButton* m_wholeButton = nullptr;
    QWidget* m_levels = nullptr;
    QComboBox* m_partLevelBox = nullptr;
    QComboBox* m_textLevelBox = nullptr;
    QWidget* m_patterns = nullptr;
    QComboBox* m_titlePatternBox = nullptr;
    QLineEdit* m_prefixField = nullptr;
    QComboBox* m_partPatternBox = nullptr;
    QWidget* m_emptyLines = nullptr;
    QSpinBox* m_emptyLinesBox = nullptr;
    QCheckBox* m_wholeFilesBox = nullptr;
    QCheckBox* m_headingAsTitleBox = nullptr;
    QLabel* m_pluginNote = nullptr;
    QWidget* m_projectDivision = nullptr;
    QCheckBox* m_compiledOnlyBox = nullptr;
    QComboBox* m_scenesBox = nullptr;
    RowList* m_textList = nullptr;
    QComboBox* m_kindBox = nullptr;
    QPushButton* m_renameButton = nullptr;
    QLabel* m_textsNote = nullptr;
    FieldNote m_fullNote;

    QWidget* m_fileStyles = nullptr;
    QComboBox* m_formattingBox = nullptr;
    RowList* m_styleList = nullptr;
    QGridLayout* m_stylesLayout = nullptr;  ///< The grid of the tab Styles
    bool m_grown = false;                   ///< Whether the window got EXTRA_HEIGHT
    QHash<QString, QComboBox*> m_styleChoices;  ///< By the name of the file's style
    QWidget* m_textParagraphs = nullptr;
    QRadioButton* m_linesButton = nullptr;
    QRadioButton* m_emptyLineButton = nullptr;
    QLabel* m_paragraphsNote = nullptr;
    QComboBox* m_textStyleBox = nullptr;
    QCheckBox* m_dialogueBox = nullptr;

    QCheckBox* m_typographyBox = nullptr;
    QCheckBox* m_doubleSpacesBox = nullptr;
    QCheckBox* m_leadingSpacesBox = nullptr;
    QCheckBox* m_sceneMarkersBox = nullptr;
    QComboBox* m_emptyBox = nullptr;

    QWidget* m_stylesTab = nullptr;
    QWidget* m_cleanupTab = nullptr;
    QWidget* m_extrasTab = nullptr;
    /// The tabs of the options of the formats of the plugins, by their ids; nullptr: none. The
    /// tabs own them
    QHash<QString, QWidget*> m_pluginPages;
    int m_tab = 0;  ///< The tab in front, until another one comes in front
    QGroupBox* m_notesGroup = nullptr;
    QCheckBox* m_commentsBox = nullptr;
    QWidget* m_commentsOption = nullptr;
    QLabel* m_noCommentsNote = nullptr;
    QWidget* m_changes = nullptr;
    QLabel* m_changesLabel = nullptr;
    QRadioButton* m_acceptChangesButton = nullptr;
    QRadioButton* m_rejectButton = nullptr;
    QLabel* m_imagesLabel = nullptr;
    QCheckBox* m_webImagesBox = nullptr;
    QWidget* m_webImagesOption = nullptr;
    int m_webImages = 0;  ///< The images of Internet addresses of the files that are read
    QGroupBox* m_imagesGroup = nullptr;
    QGroupBox* m_projectGroup = nullptr;
    QCheckBox* m_synopsesBox = nullptr;
    QCheckBox* m_projectNotesBox = nullptr;
    QCheckBox* m_projectCommentsBox = nullptr;
    QCheckBox* m_snapshotsBox = nullptr;
    QGroupBox* m_researchGroup = nullptr;
    QCheckBox* m_researchBox = nullptr;

    QLabel* m_showInNavigatorLink = nullptr;
    QLabel* m_openTextLink = nullptr;
    QLabel* m_undoLink = nullptr;
};

}  // namespace dialogs
}  // namespace gui
}  // namespace kalahari

#endif  // KALAHARI_GUI_DIALOGS_IMPORT_BOOK_DIALOG_H
