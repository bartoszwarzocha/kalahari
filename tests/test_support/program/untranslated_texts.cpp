// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file untranslated_texts.cpp
/// @brief The texts of the program that its translation does not translate

#include "kalahari_tests/program/untranslated_texts.h"

#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/program_translation.h"

#include <QCoreApplication>
#include <QLatin1StringView>

#include <mutex>

namespace kalahari::test {

namespace {

/// The beginning of the contexts of the program's own classes
constexpr QLatin1StringView PROGRAM_CLASSES("kalahari::");

/// Whether @p context is a class of Qt ("QShortcut"): Qt asks for the names of all the keys
/// while it reads a shortcut, also those it never shows
bool isQtClass(const QString& context) {
    return context.size() > 1 && context.at(0) == QLatin1Char('Q') && context.at(1).isUpper();
}

}  // namespace

UntranslatedTexts::UntranslatedTexts(const QString& language)
    : m_contexts(ProgramTranslation::into(language).contexts()) {
    QCoreApplication::installTranslator(this);
}

UntranslatedTexts::~UntranslatedTexts() {
    QCoreApplication::removeTranslator(this);
}

QString UntranslatedTexts::translate(const char* context, const char* sourceText,
                                     const char* disambiguation, int /*n*/) const {
    const QString inContext = QString::fromUtf8(context);
    const Finding text{.check = QStringLiteral("not translated"),
                       .window = inContext,
                       .element = QString::fromUtf8(sourceText),
                       .detail = QString::fromUtf8(disambiguation)};
    if (!text.element.isEmpty() && !isQtClass(inContext) &&
        (m_contexts.contains(inContext) || inContext.startsWith(PROGRAM_CLASSES))) {
        const std::scoped_lock lock(m_mutex);
        m_texts.insert(text.key() + QLatin1Char('|') + text.detail, text);
    }
    return {};
}

bool UntranslatedTexts::isEmpty() const {
    return false;  // Asked for every text, as a translation with texts is
}

QList<Finding> UntranslatedTexts::findings() const {
    const std::scoped_lock lock(m_mutex);
    return m_texts.values();
}

}  // namespace kalahari::test
