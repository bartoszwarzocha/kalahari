// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_list.h
/// @brief The list of the Spelling and Grammar panel: a card for each misspelled word and
///        grammar issue, made only for the cards in view

#ifndef KALAHARI_GUI_PANELS_SPELLING_ISSUE_LIST_H
#define KALAHARI_GUI_PANELS_SPELLING_ISSUE_LIST_H

#include <kalahari/editor/text_issue.h>
#include <kalahari/gui/panels/spelling_issue_card.h>

#include <QAbstractScrollArea>
#include <QColor>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QWidget;

namespace kalahari::gui {

/// @brief The cards of the issues, one under another
///
/// Only the cards in view and the selected one are made: a long chapter with hundreds of
/// issues takes no more time and memory than a short one. A card is folded, unless it is the
/// selected one or the list unfolds every card (setExpandedAll()).
///
/// The list does not take the keys itself: they go on to its panel, which moves the selection
/// (the arrows, Home, End) and acts on the selected card.
class SpellingIssueList : public QAbstractScrollArea {
    Q_OBJECT

public:
    /// @brief Gives the suggestions for a misspelled word (they take the dictionary a moment,
    ///        so they are asked only for the cards unfolded)
    using SuggestionProvider = std::function<QStringList(const SpellingPanelIssue&)>;

    /// @brief Constructor
    /// @param parent Parent widget
    explicit SpellingIssueList(QWidget* parent = nullptr);

    /// @brief The issues to list, in their order; the selection stays on the issue with the
    ///        same key, else none is selected
    void setIssues(std::vector<SpellingPanelIssue> issues);

    /// @brief The issues listed
    [[nodiscard]] const std::vector<SpellingPanelIssue>& issues() const { return m_issues; }

    /// @brief The number of the issues listed
    [[nodiscard]] int count() const { return static_cast<int>(m_issues.size()); }

    /// @brief The index of the issue with a key (-1: none)
    [[nodiscard]] int indexOf(const QString& key) const;

    /// @brief Select the issue with a key (empty: none), without signals; its card is
    ///        scrolled into view
    void setSelectedKey(const QString& key);

    /// @brief The key of the selected issue (empty: none)
    [[nodiscard]] QString selectedKey() const { return m_selectedKey; }

    /// @brief The index of the selected issue (-1: none)
    [[nodiscard]] int selectedIndex() const;

    /// @brief Unfold every card (the buttons on each card), or only the selected one
    void setExpandedAll(bool all);

    /// @brief Whether every card is unfolded
    [[nodiscard]] bool isExpandedAll() const { return m_expandedAll; }

    /// @brief The text is only read: the cards grey out their suggestions
    void setReadOnly(bool readOnly);

    /// @brief Where the cards of the misspelled words add them (AddPlaces)
    void setAddPlaces(const AddPlaces& places);

    /// @brief Show whether the keys are in the panel, where they act on the selected card:
    ///        its frame is then in the highlight's color
    void setKeysInside(bool inside);

    /// @brief The colors of the cards of each kind and of the highlight
    void setColors(const IssueCardColors& spelling, const IssueCardColors& grammar,
                   const IssueCardColors& bookRule, const QColor& highlight);

    /// @brief Where the suggestions for misspelled words come from (none: no suggestions)
    void setSuggestionProvider(SuggestionProvider provider);

    /// @brief The suggestions for an issue: those of a grammar issue and of a place breaking a
    ///        rule of the book, those of the provider for a misspelled word (asked once, then
    ///        kept while the issue is listed)
    QStringList suggestionsFor(const SpellingPanelIssue& issue);

    /// @brief Ask the provider again for the suggestions of the cards (the dictionary changed)
    void forgetSuggestions();

    /// @brief The card of an issue, when it is in view (nullptr: not made)
    [[nodiscard]] SpellingIssueCard* card(const QString& key) const;

    /// @brief The card of the selected issue (nullptr: none, or not made)
    [[nodiscard]] SpellingIssueCard* selectedCard() const;

    /// @brief The key of the issue whose card is at a point of the viewport (empty: none)
    [[nodiscard]] QString keyAt(const QPoint& viewportPoint) const;

    /// @brief The issue about a page (the height of the view) before or after the selected
    ///        one; the first or last issue at the ends
    /// @param pages -1: a page up, 1: a page down
    [[nodiscard]] int pageStepFrom(int index, int pages) const;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    /// @brief A card was clicked (not on a button)
    void cardClicked(const QString& key);

    /// @brief A suggestion of a card was chosen
    void suggestionChosen(const QString& key, int index);

    /// @brief "Ignore Word" of a card was clicked
    void ignoreWordClicked(const QString& key);

    /// @brief "Add to Book Dictionary" or "Add to Your Words" of a card was clicked
    /// @param toBook The word goes to the book's dictionary, else to the writer's own words
    void addToDictionaryClicked(const QString& key, bool toBook);

    /// @brief "Ignore Rule" of a card was clicked
    void ignoreRuleClicked(const QString& key);

    /// @brief "Add Name..." of a card was chosen
    void addNameClicked(const QString& key);

    /// @brief "Edit Rule..." of a card was clicked
    void editRuleClicked(const QString& key);

    /// @brief The card of the selected issue was made or changed (its buttons are others)
    void selectedCardChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool viewportEvent(QEvent* event) override;

private:
    /// @brief The heights of the folded cards and of the unfolded ones not measured yet,
    ///        after the font or the style changed
    void measureFolded();

    /// @brief Whether the card of an issue is unfolded
    [[nodiscard]] bool isExpanded(int index) const;

    /// @brief The height of the card of an issue: measured, or estimated until it is made
    [[nodiscard]] int heightOf(int index) const;

    /// @brief The issues whose cards are made: those in view, and the selected one
    [[nodiscard]] std::vector<int> indexesToShow() const;

    /// @brief The top of each card, the height of the whole list and the scroll bar
    void updatePositions();

    /// @brief Make the cards in view (and the selected one), place them, and put away those
    ///        out of view
    void placeCards();

    /// @brief One pass of placeCards(): the cards to show made (kept in @p made) and filled,
    ///        the unfolded ones measured at @p width; a change of the heights above the top of
    ///        the view moves the view with them
    /// @return Whether a height changed (the cards to show may be others now)
    bool measureCards(QHash<QString, SpellingIssueCard*>& made, int width);

    /// @brief Keep the height of the card of an unfolded issue measured at @p width
    /// @return How much its height changed (0: the same, or a folded card)
    int measureCard(const SpellingIssueCard* card, int index, int width);

    /// @brief The cards to show in their places, those made for them (@p made) first; the
    ///        others put away
    void showCards(QHash<QString, SpellingIssueCard*>& made, int width);

    /// @brief Put a card away for other issues; the keys on one of its buttons go back to the
    ///        list, not out of the panel
    void putAway(SpellingIssueCard* card);

    /// @brief A card for an issue: the one it has, else one put away, else a new one
    SpellingIssueCard* cardFor(int index);

    /// @brief The colors of the cards of a kind
    [[nodiscard]] const IssueCardColors& colorsOf(editor::TextIssueKind kind) const;

    /// @brief Show an issue on a card, folded or not, with its suggestions
    void fillCard(SpellingIssueCard* card, int index);

    /// @brief Scroll the selected card into view
    void scrollToSelected();

    /// @brief The width of a card
    [[nodiscard]] int cardWidth() const;

    std::vector<SpellingPanelIssue> m_issues;
    std::vector<int> m_tops;  ///< The top of each card; one more: the bottom of the list
    QString m_selectedKey;
    bool m_expandedAll = false;
    bool m_readOnly = false;
    bool m_keysInside = false;
    bool m_placing = false;         ///< Placing the cards just now
    int m_foldedHeight = 0;         ///< The height of a folded card
    int m_expandedEstimate = 0;     ///< The height an unfolded card is taken to have, unmeasured
    int m_measuredWidth = -1;       ///< The width the heights were measured at
    IssueCardColors m_spellingColors;
    IssueCardColors m_grammarColors;
    IssueCardColors m_bookRuleColors;
    AddPlaces m_addPlaces;
    QColor m_highlight;
    SuggestionProvider m_suggestionProvider;
    QHash<QString, QStringList> m_suggestions;     ///< Of the misspelled words, by key
    QHash<QString, int> m_expandedHeights;         ///< Of the unfolded cards measured, by key
    QHash<QString, SpellingIssueCard*> m_shown;    ///< The cards in use, by their issues' keys
    QList<SpellingIssueCard*> m_spare;             ///< Cards put away, for other issues
    // Plain: only compared, and the cards live as long as the list (put away, never deleted);
    // clang-tidy's analyzer reports a QPointer assigned as a use of freed memory
    SpellingIssueCard* m_lastSelectedCard{nullptr};  ///< For selectedCardChanged()
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_SPELLING_ISSUE_LIST_H
