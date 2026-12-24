// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_diff.cpp
/// @brief Differences between two texts, paragraph by paragraph and word by word

#include <kalahari/core/text_diff.h>

#include <kalahari/core/text_statistics.h>
#include <kalahari/core/word_characters.h>

#include <QHash>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

/// Largest table of the longest common subsequence (cells): 16 MB of memory, a fraction of a
/// second; a bigger part is cut at the items that it has once (compareStep())
constexpr qint64 MAX_CELLS = 4'000'000;

/// Largest table of the pairing of the changed paragraphs between two same ones
constexpr qint64 MAX_PAIRING_CELLS = 250'000;

/// Paragraphs that share less of their words (a third) are deleted and added whole
constexpr double MIN_SIMILARITY = 0.3;

using Pairs = std::vector<std::pair<qsizetype, qsizetype>>;

/// A step of commonPairs(): parts a[aStart..aEnd) and b[bStart..bEnd) to compare, or (when
/// @c known) parts of the same length whose items are the same, one by one
struct Step {
    qsizetype aStart = 0;  ///< Where the part of a starts
    qsizetype aEnd = 0;    ///< Where it ends
    qsizetype bStart = 0;  ///< Where the part of b starts
    qsizetype bEnd = 0;    ///< Where it ends
    bool known = false;    ///< The parts are the same: their items make the pairs
};

/// The longest common subsequence of the parts of compareStep() that fit in the table
/// (MAX_CELLS), added to @p pairs
template <typename T>
void addTablePairs(const std::vector<T>& a, qsizetype aStart, qsizetype aEnd,
                   const std::vector<T>& b, qsizetype bStart, qsizetype bEnd, Pairs& pairs) {
    const qsizetype rows = aEnd - aStart;
    const qsizetype columns = bEnd - bStart;
    // length[i][j]: the longest common subsequence of a[aStart + i..] and b[bStart + j..]
    const qsizetype width = columns + 1;
    std::vector<int> length(static_cast<size_t>((rows + 1) * width), 0);
    for (qsizetype i = rows - 1; i >= 0; --i) {
        for (qsizetype j = columns - 1; j >= 0; --j) {
            const auto cell = static_cast<size_t>((i * width) + j);
            length[cell] = a[aStart + i] == b[bStart + j]
                               ? length[cell + width + 1] + 1
                               : std::max(length[cell + width], length[cell + 1]);
        }
    }
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < rows && j < columns) {
        const auto cell = static_cast<size_t>((i * width) + j);
        if (a[aStart + i] == b[bStart + j]) {
            pairs.emplace_back(aStart + i, bStart + j);
            ++i;
            ++j;
        } else if (length[cell + width] >= length[cell + 1]) {
            ++i;  // deleted first
        } else {
            ++j;
        }
    }
}

/// How many times items[start..end) has each item, and where it has it last
template <typename T>
QHash<T, std::pair<int, qsizetype>> countsOf(const std::vector<T>& items, qsizetype start,
                                             qsizetype end) {
    QHash<T, std::pair<int, qsizetype>> counts;
    for (qsizetype i = start; i < end; ++i) {
        auto& [count, place] = counts[items[i]];
        ++count;
        place = i;
    }
    return counts;
}

/// The items that a[aStart..aEnd) and b[bStart..bEnd) each have once, as pairs of their
/// places, in the order of a
template <typename T>
Pairs uniquePairs(const std::vector<T>& a, qsizetype aStart, qsizetype aEnd,
                  const std::vector<T>& b, qsizetype bStart, qsizetype bEnd) {
    const QHash<T, std::pair<int, qsizetype>> inA = countsOf(a, aStart, aEnd);
    const QHash<T, std::pair<int, qsizetype>> inB = countsOf(b, bStart, bEnd);
    Pairs unique;
    for (qsizetype i = aStart; i < aEnd; ++i) {
        const auto [countA, placeA] = inA.value(a[i]);
        const auto [countB, placeB] = inB.value(a[i], {0, -1});
        if (countA == 1 && countB == 1) {
            unique.emplace_back(i, placeB);
        }
    }
    return unique;
}

/// The longest run of @p unique (in the order of a) in the order of b too: patience sorting
Pairs longestRun(const Pairs& unique) {
    std::vector<qsizetype> tails;  // the pile tops: indexes of unique
    std::vector<qsizetype> previous(unique.size(), -1);
    for (size_t k = 0; k < unique.size(); ++k) {
        const auto pile = std::ranges::lower_bound(
            tails, unique[k].second, [&unique](qsizetype top, qsizetype place) {
                return unique[static_cast<size_t>(top)].second < place;
            });
        if (pile != tails.begin()) {
            previous[k] = *(pile - 1);
        }
        if (pile == tails.end()) {
            tails.push_back(static_cast<qsizetype>(k));
        } else {
            *pile = static_cast<qsizetype>(k);
        }
    }
    Pairs run;
    for (qsizetype k = tails.empty() ? -1 : tails.back(); k >= 0;
         k = previous[static_cast<size_t>(k)]) {
        run.push_back(unique[static_cast<size_t>(k)]);
    }
    std::ranges::reverse(run);
    return run;
}

/// The steps of a part of compareStep() too big for the table, added to @p steps last first:
/// cut at the items that each part has once (patience diff), the parts between them compared
/// on their own; a part without such items has no pairs
template <typename T>
void addAnchorSteps(const std::vector<T>& a, const std::vector<T>& b, const Step& step,
                    std::vector<Step>& steps) {
    const Pairs anchors =
        longestRun(uniquePairs(a, step.aStart, step.aEnd, b, step.bStart, step.bEnd));
    if (anchors.empty()) {
        return;
    }
    std::vector<Step> parts;
    qsizetype i = step.aStart;
    qsizetype j = step.bStart;
    for (const auto& [anchorA, anchorB] : anchors) {
        parts.push_back({.aStart = i, .aEnd = anchorA, .bStart = j, .bEnd = anchorB});
        parts.push_back({.aStart = anchorA,
                         .aEnd = anchorA + 1,
                         .bStart = anchorB,
                         .bEnd = anchorB + 1,
                         .known = true});
        i = anchorA + 1;
        j = anchorB + 1;
    }
    parts.push_back({.aStart = i, .aEnd = step.aEnd, .bStart = j, .bEnd = step.bEnd});
    steps.insert(steps.end(), parts.rbegin(), parts.rend());
}

/// A step of commonPairs() that compares parts: the same start goes to @p pairs at once, the
/// same end to @p steps, to come after the rest. Of the rest, a part that fits in the table
/// gets its pairs at once (addTablePairs()), a bigger one is cut (addAnchorSteps()).
template <typename T>
void compareStep(const std::vector<T>& a, const std::vector<T>& b, Step step, Pairs& pairs,
                 std::vector<Step>& steps) {
    // The same start and the same end need no table
    while (step.aStart < step.aEnd && step.bStart < step.bEnd &&
           a[step.aStart] == b[step.bStart]) {
        pairs.emplace_back(step.aStart++, step.bStart++);
    }
    qsizetype same = 0;
    while (step.aEnd - same > step.aStart && step.bEnd - same > step.bStart &&
           a[step.aEnd - 1 - same] == b[step.bEnd - 1 - same]) {
        ++same;
    }
    step.aEnd -= same;
    step.bEnd -= same;
    if (same > 0) {
        steps.push_back({.aStart = step.aEnd,
                         .aEnd = step.aEnd + same,
                         .bStart = step.bEnd,
                         .bEnd = step.bEnd + same,
                         .known = true});
    }
    const qsizetype rows = step.aEnd - step.aStart;
    const qsizetype columns = step.bEnd - step.bStart;
    if (rows <= 0 || columns <= 0) {
        return;
    }
    if ((rows + 1) * (columns + 1) <= MAX_CELLS) {
        addTablePairs(a, step.aStart, step.aEnd, b, step.bStart, step.bEnd, pairs);
    } else {
        addAnchorSteps(a, b, step, steps);
    }
}

/// The longest common subsequence of @p a and @p b, as pairs of the places of its items, in
/// order. Of the equal ways, the one that deletes before it adds, so that a word replaced by
/// another reads as one change. The parts still to compare wait as steps (compareStep()), the
/// last on top, so that their pairs come in order.
template <typename T>
Pairs commonPairs(const std::vector<T>& a, const std::vector<T>& b) {
    Pairs pairs;
    std::vector<Step> steps{{.aStart = 0,
                             .aEnd = static_cast<qsizetype>(a.size()),
                             .bStart = 0,
                             .bEnd = static_cast<qsizetype>(b.size())}};
    while (!steps.empty()) {
        const Step step = steps.back();
        steps.pop_back();
        if (!step.known) {
            compareStep(a, b, step, pairs, steps);
            continue;
        }
        for (qsizetype k = 0; k < step.aEnd - step.aStart; ++k) {
            pairs.emplace_back(step.aStart + k, step.bStart + k);
        }
    }
    return pairs;
}

/// Whether @p c is kept in one word when texts are compared: a character words are made of
/// (core::isWordCharacter()) or an underscore
bool isComparedWordCharacter(QChar c) {
    return isWordCharacter(c) || c == QLatin1Char('_');
}

/// A piece of a paragraph: a word or another character, with the whitespace after it
struct Token {
    QString text;   ///< The word or the character; whitespace at the start of a paragraph
    QString space;  ///< The whitespace after it

    [[nodiscard]] QString whole() const { return text + space; }
};

/// Pieces of a paragraph: words and each other character, with the whitespace after them, so
/// that the words are compared and not the spaces between them
QList<Token> tokensOf(const QString& text) {
    QList<Token> tokens;
    const qsizetype size = text.size();
    qsizetype i = 0;
    const auto spaceFrom = [&text, size](qsizetype from) {
        qsizetype end = from;
        while (end < size && text.at(end).isSpace()) {
            ++end;
        }
        return end;
    };
    if (size > 0 && text.at(0).isSpace()) {  // whitespace at the start
        i = spaceFrom(0);
        tokens.append({.text = text.left(i), .space = QString()});
    }
    while (i < size) {
        const QChar c = text.at(i);
        qsizetype next = i + 1;
        if (isComparedWordCharacter(c)) {
            while (next < size && isComparedWordCharacter(text.at(next))) {
                ++next;
            }
        } else if (c.isHighSurrogate() && next < size && text.at(next).isLowSurrogate()) {
            ++next;  // one character outside the basic plane
        }
        const qsizetype spaceEnd = spaceFrom(next);
        tokens.append({.text = text.mid(i, next - i), .space = text.mid(next, spaceEnd - next)});
        i = spaceEnd;
    }
    return tokens;
}

/// The words and characters of @p tokens, without the whitespace after them
QStringList textsOf(const QList<Token>& tokens) {
    QStringList texts;
    for (const Token& token : tokens) {
        texts << token.text;
    }
    return texts;
}

/// Numbers in place of texts, the same number for the same text, so that comparing them is fast
class Numbers {
public:
    std::vector<int> of(const QStringList& texts) {
        std::vector<int> numbers;
        numbers.reserve(static_cast<size_t>(texts.size()));
        for (const QString& text : texts) {
            auto found = m_numbers.constFind(text);
            if (found == m_numbers.cend()) {
                found = m_numbers.insert(text, static_cast<int>(m_numbers.size()));
            }
            numbers.push_back(found.value());
        }
        return numbers;
    }

private:
    QHash<QString, int> m_numbers;
};

/// Add @p text as a piece of @p kind to @p pieces, joined to the last piece of its kind
void append(QList<DiffPiece>& pieces, DiffPiece::Kind kind, const QString& text) {
    if (text.isEmpty()) {
        return;
    }
    if (!pieces.isEmpty() && pieces.last().kind == kind) {
        pieces.last().text += text;
    } else {
        pieces.append({.kind = kind, .text = text});
    }
}

/// Whether @p text has only whitespace
bool isBlank(const QString& text) {
    return std::ranges::all_of(text, [](QChar c) { return c.isSpace(); });
}

/// The end of the run of changes and spaces from piece @p first of @p pieces, a change: the
/// place of its last change
qsizetype lastChangeOfRun(const QList<DiffPiece>& pieces, qsizetype first) {
    qsizetype last = first;
    for (qsizetype end = first;
         end < pieces.size() &&
         (pieces.at(end).kind != DiffPiece::Kind::Same || isBlank(pieces.at(end).text));
         ++end) {
        if (pieces.at(end).kind != DiffPiece::Kind::Same) {
            last = end;
        }
    }
    return last;
}

/// What a run of changes and spaces reads as: its deleted text and its added text, each with
/// the spaces, and whether it has spaces
struct ChangeRun {
    QString deleted;      ///< The deleted pieces and the spaces
    QString added;        ///< The added pieces and the spaces
    bool spaces = false;  ///< Whether there are spaces between the changes

    /// Whether the deleted or the added text would be only the space
    [[nodiscard]] bool hasBlankSide() const {
        return spaces &&
               ((!deleted.isEmpty() && isBlank(deleted)) || (!added.isEmpty() && isBlank(added)));
    }
};

/// The run of pieces[first..last] (changes and spaces)
ChangeRun changeRun(const QList<DiffPiece>& pieces, qsizetype first, qsizetype last) {
    ChangeRun run;
    for (qsizetype k = first; k <= last; ++k) {
        const DiffPiece& piece = pieces.at(k);
        if (piece.kind != DiffPiece::Kind::Added) {
            run.deleted += piece.text;
        }
        if (piece.kind != DiffPiece::Kind::Deleted) {
            run.added += piece.text;
        }
        run.spaces = run.spaces || piece.kind == DiffPiece::Kind::Same;
    }
    return run;
}

/// How much whitespace ends both @p deleted and @p added, each keeping a character
qsizetype commonEndSpace(const QString& deleted, const QString& added) {
    qsizetype space = 0;
    while (space < deleted.size() - 1 && space < added.size() - 1 &&
           deleted.at(deleted.size() - 1 - space).isSpace() &&
           deleted.at(deleted.size() - 1 - space) == added.at(added.size() - 1 - space)) {
        ++space;
    }
    return space;
}

/// The whitespace that ends both a deleted and the added piece after it is the same in both
/// texts: "[-ciągu kilku]{+kilka} minut" rather than "[-ciągu kilku ]{+kilka }minut"
void moveCommonSpaces(QList<DiffPiece>& pieces) {
    for (qsizetype k = 0; k + 1 < pieces.size(); ++k) {
        DiffPiece& deleted = pieces[k];
        DiffPiece& added = pieces[k + 1];
        if (deleted.kind != DiffPiece::Kind::Deleted || added.kind != DiffPiece::Kind::Added) {
            continue;
        }
        const qsizetype space = commonEndSpace(deleted.text, added.text);
        if (space == 0) {
            continue;
        }
        const QString common = added.text.right(space);
        deleted.text.chop(space);
        added.text.chop(space);
        if (k + 2 < pieces.size() && pieces.at(k + 2).kind == DiffPiece::Kind::Same) {
            pieces[k + 2].text.prepend(common);
        } else {
            pieces.insert(k + 2, {.kind = DiffPiece::Kind::Same, .text = common});
        }
    }
}

/// Join changes parted only by spaces into one: "deleted, space, deleted, added" reads as
/// one deleted and one added piece. Both texts keep their spaces: the space goes to the
/// deleted and to the added piece. Not when one of them would be only the space.
QList<DiffPiece> joinChanges(const QList<DiffPiece>& pieces) {
    QList<DiffPiece> joined;
    qsizetype i = 0;
    while (i < pieces.size()) {
        if (pieces.at(i).kind == DiffPiece::Kind::Same) {
            joined << pieces.at(i);
            ++i;
            continue;
        }
        const qsizetype last = lastChangeOfRun(pieces, i);
        const ChangeRun run = changeRun(pieces, i, last);
        if (run.hasBlankSide()) {
            joined << pieces.mid(i, last - i + 1);
        } else {
            append(joined, DiffPiece::Kind::Deleted, run.deleted);
            append(joined, DiffPiece::Kind::Added, run.added);
        }
        i = last + 1;
    }
    moveCommonSpaces(joined);
    return joined;
}

/// Pieces of paragraph @p older changed to @p newer, word by word
QList<DiffPiece> diffParagraph(const QString& older, const QString& newer) {
    const QList<Token> olderTokens = tokensOf(older);
    const QList<Token> newerTokens = tokensOf(newer);
    Numbers numbers;
    const Pairs pairs =
        commonPairs(numbers.of(textsOf(olderTokens)), numbers.of(textsOf(newerTokens)));

    QList<DiffPiece> pieces;
    qsizetype i = 0;
    qsizetype j = 0;
    const auto changesUpTo = [&](qsizetype olderEnd, qsizetype newerEnd) {
        for (; i < olderEnd; ++i) {
            append(pieces, DiffPiece::Kind::Deleted, olderTokens.at(i).whole());
        }
        for (; j < newerEnd; ++j) {
            append(pieces, DiffPiece::Kind::Added, newerTokens.at(j).whole());
        }
    };
    for (const auto& [olderPlace, newerPlace] : pairs) {
        changesUpTo(olderPlace, newerPlace);
        const Token& olderToken = olderTokens.at(olderPlace);
        const Token& newerToken = newerTokens.at(newerPlace);
        append(pieces, DiffPiece::Kind::Same, olderToken.text);
        if (olderToken.space == newerToken.space) {
            append(pieces, DiffPiece::Kind::Same, olderToken.space);
        } else {
            append(pieces, DiffPiece::Kind::Deleted, olderToken.space);
            append(pieces, DiffPiece::Kind::Added, newerToken.space);
        }
        ++i;
        ++j;
    }
    changesUpTo(olderTokens.size(), newerTokens.size());
    return joinChanges(pieces);
}

/// Words of a paragraph, small letters, with how many times it has each
QHash<QString, int> wordsOf(const QString& text) {
    QHash<QString, int> words;
    for (const Token& token : tokensOf(text)) {
        if (isComparedWordCharacter(token.text.front())) {
            ++words[token.text.toLower()];
        }
    }
    return words;
}

/// How much paragraphs with words @p a and @p b share: 0 (nothing) to 1 (all)
double similarity(const QHash<QString, int>& a, const QHash<QString, int>& b) {
    int total = 0;
    int shared = 0;
    for (auto it = a.cbegin(); it != a.cend(); ++it) {
        total += it.value();
        shared += std::min(it.value(), b.value(it.key()));
    }
    for (auto it = b.cbegin(); it != b.cend(); ++it) {
        total += it.value();
    }
    // The shared words are in both paragraphs: twice in the total
    return total == 0 ? 0.0 : static_cast<double>(2 * shared) / total;
}

/// How much each paragraph of @p older shares with each of @p newer (similarity()): row by
/// row, one row for each paragraph of @p older
std::vector<double> similarities(const QStringList& older, const QStringList& newer) {
    std::vector<QHash<QString, int>> newerWords;
    for (const QString& paragraph : newer) {
        newerWords.push_back(wordsOf(paragraph));
    }
    std::vector<double> similar;
    similar.reserve(static_cast<size_t>(older.size() * newer.size()));
    for (const QString& paragraph : older) {
        const QHash<QString, int> words = wordsOf(paragraph);
        for (const QHash<QString, int>& other : newerWords) {
            similar.push_back(similarity(words, other));
        }
    }
    return similar;
}

/// The pairs that table @p best of pairChanged() gives, from the start: a pair where its
/// similarity @p similar made the best, else the paragraph that the best goes on without
Pairs pairsOfTable(const std::vector<double>& best, const std::vector<double>& similar,
                   qsizetype rows, qsizetype columns) {
    Pairs pairs;
    const qsizetype width = columns + 1;
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < rows && j < columns) {
        const auto cell = static_cast<size_t>((i * width) + j);
        const double s = similar[static_cast<size_t>((i * columns) + j)];
        if (s >= MIN_SIMILARITY && best[cell] == s + best[cell + width + 1]) {
            pairs.emplace_back(i, j);
            ++i;
            ++j;
        } else if (best[cell] == best[cell + width]) {
            ++i;
        } else {
            ++j;
        }
    }
    return pairs;
}

/// The changed paragraphs @p older and @p newer between two same ones, as pairs of their
/// places in these lists: those that share most of their words, in order
Pairs pairChanged(const QStringList& older, const QStringList& newer) {
    const qsizetype rows = older.size();
    const qsizetype columns = newer.size();
    if (rows == 0 || columns == 0 || (rows + 1) * (columns + 1) > MAX_PAIRING_CELLS) {
        return {};
    }
    const std::vector<double> similar = similarities(older, newer);

    // best[i][j]: the most similarity of the pairs of older[i..] and newer[j..]
    const qsizetype width = columns + 1;
    std::vector<double> best(static_cast<size_t>((rows + 1) * width), 0.0);
    for (qsizetype i = rows - 1; i >= 0; --i) {
        for (qsizetype j = columns - 1; j >= 0; --j) {
            const auto cell = static_cast<size_t>((i * width) + j);
            const double s = similar[static_cast<size_t>((i * columns) + j)];
            const double paired = s >= MIN_SIMILARITY ? s + best[cell + width + 1] : -1.0;
            best[cell] = std::max({paired, best[cell + width], best[cell + 1]});
        }
    }
    return pairsOfTable(best, similar, rows, columns);
}

/// The differences of two texts, paragraph by paragraph
class TextDiffer {
public:
    /// The differences of @p older and @p newer
    TextDiffer(QStringList older, QStringList newer)
        : m_older(std::move(older)), m_newer(std::move(newer)) {}

    /// The paragraphs: the same ones, and between them the changed ones; then the words and
    /// the changes
    TextDiff run() && {
        Numbers numbers;
        qsizetype olderNext = 0;
        qsizetype newerNext = 0;
        for (const auto& [olderPlace, newerPlace] :
             commonPairs(numbers.of(m_older), numbers.of(m_newer))) {
            addChanged(olderNext, olderPlace, newerNext, newerPlace);
            addSame(olderPlace, newerPlace);
            olderNext = olderPlace + 1;
            newerNext = newerPlace + 1;
        }
        addChanged(olderNext, m_older.size(), newerNext, m_newer.size());
        countChanges();
        return std::move(m_diff);
    }

private:
    /// Add the same paragraph of places @p olderPlace and @p newerPlace
    void addSame(qsizetype olderPlace, qsizetype newerPlace) {
        DiffParagraph paragraph;
        append(paragraph.pieces, DiffPiece::Kind::Same, m_older.at(olderPlace));
        paragraph.older = static_cast<int>(olderPlace);
        paragraph.newer = static_cast<int>(newerPlace);
        m_diff.paragraphs << paragraph;
    }

    /// Add paragraphs [from, to) of @p texts, deleted or added (@p kind) whole
    void addWhole(DiffPiece::Kind kind, const QStringList& texts, qsizetype from, qsizetype to) {
        for (qsizetype place = from; place < to; ++place) {
            DiffParagraph paragraph;
            append(paragraph.pieces, kind, texts.at(place));
            (kind == DiffPiece::Kind::Deleted ? paragraph.older : paragraph.newer) =
                static_cast<int>(place);
            m_diff.paragraphs << paragraph;
        }
    }

    /// Add the paragraphs between two same ones, older [olderStart, olderEnd) and newer
    /// [newerStart, newerEnd): paired ones word by word, the others whole, deleted before added
    void addChanged(qsizetype olderStart, qsizetype olderEnd, qsizetype newerStart,
                    qsizetype newerEnd) {
        qsizetype i = olderStart;
        qsizetype j = newerStart;
        for (const auto& [olderPlace, newerPlace] :
             pairChanged(m_older.mid(olderStart, olderEnd - olderStart),
                         m_newer.mid(newerStart, newerEnd - newerStart))) {
            addWhole(DiffPiece::Kind::Deleted, m_older, i, olderStart + olderPlace);
            addWhole(DiffPiece::Kind::Added, m_newer, j, newerStart + newerPlace);
            i = olderStart + olderPlace;
            j = newerStart + newerPlace;
            DiffParagraph paragraph;
            paragraph.pieces = diffParagraph(m_older.at(i), m_newer.at(j));
            paragraph.older = static_cast<int>(i);
            paragraph.newer = static_cast<int>(j);
            m_diff.paragraphs << paragraph;
            ++i;
            ++j;
        }
        addWhole(DiffPiece::Kind::Deleted, m_older, i, olderEnd);
        addWhole(DiffPiece::Kind::Added, m_newer, j, newerEnd);
    }

    /// Count the words and the changes, in reading order; a change goes on in the next
    /// paragraph when both are deleted or added whole
    void countChanges() {
        bool inChange = false;
        bool lastWhole = false;
        for (qsizetype p = 0; p < m_diff.paragraphs.size(); ++p) {
            const DiffParagraph& paragraph = m_diff.paragraphs.at(p);
            const bool whole = paragraph.older < 0 || paragraph.newer < 0;
            inChange = inChange && whole && lastWhole;
            lastWhole = whole;
            if (!paragraph.pieces.isEmpty()) {
                inChange = countPieces(p, inChange);
            } else if (whole) {  // an empty paragraph
                if (!inChange) {
                    m_diff.changes.append({.paragraph = static_cast<int>(p), .piece = 0});
                }
                inChange = true;
            }
        }
    }

    /// Count the words and the changes of paragraph @p p, @p inChange when a change goes on
    /// into it
    /// @return Whether a change goes on at its end
    bool countPieces(qsizetype p, bool inChange) {
        const DiffParagraph& paragraph = m_diff.paragraphs.at(p);
        for (qsizetype k = 0; k < paragraph.pieces.size(); ++k) {
            const DiffPiece& piece = paragraph.pieces.at(k);
            if (piece.kind == DiffPiece::Kind::Same) {
                inChange = false;
                continue;
            }
            (piece.kind == DiffPiece::Kind::Deleted ? m_diff.deletedWords : m_diff.addedWords) +=
                tallyWords(piece.text).words;
            if (!inChange) {
                m_diff.changes.append(
                    {.paragraph = static_cast<int>(p), .piece = static_cast<int>(k)});
                inChange = true;
            }
        }
        return inChange;
    }

    QStringList m_older;  ///< The paragraphs of the older text
    QStringList m_newer;  ///< The paragraphs of the newer text
    TextDiff m_diff;      ///< The comparison so far
};

}  // namespace

bool DiffParagraph::isSame() const {
    return std::ranges::all_of(pieces, [](const DiffPiece& piece) {
        return piece.kind == DiffPiece::Kind::Same;
    });
}

TextDiff diffTexts(const QStringList& older, const QStringList& newer) {
    return TextDiffer(older, newer).run();
}

} // namespace kalahari::core
