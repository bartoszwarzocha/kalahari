// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file access_keys.h
/// @brief The access keys of menu texts, and the choice of a key of its own for each item
///
/// A menu text marks its access key with '&' before the letter ("Save &As..."): on Windows
/// and Linux Alt with the letter chooses the item (the letter is underlined), and "&&"
/// stands for an ampersand. macOS has no access keys and shows the text without the marks.
/// The editor's context menu and the menus of the window share these rules.

#ifndef KALAHARI_CORE_ACCESS_KEYS_H
#define KALAHARI_CORE_ACCESS_KEYS_H

#include <QChar>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace kalahari::core {

/// @brief A menu text as lists and tooltips show it: without its access key
///        ("Save &As..." → "Save As...", "Find && Rep&lace..." → "Find & Replace...")
[[nodiscard]] QString withoutAccessKey(const QString& text);

/// @brief A text shown in a menu as it is, with no access key ("Tom & Jerry" →
///        "Tom && Jerry"), for a name the user gave (a book's, a toolbar's)
[[nodiscard]] QString literalMenuText(const QString& text);

/// @brief The access key of a menu text, in upper case; a null QChar for a text without one
[[nodiscard]] QChar accessKeyOf(const QString& text);

/// @brief The menu text of @p name shown as it is, with access key @p key on its letter: the
///        first letter of a word first; without a key when @p name does not have it
[[nodiscard]] QString withAccessKey(const QString& name, QChar key);

/// @brief The access keys of items of a menu, each its own where it can (upper case)
///
/// Each item keeps the key it @p wanted unless a @p fixed key or an item before it has it.
/// The others take a letter or digit of their names no item has, the first letters of the
/// words first; where none is free, an item that has one of their letters takes another of
/// its own and leaves it that one, and so on along a path (as a maximum matching is found):
/// no item that could have a key of its own is left without one.
/// @param names The texts of the items as the menu shows them, without their marks
/// @param wanted The key each item has (upper case; null, or the list shorter: none)
/// @param fixed The keys that stay: of the menu's other items
/// @return The key of each name; null for one that none is left for
[[nodiscard]] QList<QChar> chosenAccessKeys(const QStringList& names, const QList<QChar>& wanted,
                                            const QSet<QChar>& fixed);

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_ACCESS_KEYS_H
