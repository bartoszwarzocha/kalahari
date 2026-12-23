// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_sources.h
/// @brief The code of the program as the tests read it: its files, its code without the
///        comments and the strings, the places where a pattern is used, its classes

#ifndef KALAHARI_TESTS_TEST_SUPPORT_PROGRAM_SOURCES_H
#define KALAHARI_TESTS_TEST_SUPPORT_PROGRAM_SOURCES_H

#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace kalahari::test {

/// @brief The headers and sources of the program (src/ and include/), sorted
[[nodiscard]] QStringList programFiles();

/// @brief The code of @p text without its comments and the contents of its strings and
///        characters, each of their characters a space (the lines stay where they are): a
///        comment that says "in place of QMessageBox" and the name of a translation context
///        are no use of the class
[[nodiscard]] QString codeOnly(const QString& text);

/// @brief The places in the program where @p pattern matches its code, as
///        "src/file.cpp:12: text of the line"
[[nodiscard]] QStringList placesOf(const QRegularExpression& pattern);

/// @brief The classes of the program derived from @p base, directly or through others
[[nodiscard]] QStringList classesDerivedFrom(const QString& base);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TEST_SUPPORT_PROGRAM_SOURCES_H
