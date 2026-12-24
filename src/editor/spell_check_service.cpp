// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spell_check_service.cpp
/// @brief The spelling dictionary every editor checks its text with (Hunspell): the words of a
///        text and those it gets wrong (the suggestions for them: spell_check_suggestions.cpp)

#include "kalahari/editor/detail/spell_check_internal.h"

#include <kalahari/editor/spell_check_service.h>

#include <kalahari/core/affix_expander.h>
#include <kalahari/core/typographic_characters.h>

#include <hunspell/hunspell.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringView>
#include <QTextStream>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace kalahari::editor {

using core::TYPOGRAPHIC_APOSTROPHE;
using spell_check::decodedFrom;
using spell_check::encodedFor;
using spell_check::folderOf;
using spell_check::hunspellMutex;

namespace {

// =============================================================================
// Dictionaries in memory
// =============================================================================

/// @brief How long a dictionary not used any more waits before it is destroyed again while
///        another one is being made (ms)
constexpr int RETIRE_RETRY_MS = 50;

// =============================================================================
// Words
// =============================================================================

/// @brief A word of a text to check
struct WordSpan {
    qsizetype start = 0;     ///< Where it starts in the text
    qsizetype length = 0;    ///< How long it is (in UTF-16 units)
    int letters = 0;         ///< How many letters it has
    bool lowercase = false;  ///< It has a lowercase letter
};

/// @brief The character at a position, and how many UTF-16 units it takes
char32_t codePointAt(QStringView text, qsizetype i, qsizetype* size) {
    const QChar c = text[i];
    if (c.isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
        *size = 2;
        return QChar::surrogateToUcs4(c, text[i + 1]);
    }
    *size = 1;
    return c.unicode();
}

/// @brief The character before a position
char32_t codePointBefore(QStringView text, qsizetype i) {
    const QChar c = text[i - 1];
    if (c.isLowSurrogate() && i >= 2 && text[i - 2].isHighSurrogate()) {
        return QChar::surrogateToUcs4(text[i - 2], c);
    }
    return c.unicode();
}

/// @brief A hyphen: joins words into one (well-known)
bool isHyphen(char32_t c) {
    return c == U'-' || c == U'\u2010' || c == U'\u2011';
}

/// @brief An apostrophe or a hyphen: joins the letters around it into one word
bool isJoiner(char32_t c) {
    return c == U'\'' || c == TYPOGRAPHIC_APOSTROPHE.unicode() || isHyphen(c);
}

/// @brief A digit or an underscore: a word touching one is a code or a name (abc123, x_y)
bool isCodeCharacter(char32_t c) {
    return QChar::isNumber(c) || c == U'_';
}

/// @brief Whether a run of text without spaces is a web or e-mail address
bool isAddress(QStringView chunk) {
    return chunk.contains(u"://") || chunk.contains(u'@') ||
           chunk.startsWith(u"www.", Qt::CaseInsensitive);
}

/// @brief Where a word starting at @p i ends: letters (with their accents), also joined by
///        apostrophes and hyphens; its letters counted in @p word
qsizetype wordEnd(QStringView chunk, qsizetype i, WordSpan& word) {
    const qsizetype n = chunk.size();
    qsizetype j = i;
    while (j < n) {
        qsizetype size = 0;
        const char32_t c = codePointAt(chunk, j, &size);
        qsizetype next = 0;
        if (QChar::isLetter(c)) {
            ++word.letters;
            word.lowercase = word.lowercase || QChar::isLower(c);
        } else if (!QChar::isMark(c) &&
                   (!isJoiner(c) || j + size >= n ||
                    !QChar::isLetter(codePointAt(chunk, j + size, &next)))) {
            break;  // not an accent, nor an apostrophe or a hyphen before a letter
        }
        j += size;
    }
    return j;
}

/// @brief Whether the characters from @p i to @p j touch a digit or an underscore
bool touchesCode(QStringView chunk, qsizetype i, qsizetype j) {
    qsizetype size = 0;
    return (i > 0 && isCodeCharacter(codePointBefore(chunk, i))) ||
           (j < chunk.size() && isCodeCharacter(codePointAt(chunk, j, &size)));
}

/// @brief Add the words of a run of text without spaces
/// @param offset Where the run starts in the text
void addWords(QStringView chunk, qsizetype offset, QList<WordSpan>& words) {
    const qsizetype n = chunk.size();
    qsizetype i = 0;
    while (i < n) {
        qsizetype size = 0;
        if (!QChar::isLetter(codePointAt(chunk, i, &size))) {
            i += size;
            continue;
        }
        WordSpan word;
        const qsizetype j = wordEnd(chunk, i, word);
        if (!touchesCode(chunk, i, j)) {
            word.start = offset + i;
            word.length = j - i;
            words.append(word);
        }
        i = j;
    }
}

/// @brief The words of a text, in their order, but those in addresses
QList<WordSpan> wordsOf(QStringView text) {
    QList<WordSpan> words;
    const qsizetype n = text.size();
    qsizetype i = 0;
    while (i < n) {
        while (i < n && text[i].isSpace()) {
            ++i;
        }
        const qsizetype start = i;
        while (i < n && !text[i].isSpace()) {
            ++i;
        }
        const QStringView chunk = text.sliced(start, i - start);
        if (!chunk.isEmpty() && !isAddress(chunk)) {
            addWords(chunk, start, words);
        }
    }
    return words;
}

/// @brief Whether a word is checked: of two letters or more, not in capitals (NATO)
bool isChecked(const WordSpan& word) {
    return word.letters >= 2 && word.lowercase;
}

/// @brief Whether a word has a hyphen
bool hasHyphen(QStringView word) {
    return std::ranges::any_of(word, [](QChar c) { return isHyphen(c.unicode()); });
}

/// @brief A hyphenated word with spaces in place of its hyphens: its parts as words
QString partsOf(const QString& word) {
    QString parts = word;
    for (QChar& c : parts) {
        if (isHyphen(c.unicode())) {
            c = QLatin1Char(' ');
        }
    }
    return parts;
}

/// @brief Add the wrong parts of a hyphenated word wrong as a whole (none: it is right)
/// @param start Where the word starts in its text
/// @param right Whether a word is right
void addWrongParts(QList<SpellErrorInfo>& errors, const QString& word, qsizetype start,
                   const std::function<bool(const QString&)>& right) {
    for (const WordSpan& part : wordsOf(partsOf(word))) {
        const QString partWord = word.mid(part.start, part.length);
        if (isChecked(part) && !right(partWord)) {
            errors.append(SpellErrorInfo(static_cast<int>(start + part.start),
                                         static_cast<int>(part.length), partWord));
        }
    }
}

}  // anonymous namespace

// =============================================================================
// Construction
// =============================================================================

SpellCheckService::SpellCheckService(QObject* parent)
    : QObject(parent)
    , m_retireTimer(new QTimer(this))
    , m_ownWords(std::make_shared<OwnWords>())
{
    m_retireTimer->setSingleShot(true);
    m_retireTimer->setInterval(RETIRE_RETRY_MS);
    connect(m_retireTimer, &QTimer::timeout, this, &SpellCheckService::destroyRetired);
    m_ownWords->services.append(this);
}

SpellCheckService::~SpellCheckService()
{
    m_ownWords->services.removeOne(this);
    stopSuggestionThread();
    dropLoader();

    // Its dictionaries go now, after the one being made for another service
    const std::lock_guard<std::mutex> lock(hunspellMutex());
    m_retired.clear();
    m_hunspell.reset();
}

// =============================================================================
// Checking
// =============================================================================

void SpellCheckService::setEnabled(bool enabled)
{
    if (m_enabled != enabled) {
        m_enabled = enabled;
        emit wordsChanged();
    }
}

bool SpellCheckService::isEnabled() const
{
    return m_enabled;
}

bool SpellCheckService::isActive() const
{
    return m_enabled && m_inUse;
}

bool SpellCheckService::isCorrect(const QString& word, const WordFilter& alsoRight) const
{
    if (!m_inUse || word.isEmpty()) {
        return true;
    }
    const auto right = [this, &alsoRight](const QString& checked) {
        return isWordCorrect(checked) || (alsoRight && alsoRight(checked));
    };
    if (right(word)) {
        return true;
    }

    // A hyphenated word whose every part is right
    if (!hasHyphen(word)) {
        return false;
    }
    return std::ranges::all_of(wordsOf(partsOf(word)), [&right, &word](const WordSpan& part) {
        return !isChecked(part) || right(word.mid(part.start, part.length));
    });
}

QList<SpellErrorInfo> SpellCheckService::checkParagraph(const QString& text,
                                                        const WordFilter& alsoRight) const
{
    QList<SpellErrorInfo> errors;
    if (!isActive() || text.isEmpty()) {
        return errors;
    }

    const auto right = [this, &alsoRight](const QString& checked) {
        return isWordCorrect(checked) || (alsoRight && alsoRight(checked));
    };
    for (const WordSpan& span : wordsOf(text)) {
        if (!isChecked(span)) {
            continue;
        }
        const QString word = text.mid(span.start, span.length);
        if (right(word)) {
            continue;
        }
        if (hasHyphen(word)) {
            addWrongParts(errors, word, span.start, right);
        } else {
            errors.append(SpellErrorInfo(static_cast<int>(span.start),
                                         static_cast<int>(span.length), word));
        }
    }
    return errors;
}

QStringList SpellCheckService::stems(const QString& word) const
{
    QStringList result;
    if (!m_inUse || word.isEmpty()) {
        return result;
    }
    for (const std::string& stem : m_hunspell->stem(toDictionary(askedWord(word)))) {
        result.append(fromDictionary(stem));
    }
    return result;
}

QStringList SpellCheckService::relatedForms(const QString& word) const
{
    const core::AffixExpander* expander = word.isEmpty() ? nullptr : affixExpander();
    if (expander == nullptr) {
        return {};
    }
    return expander->relatedForms(askedWord(word));
}

const core::AffixExpander* SpellCheckService::affixExpander() const
{
    if (!m_inUse) {
        return nullptr;
    }
    if (m_expander == nullptr || m_expanderDictionary != m_dictionary) {
        const QString files = folderOf(m_dictionary) + QLatin1Char('/') + m_dictionary;
        m_expander = std::make_unique<core::AffixExpander>();
        m_expander->load(files + QStringLiteral(".aff"), files + QStringLiteral(".dic"));
        m_expanderDictionary = m_dictionary;
    }
    return m_expander.get();
}

QString SpellCheckService::askedWord(const QString& word)
{
    QString asked = word;
    asked.replace(TYPOGRAPHIC_APOSTROPHE, QLatin1Char('\''));
    return asked;
}

bool SpellCheckService::isWordCorrect(const QString& word) const
{
    if (isOwnWord(word)) {
        return true;
    }
    return m_hunspell->spell(toDictionary(askedWord(word)));
}

bool SpellCheckService::isOwnWord(const QString& word) const
{
    const OwnWords& own = *m_ownWords;
    if (own.userWords.isEmpty() && own.ignoredWords.isEmpty()) {
        return false;
    }
    const auto known = [&own](const QString& candidate) {
        return own.userWords.contains(candidate) || own.ignoredWords.contains(candidate);
    };
    // As it is written, or in lower case (Kalahari for kalahari)
    const auto knownInAnyCase = [&known](const QString& candidate) {
        return known(candidate) || known(candidate.toLower());
    };
    if (knownInAnyCase(word)) {
        return true;
    }

    // With an ending after an apostrophe (Kalahari's)
    for (qsizetype i = 1; i < word.size(); ++i) {
        if (word[i] == QLatin1Char('\'') || word[i] == TYPOGRAPHIC_APOSTROPHE) {
            return knownInAnyCase(word.left(i));
        }
    }
    return false;
}

std::string SpellCheckService::toDictionary(const QString& word) const
{
    return encodedFor(word, m_latin1);
}

QString SpellCheckService::fromDictionary(const std::string& word) const
{
    return decodedFrom(word, m_latin1);
}

// =============================================================================
// The writer's own words
// =============================================================================

void SpellCheckService::shareOwnWordsWith(SpellCheckService& other)
{
    if (m_ownWords == other.m_ownWords) {
        return;
    }
    m_ownWords->services.removeOne(this);
    m_ownWords = other.m_ownWords;
    m_ownWords->services.append(this);
    emit wordsChanged();
}

void SpellCheckService::emitOwnWordsChanged()
{
    // Kept while the services check their text again. A slot may change the list (a service
    // that goes, shareOwnWordsWith()): an index stays valid, an iterator would not
    const std::shared_ptr<OwnWords> ownWords = m_ownWords;
    // NOLINTNEXTLINE(modernize-loop-convert)
    for (qsizetype i = 0; i < ownWords->services.size(); ++i) {
        emit ownWords->services.at(i)->wordsChanged();
    }
}

}  // namespace kalahari::editor
