// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page_cover_text.cpp
/// @brief The card of a material: the text of a material of the cover – its characters,
/// words and target, how the cover prints an opinion, the note About the Author

#include "kalahari/gui/panels/material_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/panels/card_parts.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// Height of the bar of the length at least
constexpr int BAR_HEIGHT = 6;

/// The own target of a text at most, in characters or words
constexpr int MAXIMUM_TARGET = 100000;

/// Space between the own target and its note
constexpr int NOTE_GAP = 8;

using card::hintLabel;

}  // namespace

void MaterialPage::createCounter(QVBoxLayout* layout) {
    // A text of the cover: its characters and words, its target and the bar of its length
    m_counter = new QWidget(m_descriptionGroup);
    auto* counterLayout = new QVBoxLayout(m_counter);
    counterLayout->setContentsMargins(0, 0, 0, 0);
    counterLayout->setSpacing(3);
    auto* countsRow = new QHBoxLayout();
    m_countsLabel = new QLabel(m_counter);
    m_countsLabel->setObjectName(QStringLiteral("coverCountsLabel"));
    m_targetLabel = new QLabel(m_counter);
    m_targetLabel->setObjectName(QStringLiteral("coverTargetLabel"));
    m_targetLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    countsRow->addWidget(m_countsLabel, 1);
    countsRow->addWidget(m_targetLabel);
    counterLayout->addLayout(countsRow);
    m_targetBar = new QProgressBar(m_counter);
    m_targetBar->setObjectName(QStringLiteral("coverTargetBar"));
    m_targetBar->setTextVisible(false);
    m_targetBar->setMaximumHeight(std::max(BAR_HEIGHT, fontMetrics().height() / 2));
    //: In Polish: Długość względem celu
    m_targetBar->setAccessibleName(tr("Length against the target"));
    counterLayout->addWidget(m_targetBar);
    if (m_full) {
        createTargetRow(counterLayout);
    }
    layout->addWidget(m_counter);
    m_counter->hide();
}

void MaterialPage::createTargetRow(QVBoxLayout* layout) {
    m_targetRow = new QWidget(m_counter);
    auto* targetLayout = new QHBoxLayout(m_targetRow);
    targetLayout->setContentsMargins(0, 3, 0, 0);
    //: The own target length of one text of the cover. In Polish: Docelowa dłu&gość:
    auto* targetCaption = new QLabel(tr("Target le&ngth:"), m_targetRow);
    m_targetSpin = new QSpinBox(m_targetRow);
    m_targetSpin->setObjectName(QStringLiteral("coverTargetSpin"));
    m_targetSpin->setRange(0, MAXIMUM_TARGET);
    m_targetSpin->setKeyboardTracking(false);
    targetCaption->setBuddy(m_targetSpin);
    m_targetUnit = new QLabel(m_targetRow);
    auto* targetNote = hintLabel(
        m_targetRow,
        //: In Polish: Dotyczy tylko tego materiału; domyślną długość rodzaju ustawisz w
        //: Ustawieniach > Nawigator.
        tr("Of this material only; the default of its kind is in Settings > Navigator."),
        "coverTargetNote");
    targetLayout->addWidget(targetCaption);
    targetLayout->addWidget(m_targetSpin);
    targetLayout->addWidget(m_targetUnit);
    targetLayout->addSpacing(NOTE_GAP);
    targetLayout->addWidget(targetNote, 1);
    layout->addWidget(m_targetRow);
    m_printedLabel = hintLabel(m_counter, QString(), "coverPrintedLabel");
    m_printedLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_printedLabel);
    connect(m_targetSpin, &QSpinBox::valueChanged, this, &MaterialPage::saveTarget);
}

void MaterialPage::createBioRow(QVBoxLayout* layout) {
    // A note about the author of the cover can start from the note of the book
    m_bioRow = new QWidget(m_descriptionGroup);
    m_bioRow->setObjectName(QStringLiteral("coverBioRow"));
    auto* bioLayout = new QVBoxLayout(m_bioRow);
    bioLayout->setContentsMargins(0, 3, 0, 0);
    bioLayout->setSpacing(3);
    //: Copies the text of the note About the Author of the back part of the book into a note
    //: about the author of the cover. In Polish: Weź tekst z noty o autorze
    m_bioButton = new QPushButton(tr("Take the Text of About the Author"), m_bioRow);
    m_bioButton->setObjectName(QStringLiteral("coverBioButton"));
    m_bioButton->setIcon(
        core::ArtProvider::getInstance().getIcon("edit.copy", core::IconContext::Button));
    bioLayout->addWidget(m_bioButton, 0, Qt::AlignLeft);
    bioLayout->addWidget(hintLabel(
        m_bioRow,
        //: Under the button that takes the text of the note About the Author. In Polish:
        //: Kopiuje treść „Noty o autorze” z części końcowej; dalej oba teksty zmienia się
        //: osobno.
        tr("Copies the text of \"About the Author\" of the back part; from then on the two "
           "texts are changed apart."),
        "coverBioNote"));
    layout->addWidget(m_bioRow);
    m_bioRow->hide();
    connect(m_bioButton, &QPushButton::clicked, this, &MaterialPage::takeAboutAuthor);
    // A note About the Author added or deleted in the Navigator while the card is open
    connect(&m_book, &core::ProjectManager::projectChanged, this, [this]() {
        if (!m_bioRow->isHidden()) {
            updateBioButton();
        }
    });
}

void MaterialPage::showTarget(const QString& part) {
    // The own target, in the unit of the settings; 0: the target of its part
    if (m_targetSpin == nullptr) {
        return;
    }
    using core::CoverMaterial;
    const bool words = CoverMaterial::countsWords();
    const QSignalBlocker targetBlocker(m_targetSpin);
    m_targetSpin->setValue(words ? m_coverData.targetWords : m_coverData.targetCharacters);
    //: The own target length of a text of the cover when it has none: the default of its
    //: kind; %1 its length. In Polish: jak w Ustawieniach (%1)
    m_targetSpin->setSpecialValueText(
        tr("as in the settings (%1)")
            .arg(QLocale().toString(CoverMaterial::defaultTargetOf(part, words))));
    m_targetSpin->setReadOnly(m_book.isReadOnly());
    m_targetUnit->setText(CoverNames::unitName(words));
}

void MaterialPage::updateCounter() {
    using core::CoverMaterial;
    const bool text = m_cover && CoverMaterial::isText(m_coverData.part);
    m_counter->setVisible(text);
    if (!text) {
        return;
    }
    const QString body = m_descriptionEdit->toPlainText();
    const int characters = CoverMaterial::lengthOf(body, false);
    const int words = CoverMaterial::lengthOf(body, true);
    m_countsLabel->setText(CoverNames::countsText(characters, words));

    const bool inWords = CoverMaterial::countsWords();
    const int target = CoverMaterial::targetOf(m_coverData, inWords);
    m_targetLabel->setVisible(target > 0);
    m_targetBar->setVisible(target > 0);
    if (m_targetRow != nullptr) {
        m_targetRow->setVisible(CoverMaterial::hasTarget(m_coverData.part));
    }
    if (target > 0) {
        const int length = inWords ? words : characters;
        const bool over = length > target;
        m_targetBar->setRange(0, target);
        m_targetBar->setValue(std::min(length, target));
        // Past the target the bar and its words take the warning color of the theme
        QPalette warning;
        if (over) {
            const QColor color = core::ThemeManager::getInstance().getCurrentTheme().log.warning;
            warning.setColor(QPalette::Highlight, color);
            warning.setColor(QPalette::WindowText, color);
        }
        m_targetBar->setPalette(warning);
        m_targetLabel->setPalette(warning);
        QFont font = m_targetLabel->font();
        font.setBold(over);
        m_targetLabel->setFont(font);
        m_targetLabel->setText(over ? CoverNames::overText(length - target, inWords)
                                    : CoverNames::targetText(target, inWords));
        m_targetBar->setAccessibleDescription(m_targetLabel->text());
    }
    if (m_printedLabel != nullptr) {
        const bool opinion = m_coverData.part == QLatin1String(CoverMaterial::OPINION) &&
                             !body.trimmed().isEmpty();
        m_printedLabel->setVisible(opinion);
        if (opinion) {
            //: How the cover prints an opinion, under its text; %1 the opinion in quotes with
            //: its author. In Polish: Na okładce: %1
            m_printedLabel->setText(tr("On the cover: %1")
                                        .arg(CoverNames::printedOpinion(body, m_coverData)));
        }
    }
}

void MaterialPage::saveTarget() {
    if (m_targetSpin == nullptr) {
        return;
    }
    const int value = m_targetSpin->value();
    const bool words = core::CoverMaterial::countsWords();
    saveCover([value, words](core::CoverData& cover) {
        (words ? cover.targetWords : cover.targetCharacters) = value;
    });
}

void MaterialPage::updateBioButton() {
    const core::ProjectBook* current = m_book.book();
    const bool has =
        current != nullptr && core::PublishingTexts::aboutAuthorOf(*current) != nullptr;
    m_bioButton->setEnabled(has && !m_book.isReadOnly());
    m_bioButton->setToolTip(
        has ? QString()
            //: The button that takes the text of the note About the Author, in a book
            //: without one. In Polish: Książka nie ma „Noty o autorze” w części końcowej.
            : tr("The book has no \"About the Author\" in its back part."));
}

void MaterialPage::takeAboutAuthor() {
    const core::ProjectBook* current = m_book.book();
    const core::ProjectElement* note =
        current != nullptr ? core::PublishingTexts::aboutAuthorOf(*current) : nullptr;
    if (note == nullptr || m_book.isReadOnly()) {
        return;
    }
    m_descriptionEdit->setPlainText(m_book.publishingTextOf(note->id).trimmed());
    saveDescription();
    //: The status bar after the text of the note About the Author is taken for a note about
    //: the author of the cover. In Polish: Skopiowano treść „Noty o autorze” z części końcowej.
    emit message(tr("The text of \"About the Author\" of the back part was copied."));
}

}  // namespace kalahari::gui
