// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel.cpp
/// @brief PropertiesPanel: the panel – its stack of pages and the page shown, the pages that
///        classes of their own make (a material, a card, a series), the frame of the pages
///
/// The other pages: properties_panel_book.cpp, _chapter.cpp (with _spread.cpp and
/// _versions.cpp), _divisions.cpp, _editor.cpp and _endpaper.cpp.
/// OpenSpec #00033 Phase G: Full implementation with QStackedWidget.

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/cursor_card_box.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/panels/linked_materials_box.h"
#include "kalahari/gui/panels/material_page.h"
#include "kalahari/gui/panels/series_page.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMetaObject>
#include <QScrollArea>
#include <QStackedWidget>
#include <QString>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <optional>
#include <string>

namespace kalahari::gui {

namespace properties {

ScrollPage scrollPage() {
    ScrollPage made;
    made.page = new QWidget();
    auto* pageLayout = new QVBoxLayout(made.page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    auto* area = new QScrollArea(made.page);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    pageLayout->addWidget(area);
    made.content = new QWidget(area);
    made.layout = new QVBoxLayout(made.content);
    made.layout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    made.layout->setSpacing(PAGE_MARGIN);
    area->setWidget(made.content);
    return made;
}

QLabel* pageTitle(QWidget* parent) {
    auto* title = new QLabel(parent);
    title->setStyleSheet(QStringLiteral("font-weight: bold; font-size: 14px;"));
    return title;
}

QString numberText(int number) {
    return QLocale().toString(number);
}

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

}  // namespace properties

namespace {

/// @brief How long the counts and the cards of the editor wait for the cursor to rest
/// (milliseconds): a selection dragged changes on every move of the mouse
constexpr int CURSOR_REST_MS = 100;

using properties::focusInPage;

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
    connect(&m_book, &core::ProjectManager::projectOpened, this,
            &PropertiesPanel::onProjectOpened);
    connect(&m_book, &core::ProjectManager::projectClosed, this,
            &PropertiesPanel::onProjectClosed);

    // OpenSpec #00043: Create debounce timer for cursor updates
    m_cursorDebounceTimer = new QTimer(this);
    m_cursorDebounceTimer->setSingleShot(true);
    m_cursorDebounceTimer->setInterval(CURSOR_REST_MS);
    connect(m_cursorDebounceTimer, &QTimer::timeout,
            this, &PropertiesPanel::updateEditorStatistics);
    connect(m_cursorDebounceTimer, &QTimer::timeout, this, &PropertiesPanel::updateCursorCard);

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
    if (m_book.isProjectOpen()) {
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
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Create stacked widget for different views
    m_stackedWidget = new QStackedWidget(this);

    // Add pages in order matching Page enum
    m_stackedWidget->addWidget(createNoProjectPage());              // Page::NoProject = 0
    m_stackedWidget->addWidget(createProjectPage());                // Page::Project = 1
    m_stackedWidget->addWidget(createChapterPage());                // Page::Chapter = 2
    m_stackedWidget->addWidget(createDivisionPage(m_sectionPage));  // Page::Section = 3
    m_stackedWidget->addWidget(createDivisionPage(m_partPage));     // Page::Part = 4
    m_stackedWidget->addWidget(createEditorPage());                 // Page::Editor = 5
    m_stackedWidget->addWidget(createMaterialPage());               // Page::Material = 6
    m_stackedWidget->addWidget(createCardPage());                   // Page::Card = 7
    m_seriesPage = new SeriesPage(m_book);
    m_stackedWidget->addWidget(m_seriesPage);                       // Page::Series = 8
    m_stackedWidget->addWidget(createEndpaperPage());               // Page::Endpaper = 9
    // The name and the order of the volumes show in the Navigator, as the title of the book
    connect(m_seriesPage, &SeriesPage::seriesChanged, this, &PropertiesPanel::bookChanged);
    connect(m_seriesPage, &SeriesPage::requestNewVolume, this,
            &PropertiesPanel::requestNewVolume);
    connect(m_seriesPage, &SeriesPage::requestOpenVolume, this,
            &PropertiesPanel::requestOpenVolume);

    mainLayout->addWidget(m_stackedWidget);
}

QWidget* PropertiesPanel::createNoProjectPage() {
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(properties::PAGE_MARGIN, properties::PAGE_MARGIN,
                               properties::PAGE_MARGIN, properties::PAGE_MARGIN);

    m_noProjectLabel = new QLabel(tr("Open a book to see its properties"), page);
    m_noProjectLabel->setAlignment(Qt::AlignCenter);
    m_noProjectLabel->setWordWrap(true);

    layout->addStretch(1);
    layout->addWidget(m_noProjectLabel);
    layout->addStretch(1);

    return page;
}

QWidget* PropertiesPanel::createMaterialPage() {
    const properties::ScrollPage page = properties::scrollPage();
    m_materialPage = new MaterialPage(m_book, page.content);
    page.layout->addWidget(m_materialPage);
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
    return page.page;
}

QWidget* PropertiesPanel::createCardPage() {
    const properties::ScrollPage page = properties::scrollPage();
    m_cardPage = new CardPage(m_book, false, page.content);
    page.layout->addWidget(m_cardPage);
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
    return page.page;
}

LinkedMaterialsBox* PropertiesPanel::createMaterialsBox(QWidget* parent) {
    auto* box = new LinkedMaterialsBox(m_book, parent);
    connect(box, &LinkedMaterialsBox::requestOpenMaterial, this,
            &PropertiesPanel::requestOpenMaterial);
    return box;
}

void PropertiesPanel::showMaterialProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showMaterialProperties() - Element: {}",
                 elementId.toStdString());

    forgetShown();
    m_materialPage->showMaterial(elementId);
    showPage(Page::Material);
}

void PropertiesPanel::showCardProperties(const QString& elementId) {
    forgetShown();
    m_cardPage->showCard(elementId);
    showPage(Page::Card);
}

void PropertiesPanel::showSeriesProperties() {
    if (!m_book.isSeries()) {
        showProjectProperties();
        return;
    }
    forgetShown();
    m_seriesPage->refresh();
    showPage(Page::Series);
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
            focusMaterials(m_sectionPage.materials);
            break;
        case Page::Part:
            focusMaterials(m_partPage.materials);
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

    forgetShown();
    showPage(Page::NoProject);
}

PropertiesPanel::Page PropertiesPanel::currentPage() const {
    return static_cast<Page>(m_stackedWidget->currentIndex());
}

void PropertiesPanel::showPage(Page page) {
    m_stackedWidget->setCurrentIndex(static_cast<int>(page));
}

void PropertiesPanel::forgetShown() {
    m_currentChapterId.clear();
    m_currentSection.reset();
    m_currentPartId.clear();
}

void PropertiesPanel::refresh() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::refresh()");

    switch (currentPage()) {
        case Page::Project:
            populateProjectFields();
            break;
        case Page::Chapter:
            // An element deleted from the book leaves the panel to the book
            if (m_book.findElement(m_currentChapterId) != nullptr) {
                populateChapterFields(m_currentChapterId);
            } else {
                showProjectProperties();
            }
            break;
        case Page::Section:
            if (m_currentSection) {
                populateSectionFields(*m_currentSection);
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
            if (m_book.findElement(m_materialPage->elementId()) != nullptr) {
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
            m_sectionPage.materials->refresh();
            break;
        case Page::Part:
            m_partPage.materials->refresh();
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
            if (pm.findElement(m_currentChapterId) != nullptr) {
                m_chapterWordCountLabel->setText(
                    properties::numberText(pm.wordCount(m_currentChapterId)));
            }
            break;
        case Page::Section:
            if (m_currentSection) {
                populateSectionFields(*m_currentSection);
            }
            break;
        case Page::Part:
            if (pm.findElement(m_currentPartId) != nullptr) {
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
    if (m_activeEditorPanel != nullptr) {
        showEditorProperties();
    } else {
        showNoProject();
    }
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

}  // namespace kalahari::gui
