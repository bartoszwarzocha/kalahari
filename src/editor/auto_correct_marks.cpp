// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file auto_correct_marks.cpp
/// @brief Autocorrect: the quotation marks of a language and the characters around words

#include "kalahari/editor/detail/auto_correct_internal.h"

#include <kalahari/core/typographic_characters.h>
#include <kalahari/core/word_characters.h>
#include <kalahari/editor/auto_correct.h>

#include <QLocale>
#include <QString>
#include <QStringView>

#include <optional>
#include <utility>

namespace kalahari::editor {

namespace auto_correct {

using core::EM_DASH;
using core::EN_DASH;
using core::isWordCharacter;

bool endsWord(QChar ch) {
    return QStringView(u".,;:!?").contains(ch);
}

bool isOpening(QChar ch) {
    return QStringView(u"\"'„“‚‘«»‹›([{¿¡").contains(ch);
}

bool isClosing(QChar ch) {
    return QStringView(u"\"'”“’‘»«›‹)]}").contains(ch);
}

bool isDash(QChar ch) {
    return ch == HYPHEN || ch == EN_DASH || ch == EM_DASH;
}

bool opensQuotation(const QString& before, qsizetype markIndex, QChar ownOpening,
                    QChar otherOpening) {
    if (markIndex == 0) {
        return true;  // the start of the paragraph
    }
    const QChar previous = before.at(markIndex - 1);
    return previous.isSpace() || previous == u'(' || previous == u'[' || previous == u'{' ||
           previous == u'<' || previous == EN_DASH || previous == EM_DASH ||
           (previous == otherOpening && otherOpening != ownOpening);
}

bool singleQuotationOpen(const QString& text, const QuoteMarks& marks) {
    if (marks.singleOpening == marks.doubleOpening) {
        return false;
    }
    for (qsizetype i = text.size() - 1; i >= 0; --i) {
        const QChar ch = text.at(i);
        if (ch == marks.singleOpening) {
            return true;
        }
        if (ch == marks.singleClosing &&
            (i + 1 == text.size() || !isWordCharacter(text.at(i + 1)))) {
            return false;
        }
    }
    return false;
}

}  // namespace auto_correct

namespace {

using auto_correct::APOSTROPHE;
using auto_correct::QUOTATION_MARK;

/// @brief The marks of the plan of the editor: Polish „…” and ‚…’
constexpr QuoteMarks POLISH_MARKS{
    .doubleOpening = u'„', .doubleClosing = u'”', .singleOpening = u'‚', .singleClosing = u'’'};

/// @brief English “…” and ‘…’
constexpr QuoteMarks ENGLISH_MARKS{
    .doubleOpening = u'“', .doubleClosing = u'”', .singleOpening = u'‘', .singleClosing = u'’'};

/// @brief The marks a locale puts around a text, if it puts one mark on each side
std::optional<std::pair<QChar, QChar>> marksOf(const QLocale& locale,
                                               QLocale::QuotationStyle style) {
    const QString quoted = locale.quoteString(QStringLiteral("x"), style);
    if (quoted.size() != 3 || quoted.at(1) != u'x' || quoted.at(0) == QUOTATION_MARK ||
        quoted.at(0) == APOSTROPHE) {
        return std::nullopt;
    }
    return std::make_pair(quoted.at(0), quoted.at(2));
}

}  // namespace

QuoteMarks QuoteMarks::forLanguage(const QString& language) {
    const QLocale locale(language.trimmed());
    switch (locale.language()) {
        case QLocale::Polish:
            return POLISH_MARKS;  // Qt's locale data has «…» for the single ones
        case QLocale::English:
        case QLocale::C:
        case QLocale::AnyLanguage:
            return ENGLISH_MARKS;
        default:
            break;
    }
    const auto doubleMarks = marksOf(locale, QLocale::StandardQuotation);
    const auto singleMarks = marksOf(locale, QLocale::AlternateQuotation);
    if (!doubleMarks || !singleMarks) {
        return ENGLISH_MARKS;
    }
    return {.doubleOpening = doubleMarks->first,
            .doubleClosing = doubleMarks->second,
            .singleOpening = singleMarks->first,
            .singleClosing = singleMarks->second};
}

}  // namespace kalahari::editor
