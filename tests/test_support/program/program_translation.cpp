// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program_translation.cpp
/// @brief The translation of the program into a language as its file has it

#include "kalahari_tests/program/program_translation.h"

#include "kalahari_tests/program/window_elements.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QLatin1StringView>
#include <QXmlStreamReader>

#include <map>

namespace kalahari::test {

const ProgramTranslation& ProgramTranslation::into(const QString& language) {
    static std::map<QString, ProgramTranslation> read;
    return read.try_emplace(language, language).first->second;
}

ProgramTranslation::ProgramTranslation(const QString& language) {
    QFile file(QStringLiteral(KALAHARI_SOURCE_DIR "/translations/kalahari_%1.ts").arg(language));
    INFO("The translation " << file.fileName().toStdString());
    REQUIRE(file.open(QIODevice::ReadOnly));
    QXmlStreamReader translation(&file);
    QString source;
    while (!translation.atEnd()) {
        if (translation.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        // A context has its name, then its messages: each its source, then its translation
        // (the forms of a number, for a text with one)
        if (const QStringView name = translation.name(); name == QLatin1StringView("name")) {
            m_contexts.insert(translation.readElementText());
        } else if (name == QLatin1StringView("source")) {
            source = withoutAccessKey(translation.readElementText());
        } else if (name == QLatin1StringView("translation")) {
            noteTranslation(source, withoutAccessKey(translation.readElementText(
                                        QXmlStreamReader::IncludeChildElements)));
        }
    }
    REQUIRE_FALSE(translation.hasError());
    REQUIRE_FALSE(m_contexts.isEmpty());
}

void ProgramTranslation::noteTranslation(const QString& english, const QString& translated) {
    // A text with arguments shows with them, not as it is
    if (!translated.isEmpty() && translated != english && !english.contains(QLatin1Char('%'))) {
        m_english.insert(english);
    }
    m_translated.insert(translated);
}

}  // namespace kalahari::test
