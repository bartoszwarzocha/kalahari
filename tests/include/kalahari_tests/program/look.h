// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file look.h
/// @brief The looks of the program that the writer chooses: its theme and its language

#ifndef KALAHARI_TESTS_PROGRAM_LOOK_H
#define KALAHARI_TESTS_PROGRAM_LOOK_H

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/polish.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/untranslated_texts.h"

#include <QList>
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
    /// @brief Start the program in @p look
    explicit StartedLook(const Look& look);
    /// @brief The theme and the language as before
    ~StartedLook();
    StartedLook(const StartedLook&) = delete;
    StartedLook& operator=(const StartedLook&) = delete;
    StartedLook(StartedLook&&) = delete;
    StartedLook& operator=(StartedLook&&) = delete;

    /// @brief The texts of the program its translation did not translate until now, each a
    ///        finding "not translated" (UntranslatedTexts); none in English
    [[nodiscard]] QList<Finding> untranslatedTexts() const;

private:
    std::string m_theme;            ///< The theme before, back at the end
    /// The theme and the language in the settings, as the program has them after the restart
    ChangedSetting<std::string> m_themeSetting;
    ChangedSetting<std::string> m_languageSetting;
    /// The texts the translation of the program does not translate, asked after it
    std::optional<UntranslatedTexts> m_untranslated;
    std::optional<Polish> m_polish;  ///< The translation of the program into Polish
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_LOOK_H
