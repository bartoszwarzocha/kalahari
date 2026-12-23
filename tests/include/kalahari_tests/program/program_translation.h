// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_translation.h
/// @brief The translation of the program into a language as its file has it, for the tests
///        of the whole program: the contexts of its texts and the texts it translates

#ifndef KALAHARI_TESTS_PROGRAM_PROGRAM_TRANSLATION_H
#define KALAHARI_TESTS_PROGRAM_PROGRAM_TRANSLATION_H

#include <QSet>
#include <QString>

namespace kalahari::test {

/// @brief The translation of the program into a language (translations/kalahari_<language>.ts)
class ProgramTranslation {
public:
    /// @brief The translation into @p language, read once for all the tests
    [[nodiscard]] static const ProgramTranslation& into(const QString& language);

    /// @brief Read the translation into @p language (into() keeps it)
    explicit ProgramTranslation(const QString& language);

    /// @brief The contexts of its texts: the classes of the program, and those of Qt whose
    ///        texts it translates
    [[nodiscard]] const QSet<QString>& contexts() const { return m_contexts; }

    /// @brief Whether @p text, as the writer reads it (without the "&" of an access key), is a
    ///        text of the program in English that the translation gives in other words, and
    ///        no text of the translation (Polish "Data", a date, is English "Data" too)
    [[nodiscard]] bool isEnglish(const QString& text) const {
        return m_english.contains(text) && !m_translated.contains(text);
    }

private:
    /// Text @p english, which the translation gives as @p translated (both without the "&"
    /// of an access key), noted when it gives it in other words
    void noteTranslation(const QString& english, const QString& translated);

    QSet<QString> m_contexts;  ///< The contexts of its texts
    QSet<QString> m_english;     ///< The texts it gives in other words, without access keys
    QSet<QString> m_translated;  ///< Its texts in the language, without access keys
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_PROGRAM_TRANSLATION_H
