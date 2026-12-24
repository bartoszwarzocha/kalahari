// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_editor_types.cpp
/// @brief Unit tests for editor basic types (OpenSpec #00042)

#include <kalahari/editor/editor_types.h>

#include <catch2/catch_test_macros.hpp>

namespace kalahari::editor {

// =============================================================================
// CursorPosition Tests
// =============================================================================

TEST_CASE("CursorPosition comparison operators", "[editor][cursor]") {
    SECTION("Equality") {
        CursorPosition a{.paragraph = 0, .offset = 0};
        CursorPosition b{.paragraph = 0, .offset = 0};
        CursorPosition c{.paragraph = 1, .offset = 0};
        CursorPosition d{.paragraph = 0, .offset = 1};

        REQUIRE(a == b);
        REQUIRE_FALSE(a == c);
        REQUIRE_FALSE(a == d);
        REQUIRE(a != c);
        REQUIRE(a != d);
    }

    SECTION("Less than - same paragraph") {
        CursorPosition a{.paragraph = 0, .offset = 5};
        CursorPosition b{.paragraph = 0, .offset = 10};

        REQUIRE(a < b);
        REQUIRE_FALSE(b < a);
        REQUIRE_FALSE(a < a);
    }

    SECTION("Less than - different paragraphs") {
        CursorPosition a{.paragraph = 0, .offset = 100};  // End of paragraph 0
        CursorPosition b{.paragraph = 1, .offset = 0};    // Start of paragraph 1

        REQUIRE(a < b);
        REQUIRE_FALSE(b < a);
    }

    SECTION("Less than or equal") {
        CursorPosition a{.paragraph = 0, .offset = 5};
        CursorPosition b{.paragraph = 0, .offset = 5};
        CursorPosition c{.paragraph = 0, .offset = 10};

        REQUIRE(a <= b);
        REQUIRE(a <= c);
        REQUIRE_FALSE(c <= a);
    }

    SECTION("Greater than") {
        CursorPosition a{.paragraph = 1, .offset = 5};
        CursorPosition b{.paragraph = 0, .offset = 100};

        REQUIRE(a > b);
        REQUIRE_FALSE(b > a);
    }

    SECTION("Greater than or equal") {
        CursorPosition a{.paragraph = 1, .offset = 5};
        CursorPosition b{.paragraph = 1, .offset = 5};
        CursorPosition c{.paragraph = 0, .offset = 100};

        REQUIRE(a >= b);
        REQUIRE(a >= c);
        REQUIRE_FALSE(c >= a);
    }
}

// =============================================================================
// SelectionRange Tests
// =============================================================================

TEST_CASE("SelectionRange operations", "[editor][selection]") {
    SECTION("isEmpty - empty selection") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 5},
                                   .end = {.paragraph = 0, .offset = 5}};
        REQUIRE(range.isEmpty());
    }

    SECTION("isEmpty - non-empty selection") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 5},
                                   .end = {.paragraph = 0, .offset = 10}};
        REQUIRE_FALSE(range.isEmpty());
    }

    SECTION("isMultiParagraph - single paragraph") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 0},
                                   .end = {.paragraph = 0, .offset = 100}};
        REQUIRE_FALSE(range.isMultiParagraph());
    }

    SECTION("isMultiParagraph - multiple paragraphs") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 50},
                                   .end = {.paragraph = 2, .offset = 10}};
        REQUIRE(range.isMultiParagraph());
    }

    SECTION("normalized - already normalized") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 5},
                                   .end = {.paragraph = 0, .offset = 10}};
        const SelectionRange norm = range.normalized();

        REQUIRE(norm.start.offset == 5);
        REQUIRE(norm.end.offset == 10);
    }

    SECTION("normalized - reversed selection") {
        const SelectionRange range{.start = {.paragraph = 0, .offset = 10},
                                   .end = {.paragraph = 0, .offset = 5}};
        const SelectionRange norm = range.normalized();

        REQUIRE(norm.start.offset == 5);
        REQUIRE(norm.end.offset == 10);
    }

    SECTION("normalized - reversed multi-paragraph") {
        const SelectionRange range{.start = {.paragraph = 2, .offset = 10},
                                   .end = {.paragraph = 0, .offset = 50}};
        const SelectionRange norm = range.normalized();

        REQUIRE(norm.start.paragraph == 0);
        REQUIRE(norm.start.offset == 50);
        REQUIRE(norm.end.paragraph == 2);
        REQUIRE(norm.end.offset == 10);
    }
}

}  // namespace kalahari::editor
