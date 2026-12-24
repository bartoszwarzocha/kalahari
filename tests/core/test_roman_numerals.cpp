// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_roman_numerals.cpp
/// @brief Numbers written in Roman numerals, from the largest numerals down, and read back
/// only as they are written

#include <kalahari/core/roman_numerals.h>

#include <catch2/catch_test_macros.hpp>

#include <QString>

using kalahari::core::LARGEST_ROMAN_NUMBER;
using kalahari::core::romanNumberOf;
using kalahari::core::romanNumeral;

namespace {

/// The largest number the tests read
constexpr int LARGEST = 32767;

}  // namespace

TEST_CASE("Roman numerals: a number is written from the largest numerals down, in capitals",
          "[core][roman_numerals]") {
    CHECK(romanNumeral(1) == QStringLiteral("I"));
    CHECK(romanNumeral(4) == QStringLiteral("IV"));
    CHECK(romanNumeral(9) == QStringLiteral("IX"));
    CHECK(romanNumeral(14) == QStringLiteral("XIV"));
    CHECK(romanNumeral(1990) == QStringLiteral("MCMXC"));
    CHECK(romanNumeral(LARGEST_ROMAN_NUMBER) == QStringLiteral("MMMCMXCIX"));
    // Above it, one M for each thousand
    CHECK(romanNumeral(4000) == QStringLiteral("MMMM"));
    // Nothing for 0 and below
    CHECK(romanNumeral(0).isEmpty());
    CHECK(romanNumeral(-3).isEmpty());
}

TEST_CASE("Roman numerals: a number is read back in capitals or small letters",
          "[core][roman_numerals]") {
    CHECK(romanNumberOf(u"XIV", LARGEST) == 14);
    CHECK(romanNumberOf(u"xiv", LARGEST) == 14);
    CHECK(romanNumberOf(u"mcmxc", LARGEST) == 1990);
    CHECK(romanNumberOf(u"MMMM", LARGEST) == 4000);
    CHECK(romanNumberOf(u"i", LARGEST) == 1);
}

TEST_CASE("Roman numerals: only a number as it is written is read", "[core][roman_numerals]") {
    // Written otherwise than the numerals write it
    CHECK_FALSE(romanNumberOf(u"iiii", LARGEST).has_value());
    CHECK_FALSE(romanNumberOf(u"vx", LARGEST).has_value());
    CHECK_FALSE(romanNumberOf(u"ic", LARGEST).has_value());
    // Not Roman numerals
    CHECK_FALSE(romanNumberOf(QString(), LARGEST).has_value());
    CHECK_FALSE(romanNumberOf(u"xiv.", LARGEST).has_value());
    CHECK_FALSE(romanNumberOf(u"abc", LARGEST).has_value());
}

TEST_CASE("Roman numerals: a number above the largest is not read", "[core][roman_numerals]") {
    CHECK(romanNumberOf(u"MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMDCCLXVII", LARGEST) == LARGEST);
    CHECK_FALSE(romanNumberOf(u"MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMDCCLXVIII", LARGEST).has_value());
    CHECK(romanNumberOf(u"x", 10) == 10);
    CHECK_FALSE(romanNumberOf(u"xi", 10).has_value());
    // A very long text stops at the largest and is not read
    CHECK_FALSE(romanNumberOf(QString(100000, QLatin1Char('m')), LARGEST).has_value());
}
