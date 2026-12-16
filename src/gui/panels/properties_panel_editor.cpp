// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_editor.cpp
/// @brief PropertiesPanel: the page of the text in the editor – its counts and the cards at its
///        cursor

#include "kalahari/gui/panels/properties_panel.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/panels/book_fields_box.h"
#include "kalahari/gui/panels/cursor_card_box.h"
#include "kalahari/gui/panels/detail/properties_panel_internal.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/paragraph_cards_box.h"
#include "kalahari/gui/utils/reading_time.h"
#include "kalahari/gui/widgets/relations_box.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QString>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>
#include <optional>

namespace kalahari::gui {

QWidget* PropertiesPanel::createEditorPage() {
    const properties::ScrollPage page = properties::scrollPage();

    // Editor header showing "Selection" or "Document"
    m_editorTitleLabel = properties::pageTitle(page.content);
    m_editorTitleLabel->setText(tr("Document Statistics"));
    page.layout->addWidget(m_editorTitleLabel);

    // Statistics group: the counts of the text, or of its selection (updateEditorStatistics())
    auto* statsGroup = new QGroupBox(tr("Statistics"), page.content);
    auto* statsLayout = properties::groupLayout<QFormLayout>(statsGroup);
    const auto addCount = [statsGroup, statsLayout](const QString& name, const QString& label,
                                                    const QString& toolTip) {
        auto* count = new QLabel(properties::numberText(0), statsGroup);
        count->setObjectName(name);
        count->setToolTip(toolTip);
        statsLayout->addRow(label, count);
        return count;
    };
    m_editorWordCountLabel =
        addCount(QStringLiteral("editorWordCount"), tr("Words:"), tr("Number of words"));
    m_editorCharCountLabel = addCount(QStringLiteral("editorCharCount"), tr("Characters:"),
                                      tr("Number of characters including spaces"));
    m_editorCharNoSpaceLabel =
        addCount(QStringLiteral("editorCharNoSpace"), tr("Characters (no spaces):"),
                 tr("Number of characters excluding spaces"));
    m_editorParagraphCountLabel = addCount(QStringLiteral("editorParagraphCount"),
                                           tr("Paragraphs:"), tr("Number of paragraphs"));
    m_editorReadingTimeLabel = addCount(
        QStringLiteral("editorReadingTime"), tr("Reading time:"),
        tr("Estimated reading time at %1 words per minute").arg(core::READING_WORDS_PER_MINUTE));
    m_editorReadingTimeLabel->setText(utils::readingTimeText(0));
    page.layout->addWidget(statsGroup);

    // Under the counts of a text of the book, the group of its versions, the card whose name
    // the cursor is in and the cards of its paragraph; the Chapter page of the text in front
    // has them as well (placeTextGroups())
    m_editorPageLayout = page.layout;
    m_cursorCard = new CursorCardBox(m_book, page.content);
    page.layout->addWidget(m_cursorCard);
    connect(m_cursorCard, &CursorCardBox::requestOpenCard, this,
            &PropertiesPanel::requestOpenCard);
    connect(m_cursorCard, &CursorCardBox::requestSettings, this,
            &PropertiesPanel::requestCardSettings);
    connect(m_cursorCard, &CursorCardBox::requestSelectCard, this,
            &PropertiesPanel::requestSelectCard);
    connect(m_cursorCard, &CursorCardBox::cardAdded, this, &PropertiesPanel::cardAdded);
    connect(m_cursorCard, &CursorCardBox::relationAdded, this, &PropertiesPanel::relationAdded);
    // Then the cards linked with the paragraph at the cursor of a chapter
    m_paragraphCards = new ParagraphCardsBox(m_book, page.content);
    page.layout->addWidget(m_paragraphCards);
    connect(m_paragraphCards, &ParagraphCardsBox::requestOpenCard, this,
            &PropertiesPanel::requestOpenCard);
    connect(m_paragraphCards, &ParagraphCardsBox::requestLink, this,
            &PropertiesPanel::requestLinkParagraphCard);
    // The names of the cards change in the book's dictionary, and the cards of the paragraph
    // with the links
    connect(&m_book, &core::ProjectManager::bookDictionaryChanged, this,
            &PropertiesPanel::updateCursorCard);
    connect(&m_book, &core::ProjectManager::linksChanged, this,
            &PropertiesPanel::updateCursorCard);

    page.layout->addStretch(1);
    return page.page;
}

void PropertiesPanel::showEditorProperties() {
    auto& logger = core::Logger::getInstance();
    logger.debug("PropertiesPanel::showEditorProperties()");

    forgetShown();
    updateEditorStatistics();
    updateCursorCard();
    // A text of the book in front has its versions under its counts, as the Navigator's
    // choice of it has them
    placeTextGroups(m_editorPageLayout);
    const QString textId = m_activeEditorPanel != nullptr
                               ? m_activeEditorPanel->property("elementId").toString()
                               : QString();
    showVersions(textId);
    showPage(Page::Editor);
}

void PropertiesPanel::placeTextGroups(QVBoxLayout* layout) {
    const std::initializer_list<QWidget*> groups{m_chapterVersionsGroup, m_cursorCard,
                                                 m_paragraphCards};
    if (layout == nullptr || std::ranges::all_of(groups, [layout](QWidget* group) {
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

    if (editorPanel == nullptr) {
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
    if (bookEditor == nullptr) {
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
    if (m_activeEditorPanel == nullptr) {
        return;
    }

    // Every signal of the editor the panel follows (setActiveEditor())
    if (const editor::BookEditor* bookEditor = m_activeEditorPanel->getBookEditor();
        bookEditor != nullptr) {
        disconnect(bookEditor, nullptr, this, nullptr);
    }

    m_activeEditorPanel = nullptr;
}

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
    if (m_activeEditorPanel == nullptr) {
        m_editorTitleLabel->setText(tr("No Editor"));
        for (QLabel* count : {m_editorWordCountLabel, m_editorCharCountLabel,
                              m_editorCharNoSpaceLabel, m_editorParagraphCountLabel}) {
            count->setText(properties::numberText(0));
        }
        m_editorReadingTimeLabel->setText(utils::readingTimeText(0));
        return;
    }

    const editor::BookEditor* bookEditor = m_activeEditorPanel->getBookEditor();
    if (bookEditor == nullptr) {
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

    m_editorWordCountLabel->setText(properties::numberText(counts.words));
    m_editorCharCountLabel->setText(properties::numberText(counts.characters));
    m_editorCharNoSpaceLabel->setText(properties::numberText(counts.nonSpaceCharacters));
    m_editorParagraphCountLabel->setText(properties::numberText(counts.paragraphs));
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

}  // namespace kalahari::gui
