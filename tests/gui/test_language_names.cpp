// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_language_names.cpp
/// @brief Names of languages in the language of the user interface

#include "kalahari/gui/utils/language_names.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QLocale>
#include <QStringList>
#include <QTranslator>

#include <array>
#include <utility>

using kalahari::gui::utils::bookLanguages;
using kalahari::gui::utils::languageName;

namespace {

/// The Polish names of two languages, as the Polish translation of the program has them
class PolishNames : public QTranslator {
public:
    [[nodiscard]] bool isEmpty() const override { return false; }

    QString translate(const char* context, const char* sourceText, const char* /*disambiguation*/,
                      int /*n*/) const override {
        if (qstrcmp(context, "LanguageNames") != 0) {
            return {};
        }
        if (qstrcmp(sourceText, "French") == 0) {
            return QStringLiteral("francuski");
        }
        if (qstrcmp(sourceText, "Polish") == 0) {
            return QStringLiteral("polski");
        }
        return {};
    }
};

}  // namespace

TEST_CASE("Language names: the language of a code, with its country or without it",
          "[gui][spelling]") {
    CHECK(languageName(QStringLiteral("fr")) == QStringLiteral("French"));
    CHECK(languageName(QStringLiteral("fr_FR")) == QStringLiteral("French"));
    CHECK(languageName(QStringLiteral("en-GB")) == QStringLiteral("English"));
    CHECK(languageName(QStringLiteral(" PT_br ")) == QStringLiteral("Portuguese"));
    CHECK(languageName(QStringLiteral("ca-valencia")) == QStringLiteral("Catalan"));
    CHECK(languageName(QStringLiteral("kmr_Latn")) == QStringLiteral("Kurdish (Kurmanji)"));
    CHECK(languageName(QStringLiteral("nb_NO")) == QStringLiteral("Norwegian"));
    CHECK(languageName(QStringLiteral("nn_NO")) == QStringLiteral("Norwegian Nynorsk"));

    // Every language a book can be in (its Properties) has the name the Properties give it
    const auto bookLanguages = std::to_array<std::pair<const char*, const char*>>(
        {{"en", "English"}, {"pl", "Polish"},  {"de", "German"},     {"fr", "French"},
         {"es", "Spanish"}, {"it", "Italian"}, {"pt", "Portuguese"}, {"ru", "Russian"},
         {"zh", "Chinese"}, {"ja", "Japanese"}});
    for (const auto& [code, name] : bookLanguages) {
        INFO(code);
        CHECK(languageName(QString::fromLatin1(code)) == QString::fromLatin1(name));
    }
}

TEST_CASE("Language names: a language without a name in the program", "[gui][spelling]") {
    // Its name in that language, as Qt knows it
    const QLocale yoruba(QStringLiteral("yo"));
    REQUIRE(yoruba.language() == QLocale::Yoruba);
    CHECK(languageName(QStringLiteral("yo_NG")) == yoruba.nativeLanguageName());

    // Else the code as given
    CHECK(languageName(QStringLiteral("xx_YY")) == QStringLiteral("xx_YY"));
    CHECK(languageName(QStringLiteral(" xx ")) == QStringLiteral("xx"));
    CHECK(languageName(QString()).isEmpty());
}

TEST_CASE("Language names: in the language of the program", "[gui][spelling]") {
    PolishNames polish;
    REQUIRE(QCoreApplication::installTranslator(&polish));
    CHECK(languageName(QStringLiteral("fr_FR")) == QStringLiteral("francuski"));
    CHECK(languageName(QStringLiteral("pl")) == QStringLiteral("polski"));

    // A name the translation does not have stays in English
    CHECK(languageName(QStringLiteral("de")) == QStringLiteral("German"));

    QCoreApplication::removeTranslator(&polish);
    CHECK(languageName(QStringLiteral("fr")) == QStringLiteral("French"));
}

TEST_CASE("Language names: the languages a book can be written in", "[gui][spelling]") {
    const QStringList languages = bookLanguages();
    CHECK(languages == QStringList{QStringLiteral("en"), QStringLiteral("pl"), QStringLiteral("de"),
                                   QStringLiteral("fr"), QStringLiteral("es"), QStringLiteral("it"),
                                   QStringLiteral("pt"), QStringLiteral("ru"), QStringLiteral("zh"),
                                   QStringLiteral("ja")});
    // Each of them has a name of its own, not its code
    for (const QString& language : languages) {
        CAPTURE(language);
        CHECK(languageName(language) != language);
    }
}
