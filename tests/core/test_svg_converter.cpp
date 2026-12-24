// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_svg_converter.cpp
/// @brief Unit tests for SvgConverter (Task #00020)
///
/// Tests cover:
/// - SVG color placeholder conversion (opacity-based logic)
/// - Validation of SVG syntax
/// - Edge cases (empty SVG, malformed XML)

#include <kalahari/core/utils/svg_converter.h>

#include <catch2/catch_test_macros.hpp>

namespace kalahari::core {

// =============================================================================
// Test Cases
// =============================================================================

TEST_CASE("SvgConverter converts Material Design SVG to template", "[svg][converter]") {
    SvgConverter converter;

    SECTION("Converts simple path with high opacity to {COLOR_PRIMARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z" opacity="0.87"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
        REQUIRE_FALSE(result.svg.contains("opacity="));
    }

    SECTION("Converts path with low opacity to {COLOR_SECONDARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z" opacity="0.3"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_SECONDARY}"));
        REQUIRE_FALSE(result.svg.contains("opacity="));
    }

    SECTION("Converts multiple paths with mixed opacities") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="0.87"/>
  <path d="M5v-8h3L12 3" opacity="0.3"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
        REQUIRE(result.svg.contains("{COLOR_SECONDARY}"));
    }

    SECTION("Adds fill attribute to elements without opacity") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("fill=\"{COLOR_PRIMARY}\""));
    }

    SECTION("Handles circle elements") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <circle cx="12" cy="12" r="10" opacity="0.87"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
    }

    SECTION("Handles rect elements") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <rect x="0" y="0" width="24" height="24" opacity="0.3"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_SECONDARY}"));
    }
}

TEST_CASE("SvgConverter validates SVG syntax", "[svg][validation]") {
    SvgConverter converter;

    SECTION("Rejects empty SVG") {
        const QString emptySvg = "";

        auto result = converter.validate(emptySvg);

        REQUIRE_FALSE(result.success);
        REQUIRE_FALSE(result.errorMessage.isEmpty());
    }

    SECTION("Rejects malformed XML") {
        const QString malformedSvg = R"(<svg xmlns="http://www.w3.org/2000/svg">
  <path d="M10 20v-6h4v6" <!-- Missing closing tag -->
</svg>)";

        auto result = converter.validate(malformedSvg);

        REQUIRE_FALSE(result.success);
    }

    SECTION("Names the root element of a file that is not an SVG image") {
        auto result = converter.validate(QStringLiteral("<html><body/></html>"));

        REQUIRE_FALSE(result.success);
        REQUIRE(result.errorMessage == QStringLiteral(
            "The file is not an SVG image (its root element is <html>)"));
    }

    SECTION("Rejects an SVG image without viewBox") {
        auto result = converter.validate(
            QStringLiteral(R"(<svg xmlns="http://www.w3.org/2000/svg"><path d="M0 0h4"/></svg>)"));

        REQUIRE_FALSE(result.success);
        REQUIRE(result.errorMessage == QStringLiteral("The <svg> element has no viewBox attribute"));
    }

    SECTION("Accepts valid SVG") {
        const QString validSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z"/>
</svg>)";

        auto result = converter.validate(validSvg);

        REQUIRE(result.success);
        REQUIRE(result.errorMessage.isEmpty());
    }
}

TEST_CASE("SvgConverter handles edge cases", "[svg][edge-cases]") {
    SvgConverter converter;

    SECTION("Handles SVG with no paths") {
        const QString emptyContentSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
</svg>)";

        auto result = converter.convertToTemplate(emptyContentSvg);

        REQUIRE(result.success);  // Valid SVG, just no content to convert
    }

    SECTION("Preserves existing fill attributes") {
        const QString svgWithFill =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6" fill="red" opacity="0.87"/>
</svg>)";

        auto result = converter.convertToTemplate(svgWithFill);

        REQUIRE(result.success);
        // Should replace fill with color placeholder
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
    }

    SECTION("Keeps the fill=\"none\" a group gives its paths") {
        // The invisible square of the Material icons (lock, input)
        const QString svgWithNoneGroup =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <g fill="none"><path d="M0 0h24v24H0V0z"/><path d="M0 0h24v24H0V0z" opacity=".87"/></g>
  <path d="M6 20h12V10H6v10z"/>
</svg>)";

        auto result = converter.convertToTemplate(svgWithNoneGroup);

        REQUIRE(result.success);
        // Only the lock's body gets a color, not the squares
        REQUIRE(result.svg.count("{COLOR_PRIMARY}") == 1);
        REQUIRE_FALSE(result.svg.contains("{COLOR_SECONDARY}"));
    }

    SECTION("Handles SVG with xmlns attributes") {
        const QString svgWithNamespace =
            R"(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="0.87"/>
</svg>)";

        auto result = converter.convertToTemplate(svgWithNamespace);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
    }
}

TEST_CASE("SvgConverter opacity threshold logic", "[svg][opacity]") {
    SvgConverter converter;

    SECTION("Opacity 0.5 exactly maps to {COLOR_SECONDARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="0.5"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_SECONDARY}"));
    }

    SECTION("Opacity 0.51 maps to {COLOR_PRIMARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="0.51"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
    }

    SECTION("Opacity 0.0 maps to {COLOR_SECONDARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="0.0"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_SECONDARY}"));
    }

    SECTION("Opacity 1.0 maps to {COLOR_PRIMARY}") {
        const QString inputSvg =
            R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="24" height="24">
  <path d="M10 20v-6h4v6" opacity="1.0"/>
</svg>)";

        auto result = converter.convertToTemplate(inputSvg);

        REQUIRE(result.success);
        REQUIRE(result.svg.contains("{COLOR_PRIMARY}"));
    }
}

}  // namespace kalahari::core
