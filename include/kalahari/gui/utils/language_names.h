// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file language_names.h
/// @brief The names of languages in the language of the user interface

#ifndef KALAHARI_GUI_UTILS_LANGUAGE_NAMES_H
#define KALAHARI_GUI_UTILS_LANGUAGE_NAMES_H

#include <QString>
#include <QStringList>

namespace kalahari::gui::utils {

/// @brief The name of a language in the language of the user interface
///
/// For the languages of the books and of the spelling dictionaries: the name as written in
/// a sentence of the program's language (French; in the Polish interface "francuski"). A
/// language the program has no name for gets its name in that language, as Qt knows it,
/// else its code as given.
/// @param language A language (fr) or a language with its country or variant (fr_FR, en-GB,
///        ca-valencia), in any case
QString languageName(const QString& language);

/// @brief The languages a book can be written in, as the windows of a new book and of a new
/// volume and the properties of the book offer them: their codes (en, pl...), in their order;
/// languageName() names them
[[nodiscard]] QStringList bookLanguages();

}  // namespace kalahari::gui::utils

#endif  // KALAHARI_GUI_UTILS_LANGUAGE_NAMES_H
