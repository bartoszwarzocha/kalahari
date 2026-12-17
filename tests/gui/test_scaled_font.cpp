// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_scaled_font.cpp
/// @brief A font of another size, in its own unit

#include "kalahari/gui/utils/scaled_font.h"

#include <catch2/catch_test_macros.hpp>

#include <QFont>

using kalahari::gui::utils::scaledFont;

TEST_CASE("Scaled font: points stay points, pixels stay pixels", "[gui][fonts]")
{
    QFont points;
    points.setPointSizeF(10.0);
    points.setBold(true);
    const QFont larger = scaledFont(points, 1.5);
    CHECK(larger.pointSizeF() == 15.0);
    CHECK(larger.bold());

    QFont pixels;
    pixels.setPixelSize(20);
    CHECK(scaledFont(pixels, 0.85).pixelSize() == 17);
    CHECK(scaledFont(pixels, 0.85).pointSizeF() < 0);
    // Never below a pixel
    CHECK(scaledFont(pixels, 0.01).pixelSize() == 1);
}
