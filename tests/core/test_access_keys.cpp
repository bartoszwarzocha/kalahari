// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_access_keys.cpp
/// @brief The access keys of menu texts: a key put on its letter, and a key of its own for
/// each item of a menu, where it can have one

#include <kalahari/core/access_keys.h>

#include <catch2/catch_test_macros.hpp>

#include <QChar>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

using kalahari::core::chosenAccessKeys;
using kalahari::core::withAccessKey;

TEST_CASE("Access keys: a key goes on its letter, the first of a word first",
          "[core][access_keys]") {
    CHECK(withAccessKey(QStringLiteral("Save As"), QLatin1Char('A')) == QStringLiteral("Save &As"));
    // The s of "Paste" is not where a word starts
    CHECK(withAccessKey(QStringLiteral("Paste Special"), QLatin1Char('S')) ==
          QStringLiteral("Paste &Special"));
    CHECK(withAccessKey(QStringLiteral("Tom & Jerry"), QLatin1Char('J')) ==
          QStringLiteral("Tom && &Jerry"));
    // A key the name does not have: the name as it is
    CHECK(withAccessKey(QStringLiteral("Tom & Jerry"), QLatin1Char('Q')) ==
          QStringLiteral("Tom && Jerry"));
}

TEST_CASE("Access keys: each item keeps its key, or takes one of its own", "[core][access_keys]") {
    const QChar a = QLatin1Char('A');
    const QChar b = QLatin1Char('B');
    const QChar c = QLatin1Char('C');

    SECTION("the keys the items have stay theirs; the second of the same key moves") {
        const QList<QChar> keys = chosenAccessKeys({QStringLiteral("Ab"), QStringLiteral("Ac")},
                                                   {a, a}, {});
        CHECK(keys == QList<QChar>{a, c});
    }

    SECTION("a key of the menu's other items stays theirs") {
        const QList<QChar> keys = chosenAccessKeys({QStringLiteral("Ab")}, {a}, {a});
        CHECK(keys == QList<QChar>{b});
    }

    SECTION("an item that has a letter of another takes another of its own and leaves it one") {
        const QList<QChar> keys =
            chosenAccessKeys({QStringLiteral("Ab"), QStringLiteral("A")}, {}, {});
        CHECK(keys == QList<QChar>{b, a});
    }

    SECTION("an item none is left for has none") {
        const QList<QChar> keys =
            chosenAccessKeys({QStringLiteral("A"), QStringLiteral("a")}, {}, QSet<QChar>{});
        CHECK(keys == QList<QChar>{a, QChar()});
    }
}
