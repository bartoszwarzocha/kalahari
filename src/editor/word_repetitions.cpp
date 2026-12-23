// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file word_repetitions.cpp
/// @brief The repetitions of words

#include <kalahari/core/typographic_characters.h>
#include <kalahari/editor/word_repetitions.h>

#include <QHash>

#include <algorithm>
#include <utility>

namespace kalahari::editor {

namespace {

/// @brief How many letters a stem must share with the start of its word to be its base form
constexpr int SHARED_START = 3;

/// @brief About how many characters of the text a card of a repetition shows before its first
///        word and after its last one (whole words)
constexpr int CONTEXT_CHARS = 30;

/// @brief The text between two words of a repetition in one paragraph that a card shows whole;
///        a longer one is shortened to "…"
constexpr int MAX_GAP_CHARS = 80;

/// @brief The start of the word at or after @p place, going back to a space: the context does
///        not start in the middle of a word
int contextStart(const QString& text, int place) {
    if (place <= 0) {
        return 0;
    }
    const qsizetype space = text.lastIndexOf(QLatin1Char(' '), place);
    return space < 0 ? 0 : static_cast<int>(space) + 1;
}

/// @brief The end of the word at @p place, going on to a space
int contextEnd(const QString& text, int place) {
    if (place >= text.size()) {
        return static_cast<int>(text.size());
    }
    const qsizetype space = text.indexOf(QLatin1Char(' '), place);
    return space < 0 ? static_cast<int>(text.size()) : static_cast<int>(space);
}

/// @brief Whether the character at @p i of @p text joins two letters into one word: an
///        apostrophe or a hyphen with a letter on each side
bool joinsLetters(const QString& text, qsizetype i) {
    const QChar c = text.at(i);
    const bool joiner = c == QLatin1Char('\'') || c == QChar(0x2019) || c == QLatin1Char('-') ||
                        c == QChar(0x2011);  // non-breaking hyphen
    return joiner && i > 0 && i + 1 < text.size() && text.at(i - 1).isLetter() &&
           text.at(i + 1).isLetter();
}

/// @brief The words of a paragraph: where each starts and how long it is
QList<std::pair<int, int>> wordSpans(const QString& text) {
    QList<std::pair<int, int>> spans;
    qsizetype i = 0;
    while (i < text.size()) {
        if (!text.at(i).isLetter()) {
            ++i;
            continue;
        }
        const qsizetype start = i;
        while (i < text.size() && (text.at(i).isLetter() || joinsLetters(text, i))) {
            ++i;
        }
        // A word next to a digit is a code (B12), not a word of the text
        const bool code = (start > 0 && text.at(start - 1).isDigit()) ||
                          (i < text.size() && text.at(i).isDigit());
        if (!code) {
            spans.append({static_cast<int>(start), static_cast<int>(i - start)});
        }
    }
    return spans;
}

/// @brief How many letters @p a and @p b share at their start
int sharedStart(const QString& a, const QString& b) {
    const qsizetype length = std::min(a.size(), b.size());
    int shared = 0;
    while (shared < length && a.at(shared) == b.at(shared)) {
        ++shared;
    }
    return shared;
}

/// @brief The base forms of a word's stems, in small letters, each once
QStringList baseCandidates(const QStringList& stems) {
    QStringList candidates;
    for (const QString& stem : stems) {
        const QString base = stem.toLower();
        if (!base.isEmpty() && !candidates.contains(base)) {
            candidates.append(base);
        }
    }
    return candidates;
}

/// @brief A Polish verb's infinitive among the stems of a word ("była": była, były, być);
///        empty: none
QString polishInfinitive(const QStringList& candidates, const QString& word) {
    for (const QString& base : candidates) {
        if (base != word && base.endsWith(u'ć')) {
            return base;
        }
    }
    return {};
}

/// @brief The shortest stem that starts as the word ("walking": walking, walk); empty: none
QString shortestSharedStem(const QStringList& candidates, const QString& word) {
    QString chosen;
    for (const QString& base : candidates) {
        if (base != word && sharedStart(base, word) >= SHARED_START &&
            (chosen.isEmpty() || base.size() < chosen.size())) {
            chosen = base;
        }
    }
    return chosen;
}

/// @brief A piece of a paragraph a card of a repetition shows, with the words in it
struct ContextPiece {
    int paragraph = 0;
    int from = 0;
    int to = 0;
    QList<std::pair<int, int>> words;  ///< In the paragraph: where each starts, how long it is
};

/// @brief A paragraph's text; empty for one that is not there
QString paragraphText(const QStringList& paragraphs, int paragraph) {
    return paragraph >= 0 && paragraph < paragraphs.size() ? paragraphs.at(paragraph) : QString();
}

/// @brief The pieces of the paragraphs a card shows: the words close together in one
QList<ContextPiece> contextPieces(const QStringList& paragraphs, const QList<TextWord>& words) {
    QList<ContextPiece> pieces;
    for (const TextWord& word : words) {
        const int end = word.start + word.length;
        if (!pieces.isEmpty() && pieces.last().paragraph == word.paragraph &&
            word.start - pieces.last().to <= MAX_GAP_CHARS) {
            pieces.last().to = end;
        } else {
            const QString text = paragraphText(paragraphs, word.paragraph);
            pieces.append({.paragraph = word.paragraph,
                           .from = contextStart(text, word.start - CONTEXT_CHARS),
                           .to = end,
                           .words = {}});
        }
        pieces.last().words.append({word.start, word.length});
    }
    return pieces;
}

/// @brief A piece of a paragraph added to the context: "…" where it is cut, its words marked
void appendPiece(RepetitionContext& context, const ContextPiece& piece, const QString& paragraph) {
    const QString ellipsis(core::ELLIPSIS);
    QString text = paragraph;
    text.replace(QChar::LineSeparator, QLatin1Char(' '));
    // To the end of a word: two pieces of one paragraph are farther apart than the text
    // around them
    const int to = contextEnd(text, piece.to + CONTEXT_CHARS);
    if (piece.from > 0) {
        context.text += ellipsis;
    }
    const int offset = static_cast<int>(context.text.size()) - piece.from;
    context.text += text.mid(piece.from, to - piece.from);
    if (to < text.size()) {
        context.text += ellipsis;
    }
    for (const auto& [start, length] : piece.words) {
        context.marks.append({offset + start, length});
    }
}

/// @brief The words of the texts a repetition can be of, with their keys (base forms, or
///        small letters); without the short, common and skipped ones
class RepetitionWords {
public:
    RepetitionWords(const RepetitionOptions& options, const BaseFormOf& baseForm)
        : m_options(options), m_common(&commonWords(options.language)), m_baseForm(&baseForm) {}

    /// @brief The words of a paragraph added
    /// @param index The place of the paragraph's first word in its text; then after its last
    void add(const QString& content, int text, int paragraph, int& index,
             RepetitionAnalysis& analysis) {
        for (const auto& [start, length] : wordSpans(content)) {
            const int place = index++;
            ++analysis.totalWords;
            if (length < m_options.minLength) {
                continue;
            }
            const QString written = content.mid(start, length);
            const QString form = written.toLower();
            if (isSkipped(form)) {
                continue;
            }
            const QString key = keyOf(written, form);
            if (!isSkipped(key)) {
                analysis.words.append({.text = text,
                                       .paragraph = paragraph,
                                       .start = start,
                                       .length = length,
                                       .index = place,
                                       .form = form,
                                       .key = key});
            }
        }
    }

private:
    /// Whether a word is left out (its small letters, or its key): a common one, a skipped one
    [[nodiscard]] bool isSkipped(const QString& word) const {
        return (m_options.skipCommon && m_common->contains(word)) ||
               m_options.skipped.contains(word);
    }

    /// The key of a word as written: its base form, or its small letters (@p form)
    QString keyOf(const QString& written, const QString& form) {
        auto found = m_keys.constFind(written);
        if (found == m_keys.constEnd()) {
            const QString key =
                m_options.mergeForms && *m_baseForm ? (*m_baseForm)(written) : QString();
            found = m_keys.insert(written, key.isEmpty() ? form : key);
        }
        return found.value();
    }

    RepetitionOptions m_options;      ///< What counts as a repetition
    const QSet<QString>* m_common;    ///< Not null: the very common words of the language
    const BaseFormOf* m_baseForm;     ///< Not null: the base form of a word
    QHash<QString, QString> m_keys;   ///< A word as written: its key
};

/// @brief The words of each key, the keys in the order of the texts
struct KeyedWords {
    QStringList keys;
    QHash<QString, QList<int>> words;  ///< Of each key: their indexes, in the order of the texts
};

KeyedWords keyedWords(const QList<TextWord>& words) {
    KeyedWords keyed;
    for (int i = 0; i < words.size(); ++i) {
        const QString& key = words.at(i).key;
        auto it = keyed.words.find(key);
        if (it == keyed.words.end()) {
            keyed.keys.append(key);
            it = keyed.words.insert(key, {});
        }
        it->append(i);
    }
    return keyed;
}

/// @brief How often the words of a key are, and each of its forms, the most frequent first
WordCount wordCountOf(const QString& key, const QList<int>& words, const QList<TextWord>& all) {
    WordCount count;
    count.key = key;
    count.count = static_cast<int>(words.size());
    count.words = words;
    QHash<QString, int> formCounts;
    QStringList formOrder;
    for (const int i : words) {
        const QString& form = all.at(i).form;
        if (!formCounts.contains(form)) {
            formOrder.append(form);
        }
        ++formCounts[form];
    }
    for (const QString& form : formOrder) {
        count.forms.append({form, formCounts.value(form)});
    }
    std::ranges::stable_sort(count.forms,
                             [](const auto& a, const auto& b) { return a.second > b.second; });
    return count;
}

/// @brief A cluster ends: added when it has two words or more, then emptied for the next one
void closeCluster(RepetitionCluster& cluster, RepetitionAnalysis& analysis) {
    if (cluster.words.size() >= 2) {
        const TextWord& first = analysis.words.at(cluster.words.first());
        const TextWord& last = analysis.words.at(cluster.words.last());
        cluster.span = last.index - first.index + 1;
        analysis.clusters.append(cluster);
    }
    cluster.words.clear();
    cluster.forms.clear();
}

/// @brief The words of a key too close: each word within the distance of the one before, in the
///        same text
void addClusters(const QString& key, const QList<int>& words, int distance,
                 RepetitionAnalysis& analysis) {
    RepetitionCluster cluster;
    cluster.key = key;
    for (const int i : words) {
        const TextWord& word = analysis.words.at(i);
        if (!cluster.words.isEmpty()) {
            const TextWord& previous = analysis.words.at(cluster.words.last());
            if (previous.text != word.text || word.index - previous.index > distance) {
                closeCluster(cluster, analysis);
            }
        }
        cluster.words.append(i);
        if (!cluster.forms.contains(word.form)) {
            cluster.forms.append(word.form);
        }
    }
    closeCluster(cluster, analysis);
}

}  // namespace

QString chooseBaseForm(const QString& word, const QStringList& stems, const QString& language) {
    QString lower = word.toLower();
    const QStringList candidates = baseCandidates(stems);
    if (candidates.isEmpty()) {
        return lower;
    }
    if (language.startsWith(QLatin1String("pl"))) {
        if (const QString infinitive = polishInfinitive(candidates, lower); !infinitive.isEmpty()) {
            return infinitive;
        }
    }
    const QString chosen = shortestSharedStem(candidates, lower);
    return chosen.isEmpty() ? lower : chosen;
}

RepetitionContext repetitionContext(const QStringList& paragraphs, const QList<TextWord>& words) {
    RepetitionContext context;
    const QList<ContextPiece> pieces = contextPieces(paragraphs, words);
    for (int i = 0; i < pieces.size(); ++i) {
        if (i > 0) {
            context.text += QLatin1Char(' ');
        }
        appendPiece(context, pieces.at(i), paragraphText(paragraphs, pieces.at(i).paragraph));
    }
    return context;
}

const QSet<QString>& commonWords(const QString& language) {
    static const QSet<QString> polish = {
        QStringLiteral("aby"),     QStringLiteral("ale"),     QStringLiteral("albo"),
        QStringLiteral("ani"),     QStringLiteral("bez"),     QStringLiteral("bo"),
        QStringLiteral("był"),     QStringLiteral("była"),    QStringLiteral("było"),
        QStringLiteral("były"),    QStringLiteral("byli"),    QStringLiteral("być"),
        QStringLiteral("bym"),     QStringLiteral("byś"),     QStringLiteral("będzie"),
        QStringLiteral("chociaż"), QStringLiteral("choć"),    QStringLiteral("ciebie"),
        QStringLiteral("cię"),     QStringLiteral("coś"),     QStringLiteral("czy"),
        QStringLiteral("czyli"),   QStringLiteral("dla"),     QStringLiteral("gdy"),
        QStringLiteral("gdyby"),   QStringLiteral("gdzie"),   QStringLiteral("ich"),
        QStringLiteral("jak"),     QStringLiteral("jakby"),   QStringLiteral("jako"),
        QStringLiteral("jednak"),  QStringLiteral("jego"),    QStringLiteral("jej"),
        QStringLiteral("jemu"),    QStringLiteral("jest"),    QStringLiteral("jestem"),
        QStringLiteral("jesteś"),  QStringLiteral("jeszcze"), QStringLiteral("jeśli"),
        QStringLiteral("jeżeli"),  QStringLiteral("już"),     QStringLiteral("kiedy"),
        QStringLiteral("kto"),     QStringLiteral("która"),   QStringLiteral("które"),
        QStringLiteral("którego"), QStringLiteral("której"),  QStringLiteral("który"),
        QStringLiteral("których"), QStringLiteral("którym"),  QStringLiteral("lub"),
        QStringLiteral("mnie"),    QStringLiteral("mną"),     QStringLiteral("może"),
        QStringLiteral("nad"),     QStringLiteral("nam"),     QStringLiteral("nas"),
        QStringLiteral("nawet"),   QStringLiteral("nic"),     QStringLiteral("nie"),
        QStringLiteral("niech"),   QStringLiteral("niego"),   QStringLiteral("niej"),
        QStringLiteral("niemu"),   QStringLiteral("nim"),     QStringLiteral("nimi"),
        QStringLiteral("nią"),     QStringLiteral("ona"),     QStringLiteral("one"),
        QStringLiteral("oni"),     QStringLiteral("ono"),     QStringLiteral("oraz"),
        QStringLiteral("pod"),     QStringLiteral("potem"),   QStringLiteral("przed"),
        QStringLiteral("przez"),   QStringLiteral("przy"),    QStringLiteral("sam"),
        QStringLiteral("sama"),    QStringLiteral("się"),     QStringLiteral("siebie"),
        QStringLiteral("sobie"),   QStringLiteral("swój"),    QStringLiteral("swoja"),
        QStringLiteral("swoje"),   QStringLiteral("swojej"),  QStringLiteral("swoim"),
        QStringLiteral("swoją"),   QStringLiteral("są"),      QStringLiteral("tak"),
        QStringLiteral("także"),   QStringLiteral("tam"),     QStringLiteral("tego"),
        QStringLiteral("tej"),     QStringLiteral("ten"),     QStringLiteral("teraz"),
        QStringLiteral("też"),     QStringLiteral("tobie"),   QStringLiteral("tobą"),
        QStringLiteral("tutaj"),   QStringLiteral("tych"),    QStringLiteral("tylko"),
        QStringLiteral("tym"),     QStringLiteral("wam"),     QStringLiteral("was"),
        QStringLiteral("więc"),    QStringLiteral("wszystko"), QStringLiteral("wtedy"),
        QStringLiteral("żeby"),    QStringLiteral("mój"),     QStringLiteral("moja"),
        QStringLiteral("moje"),    QStringLiteral("mojej"),   QStringLiteral("twój"),
        QStringLiteral("twoja"),   QStringLiteral("twoje"),   QStringLiteral("bardzo"),
        QStringLiteral("jeden"),   QStringLiteral("jedna"),   QStringLiteral("jedno")};
    static const QSet<QString> english = {
        QStringLiteral("the"),   QStringLiteral("and"),   QStringLiteral("but"),
        QStringLiteral("for"),   QStringLiteral("nor"),   QStringLiteral("yet"),
        QStringLiteral("with"),  QStringLiteral("that"),  QStringLiteral("this"),
        QStringLiteral("these"), QStringLiteral("those"), QStringLiteral("from"),
        QStringLiteral("was"),   QStringLiteral("were"),  QStringLiteral("are"),
        QStringLiteral("been"),  QStringLiteral("being"), QStringLiteral("have"),
        QStringLiteral("has"),   QStringLiteral("had"),   QStringLiteral("not"),
        QStringLiteral("you"),   QStringLiteral("your"),  QStringLiteral("his"),
        QStringLiteral("her"),   QStringLiteral("hers"),  QStringLiteral("she"),
        QStringLiteral("him"),   QStringLiteral("they"),  QStringLiteral("them"),
        QStringLiteral("their"), QStringLiteral("what"),  QStringLiteral("which"),
        QStringLiteral("who"),   QStringLiteral("whom"),  QStringLiteral("when"),
        QStringLiteral("where"), QStringLiteral("there"), QStringLiteral("then"),
        QStringLiteral("than"),  QStringLiteral("into"),  QStringLiteral("onto"),
        QStringLiteral("out"),   QStringLiteral("about"), QStringLiteral("would"),
        QStringLiteral("could"), QStringLiteral("should"), QStringLiteral("will"),
        QStringLiteral("shall"), QStringLiteral("all"),   QStringLiteral("any"),
        QStringLiteral("some"),  QStringLiteral("its"),   QStringLiteral("our"),
        QStringLiteral("ours"),  QStringLiteral("very"),  QStringLiteral("just"),
        QStringLiteral("also"),  QStringLiteral("can"),   QStringLiteral("did"),
        QStringLiteral("does"),  QStringLiteral("doing"), QStringLiteral("only"),
        QStringLiteral("over"),  QStringLiteral("own"),   QStringLiteral("too"),
        QStringLiteral("off"),   QStringLiteral("each"),  QStringLiteral("both"),
        QStringLiteral("such"),  QStringLiteral("here"),  QStringLiteral("now"),
        QStringLiteral("myself"), QStringLiteral("himself"), QStringLiteral("herself"),
        QStringLiteral("itself"), QStringLiteral("themselves"), QStringLiteral("because")};
    static const QSet<QString> none;
    if (language.startsWith(QLatin1String("pl"))) {
        return polish;
    }
    if (language.startsWith(QLatin1String("en"))) {
        return english;
    }
    return none;
}

RepetitionAnalysis analyzeRepetitions(const QList<QStringList>& texts,
                                      const RepetitionOptions& options,
                                      const BaseFormOf& baseForm) {
    RepetitionAnalysis analysis;
    RepetitionWords collected(options, baseForm);
    for (int text = 0; text < texts.size(); ++text) {
        int index = 0;
        const QStringList& paragraphs = texts.at(text);
        for (int paragraph = 0; paragraph < paragraphs.size(); ++paragraph) {
            collected.add(paragraphs.at(paragraph), text, paragraph, index, analysis);
        }
    }

    const KeyedWords keyed = keyedWords(analysis.words);
    for (const QString& key : keyed.keys) {
        const QList<int> words = keyed.words.value(key);
        analysis.counts.append(wordCountOf(key, words, analysis.words));
        addClusters(key, words, options.distance, analysis);
    }

    std::sort(analysis.clusters.begin(), analysis.clusters.end(),
              [](const RepetitionCluster& a, const RepetitionCluster& b) {
                  return a.words.first() < b.words.first();
              });
    std::stable_sort(analysis.counts.begin(), analysis.counts.end(),
                     [](const WordCount& a, const WordCount& b) {
                         if (a.count != b.count) {
                             return a.count > b.count;
                         }
                         return a.key < b.key;
                     });
    return analysis;
}

}  // namespace kalahari::editor
