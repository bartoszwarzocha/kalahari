// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file roman_numerals.h
/// @brief Numbers written in Roman numerals, and read back
///
/// The numerals are written from the largest down, with the six pairs that subtract (CM, CD,
/// XC, XL, IX, IV): 14 is "XIV", 1990 "MCMXC". The titles of the elements of a book and the
/// numbers of lists, footnotes and fields write their Roman numbers here.

#ifndef KALAHARI_CORE_ROMAN_NUMERALS_H
#define KALAHARI_CORE_ROMAN_NUMERALS_H

#include <QString>
#include <QStringView>

#include <optional>

namespace kalahari::core {

/// @brief The largest number Roman numerals write without a bar over them: MMMCMXCIX
inline constexpr int LARGEST_ROMAN_NUMBER = 3999;

/// @brief @p number in Roman numerals, in capitals: 14 is "XIV", 4000 "MMMM"; empty for 0 and
///        below
[[nodiscard]] QString romanNumeral(int number);

/// @brief The number @p text writes in Roman numerals, in capitals or small letters, read from
///        the largest numerals down; none when @p text is not a number as romanNumeral()
///        writes it ("iiii", "vx", an empty text) or is above @p largest
[[nodiscard]] std::optional<int> romanNumberOf(QStringView text, int largest);

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_ROMAN_NUMERALS_H
