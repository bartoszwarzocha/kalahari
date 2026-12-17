// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_issue_context.cpp
/// @brief The words around an issue on its card: a few of them, its sentence, and as much of
///        them as a line holds

#include "kalahari/gui/panels/spelling_issue_card.h"

#include <QChar>
#include <QFont>
#include <QFontMetrics>
#include <QString>
#include <QStringView>

#include <algorithm>

namespace kalahari::gui {

namespace {

constexpr int WORDS_BEFORE = 3;  ///< Words before an issue on a folded card
constexpr int WORDS_AFTER = 4;   ///< Words after it

/// @brief The ellipsis that shows where a paragraph goes on
constexpr QChar ELLIPSIS = u'\u2026';

/// @brief The marks that end a sentence: . ! ? …
constexpr QStringView SENTENCE_MARKS = u".!?\u2026";

/// @brief What closes a quotation or a bracket after the end of a sentence: " ' ) ] ” ’ » «
constexpr QStringView CLOSING_MARKS = u"\"')]\u201D\u2019\u00BB\u00AB";

/// @brief Back from @p at over the characters that are not spaces: the start of a word
int wordStart(const QString& text, int at) {
    while (at > 0 && !text.at(at - 1).isSpace()) {
        --at;
    }
    return at;
}

/// @brief Back from @p at over the spaces
int spacesStart(const QString& text, int at) {
    while (at > 0 && text.at(at - 1).isSpace()) {
        --at;
    }
    return at;
}

/// @brief On from @p at over the characters that are not spaces: the end of a word
int wordEnd(const QString& text, int at) {
    const auto size = text.size();
    while (at < size && !text.at(at).isSpace()) {
        ++at;
    }
    return at;
}

/// @brief On from @p at over the spaces
int spacesEnd(const QString& text, int at) {
    const auto size = text.size();
    while (at < size && text.at(at).isSpace()) {
        ++at;
    }
    return at;
}

/// @brief Whether the text before a space ends a sentence: its mark, then the quotations and
///        brackets it closes
bool endsSentenceBefore(const QString& paragraph, int space) {
    int mark = space - 1;
    while (mark > 0 && CLOSING_MARKS.contains(paragraph.at(mark))) {
        --mark;
    }
    return SENTENCE_MARKS.contains(paragraph.at(mark));
}

/// @brief Where the sentence of a place starts: after the end of the one before (its mark, the
///        quotations it closes and a space), at the first character that is not a space
int sentenceStart(const QString& paragraph, int start) {
    int from = 0;
    for (int i = start - 1; i > 0; --i) {
        if (paragraph.at(i).isSpace() && endsSentenceBefore(paragraph, i)) {
            from = i + 1;
            break;
        }
    }
    return std::min(spacesEnd(paragraph, from), start);
}

/// @brief Where the sentence of a place ends: after its mark, with the marks and quotations
///        right after it ("?!", "...")
int sentenceEnd(const QString& paragraph, int end) {
    const auto size = paragraph.size();
    for (int i = end; i < size; ++i) {
        if (SENTENCE_MARKS.contains(paragraph.at(i))) {
            int to = i + 1;
            while (to < size && (SENTENCE_MARKS.contains(paragraph.at(to)) ||
                                 CLOSING_MARKS.contains(paragraph.at(to)))) {
                ++to;
            }
            return to;
        }
    }
    return static_cast<int>(size);
}

}  // namespace

IssueContext shortContext(const QString& paragraph, int start, int length) {
    const int size = static_cast<int>(paragraph.size());
    start = std::clamp(start, 0, size);
    const int end = std::clamp(start + length, start, size);

    // Before: what is joined to the issue, then up to a few words with their spaces
    int from = wordStart(paragraph, start);
    for (int words = 0; words < WORDS_BEFORE && from > 0; ++words) {
        from = wordStart(paragraph, spacesStart(paragraph, from));
    }

    // After: what is joined to it, then up to a few words with the spaces before them
    int to = wordEnd(paragraph, end);
    for (int words = 0; words < WORDS_AFTER && to < size; ++words) {
        to = wordEnd(paragraph, spacesEnd(paragraph, to));
    }

    IssueContext context{.before = paragraph.mid(from, start - from),
                         .after = paragraph.mid(end, to - end)};
    if (from > 0) {
        context.before.prepend(ELLIPSIS);
    }
    if (to < size) {
        context.after.append(ELLIPSIS);
    }
    return context;
}

IssueContext sentenceContext(const QString& paragraph, int start, int length) {
    const int size = static_cast<int>(paragraph.size());
    start = std::clamp(start, 0, size);
    const int end = std::clamp(start + length, start, size);
    const int from = sentenceStart(paragraph, start);
    const int to = sentenceEnd(paragraph, end);
    return {.before = paragraph.mid(from, start - from), .after = paragraph.mid(end, to - end)};
}

IssueLine fittedLine(IssueLine line, const QFont& font, const QFont& textFont, int width) {
    if (width <= 0) {
        return line;
    }
    const QFontMetrics metrics(font);
    const QFontMetrics textMetrics(textFont);
    const int room = width - textMetrics.horizontalAdvance(line.text);
    if (room < 0) {
        return {.before = {},
                .text = textMetrics.elidedText(line.text, Qt::ElideRight, width),
                .after = {}};
    }
    const int beforeWidth = metrics.horizontalAdvance(line.before);
    if (beforeWidth + metrics.horizontalAdvance(line.after) <= room) {
        return line;
    }
    const int ellipsis = metrics.horizontalAdvance(ELLIPSIS);
    if (beforeWidth + ellipsis <= room) {
        line.after = metrics.elidedText(line.after, Qt::ElideRight, room - beforeWidth);
        return line;
    }
    // Not even the words before it with "…" after it: the words before it from their start
    if (!line.after.isEmpty()) {
        line.after = ELLIPSIS;
    }
    line.before = metrics.elidedText(line.before, Qt::ElideLeft,
                                     std::max(0, room - (line.after.isEmpty() ? 0 : ellipsis)));
    return line;
}

}  // namespace kalahari::gui
