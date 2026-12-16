// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel.cpp
/// @brief Contextual properties panel implementation
///
/// OpenSpec #00033 Phase G: Full implementation with QStackedWidget.
/// OpenSpec #00042 Task 7.4: PropertiesPanel Integration with BookEditor.

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/bibliography.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/page_start.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/book_fields_box.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/panels/clipping_origin_box.h"
#include "kalahari/gui/panels/cursor_card_box.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/paragraph_cards_box.h"
#include "kalahari/gui/panels/plot_fields_box.h"
#include "kalahari/gui/panels/series_page.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/section_words.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/utils/reading_time.h"
#include "kalahari/gui/version_texts.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"
#include "kalahari/gui/widgets/length_spin_box.h"
#include "kalahari/gui/widgets/relations_box.h"
#include "kalahari/gui/widgets/sections_field.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QStyleOptionGroupBox>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>

namespace kalahari::gui {

namespace {

/// @brief The margins of a page and of its groups, and the room between the groups (pixels)
constexpr int PAGE_MARGIN = 11;
/// @brief The room between the rows of a group (pixels)
constexpr int GROUP_SPACING = 6;

/// @brief @p number as the system writes numbers: 12 345 in Polish, 12,345 in English, as the
///        status bar and the counts of the editor write them
QString numberText(int number) {
    return QLocale().toString(number);
}

/// @brief The part of the book of a section of @p sectionType ("section_body"...); none for
/// another type
std::optional<core::BookPlace> sectionPlaceOf(const QString& sectionType) {
    if (sectionType == QLatin1String("section_frontmatter")) {
        return core::BookPlace::Front;
    }
    if (sectionType == QLatin1String("section_body")) {
        return core::BookPlace::Main;
    }
    if (sectionType == QLatin1String("section_backmatter")) {
        return core::BookPlace::Back;
    }
    return std::nullopt;
}

/// @brief Give the keys to @p widget, scrolled to it in its page
void focusInPage(QWidget* widget) {
    for (QWidget* parent = widget->parentWidget(); parent != nullptr;
         parent = parent->parentWidget()) {
        if (auto* area = qobject_cast<QScrollArea*>(parent)) {
            area->ensureWidgetVisible(widget);
            break;
        }
    }
    widget->setFocus(Qt::OtherFocusReason);
}

/// @brief Give the keys to the title @p title of a card, selected
void focusTitle(QLineEdit* title) {
    focusInPage(title);
    title->selectAll();
}

/// @brief Give the keys to the materials of a section or a part, @p box: its list, or "+"
/// when it has none
void focusMaterials(const LinkedMaterialsBox* box) {
    focusInPage(!box->list()->isHidden() ? static_cast<QWidget*>(box->list())
                                         : box->addButton());
}

}  // namespace

PropertiesPanel::PropertiesPanel(core::ProjectManager& book, QWidget* parent)
    : QWidget(parent)
    , m_book(book)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel constructor called");

    setupUI();
    connectSignals();

    // OpenSpec #00043: Create debounce timer for cursor updates
    m_cursorDebounceTimer = new QTimer(this);
    m_cursorDebounceTimer->setSingleShot(true);
    m_cursorDebounceTimer->setInterval(100);  // 100ms debounce
    connect(m_cursorDebounceTimer, &QTimer::timeout,
            this, &PropertiesPanel::updateEditorStatistics);
    connect(m_cursorDebounceTimer, &QTimer::timeout, this, &PropertiesPanel::updateCursorCard);
    // The length of a text for publishers follows its editor, as the counts do

    // The words of the book follow new rules of counting at once, wherever they are chosen,
    // and the group of the versions the versions turned on or off; the listener runs on the
    // thread that changes them, the panel changes on its own
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (core::isWordCountRulesKey(key)) {  // the words of the book counted again
                QMetaObject::invokeMethod(this, "updateWordCounts", Qt::QueuedConnection);
            } else if (key == core::ChapterVersions::ENABLED_SETTING) {
                QMetaObject::invokeMethod(this, "refreshVersions", Qt::QueuedConnection);
            } else if (key == CursorCardBox::SETTING ||
                       key == core::LinkRoles::PARAGRAPHS_SETTING) {
                QMetaObject::invokeMethod(this, "updateCursorCard", Qt::QueuedConnection);
            } else if (CardPage::isPortraitSetting(key)) {  // the portrait drawn again
                QMetaObject::invokeMethod(
                    this, [this]() { m_cursorCard->refresh(); }, Qt::QueuedConnection);
            }
        });

    // Set initial state based on ProjectManager
    auto& pm = m_book;
    if (pm.isProjectOpen()) {
        showProjectProperties();
    } else {
        showNoProject();
    }

    logger.debug("PropertiesPanel initialized");
}

PropertiesPanel::~PropertiesPanel() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

void PropertiesPanel::setupUI() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::setupUI()");

    // Create main layout
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Create stacked widget for different views
    m_stackedWidget = new QStackedWidget(this);

    // Add pages in order matching Page enum
    m_stackedWidget->addWidget(createNoProjectPage());   // Page::NoProject = 0
    m_stackedWidget->addWidget(createProjectPage());     // Page::Project = 1
    m_stackedWidget->addWidget(createChapterPage());     // Page::Chapter = 2
    m_stackedWidget->addWidget(createSectionPage());     // Page::Section = 3
    m_stackedWidget->addWidget(createPartPage());        // Page::Part = 4
    m_stackedWidget->addWidget(createEditorPage());      // Page::Editor = 5
    m_stackedWidget->addWidget(createMaterialPage());    // Page::Material = 6
    m_stackedWidget->addWidget(createCardPage());        // Page::Card = 7
    m_seriesPage = new SeriesPage(m_book);
    m_stackedWidget->addWidget(m_seriesPage);            // Page::Series = 8
    m_stackedWidget->addWidget(createEndpaperPage());    // Page::Endpaper = 9
    // The name and the order of the volumes show in the Navigator, as the title of the book
    connect(m_seriesPage, &SeriesPage::seriesChanged, this, &PropertiesPanel::bookChanged);
    connect(m_seriesPage, &SeriesPage::requestNewVolume, this,
            &PropertiesPanel::requestNewVolume);
    connect(m_seriesPage, &SeriesPage::requestOpenVolume, this,
            &PropertiesPanel::requestOpenVolume);

    mainLayout->addWidget(m_stackedWidget);
    setLayout(mainLayout);
}

QWidget* PropertiesPanel::createNoProjectPage() {
    QWidget* page = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(page);
    layout->setContentsMargins(11, 11, 11, 11);

    m_noProjectLabel = new QLabel(tr("Open a book to see its properties"), page);
    m_noProjectLabel->setAlignment(Qt::AlignCenter);
    m_noProjectLabel->setWordWrap(true);

    layout->addStretch(1);
    layout->addWidget(m_noProjectLabel);
    layout->addStretch(1);

    return page;
}

QWidget* PropertiesPanel::createProjectPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);

    // Book Information group
    QGroupBox* infoGroup = new QGroupBox(tr("Book Information"), scrollContent);
    QFormLayout* infoLayout = new QFormLayout(infoGroup);
    infoLayout->setSpacing(6);
    infoLayout->setContentsMargins(11, 11, 11, 11);

    // Type: its icon and its name, as the Dashboard shows them (showBookType())
    auto* typeRow = new QWidget(infoGroup);
    auto* typeLayout = new QHBoxLayout(typeRow);
    typeLayout->setContentsMargins(0, 0, 0, 0);
    typeLayout->setSpacing(6);
    m_projectTypeIcon = new QLabel(typeRow);
    m_projectTypeIcon->setObjectName(QStringLiteral("projectTypeIcon"));
    m_projectTypeLabel = new QLabel(typeRow);
    m_projectTypeLabel->setObjectName(QStringLiteral("projectTypeLabel"));
    m_projectTypeLabel->setWordWrap(true);
    typeLayout->addWidget(m_projectTypeIcon);
    typeLayout->addWidget(m_projectTypeLabel, 1);
    //: The row of the type of the book in the Properties panel. In Polish: Typ:
    infoLayout->addRow(tr("Type:"), typeRow);

    // The number of a volume of a series (showVolumeRow())
    m_projectVolumeLabel = new QLabel(infoGroup);
    m_projectVolumeLabel->setObjectName(QStringLiteral("projectVolumeLabel"));
    //: The row of the number of a volume of a series in the Properties panel. In Polish: Tom:
    infoLayout->addRow(tr("Volume:"), m_projectVolumeLabel);

    // Title
    m_projectTitleEdit = new QLineEdit(infoGroup);
    m_projectTitleEdit->setObjectName(QStringLiteral("projectTitleEdit"));
    m_projectTitleEdit->setToolTip(tr("Title of the book"));
    m_projectTitleEdit->setPlaceholderText(tr("Enter the title of the book"));
    infoLayout->addRow(tr("Title:"), m_projectTitleEdit);

    // Author
    m_projectAuthorEdit = new QLineEdit(infoGroup);
    m_projectAuthorEdit->setObjectName(QStringLiteral("projectAuthorEdit"));
    m_projectAuthorEdit->setToolTip(tr("Author name"));
    m_projectAuthorEdit->setPlaceholderText(tr("Enter author name"));
    infoLayout->addRow(tr("Author:"), m_projectAuthorEdit);

    // Language
    m_projectLanguageCombo = new QComboBox(infoGroup);
    m_projectLanguageCombo->setObjectName(QStringLiteral("projectLanguageCombo"));
    m_projectLanguageCombo->setToolTip(tr("Language of the book"));
    m_projectLanguageCombo->addItem(tr("English"), "en");
    m_projectLanguageCombo->addItem(tr("Polish"), "pl");
    m_projectLanguageCombo->addItem(tr("German"), "de");
    m_projectLanguageCombo->addItem(tr("French"), "fr");
    m_projectLanguageCombo->addItem(tr("Spanish"), "es");
    m_projectLanguageCombo->addItem(tr("Italian"), "it");
    m_projectLanguageCombo->addItem(tr("Portuguese"), "pt");
    m_projectLanguageCombo->addItem(tr("Russian"), "ru");
    m_projectLanguageCombo->addItem(tr("Chinese"), "zh");
    m_projectLanguageCombo->addItem(tr("Japanese"), "ja");
    infoLayout->addRow(tr("Language:"), m_projectLanguageCombo);

    // The style of the bibliography and of the entries of the sources: the book's own, or
    // that of the Settings
    m_projectBibliographyCombo = new QComboBox(infoGroup);
    m_projectBibliographyCombo->setObjectName(QStringLiteral("projectBibliographyCombo"));
    //: In Polish: Norma zapisu bibliografii i odnośników tej książki
    m_projectBibliographyCombo->setToolTip(
        tr("The style of the bibliography and of the references of this book"));
    //: The style of the bibliography of the book: PN-ISO 690, APA... In Polish: Bibliografia:
    infoLayout->addRow(tr("Bibliography:"), m_projectBibliographyCombo);

    // Genre
    m_projectGenreEdit = new QLineEdit(infoGroup);
    m_projectGenreEdit->setObjectName(QStringLiteral("projectGenreEdit"));
    m_projectGenreEdit->setToolTip(tr("Book genre (e.g., Fiction, Mystery, Romance)"));
    m_projectGenreEdit->setPlaceholderText(tr("Enter genre"));
    infoLayout->addRow(tr("Genre:"), m_projectGenreEdit);

    // Sections: the names of the three sections of the book, in its language, or none
    m_projectSectionsCombo = new SectionsComboBox(infoGroup);
    m_projectSectionsCombo->setObjectName(QStringLiteral("projectSectionsCombo"));
    // A long set of names does not widen the narrow panel: the field shows its beginning
    m_projectSectionsCombo->setSizeAdjustPolicy(
        QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_projectSectionsCombo->setMinimumContentsLength(10);
    infoLayout->addRow(tr("Sections:"), m_projectSectionsCombo);

    // The writer's own names, one below the other in the narrow panel
    m_projectSectionNames = new SectionNamesEdit(Qt::Vertical, infoGroup);
    m_projectSectionNames->setObjectName(QStringLiteral("projectSectionNames"));
    infoLayout->addRow(tr("Section names:"), m_projectSectionNames);
    infoLayout->setRowVisible(m_projectSectionNames, false);
    m_projectInfoLayout = infoLayout;

    layout->addWidget(infoGroup);

    // The writer's own fields of the book, under its information
    m_bookFieldsBox = new BookFieldsBox(m_book, scrollContent);
    connect(m_bookFieldsBox, &BookFieldsBox::requestNewField, this,
            &PropertiesPanel::requestNewOwnField);
    connect(m_bookFieldsBox, &BookFieldsBox::requestInsertField, this,
            &PropertiesPanel::requestInsertOwnField);
    connect(m_bookFieldsBox, &BookFieldsBox::requestSettings, this,
            &PropertiesPanel::requestFieldSettings);
    layout->addWidget(m_bookFieldsBox);

    // Statistics group
    QGroupBox* statsGroup = new QGroupBox(tr("Statistics"), scrollContent);
    QFormLayout* statsLayout = new QFormLayout(statsGroup);
    statsLayout->setSpacing(6);
    statsLayout->setContentsMargins(11, 11, 11, 11);

    // The main texts of the book: chapters, stories, poems... (updateProjectStatistics())
    m_projectChaptersLabel = new QLabel("0", statsGroup);
    m_projectChaptersTitle = new QLabel(statsGroup);
    statsLayout->addRow(m_projectChaptersTitle, m_projectChaptersLabel);

    // Total words of the main section
    m_projectWordsLabel = new QLabel("0", statsGroup);
    m_projectWordsLabel->setObjectName(QStringLiteral("projectWordsLabel"));
    statsLayout->addRow(tr("Total Words:"), m_projectWordsLabel);

    // Created date
    m_projectCreatedLabel = new QLabel("-", statsGroup);
    m_projectCreatedLabel->setToolTip(tr("Date when the book was created"));
    statsLayout->addRow(tr("Created:"), m_projectCreatedLabel);

    // Modified date
    m_projectModifiedLabel = new QLabel("-", statsGroup);
    m_projectModifiedLabel->setToolTip(tr("Date when the book was last changed"));
    statsLayout->addRow(tr("Modified:"), m_projectModifiedLabel);

    layout->addWidget(statsGroup);

    // Status group (element status statistics)
    QGroupBox* statusGroup = new QGroupBox(tr("Status"), scrollContent);
    QFormLayout* statusLayout = new QFormLayout(statusGroup);
    statusLayout->setSpacing(6);
    statusLayout->setContentsMargins(11, 11, 11, 11);

    // The text elements of the book of each status, of every kind
    m_projectDraftCountLabel = new QLabel("0", statusGroup);
    m_projectDraftCountLabel->setToolTip(tr("Number of elements with Draft status"));
    statusLayout->addRow(tr("Draft:"), m_projectDraftCountLabel);

    m_projectRevisionCountLabel = new QLabel("0", statusGroup);
    m_projectRevisionCountLabel->setToolTip(tr("Number of elements with Revision status"));
    statusLayout->addRow(tr("Revision:"), m_projectRevisionCountLabel);

    m_projectFinalCountLabel = new QLabel("0", statusGroup);
    m_projectFinalCountLabel->setToolTip(tr("Number of elements with Final status"));
    statusLayout->addRow(tr("Final:"), m_projectFinalCountLabel);

    layout->addWidget(statusGroup);

    // Add stretch at the bottom
    layout->addStretch(1);

    scrollArea->setWidget(scrollContent);

    // Set page layout
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);

    return page;
}

QWidget* PropertiesPanel::createChapterPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);

    // The element's information; its kind names the group and the tooltips
    // (populateChapterFields())
    QGroupBox* infoGroup = new QGroupBox(scrollContent);
    m_chapterInfoGroup = infoGroup;
    QFormLayout* infoLayout = new QFormLayout(infoGroup);
    infoLayout->setSpacing(6);
    infoLayout->setContentsMargins(11, 11, 11, 11);
    m_chapterInfoLayout = infoLayout;

    // Title
    m_chapterTitleEdit = new QLineEdit(infoGroup);
    m_chapterTitleEdit->setObjectName(QStringLiteral("chapterTitleEdit"));
    infoLayout->addRow(tr("Title:"), m_chapterTitleEdit);

    // Word count (read-only)
    m_chapterWordCountLabel = new QLabel("0", infoGroup);
    m_chapterWordCountLabel->setObjectName(QStringLiteral("chapterWordCountLabel"));
    infoLayout->addRow(tr("Word Count:"), m_chapterWordCountLabel);

    // Status
    m_chapterStatusCombo = new QComboBox(infoGroup);
    m_chapterStatusCombo->setObjectName(QStringLiteral("chapterStatusCombo"));
    m_chapterStatusCombo->addItem(tr("Draft"), "draft");
    m_chapterStatusCombo->addItem(tr("Revision"), "revision");
    m_chapterStatusCombo->addItem(tr("Final"), "final");
    infoLayout->addRow(tr("Status:"), m_chapterStatusCombo);

    // Its first page in a printed book (mirror margins): as its kind says, or the writer's
    // choice; the text of Auto names the kind's page (populateChapterFields())
    m_chapterFirstPage = new QComboBox(infoGroup);
    m_chapterFirstPage->setObjectName(QStringLiteral("chapterFirstPage"));
    m_chapterFirstPage->addItem(QString(), core::pageStartName(core::PageStart::Auto));
    //: The page a text starts on in a printed book. In Polish: Prawa
    m_chapterFirstPage->addItem(tr("Right"), core::pageStartName(core::PageStart::Right));
    //: In Polish: Lewa
    m_chapterFirstPage->addItem(tr("Left"), core::pageStartName(core::PageStart::Left));
    //: In Polish: Następna (lewa albo prawa)
    m_chapterFirstPage->addItem(tr("Next (left or right)"),
                                core::pageStartName(core::PageStart::Next));
    //: In Polish: Pierwsza strona:
    infoLayout->addRow(tr("First page:"), m_chapterFirstPage);

    // A spread starts on a left page, always; its pages in the book (populateChapterFields())
    m_spreadFirstPage = new QComboBox(infoGroup);
    m_spreadFirstPage->setObjectName(QStringLiteral("spreadFirstPage"));
    //: The page a spread starts on. In Polish: Lewa (zawsze)
    m_spreadFirstPage->addItem(tr("Left (always)"));
    m_spreadFirstPage->setEnabled(false);
    infoLayout->addRow(tr("First page:"), m_spreadFirstPage);
    //: Under the first page of a spread. In Polish: Lewa i prawa strona leżą obok siebie tylko
    //: wtedy, gdy rozkładówka zaczyna się na lewej.
    m_spreadFirstPageHint = new QLabel(tr("The left and the right page lie side by side only "
                                          "when the spread starts on the left one."),
                                       infoGroup);
    m_spreadFirstPageHint->setWordWrap(true);
    m_spreadFirstPageHint->setForegroundRole(QPalette::PlaceholderText);
    infoLayout->addRow(m_spreadFirstPageHint);
    m_chapterPagesLabel = new QLabel(infoGroup);
    m_chapterPagesLabel->setObjectName(QStringLiteral("chapterPagesLabel"));
    //: The pages of a spread in the book. In Polish: Strony w książce:
    infoLayout->addRow(tr("Pages in the book:"), m_chapterPagesLabel);

    layout->addWidget(infoGroup);

    // The settings of a spread in short; its card has them (showSpread())
    //: The group of the Properties panel with a spread. In Polish: Rozkładówka
    m_spreadGroup = new QGroupBox(tr("Spread"), scrollContent);
    m_spreadGroup->setObjectName(QStringLiteral("spreadGroup"));
    auto* spreadLayout = new QFormLayout(m_spreadGroup);
    spreadLayout->setSpacing(GROUP_SPACING);
    spreadLayout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    const auto addSpreadRow = [this, spreadLayout](const QString& label) {
        auto* value = new QLabel(m_spreadGroup);
        value->setWordWrap(true);
        value->setTextFormat(Qt::PlainText);
        spreadLayout->addRow(label, value);
        return value;
    };
    //: In Polish: Obraz:
    m_spreadPicture = addSpreadRow(tr("Picture:"));
    m_spreadPicture->setObjectName(QStringLiteral("spreadPictureLabel"));
    //: Where the picture of a spread lies. In Polish: Zajmuje:
    m_spreadArea = addSpreadRow(tr("Takes:"));
    //: How the picture fits its area. In Polish: Dopasowanie:
    m_spreadFit = addSpreadRow(tr("Fit:"));
    //: In Polish: Zapas na grzbiet:
    m_spreadGutter = addSpreadRow(tr("Room at the spine:"));
    //: In Polish: Ustawienia są na karcie, obok rozkładówki.
    auto* spreadHint = new QLabel(tr("The settings are on the card, beside the spread."),
                                  m_spreadGroup);
    spreadHint->setWordWrap(true);
    spreadHint->setForegroundRole(QPalette::PlaceholderText);
    spreadLayout->addRow(spreadHint);
    m_spreadGroup->hide();
    layout->addWidget(m_spreadGroup);

    // Where a clipping comes from (populateChapterFields())
    m_clippingOrigin = new ClippingOriginBox(m_book, scrollContent);
    connect(m_clippingOrigin, &ClippingOriginBox::requestRestore, this,
            &PropertiesPanel::requestClippingRestore);
    connect(m_clippingOrigin, &ClippingOriginBox::requestShowOrigin, this,
            &PropertiesPanel::requestClippingOrigin);
    layout->addWidget(m_clippingOrigin);

    // What the plot board says of a text of the main section (populateChapterFields())
    m_chapterPlot = new PlotFieldsBox(m_book, scrollContent);
    layout->addWidget(m_chapterPlot);

    // Notes group
    QGroupBox* notesGroup = new QGroupBox(tr("Notes"), scrollContent);
    m_chapterNotesGroup = notesGroup;
    QVBoxLayout* notesLayout = new QVBoxLayout(notesGroup);
    notesLayout->setSpacing(6);
    notesLayout->setContentsMargins(11, 11, 11, 11);

    m_chapterNotesEdit = new QTextEdit(notesGroup);
    m_chapterNotesEdit->setObjectName(QStringLiteral("chapterNotesEdit"));
    m_chapterNotesEdit->setPlaceholderText(tr("Enter notes..."));
    m_chapterNotesEdit->setMinimumHeight(100);
    m_chapterNotesEdit->setMaximumHeight(200);
    notesLayout->addWidget(m_chapterNotesEdit);

    layout->addWidget(notesGroup);

    // The materials about the element (populateChapterFields())
    m_chapterMaterials = createMaterialsBox(scrollContent);
    layout->addWidget(m_chapterMaterials);
    // The versions of the text: how many, the last one, and the commands of the File menu
    // for them (showVersions())
    //: The group of the Properties panel with the versions of a text. In Polish: Wersje
    m_chapterVersionsGroup = new QGroupBox(tr("Versions"), scrollContent);
    m_chapterVersionsGroup->setObjectName(QStringLiteral("chapterVersionsGroup"));
    auto* versionsLayout = new QVBoxLayout(m_chapterVersionsGroup);
    versionsLayout->setSpacing(6);
    versionsLayout->setContentsMargins(11, 11, 11, 11);
    m_versionsCountLabel = new QLabel(m_chapterVersionsGroup);
    m_versionsCountLabel->setObjectName(QStringLiteral("versionsCountLabel"));
    m_versionsCountLabel->setTextFormat(Qt::PlainText);
    m_versionsCountLabel->setWordWrap(true);
    versionsLayout->addWidget(m_versionsCountLabel);
    m_versionsLastLabel = new QLabel(m_chapterVersionsGroup);
    m_versionsLastLabel->setObjectName(QStringLiteral("versionsLastLabel"));
    m_versionsLastLabel->setTextFormat(Qt::PlainText);
    m_versionsLastLabel->setWordWrap(true);
    versionsLayout->addWidget(m_versionsLastLabel);
    // The buttons in two rows on a narrow panel
    auto* buttonRow = new QWidget(m_chapterVersionsGroup);
    auto* buttons = new FlowLayout(buttonRow, 6, 6);
    buttons->setContentsMargins(0, 0, 0, 0);
    //: The button of the group of the versions, as File > Save Version... In Polish: Zapisz
    //: wersję
    m_saveVersionButton = new QPushButton(tr("Save Version"), buttonRow);
    m_saveVersionButton->setObjectName(QStringLiteral("saveVersionButton"));
    //: The button of the group of the versions, as File > Version History... In Polish:
    //: Historia wersji...
    m_versionHistoryButton = new QPushButton(tr("Version History..."), buttonRow);
    m_versionHistoryButton->setObjectName(QStringLiteral("versionHistoryButton"));
    buttons->addWidget(m_saveVersionButton);
    buttons->addWidget(m_versionHistoryButton);
    versionsLayout->addWidget(buttonRow);
    connect(m_saveVersionButton, &QPushButton::clicked, this,
            [this]() { emit requestSaveVersion(m_versionsElementId); });
    connect(m_versionHistoryButton, &QPushButton::clicked, this,
            [this]() { emit requestVersionHistory(m_versionsElementId); });
    // Its settings: the gear at the end of the line of its title, as on the title bars of the
    // panels; Tab reaches it after the buttons
    m_versionSettingsButton = new QToolButton(m_chapterVersionsGroup);
    m_versionSettingsButton->setObjectName(QStringLiteral("versionSettingsButton"));
    m_versionSettingsButton->setAutoRaise(true);
    m_versionSettingsButton->setFixedSize(16, 16);
    //: The gear at the title of the group of the versions in the Properties panel: Settings >
    //: Editor > Versions. In Polish: Ustawienia wersji
    m_versionSettingsButton->setToolTip(tr("Version Settings"));
    m_versionSettingsButton->setAccessibleName(m_versionSettingsButton->toolTip());
    connect(m_versionSettingsButton, &QToolButton::clicked, this,
            &PropertiesPanel::requestVersionSettings);
    m_chapterVersionsGroup->installEventFilter(this);
    updateVersionIcons();
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &PropertiesPanel::updateVersionIcons);
    m_chapterVersionsGroup->hide();
    layout->addWidget(m_chapterVersionsGroup);
    m_chapterPageLayout = layout;

    // Add stretch at the bottom
    layout->addStretch(1);

    scrollArea->setWidget(scrollContent);

    // Set page layout
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);

    return page;
}

QWidget* PropertiesPanel::createSectionPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);

    // Section header
    m_sectionTitleLabel = new QLabel(scrollContent);
    m_sectionTitleLabel->setStyleSheet("font-weight: bold; font-size: 14px;");
    layout->addWidget(m_sectionTitleLabel);

    // Statistics group
    QGroupBox* statsGroup = new QGroupBox(tr("Statistics"), scrollContent);
    QFormLayout* statsLayout = new QFormLayout(statsGroup);
    statsLayout->setSpacing(6);
    statsLayout->setContentsMargins(11, 11, 11, 11);

    // The main texts of the main section (chapters, stories...); the front and the back
    // section count their elements (populateSectionFields())
    m_sectionChapterCountLabel = new QLabel("0", statsGroup);
    m_sectionChapterCountTitle = new QLabel(statsGroup);
    statsLayout->addRow(m_sectionChapterCountTitle, m_sectionChapterCountLabel);

    // Word count
    m_sectionWordCountLabel = new QLabel("0", statsGroup);
    m_sectionWordCountLabel->setToolTip(tr("Total word count in this section"));
    statsLayout->addRow(tr("Total Words:"), m_sectionWordCountLabel);

    layout->addWidget(statsGroup);

    // Status group
    QGroupBox* statusGroup = new QGroupBox(tr("Status Breakdown"), scrollContent);
    QFormLayout* statusLayout = new QFormLayout(statusGroup);
    statusLayout->setSpacing(6);
    statusLayout->setContentsMargins(11, 11, 11, 11);

    m_sectionDraftCountLabel = new QLabel("0", statusGroup);
    m_sectionDraftCountLabel->setToolTip(tr("Number of elements with Draft status"));
    statusLayout->addRow(tr("Draft:"), m_sectionDraftCountLabel);

    m_sectionRevisionCountLabel = new QLabel("0", statusGroup);
    m_sectionRevisionCountLabel->setToolTip(tr("Number of elements with Revision status"));
    statusLayout->addRow(tr("Revision:"), m_sectionRevisionCountLabel);

    m_sectionFinalCountLabel = new QLabel("0", statusGroup);
    m_sectionFinalCountLabel->setToolTip(tr("Number of elements with Final status"));
    statusLayout->addRow(tr("Final:"), m_sectionFinalCountLabel);

    layout->addWidget(statusGroup);

    // The materials about the section (showSectionMaterials())
    m_sectionMaterials = createMaterialsBox(scrollContent);
    layout->addWidget(m_sectionMaterials);

    // Add stretch at the bottom
    layout->addStretch(1);

    scrollArea->setWidget(scrollContent);

    // Set page layout
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);

    return page;
}

QWidget* PropertiesPanel::createPartPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);

    // Part header
    m_partTitleLabel = new QLabel(scrollContent);
    m_partTitleLabel->setStyleSheet("font-weight: bold; font-size: 14px;");
    layout->addWidget(m_partTitleLabel);

    // Statistics group
    QGroupBox* statsGroup = new QGroupBox(tr("Statistics"), scrollContent);
    QFormLayout* statsLayout = new QFormLayout(statsGroup);
    statsLayout->setSpacing(6);
    statsLayout->setContentsMargins(11, 11, 11, 11);

    // The main texts of the book in the part: chapters, stories... (populatePartFields())
    m_partChapterCountLabel = new QLabel("0", statsGroup);
    m_partChapterCountTitle = new QLabel(statsGroup);
    statsLayout->addRow(m_partChapterCountTitle, m_partChapterCountLabel);

    // Word count
    m_partWordCountLabel = new QLabel("0", statsGroup);
    statsLayout->addRow(tr("Total Words:"), m_partWordCountLabel);

    layout->addWidget(statsGroup);

    // Status group
    QGroupBox* statusGroup = new QGroupBox(tr("Status Breakdown"), scrollContent);
    QFormLayout* statusLayout = new QFormLayout(statusGroup);
    statusLayout->setSpacing(6);
    statusLayout->setContentsMargins(11, 11, 11, 11);

    m_partDraftCountLabel = new QLabel("0", statusGroup);
    m_partDraftCountLabel->setToolTip(tr("Number of elements with Draft status"));
    statusLayout->addRow(tr("Draft:"), m_partDraftCountLabel);

    m_partRevisionCountLabel = new QLabel("0", statusGroup);
    m_partRevisionCountLabel->setToolTip(tr("Number of elements with Revision status"));
    statusLayout->addRow(tr("Revision:"), m_partRevisionCountLabel);

    m_partFinalCountLabel = new QLabel("0", statusGroup);
    m_partFinalCountLabel->setToolTip(tr("Number of elements with Final status"));
    statusLayout->addRow(tr("Final:"), m_partFinalCountLabel);

    layout->addWidget(statusGroup);

    // The materials about the part (showPartMaterials())
    m_partMaterials = createMaterialsBox(scrollContent);
    layout->addWidget(m_partMaterials);

    // Add stretch at the bottom
    layout->addStretch(1);

    scrollArea->setWidget(scrollContent);

    // Set page layout
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);

    return page;
}

QWidget* PropertiesPanel::createEditorPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);

    // Editor header showing "Selection" or "Document"
    m_editorTitleLabel = new QLabel(scrollContent);
    m_editorTitleLabel->setStyleSheet("font-weight: bold; font-size: 14px;");
    m_editorTitleLabel->setText(tr("Document Statistics"));
    layout->addWidget(m_editorTitleLabel);

    // Statistics group
    QGroupBox* statsGroup = new QGroupBox(tr("Statistics"), scrollContent);
    QFormLayout* statsLayout = new QFormLayout(statsGroup);
    statsLayout->setSpacing(6);
    statsLayout->setContentsMargins(11, 11, 11, 11);

    // Word count
    m_editorWordCountLabel = new QLabel("0", statsGroup);
    m_editorWordCountLabel->setObjectName(QStringLiteral("editorWordCount"));
    m_editorWordCountLabel->setToolTip(tr("Number of words"));
    statsLayout->addRow(tr("Words:"), m_editorWordCountLabel);

    // Character count (with spaces)
    m_editorCharCountLabel = new QLabel("0", statsGroup);
    m_editorCharCountLabel->setObjectName(QStringLiteral("editorCharCount"));
    m_editorCharCountLabel->setToolTip(tr("Number of characters including spaces"));
    statsLayout->addRow(tr("Characters:"), m_editorCharCountLabel);

    // Character count (without spaces)
    m_editorCharNoSpaceLabel = new QLabel("0", statsGroup);
    m_editorCharNoSpaceLabel->setObjectName(QStringLiteral("editorCharNoSpace"));
    m_editorCharNoSpaceLabel->setToolTip(tr("Number of characters excluding spaces"));
    statsLayout->addRow(tr("Characters (no spaces):"), m_editorCharNoSpaceLabel);

    // Paragraph count
    m_editorParagraphCountLabel = new QLabel("0", statsGroup);
    m_editorParagraphCountLabel->setObjectName(QStringLiteral("editorParagraphCount"));
    m_editorParagraphCountLabel->setToolTip(tr("Number of paragraphs"));
    statsLayout->addRow(tr("Paragraphs:"), m_editorParagraphCountLabel);

    // Reading time
    m_editorReadingTimeLabel = new QLabel(utils::readingTimeText(0), statsGroup);
    m_editorReadingTimeLabel->setObjectName(QStringLiteral("editorReadingTime"));
    m_editorReadingTimeLabel->setToolTip(tr("Estimated reading time at %1 words per minute")
                                             .arg(core::READING_WORDS_PER_MINUTE));
    statsLayout->addRow(tr("Reading time:"), m_editorReadingTimeLabel);

    layout->addWidget(statsGroup);
    // Under the counts of a text of the book, the group of its versions, the card whose name
    // the cursor is in and the cards of its paragraph; the Chapter page of the text in front
    // has them as well (placeTextGroups())
    m_editorPageLayout = layout;
    m_cursorCard = new CursorCardBox(m_book, scrollContent);
    layout->addWidget(m_cursorCard);
    connect(m_cursorCard, &CursorCardBox::requestOpenCard, this,
            &PropertiesPanel::requestOpenCard);
    connect(m_cursorCard, &CursorCardBox::requestSettings, this,
            &PropertiesPanel::requestCardSettings);
    connect(m_cursorCard, &CursorCardBox::requestSelectCard, this,
            &PropertiesPanel::requestSelectCard);
    connect(m_cursorCard, &CursorCardBox::cardAdded, this, &PropertiesPanel::cardAdded);
    connect(m_cursorCard, &CursorCardBox::relationAdded, this, &PropertiesPanel::relationAdded);
    // Then the cards linked with the paragraph at the cursor of a chapter
    m_paragraphCards = new ParagraphCardsBox(m_book, scrollContent);
    layout->addWidget(m_paragraphCards);
    connect(m_paragraphCards, &ParagraphCardsBox::requestOpenCard, this,
            &PropertiesPanel::requestOpenCard);
    connect(m_paragraphCards, &ParagraphCardsBox::requestLink, this,
            &PropertiesPanel::requestLinkParagraphCard);

    // Add stretch at the bottom
    layout->addStretch(1);

    scrollArea->setWidget(scrollContent);

    // Set page layout
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);

    return page;
}

QWidget* PropertiesPanel::createMaterialPage() {
    QWidget* page = new QWidget();

    // Use scroll area for long content
    QScrollArea* scrollArea = new QScrollArea();
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    QWidget* scrollContent = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(11);
    m_materialPage = new MaterialPage(m_book, scrollContent);
    layout->addWidget(m_materialPage);
    connect(m_materialPage, &MaterialPage::requestPreview, this,
            &PropertiesPanel::requestPreview);
    connect(m_materialPage, &MaterialPage::requestOpenWithSystem, this,
            &PropertiesPanel::requestOpenWithSystem);
    connect(m_materialPage, &MaterialPage::requestOpenLink, this,
            &PropertiesPanel::requestOpenLink);
    connect(m_materialPage, &MaterialPage::requestOpenCard, this,
            &PropertiesPanel::requestOpenMaterialCard);
    connect(m_materialPage, &MaterialPage::requestSourceSettings, this,
            &PropertiesPanel::requestSourceSettings);
    connect(m_materialPage, &MaterialPage::requestOpenInBrowser, this,
            &PropertiesPanel::requestOpenInBrowser);
    connect(m_materialPage, &MaterialPage::requestSaveCopy, this,
            &PropertiesPanel::requestSaveCopy);
    connect(m_materialPage, &MaterialPage::changed, this, &PropertiesPanel::materialChanged);
    connect(m_materialPage, &MaterialPage::message, this, &PropertiesPanel::message);
    // The Navigator shows the new title
    connect(m_materialPage, &MaterialPage::titleChanged, this,
            &PropertiesPanel::chapterStatusChanged);

    scrollArea->setWidget(scrollContent);
    QVBoxLayout* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);
    return page;
}

QWidget* PropertiesPanel::createCardPage() {
    auto* page = new QWidget();
    auto* scrollArea = new QScrollArea(page);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    auto* scrollContent = new QWidget();
    auto* layout = new QVBoxLayout(scrollContent);
    layout->setContentsMargins(11, 11, 11, 11);
    m_cardPage = new CardPage(m_book, false, scrollContent);
    layout->addWidget(m_cardPage);
    connect(m_cardPage, &CardPage::requestOpenCard, this, &PropertiesPanel::requestOpenCard);
    connect(m_cardPage, &CardPage::requestSettings, this, &PropertiesPanel::requestCardSettings);
    connect(m_cardPage, &CardPage::requestNameWindow, this,
            &PropertiesPanel::requestCardNameWindow);
    connect(m_cardPage, &CardPage::materialAdded, this, &PropertiesPanel::cardMaterialAdded);
    connect(m_cardPage, &CardPage::requestSelectCard, this, &PropertiesPanel::requestSelectCard);
    connect(m_cardPage, &CardPage::cardAdded, this, &PropertiesPanel::cardAdded);
    connect(m_cardPage, &CardPage::relationAdded, this, &PropertiesPanel::relationAdded);
    connect(m_cardPage, &CardPage::requestAddMaterials, this,
            &PropertiesPanel::requestAddCardMaterials);
    // The Navigator and the tab of the full card show the new name
    connect(m_cardPage, &CardPage::titleChanged, this, &PropertiesPanel::chapterStatusChanged);
    scrollArea->setWidget(scrollContent);
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->addWidget(scrollArea);
    return page;
}

LinkedMaterialsBox* PropertiesPanel::createMaterialsBox(QWidget* parent) {
    auto* box = new LinkedMaterialsBox(m_book, parent);
    connect(box, &LinkedMaterialsBox::requestOpenMaterial, this,
            &PropertiesPanel::requestOpenMaterial);
    return box;
}

void PropertiesPanel::connectSignals() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::connectSignals()");

    auto& pm = m_book;

    // Connect to ProjectManager signals
    connect(&pm, &core::ProjectManager::projectOpened,
            this, &PropertiesPanel::onProjectOpened);
    connect(&pm, &core::ProjectManager::projectClosed,
            this, &PropertiesPanel::onProjectClosed);

    // Connect project field changes
    connect(m_projectTitleEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onProjectTitleChanged);
    connect(m_projectAuthorEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onProjectAuthorChanged);
    connect(m_projectLanguageCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PropertiesPanel::onProjectLanguageChanged);
    connect(m_projectGenreEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onProjectGenreChanged);
    connect(m_projectBibliographyCombo, &QComboBox::activated, this, [this]() {
        if (m_isUpdating || m_book.isReadOnly()) {
            return;
        }
        const QString style = m_projectBibliographyCombo->currentData().toString();
        if (!m_book.setBookBibliographyStyle(style)) {
            //: In Polish: Nie zapisano normy bibliografii
            dialogs::MessageDialog::warning(this, tr("Bibliography Style Not Saved"),
                                            tr("Failed to save changes."));
        }
        populateBibliographyStyle();
    });
    // The style of the Settings changes the first choice, the book's style the one chosen
    connect(&m_book, &core::ProjectManager::sourcesChanged, this, [this]() {
        if (m_book.book() != nullptr) {
            populateBibliographyStyle();
        }
    });
    connect(m_projectSectionsCombo, &QComboBox::currentIndexChanged,
            this, &PropertiesPanel::onProjectSectionsChanged);
    connect(m_projectSectionNames, &SectionNamesEdit::editingFinished,
            this, &PropertiesPanel::onProjectSectionNamesChanged);

    // Connect chapter field changes
    connect(m_chapterTitleEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onChapterTitleChanged);
    connect(m_chapterStatusCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PropertiesPanel::onChapterStatusChanged);
    connect(m_chapterFirstPage, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PropertiesPanel::onChapterFirstPageChanged);

    // Notes are saved on focus lost via eventFilter (not on every keystroke)
    m_chapterNotesEdit->installEventFilter(this);

    // A version kept, renamed or deleted, and another theme, show in the group of the versions
    connect(&pm, &core::ProjectManager::versionsChanged, this, [this](const QString& elementId) {
        if (elementId == m_versionsElementId) {
            refreshVersions();
        }
    });
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged, this,
            &PropertiesPanel::refreshVersions);
    // The names of the cards change in the book's dictionary, and the cards of the paragraph
    // with the links
    connect(&pm, &core::ProjectManager::bookDictionaryChanged, this,
            &PropertiesPanel::updateCursorCard);
    connect(&pm, &core::ProjectManager::linksChanged, this, &PropertiesPanel::updateCursorCard);
    // A spread changed on its card: its group here
    connect(&pm, &core::ProjectManager::spreadChanged, this, [this](const QString& elementId) {
        const core::ProjectElement* element = m_book.findElement(elementId);
        if (elementId == m_currentChapterId && currentPage() == Page::Chapter &&
            element != nullptr) {
            showSpread(*element);
        }
    });
}

void PropertiesPanel::showProjectProperties() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showProjectProperties()");

    m_currentChapterId.clear();
    populateProjectFields();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Project));
}

void PropertiesPanel::editProjectProperties() {
    showProjectProperties();
    // The page shows the title also when it was scrolled down
    for (QWidget* widget = m_projectTitleEdit->parentWidget(); widget != nullptr;
         widget = widget->parentWidget()) {
        if (auto* area = qobject_cast<QScrollArea*>(widget)) {
            area->ensureWidgetVisible(m_projectTitleEdit);
            break;
        }
    }
    m_projectTitleEdit->setFocus(Qt::OtherFocusReason);
}

void PropertiesPanel::showChapterProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showChapterProperties() - Element: {}", elementId.toStdString());

    // A material has its card, and so has a character, a location or an item
    const auto& pm = m_book;
    if (const core::ProjectElement* element = pm.findElement(elementId);
        element != nullptr && core::ProjectManager::isMaterial(*element)) {
        showMaterialProperties(elementId);
        return;
    }
    if (const core::ProjectElement* element = pm.findElement(elementId);
        element != nullptr && core::ProjectManager::isCard(*element)) {
        showCardProperties(elementId);
        return;
    }

    m_currentChapterId = elementId;
    placeTextGroups(m_chapterPageLayout);
    populateChapterFields(elementId);
    // The chapter in front has the cards at its cursor here too
    updateCursorCard();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Chapter));
}

void PropertiesPanel::showMaterialProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showMaterialProperties() - Element: {}",
                 elementId.toStdString());

    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    m_materialPage->showMaterial(elementId);
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Material));
}

void PropertiesPanel::showCardProperties(const QString& elementId) {
    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    m_cardPage->showCard(elementId);
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Card));
}

void PropertiesPanel::showSeriesProperties() {
    if (!m_book.isSeries()) {
        showProjectProperties();
        return;
    }
    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    m_seriesPage->refresh();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Series));
}

void PropertiesPanel::showEndpaperProperties(const QString& side) {
    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    m_endpaperSide = side;
    populateEndpaper();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Endpaper));
}

QWidget* PropertiesPanel::createEndpaperPage() {
    auto* page = new QWidget();
    page->setObjectName(QStringLiteral("propertiesEndpaperPage"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    layout->setSpacing(PAGE_MARGIN);
    m_endpaperTitle = new QLabel(page);
    m_endpaperTitle->setObjectName(QStringLiteral("propertiesEndpaperTitle"));
    m_endpaperTitle->setWordWrap(true);
    layout->addWidget(m_endpaperTitle);
    //: The group of the Properties of an endpaper chosen on the plan of the cover. In Polish:
    //: Wypełnienie
    auto* group = new QGroupBox(tr("Fill"), page);
    auto* form = new QFormLayout(group);
    m_endpaperFill = new QLabel(group);
    m_endpaperFill->setObjectName(QStringLiteral("propertiesEndpaperFill"));
    m_endpaperFill->setWordWrap(true);
    m_endpaperFill->setTextInteractionFlags(Qt::TextSelectableByMouse);
    //: How an endpaper is filled, in its Properties. In Polish: Ustawione:
    form->addRow(tr("Set:"), m_endpaperFill);
    //: Under the fill of an endpaper in its Properties. In Polish: Ustawienia są na planie,
    //: obok rozkładówki.
    auto* hint = new QLabel(tr("The settings are on the plan, beside the spread."), group);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    form->addRow(hint);
    layout->addWidget(group);
    layout->addStretch();
    // A change on the plan shows here at once
    connect(&m_book, &core::ProjectManager::coverPartsChanged, this, [this]() {
        if (currentPage() == Page::Endpaper) {
            populateEndpaper();
        }
    });
    return page;
}

void PropertiesPanel::populateEndpaper() {
    const bool front = m_endpaperSide == QLatin1String(CoverPlan::FRONT_ENDPAPER);
    const core::CoverParts parts = m_book.coverParts();
    const core::Endpaper& shown = front ? parts.front : parts.backShown();
    const QString name = front
                             //: The endpaper between the cover and the first page, in its
                             //: Properties. In Polish: Wyklejka przednia
                             ? tr("Front endpaper")
                             //: In Polish: Wyklejka tylna
                             : tr("Back endpaper");
    const QString pages = front
                              //: What the front endpaper is, under its name in its Properties.
                              //: In Polish: rozkładówka: przyklejona do okładki i wolna karta
                              ? tr("spread: pasted to the cover and the free leaf")
                              //: In Polish: rozkładówka: wolna karta i przyklejona do okładki
                              : tr("spread: the free leaf and pasted to the cover");
    m_endpaperTitle->setText(QStringLiteral("<b>%1</b><br><small>%2</small>")
                                 .arg(name.toHtmlEscaped(), pages.toHtmlEscaped()));
    const core::ProjectElement* picture =
        shown.picture.isEmpty() ? nullptr : m_book.findElement(shown.picture);
    QString fill = CoverNames::fillSummary(shown, picture != nullptr ? picture->title
                                                                     : QString());
    if (!front && parts.back.sameAsFront) {
        //: The fill of the back endpaper filled as the front one, in its Properties: %1 the
        //: fill. In Polish: %1 (tak jak przednia)
        fill = tr("%1 (same as the front one)").arg(fill);
    }
    m_endpaperFill->setText(fill);
}

void PropertiesPanel::focusFirstField() {
    switch (currentPage()) {
        case Page::Project:
            focusInPage(m_projectTitleEdit);
            break;
        case Page::Chapter:
            focusInPage(m_chapterTitleEdit);
            break;
        case Page::Material:
            focusTitle(m_materialPage->titleEdit());
            break;
        case Page::Card:
            focusTitle(m_cardPage->nameEdit());
            break;
        case Page::Series:
            m_seriesPage->focusName();
            break;
        // A section or a part has no field: its materials
        case Page::Section:
            focusMaterials(m_sectionMaterials);
            break;
        case Page::Part:
            focusMaterials(m_partMaterials);
            break;
        default:
            // The editor's counts only (the paragraph is the Paragraph and Styles panel's), and
            // no book: no field
            break;
    }
}

void PropertiesPanel::showNoProject() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showNoProject()");

    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::NoProject));
}

void PropertiesPanel::showSectionProperties(const QString& sectionType) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showSectionProperties() - Section: {}", sectionType.toStdString());

    m_currentChapterId.clear();
    m_currentPartId.clear();
    m_currentSectionType = sectionType;
    populateSectionFields(sectionType);
    showSectionMaterials();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Section));
}

void PropertiesPanel::showPartProperties(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showPartProperties() - Part: {}", partId.toStdString());

    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId = partId;
    populatePartFields(partId);
    showPartMaterials();
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Part));
}

void PropertiesPanel::showEditorProperties() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showEditorProperties()");

    m_currentChapterId.clear();
    m_currentSectionType.clear();
    m_currentPartId.clear();
    updateEditorStatistics();
    updateCursorCard();
    // A text of the book in front has its versions under its counts, as the Navigator's
    // choice of it has them
    placeTextGroups(m_editorPageLayout);
    const QString textId = m_activeEditorPanel != nullptr
                               ? m_activeEditorPanel->property("elementId").toString()
                               : QString();
    showVersions(textId);
    m_stackedWidget->setCurrentIndex(static_cast<int>(Page::Editor));
}

void PropertiesPanel::placeTextGroups(QVBoxLayout* layout) {
    const std::initializer_list<QWidget*> groups{m_chapterVersionsGroup, m_cursorCard,
                                                 m_paragraphCards};
    if (layout == nullptr || std::all_of(groups.begin(), groups.end(), [layout](QWidget* group) {
            return layout->indexOf(group) >= 0;
        })) {
        return;
    }
    for (QVBoxLayout* other : {m_chapterPageLayout, m_editorPageLayout}) {
        for (QWidget* group : groups) {
            if (other != nullptr) {
                other->removeWidget(group);
            }
        }
    }
    // In this order, over the stretch at the bottom of the page
    int at = layout->count() - 1;
    for (QWidget* group : groups) {
        layout->insertWidget(at++, group);
    }
}

void PropertiesPanel::setActiveEditor(EditorPanel* editorPanel) {
    auto& logger = core::Logger::getInstance();

    // Disconnect from previous editor
    disconnectFromEditor();

    m_activeEditorPanel = editorPanel;
    // An own field goes in a text of the book in front
    m_bookFieldsBox->setCanInsert(editorPanel != nullptr && editorPanel->isBookText());

    if (!editorPanel) {
        logger.debug("PropertiesPanel::setActiveEditor() - Disconnected from editor");
        // The cards at the cursor of the Chapter page leave with the text
        updateCursorCard();
        // The counts were of the document that left the front: without one the panel shows
        // the book, as before a document was opened (the status bar shows no counts then)
        if (currentPage() == Page::Editor) {
            if (m_book.isProjectOpen()) {
                showProjectProperties();
            } else {
                showNoProject();
            }
        }
        return;
    }

    logger.debug("PropertiesPanel::setActiveEditor() - Connected to editor panel");

    // Get the BookEditor from EditorPanel
    editor::BookEditor* bookEditor = editorPanel->getBookEditor();
    if (!bookEditor) {
        logger.warn("PropertiesPanel::setActiveEditor() - EditorPanel has no BookEditor");
        return;
    }
    // Connect to BookEditor signals
    connect(bookEditor, &editor::BookEditor::selectionChanged,
            this, &PropertiesPanel::onEditorSelectionChanged);
    connect(bookEditor, &editor::BookEditor::cursorPositionChanged,
            this, &PropertiesPanel::onEditorCursorChanged);
    // Typing changes the counts without a cursor signal
    connect(bookEditor, &editor::BookEditor::contentChanged,
            this, &PropertiesPanel::onEditorCursorChanged);
    // So do new rules of counting, without an edit
    connect(bookEditor, &editor::BookEditor::countsChanged,
            this, &PropertiesPanel::onEditorCursorChanged);

    // Show editor properties and update stats
    showEditorProperties();
}

void PropertiesPanel::disconnectFromEditor() {
    if (!m_activeEditorPanel) {
        return;
    }

    editor::BookEditor* bookEditor = m_activeEditorPanel->getBookEditor();
    if (bookEditor) {
        disconnect(bookEditor, &editor::BookEditor::selectionChanged,
                   this, &PropertiesPanel::onEditorSelectionChanged);
        disconnect(bookEditor, &editor::BookEditor::cursorPositionChanged,
                   this, &PropertiesPanel::onEditorCursorChanged);
        disconnect(bookEditor, &editor::BookEditor::contentChanged,
                   this, &PropertiesPanel::onEditorCursorChanged);
        disconnect(bookEditor, &editor::BookEditor::countsChanged,
                   this, &PropertiesPanel::onEditorCursorChanged);
    }

    m_activeEditorPanel = nullptr;
}

PropertiesPanel::Page PropertiesPanel::currentPage() const {
    return static_cast<Page>(m_stackedWidget->currentIndex());
}

void PropertiesPanel::refresh() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::refresh()");

    const auto& pm = m_book;
    Page currentPage = static_cast<Page>(m_stackedWidget->currentIndex());

    switch (currentPage) {
        case Page::Project:
            populateProjectFields();
            break;
        case Page::Chapter:
            // An element deleted from the book leaves the panel to the book
            if (pm.findElement(m_currentChapterId)) {
                populateChapterFields(m_currentChapterId);
            } else {
                showProjectProperties();
            }
            break;
        case Page::Section:
            if (!m_currentSectionType.isEmpty()) {
                populateSectionFields(m_currentSectionType);
                showSectionMaterials();
            }
            break;
        case Page::Part:
            refreshPart();
            break;
        case Page::Editor:
            updateEditorStatistics();
            updateCursorCard();
            break;
        case Page::Material:
            // A material deleted from the book leaves the panel to the book
            if (pm.findElement(m_materialPage->elementId())) {
                m_materialPage->refresh();
            } else {
                showProjectProperties();
            }
            break;
        case Page::Card:
            refreshCard();
            break;
        case Page::Series:
            showSeriesProperties();  // the book's, after the last volume but one went
            break;
        case Page::Endpaper:
            populateEndpaper();
            break;
        default:
            break;  // No project: nothing to refresh
    }
}

void PropertiesPanel::refreshPart() {
    if (m_book.findElement(m_currentPartId) != nullptr) {
        populatePartFields(m_currentPartId);
        showPartMaterials();
    } else {
        showProjectProperties();
    }
}

void PropertiesPanel::refreshCard() {
    // A card deleted from the book leaves the panel to the book, as a material does
    if (m_book.findElement(m_cardPage->elementId()) != nullptr) {
        m_cardPage->refresh();
    } else {
        showProjectProperties();
    }
}

void PropertiesPanel::refreshMaterial(const QString& elementId) {
    switch (currentPage()) {
        case Page::Material:
            if (m_materialPage->elementId() == elementId) {
                m_materialPage->refresh();
            }
            break;
        case Page::Chapter:
            m_chapterMaterials->refresh();
            break;
        case Page::Section:
            m_sectionMaterials->refresh();
            break;
        case Page::Part:
            m_partMaterials->refresh();
            break;
        default:
            break;  // The other pages show no materials
    }
}

void PropertiesPanel::updateWordCounts() {
    const auto& pm = m_book;
    if (!pm.isProjectOpen()) {
        return;
    }
    switch (currentPage()) {
        case Page::Project:
            updateProjectStatistics();
            break;
        case Page::Chapter:
            if (pm.findElement(m_currentChapterId)) {
                m_chapterWordCountLabel->setText(numberText(pm.wordCount(m_currentChapterId)));
            }
            break;
        case Page::Section:
            if (!m_currentSectionType.isEmpty()) {
                populateSectionFields(m_currentSectionType);
            }
            break;
        case Page::Part:
            if (pm.findElement(m_currentPartId)) {
                populatePartFields(m_currentPartId);
            }
            break;
        case Page::Series:
            showSeriesProperties();
            break;
        default:
            break;  // No counts of the book
    }
}

void PropertiesPanel::onProjectOpened(const QString& projectPath) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::onProjectOpened() - Path: {}", projectPath.toStdString());

    showProjectProperties();
}

void PropertiesPanel::onProjectClosed() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::onProjectClosed()");

    // A file opened outside the book stays open in the editor
    if (m_activeEditorPanel) {
        showEditorProperties();
    } else {
        showNoProject();
    }
}

void PropertiesPanel::onProjectTitleChanged() {
    if (m_isUpdating) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::ProjectBook* book = pm.book();
    if (!book || pm.isReadOnly()) return;  // a book open read-only keeps its fields

    QString newTitle = m_projectTitleEdit->text().trimmed();
    if (newTitle.isEmpty()) {
        // Restore original value
        m_projectTitleEdit->setText(book->title);
        return;
    }
    if (newTitle == book->title) return;

    logger.info("PropertiesPanel: Project title changed to: {}", newTitle.toStdString());
    book->title = newTitle;
    pm.setDirty(true);
    emit bookChanged();  // the Navigator shows the new title
}

void PropertiesPanel::onProjectAuthorChanged() {
    if (m_isUpdating) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::ProjectBook* book = pm.book();
    if (!book || pm.isReadOnly()) return;

    QString newAuthor = m_projectAuthorEdit->text().trimmed();
    if (newAuthor == book->author) return;

    logger.info("PropertiesPanel: Project author changed to: {}", newAuthor.toStdString());
    book->author = newAuthor;
    pm.setDirty(true);
    emit bookChanged();  // the fields of the author show the new one
}

void PropertiesPanel::onProjectLanguageChanged(int index) {
    if (m_isUpdating) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::ProjectBook* book = pm.book();
    if (!book || pm.isReadOnly()) return;

    QString langCode = m_projectLanguageCombo->itemData(index).toString();
    if (langCode == book->language) return;

    logger.info("PropertiesPanel: Project language changed to: {}", langCode.toStdString());
    book->language = langCode;
    pm.setDirty(true);

    // The names of the sets, and of the sections, are in the language of the book
    m_isUpdating = true;
    populateBookSections(*book);
    m_isUpdating = false;
    emit bookChanged();
    emit bookLanguageChanged(langCode);  // the spelling of the book follows its language
}

void PropertiesPanel::onProjectGenreChanged() {
    if (m_isUpdating) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::ProjectBook* book = pm.book();
    if (!book || pm.isReadOnly()) return;

    QString newGenre = m_projectGenreEdit->text().trimmed();
    if (newGenre == book->genre) return;

    logger.info("PropertiesPanel: Project genre changed to: {}", newGenre.toStdString());
    book->genre = newGenre;
    pm.setDirty(true);
}

void PropertiesPanel::onProjectSectionsChanged() {
    if (m_isUpdating) return;

    const core::ProjectBook* book = m_book.book();
    if (!book) return;

    const QString chosen = m_projectSectionsCombo->choice();
    core::BookSections sections = book->sections();
    if (chosen == QLatin1String(SectionsComboBox::NO_SECTIONS)) {
        sections.shown = false;  // the names stay for when the writer shows the sections again
    } else if (chosen == QLatin1String(core::ProjectBook::CUSTOM_SECTIONS)) {
        // The writer's names start as the names the sections have now
        sections = core::BookSections{true, chosen, m_projectSectionNames->names()};
    } else {
        sections = core::BookSections{true, chosen, {}};
    }
    showSectionNamesRow();

    core::Logger::getInstance().info("PropertiesPanel: Sections changed to: {}",
                                     chosen.toStdString());
    emit requestSections(sections);
}

void PropertiesPanel::onProjectSectionNamesChanged() {
    if (m_isUpdating) return;
    if (m_projectSectionsCombo->choice() != QLatin1String(core::ProjectBook::CUSTOM_SECTIONS)) {
        return;
    }
    if (!m_book.book()) return;

    emit requestSections(core::BookSections{
        true, QString::fromLatin1(core::ProjectBook::CUSTOM_SECTIONS),
        m_projectSectionNames->names()});
}

void PropertiesPanel::onChapterTitleChanged() {
    if (m_isUpdating) return;
    if (m_currentChapterId.isEmpty()) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectElement* element = pm.findElement(m_currentChapterId);
    if (!element) return;
    const QString previousTitle = element->title;

    QString newTitle = m_chapterTitleEdit->text().trimmed();
    if (newTitle.isEmpty()) {
        // Restore original value
        m_chapterTitleEdit->setText(previousTitle);
        return;
    }
    if (newTitle == previousTitle) return;

    logger.info("PropertiesPanel: Chapter title changed to: {}", newTitle.toStdString());

    // ProjectManager saves the project at once, and the title to the .kchapter file
    if (!pm.renameElement(m_currentChapterId, newTitle)) {
        m_chapterTitleEdit->setText(previousTitle);
        dialogs::MessageDialog::warning(this, tr("Rename Failed"), tr("Failed to save changes."));
        return;
    }

    // Notify Navigator to refresh the item's display title
    emit chapterStatusChanged(m_currentChapterId);
}

void PropertiesPanel::onChapterStatusChanged(int index) {
    if (m_isUpdating) return;
    if (m_currentChapterId.isEmpty()) return;

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectElement* element = pm.findElement(m_currentChapterId);
    if (!element) return;

    QString statusCode = m_chapterStatusCombo->itemData(index).toString();
    logger.info("PropertiesPanel: Chapter status changed to: {}", statusCode.toStdString());

    // ProjectManager saves the project at once, and a copy of the status to the .kchapter file
    if (!pm.setStatus(m_currentChapterId, statusCode)) {
        selectChapterStatus(core::ProjectManager::statusOf(*element));
        dialogs::MessageDialog::warning(this, tr("Status Change Failed"),
                                        tr("Failed to save changes."));
        return;
    }

    // Notify Navigator to refresh the item's display title (status suffix)
    emit chapterStatusChanged(m_currentChapterId);
}

void PropertiesPanel::onChapterFirstPageChanged(int index) {
    if (m_isUpdating || m_currentChapterId.isEmpty() || index < 0) {
        return;
    }

    // ProjectManager saves the project at once
    const core::PageStart start =
        core::pageStartFromName(m_chapterFirstPage->itemData(index).toString())
            .value_or(core::PageStart::Auto);
    const core::ProjectElement* element = m_book.findElement(m_currentChapterId);
    const core::PageStart before = element != nullptr ? element->firstPage : core::PageStart::Auto;
    if (!m_book.setFirstPage(m_currentChapterId, start)) {
        const bool wasUpdating = m_isUpdating;
        m_isUpdating = true;
        m_chapterFirstPage->setCurrentIndex(
            m_chapterFirstPage->findData(core::pageStartName(before)));
        m_isUpdating = wasUpdating;
        dialogs::MessageDialog::warning(this, tr("Change Failed"), tr("Failed to save changes."));
        return;
    }
    emit chapterFirstPageChanged(m_currentChapterId);
}

void PropertiesPanel::onChapterNotesChanged() {
    if (m_isUpdating) return;
    if (m_currentChapterId.isEmpty()) return;

    auto& pm = m_book;

    if (!pm.findElement(m_currentChapterId)) return;

    // Save to .kchapter file (called on focus lost via eventFilter); a book open read-only
    // keeps its notes
    if (pm.isReadOnly()) return;
    pm.setNotes(m_currentChapterId, m_chapterNotesEdit->toPlainText());
}

bool PropertiesPanel::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_chapterNotesEdit && event->type() == QEvent::FocusOut) {
        onChapterNotesChanged();  // Save notes on focus lost
    }
    // The gear follows the title of the group of the versions
    if (obj == m_chapterVersionsGroup) {
        switch (event->type()) {
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::FontChange:
        case QEvent::StyleChange:
        case QEvent::LayoutDirectionChange:
            placeVersionSettingsButton();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(obj, event);
}

void PropertiesPanel::populateBibliographyStyle() {
    const QSignalBlocker blocker(m_projectBibliographyCombo);
    m_projectBibliographyCombo->clear();
    //: The book follows the style of the Settings: %1 its name. In Polish: Jak w Ustawieniach
    //: (%1)
    m_projectBibliographyCombo->addItem(
        tr("As in the Settings (%1)")
            .arg(core::Bibliography::styleName(core::Bibliography::settingsStyle())),
        QString());
    for (const QString& style : core::Bibliography::styles()) {
        m_projectBibliographyCombo->addItem(core::Bibliography::styleName(style), style);
    }
    const int at = m_projectBibliographyCombo->findData(m_book.bookBibliographyStyle());
    m_projectBibliographyCombo->setCurrentIndex(std::max(at, 0));
}

void PropertiesPanel::populateProjectFields() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populateProjectFields()");

    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    const core::ProjectBook* book = pm.book();
    if (!project || !book) {
        logger.warn("PropertiesPanel: No project open, cannot populate fields");
        return;
    }

    // Set updating flag to prevent recursive updates
    m_isUpdating = true;

    // Populate fields
    showBookType(*project, *book);
    showVolumeRow(*project);
    m_projectTitleEdit->setText(book->title);
    m_projectAuthorEdit->setText(book->author);

    // Set language combo
    int langIndex = m_projectLanguageCombo->findData(book->language);
    if (langIndex >= 0) {
        m_projectLanguageCombo->setCurrentIndex(langIndex);
    } else {
        m_projectLanguageCombo->setCurrentIndex(0);  // Default to English
    }

    m_projectGenreEdit->setText(book->genre);
    m_bookFieldsBox->refresh();
    populateBookSections(*book);
    populateBibliographyStyle();

    // A book open read-only is read only, here too
    const bool readOnly = pm.isReadOnly();
    for (QLineEdit* field : {m_projectTitleEdit, m_projectAuthorEdit, m_projectGenreEdit}) {
        field->setReadOnly(readOnly);
    }
    m_projectLanguageCombo->setEnabled(!readOnly);
    m_projectBibliographyCombo->setEnabled(!readOnly);
    m_projectSectionsCombo->setEnabled(!readOnly);
    m_projectSectionNames->setEnabled(!readOnly);

    // Update statistics
    updateProjectStatistics();

    // Update dates
    m_projectCreatedLabel->setText(formatDate(project->created));
    m_projectModifiedLabel->setText(formatDate(project->modified));

    m_isUpdating = false;

    logger.debug("PropertiesPanel: Project fields populated");
}

void PropertiesPanel::showVolumeRow(const core::BookProject& project) {
    const bool series = project.books.size() > 1;
    const QLocale locale;
    if (auto* group = qobject_cast<QGroupBox*>(m_projectInfoLayout->parentWidget())) {
        //: The group of the Properties panel of a volume of a series. In Polish: Informacje o
        //: tomie
        group->setTitle(series ? tr("Volume Information") : tr("Book Information"));
    }
    //: The number of a volume of a series: %1 its number, %2 the volumes. In Polish: %1 z %2
    m_projectVolumeLabel->setText(tr("%1 of %2").arg(
        locale.toString(m_book.currentBookIndex() + 1), locale.toString(project.books.size())));
    m_projectInfoLayout->setRowVisible(m_projectVolumeLabel, series);
}

void PropertiesPanel::showBookType(const core::BookProject& project,
                                   const core::ProjectBook& book) {
    const auto& pm = m_book;
    auto& art = core::ArtProvider::getInstance();
    const core::BookTypeRegistry& types = core::ProjectManager::installedBookTypes();
    const core::BookTypePackage* package =
        project.type ? types.package(project.type->id) : nullptr;
    const bool missing = project.type && package == nullptr;
    const core::PackageCard* card = missing ? pm.packageCard(project.type->id) : nullptr;

    // The icons of the New Book window and of the Dashboard: a user project's, the type's, or
    // the one of the type on the book's card of it
    QString iconId;
    if (!project.type) {
        iconId = QStringLiteral("template.empty");
    } else if (package != nullptr && !package->icon.isEmpty()) {
        iconId = package->icon;
    } else if (card != nullptr && !card->icon.isEmpty()) {
        iconId = card->icon;
    } else {
        iconId = art.getGenreIconId(book.genre);
    }
    const int size = art.getIconSize(core::IconContext::Menu);
    const QIcon icon = art.getPackageIcon(iconId, card, core::IconContext::Menu);
    m_projectTypeIcon->setPixmap(
        icon.pixmap(QSize(size, size), missing ? QIcon::Disabled : QIcon::Normal));
    m_projectTypeIcon->setFixedSize(size, size);

    m_projectTypeLabel->setText(typeNameOf(types, project, card));
    // Greyed out, as the Dashboard shows a type the program does not have
    m_projectTypeLabel->setEnabled(!missing);
    m_projectTypeIcon->setEnabled(!missing);
    const QString why = readOnlyBookMessage(m_book);
    //: The tooltip of the type of the book in the Properties panel. In Polish: Typ książki:
    //: z niego pochodzą rodzaje jej elementów
    const QString toolTip =
        missing && !why.isEmpty() ? why : tr("The type of the book: the kinds of its elements "
                                             "come from it");
    m_projectTypeLabel->setToolTip(toolTip);
    m_projectTypeIcon->setToolTip(toolTip);
}

void PropertiesPanel::populateBookSections(const core::ProjectBook& book) {
    m_projectSectionsCombo->setLanguage(book.language);
    m_projectSectionsCombo->choose(SectionsComboBox::itemOf(book.sections()));

    // The fields of own names hold the names the sections have, in the language of the book
    QStringList names;
    for (core::BookPlace place : SECTION_PLACES) {
        names << book.sectionName(place);
    }
    m_projectSectionNames->setLanguage(book.language);
    m_projectSectionNames->setNames(names);
    showSectionNamesRow();
}

void PropertiesPanel::showSectionNamesRow() {
    m_projectInfoLayout->setRowVisible(
        m_projectSectionNames,
        m_projectSectionsCombo->choice() == QLatin1String(core::ProjectBook::CUSTOM_SECTIONS));
}

void PropertiesPanel::showChapterFirstPage(const core::ProjectElement& element) {
    // Auto names the page of its kind, or of the settings
    QString automatic;
    switch (core::ProjectManager::kindPageStartOf(element)) {
        case core::PageStart::Left:
            //: The page a text starts on, as its kind says: a left one. In Polish:
            //: Automatycznie (lewa)
            automatic = tr("Automatic (left)");
            break;
        case core::PageStart::Next:
            //: In Polish: Automatycznie (następna)
            automatic = tr("Automatic (next)");
            break;
        default:
            //: In Polish: Automatycznie (prawa)
            automatic = tr("Automatic (right)");
            break;
    }
    m_chapterFirstPage->setItemText(0, automatic);
    m_chapterFirstPage->setCurrentIndex(
        std::max(0, m_chapterFirstPage->findData(core::pageStartName(element.firstPage))));
}

void PropertiesPanel::setPageNumbers(const BookPageNumbers* pages) {
    m_pageNumbers = pages;
    if (pages != nullptr) {
        connect(pages, &BookPageNumbers::counted, this, [this]() {
            if (currentPage() == Page::Chapter) {
                showChapterPages();
            }
        });
    }
}

void PropertiesPanel::showSpread(const core::ProjectElement& element) {
    const core::SpreadData spread = core::ProjectManager::spreadOf(element);
    const core::ProjectElement* picture =
        spread.picture.isEmpty() ? nullptr : m_book.findElement(spread.picture);
    QString pictureName;
    if (picture == nullptr) {
        //: A spread without a picture. In Polish: brak
        pictureName = tr("none");
    } else {
        pictureName = picture->title.isEmpty() ? picture->file : picture->title;
    }
    m_spreadPicture->setText(pictureName);
    m_spreadArea->setText(spread.toEdges()
                              //: In Polish: do krawędzi papieru
                              ? tr("to the edges of the paper")
                              //: In Polish: w marginesach
                              : tr("within the margins"));
    m_spreadFit->setText(spread.fills()
                             //: In Polish: wypełnij
                             ? tr("fill")
                             //: In Polish: cały obraz
                             : tr("the whole picture"));
    m_spreadGutter->setText(lengthText(spread.gutter, LengthUnit::Millimeters));
}

void PropertiesPanel::showChapterPages() {
    const core::ProjectElement* element =
        m_currentChapterId.isEmpty() ? nullptr : m_book.findElement(m_currentChapterId);
    if (element == nullptr || !core::ProjectManager::isSpread(*element)) {
        return;
    }
    const std::optional<TextFirstPage> first =
        m_pageNumbers != nullptr ? m_pageNumbers->firstPageOf(m_currentChapterId) : std::nullopt;
    m_chapterPagesLabel->setText(
        first ? QStringLiteral("%1–%2").arg(first->index + 1).arg(first->index + 2)
              //: The pages of a spread before the pages of the book are counted (in the Page
              //: Layout view or on the card of a spread). In Polish: jeszcze nie policzone
              : tr("not counted yet"));
}

void PropertiesPanel::populateChapterFields(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populateChapterFields() - Element: {}", elementId.toStdString());

    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("PropertiesPanel: No project open, cannot populate chapter fields");
        return;
    }

    const core::ProjectElement* element = pm.findElement(elementId);
    if (!element) {
        logger.warn("PropertiesPanel: Element not found: {}", elementId.toStdString());
        return;
    }

    // The kind of the element names the group and the tooltips: "Story Information"
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, *element)}};
    //: In Polish: Informacje o {kind:locative}
    m_chapterInfoGroup->setTitle(core::fillWords(tr("{Kind} Information"), nouns));
    //: In Polish: Tytuł {kind:genitive}
    m_chapterTitleEdit->setToolTip(core::fillWords(tr("{Kind} title"), nouns));
    //: In Polish: Wpisz tytuł {kind:genitive}
    m_chapterTitleEdit->setPlaceholderText(core::fillWords(tr("Enter {kind} title"), nouns));
    //: In Polish: Liczba słów w {kind:locative}
    m_chapterWordCountLabel->setToolTip(
        core::fillWords(tr("Word count of {kind:s=this|p=these} {kind}"), nouns));
    //: In Polish: Stan ukończenia {kind:genitive}
    m_chapterStatusCombo->setToolTip(core::fillWords(tr("{Kind} completion status"), nouns));
    //: In Polish: Strona, na której {kind:m=zaczyna się|f=zaczyna się|n=zaczyna się|p=zaczynają
    //: się} {kind} w wydrukowanej książce, przy marginesach lustrzanych (Ustawienia > Edytor >
    //: Strony i marginesy). Przed prawą albo lewą stroną program zostawia w razie potrzeby
    //: pustą stronę.
    m_chapterFirstPage->setToolTip(core::fillWords(
        tr("The page {kind:s=this|p=these} {kind} {kind:s=starts|p=start} on in a printed "
           "book, with mirror margins (Settings > Editor > Pages and Margins). Before a right "
           "or a left page the program leaves a page empty when needed."),
        nouns));
    //: In Polish: Notatki i uwagi do {kind:genitive}
    m_chapterNotesEdit->setToolTip(
        core::fillWords(tr("Notes and comments for {kind:s=this|p=these} {kind}"), nouns));

    // A file of the book outside its text has no status and no notes: only its title and its
    // words. An element of the Workshop, which the finished book does not have, has no status
    // either, and one with no text of its own (a material) no words.
    const bool bookFile = !element->hasKind();
    const std::optional<core::ElementPlace> at =
        pm.project() ? pm.project()->placeOf(elementId) : std::nullopt;
    const bool workshop = at && at->place == core::BookPlace::Workshop;
    const bool text = core::ProjectManager::formOf(*element) == core::ElementForm::Text;
    // A spread has a status, a left page always and its pages in the book, and no words
    const bool spread = core::ProjectManager::isSpread(*element);
    m_chapterInfoLayout->setRowVisible(m_chapterStatusCombo,
                                       !bookFile && !workshop && (text || spread));
    m_chapterInfoLayout->setRowVisible(m_chapterFirstPage, !bookFile && !workshop && text);
    m_chapterInfoLayout->setRowVisible(m_spreadFirstPage, spread);
    m_chapterInfoLayout->setRowVisible(m_spreadFirstPageHint, spread);
    m_chapterInfoLayout->setRowVisible(m_chapterPagesLabel, spread);
    m_chapterInfoLayout->setRowVisible(m_chapterWordCountLabel, bookFile || text);
    m_spreadGroup->setVisible(spread);
    if (spread) {
        showSpread(*element);
    }
    m_chapterNotesGroup->setVisible(!bookFile);
    // The materials about the element; a file of the book is not linked
    m_chapterMaterials->setVisible(!bookFile);
    if (!bookFile) {
        //: In Polish: {kind:m=Ten|f=Ta|n=To|p=Te} {kind} {kind:m=nie ma|f=nie ma|n=nie ma|p=nie
        //: mają} powiązanych materiałów.
        m_chapterMaterials->showLinked(
            elementId,
            core::fillWords(tr("{Kind:s=This|p=These} {kind} {kind:s=has|p=have} no linked "
                               "materials."),
                            nouns));
    }

    // Set updating flag to prevent recursive updates
    m_isUpdating = true;

    // Populate fields
    m_chapterTitleEdit->setText(element->title);
    m_chapterWordCountLabel->setText(numberText(pm.wordCount(elementId)));
    selectChapterStatus(core::ProjectManager::statusOf(*element));
    showChapterFirstPage(*element);
    m_chapterNotesEdit->setPlainText(pm.notes(elementId));
    m_clippingOrigin->showClipping(elementId);

    // An element of a book open read-only is read only, here too
    const bool readOnly = pm.isReadOnly();
    m_chapterTitleEdit->setReadOnly(readOnly);
    m_chapterStatusCombo->setEnabled(!readOnly);
    m_chapterFirstPage->setEnabled(!readOnly);
    m_chapterNotesEdit->setReadOnly(readOnly);
    m_chapterPlot->showElement(elementId);
    showVersions(elementId);
    showChapterPages();

    m_isUpdating = false;

    logger.debug("PropertiesPanel: Chapter fields populated");
}

void PropertiesPanel::showVersions(const QString& elementId) {
    m_versionsElementId = elementId;
    auto& pm = m_book;
    const std::optional<core::ChapterVersions> versions = pm.versionsOf(elementId);
    const core::ProjectElement* element = pm.findElement(elementId);
    m_chapterVersionsGroup->setVisible(versions.has_value() && element != nullptr);
    if (!versions || element == nullptr) {
        return;
    }
    const core::KindWords kind = wordsOf(m_book, *element);
    const QList<core::ChapterVersion> list = versions->list();
    const bool enabled = versionsEnabled();
    if (!enabled) {
        // The group stays, with its gear: the versions kept can be read and restored
        //: The group of the versions while Settings > Editor > Versions > Create Versions of
        //: the Texts is off. In Polish: Tworzenie wersji jest wyłączone
        m_versionsCountLabel->setText(tr("Creating versions is turned off"));
        m_versionsLastLabel->setText(
            list.isEmpty()
                //: In Polish: Nie ma zapisanych wersji.
                ? tr("There are no saved versions.")
                //: In Polish: %n zapisaną wersję / zapisane wersje / zapisanych wersji można
                //: czytać i przywracać w historii.
                : tr("%n saved version(s) can be read and restored in the history.", nullptr,
                     static_cast<int>(list.size())));
    } else if (list.isEmpty()) {
        //: In Polish: Jeszcze nie ma wersji
        m_versionsCountLabel->setText(tr("No versions yet"));
        //: In Polish: Wersja zachowa tekst {kind:genitive} taki, jak teraz w edytorze.
        m_versionsLastLabel->setText(core::fillWords(
            tr("A version keeps the text of the {kind} as it is in the editor now."),
            {{QStringLiteral("kind"), kind}}));
    } else {
        //: %Ln: how many versions, %1: when the last one was kept (today, 14:52). In Polish:
        //: %Ln wersja / wersje / wersji, ostatnia: %1
        m_versionsCountLabel->setText(
            tr("%Ln version(s), the last one: %1", nullptr, static_cast<int>(list.size()))
                .arg(versionTime(list.first().created)));
        m_versionsLastLabel->setText(versionTitle(list.first(), kind));
    }
    m_versionsLastLabel->setStyleSheet(
        QStringLiteral("color: %1;").arg(SettingsPage::noteColor().name()));

    // No new version while versions are turned off, nor in a book open read-only: the button
    // says why
    const QString whyNotSave =
        !enabled ? versionsOffReason() : pm.isReadOnly() ? readOnlyReason() : QString();
    m_saveVersionButton->setEnabled(whyNotSave.isEmpty());
    m_saveVersionButton->setToolTip(
        !whyNotSave.isEmpty()
            ? whyNotSave
            //: In Polish: Zachowaj tekst {kind:genitive} taki, jak teraz w edytorze, jako
            //: wersję
            : core::fillWords(tr("Keep the text of the {kind} as it is in the editor now as a "
                                 "version"),
                              {{QStringLiteral("kind"), kind}}));
    //: In Polish: Przeczytaj, porównaj albo przywróć wersje {kind:genitive}
    m_versionHistoryButton->setToolTip(
        core::fillWords(tr("Read, compare or restore the versions of the {kind}"),
                        {{QStringLiteral("kind"), kind}}));
}

void PropertiesPanel::refreshVersions() {
    const Page page = currentPage();
    if (page == Page::Chapter || page == Page::Editor) {
        showVersions(m_versionsElementId);
    }
}

void PropertiesPanel::placeVersionSettingsButton() {
    // In the middle of the line of the title, at the right end of the frame
    card::placeAtTitle(m_chapterVersionsGroup, m_versionSettingsButton);
}

void PropertiesPanel::updateVersionIcons() {
    auto& art = core::ArtProvider::getInstance();
    m_saveVersionButton->setIcon(
        art.getIcon(QStringLiteral("file.saveVersion"), core::IconContext::Button));
    m_versionHistoryButton->setIcon(
        art.getIcon(QStringLiteral("file.versionHistory"), core::IconContext::Button));
    m_versionSettingsButton->setIcon(art.getIcon(QStringLiteral("dock.settings")));
}

void PropertiesPanel::selectChapterStatus(const QString& status) {
    const bool wasUpdating = m_isUpdating;
    m_isUpdating = true;
    int statusIndex = m_chapterStatusCombo->findData(status);
    if (statusIndex >= 0) {
        m_chapterStatusCombo->setCurrentIndex(statusIndex);
    } else {
        m_chapterStatusCombo->setCurrentIndex(0);  // Default to Draft
    }
    m_isUpdating = wasUpdating;
}

namespace {

/// @brief The elements of @p kind that @p statistics counted
int countOf(const core::TextStatistics& statistics, const core::KindRef& kind) {
    const auto it = statistics.kinds.find(kind.reference());
    return it == statistics.kinds.end() ? 0 : it->second;
}

/// @brief Show @p statistics in the labels of a section or a part: @p count elements (the main
/// texts of the book, or every element), their words and statuses; an unknown status counts
/// as a draft
void showStatistics(const core::TextStatistics& statistics, int count, QLabel* elementsLabel,
                    QLabel* wordsLabel, QLabel* draftLabel, QLabel* revisionLabel,
                    QLabel* finalLabel) {
    int draftCount = 0;
    int revisionCount = 0;
    int finalCount = 0;
    for (const auto& [status, number] : statistics.statuses) {
        if (status == QLatin1String("revision")) {
            revisionCount += number;
        } else if (status == QLatin1String("final")) {
            finalCount += number;
        } else {
            draftCount += number;
        }
    }

    elementsLabel->setText(numberText(count));
    wordsLabel->setText(numberText(statistics.words));
    draftLabel->setText(numberText(draftCount));
    revisionLabel->setText(numberText(revisionCount));
    finalLabel->setText(numberText(finalCount));
}

}  // namespace

void PropertiesPanel::updateProjectStatistics() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::updateProjectStatistics()");

    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    if (!book) {
        m_projectChaptersLabel->setText("0");
        m_projectWordsLabel->setText("0");
        m_projectDraftCountLabel->setText("0");
        m_projectRevisionCountLabel->setText("0");
        m_projectFinalCountLabel->setText("0");
        return;
    }

    // The main texts and the words of the body only (not front/back matter) - industry
    // standard for novel word counts. The main texts are named after their kind: "Total
    // Stories"; a book without them counts its elements
    const core::TextStatistics body = pm.statisticsOf(book->mainElements);
    if (const core::KindRef mainKind = pm.mainTextKind()) {
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)}};
        //: In Polish: {Main:plural} razem:
        m_projectChaptersTitle->setText(core::fillWords(tr("Total {Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w książce
        m_projectChaptersLabel->setToolTip(
            core::fillWords(tr("Number of {main:plural} in the book"), nouns));
        m_projectChaptersLabel->setText(numberText(countOf(body, mainKind)));
    } else {
        m_projectChaptersTitle->setText(tr("Elements:"));
        m_projectChaptersLabel->setToolTip(QString());
        m_projectChaptersLabel->setText(numberText(body.elements));
    }
    //: %1: the body with its preposition, "in the main section". In Polish: Liczba słów %1
    m_projectWordsLabel->setToolTip(
        tr("Number of words %1").arg(SectionWords::forPart(book, core::BookPlace::Main).inPart));
    m_projectWordsLabel->setText(numberText(body.words));

    // Get status statistics of the whole book
    auto statusStats = pm.getStatusStatistics();
    m_projectDraftCountLabel->setText(numberText(statusStats["draft"]));
    m_projectRevisionCountLabel->setText(numberText(statusStats["revision"]));
    m_projectFinalCountLabel->setText(numberText(statusStats["final"]));

    logger.debug("PropertiesPanel: Statistics - {} chapters, {} words, draft={}, revision={}, final={}",
                 body.elements, body.words,
                 statusStats["draft"], statusStats["revision"], statusStats["final"]);
}

void PropertiesPanel::populateSectionFields(const QString& sectionType) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populateSectionFields() - Section: {}", sectionType.toStdString());

    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    if (!book) {
        logger.warn("PropertiesPanel: No project open, cannot populate section fields");
        return;
    }

    // The section, with the name the book gives it, and its elements
    core::BookPlace place = core::BookPlace::Main;
    if (sectionType == "section_frontmatter") {
        place = core::BookPlace::Front;
    } else if (sectionType == "section_backmatter") {
        place = core::BookPlace::Back;
    } else if (sectionType != "section_body") {
        logger.warn("PropertiesPanel: Unknown section type: {}", sectionType.toStdString());
        return;
    }
    const QList<core::ProjectElement>* elements =
        place == core::BookPlace::Front  ? &book->frontElements
        : place == core::BookPlace::Back ? &book->backElements
                                         : &book->mainElements;

    m_sectionTitleLabel->setText(book->sectionName(place));

    // Text elements of the section, with those in its parts. The main section counts the main
    // texts of the book (its chapters, stories...), the front and the back one their elements
    // (a title page, an afterword)
    const core::TextStatistics statistics = pm.statisticsOf(*elements);
    const core::KindRef mainKind =
        place == core::BookPlace::Main ? pm.mainTextKind() : core::KindRef{};
    if (mainKind) {
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)}};
        //: The number of the main texts of the book: "Stories:". In Polish: {Main:plural}:
        m_sectionChapterCountTitle->setText(core::fillWords(tr("{Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w tej sekcji
        m_sectionChapterCountLabel->setToolTip(
            core::fillWords(tr("Number of {main:plural} in this section"), nouns));
    } else {
        m_sectionChapterCountTitle->setText(tr("Elements:"));
        m_sectionChapterCountLabel->setToolTip(tr("Number of elements in this section"));
    }
    showStatistics(statistics, mainKind ? countOf(statistics, mainKind) : statistics.elements,
                   m_sectionChapterCountLabel, m_sectionWordCountLabel, m_sectionDraftCountLabel,
                   m_sectionRevisionCountLabel, m_sectionFinalCountLabel);

    logger.debug("PropertiesPanel: Section fields populated - {} chapters, {} words",
                 statistics.elements, statistics.words);
}

void PropertiesPanel::populatePartFields(const QString& partId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populatePartFields() - Part: {}", partId.toStdString());

    auto& pm = m_book;

    if (!pm.isProjectOpen()) {
        logger.warn("PropertiesPanel: No project open, cannot populate part fields");
        return;
    }

    const core::ProjectElement* part = pm.findElement(partId);
    if (!part) {
        logger.warn("PropertiesPanel: Part not found: {}", partId.toStdString());
        return;
    }

    // Set part title
    m_partTitleLabel->setText(part->title);

    // Text elements of the part. It counts the main texts of the book (chapters, stories...),
    // and the kind of the part names it: "Number of stories in this division"
    const core::TextStatistics statistics = pm.statisticsOf(part->elements);
    const core::KindRef mainKind = pm.mainTextKind();
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)},
                                                {QStringLiteral("group"), wordsOf(m_book, *part)}};
    if (mainKind) {
        m_partChapterCountTitle->setText(core::fillWords(tr("{Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w {group:m=tym|f=tej|n=tym|p=tych}
        //: {group:locative}
        m_partChapterCountLabel->setToolTip(core::fillWords(
            tr("Number of {main:plural} in {group:s=this|p=these} {group}"), nouns));
    } else {
        m_partChapterCountTitle->setText(tr("Elements:"));
        //: In Polish: Liczba elementów w {group:m=tym|f=tej|n=tym|p=tych} {group:locative}
        m_partChapterCountLabel->setToolTip(core::fillWords(
            tr("Number of elements in {group:s=this|p=these} {group}"), nouns));
    }
    //: In Polish: Liczba słów w {group:m=tym|f=tej|n=tym|p=tych} {group:locative}
    m_partWordCountLabel->setToolTip(
        core::fillWords(tr("Total word count in {group:s=this|p=these} {group}"), nouns));
    showStatistics(statistics, mainKind ? countOf(statistics, mainKind) : statistics.elements,
                   m_partChapterCountLabel, m_partWordCountLabel, m_partDraftCountLabel,
                   m_partRevisionCountLabel, m_partFinalCountLabel);

    logger.debug("PropertiesPanel: Part fields populated - {} chapters, {} words",
                 statistics.elements, statistics.words);
}

void PropertiesPanel::showSectionMaterials() {
    const core::BookProject* project = m_book.project();
    const std::optional<core::BookPlace> place = sectionPlaceOf(m_currentSectionType);
    //: In Polish: Brak powiązanych materiałów.
    m_sectionMaterials->showLinked(project && place ? project->sectionLink(*place) : QString(),
                                   tr("No linked materials."));
}

void PropertiesPanel::showPartMaterials() {
    const core::ProjectElement* part =
        m_book.findElement(m_currentPartId);
    if (!part) {
        return;
    }
    const QHash<QString, core::KindWords> nouns{{QStringLiteral("kind"), wordsOf(m_book, *part)}};
    m_partMaterials->showLinked(
        m_currentPartId,
        core::fillWords(tr("{Kind:s=This|p=These} {kind} {kind:s=has|p=have} no linked "
                           "materials."),
                        nouns));
}

QString PropertiesPanel::formatDate(const QDateTime& dateTime) const {
    // Handle an unknown date
    if (!dateTime.isValid()) {
        return tr("-");
    }
    return dateTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

// =============================================================================
// Editor Integration (OpenSpec #00042 Task 7.4)
// =============================================================================

void PropertiesPanel::onEditorSelectionChanged() {
    // Debounced like cursor changes: dragging a selection changes it on every mouse move
    onEditorCursorChanged();
}

void PropertiesPanel::onEditorCursorChanged() {
    // OpenSpec #00043: Debounce cursor changes to avoid expensive updates
    // Only update if the page shown describes the text: the Editor page, or the Chapter page
    // of its chapter
    const Page page = currentPage();
    if (m_cursorDebounceTimer != nullptr &&
        (page == Page::Editor || (page == Page::Chapter && !describedTextId().isEmpty()))) {
        m_cursorDebounceTimer->start();  // Restart timer on each change
    }
}

void PropertiesPanel::updateEditorStatistics() {
    auto& logger = core::Logger::getInstance();

    // Reset to default values if no editor
    if (!m_activeEditorPanel) {
        m_editorTitleLabel->setText(tr("No Editor"));
        m_editorWordCountLabel->setText("0");
        m_editorCharCountLabel->setText("0");
        m_editorCharNoSpaceLabel->setText("0");
        m_editorParagraphCountLabel->setText("0");
        m_editorReadingTimeLabel->setText(utils::readingTimeText(0));
        return;
    }

    editor::BookEditor* bookEditor = m_activeEditorPanel->getBookEditor();
    if (!bookEditor) {
        logger.warn("PropertiesPanel::updateEditorStatistics() - No BookEditor");
        return;
    }

    m_isUpdating = true;

    // Counted and written as the status bar counts and writes them: only the paragraphs
    // with text, as in Word and LibreOffice (the editor caches the counts per paragraph, so
    // nothing is recounted here)
    const bool selected = bookEditor->hasSelection();
    const core::TextCounts counts =
        selected ? bookEditor->selectionCounts() : bookEditor->textCounts();
    m_editorTitleLabel->setText(selected ? tr("Selection Statistics")
                                         : tr("Document Statistics"));

    const QLocale locale;
    m_editorWordCountLabel->setText(locale.toString(counts.words));
    m_editorCharCountLabel->setText(locale.toString(counts.characters));
    m_editorCharNoSpaceLabel->setText(locale.toString(counts.nonSpaceCharacters));
    m_editorParagraphCountLabel->setText(locale.toString(counts.paragraphs));
    m_editorReadingTimeLabel->setText(utils::readingTimeText(counts.words));

    m_isUpdating = false;

    logger.debug("PropertiesPanel: Editor stats - {} words, {} chars, {} paragraphs",
                 counts.words, counts.characters, counts.paragraphs);
}

QString PropertiesPanel::describedTextId() const {
    if (m_activeEditorPanel == nullptr || m_activeEditorPanel->getBookEditor() == nullptr ||
        !m_book.isProjectOpen()) {
        return {};
    }
    // Only a text of the open book, whose cards they are
    const QString elementId = m_activeEditorPanel->property("elementId").toString();
    const bool described = m_currentChapterId.isEmpty() || m_currentChapterId == elementId;
    return described && m_book.findElement(elementId) != nullptr ? elementId : QString();
}

void PropertiesPanel::updateCursorCard() {
    const QString elementId = describedTextId();
    const editor::BookEditor* bookEditor =
        elementId.isEmpty() ? nullptr : m_activeEditorPanel->getBookEditor();
    const CursorCardBox::Shown shown = CursorCardBox::cardsAtCursor();
    const QString cardId =
        bookEditor != nullptr && shown == CursorCardBox::Shown::NamesAndParagraphs
            ? cardNamedAt(m_book, *bookEditor)
            : QString();
    if (cardId != m_cursorCard->cardId()) {
        m_cursorCard->showCard(cardId);
    }
    showParagraphCards(shown != CursorCardBox::Shown::None ? bookEditor : nullptr, elementId);
}

void PropertiesPanel::showParagraphCards(const editor::BookEditor* text,
                                         const QString& elementId) {
    // The paragraphs of a chapter link with cards (core::LinkRoles::PARAGRAPHS_SETTING)
    const core::BookProject* project = m_book.project();
    const std::optional<core::ElementPlace> at =
        text != nullptr && project != nullptr ? project->placeOf(elementId) : std::nullopt;
    const bool shown = at.has_value() && at->place != core::BookPlace::Workshop &&
                       core::LinkRoles::paragraphsShown();
    m_paragraphCards->setVisible(shown);
    if (!shown) {
        m_paragraphCards->showParagraph(QString(), -1, {});
        return;
    }
    const int paragraph = text->cursorPosition().paragraph;
    QStringList cards;
    for (const core::ProjectElement* card : cardsOfParagraph(m_book, elementId, *text, paragraph)) {
        cards << card->id;
    }
    m_paragraphCards->showParagraph(elementId, paragraph, cards);
}

} // namespace kalahari::gui
