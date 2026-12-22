// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spell_check_suggestions.cpp
/// @brief The spell check's suggestions for a wrong word: found on a thread of their own with
///        a copy of the dictionary, kept for the next question about the word, the closest to
///        the word typed first and the writer's own words among them

#include "kalahari/editor/detail/spell_check_internal.h"

#include <kalahari/editor/spell_check_service.h>

#include <hunspell/hunspell.hxx>

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::editor {

using spell_check::decodedFrom;
using spell_check::encodedFor;
using spell_check::folderOf;
using spell_check::hunspellMutex;
using spell_check::hunspellPath;

namespace {

/// @brief How long the copy of the dictionary for the suggestions stays without a question
///        (ms): a few minutes, then its memory is given back
constexpr int SUGGESTIONS_IDLE_MS = 5 * 60 * 1000;

/// @brief The most words whose suggestions are kept (then all of them are forgotten)
constexpr qsizetype MAX_KNOWN_SUGGESTIONS = 500;

/// How far a suggestion is from the word typed: the cost of each change
constexpr int ACCENT_COST = 1;  ///< A letter typed without its accent, or with another one
constexpr int SWAP_COST = 2;    ///< Two letters next to each other swapped
constexpr int LETTER_COST = 4;  ///< A letter wrong, missing or extra

/// @brief Whether a word has a capital first letter and no other (Ktory, Teh): it starts a
///        sentence, or it is a name
bool isCapitalized(const QString& word) {
    if (word.size() < 2 || !word.front().isUpper()) {
        return false;
    }
    const QString rest = word.sliced(1);
    return rest == rest.toLower();
}

/// @brief A word with a capital first letter (The for the)
QString capitalized(const QString& word) {
    if (word.isEmpty() || !word.front().isLower()) {
        return word;
    }
    return word.front().toUpper() + word.sliced(1);
}

/// @brief A letter in lower case without its accent (o for O with an acute, l for L with a
///        stroke)
QChar withoutAccent(QChar letter) {
    const QChar lower = letter.toLower();
    // Letters with a stroke are not accented letters for Unicode
    switch (lower.unicode()) {
    case u'ł':
        return QLatin1Char('l');
    case u'đ':
        return QLatin1Char('d');
    case u'ø':
        return QLatin1Char('o');
    default:
        break;
    }
    const QString decomposed = QString(lower).normalized(QString::NormalizationForm_D);
    return decomposed.isEmpty() ? lower : decomposed.front();
}

/// @brief A word in lower case without its accents: the letters of a word typed without them
QString lettersOf(const QString& word) {
    QString letters;
    letters.reserve(word.size());
    for (const QChar c : word) {
        if (c.category() != QChar::Mark_NonSpacing) {
            letters.append(withoutAccent(c));
        }
    }
    return letters;
}

/// @brief The cost of a letter changed into another (see the costs above)
int changeCost(QChar from, QChar to) {
    if (from == to) {
        return 0;
    }
    return withoutAccent(from) == withoutAccent(to) ? ACCENT_COST : LETTER_COST;
}

/// @brief How far a suggestion is from the word typed, in any case (see the costs above)
int distanceBetween(const QString& typed, const QString& suggestion) {
    const QString a = typed.toLower();
    const QString b = suggestion.toLower();
    const qsizetype columns = b.size() + 1;

    // The cost of turning the first i letters of the one into the first j of the other
    std::vector<int> costs(static_cast<std::size_t>((a.size() + 1) * columns));
    const auto cost = [&costs, columns](qsizetype i, qsizetype j) -> int& {
        return costs[static_cast<std::size_t>((i * columns) + j)];
    };
    for (qsizetype i = 0; i <= a.size(); ++i) {
        cost(i, 0) = static_cast<int>(i) * LETTER_COST;
    }
    for (qsizetype j = 0; j <= b.size(); ++j) {
        cost(0, j) = static_cast<int>(j) * LETTER_COST;
    }
    for (qsizetype i = 1; i <= a.size(); ++i) {
        for (qsizetype j = 1; j <= b.size(); ++j) {
            int best = std::min({cost(i - 1, j) + LETTER_COST, cost(i, j - 1) + LETTER_COST,
                                 cost(i - 1, j - 1) + changeCost(a[i - 1], b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                best = std::min(best, cost(i - 2, j - 2) + SWAP_COST);
            }
            cost(i, j) = best;
        }
    }
    return cost(a.size(), b.size());
}

/// @brief Two lists in turns, from the first one (a1 b1 a2 b2 ...)
QStringList inTurns(const QStringList& first, const QStringList& second) {
    QStringList merged;
    merged.reserve(first.size() + second.size());
    for (qsizetype i = 0; i < std::max(first.size(), second.size()); ++i) {
        if (i < first.size()) {
            merged.append(first[i]);
        }
        if (i < second.size()) {
            merged.append(second[i]);
        }
    }
    return merged;
}

/// @brief The dictionary's suggestions for a word with a capital first letter, at the start
///        of a sentence or a name
///
/// For it the dictionary offers names and capitalized words first (Kory and Tory for the
/// Polish "Ktory" typed without its accent) and the words written small only later. Its
/// suggestions for the word written small go in turns with them, from the list whose first
/// word is closer to the word typed.
QStringList capitalizedSuggestions(const QString& asked, const QStringList& found,
                                   const QStringList& small) {
    const bool namesFirst =
        !found.isEmpty() &&
        (small.isEmpty() || distanceBetween(asked, found.front()) < distanceBetween(asked, small.front()));
    return namesFirst ? inTurns(found, small) : inTurns(small, found);
}

/// @brief The writer's own words close to the word typed (the names of the book) put among
///        the suggestions: before those not closer to it than they are
void insertOwnWords(QStringList& found, const QString& asked, const QSet<QString>& ownWords,
                    bool capitalizedWord) {
    const int farthest = lettersOf(asked).size() <= 4 ? LETTER_COST : 2 * LETTER_COST;
    QList<std::pair<int, QString>> close;
    for (const QString& own : ownWords) {
        const QString offered = capitalizedWord ? capitalized(own) : own;
        const int distance = distanceBetween(asked, offered);
        if (distance <= farthest && offered != asked) {
            close.append({distance, offered});
        }
    }
    std::ranges::sort(close);
    for (const auto& [distance, own] : std::as_const(close)) {
        const auto notCloser = std::ranges::find_if(found, [&asked, distance](const QString& offered) {
            return distanceBetween(asked, offered) >= distance;
        });
        found.insert(notCloser, own);
    }
}

}  // anonymous namespace

/// @brief Finds the suggestions with a copy of the dictionary of its own, on the thread of the
///        suggestions: the dictionary in use checks the words on the window's thread, and a
///        Hunspell dictionary is not used by two threads at once
class SpellCheckService::SuggestionWorker : public QObject {
public:
    SuggestionWorker() = default;
    SuggestionWorker(const SuggestionWorker&) = delete;
    SuggestionWorker& operator=(const SuggestionWorker&) = delete;
    SuggestionWorker(SuggestionWorker&&) = delete;
    SuggestionWorker& operator=(SuggestionWorker&&) = delete;
    ~SuggestionWorker() override { release(); }

    /// @brief What the dictionary of these files suggests for a word (made first, when this
    ///        copy is of another one or of none)
    DictionarySuggestions find(const QString& affixFile, const QString& wordsFile, bool latin1,
                               const QString& asked) {
        if (!m_hunspell || m_affixFile != affixFile) {
            release();
            const std::lock_guard<std::mutex> lock(hunspellMutex());
            m_hunspell = std::make_unique<Hunspell>(hunspellPath(affixFile).constData(),
                                                    hunspellPath(wordsFile).constData());
            m_affixFile = affixFile;
        }
        return dictionarySuggestions(*m_hunspell, latin1, asked);
    }

    /// @brief Give the copy's memory back
    void release() {
        if (m_hunspell) {
            const std::lock_guard<std::mutex> lock(hunspellMutex());
            m_hunspell.reset();
        }
        m_affixFile.clear();
    }

private:
    std::unique_ptr<Hunspell> m_hunspell;
    QString m_affixFile;
};

SpellCheckService::DictionarySuggestions SpellCheckService::dictionarySuggestions(
    Hunspell& hunspell, bool latin1, const QString& asked)
{
    const auto suggest = [&hunspell, latin1, &asked](const QString& misspelled, bool capitalize) {
        QStringList found;
        for (const std::string& suggestion : hunspell.suggest(encodedFor(misspelled, latin1))) {
            const QString offered = decodedFrom(suggestion, latin1);
            found.append(capitalize ? capitalized(offered) : offered);
        }
        found.removeAll(asked);
        return found;
    };
    DictionarySuggestions result;
    result.found = suggest(asked, false);
    // A word with a capital first letter: also what the dictionary suggests for it written
    // small (finishSuggestions() puts them in turns)
    if (isCapitalized(asked)) {
        result.small = suggest(asked.toLower(), true);
    }
    return result;
}

void SpellCheckService::findSuggestions(const QString& word, int maxSuggestions, QObject* context,
                                        std::function<void(const QStringList&)> done)
{
    if (!done) {
        return;
    }
    if (!m_inUse || word.isEmpty()) {
        done({});
        return;
    }
    const QString asked = askedWord(word);
    if (const auto known = m_knownSuggestions.constFind(asked);
        known != m_knownSuggestions.cend()) {
        done(finishSuggestions(asked, *known, maxSuggestions));
        return;
    }
    const bool asking = m_waitingForSuggestions.contains(asked);
    m_waitingForSuggestions[asked].append({.context = QPointer<QObject>(context),
                                           .maxSuggestions = maxSuggestions,
                                           .done = std::move(done)});
    if (asking) {
        return;  // the thread is at it already
    }
    const QString folder = folderOf(m_dictionary);
    if (folder.isEmpty()) {
        answerWaiting(asked, {});
        return;
    }

    // The thread, made at the first question, runs at the priority of the window's thread:
    // the writer waits for its answer with the menu open. Hunspell stops looking at a time
    // limit of clock(), which on Windows runs on also while a thread waits for the processor,
    // so on a busy computer a thread of a lower priority can come back with no suggestions
    if (m_suggestionThread == nullptr) {
        m_suggestionThread = new QThread(this);
        m_suggestionThread->setObjectName(QStringLiteral("Spelling suggestions"));
        m_suggestionWorker = new SuggestionWorker();
        m_suggestionWorker->moveToThread(m_suggestionThread);
        m_suggestionThread->start();
        m_suggestionIdle = new QTimer(this);
        m_suggestionIdle->setSingleShot(true);
        m_suggestionIdle->setInterval(SUGGESTIONS_IDLE_MS);
        connect(m_suggestionIdle, &QTimer::timeout, this, [this]() {
            SuggestionWorker* worker = m_suggestionWorker;
            QMetaObject::invokeMethod(worker, [worker]() { worker->release(); },
                                      Qt::QueuedConnection);
        });
    }
    m_suggestionIdle->start();

    // The answer comes back to this service on the window's thread; the service waits for
    // the thread before it is gone (stopSuggestionThread())
    SuggestionWorker* worker = m_suggestionWorker;
    const QString base = folder + QLatin1Char('/') + m_dictionary;
    QMetaObject::invokeMethod(
        worker,
        [worker, service = this, dictionary = m_dictionary,
         affixFile = base + QStringLiteral(".aff"), wordsFile = base + QStringLiteral(".dic"),
         latin1 = m_latin1, asked]() {
            const DictionarySuggestions found = worker->find(affixFile, wordsFile, latin1, asked);
            QMetaObject::invokeMethod(
                service,
                [service, dictionary, asked, found]() {
                    service->onSuggestionsFound(dictionary, asked, found);
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
}

std::optional<QStringList> SpellCheckService::knownSuggestions(const QString& word,
                                                               int maxSuggestions) const
{
    if (!m_inUse || word.isEmpty()) {
        return QStringList();
    }
    const QString asked = askedWord(word);
    const auto known = m_knownSuggestions.constFind(asked);
    if (known == m_knownSuggestions.cend()) {
        return std::nullopt;
    }
    return finishSuggestions(asked, *known, maxSuggestions);
}

void SpellCheckService::onSuggestionsFound(const QString& dictionary, const QString& asked,
                                           const DictionarySuggestions& found)
{
    // Found with another dictionary than the one in use now: asked again with this one
    if (dictionary != m_dictionary) {
        for (WaitingForSuggestions& each : m_waitingForSuggestions.take(asked)) {
            if (!each.context.isNull()) {
                findSuggestions(asked, each.maxSuggestions, each.context.data(),
                                std::move(each.done));
            }
        }
        return;
    }
    answerWaiting(asked, found);
}

void SpellCheckService::answerWaiting(const QString& asked, const DictionarySuggestions& found)
{
    const QList<WaitingForSuggestions> waiting = m_waitingForSuggestions.take(asked);
    keepSuggestions(asked, found);
    for (const WaitingForSuggestions& each : waiting) {
        if (!each.context.isNull()) {
            each.done(finishSuggestions(asked, found, each.maxSuggestions));
        }
    }
}

void SpellCheckService::stopSuggestionThread()
{
    if (m_suggestionThread == nullptr) {
        return;
    }
    m_suggestionThread->quit();
    m_suggestionThread->wait();
    delete m_suggestionWorker;  // its thread has stopped: its copy of the dictionary goes
    m_suggestionWorker = nullptr;
    delete m_suggestionThread;
    m_suggestionThread = nullptr;
}

QStringList SpellCheckService::suggestions(const QString& word, int maxSuggestions) const
{
    if (!m_inUse || word.isEmpty()) {
        return {};
    }
    const QString asked = askedWord(word);
    if (const auto known = m_knownSuggestions.constFind(asked);
        known != m_knownSuggestions.cend()) {
        return finishSuggestions(asked, *known, maxSuggestions);
    }
    const DictionarySuggestions found = dictionarySuggestions(*m_hunspell, m_latin1, asked);
    keepSuggestions(asked, found);
    return finishSuggestions(asked, found, maxSuggestions);
}

void SpellCheckService::keepSuggestions(const QString& asked,
                                        const DictionarySuggestions& found) const
{
    // An answer with none is not kept, so that the word is looked up again: Hunspell stops
    // looking at a time limit, which a busy computer can reach before the first suggestion
    if (found.isEmpty()) {
        return;
    }
    if (m_knownSuggestions.size() >= MAX_KNOWN_SUGGESTIONS) {
        m_knownSuggestions.clear();
    }
    m_knownSuggestions.insert(asked, found);
}

QStringList SpellCheckService::finishSuggestions(const QString& asked,
                                                 const DictionarySuggestions& dictionary,
                                                 int maxSuggestions) const
{
    QStringList result;
    const bool capitalizedWord = isCapitalized(asked);
    QStringList found = capitalizedWord
                            ? capitalizedSuggestions(asked, dictionary.found, dictionary.small)
                            : dictionary.found;
    insertOwnWords(found, asked, m_ownWords->userWords, capitalizedWord);

    // The word typed without its accents, with them put right, comes first
    const QString typedLetters = lettersOf(asked);
    std::ranges::stable_partition(found, [&typedLetters](const QString& offered) {
        return lettersOf(offered) == typedLetters;
    });

    for (const QString& suggestion : std::as_const(found)) {
        if (result.size() >= maxSuggestions) {
            break;
        }
        if (!result.contains(suggestion)) {
            result.append(suggestion);
        }
    }
    return result;
}

}  // namespace kalahari::editor
