// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file word_characters.h
/// @brief The characters words are made of: where a word starts and ends (moves of the cursor
///        by words, autocorrect, the names of cards in a text)

#ifndef KALAHARI_CORE_WORD_CHARACTERS_H
#define KALAHARI_CORE_WORD_CHARACTERS_H

#include <QChar>

namespace kalahari::core {

/// @brief Whether @p character is one words are made of: a letter or a digit, or a mark over a
///        letter
[[nodiscard]] inline bool isWordCharacter(QChar character) noexcept {
    return character.isLetterOrNumber() || character.isMark();
}

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_WORD_CHARACTERS_H
