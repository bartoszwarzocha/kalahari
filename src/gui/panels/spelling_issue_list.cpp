// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_list.cpp
/// @brief The list of the Spelling and Grammar panel: a card for each misspelled word and
///        grammar issue, made only for the cards in view

#include "kalahari/gui/panels/spelling_issue_list.h"

#include "kalahari/editor/text_issue.h"
#include "kalahari/gui/panels/spelling_issue_card.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QEvent>
#include <QHash>
#include <QKeyEvent>
#include <QPoint>
#include <QRect>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

constexpr int CARD_SPACING = 6;     ///< Between the cards
constexpr int LIST_MARGIN = 2;      ///< Around the cards
constexpr int PLACE_PASSES = 6;     ///< Times the cards are placed again, measured meanwhile
constexpr int HINT_CARDS = 4;       ///< The list's preferred height, in folded cards
constexpr int HINT_WIDTH = 220;     ///< The list's preferred width
constexpr int MINIMUM_WIDTH = 120;  ///< The list's least width
constexpr int MEASURE_WIDTH = 240;  ///< The width an unfolded card is first measured at

/// @brief A page down from a card: the last card whose top is at most @p target, else the
///        next card (none past the last)
/// @param tops The top of each card (one more: the bottom of the list)
int pageDownFrom(const std::vector<int>& tops, int count, int index, int target) {
    int step = index;
    while (step + 1 < count && tops.at(step + 1) <= target) {
        ++step;
    }
    return step == index ? std::min(index + 1, count - 1) : step;
}

/// @brief A page up from a card: the first card whose top is at least @p target, else the
///        card before (none before the first)
int pageUpFrom(const std::vector<int>& tops, int index, int target) {
    int step = index;
    while (step > 0 && tops.at(step - 1) >= target) {
        --step;
    }
    return step == index ? std::max(index - 1, 0) : step;
}

}  // namespace

SpellingIssueList::SpellingIssueList(QWidget* parent)
    : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("spellingIssueList"));
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setFocusPolicy(Qt::StrongFocus);
    measureFolded();
    updatePositions();
}

void SpellingIssueList::setIssues(std::vector<SpellingPanelIssue> issues) {
    // The view stays on the first card it shows, as the cards before it come and go
    QString anchorKey;
    int anchorOffset = 0;
    const int scroll = verticalScrollBar()->value();
    for (int i = 0; i < count(); ++i) {
        if (m_tops.at(i) + heightOf(i) > scroll) {
            anchorKey = m_issues.at(i).key;
            anchorOffset = m_tops.at(i) - scroll;
            break;
        }
    }

    m_issues = std::move(issues);
    QHash<QString, QStringList> suggestions;
    QHash<QString, int> heights;
    for (const SpellingPanelIssue& issue : m_issues) {
        if (const auto found = m_suggestions.constFind(issue.key); found != m_suggestions.cend()) {
            suggestions.insert(issue.key, *found);
        }
        if (const auto found = m_expandedHeights.constFind(issue.key);
            found != m_expandedHeights.cend()) {
            heights.insert(issue.key, *found);
        }
    }
    m_suggestions = std::move(suggestions);
    m_expandedHeights = std::move(heights);
    if (indexOf(m_selectedKey) < 0) {
        m_selectedKey.clear();
    }

    updatePositions();
    if (const int anchor = indexOf(anchorKey); anchor >= 0) {
        verticalScrollBar()->setValue(m_tops.at(anchor) - anchorOffset);
    }
    placeCards();
}

int SpellingIssueList::indexOf(const QString& key) const {
    if (key.isEmpty()) {
        return -1;
    }
    const auto found = std::ranges::find(m_issues, key, &SpellingPanelIssue::key);
    return found == m_issues.cend() ? -1 : static_cast<int>(found - m_issues.cbegin());
}

void SpellingIssueList::setSelectedKey(const QString& key) {
    const QString selected = indexOf(key) >= 0 ? key : QString();
    if (selected != m_selectedKey) {
        m_selectedKey = selected;
        updatePositions();  // the selected card is unfolded, the one before folds
    }
    scrollToSelected();
}

int SpellingIssueList::selectedIndex() const {
    return indexOf(m_selectedKey);
}

void SpellingIssueList::setExpandedAll(bool all) {
    if (all != m_expandedAll) {
        m_expandedAll = all;
        updatePositions();
        placeCards();
    }
}

void SpellingIssueList::setReadOnly(bool readOnly) {
    if (readOnly != m_readOnly) {
        m_readOnly = readOnly;
        for (SpellingIssueCard* shown : std::as_const(m_shown)) {
            shown->setReadOnly(readOnly);
        }
    }
}

void SpellingIssueList::setAddPlaces(const AddPlaces& places) {
    if (places != m_addPlaces) {
        m_addPlaces = places;
        for (SpellingIssueCard* shown : std::as_const(m_shown)) {
            shown->setAddPlaces(places);
        }
    }
}

void SpellingIssueList::setKeysInside(bool inside) {
    if (inside != m_keysInside) {
        m_keysInside = inside;
        for (SpellingIssueCard* shown : std::as_const(m_shown)) {
            shown->setListFocused(inside);
        }
    }
}

void SpellingIssueList::setColors(const IssueCardColors& spelling, const IssueCardColors& grammar,
                                  const IssueCardColors& bookRule, const QColor& highlight) {
    m_spellingColors = spelling;
    m_grammarColors = grammar;
    m_bookRuleColors = bookRule;
    m_highlight = highlight;
    for (SpellingIssueCard* shown : std::as_const(m_shown)) {
        shown->setColors(colorsOf(shown->issue().issue.kind), m_highlight);
    }
}

const IssueCardColors& SpellingIssueList::colorsOf(editor::TextIssueKind kind) const {
    switch (kind) {
        case editor::TextIssueKind::Grammar: return m_grammarColors;
        case editor::TextIssueKind::BookRule: return m_bookRuleColors;
        case editor::TextIssueKind::Spelling: break;
    }
    return m_spellingColors;
}

void SpellingIssueList::setSuggestionProvider(SuggestionProvider provider) {
    m_suggestionProvider = std::move(provider);
    m_suggestions.clear();
    m_expandedHeights.clear();
    updatePositions();
    placeCards();
}

void SpellingIssueList::forgetSuggestions() {
    m_suggestions.clear();
    m_expandedHeights.clear();
    updatePositions();
    placeCards();
}

QStringList SpellingIssueList::suggestionsFor(const SpellingPanelIssue& issue) {
    if (issue.issue.kind != editor::TextIssueKind::Spelling) {
        return issue.issue.suggestions.mid(0, MAX_CARD_SUGGESTIONS);
    }
    if (const auto found = m_suggestions.constFind(issue.key); found != m_suggestions.cend()) {
        return *found;
    }
    const QStringList suggestions = m_suggestionProvider
                                        ? m_suggestionProvider(issue).mid(0, MAX_CARD_SUGGESTIONS)
                                        : QStringList();
    m_suggestions.insert(issue.key, suggestions);
    return suggestions;
}

SpellingIssueCard* SpellingIssueList::card(const QString& key) const {
    return m_shown.value(key, nullptr);
}

SpellingIssueCard* SpellingIssueList::selectedCard() const {
    return card(m_selectedKey);
}

QString SpellingIssueList::keyAt(const QPoint& viewportPoint) const {
    for (auto it = m_shown.cbegin(); it != m_shown.cend(); ++it) {
        if (it.value()->geometry().contains(viewportPoint)) {
            return it.key();
        }
    }
    return {};
}

int SpellingIssueList::pageStepFrom(int index, int pages) const {
    if (count() == 0) {
        return -1;
    }
    if (index < 0) {
        return pages > 0 ? 0 : count() - 1;
    }
    const int target = m_tops.at(index) + (pages * std::max(1, viewport()->height()));
    return pages > 0 ? pageDownFrom(m_tops, count(), index, target)
                     : pageUpFrom(m_tops, index, target);
}

QSize SpellingIssueList::sizeHint() const {
    return {HINT_WIDTH, (HINT_CARDS * (m_foldedHeight + CARD_SPACING)) + (2 * LIST_MARGIN)};
}

QSize SpellingIssueList::minimumSizeHint() const {
    return {MINIMUM_WIDTH, m_foldedHeight + (2 * LIST_MARGIN)};
}

void SpellingIssueList::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    updatePositions();
    placeCards();
}

void SpellingIssueList::scrollContentsBy(int /*dx*/, int /*dy*/) {
    // The cards are placed again where they are now, not moved with the view
    placeCards();
}

void SpellingIssueList::keyPressEvent(QKeyEvent* event) {
    // The panel moves the selection and acts on the selected card
    event->ignore();
}

void SpellingIssueList::changeEvent(QEvent* event) {
    QAbstractScrollArea::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        measureFolded();
        m_expandedHeights.clear();
        updatePositions();
        placeCards();
    }
}

bool SpellingIssueList::viewportEvent(QEvent* event) {
    // A right click on a card selects it first: the panel shows its menu
    if (event->type() == QEvent::ContextMenu) {
        event->ignore();
        return false;
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void SpellingIssueList::measureFolded() {
    // A card with a sample issue, in the viewport: the cards' font and style
    SpellingIssueCard probe(viewport());
    probe.setFont(font());
    SpellingPanelIssue sample;
    sample.issue.text = QStringLiteral("Wg");
    sample.issue.length = 2;
    sample.paragraphText = sample.issue.text;
    sample.number = 1;
    probe.setIssue(sample);
    probe.ensurePolished();
    m_foldedHeight = probe.sizeHint().height();

    sample.issue.kind = editor::TextIssueKind::Grammar;
    sample.issue.message = QStringLiteral("Wg");
    probe.setIssue(sample);
    probe.setSuggestions({QStringLiteral("Wg"), QStringLiteral("Wg")});
    probe.setSelected(true);
    probe.setExpanded(true);
    const int expanded = probe.heightForWidth(MEASURE_WIDTH);
    m_expandedEstimate =
        std::max(m_foldedHeight, expanded > 0 ? expanded : probe.sizeHint().height());
}

int SpellingIssueList::heightOf(int index) const {
    if (!isExpanded(index)) {
        return m_foldedHeight;
    }
    return m_expandedHeights.value(m_issues.at(index).key, m_expandedEstimate);
}

bool SpellingIssueList::isExpanded(int index) const {
    return m_expandedAll || m_issues.at(index).key == m_selectedKey;
}

void SpellingIssueList::updatePositions() {
    m_tops.resize(m_issues.size() + 1);
    int y = LIST_MARGIN;
    for (int i = 0; i < count(); ++i) {
        m_tops.at(i) = y;
        y += heightOf(i) + CARD_SPACING;
    }
    m_tops.back() = count() > 0 ? y - CARD_SPACING + LIST_MARGIN : 0;

    QScrollBar* bar = verticalScrollBar();
    const int viewHeight = viewport()->height();
    bar->setSingleStep(std::max(1, m_foldedHeight / 2));
    bar->setPageStep(std::max(1, viewHeight));
    bar->setRange(0, std::max(0, m_tops.back() - viewHeight));
}

std::vector<int> SpellingIssueList::indexesToShow() const {
    std::vector<int> indexes;
    if (m_issues.empty()) {
        return indexes;
    }
    const int top = verticalScrollBar()->value();
    const int bottom = top + viewport()->height();
    const auto first = std::upper_bound(m_tops.cbegin(), m_tops.cbegin() + count(), top);
    for (int i = std::max(0, static_cast<int>(first - m_tops.cbegin()) - 1);
         i < count() && m_tops.at(i) < bottom; ++i) {
        indexes.push_back(i);
    }
    // The selected card also out of view: the keys may be on its buttons
    const int selected = selectedIndex();
    if (selected >= 0 && std::ranges::find(indexes, selected) == indexes.cend()) {
        indexes.push_back(selected);
    }
    return indexes;
}

void SpellingIssueList::placeCards() {
    if (m_placing) {
        return;
    }
    const QScopedValueRollback<bool> placing(m_placing, true);
    if (m_tops.size() != m_issues.size() + 1) {
        updatePositions();
    }

    // The width changed: the unfolded cards are measured again
    const int width = cardWidth();
    if (width != m_measuredWidth) {
        m_measuredWidth = width;
        m_expandedHeights.clear();
        updatePositions();
    }

    // The unfolded cards are measured as they are made. Those above the top of the view move
    // the view with them, so the cards in view stay where they are
    QHash<QString, SpellingIssueCard*> made;
    for (int pass = 0; pass < PLACE_PASSES; ++pass) {
        if (!measureCards(made, width)) {
            break;
        }
    }
    showCards(made, width);

    SpellingIssueCard* selected = selectedCard();
    if (selected != m_lastSelectedCard) {
        m_lastSelectedCard = selected;
        emit selectedCardChanged();
    }
}

bool SpellingIssueList::measureCards(QHash<QString, SpellingIssueCard*>& made, int width) {
    QScrollBar* bar = verticalScrollBar();
    const int top = bar->value();
    int shift = 0;
    bool moved = false;
    for (const int i : indexesToShow()) {
        const QString& key = m_issues.at(i).key;
        SpellingIssueCard* shown = made.value(key, nullptr);
        if (shown == nullptr) {
            shown = cardFor(i);
            made.insert(key, shown);
        }
        fillCard(shown, i);
        const int change = measureCard(shown, i, width);
        if (change == 0) {
            continue;
        }
        moved = true;
        if (m_tops.at(i) < top) {
            shift += change;
        }
    }
    if (!moved) {
        return false;
    }
    updatePositions();
    if (shift != 0) {
        bar->setValue(top + shift);
    }
    return true;
}

int SpellingIssueList::measureCard(const SpellingIssueCard* card, int index, int width) {
    if (!isExpanded(index) || width <= 0) {
        return 0;
    }
    int height = card->heightForWidth(width);
    if (height <= 0) {
        height = card->sizeHint().height();
    }
    const int before = heightOf(index);
    m_expandedHeights.insert(m_issues.at(index).key, height);
    return height - before;
}

void SpellingIssueList::showCards(QHash<QString, SpellingIssueCard*>& made, int width) {
    const int scroll = verticalScrollBar()->value();
    QHash<QString, SpellingIssueCard*> kept;
    for (const int i : indexesToShow()) {
        const QString& key = m_issues.at(i).key;
        SpellingIssueCard* shown = made.take(key);
        if (shown == nullptr) {
            shown = cardFor(i);
            fillCard(shown, i);
        }
        shown->setGeometry(LIST_MARGIN, m_tops.at(i) - scroll, width, heightOf(i));
        shown->show();
        kept.insert(key, shown);
    }
    for (SpellingIssueCard* away : std::as_const(made)) {
        putAway(away);
    }
    for (auto it = m_shown.cbegin(); it != m_shown.cend(); ++it) {
        if (!kept.contains(it.key())) {
            putAway(it.value());
        }
    }
    m_shown = std::move(kept);
}

void SpellingIssueList::putAway(SpellingIssueCard* card) {
    if (card->isAncestorOf(QApplication::focusWidget())) {
        setFocus(Qt::OtherFocusReason);
    }
    card->hide();
    m_spare.append(card);
}

SpellingIssueCard* SpellingIssueList::cardFor(int index) {
    const QString& key = m_issues.at(index).key;
    if (SpellingIssueCard* shown = m_shown.take(key)) {
        return shown;
    }
    if (!m_spare.isEmpty()) {
        return m_spare.takeLast();
    }
    auto* made = new SpellingIssueCard(viewport());
    connect(made, &SpellingIssueCard::clicked, this,
            [this, made]() { emit cardClicked(made->issue().key); });
    connect(made, &SpellingIssueCard::suggestionChosen, this,
            [this, made](int suggestion) { emit suggestionChosen(made->issue().key, suggestion); });
    connect(made, &SpellingIssueCard::ignoreWordClicked, this,
            [this, made]() { emit ignoreWordClicked(made->issue().key); });
    connect(made, &SpellingIssueCard::addToDictionaryClicked, this,
            [this, made](bool toBook) { emit addToDictionaryClicked(made->issue().key, toBook); });
    connect(made, &SpellingIssueCard::ignoreRuleClicked, this,
            [this, made]() { emit ignoreRuleClicked(made->issue().key); });
    connect(made, &SpellingIssueCard::addNameClicked, this,
            [this, made]() { emit addNameClicked(made->issue().key); });
    connect(made, &SpellingIssueCard::editRuleClicked, this,
            [this, made]() { emit editRuleClicked(made->issue().key); });
    return made;
}

void SpellingIssueList::fillCard(SpellingIssueCard* card, int index) {
    const SpellingPanelIssue& issue = m_issues.at(index);
    const bool expanded = isExpanded(index);
    card->setColors(colorsOf(issue.issue.kind), m_highlight);
    card->setReadOnly(m_readOnly);
    card->setAddPlaces(m_addPlaces);
    card->setIssue(issue);
    if (expanded) {
        card->setSuggestions(suggestionsFor(issue));
    }
    card->setSelected(issue.key == m_selectedKey);
    card->setListFocused(m_keysInside);
    card->setExpanded(expanded);
}

void SpellingIssueList::scrollToSelected() {
    // The selected card made and measured first, so the whole of it comes into view
    placeCards();
    const int index = selectedIndex();
    if (index < 0) {
        return;
    }
    QScrollBar* bar = verticalScrollBar();
    const int top = m_tops.at(index);
    const int bottom = top + heightOf(index);
    const int viewTop = bar->value();
    const int viewHeight = viewport()->height();
    if (top - LIST_MARGIN < viewTop || bottom - top + (2 * LIST_MARGIN) > viewHeight) {
        bar->setValue(top - LIST_MARGIN);
    } else if (bottom + LIST_MARGIN > viewTop + viewHeight) {
        bar->setValue(bottom + LIST_MARGIN - viewHeight);
    }
    placeCards();
}

int SpellingIssueList::cardWidth() const {
    return std::max(0, viewport()->width() - (2 * LIST_MARGIN));
}

}  // namespace kalahari::gui
