// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotations_page.cpp
/// @brief Settings page: Annotations
///
/// The comments, to-dos and notes: who new ones are by, how large their marks in the text are,
/// their cards under the paragraphs (the editors follow these by themselves: EditorPanel
/// subscribes to them) and their colors (they reach the editors and the panel through the
/// theme: ThemeManager follows them).

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings/settings_pages.h"
#include "kalahari/gui/widgets/length_spin_box.h"

#include <nlohmann/json_fwd.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <utility>


namespace kalahari::gui {

namespace {

using json = nlohmann::json;

constexpr int CARD_FONT_STEP = 5;   ///< The size of the cards' text, in percent
constexpr int CARD_TINT_STEP = 10;  ///< How much of the kind's color the cards have, in percent
constexpr int MARK_SIZE_STEP = 10;  ///< The size of the marks in the text, in percent

/// The lines of a long annotation on its card when it is cut short
constexpr int SHORT_CARD_LINES = 3;
constexpr int LONG_CARD_LINES = 6;

using Cards = editor::AnnotationCardSettings;  ///< Their least and most values

} // namespace

AnnotationsPage::AnnotationsPage(Part part, QWidget* parent)
    : SettingsPage(parent)
{
    if (part == Part::Cards) {
        addCardSettings();
        pageLayout()->addStretch();
        return;
    }

    // New ones only: an annotation keeps the author it was written by
    QFormLayout* added = addGroup(tr("New Annotations"));
    auto* author = new QLineEdit();
    author->setObjectName(QStringLiteral("annotationsAuthor"));
    author->setPlaceholderText(tr("Your name or pen name"));
    addField(added, tr("Author:"), author, "annotations.author");
    addNote(added, tr("The name shown on new annotations. Without it, they have no author."));

    QFormLayout* marks = addGroup(tr("Marks in the Text"));
    auto* markSize = new QSpinBox();
    markSize->setObjectName(QStringLiteral("annotationsMarkSize"));
    markSize->setRange(editor::EditorAppearance::MIN_ANNOTATION_MARK_PERCENT,
                       editor::EditorAppearance::MAX_ANNOTATION_MARK_PERCENT);
    markSize->setSingleStep(MARK_SIZE_STEP);
    markSize->setSuffix(tr(" %"));
    markSize->setToolTip(tr("Size of the marks of comments, to-dos and notes in the text "
                            "(100% suits the text's font)"));
    addField(marks, tr("Mark Size:"), markSize, "editor.annotationMarkSize");

    // One color for each kind, kept for each theme
    QFormLayout* colors = addGroup(tr("Colors"));
    addNote(colors, tr("The colors of the annotations' marks in the text, of their cards under "
                       "the paragraphs, of the frame an annotation is written in on the paper and "
                       "of the cards in the Annotations panel. Each theme has its own colors: "
                       "these are the colors of the current theme."));
    using editor::AnnotationKind;
    addThemeColor(colors, tr("Comment"), editor::annotationColorKey(AnnotationKind::Comment));
    addThemeColor(colors, tr("To-do"), editor::annotationColorKey(AnnotationKind::Todo));
    addThemeColor(colors, tr("Note"), editor::annotationColorKey(AnnotationKind::Note));
    addOptimizeColorsCheckBox(colors);
    addRestoreColorsButton(colors);

    pageLayout()->addStretch();
}

void AnnotationsPage::addCardSettings()
{
    // A second way of showing the annotations in the text: a card under the paragraph of
    // each one's mark, in the continuous view
    QFormLayout* cards = addGroup(tr("Cards Under Paragraphs (Continuous View)"));
    QCheckBox* show = addCheckBox(cards, tr("Show annotation cards under paragraphs"),
                                  "editor.annotationCards.show");
    show->setObjectName(QStringLiteral("annotationCardsShow"));
    alignWithText(addNote(cards, tr("Same as View > Annotation Cards Under Paragraphs. In the "
                                    "page view annotations are always marks only.")),
                  show);

    // Of which kinds: one under another, as the three fit no narrow window side by side
    auto* kinds = new QWidget();
    auto* kindsLayout = new QVBoxLayout(kinds);
    kindsLayout->setContentsMargins(0, 0, 0, 0);
    const auto addKind = [this, kindsLayout](const QString& text, const QString& name,
                                             const std::string& key) {
        auto* box = new QCheckBox(text);
        box->setObjectName(name);
        kindsLayout->addWidget(box);
        bind(box, key);
        return box;
    };
    QCheckBox* comments = addKind(tr("comments"), QStringLiteral("annotationCardsComments"),
                                  "editor.annotationCards.comments");
    addKind(tr("to-dos"), QStringLiteral("annotationCardsTodos"), "editor.annotationCards.todos");
    addKind(tr("notes"), QStringLiteral("annotationCardsNotes"), "editor.annotationCards.notes");
    auto* kindsLabel = new QLabel(tr("Cards for:"));
    kindsLabel->setBuddy(comments);
    cards->addRow(kindsLabel, kinds);

    auto* afterOpening = new QComboBox();
    afterOpening->setObjectName(QStringLiteral("annotationCardsAfterOpening"));
    afterOpening->addItem(tr("expanded"), QStringLiteral("expanded"));
    afterOpening->addItem(tr("collapsed"), QStringLiteral("collapsed"));
    addField(cards, tr("After a chapter opens, annotations are:"), afterOpening,
             "editor.annotationCards.afterOpening");

    auto* distractionFree = new QComboBox();
    distractionFree->setObjectName(QStringLiteral("annotationCardsDistractionFree"));
    distractionFree->addItem(tr("show the cards"), QStringLiteral("show"));
    distractionFree->addItem(tr("hide the cards"), QStringLiteral("hide"));
    addField(cards, tr("In Distraction-Free:"), distractionFree,
             "editor.annotationCards.distractionFree");

    // A short text with a note under it, which wraps in a narrow window
    QCheckBox* highlight = addCheckBox(cards, tr("Highlight the fragment"),
                                       "editor.annotationCards.highlightFragment");
    highlight->setObjectName(QStringLiteral("annotationCardsHighlight"));
    alignWithText(addNote(cards, tr("While the mouse is on a card, its fragment in the text is "
                                    "highlighted.")),
                  highlight);

    // How the cards look
    //: The group of Settings > Annotations > Cards Under Paragraphs. In Polish: Wygląd kart
    QFormLayout* look = addGroup(tr("Look of the Cards"));

    // Two looks of a card, two of a collapsed one: a setting each, one of two words, with the
    // meaning of the chosen one under the list
    addChoice(look, tr("Card look:"),
              {{.text = tr("Full"), .value = QStringLiteral("full"),
                .note = tr("The kind, the author and the date above the text.")},
               {.text = tr("Compact"), .value = QStringLiteral("compact"),
                .note = tr("The text alone, the author and the date at its end.")}},
              "editor.annotationCards.look")
        ->setObjectName(QStringLiteral("annotationCardsLook"));
    addChoice(look, tr("Collapsed annotation:"),
              {{.text = tr("Mark only"), .value = QStringLiteral("mark"),
                .note = tr("Its mark in the text alone, as without the cards.")},
               {.text = tr("One line"), .value = QStringLiteral("line"),
                .note = tr("A line with the start of its text under the paragraph.")}},
              "editor.annotationCards.collapsedLook")
        ->setObjectName(QStringLiteral("annotationCardsCollapsed"));

    auto* longLines = new QComboBox();
    longLines->setObjectName(QStringLiteral("annotationCardsLongLines"));
    longLines->addItem(tr("show whole"), 0);
    longLines->addItem(tr("cut short to 3 lines"), SHORT_CARD_LINES);
    longLines->addItem(tr("cut short to 6 lines"), LONG_CARD_LINES);
    addField(look, tr("Long annotations:"), longLines, "editor.annotationCards.longLines");

    auto* fontSize = new QSpinBox();
    fontSize->setObjectName(QStringLiteral("annotationCardsFontSize"));
    fontSize->setRange(Cards::MIN_FONT_PERCENT, Cards::MAX_FONT_PERCENT);
    fontSize->setSingleStep(CARD_FONT_STEP);
    fontSize->setSuffix(tr(" % of the chapter's text"));
    addField(look, tr("Card text size:"), fontSize, "editor.annotationCards.fontSize");

    // The same room on the left and the right of the cards
    auto* sideMargin = new LengthSpinBox(LengthUnit::Millimeters, 0.0, Cards::MAX_SIDE_MARGIN_MM);
    sideMargin->setObjectName(QStringLiteral("annotationCardsSideMargin"));
    //: The room between a card and the left and right edges of the text. In Polish: Margines
    //: z boków:
    addField(look, tr("Margin on both sides:"), sideMargin, "editor.annotationCards.sideMargin");

    // How much of the kind's color the cards have: from subtle to strong
    auto* tintRow = new QWidget();
    auto* tintLayout = new QHBoxLayout(tintRow);
    tintLayout->setContentsMargins(0, 0, 0, 0);
    auto* tint = new QSlider(Qt::Horizontal);
    tint->setObjectName(QStringLiteral("annotationCardsTint"));
    tint->setRange(Cards::MIN_TINT_PERCENT, Cards::MAX_TINT_PERCENT);
    tint->setSingleStep(CARD_TINT_STEP);
    tint->setPageStep(CARD_TINT_STEP);
    auto* subtle = new QLabel(tr("subtle"));
    auto* strong = new QLabel(tr("strong"));
    tintLayout->addWidget(subtle);
    tintLayout->addWidget(tint, 1);
    tintLayout->addWidget(strong);
    auto* tintLabel = new QLabel(tr("Card background:"));
    tintLabel->setBuddy(tint);
    tint->setAccessibleName(tr("Card background"));
    tint->setAccessibleDescription(tr("From subtle to strong"));
    look->addRow(tintLabel, tintRow);
    auto& settings = core::SettingsManager::getInstance();
    Binding tintBinding;
    tintBinding.key = []() { return std::string("editor.annotationCards.tint"); };
    tintBinding.stored = [&settings]() {
        return json(settings.get<int>("editor.annotationCards.tint"));
    };
    tintBinding.shown = [tint]() { return json(tint->value()); };
    tintBinding.show = [tint](const json& value) {
        if (value.is_number()) {
            tint->setValue(static_cast<int>(value.get<double>()));
        }
    };
    tintBinding.store = [&settings](const json& value) {
        settings.set<int>("editor.annotationCards.tint", value.get<int>());
    };
    bindCustom(std::move(tintBinding));
}

} // namespace kalahari::gui
