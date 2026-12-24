// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file roman_numerals.cpp
/// @brief Numbers written in Roman numerals, and read back

#include "kalahari/core/roman_numerals.h"

#include <QLatin1String>

#include <array>

namespace kalahari::core {

namespace {

/// A Roman numeral and its value
struct RomanNumeral {
    int value;
    QLatin1String letters;
};

/// The numerals from the largest down
constexpr std::array<RomanNumeral, 13> NUMERALS{{
    {.value = 1000, .letters = QLatin1String("M")},
    {.value = 900, .letters = QLatin1String("CM")},
    {.value = 500, .letters = QLatin1String("D")},
    {.value = 400, .letters = QLatin1String("CD")},
    {.value = 100, .letters = QLatin1String("C")},
    {.value = 90, .letters = QLatin1String("XC")},
    {.value = 50, .letters = QLatin1String("L")},
    {.value = 40, .letters = QLatin1String("XL")},
    {.value = 10, .letters = QLatin1String("X")},
    {.value = 9, .letters = QLatin1String("IX")},
    {.value = 5, .letters = QLatin1String("V")},
    {.value = 4, .letters = QLatin1String("IV")},
    {.value = 1, .letters = QLatin1String("I")},
}};

}  // namespace

QString romanNumeral(int number) {
    QString text;
    for (const RomanNumeral& numeral : NUMERALS) {
        while (number >= numeral.value) {
            text += numeral.letters;
            number -= numeral.value;
        }
    }
    return text;
}

std::optional<int> romanNumberOf(QStringView text, int largest) {
    int value = 0;
    qsizetype at = 0;
    for (const RomanNumeral& numeral : NUMERALS) {
        // Never above the largest: a longer text has letters left over
        while (value <= largest - numeral.value &&
               text.sliced(at).startsWith(numeral.letters, Qt::CaseInsensitive)) {
            value += numeral.value;
            at += numeral.letters.size();
        }
    }
    if (at != text.size() || value < 1 ||
        romanNumeral(value).compare(text, Qt::CaseInsensitive) != 0) {
        return std::nullopt;
    }
    return value;
}

}  // namespace kalahari::core
