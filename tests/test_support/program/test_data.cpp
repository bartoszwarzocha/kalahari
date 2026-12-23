// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_data.cpp
/// @brief The lists that the tests of the whole program keep in tests/data/program/

#include "kalahari_tests/program/test_data.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QTextStream>

#include <utility>

namespace kalahari::test {

QList<QStringList> rowsOf(const QString& name, qsizetype columns) {
    QFile file(QStringLiteral(KALAHARI_SOURCE_DIR "/tests/data/program/") + name);
    INFO("The list " << name.toStdString());
    REQUIRE(file.open(QIODevice::ReadOnly | QIODevice::Text));
    QList<QStringList> rows;
    QTextStream lines(&file);
    while (!lines.atEnd()) {
        const QString line = lines.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        QStringList row = line.split(QStringLiteral(" | "));
        INFO("Its line " << line.toStdString());
        REQUIRE(row.size() == columns);
        rows << std::move(row);
    }
    return rows;
}

}  // namespace kalahari::test
