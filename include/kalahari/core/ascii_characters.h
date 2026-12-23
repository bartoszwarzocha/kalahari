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

/// @brief The first printable character of ASCII, the space
inline constexpr char16_t ASCII_FIRST_PRINTABLE = 0x20;
/// @brief The control after the last printable one, Delete
inline constexpr char16_t ASCII_DELETE = 0x7F;

/// @brief The base of decimal numbers
inline constexpr int DECIMAL_BASE = 10;
/// @brief The base of hexadecimal numbers (codes of characters, colours, ids in files)
inline constexpr int HEXADECIMAL_BASE = 16;

/// @brief Whether @p character is a letter or a digit of ASCII (A–Z, a–z, 0–9)
[[nodiscard]] constexpr bool isAsciiLetterOrNumber(QChar character) noexcept {
    return character.unicode() < ASCII_END && character.isLetterOrNumber();
}

/// @brief Whether @p character is a control character of ASCII (those below the space, and
///        Delete)
[[nodiscard]] constexpr bool isAsciiControl(QChar character) noexcept {
    return character.unicode() < ASCII_FIRST_PRINTABLE || character.unicode() == ASCII_DELETE;
}

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_ASCII_CHARACTERS_H
