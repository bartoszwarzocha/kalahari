// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file built_in_book_types.cpp
/// @brief The book types that come with the program, as the tests find them in its sources

#include "kalahari_tests/test_support/built_in_book_types.h"

namespace kalahari::test {

QString builtInBookTypes() {
    return QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes");
}

}  // namespace kalahari::test
