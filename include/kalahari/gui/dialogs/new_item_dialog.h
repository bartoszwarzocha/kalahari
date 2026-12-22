// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_item_dialog.h
/// @brief Dual-purpose dialog for creating new projects and files
///
/// NewItemDialog provides a unified interface for creating both new projects
/// (.klh files) and new files within a project. The dialog adapts its UI based
/// on the mode selected at construction time.
///
/// OpenSpec #00033: Project File System - Phase C

#ifndef KALAHARI_GUI_DIALOGS_NEW_ITEM_DIALOG_H
#define KALAHARI_GUI_DIALOGS_NEW_ITEM_DIALOG_H

#include "kalahari/core/book_project.h"
#include "kalahari/gui/dialogs/item_templates.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/widgets/sections_field.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSplitter>

#include <functional>
#include <optional>

namespace kalahari::gui::dialogs {

// ============================================================================
// NewItemMode - Dialog mode enumeration
// ============================================================================

/// @brief Dialog mode - Project or File creation
enum class NewItemMode {
    Project,    ///< Creating a new project (.klh)
    File        ///< Creating a new file within a project
};

// ============================================================================
// NewItemResult - Result data structure
// ============================================================================

/// @brief Result data from NewItemDialog
///
/// Contains all information needed to create the selected item type.
/// For File mode, author/language/location fields are empty.
struct NewItemResult {
    NewItemMode mode;        ///< Dialog mode (Project or File)
    QString templateId;      ///< Selected template ID (e.g., "template.novel")
    QString title;           ///< Project title or file name
    QString author;          ///< Author (project mode only)
    QString language;        ///< Language code (project mode only, e.g., "en")
    QString location;        ///< Project folder path (project mode only)
    bool createSubfolder;    ///< Create subfolder with project name (project mode only)
    /// Whether the Navigator shows the sections of the book, and their names (project mode
    /// only)
    std::optional<kalahari::core::BookSections> sections;
    /// Whether the new book opens (project mode only): false when the writer chose to create it
    /// without opening, and the open book stays open
    bool open = true;
};

// ============================================================================
// The question about the open book
// ============================================================================

/// @brief Whether a new book opens: the answer to the question about the open book
enum class NewBookOpening {
    Open,      ///< The new book opens in the place of the open one
    DontOpen,  ///< The open book stays; the new one goes to the Dashboard and to Recent Books
    Cancel     ///< Nothing is created; the window that asked stays as it was
};

/// @brief Asks in @p window about the open book before book @p title is created
using NewBookQuestion = std::function<NewBookOpening(QWidget* window, const QString& title)>;

// ============================================================================
// NewItemDialog - Main dialog class
// ============================================================================

/// @brief Dual-purpose dialog for creating projects and files
///
/// NewItemDialog adapts its interface based on the mode:
/// - Project mode: Shows author, language, location fields
/// - File mode: Shows only name field
///
/// One of the program's own dialogs: its heading says what the window makes, and Create Book
/// and Cancel are at the bottom. Layout structure of its content:
/// - LEFT panel (250px): Description area with icon and text
/// - RIGHT panel (flexible): Template grid with icons
/// - BOTTOM: Details group with input fields
///
/// Usage:
/// @code
/// NewItemDialog dialog(NewItemMode::Project, this);
/// if (dialog.exec() == QDialog::Accepted) {
///     NewItemResult result = dialog.result();
///     // Create project using result.templateId, result.title, etc.
/// }
/// @endcode
///
/// @see TemplateRegistry
/// @see NewItemResult
class NewItemDialog : public KalahariDialog {
    Q_OBJECT

public:
    /// @brief Constructs the NewItemDialog
    /// @param mode Dialog mode (Project or File creation)
    /// @param parent Parent widget (typically MainWindow)
    explicit NewItemDialog(NewItemMode mode, QWidget* parent = nullptr);

    /// @brief Destructor
    ~NewItemDialog() override = default;

    /// @brief Get the dialog result data
    /// @return Populated NewItemResult structure
    /// @note Only valid after dialog is accepted
    [[nodiscard]] NewItemResult result() const;

    /// @brief Ask @p question about the open book before a book of a type is created; without
    /// a question the new book opens. A user project asks in its next window
    /// (UserProjectDialog).
    void setOpeningQuestion(NewBookQuestion question);

    /// @brief Whether template @p templateId makes a user project: a book without a type,
    /// whose kinds the writer chooses in the next window
    static bool isUserProject(const QString& templateId);

    /// @brief Create Book: the result, and for a book of a type the question about the open
    /// book; the window closes unless the question is cancelled
    void accept() override;

private slots:
    /// @brief Handle template selection change
    /// @param current Currently selected item
    /// @param previous Previously selected item
    void onTemplateSelected(QListWidgetItem* current, QListWidgetItem* previous);

    /// @brief Handle browse button click for location
    void onBrowseLocation();

    /// @brief Handle title/name text change
    /// @param text New text value
    void onTitleChanged(const QString& text);

    /// @brief Refresh icons when theme changes
    void onThemeChanged();

private:
    // ========================================================================
    // UI Setup
    // ========================================================================

    /// @brief Create and configure all UI elements
    void setupUI();

    /// @brief Create the description panel (LEFT)
    /// @return Widget containing description area
    QWidget* createDescriptionPanel();

    /// @brief Create the template grid (RIGHT)
    /// @return Widget containing template list
    QWidget* createTemplateGrid();

    /// @brief Create the details input group (BOTTOM)
    /// @return Widget containing input fields
    QWidget* createDetailsGroup();

    /// @brief Create connections between signals and slots
    void createConnections();

    /// @brief Populate template list from TemplateRegistry
    void populateTemplates();

    /// @brief Update description panel for selected template
    /// @param templateId Template ID to display
    void updateDescription(const QString& templateId);

    /// @brief Validate input and update Create button state
    ///
    /// In project mode the folder of the new book must be new or empty; the folder line
    /// names it, or says what to change when it is not.
    void validateInput();

    /// @brief The folder line: where the book of @p location will be, or what to change
    /// @return Whether that folder can hold a new book: new or empty, or no folder yet
    bool showBookFolder(const QString& location);

    /// @brief Load default values from SettingsManager
    void loadDefaults();

    /// @brief The sections of a new book from the settings: the writer's last choice for a
    /// template that shows them, none for the others, and the own names typed
    void loadSectionDefaults();

    /// @brief Fill the Sections field: the sets of names in the language of the book, own
    /// names and no sections; keeps the chosen item
    void populateSections();

    /// @brief Whether a book of template @p templateId shows its sections when the writer does
    /// not choose otherwise: the template has a type, and the type shows them
    static bool showsSections(const QString& templateId);

    /// @brief Show the choice of the selected template's group in the Sections field: the
    /// writer's last choice for a template that shows sections, no sections for the others
    void showSectionsChoice();

    /// @brief The writer chose an item of the Sections field
    void onSectionsChosen();

    /// @brief Fill the fields of own names with the names of the set chosen before, in the
    /// language of the book, until the writer types in them
    void fillSectionNames();

    /// @brief What the Sections field says
    [[nodiscard]] kalahari::core::BookSections chosenSections() const;

    /// @brief Remember the writer's choice for the next book, for templates that show sections
    void saveSectionsChoice() const;

    /// @brief Name the create button after what it does: "Next" for a user project, which has
    /// a next window, else "Create Book"
    void updateCreateButton();

    // ========================================================================
    // State
    // ========================================================================

    /// @brief Dialog mode (Project or File)
    NewItemMode m_mode;

    /// @brief Result data (populated on accept)
    NewItemResult m_result;

    /// @brief Item of the Sections field for templates that show sections: the writer's last
    /// choice
    QString m_sectionsShown;

    /// @brief Item of the Sections field for templates that do not show sections
    QString m_sectionsHidden;

    /// @brief Set of names whose names fill the fields of own names
    QString m_namesSet;

    /// @brief The writer typed in the fields of own names, or they come from the last book
    bool m_sectionNamesTyped = false;

    /// @brief Asks about the open book before a book of a type is created
    NewBookQuestion m_openingQuestion;

    // ========================================================================
    // Description Panel Widgets (LEFT)
    // ========================================================================

    /// @brief Large template icon (64x64)
    QLabel* m_iconLabel = nullptr;

    /// @brief Template name (bold)
    QLabel* m_titleLabel = nullptr;

    /// @brief Rich text description with features
    QLabel* m_descriptionLabel = nullptr;

    // ========================================================================
    // Template Grid Widgets (RIGHT)
    // ========================================================================

    /// @brief Template list with icon mode
    QListWidget* m_templateList = nullptr;

    /// @brief Optional search filter (future use)
    QLineEdit* m_searchEdit = nullptr;

    // ========================================================================
    // Details Group Widgets (BOTTOM)
    // ========================================================================

    /// @brief Project title / file name input
    QLineEdit* m_nameEdit = nullptr;

    /// @brief Author input (project mode only)
    QLineEdit* m_authorEdit = nullptr;

    /// @brief Language selection (project mode only)
    QComboBox* m_languageCombo = nullptr;

    /// @brief Project location input (project mode only)
    QLineEdit* m_locationEdit = nullptr;

    /// @brief Browse folder button (project mode only)
    QPushButton* m_browseBtn = nullptr;

    /// @brief Create subfolder checkbox (project mode only)
    QCheckBox* m_subfolderCheck = nullptr;

    /// @brief Label for author row
    QLabel* m_authorLabel = nullptr;

    /// @brief Label for language row
    QLabel* m_languageLabel = nullptr;

    /// @brief Sections: a set of names, own names or no sections (project mode only)
    SectionsComboBox* m_sectionsCombo = nullptr;

    /// @brief Label of the row of own names of the sections
    QLabel* m_sectionNamesLabel = nullptr;

    /// @brief Own names of the front, main and back section
    SectionNamesEdit* m_sectionNames = nullptr;

    /// @brief Label for location row
    QLabel* m_locationLabel = nullptr;

    /// @brief Icon of the folder line: a warning when the book cannot be made in the folder
    QLabel* m_folderIcon = nullptr;

    /// @brief Folder line: the folder the book will be in, or why it cannot be made there
    QLabel* m_folderLabel = nullptr;
};

} // namespace kalahari::gui::dialogs

#endif  // KALAHARI_GUI_DIALOGS_NEW_ITEM_DIALOG_H
