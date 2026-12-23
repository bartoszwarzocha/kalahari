// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_statistics.cpp
/// @brief Word and character counting shared by the whole application

#include <kalahari/core/text_statistics.h>

#include <kalahari/core/settings_manager.h>

#include <QChar>

#include <utility>

namespace kalahari::core {

namespace {

/// @brief Whether @p ch breaks a line or a paragraph (not a character of the text)
bool isLineBreak(char32_t ch) {
    switch (ch) {
    case U'\n':
    case U'\v':
    case U'\f':
    case U'\r':
    case U'\u0085':  // next line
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
    case U'\u0085':  // next line
    case QChar::ParagraphSeparator:
        return true;
    default:
        return false;
    }
}

/// @brief Character @p i of @p text; a character outside the basic plane takes two places, and
///        @p i goes to the second one
char32_t characterAt(QStringView text, qsizetype& i) {
    const char32_t ch = text[i].unicode();
    if (QChar::isHighSurrogate(ch) && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
        ++i;
        return QChar::surrogateToUcs4(text[i - 1], text[i]);
    }
    return ch;
}

/// @brief The counts of a text, character by character
class TextCounter {
public:
    /// @brief A counter of a text under @p rules
    explicit TextCounter(WordCountRules rules) : m_rules(rules) {}

    /// @brief Count character @p ch, the next one of the text
    void add(char32_t ch) {
        if (ch == QChar::ObjectReplacementCharacter) {
            return;  // an object of the text (a horizontal line, a break): no character of it
        }
        if (QChar::isSpace(ch)) {
            addSpace(ch);
            return;
        }
        ++m_counts.characters;
        ++m_counts.nonSpaceCharacters;
        m_inText = true;
        const bool dash = QChar::category(ch) == QChar::Punctuation_Dash;
        m_runIsDashes = dash && (m_runIsDashes || !m_inRun);
        m_runIsWord = (m_runIsWord && m_inRun) || QChar::isLetterOrNumber(ch);
        m_inRun = true;
    }

    /// @brief The counts of the text, which has ended
    TextCounts finish() && {
        endRun();
        if (m_inText) {
            ++m_counts.paragraphs;
        }
        return m_counts;
    }

private:
    /// Whitespace @p ch: it ends a run, and a line or a paragraph when it breaks one
    void addSpace(char32_t ch) {
        endRun();
        if (!isLineBreak(ch)) {
            ++m_counts.characters;
        } else if (isParagraphBreak(ch)) {
            if (m_inText) {
                ++m_counts.paragraphs;
            }
            m_inText = false;
        }
    }

    /// The run of non-space characters ends: a word when it has a letter or a digit, a dash
    /// standing alone when it is only dashes (a word too under the rules)
    void endRun() {
        if (m_inRun && m_runIsWord) {
            ++m_counts.words;
        } else if (m_inRun && m_runIsDashes) {
            ++m_counts.dashes;
            if (m_rules.dashesAreWords) {
                ++m_counts.words;
            }
        }
        m_inRun = false;
    }

    WordCountRules m_rules;      ///< The rules of the counting
    TextCounts m_counts;         ///< The counts so far
    bool m_inRun = false;        ///< Inside a run of non-space characters
    bool m_runIsWord = false;    ///< The run has a letter or a digit
    bool m_runIsDashes = false;  ///< The run is only dashes
    bool m_inText = false;       ///< The paragraph has a character other than whitespace
};

}  // namespace

TextCounts countText(QStringView text, const WordCountRules& rules) {
    TextCounter counter(rules);
    for (qsizetype i = 0; i < text.size(); ++i) {
        counter.add(characterAt(text, i));
    }
    return std::move(counter).finish();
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
