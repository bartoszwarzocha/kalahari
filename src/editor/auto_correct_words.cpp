// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file auto_correct_words.cpp
/// @brief Autocorrect: the changes of a word when what ends it is typed (the table of
///        replacements, dashes, capitals)

#include "kalahari/editor/detail/auto_correct_internal.h"

#include <kalahari/core/typographic_characters.h>
#include <kalahari/core/word_characters.h>
#include <kalahari/editor/auto_correct.h>

#include <QString>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::editor::auto_correct {

namespace {

using core::EM_DASH;
using core::EN_DASH;
using core::isWordCharacter;

/// @brief The text with its first character a capital
QString withCapital(const QString& text) {
    if (text.isEmpty()) {
        return text;
    }
    return text.at(0).toUpper() + text.mid(1);
}

/// @brief Whether a text has a letter in it, all its letters capitals
bool isUpperCase(const QString& text) {
    bool letter = false;
    for (const QChar ch : text) {
        if (ch.isLower()) {
            return false;
        }
        letter = letter || ch.isUpper();
    }
    return letter;
}

/// @brief Whether a text has no capitals
bool hasNoCapitals(const QString& text) {
    return std::ranges::none_of(text, [](QChar ch) { return ch.isUpper(); });
}

/// @brief The text that takes the place of a word in the table
///
/// The pair of the word as typed goes first; a word typed with a capital first, or in
/// capitals, takes the pair of its small letters and gives the replacement the same.
std::optional<QString> replacementOf(const QString& word,
                                     const std::vector<Replacement>& replacements) {
    for (const Replacement& pair : replacements) {
        if (!pair.from.isEmpty() && pair.from == word) {
            return pair.to;
        }
    }
    for (const Replacement& pair : replacements) {
        if (pair.from.isEmpty() || pair.from.compare(word, Qt::CaseInsensitive) != 0) {
            continue;
        }
        if (word == withCapital(pair.from)) {
            return withCapital(pair.to);
        }
        if (word.size() > 1 && isUpperCase(word) && word == pair.from.toUpper()) {
            return pair.to.toUpper();
        }
    }
    return std::nullopt;
}

/// @brief Whether a word is an abbreviation of the list; the period at the end of either
///        does not count, nor does the case
bool isAbbreviation(QString word, const QStringList& abbreviations) {
    if (word.endsWith(PERIOD)) {
        word.chop(1);
    }
    if (word.isEmpty()) {
        return false;
    }
    for (QString abbreviation : abbreviations) {
        abbreviation = abbreviation.trimmed();
        if (abbreviation.endsWith(PERIOD)) {
            abbreviation.chop(1);
        }
        if (abbreviation.compare(word, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

// =============================================================================
// The start of a sentence
// =============================================================================

/// @brief Where a word is: whether it starts a sentence, and the word with a period that
///        ends the sentence before it
struct SentencePlace {
    bool starts = false;
    QString afterPeriod;  ///< The word before the period ("godz."), when a period ends the
                          ///< sentence before
};

/// @brief Where the white space before @p end of @p text starts
qsizetype startOfSpaces(const QString& text, qsizetype end) {
    while (end > 0 && text.at(end - 1).isSpace()) {
        --end;
    }
    return end;
}

/// @brief Where a word is after a period (@p end after it): after the end of a sentence,
///        unless the word with the period is an initial, an ordinal number or an abbreviation
SentencePlace placeAfterPeriod(const QString& text, qsizetype end,
                               const QStringList& abbreviations) {
    // The word with the period, without the marks that open it
    qsizetype start = end;
    while (start > 0 && !text.at(start - 1).isSpace()) {
        --start;
    }
    while (start < end && isOpening(text.at(start))) {
        ++start;
    }
    const QString word = text.mid(start, end - start);
    const QString bare = word.chopped(1);
    if (bare.isEmpty() || bare.endsWith(PERIOD)) {
        return {};  // a period alone, or the periods of an ellipsis
    }
    if (bare.size() == 1 && bare.at(0).isLetter()) {
        return {};  // an initial: J. Kowalski
    }
    if (std::ranges::all_of(bare, [](QChar ch) { return ch.isDigit(); })) {
        return {};  // an ordinal number: 5. pułk
    }
    if (isAbbreviation(word, abbreviations)) {
        return {};
    }
    return {.starts = true, .afterPeriod = word};
}

/// @brief Where the word that starts at @p wordStart of @p text is
SentencePlace sentencePlace(const QString& text, qsizetype wordStart,
                            const QStringList& abbreviations) {
    qsizetype end = startOfSpaces(text, wordStart);
    if (end == 0) {
        return {.starts = true, .afterPeriod = {}};  // the start of the paragraph
    }

    // A dash after a space: a line of dialogue starts after it at the start of the
    // paragraph, or after a sentence that ends with a period ("— Tak — powiedział. — Idę");
    // after ? or ! the narration goes on ("— Naprawdę? — zapytała")
    const bool afterDash = end < wordStart && isDash(text.at(end - 1)) &&
                           (end == 1 || text.at(end - 2).isSpace());
    if (afterDash) {
        end = startOfSpaces(text, end - 1);
        if (end == 0) {
            return {.starts = true, .afterPeriod = {}};
        }
    }

    // The closing marks after the end of a sentence: tak.” or (tak.)
    while (end > 0 && isClosing(text.at(end - 1))) {
        --end;
    }
    if (end == 0) {
        return {};
    }
    const QChar mark = text.at(end - 1);
    if (mark == u'?' || mark == u'!') {
        return {.starts = !afterDash, .afterPeriod = {}};
    }
    // A comma, a colon, a word: the sentence goes on
    return mark == PERIOD ? placeAfterPeriod(text, end, abbreviations) : SentencePlace{};
}

// =============================================================================
// The changes
// =============================================================================

/// @brief The dash a hyphen between words becomes in a paragraph
QChar wordDashOf(const QString& paragraph, const AutoCorrectOptions& options) {
    // A line of dialogue: the dash it starts with ("— Tak — powiedział")
    if (options.dialogueDashInDialogue && paragraph.size() > 1 &&
        (paragraph.at(0) == EM_DASH || paragraph.at(0) == EN_DASH) &&
        paragraph.at(1).isSpace()) {
        return paragraph.at(0);
    }
    return options.wordDash == DialogueDash::En ? EN_DASH : EM_DASH;
}

/// @brief Two hyphens between two characters of words to an en dash ("1939--1945")
QString withDoubleHyphensChanged(const QString& word) {
    QString changed;
    changed.reserve(word.size());
    for (qsizetype i = 0; i < word.size(); ++i) {
        if (i > 0 && i + 2 < word.size() && word.at(i) == HYPHEN && word.at(i + 1) == HYPHEN &&
            isWordCharacter(word.at(i - 1)) && isWordCharacter(word.at(i + 2))) {
            changed += EN_DASH;
            ++i;
        } else {
            changed += word.at(i);
        }
    }
    return changed;
}

/// @brief A change of a word: only its characters that change, so that those that stay
///        keep their formats and annotations; none when nothing changes
std::optional<AutoCorrection> changeOf(const QString& word, const QString& changed, int start) {
    if (changed == word) {
        return std::nullopt;
    }
    qsizetype prefix = 0;
    while (prefix < word.size() && prefix < changed.size() &&
           word.at(prefix) == changed.at(prefix)) {
        ++prefix;
    }
    qsizetype suffix = 0;
    while (suffix < word.size() - prefix && suffix < changed.size() - prefix &&
           word.at(word.size() - 1 - suffix) == changed.at(changed.size() - 1 - suffix)) {
        ++suffix;
    }
    return AutoCorrection{.start = start + static_cast<int>(prefix),
                          .end = start + static_cast<int>(word.size() - suffix),
                          .text = changed.mid(prefix, changed.size() - prefix - suffix)};
}

/// @brief A change that teaches an exception (@p exception) when it is undone, when it
///        changes only the case
std::optional<AutoCorrection> learning(std::optional<AutoCorrection> change, bool onlyCase,
                                       LearnedException learns, const QString& exception) {
    if (change && onlyCase && !exception.isEmpty()) {
        change->learns = learns;
        change->exception = exception;
    }
    return change;
}

/// @brief A replacement of the table for the word that starts at @p wordStart of @p text,
///        with a capital at the start of a sentence
QString replacementAt(const QString& text, qsizetype wordStart, const QString& replacement,
                      const AutoCorrectOptions& options) {
    if (options.sentenceCapitals && !replacement.isEmpty() && replacement.at(0).isLower() &&
        sentencePlace(text, wordStart, options.abbreviations).starts) {
        return withCapital(replacement);
    }
    return replacement;
}

/// @brief Two hyphens alone (an en dash), or a hyphen alone after a word and a space (a dash
///        between words), the token that starts at @p tokenStart of @p text
std::optional<AutoCorrection> hyphenCorrection(const QString& text, qsizetype tokenStart,
                                               WordEnd wordEnd,
                                               const AutoCorrectOptions& options) {
    const int start = static_cast<int>(tokenStart);
    const int end = static_cast<int>(text.size());
    if (text.mid(tokenStart) == QStringLiteral("--")) {
        if (!options.doubleHyphen || wordEnd == WordEnd::Punctuation) {
            return std::nullopt;
        }
        return AutoCorrection{.start = start, .end = end, .text = QString(EN_DASH)};
    }
    // A space or more before it, and a word before them; a hyphen starting the paragraph or a
    // line is not between words
    qsizetype before = tokenStart;
    while (before > 0 && text.at(before - 1).isSpace() &&
           text.at(before - 1) != QChar::LineSeparator) {
        --before;
    }
    if (!options.dashBetweenWords || wordEnd != WordEnd::Space || before == tokenStart ||
        before == 0 || text.at(before - 1).isSpace()) {
        return std::nullopt;
    }
    return AutoCorrection{.start = start, .end = end, .text = QString(wordDashOf(text, options))};
}

/// @brief Where the token at the end of a text starts: after its last white space
qsizetype startOfToken(const QString& text) {
    qsizetype start = text.size();
    while (start > 0 && !text.at(start - 1).isSpace()) {
        --start;
    }
    return start;
}

/// @brief The quotation marks and brackets around the word of a token: how many open it, how
///        many close it
std::pair<qsizetype, qsizetype> marksAround(const QString& token) {
    qsizetype lead = 0;
    while (lead < token.size() && isOpening(token.at(lead))) {
        ++lead;
    }
    qsizetype trail = 0;
    while (trail < token.size() - lead && isClosing(token.at(token.size() - 1 - trail))) {
        ++trail;
    }
    return {lead, trail};
}

/// @brief A word of the table found in a token: where it starts in it, and its replacement
struct TableWord {
    qsizetype left = 0;
    QString word;
    QString replacement;
};

/// @brief The word of the table in a token, the word with fewer of the marks around it
///        (@p lead opening ones, @p trail closing ones) first ("„(c)”": "(c)")
std::optional<TableWord> tableWordIn(const QString& token, qsizetype lead, qsizetype trail,
                                     const std::vector<Replacement>& replacements) {
    for (qsizetype stripped = 1; stripped <= lead + trail; ++stripped) {
        for (qsizetype left = std::min(stripped, lead); left >= 0 && stripped - left <= trail;
             --left) {
            const QString part = token.mid(left, token.size() - stripped);
            if (part.isEmpty()) {
                continue;
            }
            if (std::optional<QString> replacement = replacementOf(part, replacements)) {
                return TableWord{.left = left, .word = part, .replacement = *replacement};
            }
        }
    }
    return std::nullopt;
}

/// @brief Whether a word was typed with Caps Lock on by mistake: "wIELKI" for "Wielki"
bool isCapsLockTyped(const QString& word) {
    const QString rest = word.mid(1);
    return word.at(0).isLower() &&
           std::count_if(rest.begin(), rest.end(), [](QChar ch) { return ch.isLetter(); }) > 1 &&
           isUpperCase(rest);
}

/// @brief Whether a word has two capitals at its start and small letters after them: "TWo"
bool hasTwoInitialCapitals(const QString& word) {
    const QString afterTwo = word.mid(2);
    return word.size() > 2 && word.at(0).isUpper() && word.at(1).isUpper() &&
           std::ranges::any_of(afterTwo, [](QChar ch) { return ch.isLower(); }) &&
           hasNoCapitals(afterTwo);
}

/// @brief The changes of a word, without the marks around it (@p word at @p wordStart):
///        its double hyphens, its capitals
/// @param tokenStart Where the word with the marks around it starts in @p text
std::optional<AutoCorrection> wordChange(const QString& text, qsizetype tokenStart,
                                         const QString& word, int wordStart,
                                         const AutoCorrectOptions& options, bool capsLockOn) {
    QString changed = options.doubleHyphen ? withDoubleHyphensChanged(word) : word;
    const bool onlyCase = changed == word;  // undone, a change of the case alone is learned
    if (options.capsLock && capsLockOn && isCapsLockTyped(changed)) {
        std::optional<AutoCorrection> change =
            changeOf(word, withCapital(changed.toLower()), wordStart);
        if (change) {
            change->capsLock = true;
        }
        return change;
    }
    if (options.twoInitialCapitals && hasTwoInitialCapitals(changed) &&
        !options.twoCapitalsExceptions.contains(word)) {
        changed[1] = changed.at(1).toLower();
        return learning(changeOf(word, changed, wordStart), onlyCase,
                        LearnedException::TwoCapitals, word);
    }
    // The first letter of a sentence, in a word without capitals ("iPhone" stays)
    if (options.sentenceCapitals && changed.at(0).isLower() && hasNoCapitals(changed)) {
        if (const SentencePlace place = sentencePlace(text, tokenStart, options.abbreviations);
            place.starts) {
            return learning(changeOf(word, withCapital(changed), wordStart), onlyCase,
                            LearnedException::Abbreviation, place.afterPeriod);
        }
    }
    return changeOf(word, changed, wordStart);
}

}  // namespace

std::optional<AutoCorrection> wordCorrection(const QString& text, WordEnd wordEnd,
                                             const AutoCorrectOptions& options,
                                             bool capsLockOn) {
    const qsizetype tokenStart = startOfToken(text);
    const QString token = text.mid(tokenStart);
    if (token.isEmpty() || token.contains(QChar::ObjectReplacementCharacter)) {
        return std::nullopt;
    }
    const int start = static_cast<int>(tokenStart);

    // The whole word in the table, punctuation marks in it too ("(c)", "e.g.")
    if (const std::optional<QString> replacement = replacementOf(token, options.replacements)) {
        return changeOf(token, replacementAt(text, tokenStart, *replacement, options), start);
    }
    // A word with a punctuation mark in it had its changes when the mark was typed
    if (std::ranges::any_of(token, endsWord)) {
        return std::nullopt;
    }
    // Two hyphens alone, and a hyphen alone after a word and a space, when a space follows
    if (token == QStringLiteral("--") || token == QString(HYPHEN)) {
        return hyphenCorrection(text, tokenStart, wordEnd, options);
    }

    // The word without the quotation marks and brackets around it
    const auto [lead, trail] = marksAround(token);
    if (const std::optional<TableWord> found = tableWordIn(token, lead, trail, options.replacements)) {
        return changeOf(found->word, replacementAt(text, tokenStart, found->replacement, options),
                        start + static_cast<int>(found->left));
    }
    const QString word = token.mid(lead, token.size() - lead - trail);
    if (word.isEmpty()) {
        return std::nullopt;
    }
    return wordChange(text, tokenStart, word, start + static_cast<int>(lead), options, capsLockOn);
}

}  // namespace kalahari::editor::auto_correct
