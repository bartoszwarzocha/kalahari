// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file annotation_cards.h
/// @brief The cards of the annotations under their paragraphs (the continuous views)

#ifndef KALAHARI_EDITOR_ANNOTATION_CARDS_H
#define KALAHARI_EDITOR_ANNOTATION_CARDS_H

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/editor_appearance.h>

#include <QColor>
#include <QCoreApplication>
#include <QFont>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>

#include <optional>
#include <vector>

class QPainter;
class QTextBlock;

namespace kalahari::editor {

/// @brief A part of a card that a click finds
enum class AnnotationCardPart {
    Card,     ///< The card itself: its header
    Text,     ///< Its text: a click writes it there (the frame over the text)
    Menu,     ///< Its "..." button: the menu of the annotation
    Done,     ///< The box of a to-do: it is done
    ShowAll,  ///< "Show all" under a text cut short
    Line,     ///< The line of a collapsed annotation: it expands
};

/// @brief A card under a paragraph, where it is
struct AnnotationCardBox {
    AnnotationMark mark;     ///< Whose card it is (the mark of its annotation)
    QRectF rect;             ///< The card, in the coordinates of its paragraph
    bool collapsed = false;  ///< Collapsed: a line with the start of its text
    bool writing = false;    ///< Its text is written in the frame over it: the room only
    int shownLines = 0;      ///< The lines of its text shown; 0: all
};

/// @brief What a point of a paragraph's cards is on
struct AnnotationCardHit {
    QString id;                                        ///< The annotation
    AnnotationCardPart part = AnnotationCardPart::Card;  ///< The part of its card
    QRectF rect;                                       ///< The card (paragraph coordinates)
    QPointF inText;  ///< On its text: the point from the top left corner of the text
};

/// @brief The cards of the annotations under their paragraphs
///
/// Each annotation not done has a card under the paragraph its mark is in, in the order of
/// the marks: the kind, the author and the date over the text (or the text alone, with the
/// author and the date at its end), in the kind's color on the paper. A collapsed one is its
/// mark alone, or a line with the start of its text. The cards are part of the view, not of
/// the text: the layout gives them room under their paragraph (spaceBelow()), and they are
/// drawn and found in the paragraph's coordinates, zoomed with its text.
///
/// One annotation at a time is written on its card (setWriting()): the card stays as it is,
/// its header too, and the frame over its text takes the text's place, as high as the text
/// written; a new one's card comes among the cards in the order of its place.
class AnnotationCards {
    Q_DECLARE_TR_FUNCTIONS(AnnotationCards)

public:
    /// @brief The colors the cards are drawn in
    struct Colors {
        QColor paper;      ///< What they lie on
        QColor text;       ///< The text on the paper
        QColor comment;    ///< A comment's color on the paper (its mark's); not valid: the text's
        QColor todo;       ///< A to-do's, as the comment's
        QColor note;       ///< A note's, as the comment's
        QColor selection;  ///< The outline of the card of the annotation gone to
    };

    // =========================================================================
    // What is shown
    // =========================================================================

    /// @brief How they look and which there are
    void setSettings(const AnnotationCardSettings& settings);
    /// @brief The settings: how they look and which there are
    [[nodiscard]] const AnnotationCardSettings& settings() const { return m_settings; }

    /// @brief Whether the view shows them now (a continuous view, Distraction-Free as the
    ///        settings say)
    void setShown(bool shown) { m_shown = shown; }
    /// @brief Whether the view shows them now
    [[nodiscard]] bool isShown() const { return m_shown; }

    /// @brief Whether an annotation of a kind has a card now
    [[nodiscard]] bool hasCard(AnnotationKind kind) const;

    /// @brief A new text: its annotations are collapsed or expanded as the settings say,
    ///        none is written in its frame and every long one is cut again
    void startText();

    /// @brief Whether an annotation is collapsed
    [[nodiscard]] bool isCollapsed(const QString& id) const;

    /// @brief Collapse or expand an annotation
    void setCollapsed(const QString& id, bool collapsed);

    /// @brief Collapse or expand every annotation, also those made later
    void setAllCollapsed(bool collapsed);

    /// @brief Show an annotation cut short whole
    void showWhole(const QString& id);

    // =========================================================================
    // Looks
    // =========================================================================

    /// @brief Draw the cards in @p colors
    void setColors(const Colors& colors) { m_colors = colors; }
    /// @brief The colors the cards are drawn in
    [[nodiscard]] const Colors& colors() const { return m_colors; }

    /// @brief The font of the text: the cards' text is sized after it
    void setTextFont(const QFont& font) { m_textFont = font; }

    /// @brief The font of the cards' text: the text's, smaller (AnnotationCardSettings::
    ///        fontPercent)
    [[nodiscard]] QFont cardFont() const;

    /// @brief The font of the cards' text as the view shows it at @p scale (its zoom): the
    ///        cards draw their text in it and the frame written on a card has it, so the text
    ///        is as large read as written (a font drawn scaled rounds its pixels apart from a
    ///        font of the size times the scale: about a point at some zooms, test of 22.11)
    [[nodiscard]] QFont cardFontAt(qreal scale) const;

    /// @brief The room on each side of the cards, from the edges of the text (document
    ///        units; AnnotationCardSettings::sideMarginMm); negative: as wide as the cards'
    ///        indent of old (1.4 of their em)
    void setSideMargin(qreal margin) { m_sideMargin = margin; }

    /// @brief The height of a line of the cards' text (document units)
    [[nodiscard]] qreal lineHeight() const;

    /// @brief The color of a kind on the paper
    [[nodiscard]] QColor kindColor(AnnotationKind kind) const;

    // =========================================================================
    // Writing in the frame over the card
    // =========================================================================

    /// @brief The annotation written on its card, and the room its text takes
    struct Writing {
        QString id;          ///< The annotation; empty: a new one
        AnnotationKind kind = AnnotationKind::Comment;  ///< Its kind
        int block = -1;      ///< A new one: the paragraph of its mark...
        int offset = 0;      ///< ...and the mark's place in it
        qreal height = 0;    ///< The height of the text written (document units)
        QString author;      ///< A new one: who it is by, in its card's header
    };

    /// @brief An annotation is written on its card (a new one: at its place)
    void setWriting(const Writing& writing) { m_writing = writing; }

    /// @brief No annotation is written in the frame
    void clearWriting() { m_writing.reset(); }

    /// @brief The annotation written on its card; none: none is
    [[nodiscard]] const std::optional<Writing>& writing() const { return m_writing; }

    // =========================================================================
    // The mouse
    // =========================================================================

    /// @brief The card the mouse is on, and its part (empty id: none)
    void setHovered(const QString& id, std::optional<AnnotationCardPart> part);
    /// @brief The card the mouse is on; empty: none
    [[nodiscard]] const QString& hovered() const { return m_hovered; }
    /// @brief The part of the card the mouse is on
    [[nodiscard]] const std::optional<AnnotationCardPart>& hoveredPart() const {
        return m_hoveredPart;
    }

    /// @brief The card of the annotation gone to (empty: none): it is outlined
    void setSelected(const QString& id) { m_selected = id; }
    /// @brief The card of the annotation gone to; empty: none
    [[nodiscard]] const QString& selected() const { return m_selected; }

    // =========================================================================
    // Geometry and drawing (in the coordinates of a paragraph)
    // =========================================================================

    /// @brief The cards of a paragraph, where they are
    /// @param block The paragraph
    /// @param top Where its cards start: under its text and its spacing
    /// @param width The width of its text
    [[nodiscard]] std::vector<AnnotationCardBox> cardsOf(const QTextBlock& block, qreal top,
                                                         qreal width) const;

    /// @brief The room a paragraph's cards take under it (0: none)
    [[nodiscard]] qreal spaceBelow(const QTextBlock& block, qreal width) const;

    /// @brief The card (and its part) at a point of a paragraph
    [[nodiscard]] std::optional<AnnotationCardHit> hitTest(const QTextBlock& block, qreal top,
                                                           qreal width, const QPointF& point) const;

    /// @brief Where the text of the card written on is (the frame lies over it), in the
    ///        coordinates of its paragraph; empty: none of the paragraph's cards is written on
    [[nodiscard]] QRectF writingTextRect(const QTextBlock& block, qreal top, qreal width) const;

    /// @brief Draw a paragraph's cards
    void paint(QPainter* painter, const QTextBlock& block, qreal top, qreal width) const;

    /// @brief The name of a kind on its card
    static QString kindTitle(AnnotationKind kind);

private:
    /// @brief The marks of a paragraph that have cards, with the room of a new annotation
    ///        written in the frame (a mark without an id)
    [[nodiscard]] std::vector<AnnotationMark> cardMarks(const QTextBlock& block) const;

    /// @brief The lines an annotation's long text shows; 0: it is shown whole
    [[nodiscard]] int lineLimit(const QString& id) const;

    AnnotationCardSettings m_settings;
    bool m_shown = false;
    bool m_collapsedByDefault = false;  ///< All collapsed, except m_toggled
    QSet<QString> m_toggled;            ///< Annotations not as m_collapsedByDefault says
    QSet<QString> m_whole;              ///< Long ones shown whole
    Colors m_colors;
    QFont m_textFont;
    qreal m_sideMargin = -1.0;  ///< setSideMargin()
    std::optional<Writing> m_writing;
    QString m_hovered;
    std::optional<AnnotationCardPart> m_hoveredPart;
    QString m_selected;
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_ANNOTATION_CARDS_H
