// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_checking_internal.h
/// @brief What the BookEditor sources of the spelling and grammar checks share (not part of
///        the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_CHECKING_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_CHECKING_INTERNAL_H

#include <kalahari/editor/text_footnotes.h>

#include <QFont>
#include <QString>
#include <QStringList>
#include <QTextBlock>

#include <cstddef>
#include <vector>

namespace kalahari::editor::checking {

/// @brief How many paragraphs of an editor wait for their grammar at most
inline constexpr std::size_t MAX_GRAMMAR_REQUESTS = 4;

/// @brief How wide the message of a grammar issue is on the context menu (characters)
inline constexpr int GRAMMAR_MESSAGE_CHARS = 60;

/// @brief A paragraph of a note's text, with the paragraph holding the note's number
struct NoteLine {
    QString id;      ///< The note's
    int number = 0;  ///< Where the note's number is in the paragraph
    int line = 0;    ///< The paragraph, in the note's text
    int start = 0;   ///< Where it starts in the note's text (noteText())
    QString text;    ///< Its text
};

/// @brief An edit of the text: where it starts, how much it removed, the paragraph it ends in
struct TextEdit {
    int from = 0;          ///< Where it starts in the text
    int charsRemoved = 0;  ///< How much text it removed
    QTextBlock last;       ///< The paragraph holding its end
};

/// @brief A text in lines no wider than @p width in a font, broken between words where it can
QStringList textLines(const QString& text, const QFont& font, int width);

/// @brief A text shown as it is on a menu: an ampersand marks no key
QString menuText(QString text);

/// @brief Add the paragraphs of a note's text
/// @param number Where the note's number is in its paragraph
void addNoteLines(const NotePlace& place, int number, std::vector<NoteLine>& lines);

/// @brief The paragraphs of the texts of the notes of a paragraph, in text order
std::vector<NoteLine> noteLinesOf(const QTextBlock& block);

/// @brief The paragraph of a note's text a place of the text is in (nullptr: none)
const NoteLine* noteLineAt(const std::vector<NoteLine>& lines, int position);

}  // namespace kalahari::editor::checking

#endif  // KALAHARI_EDITOR_DETAIL_BOOK_EDITOR_CHECKING_INTERNAL_H
