// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file ascii_characters.h
/// @brief The letters and digits of ASCII: the characters every keyboard layout has and every
///        format takes in its names (ids of styles, bookmarks, access keys)

#ifndef KALAHARI_CORE_ASCII_CHARACTERS_H
#define KALAHARI_CORE_ASCII_CHARACTERS_H

#include <QChar>

namespace kalahari::core {

/// @brief The characters below this one are those of ASCII
inline constexpr char16_t ASCII_END = 0x80;

/// @brief Whether @p character is a letter or a digit of ASCII (A–Z, a–z, 0–9)
[[nodiscard]] constexpr bool isAsciiLetterOrNumber(QChar character) noexcept {
    return character.unicode() < ASCII_END && character.isLetterOrNumber();
}

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_ASCII_CHARACTERS_H
