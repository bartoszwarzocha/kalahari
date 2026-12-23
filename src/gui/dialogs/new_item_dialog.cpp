// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_item_dialog.cpp
/// @brief Implementation of NewItemDialog
///
/// OpenSpec #00033: Project File System - Phase C

#include "kalahari/gui/dialogs/new_item_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/dialogs/item_templates.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/utils/language_names.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/sections_field.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPixmap>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSize>
#include <QVBoxLayout>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace kalahari::gui::dialogs;
using kalahari::gui::ProgramFolders;

namespace {

constexpr int MINIMUM_WIDTH = 700;          ///< The description and two templates in a row
constexpr QSize DEFAULT_SIZE{850, 620};     ///< The templates and the details, under the heading
constexpr int FOLDER_ICON_SIZE = 16;        ///< The warning beside the folder line
constexpr int DESCRIPTION_WIDTH = 250;      ///< The panel of the description, left
constexpr int TEMPLATES_WIDTH = 500;        ///< The templates at first, right of it
constexpr int TEMPLATE_ICON_SIZE = 64;      ///< The large icon of the template chosen
constexpr int TITLE_POINTS = 12;            ///< Its name
constexpr int GRID_ICON_SIZE = 48;          ///< The icons of the templates in the grid...
constexpr int GRID_SPACING = 10;            ///< ...the room between them...
constexpr QSize GRID_CELL{110, 96};         ///< ...and a cell with the name under the icon

/// The writer's last choice in the Sections field for a template that shows sections
constexpr const char* SECTIONS_SETTING = "project.sectionSet";

/// The writer's own names of the sections, when the last choice was own names
constexpr const char* SECTION_NAMES_SETTING = "project.sectionNames";

/// Set of names @p id, or the first set when the program has no such set
const kalahari::core::SectionNameSet& sectionNameSet(const QString& id) {
    const QList<kalahari::core::SectionNameSet>& sets =
        kalahari::core::ProjectBook::sectionNameSets();
    const auto found = std::find_if(sets.cbegin(), sets.cend(),
                                    [&id](const kalahari::core::SectionNameSet& set) {
                                        return set.id == id;
                                    });
    return found != sets.cend() ? *found : sets.first();
}

}  // namespace

// ============================================================================
// Constructor
// ============================================================================

NewItemDialog::NewItemDialog(NewItemMode mode, QWidget* parent)
    : KalahariDialog(parent)
    , m_mode(mode)
{
    // The heading: the title of the window and what it makes
    if (m_mode == NewItemMode::Project) {
        setHeading(tr("New Book"),
                   //: The heading of the New Book window. In Polish: Wybierz szablon, a potem
                   //: tytuł, autora, język i folder książki.
                   tr("Choose a template, then the title, author, language and folder of the "
                      "book."));
        setHeadingIcon(QStringLiteral("file.new.project"));
    } else {
        setHeading(tr("New File"));
        setHeadingIcon(QStringLiteral("file.new"));
    }
    // A low heading leaves the room to the templates
    setCompactHeading(true);

    // As wide as the description and two templates in a row; the height of the content can
    // be lower: on a small screen (1366x768 at 150%) the content scrolls under the buttons
    setMinimumWidth(MINIMUM_WIDTH);

    // Initialize result structure
    m_result.mode = m_mode;
    m_result.createSubfolder = true;

    setupUI();
    createConnections();
    loadDefaults();
    populateTemplates();

    // Select first template if available
    if (m_templateList->count() > 0) {
        m_templateList->setCurrentRow(0);
    }

    validateInput();

    // The size of a big screen, higher by the heading, or less on a smaller one
    kalahari::gui::utils::resizeWithinScreen(this, withHeading(DEFAULT_SIZE));
}

// ============================================================================
// Public Methods
// ============================================================================

NewItemResult NewItemDialog::result() const {
    return m_result;
}

void NewItemDialog::setOpeningQuestion(NewBookQuestion question) {
    m_openingQuestion = std::move(question);
}

bool NewItemDialog::isUserProject(const QString& templateId) {
    const std::vector<TemplateInfo> templates =
        TemplateRegistry::getInstance().getProjectTemplates();
    return std::any_of(templates.cbegin(), templates.cend(),
                       [&templateId](const TemplateInfo& info) {
                           return info.id == templateId && info.typeId.isEmpty();
                       });
}

// ============================================================================
// UI Setup
// ============================================================================

void NewItemDialog::setupUI() {
    // The templates and the details, which scroll in a window lower than they are; the
    // buttons stay under them
    auto* content = new QWidget(this);
    auto* layout = new QVBoxLayout(content);
    layout->setSpacing(utils::LARGE_SPACING);
    layout->setContentsMargins(0, 0, 0, 0);

    // Create splitter for left/right panels
    QSplitter* splitter = new QSplitter(Qt::Horizontal, content);
    splitter->setChildrenCollapsible(false);

    // Add description panel (LEFT) and template grid (RIGHT)
    splitter->addWidget(createDescriptionPanel());
    splitter->addWidget(createTemplateGrid());

    splitter->setSizes({DESCRIPTION_WIDTH, TEMPLATES_WIDTH});

    layout->addWidget(splitter, 1);

    // Add details group (BOTTOM)
    layout->addWidget(createDetailsGroup(), 0);
    contentLayout()->addWidget(content, 1);

    // Dialog buttons
    setAcceptText((m_mode == NewItemMode::Project) ? tr("Create Book") : tr("Create"));
    acceptButton()->setEnabled(false);
}

QWidget* NewItemDialog::createDescriptionPanel() {
    QWidget* panel = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(panel);
    layout->setSpacing(utils::LARGE_SPACING);
    layout->setContentsMargins(utils::LARGE_MARGINS);

    panel->setFixedWidth(DESCRIPTION_WIDTH);

    m_iconLabel = new QLabel(panel);
    m_iconLabel->setFixedSize(TEMPLATE_ICON_SIZE, TEMPLATE_ICON_SIZE);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    m_iconLabel->setScaledContents(true);
    layout->addWidget(m_iconLabel, 0, Qt::AlignHCenter);

    // Template name (bold)
    m_titleLabel = new QLabel(panel);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSize(TITLE_POINTS);
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setWordWrap(true);
    layout->addWidget(m_titleLabel);

    // Separator line
    QFrame* separator = new QFrame(panel);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator);

    // Description text (rich text); it scrolls when the panel is too low for the features
    m_descriptionLabel = new QLabel(panel);
    m_descriptionLabel->setWordWrap(true);
    m_descriptionLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_descriptionLabel->setTextFormat(Qt::RichText);
    QScrollArea* descriptionScroll = new QScrollArea(panel);
    descriptionScroll->setFrameShape(QFrame::NoFrame);
    descriptionScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    descriptionScroll->setWidgetResizable(true);
    descriptionScroll->setWidget(m_descriptionLabel);
    layout->addWidget(descriptionScroll, 1);

    return panel;
}

QWidget* NewItemDialog::createTemplateGrid() {
    QWidget* panel = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(panel);
    layout->setSpacing(utils::SMALL_SPACING);
    layout->setContentsMargins(0, 0, 0, 0);

    // Group box
    QGroupBox* group = new QGroupBox(tr("Templates"), panel);
    QVBoxLayout* groupLayout = new QVBoxLayout(group);

    // Search filter (for future use)
    m_searchEdit = new QLineEdit(group);
    m_searchEdit->setPlaceholderText(tr("Search templates..."));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->hide(); // Hidden for now, enable when many templates available
    groupLayout->addWidget(m_searchEdit);

    // Template list with icon mode
    m_templateList = new QListWidget(group);
    m_templateList->setAccessibleName(group->title());  // a list takes none from its group
    m_templateList->setViewMode(QListView::IconMode);
    m_templateList->setIconSize(QSize(GRID_ICON_SIZE, GRID_ICON_SIZE));
    m_templateList->setSpacing(GRID_SPACING);
    m_templateList->setResizeMode(QListView::Adjust);
    m_templateList->setMovement(QListView::Static);
    m_templateList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_templateList->setFlow(QListView::LeftToRight);
    m_templateList->setWrapping(true);
    m_templateList->setGridSize(GRID_CELL);
    m_templateList->setWordWrap(true);  // Translated names may need two lines
    groupLayout->addWidget(m_templateList, 1);

    layout->addWidget(group);
    return panel;
}

QWidget* NewItemDialog::createDetailsGroup() {
    QGroupBox* group = new QGroupBox(tr("Details"), this);
    QGridLayout* layout = new QGridLayout(group);
    layout->setSpacing(utils::SMALL_SPACING);
    layout->setContentsMargins(utils::LARGE_MARGINS);

    int row = 0;

    // Name/Title
    const QString nameLabel = (m_mode == NewItemMode::Project) ? tr("Book Title:")
                                                               : tr("File Name:");
    QLabel* nameLbl = new QLabel(nameLabel, group);
    layout->addWidget(nameLbl, row, 0);

    m_nameEdit = new QLineEdit(group);
    m_nameEdit->setPlaceholderText((m_mode == NewItemMode::Project)
        ? tr("Enter book title...")
        : tr("Enter file name..."));
    m_nameEdit->setToolTip((m_mode == NewItemMode::Project)
        ? tr("The title of your new book")
        : tr("The name of the new file"));
    layout->addWidget(m_nameEdit, row, 1, 1, 2);
    row++;

    // Project-only fields
    if (m_mode == NewItemMode::Project) {
        // Author
        m_authorLabel = new QLabel(tr("Author:"), group);
        layout->addWidget(m_authorLabel, row, 0);

        m_authorEdit = new QLineEdit(group);
        m_authorEdit->setPlaceholderText(tr("Enter author name..."));
        m_authorEdit->setToolTip(tr("The author name for the book metadata"));
        layout->addWidget(m_authorEdit, row, 1, 1, 2);
        row++;

        // Language
        m_languageLabel = new QLabel(tr("Language:"), group);
        layout->addWidget(m_languageLabel, row, 0);

        m_languageCombo = new QComboBox(group);
        m_languageCombo->setToolTip(tr("Primary language for the book content"));
        for (const QString& language : utils::bookLanguages()) {
            m_languageCombo->addItem(utils::languageName(language), language);
        }
        layout->addWidget(m_languageCombo, row, 1, 1, 2);
        row++;

        // Sections: the names of the three sections of the book, in its language, or none
        QLabel* sectionsLabel = new QLabel(tr("Sections:"), group);
        layout->addWidget(sectionsLabel, row, 0);

        m_sectionsCombo = new SectionsComboBox(group);
        m_sectionsCombo->setObjectName(QStringLiteral("newBookSectionsCombo"));
        sectionsLabel->setBuddy(m_sectionsCombo);
        layout->addWidget(m_sectionsCombo, row, 1, 1, 2);
        row++;

        // The writer's own names of the sections
        m_sectionNamesLabel = new QLabel(tr("Section names:"), group);
        layout->addWidget(m_sectionNamesLabel, row, 0);

        m_sectionNames = new SectionNamesEdit(Qt::Horizontal, group);
        m_sectionNames->setObjectName(QStringLiteral("newBookSectionNames"));
        m_sectionNamesLabel->setBuddy(m_sectionNames->firstField());
        layout->addWidget(m_sectionNames, row, 1, 1, 2);
        m_sectionNamesLabel->hide();
        m_sectionNames->hide();
        row++;

        // Location
        m_locationLabel = new QLabel(tr("Location:"), group);
        layout->addWidget(m_locationLabel, row, 0);

        m_locationEdit = new QLineEdit(group);
        m_locationEdit->setPlaceholderText(tr("Select book folder..."));
        m_locationEdit->setToolTip(tr("The folder where the book will be created"));
        layout->addWidget(m_locationEdit, row, 1);

        m_browseBtn = new QPushButton(tr("Browse..."), group);
        m_browseBtn->setToolTip(tr("Choose the folder in the system window"));
        layout->addWidget(m_browseBtn, row, 2);
        row++;

        // Create subfolder checkbox
        m_subfolderCheck = new QCheckBox(tr("Create subfolder with book name"), group);
        m_subfolderCheck->setChecked(true);
        m_subfolderCheck->setToolTip(tr("When checked, creates a new folder named after the book inside the selected location"));
        layout->addWidget(m_subfolderCheck, row, 1, 1, 2);
        row++;

        // The folder of the new book, or why the book cannot be made there
        QWidget* folderLine = new QWidget(group);
        QHBoxLayout* folderLayout = new QHBoxLayout(folderLine);
        folderLayout->setContentsMargins(0, 0, 0, 0);
        m_folderIcon = new QLabel(folderLine);
        m_folderIcon->setFixedSize(FOLDER_ICON_SIZE, FOLDER_ICON_SIZE);
        folderLayout->addWidget(m_folderIcon, 0, Qt::AlignTop);
        m_folderLabel = new QLabel(folderLine);
        m_folderLabel->setObjectName(QStringLiteral("newBookFolderLabel"));
        m_folderLabel->setTextFormat(Qt::PlainText);
        m_folderLabel->setWordWrap(true);
        folderLayout->addWidget(m_folderLabel, 1);
        layout->addWidget(folderLine, row, 1, 1, 2);
    }

    // Make columns stretch properly
    layout->setColumnStretch(1, 1);

    return group;
}

void NewItemDialog::createConnections() {
    // Template selection
    connect(m_templateList, &QListWidget::currentItemChanged,
            this, &NewItemDialog::onTemplateSelected);

    // Name change
    connect(m_nameEdit, &QLineEdit::textChanged,
            this, &NewItemDialog::onTitleChanged);

    // Project mode connections
    if (m_mode == NewItemMode::Project) {
        connect(m_browseBtn, &QPushButton::clicked,
                this, &NewItemDialog::onBrowseLocation);
        connect(m_locationEdit, &QLineEdit::textChanged,
                this, [this](const QString&) { validateInput(); });
        connect(m_subfolderCheck, &QCheckBox::toggled,
                this, [this](bool) { validateInput(); });

        // The names of the sets are in the language of the book
        connect(m_languageCombo, &QComboBox::currentIndexChanged,
                this, [this](int) { populateSections(); });
        connect(m_sectionsCombo, &QComboBox::currentIndexChanged,
                this, [this](int) { onSectionsChosen(); });
        connect(m_sectionNames, &SectionNamesEdit::edited,
                this, [this]() { m_sectionNamesTyped = true; });
    }

    // Theme changes
    connect(&kalahari::core::ArtProvider::getInstance(),
            &kalahari::core::ArtProvider::resourcesChanged,
            this, &NewItemDialog::onThemeChanged);
}

void NewItemDialog::populateTemplates() {
    m_templateList->clear();

    auto& registry = TemplateRegistry::getInstance();
    auto& art = kalahari::core::ArtProvider::getInstance();

    // Get templates based on mode
    std::vector<TemplateInfo> templates;
    if (m_mode == NewItemMode::Project) {
        templates = registry.getProjectTemplates();
    } else {
        templates = registry.getFileTemplates();
    }

    // Add templates to list: a book type the program does not have is not offered at all
    const kalahari::core::BookTypeRegistry& installed =
        kalahari::core::ProjectManager::installedBookTypes();
    for (const auto& tmpl : templates) {
        if (!tmpl.typeId.isEmpty() && installed.package(tmpl.typeId) == nullptr) {
            continue;
        }
        QListWidgetItem* item = new QListWidgetItem(m_templateList);
        item->setText(tmpl.name);
        item->setData(Qt::UserRole, tmpl.id);
        item->setToolTip(tmpl.description);

        // Get icon (48x48 for grid)
        const QIcon icon = art.getIcon(tmpl.iconId, kalahari::core::IconContext::Dialog);
        if (!icon.isNull()) {
            item->setIcon(icon);
        }

        item->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
        item->setFlags(item->flags() | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
    }
}

void NewItemDialog::updateDescription(const QString& templateId) {
    if (templateId.isEmpty()) {
        m_iconLabel->clear();
        m_titleLabel->clear();
        m_descriptionLabel->clear();
        return;
    }

    auto& registry = TemplateRegistry::getInstance();
    const TemplateInfo info = registry.getTemplate(templateId);

    if (!info.isValid()) {
        return;
    }

    // The icon from getThemedIcon, which follows a change of the theme
    auto& art = kalahari::core::ArtProvider::getInstance();
    const QIcon icon = art.getThemedIcon(info.iconId);
    if (!icon.isNull()) {
        m_iconLabel->setPixmap(icon.pixmap(TEMPLATE_ICON_SIZE, TEMPLATE_ICON_SIZE));
    } else {
        m_iconLabel->clear();
    }

    // Update title
    m_titleLabel->setText(info.name);

    // Build rich description
    QString html;
    html += "<p>" + info.description.toHtmlEscaped().replace("\n\n", "</p><p>").replace("\n", "<br/>") + "</p>";

    // Add features list
    if (!info.features.isEmpty()) {
        html += "<p><b>" + tr("Features:") + "</b></p><ul>";
        for (const QString& feature : info.features) {
            html += "<li>" + feature.toHtmlEscaped() + "</li>";
        }
        html += "</ul>";
    }

    m_descriptionLabel->setText(html);
}

void NewItemDialog::validateInput() {
    bool valid = true;

    // Name is always required
    if (m_nameEdit->text().trimmed().isEmpty()) {
        valid = false;
    }

    // For project mode, location is also required, and the book's folder must be new or empty
    if (m_mode == NewItemMode::Project) {
        const QString location = m_locationEdit->text().trimmed();
        if (location.isEmpty()) {
            valid = false;
        }
        if (!showBookFolder(location)) {
            valid = false;
        }
    }

    // Template must be selected
    if (m_templateList->currentItem() == nullptr) {
        valid = false;
    }

    acceptButton()->setEnabled(valid);
}

bool NewItemDialog::showBookFolder(const QString& location) {
    const bool subfolder = m_subfolderCheck->isChecked();
    const QString folder =
        location.isEmpty() ? QString()
                           : kalahari::core::ProjectManager::newProjectFolder(
                                 location, m_nameEdit->text(), subfolder);
    QString folderName = QFileInfo(folder).fileName();
    if (folderName.isEmpty()) {
        folderName = QDir::toNativeSeparators(folder);  // a drive or the root
    }
    bool usable = true;
    QString warningIcon;
    if (folder.isEmpty()) {
        m_folderLabel->clear();
    } else if (kalahari::core::ProjectManager::canHoldNewProject(folder)) {
        m_folderLabel->setText(tr("The book will be created in the folder '%1'.")
                                   .arg(folderName));
    } else {
        usable = false;
        warningIcon = QStringLiteral("common.warning");
        m_folderLabel->setText(
            subfolder ? tr("The folder '%1' is already in this location and is not empty. "
                           "Change the title or the location.").arg(folderName)
                      : tr("The folder '%1' is not empty. Choose another folder or create "
                           "a subfolder with the book name.").arg(folderName));
    }
    m_folderIcon->setPixmap(
        warningIcon.isEmpty()
            ? QPixmap()
            : kalahari::core::ArtProvider::getInstance().getIcon(warningIcon).pixmap(
                  FOLDER_ICON_SIZE, FOLDER_ICON_SIZE));
    return usable;
}

void NewItemDialog::loadDefaults() {
    auto& settings = kalahari::core::SettingsManager::getInstance();

    if (m_mode == NewItemMode::Project) {
        // Load default author
        const std::string defaultAuthor = settings.get<std::string>("project.defaultAuthor");
        if (!defaultAuthor.empty()) {
            m_authorEdit->setText(QString::fromStdString(defaultAuthor));
        }

        // The language of new books from the settings, or else the language of the program,
        // so that the names of the sections are in it too; English when the list does not
        // have it
        QString language =
            QString::fromStdString(settings.get<std::string>("project.defaultLanguage"));
        if (m_languageCombo->findData(language) < 0) {
            language = kalahari::gui::programLanguage();
        }
        const int languageIndex = m_languageCombo->findData(language);
        if (languageIndex >= 0) {
            m_languageCombo->setCurrentIndex(languageIndex);
        }

        // The folder of the last new book, at first the folder of the books from the settings
        m_locationEdit->setText(QDir::toNativeSeparators(
            ProgramFolders::startFolder(ProgramFolders::Operation::NewBook)));

        loadSectionDefaults();
    }
}

void NewItemDialog::loadSectionDefaults() {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    // Sections: the writer's last choice for a template that shows them, none for the others
    populateSections();
    m_sectionsShown = QString::fromStdString(settings.get<std::string>(SECTIONS_SETTING));
    if (m_sectionsCombo->findData(m_sectionsShown) < 0) {
        m_sectionsShown = kalahari::core::ProjectBook::sectionNameSets().first().id;
    }
    m_sectionsHidden = QString::fromLatin1(SectionsComboBox::NO_SECTIONS);
    m_namesSet = SectionsComboBox::isNameSet(m_sectionsShown)
                     ? m_sectionsShown
                     : kalahari::core::ProjectBook::sectionNameSets().first().id;
    if (m_sectionsShown == QLatin1String(kalahari::core::ProjectBook::CUSTOM_SECTIONS)) {
        QStringList names;
        for (const std::string& name :
             settings.get<std::vector<std::string>>(SECTION_NAMES_SETTING)) {
            names << QString::fromStdString(name);
        }
        m_sectionNames->setNames(names);
        m_sectionNamesTyped = true;
    }
}

void NewItemDialog::populateSections() {
    if (m_sectionsCombo == nullptr) {
        return;
    }
    const QString language = m_languageCombo->currentData().toString();
    m_sectionsCombo->setLanguage(language);
    m_sectionNames->setLanguage(language);
    fillSectionNames();
}

bool NewItemDialog::showsSections(const QString& templateId) {
    const QString typeId = TemplateRegistry::getInstance().getTemplate(templateId).typeId;
    if (typeId.isEmpty()) {
        return false;  // a user project
    }
    const kalahari::core::BookTypePackage* type =
        kalahari::core::ProjectManager::installedBookTypes().package(typeId);
    return type != nullptr && type->partsLayer;
}

void NewItemDialog::showSectionsChoice() {
    if (m_sectionsCombo == nullptr) {
        return;
    }
    const QListWidgetItem* current = m_templateList->currentItem();
    const bool shown = current != nullptr && showsSections(current->data(Qt::UserRole).toString());
    {
        const QSignalBlocker blocker(m_sectionsCombo);
        m_sectionsCombo->choose(shown ? m_sectionsShown : m_sectionsHidden);
    }
    onSectionsChosen();
}

void NewItemDialog::onSectionsChosen() {
    const QString chosen = m_sectionsCombo->choice();
    const QListWidgetItem* current = m_templateList->currentItem();
    if (current != nullptr && showsSections(current->data(Qt::UserRole).toString())) {
        m_sectionsShown = chosen;
    } else {
        m_sectionsHidden = chosen;
    }
    if (SectionsComboBox::isNameSet(chosen)) {
        m_namesSet = chosen;
    }

    const bool custom = chosen == QLatin1String(kalahari::core::ProjectBook::CUSTOM_SECTIONS);
    m_sectionNamesLabel->setVisible(custom);
    m_sectionNames->setVisible(custom);
    fillSectionNames();
}

void NewItemDialog::fillSectionNames() {
    if (m_sectionNamesTyped || m_sectionsCombo == nullptr) {
        return;
    }
    const QString language = m_languageCombo->currentData().toString();
    const kalahari::core::SectionNameSet& set = sectionNameSet(m_namesSet);
    QStringList names;
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
        names << set.name(place, language);
    }
    m_sectionNames->setNames(names);
}

kalahari::core::BookSections NewItemDialog::chosenSections() const {
    kalahari::core::BookSections sections;
    const QString chosen = m_sectionsCombo->choice();
    if (chosen == QLatin1String(SectionsComboBox::NO_SECTIONS)) {
        sections.shown = false;  // with the names of the first set, if the writer shows them
        return sections;
    }
    sections.set = chosen;
    if (chosen == QLatin1String(kalahari::core::ProjectBook::CUSTOM_SECTIONS)) {
        sections.names = m_sectionNames->names();
    }
    return sections;
}

void NewItemDialog::saveSectionsChoice() const {
    const QListWidgetItem* current = m_templateList->currentItem();
    if (current == nullptr || !showsSections(current->data(Qt::UserRole).toString())) {
        return;  // the others start without sections
    }
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const QString chosen = m_sectionsCombo->choice();
    settings.set<std::string>(SECTIONS_SETTING, chosen.toStdString());
    if (chosen == QLatin1String(kalahari::core::ProjectBook::CUSTOM_SECTIONS)) {
        std::vector<std::string> names;
        for (const QString& name : m_sectionNames->names()) {
            names.push_back(name.toStdString());
        }
        settings.set<std::vector<std::string>>(SECTION_NAMES_SETTING, names);
    }
}

// ============================================================================
// Slots
// ============================================================================

void NewItemDialog::onTemplateSelected(QListWidgetItem* current, QListWidgetItem* previous) {
    Q_UNUSED(previous)

    if (current == nullptr) {
        updateDescription(QString());
        validateInput();
        return;
    }

    const QString templateId = current->data(Qt::UserRole).toString();
    updateDescription(templateId);
    showSectionsChoice();
    updateCreateButton();
    validateInput();
}

void NewItemDialog::updateCreateButton() {
    if (m_mode != NewItemMode::Project) {
        return;
    }
    const QListWidgetItem* current = m_templateList->currentItem();
    if (current != nullptr && isUserProject(current->data(Qt::UserRole).toString())) {
        //: The button of the New Book window for a user project, whose kinds the writer
        //: chooses in the next window. In Polish: Dalej
        setAcceptText(tr("Next"));
    } else {
        setAcceptText(tr("Create Book"));
    }
}

void NewItemDialog::onBrowseLocation() {
    // The folder in the field; the folder the field started with is created at its first use,
    // and a typed folder that does not exist yet opens the window in the nearest one that does
    const QString location = m_locationEdit->text().trimmed();
    QString start = ProgramFolders::samePath(
                        location, ProgramFolders::startFolder(ProgramFolders::Operation::NewBook))
                        ? ProgramFolders::windowFolder(ProgramFolders::Operation::NewBook)
                        : ProgramFolders::existingFolderAt(location);
    if (start.isEmpty()) {
        start = ProgramFolders::windowFolder(ProgramFolders::Operation::NewBook);
    }

    const QString folder = QFileDialog::getExistingDirectory(
        this,
        tr("Select Book Location"),
        start,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (!folder.isEmpty()) {
        m_locationEdit->setText(QDir::toNativeSeparators(folder));
    }
}

void NewItemDialog::onTitleChanged(const QString& text) {
    Q_UNUSED(text)
    validateInput();
}

void NewItemDialog::accept() {
    // Populate result structure
    m_result.mode = m_mode;
    m_result.title = m_nameEdit->text().trimmed();

    // Get selected template
    QListWidgetItem* current = m_templateList->currentItem();
    if (current != nullptr) {
        m_result.templateId = current->data(Qt::UserRole).toString();
    }

    // Project-specific fields
    if (m_mode == NewItemMode::Project) {
        m_result.author = m_authorEdit->text().trimmed();
        m_result.language = m_languageCombo->currentData().toString();
        m_result.location = m_locationEdit->text().trimmed();
        m_result.createSubfolder = m_subfolderCheck->isChecked();
        m_result.sections = chosenSections();

        // A book of a type is created now: when a book is open, the writer says whether the
        // new one takes its place, and Cancel returns to this window. A user project asks in
        // its next window.
        m_result.open = true;
        if (m_openingQuestion && !isUserProject(m_result.templateId)) {
            switch (m_openingQuestion(this, m_result.title)) {
                case NewBookOpening::Open:
                    break;
                case NewBookOpening::DontOpen:
                    m_result.open = false;
                    break;
                case NewBookOpening::Cancel:
                    return;
            }
        }
        saveSectionsChoice();
    }

    KalahariDialog::accept();
}

void NewItemDialog::onThemeChanged() {
    // Refresh template icons
    populateTemplates();

    // Refresh the icon of the folder line
    validateInput();

    // Refresh description icon
    QListWidgetItem* current = m_templateList->currentItem();
    if (current != nullptr) {
        const QString templateId = current->data(Qt::UserRole).toString();
        updateDescription(templateId);
    }
}
