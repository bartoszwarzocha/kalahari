// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_text_flags.cpp
/// @brief The flags of a text drawn in a rectangle: its alignment and how it is laid out

#include "kalahari/gui/utils/text_flags.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QFontMetrics>
#include <QRect>
#include <QString>

using kalahari::gui::utils::textFlags;

TEST_CASE("The flags of a text without flags of its layout are its alignment", "[gui][text]") {
    CHECK(textFlags(Qt::AlignCenter, {}) == static_cast<int>(Qt::AlignCenter));
}

TEST_CASE("The flags of a text lay it out as they say", "[gui][text]") {
    const QFontMetrics metrics(QApplication::font());
    const int line = metrics.height();
    const QRect narrow(0, 0, metrics.horizontalAdvance(QStringLiteral("dunes")) * 2, line * 20);
    const QString words = QStringLiteral("dunes and wells and palms and dunes again");

    // Wrapped: in several lines; without it, in one
    const QRect wrapped =
        metrics.boundingRect(narrow, textFlags(Qt::AlignLeft | Qt::AlignTop, {Qt::TextWordWrap}),
                             words);
    CHECK(wrapped.height() > line);
    const QRect unwrapped =
        metrics.boundingRect(narrow, textFlags(Qt::AlignLeft | Qt::AlignTop, {}), words);
    CHECK(unwrapped.height() == line);

    // One line: the line break a space
    const QString twoLines = QStringLiteral("dunes\nwells");
    CHECK(metrics.boundingRect(narrow, textFlags(Qt::AlignLeft, {}), twoLines).height() > line);
    CHECK(metrics
              .boundingRect(narrow,
                            textFlags(Qt::AlignLeft, {Qt::TextSingleLine, Qt::TextShowMnemonic}),
                            twoLines)
              .height() == line);

    // The alignment kept with the flags: at the right, at the bottom
    const QRect right = metrics.boundingRect(
        narrow, textFlags(Qt::AlignRight | Qt::AlignBottom, {Qt::TextSingleLine}),
        QStringLiteral("dune"));
    CHECK(right.right() == narrow.right());
    CHECK(right.bottom() == narrow.bottom());
}
