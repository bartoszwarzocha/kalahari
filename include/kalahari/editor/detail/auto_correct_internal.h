// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file auto_correct_internal.h
/// @brief The characters autocorrect tells apart, which the autocorrect sources share (not
///        part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_AUTO_CORRECT_INTERNAL_H
#define KALAHARI_EDITOR_DETAIL_AUTO_CORRECT_INTERNAL_H

#include <kalahari/editor/auto_correct.h>

#include <QChar>
#include <QString>

#include <optional>

namespace kalahari::editor::auto_correct {

inline constexpr QChar QUOTATION_MARK = u'"';  ///< The straight double quotation mark
inline constexpr QChar APOSTROPHE = u'\'';     ///< The straight single quotation mark
inline constexpr QChar HYPHEN = u'-';          ///< The hyphen typed on the keyboard
inline constexpr QChar PERIOD = u'.';          ///< The period

/// @brief Whether a punctuation mark ends a word: a period, a comma, a semicolon, a colon,
///        a question or an exclamation mark
bool endsWord(QChar ch);

/// @brief Whether a character can open a word: a quotation mark or an opening bracket
bool isOpening(QChar ch);

/// @brief Whether a character can close a word: a quotation mark or a closing bracket
///        (“ and ‘ close German quotations, » and « French ones in both directions)
bool isClosing(QChar ch);

/// @brief Whether a character is a dash of dialogue or of a sentence: a hyphen alone
///        (not changed by autocorrect), an en dash or an em dash
bool isDash(QChar ch);

/// @brief Whether the quotation mark at @p markIndex of @p before opens a quotation: at the
///        start of the paragraph, after a space, an opening bracket, a dash or the opening
///        mark of the other kind (a quotation in a quotation, as „‚…’”)
/// @param ownOpening The opening mark of the kind typed
/// @param otherOpening The opening mark of the other kind: double for a single mark typed,
///        single for a double one. After the opening mark of its own kind a mark closes
///        (an empty pair).
bool opensQuotation(const QString& before, qsizetype markIndex, QChar ownOpening,
                    QChar otherOpening);

/// @brief Whether a quotation in single marks is open at the end of @p text
///
/// The last opening single mark is open unless a closing one follows it; a closing mark
/// followed by a letter is an apostrophe, as in "don’t". A language whose single marks are
/// its double ones (French «…») has no quotations told apart by them.
bool singleQuotationOpen(const QString& text, const QuoteMarks& marks);

/// @brief Whether a word with the mark typed after it goes on as an Internet address, which
///        keeps its letters as they are typed: "www" before a period, a scheme ("http",
///        "https", "ftp", "mailto") before a colon, an e-mail address ("jan@example") before
///        a period
bool goesOnAsAddress(const QString& before, QChar typed);

// -----------------------------------------------------------------------------
// Words (auto_correct_words.cpp)
// -----------------------------------------------------------------------------

/// @brief What ends the word before it
enum class WordEnd {
    Space,        ///< A space or a line break
    Punctuation,  ///< . , ; : ! ?
    Paragraph     ///< Enter
};

/// @brief The change of the word at the end of @p text, before what ends it
std::optional<AutoCorrection> wordCorrection(const QString& text, WordEnd wordEnd,
                                             const AutoCorrectOptions& options, bool capsLockOn);

}  // namespace kalahari::editor::auto_correct

#endif  // KALAHARI_EDITOR_DETAIL_AUTO_CORRECT_INTERNAL_H
