// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_color_group.cpp
/// @brief The colours of an item drawn by a delegate, in the state it is in

#include "kalahari/gui/utils/color_group.h"

#include <catch2/catch_test_macros.hpp>

#include <QPalette>
#include <QStyle>

using kalahari::gui::utils::colorGroupOf;

TEST_CASE("A disabled item has the disabled colours, also in an active window",
          "[gui][palette]") {
    CHECK(colorGroupOf(QStyle::State_None) == QPalette::Disabled);
    CHECK(colorGroupOf(QStyle::State_Active | QStyle::State_Selected) == QPalette::Disabled);
}

TEST_CASE("An enabled item has the colours of its window: active or inactive",
          "[gui][palette]") {
    CHECK(colorGroupOf(QStyle::State_Enabled | QStyle::State_Active) == QPalette::Active);
    CHECK(colorGroupOf(QStyle::State_Enabled | QStyle::State_Active | QStyle::State_Selected) ==
          QPalette::Active);
    CHECK(colorGroupOf(QStyle::State_Enabled) == QPalette::Inactive);
    CHECK(colorGroupOf(QStyle::State_Enabled | QStyle::State_Selected) == QPalette::Inactive);
}
