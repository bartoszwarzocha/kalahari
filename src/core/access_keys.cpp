// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file access_keys.cpp
/// @brief The access keys of menu texts, and the choice of a key of its own for each item

#include "kalahari/core/access_keys.h"

#include "kalahari/core/ascii_characters.h"

#include <QHash>

#include <ranges>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

constexpr QChar MARK = QLatin1Char('&');

/// @brief Whether character @p i of a text starts a word
bool startsWord(const QString& text, qsizetype i) {
    return i == 0 || !text.at(i - 1).isLetterOrNumber();
}

/// @brief The place of the character of @p name that @p key is (upper case), the first letter
///        of a word first: a letter or a digit of ASCII, the keys the keyboard gives with Alt
///        alone (-1: none)
qsizetype keyPlaceOf(const QString& name, QChar key) {
    for (const bool wordStarts : {true, false}) {
        for (qsizetype at = 0; at < name.size(); ++at) {
            const QChar character = name.at(at);
            if (startsWord(name, at) == wordStarts && isAsciiLetterOrNumber(character) &&
                character.toUpper() == key) {
                return at;
            }
        }
    }
    return -1;
}

/// @brief The keys @p name can have (upper case): its letters and digits of ASCII, the first
///        letters of its words first, each once
QList<QChar> keyLettersOf(const QString& name) {
    QList<QChar> letters;
    for (const bool wordStarts : {true, false}) {
        for (qsizetype at = 0; at < name.size(); ++at) {
            const QChar character = name.at(at);
            if (startsWord(name, at) == wordStarts && isAsciiLetterOrNumber(character) &&
                !letters.contains(character.toUpper())) {
                letters.append(character.toUpper());
            }
        }
    }
    return letters;
}

/// @brief The choice of chosenAccessKeys(): the key of each item, and the item with each key
class KeyChoice {
public:
    KeyChoice(const QStringList& names, const QList<QChar>& wanted, QSet<QChar> fixed)
        : m_fixed(std::move(fixed)), m_keys(names.size()) {
        m_letters.reserve(names.size());
        for (const QString& name : names) {
            m_letters.append(keyLettersOf(name));
        }
        // The keys the items have stay theirs; the others of them and the items without one
        // find another
        QList<qsizetype> moving;
        for (qsizetype index = 0; index < names.size(); ++index) {
            const QChar key = index < wanted.size() ? wanted.at(index) : QChar();
            if (key.isNull() || m_fixed.contains(key) || m_holders.contains(key)) {
                moving.append(index);
            } else {
                take(index, key);
            }
        }
        for (const qsizetype index : std::as_const(moving)) {
            place(index);
        }
    }

    /// @brief The key of each item; null for one without
    [[nodiscard]] const QList<QChar>& keys() const { return m_keys; }

private:
    /// @brief An item on the way of a search for a free key (place()): the next of its
    ///        letters to ask for, and the one it waits to have
    struct Step {
        qsizetype index = 0;  ///< The item
        qsizetype next = 0;   ///< Its letter to ask for next
        QChar letter;         ///< The letter whose holder is to move
    };

    /// @brief Give item @p index a key no other item has, moving the items that have the
    ///        letters it can have to others of theirs, each letter asked for once
    ///
    /// Each item on the way takes a free letter of its own when it has one; else the holder
    /// of one of its letters goes on the way, to move to another letter. When one moves,
    /// each item before it takes the letter the next one left.
    void place(qsizetype index) {
        QSet<QChar> tried;
        std::vector<Step> way{{.index = index, .next = 0, .letter = QChar()}};
        while (!way.empty()) {
            if (way.back().next == 0) {
                if (const QChar free = freeLetterOf(way.back().index); !free.isNull()) {
                    take(way.back().index, free);
                    way.pop_back();
                    for (const Step& step : std::views::reverse(way)) {
                        take(step.index, step.letter);
                    }
                    return;
                }
            }
            if (const qsizetype holder = nextHolder(way.back(), tried); holder >= 0) {
                way.push_back({.index = holder, .next = 0, .letter = QChar()});
            } else {
                way.pop_back();  // it cannot move: the item before it asks for its next letter
            }
        }
    }

    /// @brief A letter of item @p index no fixed key and no item has (null: none)
    [[nodiscard]] QChar freeLetterOf(qsizetype index) const {
        for (const QChar letter : m_letters.at(index)) {
            if (!m_fixed.contains(letter) && !m_holders.contains(letter)) {
                return letter;
            }
        }
        return {};
    }

    /// @brief The holder of the next letter of an item on the way not asked for yet
    ///        (@p tried), which the item waits to have (-1: none left)
    [[nodiscard]] qsizetype nextHolder(Step& step, QSet<QChar>& tried) const {
        const QList<QChar>& letters = m_letters.at(step.index);
        while (step.next < letters.size()) {
            const QChar letter = letters.at(step.next++);
            if (m_fixed.contains(letter) || tried.contains(letter)) {
                continue;
            }
            tried.insert(letter);
            const qsizetype holder = m_holders.value(letter, -1);
            if (holder != step.index && holder >= 0) {
                step.letter = letter;
                return holder;
            }
        }
        return -1;
    }

    /// @brief Item @p index has @p letter as its key from now on
    void take(qsizetype index, QChar letter) {
        QChar& key = m_keys[index];
        if (!key.isNull() && m_holders.value(key, -1) == index) {
            m_holders.remove(key);
        }
        key = letter;
        m_holders.insert(letter, index);
    }

    QSet<QChar> m_fixed;
    QList<QList<QChar>> m_letters;      ///< keyLettersOf() each name
    QList<QChar> m_keys;
    QHash<QChar, qsizetype> m_holders;  ///< The item with each key
};

}  // namespace

QString withoutAccessKey(const QString& text) {
    QString plain;
    plain.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != MARK) {
            plain += text.at(i);
        } else if (i + 1 < text.size() && text.at(i + 1) == MARK) {
            plain += MARK;
            ++i;
        }
    }
    return plain;
}

QString literalMenuText(const QString& text) {
    return QString(text).replace(MARK, QStringLiteral("&&"));
}

QChar accessKeyOf(const QString& text) {
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) != MARK) {
            continue;
        }
        if (text.at(i + 1) == MARK) {
            ++i;  // an ampersand
            continue;
        }
        return text.at(i + 1).toUpper();
    }
    return {};
}

QString withAccessKey(const QString& name, QChar key) {
    const qsizetype place = keyPlaceOf(name, key);
    if (place < 0) {
        return literalMenuText(name);
    }
    return literalMenuText(name.left(place)) + MARK + literalMenuText(name.mid(place));
}

QList<QChar> chosenAccessKeys(const QStringList& names, const QList<QChar>& wanted,
                              const QSet<QChar>& fixed) {
    return KeyChoice(names, wanted, fixed).keys();
}

}  // namespace kalahari::core
