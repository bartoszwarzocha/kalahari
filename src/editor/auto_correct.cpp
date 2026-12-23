// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file auto_correct.cpp
/// @brief Autocorrect: the typographic characters that take the place of what is typed

#include "kalahari/editor/detail/auto_correct_internal.h"

#include <kalahari/core/typographic_characters.h>
#include <kalahari/editor/auto_correct.h>

#include <kalahari/editor/paragraph_styles.h>

#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>

namespace kalahari::editor {

namespace {

using auto_correct::APOSTROPHE;
using core::ELLIPSIS;
using core::EM_DASH;
using core::EN_DASH;
using auto_correct::endsWord;
using auto_correct::goesOnAsAddress;
using auto_correct::HYPHEN;
using auto_correct::opensQuotation;
using auto_correct::PERIOD;
using auto_correct::QUOTATION_MARK;
using auto_correct::singleQuotationOpen;
using auto_correct::wordCorrection;
using auto_correct::WordEnd;

constexpr QChar SPACE = u' ';
constexpr QChar TYPOGRAPHIC_APOSTROPHE = u'’';  // ’

/// @brief The scene break and the horizontal line typed in a paragraph of their own
const QString SCENE_BREAK_SHORTCUT = QStringLiteral("***");
const QString HORIZONTAL_RULE_SHORTCUT = QStringLiteral("---");

/// @brief One character in the place of the last one of @p before
AutoCorrection lastCharacterTo(const QString& before, QChar replacement) {
    const int end = static_cast<int>(before.size());
    return {.start = end - 1, .end = end, .text = QString(replacement)};
}

/// @brief A straight double quotation mark typed: the opening or the closing one of the language
std::optional<AutoCorrection> quotationMarkCorrection(
    const QString& before, const AutoCorrectOptions& options,
    const std::function<QuoteMarks()>& quoteMarks) {
    if (!options.quotes) {
        return std::nullopt;
    }
    const QuoteMarks marks = quoteMarks();
    const bool opens =
        opensQuotation(before, before.size() - 1, marks.doubleOpening, marks.singleOpening);
    return lastCharacterTo(before, opens ? marks.doubleOpening : marks.doubleClosing);
}

/// @brief A straight single quotation mark typed: a single quotation mark of the language, or
///        the typographic apostrophe
std::optional<AutoCorrection> apostropheCorrection(const QString& before,
                                                   const AutoCorrectOptions& options,
                                                   const std::function<QuoteMarks()>& quoteMarks) {
    if (!options.quotes && !options.apostrophe) {
        return std::nullopt;
    }
    const qsizetype last = before.size() - 1;
    const QuoteMarks marks = quoteMarks();
    if (opensQuotation(before, last, marks.singleOpening, marks.doubleOpening)) {
        // At the start of a word a straight mark opens a quotation; an apostrophe there
        // ('90s) is left as typed when the quotation marks are not changed
        if (!options.quotes) {
            return std::nullopt;
        }
        return lastCharacterTo(before, marks.singleOpening);
    }
    if (options.quotes && singleQuotationOpen(before.left(last), marks)) {
        return lastCharacterTo(before, marks.singleClosing);
    }
    if (!options.apostrophe) {
        return std::nullopt;
    }
    return lastCharacterTo(before, TYPOGRAPHIC_APOSTROPHE);
}

/// @brief A hyphen and the space typed after it, the only characters of the paragraph: the dash
///        of a line of dialogue
std::optional<AutoCorrection> dialogueDashCorrection(const AutoCorrectOptions& options) {
    if (!options.dialogueDash) {
        return std::nullopt;
    }
    return AutoCorrection{.start = 0,
                          .end = 1,
                          .text = QString(options.dash == DialogueDash::En ? EN_DASH : EM_DASH)};
}

/// @brief Whether a text ends with three periods typed
bool endsWithThreePeriods(const QString& text) {
    return text.endsWith(QStringLiteral("..."));
}

/// @brief Three periods typed: an ellipsis, unless a fourth one before them was meant (an
///        undone ellipsis, or the writer's own row of periods)
std::optional<AutoCorrection> ellipsisCorrection(const QString& before,
                                                 const AutoCorrectOptions& options) {
    if (!options.ellipsis || (before.size() > 3 && before.at(before.size() - 4) == PERIOD)) {
        return std::nullopt;
    }
    const int end = static_cast<int>(before.size());
    return AutoCorrection{.start = end - 3, .end = end, .text = QString(ELLIPSIS)};
}

}  // namespace

bool startsAutoCorrection(QChar typed) {
    return typed == QUOTATION_MARK || typed == APOSTROPHE || typed.isSpace() || endsWord(typed);
}

std::optional<AutoCorrection> autoCorrection(const QString& before,
                                             const AutoCorrectOptions& options,
                                             const std::function<QuoteMarks()>& quoteMarks,
                                             bool capsLockOn) {
    if (before.isEmpty()) {
        return std::nullopt;
    }
    const qsizetype last = before.size() - 1;
    const QChar typed = before.at(last);
    if (typed == QUOTATION_MARK) {
        return quotationMarkCorrection(before, options, quoteMarks);
    }
    if (typed == APOSTROPHE) {
        return apostropheCorrection(before, options, quoteMarks);
    }
    if (typed == SPACE && before.size() == 2 && before.at(0) == HYPHEN) {
        return dialogueDashCorrection(options);
    }
    if (endsWithThreePeriods(before)) {
        return ellipsisCorrection(before, options);
    }
    if (endsWord(typed) && goesOnAsAddress(before.left(last), typed)) {
        return std::nullopt;
    }
    if (typed.isSpace() || endsWord(typed)) {
        return wordCorrection(before.left(last),
                              typed.isSpace() ? WordEnd::Space : WordEnd::Punctuation, options,
                              capsLockOn);
    }
    return std::nullopt;
}

std::optional<AutoCorrection> autoCorrectionAtParagraphEnd(const QString& paragraph,
                                                           const AutoCorrectOptions& options,
                                                           bool capsLockOn) {
    return wordCorrection(paragraph, WordEnd::Paragraph, options, capsLockOn);
}

QString abbreviationsLanguage(const QString& language,
                              const std::map<QString, QStringList>& lists) {
    // The language without its country: "pl" of "pl_PL" and "pl-PL"
    QString code = language.trimmed().toLower();
    code = code.left(code.indexOf(QRegularExpression(QStringLiteral("[_-]"))));
    if (lists.contains(code)) {
        return code;
    }
    const QString english = QStringLiteral("en");
    return lists.contains(english) ? english : QString();
}

TextObject paragraphObjectShortcut(const QString& paragraph, const AutoCorrectOptions& options) {
    const QString text = paragraph.trimmed();
    if (options.sceneBreak && text == SCENE_BREAK_SHORTCUT) {
        return TextObject::SceneBreak;
    }
    if (options.horizontalRule && text == HORIZONTAL_RULE_SHORTCUT) {
        return TextObject::HorizontalRule;
    }
    return TextObject::None;
}

}  // namespace kalahari::editor
