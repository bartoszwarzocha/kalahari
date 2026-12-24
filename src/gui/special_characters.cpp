// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file special_characters.cpp
/// @brief The characters of Insert > Special Character...: their groups, their names in the
///        program's language and in English, and finding them by a name or a code

#include "kalahari/gui/special_characters.h"

#include "kalahari/core/ascii_characters.h"

#include <QChar>
#include <QStringList>

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief The context of the names in the translations
constexpr const char* CONTEXT = "kalahari::gui::SpecialCharacters";

/// @brief A character with a name of its own
struct Named {
    char32_t code;
    const char* name;           ///< In English, translated in CONTEXT
    const char* words;          ///< Other words to find it by, in English; none: nullptr
    const char* mark = nullptr; ///< What the window shows for a character that cannot be seen
};

/// @brief A mark of a letter, as a decomposed letter has it after the letter
struct Mark {
    char32_t code;
    const char* name;  ///< "%1 with ogonek": %1 is the letter
};

/// @brief A letter of the Greek alphabet
struct Greek {
    char32_t code;  ///< The small letter
    const char* name;
};

// The names are those of Unicode, shorter where they are long, in sentence case

constexpr auto PUNCTUATION = std::to_array<Named>({
    {.code = 0x2014,  // —
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Em dash"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "dash dialogue")},
    {.code = 0x2013,  // –
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "En dash"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "dash range")},
    {.code = 0x2026,  // …
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ellipsis"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "dots")},
    {.code = 0x201E,  // „
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters",
                               "Low double opening quotation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote")},
    {.code = 0x201D,  // ”
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Double closing quotation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote")},
    {.code = 0x201A,  // ‚
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters",
                               "Low single opening quotation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote")},
    {.code = 0x2019,  // ’
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Apostrophe"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters",
                                "single closing quotation mark")},
    {.code = 0x201C,  // “
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Double opening quotation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote English")},
    {.code = 0x2018,  // ‘
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Single opening quotation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote English")},
    {.code = 0x00AB,  // «
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Opening guillemet"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote French")},
    {.code = 0x00BB,  // »
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Closing guillemet"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote French")},
    {.code = 0x2039,  // ‹
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Single opening guillemet"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote French")},
    {.code = 0x203A,  // ›
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Single closing guillemet"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "quote French")},
    {.code = 0x00B7,  // ·
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Middle dot"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "point")},
    {.code = 0x2022,  // •
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Bullet"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "point list")},
    {.code = 0x00A7,  // §
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Section sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "paragraph law")},
    {.code = 0x00B6,  // ¶
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Pilcrow"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "paragraph mark")},
    {.code = 0x2020,  // †
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Dagger"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "cross obelisk died")},
    {.code = 0x2021,  // ‡
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Double dagger"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "cross")},
    {.code = 0x00B0,  // °
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Degree sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "temperature angle")},
    {.code = 0x2032,  // ′
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Prime"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "minute foot")},
    {.code = 0x2033,  // ″
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Double prime"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "second inch")},
    {.code = 0x2030,  // ‰
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Per mille sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "thousand")},
    {.code = 0x2116,  // №
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Numero sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "number")},
    {.code = 0x00A9,  // ©
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Copyright sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "rights")},
    {.code = 0x00AE,  // ®
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Registered sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "registered trademark")},
    {.code = 0x2122,  // ™
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Trade mark sign"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "trademark")},
    {.code = 0x00A1,  // ¡
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Inverted exclamation mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Spanish")},
    {.code = 0x00BF,  // ¿
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Inverted question mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Spanish question")},
    {.code = 0x203D,  // ‽
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Interrobang"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "question exclamation")},
    {.code = 0x2042,  // ⁂
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Asterism"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "three asterisks scene break")},
    {.code = 0x203B,  // ※
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Reference mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "note")},
});

constexpr auto SPACES = std::to_array<Named>({
    {.code = 0x00A0,  // U+00A0
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "No-break space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "hard nbsp"),
         .mark = "°"},
    {.code = 0x202F,  // U+202F
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Narrow no-break space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "thin hard"),
         .mark = "NNBSP"},
    {.code = 0x2009,  // U+2009
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Thin space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "narrow"),
         .mark = "THSP"},
    {.code = 0x2002,  // U+2002
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "En space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "wide"),
         .mark = "ENSP"},
    {.code = 0x2003,  // U+2003
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Em space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "wide"),
         .mark = "EMSP"},
    {.code = 0x2011,  // ‑
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Non-breaking hyphen"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "hard dash")},
    {.code = 0x00AD,  // U+00AD
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Optional hyphen"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "soft shy hyphenation"),
         .mark = "¬"},
    {.code = 0x2010,  // ‐
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Hyphen"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "dash")},
    {.code = 0x200B,  // U+200B
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Zero width space"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "invisible break"),
         .mark = "ZWSP"},
});

constexpr auto ARROWS = std::to_array<Named>({
    {.code = 0x2190,  // ←
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Leftwards arrow"),
         .words = nullptr},
    {.code = 0x2192,  // →
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Rightwards arrow"),
         .words = nullptr},
    {.code = 0x2191,  // ↑
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Upwards arrow"),
         .words = nullptr},
    {.code = 0x2193,  // ↓
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Downwards arrow"),
         .words = nullptr},
    {.code = 0x2194,  // ↔
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Left right arrow"),
         .words = nullptr},
    {.code = 0x2195,  // ↕
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Up down arrow"),
         .words = nullptr},
    {.code = 0x21D0,  // ⇐
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Leftwards double arrow"),
         .words = nullptr},
    {.code = 0x21D2,  // ⇒
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Rightwards double arrow"),
         .words = nullptr},
    {.code = 0x21D4,  // ⇔
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Left right double arrow"),
         .words = nullptr},
    {.code = 0x2196,  // ↖
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "North west arrow"),
         .words = nullptr},
    {.code = 0x2197,  // ↗
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "North east arrow"),
         .words = nullptr},
    {.code = 0x2198,  // ↘
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "South east arrow"),
         .words = nullptr},
    {.code = 0x2199,  // ↙
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "South west arrow"),
         .words = nullptr},
    {.code = 0x21A9,  // ↩
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Leftwards arrow with hook"),
         .words = nullptr},
    {.code = 0x2794,  // ➔
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Heavy rightwards arrow"),
         .words = nullptr},
});

constexpr auto MATHEMATICS = std::to_array<Named>({
    {.code = 0x00B1,  // ±
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Plus-minus sign"),
         .words = nullptr},
    {.code = 0x00D7,  // ×
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Multiplication sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "times")},
    {.code = 0x00F7,  // ÷
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Division sign"),
         .words = nullptr},
    {.code = 0x2212,  // −
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Minus sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "subtraction")},
    {.code = 0x2248,  // ≈
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Almost equal to"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "about")},
    {.code = 0x2260,  // ≠
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Not equal to"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "unequal")},
    {.code = 0x2264,  // ≤
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Less-than or equal to"),
         .words = nullptr},
    {.code = 0x2265,  // ≥
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Greater-than or equal to"),
         .words = nullptr},
    {.code = 0x221E,  // ∞
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Infinity"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "endless")},
    {.code = 0x221A,  // √
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Square root"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "root")},
    {.code = 0x2211,  // ∑
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Summation"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "sigma")},
    {.code = 0x220F,  // ∏
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Product"),
         .words = nullptr},
    {.code = 0x222B,  // ∫
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Integral"),
         .words = nullptr},
    {.code = 0x2202,  // ∂
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Partial differential"),
         .words = nullptr},
    {.code = 0x2206,  // ∆
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Increment"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "delta")},
    {.code = 0x2207,  // ∇
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Nabla"),
         .words = nullptr},
    {.code = 0x2208,  // ∈
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Element of"),
         .words = nullptr},
    {.code = 0x2209,  // ∉
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Not an element of"),
         .words = nullptr},
    {.code = 0x2229,  // ∩
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Intersection"),
         .words = nullptr},
    {.code = 0x222A,  // ∪
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Union"),
         .words = nullptr},
    {.code = 0x2282,  // ⊂
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Subset of"),
         .words = nullptr},
    {.code = 0x2200,  // ∀
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "For all"),
         .words = nullptr},
    {.code = 0x2203,  // ∃
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "There exists"),
         .words = nullptr},
    {.code = 0x00AC,  // ¬
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Not sign"),
         .words = nullptr},
    {.code = 0x2220,  // ∠
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Angle"),
         .words = nullptr},
    {.code = 0x22A5,  // ⊥
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Perpendicular"),
         .words = nullptr},
    {.code = 0x2225,  // ∥
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Parallel to"),
         .words = nullptr},
});

constexpr auto CURRENCIES = std::to_array<Named>({
    {.code = 0x20AC,  // €
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Euro sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x0024,  // $
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Dollar sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x00A3,  // £
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Pound sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x00A5,  // ¥
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Yen sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x00A2,  // ¢
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Cent sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20BD,  // ₽
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ruble sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20B4,  // ₴
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Hryvnia sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20B9,  // ₹
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Indian rupee sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20A9,  // ₩
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Won sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20AA,  // ₪
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "New shekel sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20BA,  // ₺
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Turkish lira sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20A3,  // ₣
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "French franc sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x20BF,  // ₿
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Bitcoin sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
    {.code = 0x00A4,  // ¤
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Currency sign"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "currency money")},
});

constexpr auto FRACTIONS = std::to_array<Named>({
    {.code = 0x00BD,  // ½
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "One half"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction half")},
    {.code = 0x2153,  // ⅓
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "One third"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x2154,  // ⅔
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Two thirds"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x00BC,  // ¼
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "One quarter"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction quarter")},
    {.code = 0x00BE,  // ¾
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Three quarters"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x2155,  // ⅕
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "One fifth"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x215B,  // ⅛
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "One eighth"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x215C,  // ⅜
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Three eighths"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x215D,  // ⅝
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Five eighths"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
    {.code = 0x215E,  // ⅞
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Seven eighths"),
         .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fraction")},
});

constexpr auto ORNAMENTS = std::to_array<Named>({
    {.code = 0x2766,  // ❦
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Floral heart"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fleuron scene break")},
    {.code = 0x2767,  // ❧
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Rotated floral heart"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fleuron")},
    {.code = 0x2619,  // ☙
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Reversed rotated floral heart"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "fleuron")},
    {.code = 0x2756,  // ❖
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Diamond of four diamonds"),
     .words = nullptr},
    {.code = 0x2731,  // ✱
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Heavy asterisk"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "star")},
    {.code = 0x2605,  // ★
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Black star"),
     .words = nullptr},
    {.code = 0x2606,  // ☆
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "White star"),
     .words = nullptr},
    {.code = 0x2660,  // ♠
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Spade suit"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "card")},
    {.code = 0x2663,  // ♣
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Club suit"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "card")},
    {.code = 0x2665,  // ♥
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Heart suit"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "card heart")},
    {.code = 0x2666,  // ♦
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Diamond suit"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "card")},
    {.code = 0x266A,  // ♪
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Eighth note"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "music")},
    {.code = 0x266B,  // ♫
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Beamed eighth notes"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "music")},
    {.code = 0x2713,  // ✓
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Check mark"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "tick")},
    {.code = 0x2717,  // ✗
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ballot X"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "cross x")},
    {.code = 0x2610,  // ☐
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ballot box"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "check box")},
    {.code = 0x2611,  // ☑
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ballot box with check"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "check box")},
    {.code = 0x271D,  // ✝
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Latin cross"),
     .words = nullptr},
    {.code = 0x263C,  // ☼
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Sun"),
     .words = nullptr},
    {.code = 0x263E,  // ☾
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Moon"),
     .words = nullptr},
    {.code = 0x2709,  // ✉
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Envelope"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "letter mail")},
    {.code = 0x260E,  // ☎
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Telephone"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "phone")},
    {.code = 0x2702,  // ✂
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Scissors"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "cut")},
    {.code = 0x270D,  // ✍
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Writing hand"),
     .words = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "write")},
});

constexpr auto OWN_LETTERS = std::to_array<Named>({
    {.code = 0x00E6,  // æ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ligature ae"),
         .words = nullptr},
    {.code = 0x00C6,  // Æ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ligature AE"),
         .words = nullptr},
    {.code = 0x0153,  // œ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ligature oe"),
         .words = nullptr},
    {.code = 0x0152,  // Œ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Ligature OE"),
         .words = nullptr},
    {.code = 0x00F8,  // ø
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "o with stroke"),
         .words = nullptr},
    {.code = 0x00D8,  // Ø
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "O with stroke"),
         .words = nullptr},
    {.code = 0x0111,  // đ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "d with stroke"),
         .words = nullptr},
    {.code = 0x0110,  // Đ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "D with stroke"),
         .words = nullptr},
    {.code = 0x0142,  // ł
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "l with stroke"),
         .words = nullptr},
    {.code = 0x0141,  // Ł
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "L with stroke"),
         .words = nullptr},
    {.code = 0x00DF,  // ß
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Sharp s (eszett)"),
         .words = nullptr},
    {.code = 0x00FE,  // þ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Thorn"),
         .words = nullptr},
    {.code = 0x00DE,  // Þ
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Thorn (capital letter)"),
         .words = nullptr},
    {.code = 0x00F0,  // ð
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Eth"),
         .words = nullptr},
    {.code = 0x00D0,  // Ð
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Eth (capital letter)"),
         .words = nullptr},
    {.code = 0x0131,  // ı
         .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "Dotless i"),
         .words = nullptr},
});

constexpr auto MARKS = std::to_array<Mark>({
    {.code = 0x0301, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with acute")},
    {.code = 0x0300, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with grave")},
    {.code = 0x0302,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with circumflex")},
    {.code = 0x0308,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with diaeresis")},
    {.code = 0x0303, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with tilde")},
    {.code = 0x030A,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with ring above")},
    {.code = 0x0304,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with macron")},
    {.code = 0x0306, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with breve")},
    {.code = 0x0328,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with ogonek")},
    {.code = 0x0327,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with cedilla")},
    {.code = 0x030C, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with caron")},
    {.code = 0x0307,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with dot above")},
    {.code = 0x030B,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with double acute")},
    {.code = 0x0326,
     .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "%1 with comma below")},
});

constexpr auto GREEK = std::to_array<Greek>({
    {.code = 0x03B1, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "alpha")},  // α
    {.code = 0x03B2, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "beta")},   // β
    {.code = 0x03B3, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "gamma")},  // γ
    {.code = 0x03B4, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "delta")},  // δ
    {.code = 0x03B5, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "epsilon")},  // ε
    {.code = 0x03B6, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "zeta")},    // ζ
    {.code = 0x03B7, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "eta")},     // η
    {.code = 0x03B8, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "theta")},   // θ
    {.code = 0x03B9, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "iota")},    // ι
    {.code = 0x03BA, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "kappa")},   // κ
    {.code = 0x03BB, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "lambda")},  // λ
    {.code = 0x03BC, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "mu")},      // μ
    {.code = 0x03BD, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "nu")},      // ν
    {.code = 0x03BE, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "xi")},      // ξ
    {.code = 0x03BF, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "omicron")},  // ο
    {.code = 0x03C0, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "pi")},     // π
    {.code = 0x03C1, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "rho")},    // ρ
    {.code = 0x03C3, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "sigma")},  // σ
    {.code = 0x03C4, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "tau")},    // τ
    {.code = 0x03C5, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "upsilon")},  // υ
    {.code = 0x03C6, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "phi")},    // φ
    {.code = 0x03C7, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "chi")},    // χ
    {.code = 0x03C8, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "psi")},    // ψ
    {.code = 0x03C9, .name = QT_TRANSLATE_NOOP("kalahari::gui::SpecialCharacters", "omega")},  // ω
});

/// @brief The letters with accents of the European languages written in the Latin alphabet;
///        the window has their capitals after them
constexpr std::array ACCENTED_LETTERS = {
    U'á', U'à', U'â', U'ä', U'ã', U'å', U'ā', U'ă', U'ą', U'æ', U'ç', U'ć', U'č', U'ď',
    U'đ', U'é', U'è', U'ê', U'ë', U'ě', U'ę', U'ė', U'ē', U'ğ', U'í', U'ì', U'î', U'ï',
    U'ī', U'ı', U'ł', U'ľ', U'ĺ', U'ń', U'ň', U'ñ', U'ó', U'ò', U'ô', U'ö', U'õ', U'ő',
    U'ø', U'œ', U'ŕ', U'ř', U'ś', U'š', U'ş', U'ș', U'ß', U'ť', U'ţ', U'ț', U'ú', U'ù',
    U'û', U'ü', U'ů', U'ű', U'ū', U'ý', U'ÿ', U'ź', U'ż', U'ž', U'þ', U'ð'};

/// @brief The superscript digits ⁰ to ⁹ and the subscript ones ₀ to ₉
constexpr std::array SUPERSCRIPTS{U'⁰', U'¹', U'²', U'³', U'⁴', U'⁵', U'⁶', U'⁷', U'⁸', U'⁹'};
constexpr std::array SUBSCRIPTS{U'₀', U'₁', U'₂', U'₃', U'₄', U'₅', U'₆', U'₇', U'₈', U'₉'};

/// @brief A name in the program's language
QString translated(const char* text) {
    return text != nullptr ? QCoreApplication::translate(CONTEXT, text) : QString();
}

/// @brief A text without its case and its accents, for finding: "Półpauza" is "polpauza"
QString folded(const QString& text) {
    const QString decomposed = text.toLower().normalized(QString::NormalizationForm_D);
    QString result;
    result.reserve(decomposed.size());
    for (QChar ch : decomposed) {
        if (ch.isMark()) {
            continue;
        }
        if (ch == u'ł') {
            ch = u'l';  // a letter of its own in Unicode, not l with a mark
        }
        result += ch;
    }
    return result;
}

/// @brief The text with its first letter a capital
QString withCapital(const QString& text) {
    return text.isEmpty() ? text : text.at(0).toUpper() + text.mid(1);
}

/// @brief The character of @p named, found by @p named's words in the program's language and
///        in English
SpecialCharacter namedCharacter(const Named& named) {
    const QString englishWords = QString::fromUtf8(named.words);
    const QString words = translated(named.words);
    return {.code = named.code,
            .name = translated(named.name),
            .englishName = QString::fromUtf8(named.name),
            .words = words == englishWords ? words : words + QLatin1Char(' ') + englishWords,
            .mark = QString::fromUtf8(named.mark),
            .group = QString()};
}

/// @brief The characters of @p list
QList<SpecialCharacter> namedCharacters(std::span<const Named> list) {
    QList<SpecialCharacter> characters;
    characters.reserve(static_cast<qsizetype>(list.size()));
    for (const Named& named : list) {
        characters.append(namedCharacter(named));
    }
    return characters;
}

/// @brief The letter with an accent @p code, found by @p words: named from the letter and its
///        mark, unless it has a name of its own (ł, ø, æ: Unicode does not decompose them);
///        none for a letter of no mark known
std::optional<SpecialCharacter> accentedLetter(char32_t code, const QString& words) {
    if (const auto own = std::ranges::find(OWN_LETTERS, code, &Named::code);
        own != OWN_LETTERS.end()) {
        return SpecialCharacter{.code = code,
                                .name = translated(own->name),
                                .englishName = QString::fromUtf8(own->name),
                                .words = words,
                                .mark = {},
                                .group = {}};
    }
    const QString decomposed =
        QString::fromUcs4(&code, 1).normalized(QString::NormalizationForm_D);
    if (decomposed.size() != 2) {
        return std::nullopt;
    }
    const auto mark = std::ranges::find(MARKS, char32_t{decomposed.at(1).unicode()}, &Mark::code);
    if (mark == MARKS.end()) {
        return std::nullopt;
    }
    const QString letter = decomposed.left(1);
    return SpecialCharacter{.code = code,
                            .name = translated(mark->name).arg(letter),
                            .englishName = QString::fromUtf8(mark->name).arg(letter),
                            .words = words,
                            .mark = {},
                            .group = {}};
}

/// @brief The letters with accents, each followed by its capital, found by @p words
QList<SpecialCharacter> accentedLetters(const QString& words) {
    QList<SpecialCharacter> letters;
    const auto addLetter = [&letters, &words](char32_t code) {
        if (std::optional<SpecialCharacter> letter = accentedLetter(code, words)) {
            letters.append(*std::move(letter));
        }
    };
    for (const char32_t letter : ACCENTED_LETTERS) {
        addLetter(letter);
        const char32_t capital = QChar::toUpper(letter);
        // The capitals of ASCII are not accented letters
        if (capital != letter && capital >= core::ASCII_END) {
            addLetter(capital);
        }
    }
    return letters;
}

/// @brief Whether @p word starts a word of @p searched
bool startsWord(const QString& searched, const QString& word) {
    for (qsizetype at = searched.indexOf(word); at >= 0; at = searched.indexOf(word, at + 1)) {
        if (at == 0 || !searched.at(at - 1).isLetterOrNumber()) {
            return true;
        }
    }
    return false;
}

/// @brief How a character is found by the words of a search
enum class WordsMatch {
    None,      ///< One of the words is not in its names or its other words
    Inside,    ///< Each is in them, one inside a word ("arrow" in "narrow")
    AtStarts,  ///< Each starts a word of them ("arrow": the arrows)
};

/// @brief How the names and the other words @p searched (folded) are found by @p words
WordsMatch matchOf(const QString& searched, const QStringList& words) {
    if (!std::ranges::all_of(words,
                             [&searched](const QString& word) { return searched.contains(word); })) {
        return WordsMatch::None;
    }
    return std::ranges::all_of(words,
                               [&searched](const QString& word) {
                                   return startsWord(searched, word);
                               })
               ? WordsMatch::AtStarts
               : WordsMatch::Inside;
}

}  // namespace

SpecialCharacters::SpecialCharacters() {
    addGroup("punctuation", tr("Punctuation and Typography"));
    addAll(namedCharacters(PUNCTUATION));
    addGroup("spaces", tr("Spaces and Hyphens"));
    addAll(namedCharacters(SPACES));

    // The letters with accents: named from the letter and its mark, unless they have a name
    // of their own (ł, ø, æ: Unicode does not decompose them)
    addGroup("accents", tr("Accented Letters"));
    addAll(accentedLetters(tr("letter accent") + QStringLiteral(" letter accent")));

    addGroup("greek", tr("Greek Alphabet"));
    addGreekLetters();

    addGroup("arrows", tr("Arrows"));
    addAll(namedCharacters(ARROWS));
    addGroup("math", tr("Mathematics"));
    addAll(namedCharacters(MATHEMATICS));
    addGroup("currencies", tr("Currencies"));
    addAll(namedCharacters(CURRENCIES));
    addGroup("fractions", tr("Fractions and Indices"));
    addAll(namedCharacters(FRACTIONS));
    addIndices();
    addGroup("ornaments", tr("Ornaments"));
    addAll(namedCharacters(ORNAMENTS));
}

void SpecialCharacters::addGroup(const char* id, const QString& name) {
    m_groups.append({.id = QString::fromLatin1(id), .name = name, .characters = {}});
}

void SpecialCharacters::addAll(const QList<SpecialCharacter>& characters) {
    for (const SpecialCharacter& character : characters) {
        add(character);
    }
}

void SpecialCharacters::addGreekLetters() {
    const QString greekWords = tr("greek") + QStringLiteral(" greek");
    for (const Greek& greek : GREEK) {
        const QString name = translated(greek.name);
        const QString english = QString::fromUtf8(greek.name);
        add({.code = greek.code,
             .name = tr("%1 (small letter)").arg(name),
             .englishName = QStringLiteral("%1 (small letter)").arg(english),
             .words = greekWords,
             .mark = {},
             .group = {}});
        add({.code = QChar::toUpper(greek.code),
             .name = tr("%1 (capital letter)").arg(withCapital(name)),
             .englishName = QStringLiteral("%1 (capital letter)").arg(withCapital(english)),
             .words = greekWords,
             .mark = {},
             .group = {}});
    }
}

void SpecialCharacters::addIndices() {
    const QString powerWords = tr("power") + QStringLiteral(" power");
    int digit = 0;
    for (const char32_t code : SUPERSCRIPTS) {
        add({.code = code,
             .name = tr("Superscript %1").arg(digit),
             .englishName = QStringLiteral("Superscript %1").arg(digit),
             .words = powerWords,
             .mark = {},
             .group = {}});
        ++digit;
    }
    digit = 0;
    for (const char32_t code : SUBSCRIPTS) {
        add({.code = code,
             .name = tr("Subscript %1").arg(digit),
             .englishName = QStringLiteral("Subscript %1").arg(digit),
             .words = QString(),
             .mark = {},
             .group = {}});
        ++digit;
    }
}

void SpecialCharacters::add(SpecialCharacter character) {
    if (m_groups.isEmpty() || m_characters.contains(character.code)) {
        return;
    }
    character.group = m_groups.last().id;
    m_groups.last().characters.append(character.code);
    m_searchTexts.insert(character.code,
                         folded(character.name + QLatin1Char(' ') + character.englishName +
                                QLatin1Char(' ') + character.words));
    m_characters.insert(character.code, character);
}

SpecialCharacter SpecialCharacters::character(char32_t code) const {
    if (const auto found = m_characters.constFind(code); found != m_characters.constEnd()) {
        return *found;
    }
    //: %1 is the code of a character, as U+2603
    return {.code = code,
            .name = tr("Character %1").arg(codeText(code)),
            .englishName = QStringLiteral("Character %1").arg(codeText(code)),
            .words = {},
            .mark = {},
            .group = {}};
}

QList<char32_t> SpecialCharacters::find(const QString& text) const {
    const QString query = text.trimmed();
    QList<char32_t> found;
    if (query.isEmpty()) {
        return found;
    }

    // The character itself, and the character of a code
    if (const QList<uint> typed = query.toUcs4();
        typed.size() == 1 && m_characters.contains(typed.first())) {
        found.append(typed.first());
    }
    if (const std::optional<char32_t> code = codeOf(query); code && !found.contains(*code)) {
        found.append(*code);
    }
    findByWords(folded(query).split(QLatin1Char(' '), Qt::SkipEmptyParts), found);
    return found;
}

void SpecialCharacters::findByWords(const QStringList& words, QList<char32_t>& found) const {
    // Every word in the names or the other words: first the characters where each starts a
    // word of them ("arrow": the arrows), then those where one is inside a word ("narrow")
    QList<char32_t> inside;
    for (const SpecialCharacterGroup& group : m_groups) {
        for (const char32_t code : group.characters) {
            if (found.contains(code)) {
                continue;
            }
            const WordsMatch match = matchOf(m_searchTexts[code], words);
            if (match == WordsMatch::AtStarts) {
                found.append(code);
            } else if (match == WordsMatch::Inside) {
                inside.append(code);
            }
        }
    }
    found.append(inside);
}

QString SpecialCharacters::codeText(char32_t code) {
    return QStringLiteral("U+%1")
        .arg(static_cast<uint>(code), CODE_DIGITS, core::HEXADECIMAL_BASE, QLatin1Char('0'))
        .toUpper();
}

std::optional<char32_t> SpecialCharacters::codeOf(const QString& text) {
    QString digits = text.trimmed();
    const bool prefixed = digits.startsWith(QStringLiteral("U+"), Qt::CaseInsensitive) ||
                          digits.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive);
    if (prefixed) {
        digits = digits.mid(2);
    }
    const auto isDecimal = [](QChar ch) { return ch >= u'0' && ch <= u'9'; };
    const auto isHexadecimal = [&isDecimal](QChar ch) {
        return isDecimal(ch) || (ch.toLower() >= u'a' && ch.toLower() <= u'f');
    };
    if (digits.isEmpty() || digits.size() > MAX_CODE_DIGITS ||
        !std::ranges::all_of(digits, isHexadecimal)) {
        return std::nullopt;
    }
    // Without "U+": four digits or more, one of them decimal; a shorter number, or a word of
    // the letters a to f ("face"), is more likely a part of a name
    if (!prefixed && (digits.size() < CODE_DIGITS || std::ranges::none_of(digits, isDecimal))) {
        return std::nullopt;
    }
    const uint code = digits.toUInt(nullptr, core::HEXADECIMAL_BASE);
    if (code > QChar::LastValidCodePoint) {
        return std::nullopt;
    }
    switch (QChar::category(code)) {
        case QChar::Other_Surrogate:
        case QChar::Other_NotAssigned:
        case QChar::Other_Control:
            return std::nullopt;
        default:
            return code;
    }
}

} // namespace kalahari::gui
