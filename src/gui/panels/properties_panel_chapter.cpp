// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_chapter.cpp
/// @brief PropertiesPanel: the page of an element of the book – a text, a spread or a file of the
///        book

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/page_start.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/clipping_origin_box.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/panels/linked_materials_box.h"
#include "kalahari/gui/panels/plot_fields_box.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QTextEdit>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>
#include <optional>

namespace kalahari::gui {

namespace {

/// @brief The height of the field of the notes of an element, at least and at most (pixels)
constexpr int NOTES_MIN_HEIGHT = 100;
constexpr int NOTES_MAX_HEIGHT = 200;

}  // namespace

QWidget* PropertiesPanel::createChapterPage() {
    const properties::ScrollPage page = properties::scrollPage();
    page.layout->addWidget(createChapterInfoGroup(page.content));
    page.layout->addWidget(createSpreadGroup(page.content));

    // Where a clipping comes from (populateChapterFields())
    m_clippingOrigin = new ClippingOriginBox(m_book, page.content);
    connect(m_clippingOrigin, &ClippingOriginBox::requestRestore, this,
            &PropertiesPanel::requestClippingRestore);
    connect(m_clippingOrigin, &ClippingOriginBox::requestShowOrigin, this,
            &PropertiesPanel::requestClippingOrigin);
    page.layout->addWidget(m_clippingOrigin);

    // What the plot board says of a text of the main section (populateChapterFields())
    m_chapterPlot = new PlotFieldsBox(m_book, page.content);
    page.layout->addWidget(m_chapterPlot);

    // Notes group
    m_chapterNotesGroup = new QGroupBox(tr("Notes"), page.content);
    auto* notesLayout = properties::groupLayout<QVBoxLayout>(m_chapterNotesGroup);
    m_chapterNotesEdit = new QTextEdit(m_chapterNotesGroup);
    m_chapterNotesEdit->setObjectName(QStringLiteral("chapterNotesEdit"));
    m_chapterNotesEdit->setPlaceholderText(tr("Enter notes..."));
    m_chapterNotesEdit->setMinimumHeight(NOTES_MIN_HEIGHT);
    m_chapterNotesEdit->setMaximumHeight(NOTES_MAX_HEIGHT);
    notesLayout->addWidget(m_chapterNotesEdit);
    page.layout->addWidget(m_chapterNotesGroup);

    // The materials about the element (populateChapterFields())
    m_chapterMaterials = createMaterialsBox(page.content);
    page.layout->addWidget(m_chapterMaterials);
    // The versions of the text (showVersions())
    page.layout->addWidget(createVersionsGroup(page.content));
    m_chapterPageLayout = page.layout;
    connectChapterFields();

    page.layout->addStretch(1);
    return page.page;
}

QGroupBox* PropertiesPanel::createChapterInfoGroup(QWidget* parent) {
    // The element's information; its kind names the group and the tooltips
    // (populateChapterFields())
    m_chapterInfoGroup = new QGroupBox(parent);
    auto* infoLayout = properties::groupLayout<QFormLayout>(m_chapterInfoGroup);
    m_chapterInfoLayout = infoLayout;

    // Title
    m_chapterTitleEdit = new QLineEdit(m_chapterInfoGroup);
    m_chapterTitleEdit->setObjectName(QStringLiteral("chapterTitleEdit"));
    infoLayout->addRow(tr("Title:"), m_chapterTitleEdit);

    // Word count (read-only)
    m_chapterWordCountLabel = new QLabel(properties::numberText(0), m_chapterInfoGroup);
    m_chapterWordCountLabel->setObjectName(QStringLiteral("chapterWordCountLabel"));
    infoLayout->addRow(tr("Word Count:"), m_chapterWordCountLabel);

    // Status
    m_chapterStatusCombo = new QComboBox(m_chapterInfoGroup);
    m_chapterStatusCombo->setObjectName(QStringLiteral("chapterStatusCombo"));
    m_chapterStatusCombo->addItem(tr("Draft"), QStringLiteral("draft"));
    m_chapterStatusCombo->addItem(tr("Revision"), QStringLiteral("revision"));
    m_chapterStatusCombo->addItem(tr("Final"), QStringLiteral("final"));
    infoLayout->addRow(tr("Status:"), m_chapterStatusCombo);

    // Its first page in a printed book (mirror margins): as its kind says, or the writer's
    // choice; the text of Auto names the kind's page (populateChapterFields())
    m_chapterFirstPage = new QComboBox(m_chapterInfoGroup);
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
    m_spreadFirstPage = new QComboBox(m_chapterInfoGroup);
    m_spreadFirstPage->setObjectName(QStringLiteral("spreadFirstPage"));
    //: The page a spread starts on. In Polish: Lewa (zawsze)
    m_spreadFirstPage->addItem(tr("Left (always)"));
    m_spreadFirstPage->setEnabled(false);
    infoLayout->addRow(tr("First page:"), m_spreadFirstPage);
    //: Under the first page of a spread. In Polish: Lewa i prawa strona leżą obok siebie tylko
    //: wtedy, gdy rozkładówka zaczyna się na lewej.
    m_spreadFirstPageHint = new QLabel(tr("The left and the right page lie side by side only "
                                          "when the spread starts on the left one."),
                                       m_chapterInfoGroup);
    m_spreadFirstPageHint->setWordWrap(true);
    m_spreadFirstPageHint->setForegroundRole(QPalette::PlaceholderText);
    infoLayout->addRow(m_spreadFirstPageHint);
    m_chapterPagesLabel = new QLabel(m_chapterInfoGroup);
    m_chapterPagesLabel->setObjectName(QStringLiteral("chapterPagesLabel"));
    //: The pages of a spread in the book. In Polish: Strony w książce:
    infoLayout->addRow(tr("Pages in the book:"), m_chapterPagesLabel);
    return m_chapterInfoGroup;
}

void PropertiesPanel::connectChapterFields() {
    connect(m_chapterTitleEdit, &QLineEdit::editingFinished,
            this, &PropertiesPanel::onChapterTitleChanged);
    connect(m_chapterStatusCombo, &QComboBox::currentIndexChanged,
            this, &PropertiesPanel::onChapterStatusChanged);
    connect(m_chapterFirstPage, &QComboBox::currentIndexChanged,
            this, &PropertiesPanel::onChapterFirstPageChanged);
    // Notes are saved on focus lost via eventFilter (not on every keystroke)
    m_chapterNotesEdit->installEventFilter(this);
}

void PropertiesPanel::showChapterProperties(const QString& elementId) {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showChapterProperties() - Element: {}", elementId.toStdString());

    // A material has its card, and so has a character, a location or an item
    const core::ProjectElement* element = m_book.findElement(elementId);
    if (element != nullptr && core::ProjectManager::isMaterial(*element)) {
        showMaterialProperties(elementId);
        return;
    }
    if (element != nullptr && core::ProjectManager::isCard(*element)) {
        showCardProperties(elementId);
        return;
    }

    m_currentChapterId = elementId;
    placeTextGroups(m_chapterPageLayout);
    populateChapterFields(elementId);
    // The chapter in front has the cards at its cursor here too
    updateCursorCard();
    showPage(Page::Chapter);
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
    if (element == nullptr) {
        logger.warn("PropertiesPanel: Element not found: {}", elementId.toStdString());
        return;
    }
    showChapterRows(*element);
    nameChapterFields(*element);

    // Set updating flag to prevent recursive updates
    m_isUpdating = true;

    // Populate fields
    m_chapterTitleEdit->setText(element->title);
    m_chapterWordCountLabel->setText(properties::numberText(pm.wordCount(elementId)));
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

void PropertiesPanel::nameChapterFields(const core::ProjectElement& element) {
    // The kind of the element names the group and the tooltips: "Story Information"
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, element)}};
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
    // The materials about the element; a file of the book is not linked (showChapterRows())
    if (element.hasKind()) {
        //: In Polish: {kind:m=Ten|f=Ta|n=To|p=Te} {kind} {kind:m=nie ma|f=nie ma|n=nie ma|p=nie
        //: mają} powiązanych materiałów.
        m_chapterMaterials->showLinked(
            element.id,
            core::fillWords(tr("{Kind:s=This|p=These} {kind} {kind:s=has|p=have} no linked "
                               "materials."),
                            nouns));
    }
}

void PropertiesPanel::showChapterRows(const core::ProjectElement& element) {
    // A file of the book outside its text has no status and no notes: only its title and its
    // words. An element of the Workshop, which the finished book does not have, has no status
    // either, and one with no text of its own (a material) no words.
    const bool bookFile = !element.hasKind();
    const std::optional<core::ElementPlace> at =
        m_book.project() != nullptr ? m_book.project()->placeOf(element.id) : std::nullopt;
    const bool workshop = at && at->place == core::BookPlace::Workshop;
    const bool text = core::ProjectManager::formOf(element) == core::ElementForm::Text;
    // A spread has a status, a left page always and its pages in the book, and no words
    const bool spread = core::ProjectManager::isSpread(element);
    m_chapterInfoLayout->setRowVisible(m_chapterStatusCombo,
                                       !bookFile && !workshop && (text || spread));
    m_chapterInfoLayout->setRowVisible(m_chapterFirstPage, !bookFile && !workshop && text);
    m_chapterInfoLayout->setRowVisible(m_spreadFirstPage, spread);
    m_chapterInfoLayout->setRowVisible(m_spreadFirstPageHint, spread);
    m_chapterInfoLayout->setRowVisible(m_chapterPagesLabel, spread);
    m_chapterInfoLayout->setRowVisible(m_chapterWordCountLabel, bookFile || text);
    m_spreadGroup->setVisible(spread);
    if (spread) {
        showSpread(element);
    }
    m_chapterNotesGroup->setVisible(!bookFile);
    m_chapterMaterials->setVisible(!bookFile);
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

void PropertiesPanel::selectChapterStatus(const QString& status) {
    const bool wasUpdating = m_isUpdating;
    m_isUpdating = true;
    // Draft, the first one, for a status the list does not have
    m_chapterStatusCombo->setCurrentIndex(std::max(m_chapterStatusCombo->findData(status), 0));
    m_isUpdating = wasUpdating;
}

void PropertiesPanel::onChapterTitleChanged() {
    if (m_isUpdating || m_currentChapterId.isEmpty()) {
        return;
    }

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectElement* element = pm.findElement(m_currentChapterId);
    if (element == nullptr) {
        return;
    }
    const QString previousTitle = element->title;

    const QString newTitle = m_chapterTitleEdit->text().trimmed();
    if (newTitle.isEmpty()) {
        // Restore original value
        m_chapterTitleEdit->setText(previousTitle);
        return;
    }
    if (newTitle == previousTitle) {
        return;
    }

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
    if (m_isUpdating || m_currentChapterId.isEmpty()) {
        return;
    }

    auto& logger = core::Logger::getInstance();
    auto& pm = m_book;

    const core::ProjectElement* element = pm.findElement(m_currentChapterId);
    if (element == nullptr) {
        return;
    }

    const QString statusCode = m_chapterStatusCombo->itemData(index).toString();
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
    // Save to .kchapter file (called on focus lost via eventFilter); a book open read-only
    // keeps its notes
    if (m_isUpdating || m_currentChapterId.isEmpty() ||
        m_book.findElement(m_currentChapterId) == nullptr || m_book.isReadOnly()) {
        return;
    }
    m_book.setNotes(m_currentChapterId, m_chapterNotesEdit->toPlainText());
}

}  // namespace kalahari::gui
