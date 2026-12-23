// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file typographic_characters.h
/// @brief The characters of typography that the program writes and recognises in texts: the
///        ellipsis, the dashes, the minus sign, the apostrophe and the marks of scene breaks

#ifndef KALAHARI_CORE_TYPOGRAPHIC_CHARACTERS_H
#define KALAHARI_CORE_TYPOGRAPHIC_CHARACTERS_H

#include <QChar>

namespace kalahari::core {

inline constexpr QChar ELLIPSIS = u'…';  ///< The ellipsis, which also ends a sentence
inline constexpr QChar EN_DASH = u'–';   ///< The en dash
inline constexpr QChar EM_DASH = u'—';   ///< The em dash
inline constexpr QChar MINUS_SIGN = u'−';  ///< The minus sign: "Dzień −2"
inline constexpr QChar TYPOGRAPHIC_APOSTROPHE = u'’';  ///< The apostrophe of typography, joining
                                                       ///< a word as the typewriter one (')
inline constexpr QChar ASTERISM = u'⁂';  ///< A scene break of three asterisks in a triangle
inline constexpr QChar FLEURON = u'❦';   ///< A scene break of a flower ornament
inline constexpr QChar BOX_LINE = u'─';  ///< A line of box drawing: three are the scene break of
                                         ///< a short line in plain text

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_TYPOGRAPHIC_CHARACTERS_H
