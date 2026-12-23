// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file language_names.cpp
/// @brief The names of languages in the language of the user interface

#include "kalahari/gui/utils/language_names.h"

#include <QCoreApplication>
#include <QLatin1String>
#include <QLocale>

#include <algorithm>
#include <iterator>

namespace kalahari::gui::utils {

namespace {

/// @brief The translation context of the names
constexpr const char* CONTEXT = "LanguageNames";

/// @brief A language the program has a name for
struct Language {
    const char* code;  ///< Its ISO 639 code, in lower case
    const char* name;  ///< Its name in English, translated in the context of the names
};

/// @brief The languages of the books (the Properties panel) and of the spelling
///        dictionaries of LibreOffice and of the systems, by their codes
constexpr Language LANGUAGES[] = {
    {.code = "af", .name = QT_TRANSLATE_NOOP("LanguageNames", "Afrikaans")},
    {.code = "an", .name = QT_TRANSLATE_NOOP("LanguageNames", "Aragonese")},
    {.code = "ar", .name = QT_TRANSLATE_NOOP("LanguageNames", "Arabic")},
    {.code = "be", .name = QT_TRANSLATE_NOOP("LanguageNames", "Belarusian")},
    {.code = "bg", .name = QT_TRANSLATE_NOOP("LanguageNames", "Bulgarian")},
    {.code = "bn", .name = QT_TRANSLATE_NOOP("LanguageNames", "Bengali")},
    {.code = "bo", .name = QT_TRANSLATE_NOOP("LanguageNames", "Tibetan")},
    {.code = "br", .name = QT_TRANSLATE_NOOP("LanguageNames", "Breton")},
    {.code = "bs", .name = QT_TRANSLATE_NOOP("LanguageNames", "Bosnian")},
    {.code = "ca", .name = QT_TRANSLATE_NOOP("LanguageNames", "Catalan")},
    {.code = "ckb", .name = QT_TRANSLATE_NOOP("LanguageNames", "Kurdish (Sorani)")},
    {.code = "cs", .name = QT_TRANSLATE_NOOP("LanguageNames", "Czech")},
    {.code = "cy", .name = QT_TRANSLATE_NOOP("LanguageNames", "Welsh")},
    {.code = "da", .name = QT_TRANSLATE_NOOP("LanguageNames", "Danish")},
    {.code = "de", .name = QT_TRANSLATE_NOOP("LanguageNames", "German")},
    {.code = "el", .name = QT_TRANSLATE_NOOP("LanguageNames", "Greek")},
    {.code = "en", .name = QT_TRANSLATE_NOOP("LanguageNames", "English")},
    {.code = "eo", .name = QT_TRANSLATE_NOOP("LanguageNames", "Esperanto")},
    {.code = "es", .name = QT_TRANSLATE_NOOP("LanguageNames", "Spanish")},
    {.code = "et", .name = QT_TRANSLATE_NOOP("LanguageNames", "Estonian")},
    {.code = "eu", .name = QT_TRANSLATE_NOOP("LanguageNames", "Basque")},
    {.code = "fa", .name = QT_TRANSLATE_NOOP("LanguageNames", "Persian")},
    {.code = "fi", .name = QT_TRANSLATE_NOOP("LanguageNames", "Finnish")},
    {.code = "fo", .name = QT_TRANSLATE_NOOP("LanguageNames", "Faroese")},
    {.code = "fr", .name = QT_TRANSLATE_NOOP("LanguageNames", "French")},
    {.code = "fy", .name = QT_TRANSLATE_NOOP("LanguageNames", "Western Frisian")},
    {.code = "ga", .name = QT_TRANSLATE_NOOP("LanguageNames", "Irish")},
    {.code = "gd", .name = QT_TRANSLATE_NOOP("LanguageNames", "Scottish Gaelic")},
    {.code = "gl", .name = QT_TRANSLATE_NOOP("LanguageNames", "Galician")},
    {.code = "gu", .name = QT_TRANSLATE_NOOP("LanguageNames", "Gujarati")},
    {.code = "gug", .name = QT_TRANSLATE_NOOP("LanguageNames", "Guarani")},
    {.code = "he", .name = QT_TRANSLATE_NOOP("LanguageNames", "Hebrew")},
    {.code = "hi", .name = QT_TRANSLATE_NOOP("LanguageNames", "Hindi")},
    {.code = "hr", .name = QT_TRANSLATE_NOOP("LanguageNames", "Croatian")},
    {.code = "hu", .name = QT_TRANSLATE_NOOP("LanguageNames", "Hungarian")},
    {.code = "hy", .name = QT_TRANSLATE_NOOP("LanguageNames", "Armenian")},
    {.code = "id", .name = QT_TRANSLATE_NOOP("LanguageNames", "Indonesian")},
    {.code = "is", .name = QT_TRANSLATE_NOOP("LanguageNames", "Icelandic")},
    {.code = "it", .name = QT_TRANSLATE_NOOP("LanguageNames", "Italian")},
    {.code = "ja", .name = QT_TRANSLATE_NOOP("LanguageNames", "Japanese")},
    {.code = "ka", .name = QT_TRANSLATE_NOOP("LanguageNames", "Georgian")},
    {.code = "kk", .name = QT_TRANSLATE_NOOP("LanguageNames", "Kazakh")},
    {.code = "km", .name = QT_TRANSLATE_NOOP("LanguageNames", "Khmer")},
    {.code = "kmr", .name = QT_TRANSLATE_NOOP("LanguageNames", "Kurdish (Kurmanji)")},
    {.code = "ko", .name = QT_TRANSLATE_NOOP("LanguageNames", "Korean")},
    {.code = "ku", .name = QT_TRANSLATE_NOOP("LanguageNames", "Kurdish")},
    {.code = "la", .name = QT_TRANSLATE_NOOP("LanguageNames", "Latin")},
    {.code = "lb", .name = QT_TRANSLATE_NOOP("LanguageNames", "Luxembourgish")},
    {.code = "lo", .name = QT_TRANSLATE_NOOP("LanguageNames", "Lao")},
    {.code = "lt", .name = QT_TRANSLATE_NOOP("LanguageNames", "Lithuanian")},
    {.code = "lv", .name = QT_TRANSLATE_NOOP("LanguageNames", "Latvian")},
    {.code = "mk", .name = QT_TRANSLATE_NOOP("LanguageNames", "Macedonian")},
    {.code = "mn", .name = QT_TRANSLATE_NOOP("LanguageNames", "Mongolian")},
    {.code = "ms", .name = QT_TRANSLATE_NOOP("LanguageNames", "Malay")},
    {.code = "mt", .name = QT_TRANSLATE_NOOP("LanguageNames", "Maltese")},
    {.code = "nb", .name = QT_TRANSLATE_NOOP("LanguageNames", "Norwegian")},
    {.code = "ne", .name = QT_TRANSLATE_NOOP("LanguageNames", "Nepali")},
    {.code = "nl", .name = QT_TRANSLATE_NOOP("LanguageNames", "Dutch")},
    {.code = "nn", .name = QT_TRANSLATE_NOOP("LanguageNames", "Norwegian Nynorsk")},
    {.code = "no", .name = QT_TRANSLATE_NOOP("LanguageNames", "Norwegian")},
    {.code = "oc", .name = QT_TRANSLATE_NOOP("LanguageNames", "Occitan")},
    {.code = "pl", .name = QT_TRANSLATE_NOOP("LanguageNames", "Polish")},
    {.code = "pt", .name = QT_TRANSLATE_NOOP("LanguageNames", "Portuguese")},
    {.code = "ro", .name = QT_TRANSLATE_NOOP("LanguageNames", "Romanian")},
    {.code = "ru", .name = QT_TRANSLATE_NOOP("LanguageNames", "Russian")},
    {.code = "si", .name = QT_TRANSLATE_NOOP("LanguageNames", "Sinhala")},
    {.code = "sk", .name = QT_TRANSLATE_NOOP("LanguageNames", "Slovak")},
    {.code = "sl", .name = QT_TRANSLATE_NOOP("LanguageNames", "Slovenian")},
    {.code = "sq", .name = QT_TRANSLATE_NOOP("LanguageNames", "Albanian")},
    {.code = "sr", .name = QT_TRANSLATE_NOOP("LanguageNames", "Serbian")},
    {.code = "sv", .name = QT_TRANSLATE_NOOP("LanguageNames", "Swedish")},
    {.code = "sw", .name = QT_TRANSLATE_NOOP("LanguageNames", "Swahili")},
    {.code = "ta", .name = QT_TRANSLATE_NOOP("LanguageNames", "Tamil")},
    {.code = "te", .name = QT_TRANSLATE_NOOP("LanguageNames", "Telugu")},
    {.code = "th", .name = QT_TRANSLATE_NOOP("LanguageNames", "Thai")},
    {.code = "tr", .name = QT_TRANSLATE_NOOP("LanguageNames", "Turkish")},
    {.code = "uk", .name = QT_TRANSLATE_NOOP("LanguageNames", "Ukrainian")},
    {.code = "ur", .name = QT_TRANSLATE_NOOP("LanguageNames", "Urdu")},
    {.code = "uz", .name = QT_TRANSLATE_NOOP("LanguageNames", "Uzbek")},
    {.code = "vi", .name = QT_TRANSLATE_NOOP("LanguageNames", "Vietnamese")},
    {.code = "zh", .name = QT_TRANSLATE_NOOP("LanguageNames", "Chinese")},
};

}  // namespace

QString languageName(const QString& language) {
    const QString given = language.trimmed();
    if (given.isEmpty()) {
        return QString();
    }

    // The language is the first part of the code: fr of fr_FR, en of en-GB
    qsizetype end = 0;
    while (end < given.size() && given.at(end) != QLatin1Char('_') &&
           given.at(end) != QLatin1Char('-')) {
        ++end;
    }
    const QString code = given.left(end).toLower();
    const auto* known =
        std::find_if(std::begin(LANGUAGES), std::end(LANGUAGES),
                     [&code](const Language& entry) { return code == QLatin1String(entry.code); });
    if (known != std::end(LANGUAGES)) {
        return QCoreApplication::translate(CONTEXT, known->name);
    }

    // Another language: its name in that language
    const QLocale locale(given);
    const QString name = locale.language() == QLocale::C ? QString() : locale.nativeLanguageName();
    return name.isEmpty() ? given : name;
}

QStringList bookLanguages() {
    return {QStringLiteral("en"), QStringLiteral("pl"), QStringLiteral("de"),
            QStringLiteral("fr"), QStringLiteral("es"), QStringLiteral("it"),
            QStringLiteral("pt"), QStringLiteral("ru"), QStringLiteral("zh"),
            QStringLiteral("ja")};
}

}  // namespace kalahari::gui::utils
