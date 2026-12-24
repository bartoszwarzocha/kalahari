// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_kml_document_model.cpp
/// @brief Unit tests for KmlDocumentModel, the KML reader
///
/// Tests reading KML into paragraphs: text, format runs and metadata.

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/format_run.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/text_tables.h>

#include <catch2/catch_test_macros.hpp>

#ifdef CATCH_CONFIG_ENABLE_BENCHMARKING
#include <catch2/benchmark/catch_benchmark.hpp>
#endif

#include <QFont>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace kalahari::editor {

// =============================================================================
// Test KML Samples
// =============================================================================

namespace {

constexpr QLatin1String simpleKml(R"(<kml><p>Hello world</p></kml>)");

constexpr QLatin1String formattedKml(R"(<kml>
<p>Normal <bold>bold</bold> and <italic>italic</italic> text.</p>
</kml>)");

constexpr QLatin1String multiParagraphKml(R"(<kml>
<p>First paragraph.</p>
<p>Second paragraph.</p>
<p>Third paragraph.</p>
</kml>)");

constexpr QLatin1String metadataKml(R"(<kml>
<annotations><annotation id="c1" kind="comment">Why?</annotation></annotations>
<p>Text with <anchor ref="c1">commented</anchor> word.</p>
</kml>)");

constexpr QLatin1String nestedFormattingKml(R"(<kml>
<p>Normal <bold>bold and <italic>bold-italic</italic> back to bold</bold> normal.</p>
</kml>)");

constexpr QLatin1String todoKml(R"(<kml>
<annotations><annotation id="t1" kind="todo">Check</annotation></annotations>
<p>Text with todo item<anchor ref="t1"/> here.</p>
</kml>)");

constexpr QLatin1String complexKml(R"(<kml>
<p>This is <bold>bold</bold>, <italic>italic</italic>, and <underline>underlined</underline>.</p>
<p>Multiple <bold><italic>nested</italic></bold> formats.</p>
<annotations><annotation id="note1" kind="note">Mine</annotation></annotations>
<p>With <anchor ref="note1">annotated</anchor> text.</p>
</kml>)");

/// @brief Generate KML document with N paragraphs
QString generateLargeKml(size_t paragraphCount) {
    QString kml = QStringLiteral("<kml>\n");
    for (size_t i = 0; i < paragraphCount; ++i) {
        kml += QString("<p>Paragraph %1 with some text content for testing purposes.</p>\n")
               .arg(i + 1);
    }
    kml += QStringLiteral("</kml>");
    return kml;
}

} // anonymous namespace

// =============================================================================
// Construction & Loading Tests
// =============================================================================

TEST_CASE("KmlDocumentModel - Construction", "[editor][KmlDocumentModel]") {
    SECTION("Default constructor creates empty document") {
        const KmlDocumentModel model;

        REQUIRE(model.isEmpty());
        REQUIRE(model.paragraphCount() == 0);
    }
}

TEST_CASE("KmlDocumentModel - Load Empty Document", "[editor][KmlDocumentModel]") {
    SECTION("Load empty string") {
        KmlDocumentModel model;
        const bool result = model.loadKml(QString());

        REQUIRE(result == true);
        REQUIRE(model.isEmpty());
        REQUIRE(model.paragraphCount() == 0);
    }

    SECTION("Load empty KML root") {
        KmlDocumentModel model;
        const bool result = model.loadKml(QStringLiteral("<kml></kml>"));

        REQUIRE(result == true);
        REQUIRE(model.isEmpty());
    }
}

TEST_CASE("KmlDocumentModel - Load Simple KML", "[editor][KmlDocumentModel]") {
    SECTION("Single paragraph") {
        KmlDocumentModel model;
        const bool result = model.loadKml(simpleKml);

        REQUIRE(result == true);
        REQUIRE_FALSE(model.isEmpty());
        REQUIRE(model.paragraphCount() == 1);
        REQUIRE(model.paragraphText(0) == QStringLiteral("Hello world"));
    }
}

TEST_CASE("KmlDocumentModel - Load Multi-paragraph KML", "[editor][KmlDocumentModel]") {
    SECTION("Multiple paragraphs") {
        KmlDocumentModel model;
        const bool result = model.loadKml(multiParagraphKml);

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 3);
    }

    SECTION("Paragraph texts are correct") {
        KmlDocumentModel model;
        model.loadKml(multiParagraphKml);

        REQUIRE(model.paragraphText(0) == QStringLiteral("First paragraph."));
        REQUIRE(model.paragraphText(1) == QStringLiteral("Second paragraph."));
        REQUIRE(model.paragraphText(2) == QStringLiteral("Third paragraph."));
    }
}

TEST_CASE("KmlDocumentModel - Clear Document", "[editor][KmlDocumentModel]") {
    SECTION("Clear after load") {
        KmlDocumentModel model;
        model.loadKml(multiParagraphKml);
        REQUIRE(model.paragraphCount() == 3);

        model.clear();

        REQUIRE(model.isEmpty());
        REQUIRE(model.paragraphCount() == 0);
    }
}

TEST_CASE("KmlDocumentModel - Unreadable KML", "[editor][KmlDocumentModel]") {
    SECTION("Paragraphs read before the error are kept") {
        KmlDocumentModel model;
        const bool result = model.loadKml(
            QStringLiteral("<p>Readable</p><p><b>Broken</i></p><p>Lost</p>"));

        REQUIRE(result == false);
        REQUIRE(model.paragraphCount() >= 1);
        REQUIRE(model.paragraphText(0) == QStringLiteral("Readable"));
    }

    SECTION("Loading again replaces them") {
        KmlDocumentModel model;
        model.loadKml(QStringLiteral("<invalid<<<"));
        const bool result = model.loadKml(simpleKml);

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 1);
        REQUIRE(model.paragraphText(0) == QStringLiteral("Hello world"));
    }
}

// =============================================================================
// Paragraph Access Tests
// =============================================================================

TEST_CASE("KmlDocumentModel - Paragraph Access", "[editor][KmlDocumentModel]") {
    KmlDocumentModel model;
    model.loadKml(multiParagraphKml);

    SECTION("paragraphText returns correct text") {
        REQUIRE(model.paragraphText(0) == QStringLiteral("First paragraph."));
        REQUIRE(model.paragraphText(1) == QStringLiteral("Second paragraph."));
        REQUIRE(model.paragraphText(2) == QStringLiteral("Third paragraph."));
    }

    SECTION("paragraphText returns empty for out of range") {
        REQUIRE(model.paragraphText(100).isEmpty());
        REQUIRE(model.paragraphText(SIZE_MAX).isEmpty());
    }

    SECTION("paragraphFormats returns empty for plain text") {
        KmlDocumentModel plainModel;
        plainModel.loadKml(simpleKml);

        const auto& formats = plainModel.paragraphFormats(0);
        REQUIRE(formats.empty());  // "Hello world" has no formatting
    }

    SECTION("paragraphFormats returns empty for out of range") {
        const auto& formats = model.paragraphFormats(100);
        REQUIRE(formats.empty());
    }

    SECTION("paragraphAlignment returns none without an align attribute") {
        REQUIRE_FALSE(model.paragraphAlignment(0));
        REQUIRE_FALSE(model.paragraphAlignment(100));
    }

    SECTION("the other paragraph getters and table return nothing for out of range") {
        CHECK(model.paragraphStyle(100).isEmpty());
        CHECK(model.paragraphObject(100) == TextObject::None);
        CHECK(model.paragraphSceneAttributes(100).isEmpty());
        CHECK(model.paragraphOwnFormat(100).isEmpty());
        CHECK_FALSE(model.paragraphList(100).has_value());
        CHECK(model.paragraphStartAnnotations(100).isEmpty());
        CHECK_FALSE(model.paragraphCell(100).has_value());
        CHECK(model.table(0) == TableShape{});
    }

    SECTION("paragraphAlignment returns the align attribute") {
        KmlDocumentModel aligned;
        aligned.loadKml(QStringLiteral(R"(<p align="center">Title</p>)"
                                       R"(<p align="right">Signed</p>)"));

        REQUIRE(aligned.paragraphAlignment(0) == Qt::AlignHCenter);
        REQUIRE(aligned.paragraphAlignment(1) == Qt::AlignRight);
    }
}

// =============================================================================
// Formatting Tests
// =============================================================================

TEST_CASE("KmlDocumentModel - Bold Formatting", "[editor][KmlDocumentModel]") {
    SECTION("Bold text creates FormatRun with fontWeight") {
        KmlDocumentModel model;
        model.loadKml(formattedKml);

        const auto& formats = model.paragraphFormats(0);

        // Should have at least one format run for "bold"
        bool foundBold = false;
        for (const auto& run : formats) {
            if (run.format.fontWeight() == QFont::Bold) {
                foundBold = true;
                // Verify the run covers "bold" text
                QString text = model.paragraphText(0).mid(
                    static_cast<int>(run.start),
                    static_cast<int>(run.end - run.start));
                REQUIRE(text == QStringLiteral("bold"));
                break;
            }
        }
        REQUIRE(foundBold);
    }
}

TEST_CASE("KmlDocumentModel - Italic Formatting", "[editor][KmlDocumentModel]") {
    SECTION("Italic text creates FormatRun with fontItalic") {
        KmlDocumentModel model;
        model.loadKml(formattedKml);

        const auto& formats = model.paragraphFormats(0);

        // Should have at least one format run for "italic"
        bool foundItalic = false;
        for (const auto& run : formats) {
            if (run.format.fontItalic()) {
                foundItalic = true;
                // Verify the run covers "italic" text
                QString text = model.paragraphText(0).mid(
                    static_cast<int>(run.start),
                    static_cast<int>(run.end - run.start));
                REQUIRE(text == QStringLiteral("italic"));
                break;
            }
        }
        REQUIRE(foundItalic);
    }
}

TEST_CASE("KmlDocumentModel - Nested Formatting", "[editor][KmlDocumentModel]") {
    SECTION("Nested bold+italic creates combined format") {
        KmlDocumentModel model;
        model.loadKml(nestedFormattingKml);

        const auto& formats = model.paragraphFormats(0);

        // Should have a format run with both bold AND italic for "bold-italic"
        bool foundBoldItalic = false;
        for (const auto& run : formats) {
            if (run.format.fontWeight() == QFont::Bold && run.format.fontItalic()) {
                foundBoldItalic = true;
                QString text = model.paragraphText(0).mid(
                    static_cast<int>(run.start),
                    static_cast<int>(run.end - run.start));
                REQUIRE(text == QStringLiteral("bold-italic"));
                break;
            }
        }
        REQUIRE(foundBoldItalic);
    }
}

TEST_CASE("KmlDocumentModel - Annotation on a fragment", "[editor][KmlDocumentModel]") {
    KmlDocumentModel model;
    model.loadKml(metadataKml);

    // The annotated text has a run of its own, which carries the annotation
    const auto& formats = model.paragraphFormats(0);
    const auto run = std::ranges::find_if(formats, [](const FormatRun& r) {
        return !annotationsOf(r.format).isEmpty();
    });
    REQUIRE(run != formats.end());
    CHECK(model.paragraphText(0).mid(static_cast<qsizetype>(run->start),
                                     static_cast<qsizetype>(run->length())) ==
          QStringLiteral("commented"));
    const AnnotationList annotations = annotationsOf(run->format);
    REQUIRE(annotations.size() == 1);
    CHECK(annotations[0].id == QStringLiteral("c1"));
    CHECK(annotations[0].text == QStringLiteral("Why?"));
    CHECK_FALSE(annotations[0].point);
}

TEST_CASE("KmlDocumentModel - Annotation on a place", "[editor][KmlDocumentModel]") {
    KmlDocumentModel model;
    model.loadKml(todoKml);

    // The character before the place carries it
    const auto& formats = model.paragraphFormats(0);
    REQUIRE(formats.size() == 1);
    CHECK(model.paragraphText(0).mid(static_cast<qsizetype>(formats[0].start),
                                     static_cast<qsizetype>(formats[0].length())) ==
          QStringLiteral("m"));
    const AnnotationList annotations = annotationsOf(formats[0].format);
    REQUIRE(annotations.size() == 1);
    CHECK(annotations[0].id == QStringLiteral("t1"));
    CHECK(annotations[0].kind == AnnotationKind::Todo);
    CHECK(annotations[0].point);
    CHECK(model.paragraphStartAnnotations(0).isEmpty());
}

TEST_CASE("KmlDocumentModel - KML cut off at its end keeps what it has", "[editor][KmlDocumentModel]") {
    SECTION("the formatting and the anchor still open: an anchor without text is on its place") {
        KmlDocumentModel model;
        REQUIRE(model.loadKml(QStringLiteral(
            R"(<kml><annotations><annotation id="a1" kind="note">N</annotation></annotations>)"
            R"(<p>x<b>bold<anchor ref="a1">)")));
        REQUIRE(model.paragraphCount() == 1);
        CHECK(model.paragraphText(0) == QStringLiteral("xbold"));
        const auto& formats = model.paragraphFormats(0);
        REQUIRE_FALSE(formats.empty());
        const FormatRun& last = formats.back();
        CHECK(last.end == 5);
        const AnnotationList annotations = annotationsOf(last.format);
        REQUIRE(annotations.size() == 1);
        CHECK(annotations[0].point);
    }

    SECTION("a list item cut off is the list's") {
        KmlDocumentModel model;
        REQUIRE(model.loadKml(QStringLiteral("<kml><ol><li>One</li><li>T<b>wo</b>")));
        REQUIRE(model.paragraphCount() == 2);
        CHECK(model.paragraphText(1) == QStringLiteral("Two"));
        CHECK(model.paragraphList(1)->id == model.paragraphList(0)->id);
    }
}

TEST_CASE("KmlDocumentModel - an old footnote on a range and an anchor of an unknown annotation "
          "keep their text plain", "[editor][KmlDocumentModel]") {
    KmlDocumentModel model;
    REQUIRE(model.loadKml(QStringLiteral(
        R"(<kml><p>A <footnote number="1">noted</footnote> <anchor ref="none">B</anchor>)"
        R"(<anchor ref="none"/></p></kml>)")));
    REQUIRE(model.paragraphCount() == 1);
    CHECK(model.paragraphText(0) == QStringLiteral("A noted B"));
    for (const FormatRun& run : model.paragraphFormats(0)) {
        CHECK(annotationsOf(run.format).isEmpty());
    }
}

TEST_CASE("KmlDocumentModel - Complex Formatting", "[editor][KmlDocumentModel]") {
    SECTION("Multiple paragraphs with mixed formatting") {
        KmlDocumentModel model;
        model.loadKml(complexKml);

        REQUIRE(model.paragraphCount() == 3);

        // First paragraph should have bold, italic, underline runs
        const auto& formats0 = model.paragraphFormats(0);
        REQUIRE_FALSE(formats0.empty());

        // Second paragraph should have nested formatting
        const auto& formats1 = model.paragraphFormats(1);
        REQUIRE_FALSE(formats1.empty());

        // Third paragraph should have the annotation
        const auto& formats2 = model.paragraphFormats(2);
        REQUIRE(std::ranges::any_of(formats2, [](const FormatRun& run) {
            return !annotationsOf(run.format).isEmpty();
        }));
    }
}

// =============================================================================
// Edge Cases Tests
// =============================================================================

TEST_CASE("KmlDocumentModel - Edge Cases", "[editor][KmlDocumentModel]") {
    SECTION("Load KML without root element wraps automatically") {
        KmlDocumentModel model;
        const bool result = model.loadKml(QStringLiteral("<p>Unwrapped paragraph</p>"));

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 1);
        REQUIRE(model.paragraphText(0) == QStringLiteral("Unwrapped paragraph"));
    }

    SECTION("Load handles whitespace in KML") {
        const QString kml = R"(
            <kml>
                <p>Paragraph with whitespace around it</p>
            </kml>
        )";
        KmlDocumentModel model;
        const bool result = model.loadKml(kml);

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 1);
    }

    SECTION("Load empty paragraph") {
        KmlDocumentModel model;
        const bool result = model.loadKml(QStringLiteral("<kml><p></p></kml>"));

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 1);
        REQUIRE(model.paragraphText(0).isEmpty());
    }

    SECTION("Reload clears previous content") {
        KmlDocumentModel model;
        model.loadKml(multiParagraphKml);
        REQUIRE(model.paragraphCount() == 3);

        model.loadKml(simpleKml);
        REQUIRE(model.paragraphCount() == 1);
    }
}

// =============================================================================
// Performance Tests (Basic)
// =============================================================================

TEST_CASE("KmlDocumentModel: a heading of an old skeleton of a text for publishers is a plain "
          "paragraph",
          "[editor][KmlDocumentModel]") {
    KmlDocumentModel model;
    REQUIRE(model.loadKml(QStringLiteral(
        R"(<kml><p style="template_point" point="hero" hint="Who is the hero?">Hero</p>)"
        R"(<p style="motto">Sand.</p></kml>)")));
    REQUIRE(model.paragraphCount() == 2);
    CHECK(model.paragraphText(0) == QStringLiteral("Hero"));
    CHECK(model.paragraphStyle(0).isEmpty());
    CHECK(model.paragraphStyle(1) == QStringLiteral("motto"));
}

TEST_CASE("KmlDocumentModel - Performance: Load 1000 paragraphs", "[editor][KmlDocumentModel][!benchmark]") {
    SECTION("Load 1000 paragraphs in < 100ms") {
        const QString largeKml = generateLargeKml(1000);

        auto start = std::chrono::high_resolution_clock::now();

        KmlDocumentModel model;
        const bool result = model.loadKml(largeKml);

        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

        REQUIRE(result == true);
        REQUIRE(model.paragraphCount() == 1000);
        REQUIRE(duration.count() < 100);  // Should complete in < 100ms
    }
}

#ifdef CATCH_CONFIG_ENABLE_BENCHMARKING
TEST_CASE("KmlDocumentModel - Benchmarks", "[editor][KmlDocumentModel][.benchmark]") {
    BENCHMARK("Load 1000 paragraphs") {
        QString largeKml = generateLargeKml(1000);
        KmlDocumentModel model;
        return model.loadKml(largeKml);
    };
}
#endif

}  // namespace kalahari::editor
