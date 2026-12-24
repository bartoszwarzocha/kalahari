// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file built_in_book_types.h
/// @brief The book types that come with the program, as the tests find them in its sources

#ifndef KALAHARI_TESTS_TEST_SUPPORT_BUILT_IN_BOOK_TYPES_H
#define KALAHARI_TESTS_TEST_SUPPORT_BUILT_IN_BOOK_TYPES_H

#include <QString>

namespace kalahari::test {

/// @brief The folder of the book types that come with the program: resources/booktypes of the
///        sources, which core::ProjectManager::loadBookTypes() and core::BookTypeRegistry::load()
///        read
[[nodiscard]] QString builtInBookTypes();

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TEST_SUPPORT_BUILT_IN_BOOK_TYPES_H
