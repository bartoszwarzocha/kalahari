// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_card.cpp
/// @brief The card of a misspelled word or a grammar issue in the Spelling and Grammar panel,
///        and the colors of the cards

#include "kalahari/gui/panels/spelling_issue_card.h"

#include "kalahari/editor/text_issue.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/panels/detail/spelling_issue_buttons.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractButton>
#include <QAction>
#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QMargins>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPoint>
#include <QRect>
#include <QRectF>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QString>
#include <QStringList>
#include <QTextDocumentFragment>
#include <QVBoxLayout>

#include <utility>

namespace kalahari::gui {

namespace {

using spelling_card::ActionButton;
using spelling_card::SuggestionButton;

constexpr int BAR_WIDTH = 4;               ///< The bar in the kind's color on the left of a card
constexpr qreal CORNER_RADIUS = 8.0;       ///< The rounded corners of a card
constexpr int SELECTED_FRAME = 2;          ///< The frame of the selected card
constexpr int CARD_PADDING = 8;            ///< Inside a card, after the bar and on the right
constexpr int CARD_TOP = 6;                ///< Inside a card, above its header
constexpr int CARD_BOTTOM = 7;             ///< Inside a card, below its last line
constexpr int HEADER_SPACING = 6;          ///< Between the kind and the paragraph
constexpr int ROW_SPACING = 5;             ///< Between the buttons of a row
constexpr int ROW_TOP = 5;                 ///< Above a row of buttons
constexpr double HEADER_FONT_SCALE = 0.9;  ///< The header's font, of the card's

/// @brief How much of the kind's color a card has on a light surface, and on a dark one
constexpr double LIGHT_TINT = 0.07;
constexpr double DARK_TINT = 0.14;

/// @brief A text in one line of a card: the line breaks in a paragraph become spaces
QString inOneLine(QString text) {
    text.replace(QChar::LineSeparator, QLatin1Char(' '));
    text.replace(QLatin1Char('\t'), QLatin1Char(' '));
    return text;
}

/// @brief The issue's text in the color of its kind between the words around it, for a label
QString issueHtml(const QString& before, const QString& text, const QString& after,
                  const QColor& color) {
    return QStringLiteral("%1<span style=\"font-weight:600; color:%2\">%3</span>%4")
        .arg(before.toHtmlEscaped(), color.name(), text.toHtmlEscaped(), after.toHtmlEscaped());
}

/// @brief A row of buttons of a card, which goes on in the next line on a narrow card
QWidget* buttonRow(QWidget* parent) {
    auto* row = new QWidget(parent);
    auto* layout = new FlowLayout(row, ROW_SPACING, ROW_SPACING);
    layout->setContentsMargins(0, ROW_TOP, 0, 0);
    return row;
}

}  // namespace

IssueCardColors issueCardColors(const QColor& kindColor, const QColor& surface,
                                const QColor& text) {
    IssueCardColors colors;
    colors.card = cardColorsOn(
        kindColor,
        mixedColor(surface, kindColor, isDarkSurface(surface) ? DARK_TINT : LIGHT_TINT), text);
    // The frame and the first suggestion in the color itself: the one the writer sees in the
    // settings. The suggestion's word on it in the color of the card's text or of the card,
    // whichever is seen better there, darker or lighter if it has to be to be read
    colors.border = kindColor;
    const AnnotationCardColors& card = colors.card;
    const bool textSeenBetter =
        contrastRatio(card.text, kindColor) >= contrastRatio(card.background, kindColor);
    colors.onBorder = readableColor(textSeenBetter ? card.text : card.background, kindColor,
                                    MIN_TEXT_CONTRAST);
    return colors;
}

// =============================================================================
// SpellingIssueCard
// =============================================================================

SpellingIssueCard::SpellingIssueCard(QWidget* parent)
    : QFrame(parent),
      m_kindLabel(new QLabel(this)),
      m_placeLabel(new QLabel(this)),
      m_messageLabel(new QLabel(this)),
      m_contextLabel(new QLabel(this)),
      m_suggestionRow(buttonRow(this)),
      m_noSuggestionsLabel(new QLabel(tr("(No suggestions)"), m_suggestionRow)),
      m_actionRow(buttonRow(this))
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setFocusPolicy(Qt::NoFocus);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(BAR_WIDTH + CARD_PADDING, CARD_TOP, CARD_PADDING, CARD_BOTTOM);
    layout->setSpacing(2);

    // Header: the kind and the paragraph
    auto* header = new QHBoxLayout();
    header->setSpacing(HEADER_SPACING);
    m_kindLabel->setObjectName(QStringLiteral("issueKind"));
    header->addWidget(m_kindLabel);
    m_placeLabel->setObjectName(QStringLiteral("issueMeta"));
    m_placeLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    header->addWidget(m_placeLabel, 1);
    layout->addLayout(header);

    // What is wrong (a grammar issue, unfolded)
    m_messageLabel->setObjectName(QStringLiteral("issueText"));
    m_messageLabel->setWordWrap(true);
    m_messageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_messageLabel->hide();
    layout->addWidget(m_messageLabel);

    // The words around the issue, or its sentence
    m_contextLabel->setObjectName(QStringLiteral("issueText"));
    m_contextLabel->setTextFormat(Qt::RichText);
    m_contextLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_contextLabel);

    // What to put in its place
    m_noSuggestionsLabel->setObjectName(QStringLiteral("issueMeta"));
    m_suggestionRow->layout()->addWidget(m_noSuggestionsLabel);
    m_suggestionRow->hide();
    layout->addWidget(m_suggestionRow);

    // Ignore it, or add the word to a dictionary: the one of the button, or the other one on
    // the menu of the arrow beside it
    for (int i = 0; i < 3; ++i) {
        auto* button = new ActionButton(m_actionRow);
        m_actionRow->layout()->addWidget(button);
        m_actionButtons.append(button);
    }
    connect(m_actionButtons.at(0), &QAbstractButton::clicked, this, [this]() {
        if (m_issue.issue.kind == editor::TextIssueKind::Grammar) {
            emit ignoreRuleClicked();
        } else {
            emit ignoreWordClicked();
        }
    });
    // The second one adds the word to a dictionary; at a place breaking a rule of the book
    // it opens the rule's window
    connect(m_actionButtons.at(1), &QAbstractButton::clicked, this, [this]() {
        if (m_issue.issue.kind == editor::TextIssueKind::BookRule) {
            emit editRuleClicked();
        } else {
            emit addToDictionaryClicked(m_addPlaces.bookDictionary && m_addPlaces.bookFirst);
        }
    });
    QAbstractButton* more = m_actionButtons.at(2);
    more->setObjectName(QStringLiteral("spellingAddMore"));
    more->setText(QStringLiteral("\u25BE"));
    more->setAccessibleName(tr("Other places to add the word"));
    connect(more, &QAbstractButton::clicked, this, [this, more]() { showMoreMenu(more); });
    m_actionRow->hide();
    layout->addWidget(m_actionRow);

    updateFonts();
}

void SpellingIssueCard::showMoreMenu(QAbstractButton* more) {
    // The other dictionary, and the word as a name of the book
    QMenu menu(this);
    const bool toBook = !m_addPlaces.bookFirst;
    const QAction* other = menu.addAction(toBook ? tr("Add to Book Dictionary")
                                                 : tr("Add to Your Words (All Books)"));
    //: Opens the window of a new name of the book's dictionary, with the word in it. In
    //: Polish: Dodaj imię lub nazwę…
    const QAction* name = menu.addAction(tr("Add Name..."));
    const QAction* chosen = nullptr;
    connect(&menu, &QMenu::triggered, &menu, [&chosen](const QAction* action) { chosen = action; });
    menu.exec(more->mapToGlobal(QPoint(0, more->height())));
    if (chosen == other) {
        emit addToDictionaryClicked(toBook);
    } else if (chosen == name) {
        emit addNameClicked();
    }
}

void SpellingIssueCard::setIssue(const SpellingPanelIssue& issue) {
    if (issue == m_issue) {
        return;
    }
    m_issue = issue;
    updateTexts();
    updateButtons();
}

void SpellingIssueCard::setExpanded(bool expanded) {
    if (expanded == m_expanded) {
        return;
    }
    m_expanded = expanded;
    updateTexts();
    updateButtons();
}

void SpellingIssueCard::setSuggestions(const QStringList& suggestions) {
    const QStringList shown = suggestions.mid(0, MAX_CARD_SUGGESTIONS);
    if (shown == m_suggestions) {
        return;
    }
    m_suggestions = shown;
    updateButtons();
}

QStringList SpellingIssueCard::suggestions() const {
    return m_suggestions;
}

void SpellingIssueCard::setSelected(bool selected) {
    if (selected == m_selected) {
        return;
    }
    m_selected = selected;
    updateButtons();
    update();
}

void SpellingIssueCard::setListFocused(bool focused) {
    if (focused != m_listFocused) {
        m_listFocused = focused;
        update();
    }
}

void SpellingIssueCard::setColors(const IssueCardColors& colors, const QColor& highlight) {
    if (colors == m_colors && highlight == m_highlight) {
        return;
    }
    m_colors = colors;
    m_highlight = highlight;
    applyColors();
    updateTexts();    // the issue's word is in the kind's color
    updateButtons();  // so is the first suggestion
    update();
}

void SpellingIssueCard::setReadOnly(bool readOnly) {
    if (readOnly != m_readOnly) {
        m_readOnly = readOnly;
        updateButtons();
    }
}

void SpellingIssueCard::setAddPlaces(const AddPlaces& places) {
    if (places != m_addPlaces) {
        m_addPlaces = places;
        updateButtons();
    }
}

QList<QAbstractButton*> SpellingIssueCard::suggestionButtons() const {
    return m_suggestionButtons.mid(0, m_suggestions.size());
}

QList<QAbstractButton*> SpellingIssueCard::actionButtons() const {
    QList<QAbstractButton*> shown;
    for (QAbstractButton* button : m_actionButtons) {
        if (!button->isHidden()) {
            shown.append(button);
        }
    }
    return shown;
}

QList<QAbstractButton*> SpellingIssueCard::buttons() const {
    if (!m_expanded) {
        return {};
    }
    return suggestionButtons() + actionButtons();
}

QString SpellingIssueCard::contextText() const {
    return QTextDocumentFragment::fromHtml(m_contextLabel->text()).toPlainText();
}

void SpellingIssueCard::updateTexts() {
    const editor::TextIssue& issue = m_issue.issue;
    const bool spelling = issue.kind == editor::TextIssueKind::Spelling;
    switch (issue.kind) {
        case editor::TextIssueKind::Spelling: m_kindLabel->setText(tr("Spelling")); break;
        case editor::TextIssueKind::Grammar: m_kindLabel->setText(tr("Grammar")); break;
        case editor::TextIssueKind::BookRule: m_kindLabel->setText(tr("Book rule")); break;
    }
    //: The place of a misspelled word or a grammar issue on its card: the paragraph's number
    //: among those with text. In Polish: akapit %1
    QString place = tr("paragraph %1").arg(m_issue.number);
    if (!m_issue.noteNumber.isEmpty()) {
        place = m_issue.endnote
                    //: The place of an issue in the text of an endnote, on its card: the number
                    //: of the paragraph with the note's number, the note's number. In Polish:
                    //: akapit %1, przypis końcowy %2
                    ? tr("paragraph %1, endnote %2")
                          .arg(QString::number(m_issue.number), m_issue.noteNumber)
                    //: The same in the text of a footnote. In Polish: akapit %1, przypis
                    //: dolny %2
                    : tr("paragraph %1, footnote %2")
                          .arg(QString::number(m_issue.number), m_issue.noteNumber);
    }
    m_placeLabel->setText(place);
    setAccessibleName(QStringLiteral("%1, %2: %3")
                          .arg(m_kindLabel->text(), m_placeLabel->text(), inOneLine(issue.text)));

    const QString message = issue.message.isEmpty() ? issue.shortMessage : issue.message;
    m_messageLabel->setText(message);
    m_messageLabel->setVisible(m_expanded && !spelling && !message.isEmpty());

    m_contextLabel->setWordWrap(m_expanded);
    if (m_expanded) {
        const IssueContext sentence =
            sentenceContext(m_issue.paragraphText, issue.start - m_issue.contextOffset,
                            issue.length);
        m_contextLabel->setText(issueHtml(inOneLine(sentence.before), inOneLine(issue.text),
                                          inOneLine(sentence.after), m_colors.card.kindName));
    } else {
        updateShortContext();
    }
}

void SpellingIssueCard::updateShortContext() {
    if (m_expanded) {
        return;
    }
    const editor::TextIssue& issue = m_issue.issue;
    const IssueContext context =
        shortContext(m_issue.paragraphText, issue.start - m_issue.contextOffset, issue.length);

    // As much as the line holds
    const QMargins margins = layout()->contentsMargins();
    QFont textFont = m_contextLabel->font();
    textFont.setWeight(QFont::DemiBold);
    const IssueLine line = fittedLine(
        {.before = inOneLine(context.before),
         .text = inOneLine(issue.text),
         .after = inOneLine(context.after)},
        m_contextLabel->font(), textFont, width() - margins.left() - margins.right() - 2);
    m_contextLabel->setText(issueHtml(line.before, line.text, line.after, m_colors.card.kindName));
}

void SpellingIssueCard::updateButtons() {
    updateSuggestionButtons();
    updateActionButtons();
}

void SpellingIssueCard::updateSuggestionButtons() {
    while (m_suggestionButtons.size() < m_suggestions.size()) {
        auto* button = new SuggestionButton(m_suggestionRow);
        const auto index = static_cast<int>(m_suggestionButtons.size());
        connect(button, &QAbstractButton::clicked, this,
                [this, index]() { emit suggestionChosen(index); });
        m_suggestionRow->layout()->addWidget(button);
        m_suggestionButtons.append(button);
    }
    for (qsizetype i = 0; i < m_suggestionButtons.size(); ++i) {
        auto* button = static_cast<SuggestionButton*>(m_suggestionButtons.at(i));
        const bool shown = i < m_suggestions.size();
        button->setVisible(shown);
        if (!shown) {
            continue;
        }
        button->setText(m_suggestions.at(i));
        button->setNumber(m_selected ? static_cast<int>(i) + 1 : 0);
        button->setPrimary(i == 0);
        button->setColors(m_colors.border, m_colors.onBorder, m_highlight);
        button->setEnabled(!m_readOnly);
        button->setToolTip(m_readOnly ? readOnlyReason() : QString());
        button->setFocusPolicy(m_selected ? Qt::StrongFocus : Qt::NoFocus);
    }
    m_noSuggestionsLabel->setVisible(m_suggestions.isEmpty());
    m_suggestionRow->setVisible(m_expanded);
}

void SpellingIssueCard::updateActionButtons() {
    // Greyed out in a text only read as well, as in the menu of the wave
    const editor::TextIssueKind kind = m_issue.issue.kind;
    const bool spelling = kind == editor::TextIssueKind::Spelling;
    const bool bookRule = kind == editor::TextIssueKind::BookRule;
    m_actionButtons.at(0)->setText(kind == editor::TextIssueKind::Grammar ? tr("Ignore Rule")
                                                                          : tr("Ignore Word"));
    m_actionButtons.at(1)->setText(addButtonText(bookRule));
    m_actionButtons.at(1)->setVisible(spelling || (bookRule && m_addPlaces.bookDictionary));
    m_actionButtons.at(2)->setVisible(spelling && m_addPlaces.bookDictionary);
    for (QAbstractButton* button : std::as_const(m_actionButtons)) {
        button->setEnabled(!m_readOnly);
        button->setToolTip(m_readOnly ? readOnlyReason() : QString());
        button->setFocusPolicy(m_selected ? Qt::StrongFocus : Qt::NoFocus);
    }
    m_actionRow->setVisible(m_expanded);
}

QString SpellingIssueCard::addButtonText(bool bookRule) const {
    if (bookRule) {
        //: Opens the window of the spelling rule of the book. In Polish: Zmień zasadę…
        return tr("Edit Rule...");
    }
    return m_addPlaces.bookDictionary && m_addPlaces.bookFirst ? tr("Add to Book Dictionary")
                                                               : tr("Add to Your Words");
}

void SpellingIssueCard::applyColors() {
    if (!m_colors.card.text.isValid()) {
        return;  // no colors yet: those of the palette
    }
    // In a style sheet, the colors stay through every polish of the panel's style
    setStyleSheet(QStringLiteral("QLabel#issueKind { color: %1; }"
                                 "QLabel#issueMeta { color: %2; }"
                                 "QLabel#issueText { color: %3; }")
                      .arg(m_colors.card.kindName.name(), m_colors.card.secondary.name(),
                           m_colors.card.text.name()));
}

void SpellingIssueCard::updateFonts() {
    QFont headerFont = font();
    if (headerFont.pointSizeF() > 0) {
        headerFont.setPointSizeF(headerFont.pointSizeF() * HEADER_FONT_SCALE);
    }
    QFont kindFont = headerFont;
    kindFont.setBold(true);
    m_kindLabel->setFont(kindFont);
    m_placeLabel->setFont(headerFont);

    QFont messageFont = font();
    messageFont.setWeight(QFont::DemiBold);
    m_messageLabel->setFont(messageFont);

    QFont noneFont = font();
    noneFont.setItalic(true);
    m_noSuggestionsLabel->setFont(noneFont);
}

void SpellingIssueCard::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QPainterPath shape;
    shape.addRoundedRect(QRectF(rect()), CORNER_RADIUS, CORNER_RADIUS);
    painter.fillPath(shape, m_colors.card.background.isValid() ? m_colors.card.background
                                                               : palette().color(QPalette::Base));

    // The bar in the kind's color, cut by the rounded corners
    painter.save();
    painter.setClipPath(shape);
    painter.fillRect(QRect(0, 0, BAR_WIDTH, height()), m_colors.card.kind.isValid()
                                                           ? m_colors.card.kind
                                                           : palette().color(QPalette::Mid));
    painter.restore();

    // The frame in the kind's color; the selected card's is stronger, in the highlight's
    // color while the keys are in the list (where they act on it)
    const int frame = m_selected ? SELECTED_FRAME : 1;
    QColor color = m_colors.border.isValid() ? m_colors.border : palette().color(QPalette::Mid);
    if (m_selected && m_listFocused && m_highlight.isValid()) {
        color = m_highlight;
    }
    const qreal inset = frame / 2.0;
    painter.setPen(QPen(color, frame));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset),
                            CORNER_RADIUS - inset, CORNER_RADIUS - inset);
}

void SpellingIssueCard::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        emit clicked();
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void SpellingIssueCard::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    updateShortContext();
}

void SpellingIssueCard::changeEvent(QEvent* event) {
    QFrame::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        updateFonts();
    }
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        updateShortContext();
    }
}

}  // namespace kalahari::gui
