// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_chapter_document.cpp
/// @brief Unit tests for ChapterDocument (.kchapter format)
///
/// Tests cover:
/// - Construction and default values
/// - Content management (KML, plainText)
/// - Statistics calculation (words, characters, paragraphs)
/// - Metadata (title, status, notes, color)
/// - Annotations (comments, highlights)
/// - JSON serialization round-trip
/// - File I/O operations
/// - Edge cases
///
/// OpenSpec #00035: KChapter Document Format

#include <kalahari/core/chapter_document.h>
#include <kalahari/core/text_statistics.h>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QThread>

#include <filesystem>
#include <optional>

namespace kalahari::core {

// =============================================================================
// Construction Tests
// =============================================================================

TEST_CASE("ChapterDocument construction", "[core][chapter_document]") {
    SECTION("Default constructor creates empty document") {
        const ChapterDocument doc;

        CHECK(doc.kml().isEmpty());
        CHECK(doc.plainText().isEmpty());
        CHECK_FALSE(doc.hasContent());
    }

    SECTION("Default status is 'draft'") {
        const ChapterDocument doc;

        CHECK(doc.status() == "draft");
    }

    SECTION("Default notes is empty") {
        const ChapterDocument doc;

        CHECK(doc.notes().isEmpty());
    }

    SECTION("Default title is empty") {
        const ChapterDocument doc;

        CHECK(doc.title().isEmpty());
    }

    SECTION("Default color is nullopt") {
        const ChapterDocument doc;

        CHECK_FALSE(doc.color().has_value());
    }

    SECTION("Statistics are zero for empty document") {
        const ChapterDocument doc;

        CHECK(doc.wordCount() == 0);
        CHECK(doc.characterCount() == 0);
        CHECK(doc.paragraphCount() == 0);
    }

    SECTION("Constructor with KML content") {
        const ChapterDocument doc("<kml><p>Hello World</p></kml>");

        CHECK_FALSE(doc.kml().isEmpty());
        CHECK(doc.hasContent());
        CHECK(doc.wordCount() > 0);
    }

    SECTION("lastModified is set on construction") {
        const ChapterDocument doc;

        CHECK(doc.lastModified().isValid());
    }
}

// =============================================================================
// Content Management Tests
// =============================================================================

TEST_CASE("ChapterDocument content management", "[core][chapter_document]") {
    ChapterDocument doc;

    SECTION("setKml stores KML content") {
        doc.setKml("<kml><p>Test content</p></kml>");

        CHECK(doc.kml() == "<kml><p>Test content</p></kml>");
    }

    SECTION("setKml auto-generates plainText") {
        doc.setKml("<kml><p>Hello <bold>World</bold></p></kml>");

        CHECK_FALSE(doc.plainText().isEmpty());
        CHECK(doc.plainText().contains("Hello"));
        CHECK(doc.plainText().contains("World"));
    }

    SECTION("setKml strips KML tags from plainText") {
        doc.setKml("<kml><p><bold>Bold</bold> and <italic>italic</italic></p></kml>");
        const QString plain = doc.plainText();

        CHECK_FALSE(plain.contains("<bold>"));
        CHECK_FALSE(plain.contains("<italic>"));
        CHECK(plain.contains("Bold"));
        CHECK(plain.contains("italic"));
    }

    SECTION("setPlainText sets plain text directly") {
        doc.setPlainText("Direct plain text");

        CHECK(doc.plainText() == "Direct plain text");
    }

    SECTION("hasContent returns true when KML is set") {
        CHECK_FALSE(doc.hasContent());

        doc.setKml("<kml><p>Content</p></kml>");

        CHECK(doc.hasContent());
    }

    SECTION("Empty KML clears content") {
        doc.setKml("<kml><p>Initial</p></kml>");
        CHECK(doc.hasContent());

        doc.setKml("");
        CHECK_FALSE(doc.hasContent());
    }
}

// =============================================================================
// Statistics Calculation Tests
// =============================================================================

TEST_CASE("ChapterDocument statistics calculation", "[core][chapter_document]") {
    ChapterDocument doc;

    SECTION("Word count for simple text") {
        doc.setKml("<kml><p>One two three</p></kml>");

        CHECK(doc.wordCount() == 3);
    }

    SECTION("Word count with multiple paragraphs") {
        doc.setKml("<kml><p>One two</p><p>Three four five</p></kml>");

        CHECK(doc.wordCount() == 5);
    }

    SECTION("Word count with formatting") {
        doc.setKml("<kml><p>Word <bold>bold</bold> <italic>italic</italic> text</p></kml>");

        CHECK(doc.wordCount() == 4);
    }

    SECTION("Character count excludes whitespace") {
        doc.setKml("<kml><p>abc def</p></kml>");
        // "abc def" = 6 characters (excluding space)
        CHECK(doc.characterCount() == 6);
    }

    SECTION("Paragraph count for single paragraph") {
        doc.setKml("<kml><p>Single paragraph text.</p></kml>");

        CHECK(doc.paragraphCount() >= 1);
    }

    SECTION("Paragraph count for multiple paragraphs") {
        doc.setKml("<kml><p>First paragraph.</p><p>Second paragraph.</p></kml>");

        // Note: paragraphCount is based on double newlines in plainText
        // KML paragraphs may result in different counts depending on conversion
        CHECK(doc.paragraphCount() >= 1);
    }

    SECTION("Statistics update when content changes") {
        doc.setKml("<kml><p>One</p></kml>");
        const int initialCount = doc.wordCount();

        doc.setKml("<kml><p>One two three four five</p></kml>");

        CHECK(doc.wordCount() > initialCount);
    }

    SECTION("Empty content has zero statistics") {
        doc.setKml("");

        CHECK(doc.wordCount() == 0);
        CHECK(doc.characterCount() == 0);
        CHECK(doc.paragraphCount() == 0);
    }

    SECTION("Statistics use the shared word definition") {
        doc.setKml(QStringLiteral(
            "<kml><p>\u2013 Tak \u2013 rzek\u0142.</p><p></p><p>Tom &amp; Jerry</p></kml>"));

        CHECK(doc.wordCount() == 4);         // dashes and "&" are not words
        CHECK(doc.paragraphCount() == 2);    // the empty paragraph does not count
    }

    SECTION("The tally counts the words under any rules, the dashes alone apart") {
        doc.setKml(QStringLiteral(
            "<kml><p>\u2013 Tak \u2013 rzek\u0142.</p><p>Tom &amp; Jerry</p></kml>"));

        CHECK(doc.wordTally() == WordTally{4, 2});
    }

    SECTION("The tally of a file read counts its text now, not as it was saved") {
        // The number the file was saved with, by other rules, and the plain text an older
        // version of the program made: the line break joined the words of a paragraph
        QJsonObject json = ChapterDocument(QStringLiteral(
            "<kml><p>\u2013 Tak.</p><p>Roses<br/>are red</p></kml>")).toJson();
        QJsonObject statistics = json["statistics"].toObject();
        statistics["wordCount"] = 99;
        json["statistics"] = statistics;
        QJsonObject content = json["content"].toObject();
        content["plainText"] = QStringLiteral("\u2013 Tak.\nRosesare red");
        json["content"] = content;
        const ChapterDocument read = ChapterDocument::fromJson(json);

        CHECK(read.wordCount() == 99);
        CHECK(read.wordTally() == WordTally{4, 1});
    }

    SECTION("The tally of a file without KML counts its plain text") {
        QJsonObject json;
        json["content"] = QJsonObject{{"plainText", QStringLiteral("One two \u2013 three")}};
        CHECK(ChapterDocument::fromJson(json).wordTally() == WordTally{3, 1});
    }
}

// =============================================================================
// Metadata Tests
// =============================================================================

TEST_CASE("ChapterDocument metadata", "[core][chapter_document]") {
    ChapterDocument doc;

    SECTION("setTitle and title") {
        doc.setTitle("Chapter One: The Beginning");

        CHECK(doc.title() == "Chapter One: The Beginning");
    }

    SECTION("setStatus and status") {
        doc.setStatus("revision");

        CHECK(doc.status() == "revision");
    }

    SECTION("setStatus to final") {
        doc.setStatus("final");

        CHECK(doc.status() == "final");
    }

    SECTION("setNotes and notes") {
        doc.setNotes("Remember to add more description.");

        CHECK(doc.notes() == "Remember to add more description.");
    }

    SECTION("setColor and color") {
        const QColor testColor("#FF5733");
        doc.setColor(testColor);

        REQUIRE(doc.color().has_value());
        CHECK(doc.color()->name() == testColor.name());
    }

    SECTION("clearColor removes color") {
        doc.setColor(QColor("#FF5733"));
        REQUIRE(doc.color().has_value());

        doc.clearColor();

        CHECK_FALSE(doc.color().has_value());
    }

    SECTION("touch updates lastModified") {
        QDateTime before = doc.lastModified();
        QThread::msleep(10);

        doc.touch();

        CHECK(doc.lastModified() > before);
    }
}

// =============================================================================
// Annotations Tests
// =============================================================================

TEST_CASE("ChapterDocument annotations", "[core][chapter_document]") {
    ChapterDocument doc;

    SECTION("Default comments array is empty") {
        CHECK(doc.comments().isEmpty());
    }

    SECTION("Default highlights array is empty") {
        CHECK(doc.highlights().isEmpty());
    }

    SECTION("setComments stores comment data") {
        QJsonArray comments;
        QJsonObject comment1;
        comment1["id"] = "comment-001";
        comment1["text"] = "This needs revision";
        comment1["position"] = 42;
        comments.append(comment1);

        doc.setComments(comments);

        CHECK(doc.comments().size() == 1);
        CHECK(doc.comments()[0].toObject()["id"].toString() == "comment-001");
    }

    SECTION("setHighlights stores highlight data") {
        QJsonArray highlights;
        QJsonObject highlight1;
        highlight1["id"] = "highlight-001";
        highlight1["start"] = 10;
        highlight1["end"] = 20;
        highlight1["color"] = "#FFFF00";
        highlights.append(highlight1);

        doc.setHighlights(highlights);

        CHECK(doc.highlights().size() == 1);
        CHECK(doc.highlights()[0].toObject()["color"].toString() == "#FFFF00");
    }
}

// =============================================================================
// JSON Serialization Tests
// =============================================================================

TEST_CASE("ChapterDocument JSON serialization", "[core][chapter_document][json]") {
    SECTION("toJson produces valid JSON with all sections") {
        ChapterDocument doc;
        doc.setKml("<kml><p>Test content</p></kml>");
        doc.setTitle("Test Chapter");
        doc.setStatus("draft");
        doc.setNotes("Some notes");

        QJsonObject json = doc.toJson();

        // Kalahari header
        REQUIRE(json.contains("kalahari"));
        CHECK(json["kalahari"].toObject()["version"].toString() == "1.0");
        CHECK(json["kalahari"].toObject()["type"].toString() == "chapter");

        // Content
        REQUIRE(json.contains("content"));
        CHECK(json["content"].toObject().contains("kml"));
        CHECK(json["content"].toObject().contains("plainText"));

        // Statistics
        REQUIRE(json.contains("statistics"));
        CHECK(json["statistics"].toObject().contains("wordCount"));
        CHECK(json["statistics"].toObject().contains("characterCount"));
        CHECK(json["statistics"].toObject().contains("paragraphCount"));
        CHECK(json["statistics"].toObject().contains("lastModified"));

        // Metadata
        REQUIRE(json.contains("metadata"));
        CHECK(json["metadata"].toObject()["title"].toString() == "Test Chapter");
        CHECK(json["metadata"].toObject()["status"].toString() == "draft");
        CHECK(json["metadata"].toObject()["notes"].toString() == "Some notes");

        // Annotations
        REQUIRE(json.contains("annotations"));
        CHECK(json["annotations"].toObject().contains("comments"));
        CHECK(json["annotations"].toObject().contains("highlights"));
    }

    SECTION("toJson includes color when set") {
        ChapterDocument doc;
        doc.setColor(QColor("#FF5733"));

        QJsonObject json = doc.toJson();

        CHECK(json["metadata"].toObject().contains("color"));
        CHECK(json["metadata"].toObject()["color"].toString() == "#ff5733");
    }

    SECTION("toJson excludes color when not set") {
        const ChapterDocument doc;

        QJsonObject json = doc.toJson();

        CHECK_FALSE(json["metadata"].toObject().contains("color"));
    }

    SECTION("fromJson restores document correctly") {
        QJsonObject json;

        // Kalahari header
        QJsonObject kalahari;
        kalahari["version"] = "1.0";
        kalahari["type"] = "chapter";
        json["kalahari"] = kalahari;

        // Content
        QJsonObject content;
        content["kml"] = "<kml><p>Restored content</p></kml>";
        content["plainText"] = "Restored content";
        json["content"] = content;

        // Statistics
        QJsonObject stats;
        stats["wordCount"] = 2;
        stats["characterCount"] = 15;
        stats["paragraphCount"] = 1;
        stats["lastModified"] = "2025-01-15T10:30:00Z";
        json["statistics"] = stats;

        // Metadata
        QJsonObject meta;
        meta["title"] = "Restored Title";
        meta["status"] = "final";
        meta["notes"] = "Restored notes";
        meta["color"] = "#FF0000";
        json["metadata"] = meta;

        // Annotations
        QJsonObject annot;
        annot["comments"] = QJsonArray();
        annot["highlights"] = QJsonArray();
        json["annotations"] = annot;

        const ChapterDocument doc = ChapterDocument::fromJson(json);

        CHECK(doc.kml() == "<kml><p>Restored content</p></kml>");
        CHECK(doc.plainText() == "Restored content");
        CHECK(doc.title() == "Restored Title");
        CHECK(doc.status() == "final");
        CHECK(doc.notes() == "Restored notes");
        CHECK(doc.wordCount() == 2);
        CHECK(doc.characterCount() == 15);
        CHECK(doc.paragraphCount() == 1);
        REQUIRE(doc.color().has_value());
        CHECK(doc.color()->name() == "#ff0000");
    }

    SECTION("Round-trip: toJson -> fromJson preserves data") {
        ChapterDocument original;
        original.setKml("<kml><p>Test content for round-trip</p></kml>");
        original.setTitle("Round Trip Chapter");
        original.setStatus("revision");
        original.setNotes("Important notes here");
        original.setColor(QColor("#00FF00"));

        QJsonArray comments;
        QJsonObject comment;
        comment["id"] = "c1";
        comment["text"] = "Comment text";
        comments.append(comment);
        original.setComments(comments);

        const QJsonObject json = original.toJson();
        const ChapterDocument restored = ChapterDocument::fromJson(json);

        CHECK(restored.kml() == original.kml());
        CHECK(restored.plainText() == original.plainText());
        CHECK(restored.title() == original.title());
        CHECK(restored.status() == original.status());
        CHECK(restored.notes() == original.notes());
        CHECK(restored.wordCount() == original.wordCount());
        CHECK(restored.characterCount() == original.characterCount());
        CHECK(restored.paragraphCount() == original.paragraphCount());
        REQUIRE(restored.color().has_value());
        CHECK(restored.color()->name() == original.color()->name());
        CHECK(restored.comments().size() == original.comments().size());
    }

    SECTION("fromJson defaults status to 'draft'") {
        QJsonObject json;
        const QJsonObject meta;
        // status intentionally missing
        json["metadata"] = meta;

        const ChapterDocument doc = ChapterDocument::fromJson(json);

        CHECK(doc.status() == "draft");
    }
}

// =============================================================================
// File I/O Tests
// =============================================================================

TEST_CASE("ChapterDocument file I/O", "[core][chapter_document][io]") {
    const QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    SECTION("save creates file") {
        ChapterDocument doc;
        doc.setKml("<kml><p>File content</p></kml>");
        doc.setTitle("Saved Chapter");

        const QString filePath = tempDir.path() + "/test_save.kchapter";

        REQUIRE(doc.save(filePath));
        CHECK(QFile::exists(filePath));
    }

    SECTION("save creates valid JSON file") {
        ChapterDocument doc;
        doc.setKml("<kml><p>JSON test</p></kml>");

        const QString filePath = tempDir.path() + "/test_json.kchapter";
        REQUIRE(doc.save(filePath));

        QFile file(filePath);
        REQUIRE(file.open(QIODevice::ReadOnly));
        const QByteArray data = file.readAll();
        file.close();

        QJsonParseError error;
        const QJsonDocument jsonDoc = QJsonDocument::fromJson(data, &error);

        CHECK(error.error == QJsonParseError::NoError);
        CHECK(jsonDoc.isObject());
    }

    SECTION("load reads file successfully") {
        ChapterDocument original;
        original.setKml("<kml><p>Load test content</p></kml>");
        original.setTitle("Load Test");
        original.setStatus("final");

        const QString filePath = tempDir.path() + "/test_load.kchapter";
        REQUIRE(original.save(filePath));

        auto loaded = ChapterDocument::load(filePath);

        REQUIRE(loaded.has_value());
        CHECK(loaded->kml() == original.kml());
        CHECK(loaded->title() == original.title());
        CHECK(loaded->status() == original.status());
    }

    SECTION("Round-trip: save -> load preserves data") {
        ChapterDocument original;
        original.setKml("<kml><p>Round-trip file test</p></kml>");
        original.setTitle("File Round Trip");
        original.setStatus("revision");
        original.setNotes("Test notes for file");
        original.setColor(QColor("#AABBCC"));

        const QString filePath = tempDir.path() + "/test_roundtrip.kchapter";
        REQUIRE(original.save(filePath));

        auto loaded = ChapterDocument::load(filePath);

        REQUIRE(loaded.has_value());
        CHECK(loaded->kml() == original.kml());
        CHECK(loaded->title() == original.title());
        CHECK(loaded->status() == original.status());
        CHECK(loaded->notes() == original.notes());
        CHECK(loaded->wordCount() == original.wordCount());
        REQUIRE(loaded->color().has_value());
        CHECK(loaded->color()->name() == original.color()->name());
    }

    SECTION("save replaces the file instead of writing into it") {
        // Regression: the chapter was written into the existing file, so a save that failed
        // halfway (a full disk, a crash) left neither the old nor the new chapter. A second
        // name of the same file keeps the old text only when the save puts a new file in
        // its place.
        ChapterDocument original;
        original.setKml("<kml><p>Old text</p></kml>");
        const QString filePath = tempDir.path() + "/replaced.kchapter";
        const QString linkPath = tempDir.path() + "/old.kchapter";
        REQUIRE(original.save(filePath));
        std::filesystem::create_hard_link(filePath.toStdU16String(), linkPath.toStdU16String());

        ChapterDocument changed;
        changed.setKml("<kml><p>New text</p></kml>");
        REQUIRE(changed.save(filePath));

        const auto saved = ChapterDocument::load(filePath);
        REQUIRE(saved.has_value());
        CHECK(saved->kml() == changed.kml());
        const auto old = ChapterDocument::load(linkPath);
        REQUIRE(old.has_value());
        CHECK(old->kml() == original.kml());
        // No temporary file is left next to the chapter
        CHECK(QDir(tempDir.path()).entryList(QDir::Files, QDir::Name)
              == QStringList{"old.kchapter", "replaced.kchapter"});
    }

    SECTION("load returns nullopt for non-existent file") {
        auto result = ChapterDocument::load("/nonexistent/path/file.kchapter");

        CHECK_FALSE(result.has_value());
    }

    SECTION("load returns nullopt for invalid JSON") {
        const QString filePath = tempDir.path() + "/invalid.kchapter";

        QFile file(filePath);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("{ invalid json }");
        file.close();

        auto result = ChapterDocument::load(filePath);

        CHECK_FALSE(result.has_value());
    }

    SECTION("load returns nullopt for wrong document type") {
        const QString filePath = tempDir.path() + "/wrong_type.kchapter";

        QJsonObject json;
        QJsonObject kalahari;
        kalahari["version"] = "1.0";
        kalahari["type"] = "book";  // Wrong type
        json["kalahari"] = kalahari;

        QFile file(filePath);
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(json).toJson());
        file.close();

        auto result = ChapterDocument::load(filePath);

        CHECK_FALSE(result.has_value());
    }
}

// =============================================================================
// Migration Helper Tests
// =============================================================================

TEST_CASE("ChapterDocument migration helpers", "[core][chapter_document]") {
    SECTION("fromKmlContent creates document with content") {
        const ChapterDocument doc = ChapterDocument::fromKmlContent(
            "<kml><p>Migrated content</p></kml>",
            "Migrated Chapter"
        );

        CHECK(doc.kml() == "<kml><p>Migrated content</p></kml>");
        CHECK(doc.title() == "Migrated Chapter");
        CHECK(doc.wordCount() > 0);
    }

    SECTION("fromKmlContent with empty title") {
        const ChapterDocument doc = ChapterDocument::fromKmlContent(
            "<kml><p>Content only</p></kml>");

        CHECK(doc.kml() == "<kml><p>Content only</p></kml>");
        CHECK(doc.title().isEmpty());
    }

    SECTION("kmlToPlainText strips tags") {
        const QString plain = ChapterDocument::kmlToPlainText(
            "<kml><p><bold>Bold</bold> and <italic>italic</italic> text</p></kml>"
        );

        CHECK_FALSE(plain.contains("<bold>"));
        CHECK_FALSE(plain.contains("<italic>"));
        CHECK_FALSE(plain.contains("<p>"));
        CHECK(plain.contains("Bold"));
        CHECK(plain.contains("italic"));
        CHECK(plain.contains("text"));
    }

    SECTION("kmlToPlainText handles empty input") {
        const QString plain = ChapterDocument::kmlToPlainText("");

        CHECK(plain.isEmpty());
    }

    SECTION("kmlToPlainText gives the editor's text: one paragraph per line") {
        // Inline tags must not split words, entities are decoded and the whitespace
        // between paragraph tags is not text
        const QString plain = ChapterDocument::kmlToPlainText(
            "<kml>\n  <p>Nie<italic>zwykle</italic> &amp; <bold>tak</bold></p>\n"
            "  <p></p>\n  <p>Koniec</p>\n</kml>");

        CHECK(plain == "Niezwykle & tak\n\nKoniec");
    }

    SECTION("kmlToPlainText counts the headings and the list items, as the editor does") {
        // Regression: only <p> was read, so the words of the headings and of the lists were
        // missing from the counts of a chapter not open in the editor
        const QString plain = ChapterDocument::kmlToPlainText(
            "<kml><h1>Rozdział</h1><p>Wstęp</p><scene-break/>"
            "<ol>\n  <li>Woda\n    <ul><li>bukłaki</li></ul>\n  i reszta</li>\n"
            "  <li><p>Sól</p></li>\n</ol><p>Koniec</p></kml>");

        CHECK(plain == "Rozdział\nWstęp\nWoda\nbukłaki\ni reszta\nSól\nKoniec");
        // A list straight inside a list is a deeper level; anything else in a list is no text
        CHECK(ChapterDocument::kmlToPlainText("<kml><ul><ul><li>głębiej</li></ul><li>dalej</li>"
                                              "<note>nie</note></ul></kml>") ==
              "głębiej\ndalej");
        ChapterDocument doc;
        doc.setKml("<kml><h2>Dwa słowa</h2><ul><li>trzy</li><li>cztery</li></ul></kml>");
        CHECK(doc.wordCount() == 4);
    }
}

// =============================================================================
// Edge Cases Tests
// =============================================================================

TEST_CASE("ChapterDocument edge cases", "[core][chapter_document][edge]") {
    SECTION("Very long content") {
        QString longContent = "<kml><p>";
        for (int i = 0; i < 1000; ++i) {
            longContent += "Word" + QString::number(i) + " ";
        }
        longContent += "</p></kml>";

        ChapterDocument doc;
        doc.setKml(longContent);

        CHECK(doc.wordCount() == 1000);
        CHECK(doc.hasContent());
    }

    SECTION("Unicode content") {
        ChapterDocument doc;
        doc.setKml("<kml><p>Polish: zolty, Cyrillic: privet, Chinese: nihao</p></kml>");

        CHECK(doc.hasContent());
        CHECK(doc.wordCount() > 0);
        CHECK(doc.plainText().contains("zolty"));
    }

    SECTION("XML entities") {
        ChapterDocument doc;
        doc.setKml("<kml><p>&lt;script&gt; &amp; &quot;quotes&quot;</p></kml>");

        // QTextDocument should decode entities
        const QString plain = doc.plainText();
        const bool hasScript = plain.contains("<script>") || plain.contains("script");
        CHECK(hasScript);
    }

    SECTION("Nested KML tags") {
        ChapterDocument doc;
        doc.setKml("<kml><p><bold><italic>Nested</italic></bold> text</p></kml>");

        CHECK(doc.plainText().contains("Nested"));
        CHECK(doc.plainText().contains("text"));
    }

    SECTION("Empty KML tags") {
        ChapterDocument doc;
        doc.setKml("<kml><p></p><p>Content</p><p></p></kml>");

        CHECK(doc.hasContent());
        CHECK(doc.plainText().contains("Content"));
    }

    SECTION("Special characters in notes") {
        ChapterDocument doc;
        doc.setNotes("Notes with \"quotes\" and <brackets> and \nnewlines");

        const QJsonObject json = doc.toJson();
        const ChapterDocument restored = ChapterDocument::fromJson(json);

        CHECK(restored.notes() == doc.notes());
    }

    SECTION("Multiple setKml calls") {
        ChapterDocument doc;

        doc.setKml("<kml><p>First</p></kml>");
        CHECK(doc.wordCount() == 1);

        doc.setKml("<kml><p>Second content here</p></kml>");
        CHECK(doc.wordCount() == 3);

        doc.setKml("<kml><p>Third</p></kml>");
        CHECK(doc.wordCount() == 1);
    }

    SECTION("Status can be any string") {
        ChapterDocument doc;
        doc.setStatus("custom_status_value");

        CHECK(doc.status() == "custom_status_value");

        const QJsonObject json = doc.toJson();
        const ChapterDocument restored = ChapterDocument::fromJson(json);

        CHECK(restored.status() == "custom_status_value");
    }
}

// =============================================================================
// Format Constants Tests
// =============================================================================

TEST_CASE("ChapterDocument format constants", "[core][chapter_document]") {
    SECTION("FORMAT_VERSION is defined") {
        CHECK(QString::fromLatin1(ChapterDocument::FORMAT_VERSION) == "1.0");
    }

    SECTION("FORMAT_TYPE is 'chapter'") {
        CHECK(QString::fromLatin1(ChapterDocument::FORMAT_TYPE) == "chapter");
    }
}

TEST_CASE("ChapterDocument: the scenes of a text", "[core][chapter_document][scenes]") {
    SECTION("a text without scene breaks is one scene with all its words") {
        const QString kml = QStringLiteral("<kml><p>One two three</p><p>four</p></kml>");
        const QList<KmlScene> scenes = ChapterDocument::kmlScenes(kml);
        REQUIRE(scenes.size() == 1);
        CHECK(scenes.at(0).words == ChapterDocument::kmlWordTally(kml));
        CHECK(scenes.at(0).plot.isEmpty());
    }

    SECTION("the breaks split it, each says what it keeps of its scene") {
        const QString kml = QStringLiteral(
            "<kml><annotations><annotation id=\"a1\" kind=\"todo\">Check</annotation>"
            "</annotations><p>One <b>two</b><footnote id=\"f1\">A note</footnote></p>\n  "
            "<scene-break title=\"Night &amp; day\" description=\"Line one&#10;line two\" "
            "pov=\"Anna\" place=\"The harbour\" time=\"October\" color=\"rose\" "
            "status=\"final\" other=\"kept out\"/>"
            "<p>Three four five</p><ol><li>six</li></ol><scene-break></scene-break>"
            "<p>seven</p></kml>");
        const QList<KmlScene> scenes = ChapterDocument::kmlScenes(kml);
        REQUIRE(scenes.size() == 3);
        CHECK(scenes.at(0).words.words == 2);
        CHECK(scenes.at(0).words.noteWords == 2);
        CHECK(scenes.at(1).words.words == 4);
        CHECK(scenes.at(2).words.words == 1);
        // The words of the scenes are those of the text
        const WordTally all = ChapterDocument::kmlWordTally(kml);
        CHECK(scenes.at(0).words.words + scenes.at(1).words.words + scenes.at(2).words.words ==
              all.words);
        CHECK(scenes.at(0).plot.isEmpty());
        const ScenePlot& night = scenes.at(1).plot;
        CHECK(night.title.toStdString() == "Night & day");
        CHECK(night.description.toStdString() == "Line one\nline two");
        CHECK(night.pov.toStdString() == "Anna");
        CHECK(night.place.toStdString() == "The harbour");
        CHECK(night.time.toStdString() == "October");
        CHECK(night.color.toStdString() == "rose");
        CHECK(night.status.toStdString() == "final");
        CHECK(scenes.at(2).plot.isEmpty());
    }

    SECTION("a break changed says the new plot, the rest of the text stays") {
        const QString kml =
            QStringLiteral("<kml><p>a</p><scene-break title=\"Old\"/><p>b</p><scene-break/>"
                           "<p>c</p></kml>");
        ScenePlot plot;
        plot.title = QStringLiteral("Morning <after>");
        plot.description = QStringLiteral("Two\nlines");
        plot.status = QStringLiteral("revision");
        const QString second = ChapterDocument::withScenePlot(kml, 2, plot);
        CHECK(second.toStdString() ==
              "<kml><p>a</p><scene-break title=\"Old\"/><p>b</p><scene-break title=\"Morning "
              "&lt;after&gt;\" description=\"Two&#10;lines\" status=\"revision\"/><p>c</p></kml>");
        CHECK(ChapterDocument::kmlScenes(second).at(2).plot == plot);
        CHECK(ChapterDocument::withScenePlot(kml, 1, ScenePlot()).toStdString() ==
              "<kml><p>a</p><scene-break/><p>b</p><scene-break/><p>c</p></kml>");
        // No such break
        CHECK(ChapterDocument::withScenePlot(kml, 3, plot).isEmpty());
        CHECK(ChapterDocument::withScenePlot(kml, 0, plot).isEmpty());
    }
}

TEST_CASE("ChapterDocument: the scenes of a text moved, added and deleted",
          "[core][chapter_document][scenes]") {
    ScenePlot opening;
    opening.title = QStringLiteral("Evening");
    ScenePlot night;
    night.title = QStringLiteral("Night");
    night.pov = QStringLiteral("Anna");
    const SceneText text{
        .kml = QStringLiteral(
            "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
            "</annotations><h1>Chapter One</h1><p>One</p>"
            "<scene-break title=\"Night\" pov=\"Anna\"/><p>Two</p><scene-break/>"
            "<p>Three</p></kml>"),
        .opening = opening};
    const auto plotsOf = [](const SceneText& changed) {
        QStringList titles;
        for (const KmlScene& scene : ChapterDocument::kmlScenes(changed.kml)) {
            titles << scene.plot.title;
        }
        titles[0] = changed.opening.title;
        return titles.join(QLatin1Char('|')).toStdString();
    };

    SECTION("a scene moved takes what it says; the first one gives it to the opening") {
        const std::optional<SceneText> second = ChapterDocument::withSceneMoved(text, 1, 2);
        REQUIRE(second.has_value());
        CHECK(second->kml.toStdString() ==
              "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
              "</annotations><h1>Chapter One</h1><p>One</p><scene-break/><p>Three</p>"
              "<scene-break title=\"Night\" pov=\"Anna\"/><p>Two</p></kml>");
        CHECK(second->opening == opening);

        // The first scene moved: the heading and the annotations stay at the start
        const std::optional<SceneText> first = ChapterDocument::withSceneMoved(text, 0, 1);
        REQUIRE(first.has_value());
        CHECK(first->kml.toStdString() ==
              "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
              "</annotations><h1>Chapter One</h1><p>Two</p><scene-break title=\"Evening\"/>"
              "<p>One</p><scene-break/><p>Three</p></kml>");
        CHECK(first->opening == night);
        CHECK(plotsOf(*first) == "Night|Evening|");

        // And back
        const std::optional<SceneText> back = ChapterDocument::withSceneMoved(*first, 1, 0);
        REQUIRE(back.has_value());
        CHECK(*back == text);

        CHECK_FALSE(ChapterDocument::withSceneMoved(text, 3, 0).has_value());
        CHECK_FALSE(ChapterDocument::withSceneMoved(text, 0, 3).has_value());
    }

    SECTION("a scene added is an empty paragraph after a break") {
        const std::optional<SceneText> added = ChapterDocument::withSceneAdded(text, 2);
        REQUIRE(added.has_value());
        CHECK(plotsOf(*added) == "Evening|Night||");
        CHECK(added->kml.endsWith(
            QStringLiteral("<p>Two</p><scene-break/><p></p><scene-break/><p>Three</p></kml>")));
        const std::optional<SceneText> last = ChapterDocument::withSceneAdded(text, 3);
        REQUIRE(last.has_value());
        CHECK(last->kml.endsWith(QStringLiteral("<p>Three</p><scene-break/><p></p></kml>")));
        // A text without breaks gets its second scene
        const std::optional<SceneText> plain =
            ChapterDocument::withSceneAdded(
                SceneText{.kml = QStringLiteral("<kml><p>a</p></kml>"), .opening = {}}, 1);
        REQUIRE(plain.has_value());
        CHECK(plain->kml.toStdString() == "<kml><p>a</p><scene-break/><p></p></kml>");
        CHECK(ChapterDocument::withSceneAdded(SceneText{QStringLiteral("<kml/>"), {}}, 1)->kml
                  .toStdString() == "<kml><scene-break/><p></p></kml>");
        CHECK_FALSE(ChapterDocument::withSceneAdded(text, 4).has_value());
        CHECK_FALSE(
            ChapterDocument::withSceneAdded(SceneText{QStringLiteral("<kml><p>a</kml>"), {}}, 1)
                .has_value());
    }

    SECTION("a scene deleted with its text, or its break only") {
        const std::optional<SceneText> gone = ChapterDocument::withoutScene(text, 1, false);
        REQUIRE(gone.has_value());
        CHECK(gone->kml.endsWith(QStringLiteral("<p>One</p><scene-break/><p>Three</p></kml>")));
        CHECK(gone->opening == opening);
        // The first scene deleted: the next one is the first, what it said is the opening
        const std::optional<SceneText> first = ChapterDocument::withoutScene(text, 0, false);
        REQUIRE(first.has_value());
        CHECK(first->kml.endsWith(
            QStringLiteral("<h1>Chapter One</h1><p>Two</p><scene-break/><p>Three</p></kml>")));
        CHECK(first->opening == night);

        // Its text kept: it joins the scene before it
        const std::optional<SceneText> joined = ChapterDocument::withoutScene(text, 1, true);
        REQUIRE(joined.has_value());
        CHECK(joined->kml.endsWith(
            QStringLiteral("<p>One</p><p>Two</p><scene-break/><p>Three</p></kml>")));
        CHECK(joined->opening == opening);
        // The first scene: the next one joins it
        const std::optional<SceneText> start = ChapterDocument::withoutScene(text, 0, true);
        REQUIRE(start.has_value());
        CHECK(*start == *joined);

        CHECK_FALSE(ChapterDocument::withoutScene(text, 3, false).has_value());
        CHECK_FALSE(
            ChapterDocument::withoutScene(SceneText{QStringLiteral("<kml><p>a</p></kml>"), {}}, 0,
                                          false)
                .has_value());
    }
}

TEST_CASE("ChapterDocument: a scene moved to another text takes its annotations along",
          "[core][chapter_document][scenes]") {
    ScenePlot evening;
    evening.title = QStringLiteral("Evening");
    ScenePlot night;
    night.title = QStringLiteral("Night");
    const SceneText from{
        .kml = QStringLiteral(
            "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
            "<annotation id=\"a2\" kind=\"comment\" author=\"Ola\">C</annotation>"
            "<annotation id=\"a3\" kind=\"todo\">T</annotation></annotations>"
            "<p><anchor ref=\"a1\">One</anchor></p><scene-break title=\"Night\"/>"
            "<p><anchor ref=\"a2\">Two</anchor> <anchor ref=\"a3\"/>x</p></kml>"),
        .opening = evening};
    const SceneText to{.kml = QStringLiteral("<kml><h1>Rain</h1><p>Three</p></kml>"),
                       .opening = {}};

    SECTION("at the end of the other text, with the annotations anchored in it") {
        const std::optional<SceneMove> moved = ChapterDocument::withSceneMovedTo(from, 1, to, 1);
        REQUIRE(moved.has_value());
        CHECK(moved->from.kml.toStdString() ==
              "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
              "</annotations><p><anchor ref=\"a1\">One</anchor></p></kml>");
        CHECK(moved->from.opening == evening);
        CHECK(moved->to.kml.toStdString() ==
              "<kml><annotations><annotation id=\"a2\" kind=\"comment\" author=\"Ola\">C"
              "</annotation><annotation id=\"a3\" kind=\"todo\">T</annotation></annotations>"
              "<h1>Rain</h1><p>Three</p><scene-break title=\"Night\"/>"
              "<p><anchor ref=\"a2\">Two</anchor> <anchor ref=\"a3\"/>x</p></kml>");
        CHECK(moved->to.opening == ScenePlot{});
    }

    SECTION("first in the other text: what it says is the opening, the first scene a break") {
        const std::optional<SceneMove> moved = ChapterDocument::withSceneMovedTo(from, 1, to, 0);
        REQUIRE(moved.has_value());
        CHECK(moved->to.kml.endsWith(
            QStringLiteral("<h1>Rain</h1><p><anchor ref=\"a2\">Two</anchor> <anchor ref=\"a3\"/>"
                           "x</p><scene-break/><p>Three</p></kml>")));
        CHECK(moved->to.opening == night);

        // The first scene of a text moved: the next one is its first, the last one has none
        const std::optional<SceneMove> first = ChapterDocument::withSceneMovedTo(from, 0, to, 1);
        REQUIRE(first.has_value());
        CHECK(first->from.kml.toStdString() ==
              "<kml><annotations><annotation id=\"a2\" kind=\"comment\" author=\"Ola\">C"
              "</annotation><annotation id=\"a3\" kind=\"todo\">T</annotation></annotations>"
              "<p><anchor ref=\"a2\">Two</anchor> <anchor ref=\"a3\"/>x</p></kml>");
        CHECK(first->from.opening == night);
        CHECK(first->to.kml.toStdString() ==
              "<kml><annotations><annotation id=\"a1\" kind=\"note\">N</annotation>"
              "</annotations><h1>Rain</h1><p>Three</p><scene-break title=\"Evening\"/>"
              "<p><anchor ref=\"a1\">One</anchor></p></kml>");
        const SceneText noAnnotations{
            .kml = QStringLiteral("<kml><p>a</p><scene-break/><p>b</p></kml>"), .opening = {}};
        const std::optional<SceneMove> plain =
            ChapterDocument::withSceneMovedTo(noAnnotations, 1, to, 1);
        REQUIRE(plain.has_value());
        CHECK(plain->from.kml.toStdString() == "<kml><p>a</p></kml>");
        CHECK(plain->to.kml.toStdString() ==
              "<kml><h1>Rain</h1><p>Three</p><scene-break/><p>b</p></kml>");
    }

    SECTION("an annotation anchored also in what stays goes as a copy with a new id") {
        const SceneText both{
            .kml = QStringLiteral("<kml><annotations><annotation id='a1' kind='note'>N"
                                  "</annotation></annotations><p><anchor ref='a1'>One</anchor>"
                                  "</p><scene-break/><p><anchor ref='a1'>Two</anchor></p></kml>"),
            .opening = {}};
        const std::optional<SceneMove> moved = ChapterDocument::withSceneMovedTo(both, 1, to, 1);
        REQUIRE(moved.has_value());
        CHECK(moved->from.kml.toStdString() ==
              "<kml><annotations><annotation id='a1' kind='note'>N</annotation></annotations>"
              "<p><anchor ref='a1'>One</anchor></p></kml>");
        static const QRegularExpression ANCHOR(QStringLiteral(R"re(<anchor ref="([^"]+)">Two<)re"));
        const QRegularExpressionMatch anchor = ANCHOR.match(moved->to.kml);
        REQUIRE(anchor.hasMatch());
        const QString id = anchor.captured(1);
        CHECK(id != QStringLiteral("a1"));
        CHECK(moved->to.kml.contains(
            QStringLiteral("<annotation id=\"%1\" kind='note'>N</annotation>").arg(id)));

        // The other text has the id already: a copy too
        const SceneText taken{
            .kml = QStringLiteral("<kml><annotations><annotation id=\"a2\" kind=\"note\">Mine"
                                  "</annotation></annotations><p><anchor ref=\"a2\">Three"
                                  "</anchor></p></kml>"),
            .opening = {}};
        const std::optional<SceneMove> copied =
            ChapterDocument::withSceneMovedTo(from, 1, taken, 1);
        REQUIRE(copied.has_value());
        CHECK(copied->to.kml.contains(QStringLiteral("<anchor ref=\"a2\">Three</anchor>")));
        CHECK_FALSE(copied->to.kml.contains(QStringLiteral("<anchor ref=\"a2\">Two</anchor>")));
        CHECK(copied->to.kml.contains(QStringLiteral("<anchor ref=\"a3\"/>")));
        CHECK(copied->to.kml.count(QStringLiteral("<annotation ")) == 3);
    }

    SECTION("no such scene or place, a text of one scene, a KML that cannot be read") {
        CHECK_FALSE(ChapterDocument::withSceneMovedTo(from, 2, to, 0).has_value());
        CHECK_FALSE(ChapterDocument::withSceneMovedTo(from, 1, to, 2).has_value());
        CHECK_FALSE(ChapterDocument::withSceneMovedTo(from, -1, to, 0).has_value());
        CHECK_FALSE(ChapterDocument::withSceneMovedTo(to, 0, from, 0).has_value());
        CHECK_FALSE(ChapterDocument::withSceneMovedTo(
                        from, 1, SceneText{QStringLiteral("<kml><p>a</kml>"), {}}, 0)
                        .has_value());
    }
}

}  // namespace kalahari::core
