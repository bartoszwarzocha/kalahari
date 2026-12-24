// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_line_width_box.cpp
/// @brief The list of the widths of a border's line: the widths of Word, a width of the list
/// chosen also when it is a little off, and a width of its own in its place

#include "kalahari/gui/widgets/line_width_box.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QSignalSpy>
#include <QStringList>

using Catch::Approx;
using kalahari::gui::LineWidthBox;

namespace {

/// The texts of the list, from the first
QStringList textsOf(const LineWidthBox& box) {
    QStringList texts;
    for (int i = 0; i < box.count(); ++i) {
        texts.append(box.itemText(i));
    }
    return texts;
}

}  // namespace

TEST_CASE("Line widths: the widths of Word, in points, the first one chosen", "[gui][line_width]") {
    const LineWidthBox box;
    const QStringList widths{QStringLiteral("0.25 pt"), QStringLiteral("0.5 pt"),
                             QStringLiteral("0.75 pt"), QStringLiteral("1 pt"),
                             QStringLiteral("1.5 pt"),  QStringLiteral("2.25 pt"),
                             QStringLiteral("3 pt"),    QStringLiteral("4.5 pt"),
                             QStringLiteral("6 pt")};
    CHECK(textsOf(box) == widths);
    CHECK(box.currentIndex() == 0);
    CHECK(box.lineWidth() == Approx(0.25));
}

TEST_CASE("Line widths: a width of the list is chosen, also a little off it", "[gui][line_width]") {
    LineWidthBox box;
    box.setLineWidth(1.5);
    CHECK(box.currentText() == QStringLiteral("1.5 pt"));
    CHECK(box.lineWidth() == Approx(1.5));
    box.setLineWidth(0.7501);
    CHECK(box.currentText() == QStringLiteral("0.75 pt"));
    CHECK(box.count() == 9);
}

TEST_CASE("Line widths: a width of its own goes among the others in its place",
          "[gui][line_width]") {
    LineWidthBox box;
    box.setLineWidth(2.0);
    CHECK(box.count() == 10);
    CHECK(box.currentText() == QStringLiteral("2 pt"));
    CHECK(box.itemText(box.currentIndex() - 1) == QStringLiteral("1.5 pt"));
    CHECK(box.itemText(box.currentIndex() + 1) == QStringLiteral("2.25 pt"));
    CHECK(box.lineWidth() == Approx(2.0));

    LineWidthBox thin;
    thin.setLineWidth(0.1);
    CHECK(thin.currentIndex() == 0);
    CHECK(thin.currentText() == QStringLiteral("0.1 pt"));

    LineWidthBox thick;
    thick.setLineWidth(8.0);
    CHECK(thick.currentIndex() == thick.count() - 1);
    CHECK(thick.currentText() == QStringLiteral("8 pt"));
}

TEST_CASE("Line widths: the chosen width is told when it changes", "[gui][line_width]") {
    LineWidthBox box;
    const QSignalSpy changed(&box, &LineWidthBox::lineWidthChanged);
    box.setCurrentIndex(4);
    REQUIRE(changed.count() == 1);
    CHECK(changed.at(0).at(0).toDouble() == Approx(1.5));
    box.setLineWidth(1.5);
    CHECK(changed.count() == 1);
}
