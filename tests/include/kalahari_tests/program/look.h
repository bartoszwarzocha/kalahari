// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file look.h
/// @brief The looks of the program that the writer chooses: its theme and its language

#ifndef KALAHARI_TESTS_PROGRAM_LOOK_H
#define KALAHARI_TESTS_PROGRAM_LOOK_H

#include "kalahari_tests/polish.h"

#include <QString>

#include <optional>
#include <string>

namespace kalahari::test {

/// @brief A look of the program: a theme of resources/themes and a language of the program
struct Look {
    const char* theme;     ///< "Light" or "Dark"
    const char* language;  ///< "en" or "pl"

    /// @brief "Light, en"
    [[nodiscard]] QString name() const;
};

/// @brief The program in @p look from its start, as the writer has it after a restart with
///        that theme and language, until the test ends
class StartedLook {
public:
    explicit StartedLook(const Look& look);
    ~StartedLook();
    StartedLook(const StartedLook&) = delete;
    StartedLook& operator=(const StartedLook&) = delete;
    StartedLook(StartedLook&&) = delete;
    StartedLook& operator=(StartedLook&&) = delete;

private:
    std::string m_theme;            ///< The theme before, back at the end
    std::optional<Polish> m_polish;  ///< The translation of the program into Polish
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_LOOK_H
