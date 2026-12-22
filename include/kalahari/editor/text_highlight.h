// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_highlight.h
/// @brief Highlighted ranges of a paragraph's text (search matches, checks, the word read
///        aloud), and the wave under a word with an issue

#ifndef KALAHARI_EDITOR_TEXT_HIGHLIGHT_H
#define KALAHARI_EDITOR_TEXT_HIGHLIGHT_H

#include <QtGlobal>

class QPainterPath;

namespace kalahari::editor {

/// @brief The wave under a word with an issue (spelling, grammar, a rule of the book): how far
///        it goes up and down from its middle, in pixels at zoom 100%
inline constexpr qreal WAVE_AMPLITUDE = 1.5;

/// @brief The wave under a word with an issue, from @p left to @p right just below the
///        baseline at @p baseline, going @p amplitude up and down from its middle
QPainterPath issueWave(qreal left, qreal right, qreal baseline, qreal amplitude);

/// @brief What a highlighted range of text is
///
/// The render pipeline draws every kind in one layer: the backgrounds under the text, the
/// waves over it. The backgrounds of the fields are under the selection too.
enum class HighlightKind {
    SearchMatch,         ///< Match of the search
    CurrentSearchMatch,  ///< Current match of the search
    Spelling,            ///< Misspelled word
    Grammar,             ///< Grammar or style issue
    BookRule,            ///< A place that breaks a spelling rule of the book's dictionary
    SpokenWord,          ///< Word being read aloud
    Repetition,          ///< Word repeated too close to another (the Repetitions panel)
    CurrentRepetition,   ///< Repeated word chosen in the Repetitions panel: framed as well
    Field,               ///< A caption's number or a cross-reference: a background under
                         ///< the selection, as the paper of a form's field
    BrokenField          ///< A cross-reference to a caption the book does not have
};

/// @brief Highlighted range of one paragraph (offsets in the paragraph's text)
struct TextHighlight {
    int start = 0;                                    ///< First character
    int length = 0;                                   ///< Number of characters
    HighlightKind kind = HighlightKind::SearchMatch;  ///< What the range is

    bool operator==(const TextHighlight& other) const = default;
};

/// @brief How the repeated words are marked in the text (Settings > Editor > Repetitions)
enum class RepetitionMarkStyle {
    Background,  ///< A background under the word
    Wave         ///< A wave under the word
};

/// @brief A repeated word marked in the text (the Repetitions panel)
struct RepetitionMark {
    int paragraph = 0;     ///< Paragraph of the word
    int start = 0;         ///< First character of the word in the paragraph
    int length = 0;        ///< Number of characters
    bool current = false;  ///< Of the repetition chosen in the panel: framed

    bool operator==(const RepetitionMark& other) const = default;
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_TEXT_HIGHLIGHT_H
