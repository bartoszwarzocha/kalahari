// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_buttons.h
/// @brief The buttons of a card of the Spelling and Grammar panel (not part of the API of
///        SpellingIssueCard): its suggestions and its actions

#ifndef KALAHARI_GUI_PANELS_DETAIL_SPELLING_ISSUE_BUTTONS_H
#define KALAHARI_GUI_PANELS_DETAIL_SPELLING_ISSUE_BUTTONS_H

#include <QAbstractButton>
#include <QBrush>
#include <QColor>
#include <QPushButton>
#include <QSize>

class QFont;
class QKeyEvent;
class QPaintEvent;
class QPainter;
class QWidget;

namespace kalahari::gui::spelling_card {

/// @brief A suggestion of a card: its number (the key that chooses it) and the word, the
///        first one filled with the color of the issue's kind. The word is never shortened:
///        on a line of the card narrower than the word, it goes on in the next line of the
///        button
class SuggestionButton : public QAbstractButton {
public:
    /// @brief A button without a suggestion in @p parent
    explicit SuggestionButton(QWidget* parent);

    /// @brief The number on the button (0: none)
    void setNumber(int number);

    /// @brief The first suggestion: filled with the color of the issue's kind
    void setPrimary(bool primary);

    /// @brief The colors: the first suggestion's fill and its text, and the frame of a button
    ///        with the keys
    void setColors(const QColor& primary, const QColor& primaryText, const QColor& focus);

    /// @brief The word in one line
    [[nodiscard]] QSize sizeHint() const override;

    /// @brief Narrower than the word on a narrow card: the word then goes on in more lines
    [[nodiscard]] QSize minimumSizeHint() const override;

    [[nodiscard]] int heightForWidth(int width) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    /// @brief The colors of the button as it is now: the first suggestion or another, pressed
    ///        or under the mouse
    struct Look {
        QColor fill;
        QColor border;
        QColor text;         ///< The word and the number
        QColor keycapFrame;  ///< The frame of the number
        QBrush keycapFill;   ///< Inside it
        QColor focusFrame;   ///< The frame of a button with the keys
    };

    [[nodiscard]] Look currentLook() const;

    /// @brief Paint the number at @p x
    /// @return The width it takes, with the space after it
    int paintNumber(QPainter& painter, int x, const Look& look) const;

    /// @brief Paint the whole word from @p x, in as many lines as the width of the button needs
    void paintWord(QPainter& painter, int x, const QColor& color) const;

    [[nodiscard]] QFont boldFont() const;
    [[nodiscard]] QFont keycapFont() const;
    [[nodiscard]] QSize keycapSize() const;
    [[nodiscard]] int paddingX() const;
    [[nodiscard]] int lineHeight() const;

    /// @brief The width of the button beside its word: the margins and the number
    [[nodiscard]] int besideWord() const;

    /// @brief The width of the word in one line, with the fraction of a pixel it takes and
    ///        what its last letter reaches past its advance (a width rounded down would put
    ///        the last letter in the next line), and a pixel to spare
    [[nodiscard]] int wordWidth() const;

    int m_number = 0;
    bool m_primary = false;
    QColor m_primaryColor;
    QColor m_primaryText;
    QColor m_focusColor;
};

/// @brief An action of a card ("Ignore Word"): the keys that move the selection go on to
///        the panel
class ActionButton : public QPushButton {
public:
    /// @brief A button without a text in @p parent
    explicit ActionButton(QWidget* parent);

protected:
    void keyPressEvent(QKeyEvent* event) override;
};

}  // namespace kalahari::gui::spelling_card

#endif  // KALAHARI_GUI_PANELS_DETAIL_SPELLING_ISSUE_BUTTONS_H
