// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page.cpp
/// @brief The card of a material, short in the Properties panel and full on a tab of its
/// own: its parts, its description and the full card

#include "kalahari/gui/panels/material_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/source_boxes.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/own_fields_box.h"

#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <string>
#include <string_view>

namespace kalahari::gui {

namespace {

/// Space between the groups of the card
constexpr int GROUP_GAP = 11;

/// Height of the description on the short card: at least and at most
constexpr int DESCRIPTION_HEIGHT = 80;
constexpr int MAXIMUM_DESCRIPTION_HEIGHT = 200;
/// Height of the description on the full card at least: the place to write
constexpr int FULL_DESCRIPTION_HEIGHT = 180;

/// Margin around the full card on its tab
constexpr int CARD_MARGIN = 16;

/// The settings of the texts of the cover: their unit and targets
constexpr std::string_view COVER_SETTINGS = "materials.cover.";
/// The settings of the sources: the style of the bibliography and the form of the references
constexpr std::string_view SOURCE_SETTINGS = "materials.sources.";

/// Whether setting @p key changes the card: the settings of the texts of the cover and of the
/// sources, and the paragraphs of the links (core::LinkRoles::PARAGRAPHS_SETTING)
bool isCardSetting(const std::string& key) {
    return key.starts_with(COVER_SETTINGS) || key.starts_with(SOURCE_SETTINGS) ||
           key == core::LinkRoles::PARAGRAPHS_SETTING;
}

using card::cutOffChildren;

/// Show @p box with @p element when @p shown, hide it otherwise; @p box may be null (a group
/// only the full card has)
template <typename Box>
void showBoxIf(Box* box, bool shown, const core::ProjectElement& element) {
    if (box == nullptr) {
        return;
    }
    box->setVisible(shown);
    if (shown) {
        box->showMaterial(element);
    }
}

}  // namespace

MaterialPage::MaterialPage(core::ProjectManager& book, QWidget* parent, bool full)
    : QWidget(parent), m_full(full), m_book(book) {
    setObjectName(full ? QStringLiteral("materialFullCard") : QStringLiteral("materialPage"));
    createInfoGroup();
    // A material that can be a source: on the full card its bibliographic description and its
    // entry in the bibliography above its description
    if (full) {
        m_sourceBox = new SourceDescriptionBox(m_book, this);
        m_entryBox = new BibliographyEntryBox(m_book, this);
    }
    createDescriptionGroup();
    // A quote: where it comes from, under its words; on the short card the entry of a source
    // in the bibliography of the book
    m_quoteBox = new QuoteSourceBox(m_book, this);
    if (!full) {
        m_entryBox = new BibliographyEntryBox(m_book, this, true);
    }

    // The data of a material of the cover, between its text and its own fields
    createCoverGroup();

    // The bookmarks of a PDF, and on the full card the quotes from a source
    m_bookmarksBox = new BookmarksBox(m_book, this);
    if (full) {
        m_quotesBox = new SourceQuotesBox(m_book, this);
    }
    connectSourceParts();

    // The writer's own fields
    //: In Polish: Własne pola materiału
    m_fieldsBox = new OwnFieldsBox(m_book, QStringLiteral("material"),
                                   tr("Own fields of the material"), full, this);
    connect(m_fieldsBox, &OwnFieldsBox::changed, this, &MaterialPage::changed);
    layOutGroups(createLinksGroup());
    connectChanges();
}

MaterialPage::~MaterialPage() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
    cutOffChildren(this);
}

void MaterialPage::showMaterial(const QString& elementId) {
    m_elementId = elementId;
    refresh();
}

void MaterialPage::refresh() {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    m_updating = true;
    const QHash<QString, core::KindWords> nouns{
        {QStringLiteral("kind"), wordsOf(m_book, *element)}};
    //: In Polish: Informacje o {kind:locative}
    m_infoGroup->setTitle(core::fillWords(tr("{Kind} Information"), nouns));

    m_cover = CoverNames::isCoverMaterial(*element);
    showSource(*element);

    if (!m_titleEdit->hasFocus()) {
        m_titleEdit->setText(element->title);
    }
    if (!m_descriptionEdit->hasFocus()) {
        m_descriptionEdit->setPlainText(element->description);
    }
    m_fieldsBox->showFields(m_elementId, element->fields);
    fillLinks(*element);
    showCover(*element);
    showSourceParts(*element);

    const bool readOnly = m_book.isReadOnly();
    m_titleEdit->setReadOnly(readOnly);
    m_descriptionEdit->setReadOnly(readOnly);
    m_updating = false;
    updateButtons();
}

void MaterialPage::connectChanges() {
    // The icons of the kinds, of a file that is no picture and of the links
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &MaterialPage::refresh);
    // The links changed elsewhere, or their paragraphs moved when a chapter was saved
    connect(&m_book, &core::ProjectManager::linksChanged, this, [this]() {
        if (const core::ProjectElement* element = m_book.findElement(m_elementId)) {
            fillLinks(*element);
        }
    });
    // The settings may change on another thread, the card changes on this one
    m_settingsListener = core::SettingsManager::getInstance().subscribe(
        [page = QPointer<MaterialPage>(this)](const std::string& key) {
            if (page == nullptr || !isCardSetting(key)) {
                return;
            }
            QMetaObject::invokeMethod(
                page,
                [page, key]() {
                    if (page != nullptr) {
                        page->applySetting(key);
                    }
                },
                Qt::QueuedConnection);
        });
}

void MaterialPage::applySetting(const std::string& key) {
    // The style of the bibliography and the form of the references
    if (key.starts_with(SOURCE_SETTINGS)) {
        refresh();
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    if (key.starts_with(COVER_SETTINGS)) {
        // The unit and the targets of the texts of the cover
        showCover(*element);
    } else {
        // The paragraphs of the links shown or not
        fillLinks(*element);
    }
}

void MaterialPage::createDescriptionGroup() {
    // The description, saved when the field loses the keys
    //: The description of a material in the Properties panel. In Polish: Opis
    m_descriptionGroup = new QGroupBox(tr("Description"), this);
    auto* layout = new QVBoxLayout(m_descriptionGroup);
    layout->setContentsMargins(card::GROUP_MARGIN, card::GROUP_MARGIN, card::GROUP_MARGIN,
                               card::GROUP_MARGIN);
    m_descriptionEdit = new QPlainTextEdit(m_descriptionGroup);
    m_descriptionEdit->setObjectName(QStringLiteral("materialDescriptionEdit"));
    //: In Polish: Opis materiału
    m_descriptionEdit->setAccessibleName(tr("Description of the material"));
    //: In Polish: Wpisz opis...
    m_descriptionEdit->setPlaceholderText(tr("Enter a description..."));
    m_descriptionEdit->setTabChangesFocus(true);
    // On the full card the description is the place to write: a quotation, notes of a talk
    m_descriptionEdit->setMinimumHeight(m_full ? FULL_DESCRIPTION_HEIGHT : DESCRIPTION_HEIGHT);
    if (!m_full) {
        m_descriptionEdit->setMaximumHeight(MAXIMUM_DESCRIPTION_HEIGHT);
    }
    m_descriptionEdit->installEventFilter(this);
    layout->addWidget(m_descriptionEdit, 1);
    createCounter(layout);
    createBioRow(layout);
    connect(m_descriptionEdit, &QPlainTextEdit::textChanged, this, &MaterialPage::updateCounter);
}

void MaterialPage::showDescriptionTitle(const core::ProjectElement& element) {
    const bool text = m_cover && core::CoverMaterial::isText(element.cover.part);
    // The description of a text of the cover is its text
    if (text) {
        //: The text of a material of the cover, written in the program. In Polish: Treść
        m_descriptionGroup->setTitle(tr("Text"));
        //: In Polish: Treść materiału okładki
        m_descriptionEdit->setAccessibleName(tr("Text of the cover material"));
        //: In Polish: Wpisz treść...
        m_descriptionEdit->setPlaceholderText(tr("Enter the text..."));
    } else if (SourceNames::isQuote(element)) {
        // The description of a quote is its words
        //: The words of a quote, in the field of the description of its card. In Polish: Cytat
        m_descriptionGroup->setTitle(tr("Quote"));
        //: In Polish: Słowa cytatu
        m_descriptionEdit->setAccessibleName(tr("Words of the quote"));
        //: In Polish: Wpisz albo wklej słowa cytatu...
        m_descriptionEdit->setPlaceholderText(tr("Type or paste the words of the quote..."));
    } else {
        m_descriptionGroup->setTitle(tr("Description"));
        m_descriptionEdit->setAccessibleName(tr("Description of the material"));
        m_descriptionEdit->setPlaceholderText(tr("Enter a description..."));
    }
    m_coverGroup->setVisible(m_cover);
}

void MaterialPage::layOutGroups(QGroupBox* links) {
    if (m_full) {
        // The description of a source, its entry, the description and where a quote comes
        // from beside the data of the cover, the bookmarks, the quotes and the own fields; the
        // links under them
        auto* grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(GROUP_GAP);
        grid->addWidget(m_infoGroup, 0, 0, 1, 2);
        auto* left = new QVBoxLayout();
        left->setSpacing(GROUP_GAP);
        left->addWidget(m_sourceBox);
        left->addWidget(m_entryBox);
        left->addWidget(m_descriptionGroup, 1);
        left->addWidget(m_quoteBox);
        auto* right = new QVBoxLayout();
        right->setSpacing(GROUP_GAP);
        right->addWidget(m_coverGroup);
        right->addWidget(m_bookmarksBox);
        right->addWidget(m_quotesBox);
        right->addWidget(m_fieldsBox, 1);
        grid->addLayout(left, 1, 0);
        grid->addLayout(right, 1, 1);
        grid->addWidget(links, 2, 0, 1, 2);
        grid->setColumnStretch(0, 3);
        grid->setColumnStretch(1, 2);
        grid->setRowStretch(1, 1);
        grid->setRowStretch(3, 1);
    } else {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(GROUP_GAP);
        layout->addWidget(m_infoGroup);
        layout->addWidget(m_descriptionGroup);
        layout->addWidget(m_quoteBox);
        layout->addWidget(m_entryBox);
        layout->addWidget(m_coverGroup);
        layout->addWidget(m_bookmarksBox);
        layout->addWidget(m_fieldsBox);
        layout->addWidget(links);
        layout->addStretch(1);
    }
}

void MaterialPage::connectSourceParts() {
    const auto changedHere = [this](const QString& elementId) { emit changed(elementId); };
    const auto messageHere = [this](const QString& text) { emit message(text); };
    if (m_sourceBox != nullptr) {
        connect(m_sourceBox, &SourceDescriptionBox::changed, this, changedHere);
        connect(m_sourceBox, &SourceDescriptionBox::message, this, messageHere);
    }
    connect(m_entryBox, &BibliographyEntryBox::changed, this, changedHere);
    connect(m_entryBox, &BibliographyEntryBox::message, this, messageHere);
    connect(m_entryBox, &BibliographyEntryBox::requestSettings, this,
            &MaterialPage::requestSourceSettings);
    connect(m_bookmarksBox, &BookmarksBox::changed, this, changedHere);
    connect(m_bookmarksBox, &BookmarksBox::requestShowPage, this,
            &MaterialPage::requestShowPage);
    connect(m_quoteBox, &QuoteSourceBox::changed, this, changedHere);
    // The source of a quote opens on its card, or at the page of the quote in its preview
    connect(m_quoteBox, &QuoteSourceBox::requestOpenSource, this,
            [this](const QString& sourceId, const QString& page) {
                if (page.isEmpty()) {
                    emit requestOpenCard(sourceId);
                } else {
                    emit requestShowPage(sourceId, page);
                }
            });
    if (m_quotesBox != nullptr) {
        connect(m_quotesBox, &SourceQuotesBox::requestNewQuote, this,
                &MaterialPage::requestNewQuote);
        connect(m_quotesBox, &SourceQuotesBox::requestOpenQuote, this,
                &MaterialPage::requestOpenCard);
    }
}

void MaterialPage::showSourceParts(const core::ProjectElement& element) {
    // A material that can be a source: its description on the full card; its entry there,
    // and on the short card once it is a source; the quotes from it once it is one or has some
    const bool describable = SourceNames::canDescribe(element);
    const bool source = describable && !element.source.isEmpty();
    showBoxIf(m_sourceBox, describable, element);
    showBoxIf(m_entryBox, m_full ? describable : source, element);
    showBoxIf(m_quotesBox,
              m_quotesBox != nullptr && (source || !m_book.quotesOf(element.id).isEmpty()),
              element);
    // The bookmarks of a PDF, or of a file that has some
    const bool pdf =
        QFileInfo(element.file).suffix().compare(QLatin1String("pdf"), Qt::CaseInsensitive) == 0;
    showBoxIf(m_bookmarksBox, !element.bookmarks.isEmpty() || (!element.file.isEmpty() && pdf),
              element);
    // A quote: where it comes from, under its words
    showBoxIf(m_quoteBox, SourceNames::isQuote(element), element);
}

void MaterialPage::focusFirstField() {
    m_titleEdit->setFocus(Qt::OtherFocusReason);
    m_titleEdit->selectAll();
}

void MaterialPage::focusDescription() {
    m_descriptionEdit->setFocus(Qt::OtherFocusReason);
    m_descriptionEdit->moveCursor(QTextCursor::End);
}

void MaterialPage::updateButtons() {
    const bool readOnly = m_book.isReadOnly();
    m_fieldsBox->updateButtons();
    m_addLinkButton->setEnabled(!readOnly);
    m_removeLinkButton->setEnabled(!readOnly && m_linksList->currentItem() != nullptr);
}

void MaterialPage::saveTitle() {
    if (m_updating || m_elementId.isEmpty()) {
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly()) {
        return;
    }
    const QString previous = element->title;
    const QString title = m_titleEdit->text().trimmed();
    if (title.isEmpty() || title == previous) {
        m_titleEdit->setText(previous);
        return;
    }
    if (!m_book.renameElement(m_elementId, title)) {
        m_titleEdit->setText(previous);
        dialogs::MessageDialog::warning(this, tr("Rename Failed"), tr("Failed to save changes."));
        return;
    }
    emit titleChanged(m_elementId);
    emit changed(m_elementId);
}

void MaterialPage::saveDescription() {
    if (m_updating || m_elementId.isEmpty()) {
        return;
    }
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr || m_book.isReadOnly() ||
        element->description == m_descriptionEdit->toPlainText()) {
        return;
    }
    if (!m_book.setDescription(m_elementId, m_descriptionEdit->toPlainText())) {
        //: In Polish: Nie zapisano opisu
        dialogs::MessageDialog::warning(this, tr("Description Not Saved"),
                                        tr("Failed to save changes."));
        return;
    }
    emit changed(m_elementId);
}

QTableWidget* MaterialPage::fieldsTable() const {
    return m_fieldsBox->table();
}

QToolButton* MaterialPage::addFieldButton() const {
    return m_fieldsBox->addButton();
}

QToolButton* MaterialPage::removeFieldButton() const {
    return m_fieldsBox->removeButton();
}

void MaterialPage::addField() {
    m_fieldsBox->addField();
}

void MaterialPage::removeField() {
    m_fieldsBox->removeField();
}

bool MaterialPage::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_thumbnail && event->type() == QEvent::Resize &&
        m_thumbnail->property("thumbnailWidth").toInt() != m_thumbnail->width()) {
        updateThumbnail();
    }
    if (watched == m_descriptionEdit && event->type() == QEvent::FocusOut) {
        saveDescription();
    }
    if (watched == m_linksList && handleLinksKey(event)) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

MaterialCardPanel::MaterialCardPanel(core::ProjectManager& book, const QString& elementId,
                                     QWidget* parent)
    : QScrollArea(parent), m_book(book) {
    setObjectName(QStringLiteral("materialCardPanel"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    // The card fills the tab, however wide it is, with a margin around it
    auto* content = new QWidget(this);
    auto* row = new QHBoxLayout(content);
    row->setContentsMargins(CARD_MARGIN, CARD_MARGIN, CARD_MARGIN, CARD_MARGIN);
    m_page = new MaterialPage(m_book, content, true);
    row->addWidget(m_page);
    setWidget(content);
    setFocusProxy(m_page->titleEdit());
    m_page->showMaterial(elementId);
    setProperty("elementId", elementId);
    refresh();
}

QString MaterialCardPanel::elementId() const {
    return m_page->elementId();
}

void MaterialCardPanel::refresh() {
    const core::ProjectElement* element = m_book.findElement(elementId());
    if (element == nullptr) {
        return;
    }
    setProperty("tabIconId",
                NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), *element));
    m_page->refresh();
}

}  // namespace kalahari::gui
