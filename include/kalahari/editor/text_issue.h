// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_issue.h
/// @brief A misspelled word or a grammar issue of a text, as its wave marks it

#ifndef KALAHARI_EDITOR_TEXT_ISSUE_H
#define KALAHARI_EDITOR_TEXT_ISSUE_H

#include <QString>
#include <QStringList>

#include <string>

namespace kalahari::editor {

/// @brief What found an issue of a text
enum class TextIssueKind {
    Spelling,  ///< The dictionary does not know the word (SpellCheckService)
    Grammar,   ///< Grammar, style or punctuation (GrammarCheckService)
    BookRule   ///< A spelling rule of the book's dictionary (core::BookDictionary): the place
               ///< is written otherwise than the author wants
};

/// @brief A misspelled word or a grammar issue of a text (BookEditor::textIssues())
struct TextIssue {
    /// @brief A misspelled word or a grammar issue
    TextIssueKind kind{TextIssueKind::Spelling};
    int paragraph{0};  ///< The paragraph (block number)
    int start{0};      ///< First character, in the paragraph
    int length{0};     ///< Number of characters
    QString text;      ///< The text marked: the word, or the words of the issue

    // An issue in the text of a note: start and length in the note's text (noteText()), the
    // paragraph the one with the note's number
    QString noteId;       ///< The note's (empty: the issue is in the paragraph's own text)
    int numberOffset{0};  ///< Where the note's number is in the paragraph

    /// @brief Whether it is in the text of a note
    [[nodiscard]] bool inNote() const { return !noteId.isEmpty(); }

    // A grammar issue's; of a place breaking a rule of the book: the rule's id, its note as
    // the description, and its right form as the suggestion
    QString message;          ///< What is wrong
    QString shortMessage;     ///< What is wrong, in a few words (may be empty)
    QString ruleId;           ///< The rule that found it
    QString ruleDescription;  ///< What the rule looks for (may be empty)
    QStringList suggestions;  ///< What to put in its place; a misspelled word has none here:
                              ///< SpellCheckService::suggestions() gives them, for one word
                              ///< at a time, as they take the dictionary a moment

    bool operator==(const TextIssue& other) const = default;
};

/// @brief The theme's editor color of a kind (the "editor" section of a theme file)
///
/// As for the annotations (annotationColorKey()), one color for each kind: "spelling",
/// "grammar" or "bookRule", of its waves and of the frames of its cards in the panel.
/// @param kind The kind
inline std::string issueColorKey(TextIssueKind kind) {
    switch (kind) {
        case TextIssueKind::Spelling: return "spelling";
        case TextIssueKind::Grammar: return "grammar";
        case TextIssueKind::BookRule: return "bookRule";
    }
    return "spelling";
}

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_TEXT_ISSUE_H
