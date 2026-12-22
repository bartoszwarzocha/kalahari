// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_book.cpp
/// @brief PropertiesPanel: the page of the book – its information, its own fields and its counts

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/bibliography.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/book_fields_box.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/section_words.h"
#include "kalahari/gui/utils/language_names.h"
#include "kalahari/gui/widgets/sections_field.h"

#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QLabel>
#include <QLatin1String>
#include <QLineEdit>
#include <QLocale>
#include <QSignalBlocker>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <initializer_list>
#include <optional>

namespace kalahari::gui {

namespace {

/// @brief The letters the Sections field shows of a long set of names: it does not widen
/// the narrow panel
constexpr int SECTIONS_FIELD_LETTERS = 10;

}  // namespace

QWidget* PropertiesPanel::createProjectPage() {
    const properties::ScrollPage page = properties::scrollPage();
    page.layout->addWidget(createBookInfoGroup(page.content));
    connectBookFields();

    // The writer's own fields of the book, under its information
    m_bookFieldsBox = new BookFieldsBox(m_book, page.content);
    connect(m_bookFieldsBox, &BookFieldsBox::requestNewField, this,
            &PropertiesPanel::requestNewOwnField);
    connect(m_bookFieldsBox, &BookFieldsBox::requestInsertField, this,
            &PropertiesPanel::requestInsertOwnField);
    connect(m_bookFieldsBox, &BookFieldsBox::requestSettings, this,
            &PropertiesPanel::requestFieldSettings);
    page.layout->addWidget(m_bookFieldsBox);

    // The main texts of the book (chapters, stories, poems...) and the words of its main
    // section (updateProjectStatistics()), its dates, and the text elements of the book of
    // each status, of every kind
    QFormLayout* statsLayout = addCounts(page.layout, m_bookCounts, tr("Status"));
    m_bookCounts.words->setObjectName(QStringLiteral("projectWordsLabel"));
    QWidget* statsGroup = statsLayout->parentWidget();
    m_projectCreatedLabel = new QLabel(QStringLiteral("-"), statsGroup);
    m_projectCreatedLabel->setToolTip(tr("Date when the book was created"));
    statsLayout->addRow(tr("Created:"), m_projectCreatedLabel);
    m_projectModifiedLabel = new QLabel(QStringLiteral("-"), statsGroup);
    m_projectModifiedLabel->setToolTip(tr("Date when the book was last changed"));
    statsLayout->addRow(tr("Modified:"), m_projectModifiedLabel);

    page.layout->addStretch(1);
    return page.page;
}

QGroupBox* PropertiesPanel::createBookInfoGroup(QWidget* parent) {
    auto* infoGroup = new QGroupBox(tr("Book Information"), parent);
    auto* infoLayout = properties::groupLayout<QFormLayout>(infoGroup);
    m_projectInfoLayout = infoLayout;

    // Type: its icon and its name, as the Dashboard shows them (showBookType())
    auto* typeRow = new QWidget(infoGroup);
    auto* typeLayout = new QHBoxLayout(typeRow);
    typeLayout->setContentsMargins(0, 0, 0, 0);
    typeLayout->setSpacing(properties::GROUP_SPACING);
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
    for (const QString& language : utils::bookLanguages()) {
        m_projectLanguageCombo->addItem(utils::languageName(language), language);
    }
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
    m_projectSectionsCombo->setMinimumContentsLength(SECTIONS_FIELD_LETTERS);
    infoLayout->addRow(tr("Sections:"), m_projectSectionsCombo);

    // The writer's own names, one below the other in the narrow panel
    m_projectSectionNames = new SectionNamesEdit(Qt::Vertical, infoGroup);
    m_projectSectionNames->setObjectName(QStringLiteral("projectSectionNames"));
    infoLayout->addRow(tr("Section names:"), m_projectSectionNames);
    infoLayout->setRowVisible(m_projectSectionNames, false);
    return infoGroup;
}

void PropertiesPanel::connectBookFields() {
    connect(m_projectTitleEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onProjectTitleChanged);
    connect(m_projectAuthorEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onProjectAuthorChanged);
    connect(m_projectLanguageCombo, &QComboBox::currentIndexChanged,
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
}

void PropertiesPanel::showProjectProperties() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showProjectProperties()");

    m_currentChapterId.clear();
    populateProjectFields();
    showPage(Page::Project);
}

void PropertiesPanel::editProjectProperties() {
    showProjectProperties();
    // The page shows the title also when it was scrolled down
    properties::focusInPage(m_projectTitleEdit);
}

void PropertiesPanel::populateProjectFields() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::populateProjectFields()");

    auto& pm = m_book;

    const core::BookProject* project = pm.project();
    const core::ProjectBook* book = pm.book();
    if (project == nullptr || book == nullptr) {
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

    // Its language; English when the list does not have it
    m_projectLanguageCombo->setCurrentIndex(
        std::max(m_projectLanguageCombo->findData(book->language), 0));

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
    for (const core::BookPlace place : core::BOOK_SECTIONS) {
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

void PropertiesPanel::updateProjectStatistics() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::updateProjectStatistics()");

    auto& pm = m_book;

    const core::ProjectBook* book = pm.book();
    if (book == nullptr) {
        for (QLabel* count : {m_bookCounts.texts, m_bookCounts.words, m_bookCounts.drafts,
                              m_bookCounts.revisions, m_bookCounts.finals}) {
            count->setText(properties::numberText(0));
        }
        return;
    }

    // The main texts and the words of the body only (not front/back matter) - industry
    // standard for novel word counts. The main texts are named after their kind: "Total
    // Stories"; a book without them counts its elements
    const core::TextStatistics body = pm.statisticsOf(book->mainElements);
    const core::KindRef mainKind = pm.mainTextKind();
    if (mainKind) {
        const QHash<QString, core::KindWords> nouns{{QStringLiteral("main"), wordsOf(mainKind)}};
        //: In Polish: {Main:plural} razem:
        m_bookCounts.textsTitle->setText(core::fillWords(tr("Total {Main:plural}:"), nouns));
        //: In Polish: Liczba {main:genitivePlural} w książce
        m_bookCounts.texts->setToolTip(
            core::fillWords(tr("Number of {main:plural} in the book"), nouns));
    } else {
        m_bookCounts.textsTitle->setText(tr("Elements:"));
        m_bookCounts.texts->setToolTip(QString());
    }
    m_bookCounts.texts->setText(properties::numberText(body.mainTexts(mainKind)));
    //: %1: the body with its preposition, "in the main section". In Polish: Liczba słów %1
    m_bookCounts.words->setToolTip(
        tr("Number of words %1").arg(SectionWords::forPart(book, core::BookPlace::Main).inPart));
    m_bookCounts.words->setText(properties::numberText(body.words));

    // The statuses of the texts of the whole book
    auto statusStats = pm.getStatusStatistics();
    m_bookCounts.drafts->setText(properties::numberText(statusStats["draft"]));
    m_bookCounts.revisions->setText(properties::numberText(statusStats["revision"]));
    m_bookCounts.finals->setText(properties::numberText(statusStats["final"]));

    logger.debug(
        "PropertiesPanel: Statistics - {} chapters, {} words, draft={}, revision={}, final={}",
        body.elements, body.words, statusStats["draft"], statusStats["revision"],
        statusStats["final"]);
}

QString PropertiesPanel::formatDate(const QDateTime& dateTime) {
    // Handle an unknown date
    if (!dateTime.isValid()) {
        return tr("-");
    }
    return dateTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

bool PropertiesPanel::takeBookText(const QLineEdit* edit, QString core::ProjectBook::* field) {
    core::ProjectBook* book = m_book.book();
    if (m_isUpdating || book == nullptr || m_book.isReadOnly()) {
        return false;  // a book open read-only keeps its fields
    }
    const QString text = edit->text().trimmed();
    if (text == book->*field) {
        return false;
    }
    core::Logger::getInstance().info("PropertiesPanel: {} changed to: {}",
                                     edit->objectName().toStdString(), text.toStdString());
    book->*field = text;
    m_book.setDirty(true);
    return true;
}

void PropertiesPanel::onProjectTitleChanged() {
    // A book has a title: an empty field shows it again
    if (const core::ProjectBook* book = m_book.book();
        book != nullptr && !m_isUpdating && m_projectTitleEdit->text().trimmed().isEmpty()) {
        m_projectTitleEdit->setText(book->title);
        return;
    }
    if (takeBookText(m_projectTitleEdit, &core::ProjectBook::title)) {
        emit bookChanged();  // the Navigator shows the new title
    }
}

void PropertiesPanel::onProjectAuthorChanged() {
    if (takeBookText(m_projectAuthorEdit, &core::ProjectBook::author)) {
        emit bookChanged();  // the fields of the author show the new one
    }
}

void PropertiesPanel::onProjectLanguageChanged(int index) {
    if (m_isUpdating) {
        return;
    }

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    core::ProjectBook* book = pm.book();
    if (book == nullptr || pm.isReadOnly()) {
        return;
    }

    const QString langCode = m_projectLanguageCombo->itemData(index).toString();
    if (langCode == book->language) {
        return;
    }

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
    takeBookText(m_projectGenreEdit, &core::ProjectBook::genre);
}

void PropertiesPanel::onProjectSectionsChanged() {
    if (m_isUpdating) {
        return;
    }

    const core::ProjectBook* book = m_book.book();
    if (book == nullptr) {
        return;
    }

    const QString chosen = m_projectSectionsCombo->choice();
    core::BookSections sections = book->sections();
    if (chosen == QLatin1String(SectionsComboBox::NO_SECTIONS)) {
        sections.shown = false;  // the names stay for when the writer shows the sections again
    } else if (chosen == QLatin1String(core::ProjectBook::CUSTOM_SECTIONS)) {
        // The writer's names start as the names the sections have now
        sections = core::BookSections{
            .shown = true, .set = chosen, .names = m_projectSectionNames->names()};
    } else {
        sections = core::BookSections{.shown = true, .set = chosen, .names = {}};
    }
    showSectionNamesRow();

    core::Logger::getInstance().info("PropertiesPanel: Sections changed to: {}",
                                     chosen.toStdString());
    emit requestSections(sections);
}

void PropertiesPanel::onProjectSectionNamesChanged() {
    if (m_isUpdating) {
        return;
    }
    if (m_projectSectionsCombo->choice() != QLatin1String(core::ProjectBook::CUSTOM_SECTIONS)) {
        return;
    }
    if (m_book.book() == nullptr) {
        return;
    }

    emit requestSections(
        core::BookSections{.shown = true,
                           .set = QString::fromLatin1(core::ProjectBook::CUSTOM_SECTIONS),
                           .names = m_projectSectionNames->names()});
}

}  // namespace kalahari::gui
