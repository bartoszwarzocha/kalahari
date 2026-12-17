// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_card.h
/// @brief The card of a misspelled word or a grammar issue in the Spelling and Grammar panel,
///        with the words around the issue and the colors of the cards

#ifndef KALAHARI_GUI_PANELS_SPELLING_ISSUE_CARD_H
#define KALAHARI_GUI_PANELS_SPELLING_ISSUE_CARD_H

#include <kalahari/editor/text_issue.h>
#include <kalahari/gui/panels/annotation_colors.h>

#include <QColor>
#include <QFrame>
#include <QList>
#include <QString>
#include <QStringList>

class QAbstractButton;
class QFont;
class QLabel;
class QWidget;

namespace kalahari::gui {

/// @brief The most suggestions a card shows: those the keys 1 to 5 choose on the selected card
constexpr int MAX_CARD_SUGGESTIONS = 5;

/// @brief A misspelled word or a grammar issue as the Spelling and Grammar panel lists it
struct SpellingPanelIssue {
    editor::TextIssue issue;  ///< What and where: its paragraph (block), place and text
    QString key;              ///< Tells it from the others of the list
    int position = 0;         ///< Its first character in the whole text
    int number = 0;           ///< Its paragraph among those with text, from 1 ("paragraph 3")
    QString paragraphText;    ///< The text of its paragraph, for the words around it
    int contextOffset = 0;    ///< Where paragraphText starts in the text the issue's start
                              ///< counts in (a paragraph of a note's text, in the note's)
    QString noteNumber;       ///< In a note's text: the note's number ("paragraph 3, footnote 2")
    bool endnote = false;     ///< In an endnote's text

    bool operator==(const SpellingPanelIssue& other) const = default;
};

/// @brief The text before and after an issue that its card shows with it
struct IssueContext {
    QString before;  ///< The text before the issue
    QString after;   ///< The text after the issue
};

/// @brief A few words around an issue, for a card's one line: up to three words before it and
///        four after it, with "…" where its paragraph goes on
IssueContext shortContext(const QString& paragraph, int start, int length);

/// @brief The sentence of an issue: the text before it from the start of its sentence, and the
///        text after it to the end of its sentence
IssueContext sentenceContext(const QString& paragraph, int start, int length);

/// @brief The line of a folded card: the words before an issue, its text and the words after it
struct IssueLine {
    QString before;  ///< The words before the issue
    QString text;    ///< The issue's text
    QString after;   ///< The words after the issue

    bool operator==(const IssueLine& other) const = default;
};

/// @brief The line of a folded card as much as @p width holds: the issue's text whole, the
///        words after it shortened first, then those before it from their start; the text
///        itself shortened at its end only where it is wider than the line, alone in it
/// @param line The words around the issue (shortContext()) and its text, in one line
/// @param font The font of the words around the issue
/// @param textFont The font of its text
/// @param width The width of the line (0 or less: the whole line)
IssueLine fittedLine(IssueLine line, const QFont& font, const QFont& textFont, int width);

/// @brief The lines of a suggestion on its button, none wider than @p width in @p font: broken
///        between words where it can, and inside a word only where the word is wider than the
///        line. Nothing is left out: the lines together are the whole suggestion
QStringList suggestionLines(const QString& suggestion, const QFont& font, int width);

/// @brief The colors of the cards of a kind of issue
struct IssueCardColors {
    AnnotationCardColors card;  ///< As a card of an annotation, in a lighter tint
    QColor border;              ///< The frame and the first suggestion: the kind's color itself
    QColor onBorder;            ///< The text on the kind's color (the first suggestion's)

    bool operator==(const IssueCardColors& other) const = default;
};

/// @brief The colors of the cards of a kind of issue: every text readable on the card
/// @param kindColor The kind's color as shown on @p surface (issueColorOn()): the frame and the
///        bar of its cards
/// @param surface What the cards lie on: the panel's base
/// @param text The color of the text on it
IssueCardColors issueCardColors(const QColor& kindColor, const QColor& surface,
                                const QColor& text);

/// @brief Where a misspelled word of the text in front can be added
struct AddPlaces {
    bool bookDictionary = false;  ///< The book's dictionary too (a chapter of the book)
    bool bookFirst = true;  ///< The book's dictionary on the button, the writer's words on the
                            ///< menu of the arrow beside it (the setting), else the other way

    bool operator==(const AddPlaces& other) const = default;
};

/// @brief The card of one issue
///
/// Folded, it has two lines: the kind with the paragraph, and a few words around the issue.
/// Unfolded (the selected card; every card when the panel shows the buttons on each), it also
/// has the message of a grammar issue or of a rule of the book, the whole sentence, the
/// suggestions and the actions: "Ignore Word" and "Add to Your Words" for a misspelled word
/// (in a chapter of the book "Add to Book Dictionary", as the setting says, with an arrow for
/// the other place: AddPlaces), "Ignore Word" for a place breaking a rule of the book,
/// "Ignore Rule" for a grammar issue. The suggestions of the selected card are numbered: the
/// keys 1 to 5 choose them.
/// Their words are never shortened: a button that does not fit in a line goes on to the next
/// one, and a word wider than the whole line goes on in the next line of its button.
class SpellingIssueCard : public QFrame {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param parent Parent widget
    explicit SpellingIssueCard(QWidget* parent = nullptr);

    /// @brief Show an issue
    void setIssue(const SpellingPanelIssue& issue);

    /// @brief The issue shown
    [[nodiscard]] const SpellingPanelIssue& issue() const { return m_issue; }

    /// @brief Unfold the card (see the class) or fold it
    void setExpanded(bool expanded);

    /// @brief Whether the card is unfolded
    [[nodiscard]] bool isExpanded() const { return m_expanded; }

    /// @brief The suggestions on its buttons, the likeliest first (none: "(No suggestions)")
    void setSuggestions(const QStringList& suggestions);

    /// @brief The suggestions on its buttons
    [[nodiscard]] QStringList suggestions() const;

    /// @brief Selected: a stronger frame, numbered suggestions, and its buttons are reached
    ///        with Tab (those of the other cards only with the mouse)
    void setSelected(bool selected);

    /// @brief Whether it is selected
    [[nodiscard]] bool isSelected() const { return m_selected; }

    /// @brief Show whether the keys are in the list, where they act on the selected card
    void setListFocused(bool focused);

    /// @brief Colors: of its kind (the frame, the first suggestion), and of the highlight (the
    ///        frame of the selected card while the keys are in the list, of a button with the
    ///        keys)
    void setColors(const IssueCardColors& colors, const QColor& highlight);

    /// @brief A text that is only read: the suggestions are greyed out and say why; ignoring
    ///        and the dictionary still work, as they do not change the text
    void setReadOnly(bool readOnly);

    /// @brief Where a misspelled word can be added (AddPlaces)
    void setAddPlaces(const AddPlaces& places);

    /// @brief The buttons of the suggestions, in their order
    [[nodiscard]] QList<QAbstractButton*> suggestionButtons() const;

    /// @brief The buttons of the actions, in their order
    [[nodiscard]] QList<QAbstractButton*> actionButtons() const;

    /// @brief The buttons Tab goes through: the suggestions, then the actions
    [[nodiscard]] QList<QAbstractButton*> buttons() const;

    /// @brief The text of the line of the words around the issue (folded) or of its sentence
    [[nodiscard]] QString contextText() const;

signals:
    /// @brief The card was clicked (not on a button)
    void clicked();

    /// @brief A suggestion was chosen
    /// @param index Its place among the suggestions, from 0
    void suggestionChosen(int index);

    /// @brief "Ignore Word" was clicked
    void ignoreWordClicked();

    /// @brief "Add to Book Dictionary" or "Add to Your Words" was clicked, or chosen on the
    ///        menu of the arrow beside it
    /// @param toBook The word goes to the book's dictionary, else to the writer's own words
    void addToDictionaryClicked(bool toBook);

    /// @brief "Ignore Rule" was clicked
    void ignoreRuleClicked();

    /// @brief "Add Name..." was chosen on the menu of the arrow beside the button that adds
    ///        the word to a dictionary
    void addNameClicked();

    /// @brief "Edit Rule..." of a place breaking a spelling rule of the book was clicked
    void editRuleClicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    /// @brief The texts of the labels, for the issue, the fold and the width
    void updateTexts();

    /// @brief The line of the words around the issue, shortened to the label's width
    void updateShortContext();

    /// @brief The buttons of the suggestions and the actions, for the issue and the state
    void updateButtons();

    /// @brief The buttons of the suggestions: numbered on the selected card, greyed out in a
    ///        text only read
    void updateSuggestionButtons();

    /// @brief The buttons of the actions: those of the issue's kind and of the places to add
    ///        a word to, greyed out in a text only read
    void updateActionButtons();

    /// @brief The text of the second button of the actions: the dictionary it adds the word
    ///        to, or Edit Rule... at a place breaking a spelling rule of the book
    [[nodiscard]] QString addButtonText(bool bookRule) const;

    /// @brief The menu of the arrow beside the second button: the other dictionary, Add
    ///        Name...
    void showMoreMenu(QAbstractButton* more);

    /// @brief The colors of the labels and the buttons
    void applyColors();

    /// @brief The fonts of the labels, from the card's font
    void updateFonts();

    SpellingPanelIssue m_issue;
    QStringList m_suggestions;
    bool m_expanded = false;
    bool m_selected = false;
    bool m_listFocused = false;
    bool m_readOnly = false;
    AddPlaces m_addPlaces;
    IssueCardColors m_colors;
    QColor m_highlight;

    QLabel* m_kindLabel{nullptr};
    QLabel* m_placeLabel{nullptr};
    QLabel* m_messageLabel{nullptr};
    QLabel* m_contextLabel{nullptr};
    QWidget* m_suggestionRow{nullptr};
    QLabel* m_noSuggestionsLabel{nullptr};
    QWidget* m_actionRow{nullptr};
    QList<QAbstractButton*> m_suggestionButtons;
    QList<QAbstractButton*> m_actionButtons;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_SPELLING_ISSUE_CARD_H
