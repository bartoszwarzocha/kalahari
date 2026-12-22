// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file look.cpp
/// @brief The looks of the program that the writer chooses

#include "kalahari_tests/program/look.h"

#include <kalahari/core/theme_manager.h>

#include <catch2/catch_test_macros.hpp>

#include <cstdio>

namespace kalahari::test {

QString Look::name() const {
    return QStringLiteral("%1, %2").arg(QString::fromLatin1(theme), QString::fromLatin1(language));
}

StartedLook::StartedLook(const Look& look)
    : m_theme(core::ThemeManager::getInstance().getCurrentTheme().name) {
    // As the program starts: the theme of the settings, then the translation
    REQUIRE(core::ThemeManager::getInstance().reloadTheme(QString::fromLatin1(look.theme)));
    if (QString::fromLatin1(look.language) == QStringLiteral("pl")) {
        REQUIRE(m_polish.emplace().loaded());
    }
}

StartedLook::~StartedLook() {
    m_polish.reset();
    if (!core::ThemeManager::getInstance().reloadTheme(QString::fromStdString(m_theme))) {
        // A destructor may not throw: the later tests then have the theme of this one
        static_cast<void>(std::fputs("StartedLook: the theme of the test stays\n", stderr));
    }
}

}  // namespace kalahari::test
