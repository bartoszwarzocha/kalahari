// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file untranslated_texts.h
/// @brief The texts that the program, in a language other than English, asks to translate
///        and that its translation does not translate: they show in English

#ifndef KALAHARI_TESTS_PROGRAM_UNTRANSLATED_TEXTS_H
#define KALAHARI_TESTS_PROGRAM_UNTRANSLATED_TEXTS_H

#include "kalahari_tests/program/findings.h"

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QTranslator>

#include <mutex>

namespace kalahari::test {

/// @brief The texts of the program that its translation into @p language does not translate,
///        noted while the object lives
///
/// A translator installed before the translation of the program: Qt asks the translators from
/// the last installed and stops at the first that translates, so this one is asked only for
/// the texts nothing translates. It notes those of the program and translates none: the
/// program shows them as without it. The texts of the program are those of its own classes:
/// the contexts of its translation (ProgramTranslation) and its namespace (kalahari::), not
/// the classes of Qt among them, whose texts Qt asks for also when it does not show them (the
/// names of all the keys, as it reads a shortcut).
class UntranslatedTexts : public QTranslator {
public:
    /// @brief Installed, for the translation of the program into @p language
    explicit UntranslatedTexts(const QString& language);
    ~UntranslatedTexts() override;
    Q_DISABLE_COPY_MOVE(UntranslatedTexts)

    [[nodiscard]] QString translate(const char* context, const char* sourceText,
                                    const char* disambiguation, int n) const override;
    [[nodiscard]] bool isEmpty() const override;

    /// @brief The texts noted, each a finding "not translated": its context as the window,
    ///        the text as the element, the note that tells it from others of the same text
    ///        (its disambiguation) as the detail
    [[nodiscard]] QList<Finding> findings() const;

private:
    QSet<QString> m_contexts;  ///< The contexts of the translation of the program
    mutable std::mutex m_mutex;  ///< Qt may ask for a translation in any thread
    mutable QMap<QString, Finding> m_texts;  ///< The texts noted, by Finding::key()
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_UNTRANSLATED_TEXTS_H
