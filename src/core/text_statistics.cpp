// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_statistics.cpp
/// @brief Word and character counting shared by the whole application

#include <kalahari/core/text_statistics.h>

#include <kalahari/core/settings_manager.h>

#include <QChar>

namespace kalahari::core {

namespace {

/// @brief Whether @p ch breaks a line or a paragraph (not a character of the text)
bool isLineBreak(char32_t ch) {
    switch (ch) {
    case U'\n':
    case U'\v':
    case U'\f':
    case U'\r':
    case 0x0085:  // next line
        return true;
    default: {
        const QChar::Category category = QChar::category(ch);
        return category == QChar::Separator_Line || category == QChar::Separator_Paragraph;
    }
    }
}

/// @brief Whether @p ch ends a paragraph: a new line, a page break or the paragraph
///        separator, but not the line separator or the vertical tab, which only break a line
bool isParagraphBreak(char32_t ch) {
    switch (ch) {
    case U'\n':
    case U'\f':
    case U'\r':  // a CR LF ends one paragraph: the LF ends an empty one, which does not count
    case 0x0085:  // next line
    case 0x2029:  // paragraph separator
        return true;
    default:
        return false;
    }
}

/// @brief Count a run of non-space characters that has ended: a word when it has a letter or
///        a digit, a dash standing alone when it is only dashes (a word too under @p rules)
void countRun(TextCounts& counts, bool runIsWord, bool runIsDashes,
              const WordCountRules& rules) {
    if (runIsWord) {
        ++counts.words;
    } else if (runIsDashes) {
        ++counts.dashes;
        if (rules.dashesAreWords) {
            ++counts.words;
        }
    }
}

}  // namespace

TextCounts countText(QStringView text, const WordCountRules& rules) {
    TextCounts counts;
    bool inRun = false;        // inside a run of non-space characters
    bool runIsWord = false;    // the run has a letter or a digit
    bool runIsDashes = false;  // the run is only dashes
    bool inText = false;       // the paragraph has a character other than whitespace

    for (qsizetype i = 0; i < text.size(); ++i) {
        char32_t ch = text[i].unicode();
        if (QChar::isHighSurrogate(ch) && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
            ch = QChar::surrogateToUcs4(text[i], text[i + 1]);
            ++i;
        }

        if (ch == QChar::ObjectReplacementCharacter) {
            continue;  // an object of the text (a horizontal line, a break): no character of it
        }
        if (QChar::isSpace(ch)) {
            if (inRun) {
                countRun(counts, runIsWord, runIsDashes, rules);
            }
            inRun = false;
            if (!isLineBreak(ch)) {
                ++counts.characters;
            } else if (isParagraphBreak(ch)) {
                if (inText) {
                    ++counts.paragraphs;
                }
                inText = false;
            }
            continue;
        }

        ++counts.characters;
        ++counts.nonSpaceCharacters;
        inText = true;
        const bool dash = QChar::category(ch) == QChar::Punctuation_Dash;
        runIsDashes = dash && (runIsDashes || !inRun);
        runIsWord = (runIsWord && inRun) || QChar::isLetterOrNumber(ch);
        inRun = true;
    }
    if (inRun) {
        countRun(counts, runIsWord, runIsDashes, rules);
    }
    if (inText) {
        ++counts.paragraphs;
    }
    return counts;
}

WordTally tallyWords(QStringView text) {
    const WordCountRules rules;
    return WordTally::of(countText(text, rules), rules);
}

void addNoteCounts(TextCounts& counts, QStringView noteText, const WordCountRules& rules) {
    const TextCounts note = countText(noteText, rules);
    counts.noteWords += note.words;
    counts.noteDashes += note.dashes;
    if (rules.notesAreWords) {
        counts.words += note.words;
        counts.characters += note.characters;
        counts.nonSpaceCharacters += note.nonSpaceCharacters;
    }
}

int readingMinutes(int words) {
    return words > 0 ? (words + READING_WORDS_PER_MINUTE - 1) / READING_WORDS_PER_MINUTE : 0;
}

WordCountRules wordCountRules() {
    WordCountRules rules;
    const SettingsManager& settings = SettingsManager::getInstance();
    rules.dashesAreWords = settings.get<bool>("editor.wordCount.dashesAsWords");
    rules.notesAreWords = settings.get<bool>("editor.wordCount.notes", true);
    return rules;
}

bool isWordCountRulesKey(const std::string& key) {
    return key == "editor.wordCount.dashesAsWords" || key == "editor.wordCount.notes";
}

}  // namespace kalahari::core
