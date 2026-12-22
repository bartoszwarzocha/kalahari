// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_data.h
/// @brief The lists that the tests of the whole program keep in tests/data/program/

#ifndef KALAHARI_TESTS_PROGRAM_TEST_DATA_H
#define KALAHARI_TESTS_PROGRAM_TEST_DATA_H

#include <QList>
#include <QString>
#include <QStringList>

namespace kalahari::test {

/// @brief The rows of the list @p name ("known_defects/windows.txt"): its lines that are
///        not empty and not comments (#), each split at " | " in @p columns columns
[[nodiscard]] QList<QStringList> rowsOf(const QString& name, qsizetype columns);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_TEST_DATA_H
