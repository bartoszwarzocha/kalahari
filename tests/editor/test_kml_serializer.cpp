// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_kml_serializer.cpp
/// @brief Unit tests for KmlSerializer (OpenSpec #00043 Phase 11.2.5)
///
/// Tests the KmlSerializer that converts QTextDocument back to KML format.
/// Focus on round-trip correctness: load -> serialize -> load should preserve content. Loading
/// goes through BookEditor::fromKml(), the path a chapter takes when it is opened.

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/kml_format_registry.h>
#include <kalahari/editor/kml_serializer.h>
#include <kalahari/editor/text_footnotes.h>

#include <catch2/catch_test_macros.hpp>

#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimeZone>
#include <QVariantMap>

#include <cstddef>
#include <memory>
#include <optional>

namespace kalahari::editor {

namespace {

/// The document the editor loads KML into, kept alive by the editor that owns it
struct LoadedKml {
    std::unique_ptr<BookEditor> editor;

    [[nodiscard]] QTextDocument* get() const { return editor->textDocument(); }
    QTextDocument* operator->() const { return get(); }
    bool operator!=(std::nullptr_t) const { return get() != nullptr; }
};

/// Load KML the way a chapter is opened (BookEditor::fromKml)
LoadedKml loadKml(const QString& kml) {
    LoadedKml loaded{std::make_unique<BookEditor>()};
    loaded.editor->fromKml(kml);
    return loaded;
}

}  // anonymous namespace

// =============================================================================
// Helper Functions
// =============================================================================

/// @brief Get plain text from a QTextDocument
static QString getPlainText(QTextDocument* doc)
{
    return doc != nullptr ? doc->toPlainText() : QString();
}

/// @brief Get character format at a specific position
static QTextCharFormat getFormatAt(QTextDocument* doc, int position)
{
    if (doc == nullptr) {
        return QTextCharFormat();
    }
    QTextCursor cursor(doc);
    cursor.setPosition(position);
    cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
    return cursor.charFormat();
}

/// @brief Count number of blocks (paragraphs) in document
static int blockCount(QTextDocument* doc)
{
    return doc != nullptr ? doc->blockCount() : 0;
}

/// @brief Get text of a specific block
static QString blockText(QTextDocument* doc, int index)
{
    if (doc == nullptr || index < 0) {
        return QString();
    }
    QTextBlock block = doc->begin();
    for (int i = 0; i < index && block.isValid(); ++i) {
        block = block.next();
    }
    return block.isValid() ? block.text() : QString();
}

/// @brief Create QTextDocument with plain text
static QTextDocument* createDocWithText(const QString& text)
{
    QTextDocument* doc = new QTextDocument();
    QTextCursor cursor(doc);
    cursor.insertText(text);
    return doc;
}

/// @brief Create QTextDocument with bold text
static QTextDocument* createDocWithBold(const QString& text)
{
    QTextDocument* doc = new QTextDocument();
    QTextCursor cursor(doc);
    QTextCharFormat fmt;
    fmt.setFontWeight(QFont::Bold);
    cursor.insertText(text, fmt);
    return doc;
}

/// @brief Create QTextDocument with italic text
static QTextDocument* createDocWithItalic(const QString& text)
{
    QTextDocument* doc = new QTextDocument();
    QTextCursor cursor(doc);
    QTextCharFormat fmt;
    fmt.setFontItalic(true);
    cursor.insertText(text, fmt);
    return doc;
}

// =============================================================================
// Basic Serialization Tests
// =============================================================================

TEST_CASE("KmlSerializer - Empty document", "[editor][kml_serializer][basic]") {
    const KmlSerializer serializer;

    SECTION("Null document returns empty string") {
        const QString result = serializer.toKml(nullptr);
        REQUIRE(result.isEmpty());
    }

    SECTION("Empty document returns kml wrapper") {
        const QTextDocument doc;
        const QString result = serializer.toKml(&doc);
        // Empty document has at least one empty block
        REQUIRE(result.contains("<kml>"));
        REQUIRE(result.contains("</kml>"));
    }
}

TEST_CASE("KmlSerializer - Plain text", "[editor][kml_serializer][basic]") {
    const KmlSerializer serializer;

    SECTION("Single paragraph without formatting") {
        const std::unique_ptr<QTextDocument> doc(createDocWithText("Hello world"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("<kml>"));
        REQUIRE(kml.contains("</kml>"));
        REQUIRE(kml.contains("<p>Hello world</p>"));
    }

    SECTION("Single word") {
        const std::unique_ptr<QTextDocument> doc(createDocWithText("Word"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("<p>Word</p>"));
    }
}

TEST_CASE("KmlSerializer - Multiple paragraphs", "[editor][kml_serializer][basic]") {
    const KmlSerializer serializer;

    SECTION("Two paragraphs") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText("First paragraph");
        cursor.insertBlock();
        cursor.insertText("Second paragraph");

        const QString kml = serializer.toKml(&doc);

        REQUIRE(kml.contains("<p>First paragraph</p>"));
        REQUIRE(kml.contains("<p>Second paragraph</p>"));
    }

    SECTION("Three paragraphs") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText("A");
        cursor.insertBlock();
        cursor.insertText("B");
        cursor.insertBlock();
        cursor.insertText("C");

        const QString kml = serializer.toKml(&doc);

        REQUIRE(kml.contains("<p>A</p>"));
        REQUIRE(kml.contains("<p>B</p>"));
        REQUIRE(kml.contains("<p>C</p>"));
    }
}

// =============================================================================
// Format Serialization Tests
// =============================================================================

TEST_CASE("KmlSerializer - Bold formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Bold text produces <b> tags") {
        const std::unique_ptr<QTextDocument> doc(createDocWithBold("bold text"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("<b>bold text</b>"));
    }
}

TEST_CASE("KmlSerializer - Italic formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Italic text produces <i> tags") {
        const std::unique_ptr<QTextDocument> doc(createDocWithItalic("italic text"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("<i>italic text</i>"));
    }
}

TEST_CASE("KmlSerializer - Underline formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Underline text produces <u> tags") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontUnderline(true);
        cursor.insertText("underlined", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<u>underlined</u>"));
    }
}

TEST_CASE("KmlSerializer - Strikethrough formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Strikethrough text produces <s> tags") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontStrikeOut(true);
        cursor.insertText("struck", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<s>struck</s>"));
    }
}

TEST_CASE("KmlSerializer - Subscript formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Subscript produces <sub> tags") {
        QTextDocument doc;
        QTextCursor cursor(&doc);

        cursor.insertText("H");

        QTextCharFormat subFmt;
        subFmt.setVerticalAlignment(QTextCharFormat::AlignSubScript);
        cursor.insertText("2", subFmt);

        cursor.insertText("O", QTextCharFormat());

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("H<sub>2</sub>O"));
    }
}

TEST_CASE("KmlSerializer - Superscript formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Superscript produces <sup> tags") {
        QTextDocument doc;
        QTextCursor cursor(&doc);

        cursor.insertText("x");

        QTextCharFormat supFmt;
        supFmt.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        cursor.insertText("2", supFmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("x<sup>2</sup>"));
    }
}

TEST_CASE("KmlSerializer - Nested formatting", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Bold and italic combined") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        fmt.setFontItalic(true);
        cursor.insertText("bold italic", fmt);

        const QString kml = serializer.toKml(&doc);
        // Should contain both tags - order may vary based on implementation
        REQUIRE(kml.contains("<b>"));
        REQUIRE(kml.contains("<i>"));
        REQUIRE(kml.contains("bold italic"));
        REQUIRE(kml.contains("</i>"));
        REQUIRE(kml.contains("</b>"));
    }

    SECTION("Bold, italic, and underline combined") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        fmt.setFontItalic(true);
        fmt.setFontUnderline(true);
        cursor.insertText("formatted", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<b>"));
        REQUIRE(kml.contains("<i>"));
        REQUIRE(kml.contains("<u>"));
        REQUIRE(kml.contains("formatted"));
    }
}

TEST_CASE("KmlSerializer - Mixed content", "[editor][kml_serializer][formatting]") {
    const KmlSerializer serializer;

    SECTION("Normal text with bold in middle") {
        QTextDocument doc;
        QTextCursor cursor(&doc);

        cursor.insertText("Normal ");

        QTextCharFormat boldFmt;
        boldFmt.setFontWeight(QFont::Bold);
        cursor.insertText("bold", boldFmt);

        cursor.insertText(" normal", QTextCharFormat());

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("Normal <b>bold</b> normal"));
    }
}

// =============================================================================
// Metadata Serialization Tests
// =============================================================================

TEST_CASE("KmlSerializer - Annotations", "[editor][kml_serializer][metadata]") {
    const KmlSerializer serializer;

    Annotation comment;
    comment.id = QStringLiteral("c1");
    comment.kind = AnnotationKind::Comment;
    comment.text = QStringLiteral("Check & fix");
    comment.author = QStringLiteral("Jan");

    SECTION("An annotation on a fragment: the section first, the anchor around the text") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText(QStringLiteral("Plain "));
        QTextCharFormat fmt;
        setAnnotations(fmt, {comment});
        cursor.insertText(QStringLiteral("annotated"), fmt);

        CHECK(serializer.toKml(&doc) ==
              QStringLiteral("<kml><annotations><annotation id=\"c1\" kind=\"comment\" "
                             "author=\"Jan\">Check &amp; fix</annotation></annotations>"
                             "<p>Plain <anchor ref=\"c1\">annotated</anchor></p></kml>"));
    }

    SECTION("An annotation on a place: an empty anchor after its character") {
        Annotation todo;
        todo.id = QStringLiteral("t1");
        todo.kind = AnnotationKind::Todo;
        todo.done = true;
        todo.point = true;
        todo.created = QDateTime(QDate(2026, 10, 8), QTime(12, 0), QTimeZone::utc());

        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText(QStringLiteral("Do"));
        QTextCharFormat fmt;
        setAnnotations(fmt, {todo});
        cursor.insertText(QStringLiteral("e"), fmt);
        cursor.insertText(QStringLiteral(" now"), QTextCharFormat());

        CHECK(serializer.toKml(&doc) ==
              QStringLiteral("<kml><annotations><annotation id=\"t1\" kind=\"todo\" "
                             "created=\"2026-10-08T12:00:00Z\" done=\"true\"></annotation>"
                             "</annotations><p>Doe<anchor ref=\"t1\"/> now</p></kml>"));
    }

    SECTION("The anchor encloses the formatting") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        setAnnotations(fmt, {comment});
        cursor.insertText(QStringLiteral("bold"), fmt);

        CHECK(serializer.toKml(&doc).contains(
            QStringLiteral("<p><anchor ref=\"c1\"><b>bold</b></anchor></p>")));
    }

    SECTION("A text without annotations has no section") {
        QTextDocument doc;
        QTextCursor(&doc).insertText(QStringLiteral("Plain"));
        CHECK(serializer.toKml(&doc) == QStringLiteral("<kml><p>Plain</p></kml>"));
    }
}

TEST_CASE("KmlSerializer - Notes", "[editor][kml_serializer][footnotes]") {
    const KmlSerializer serializer;

    SECTION("A footnote and an endnote at the places of their numbers, with their text") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText("Text");
        QTextCharFormat note;
        setFootnote(note, {.id = QStringLiteral("f00a1b"), .kind = NoteKind::Footnote,
                           .content = QStringLiteral("A <i>note</i>")});
        cursor.insertText(QString(QChar::ObjectReplacementCharacter), note);
        cursor.insertText(" and");
        QTextCharFormat endnote;
        setFootnote(endnote, {.id = QStringLiteral("f00a1c"), .kind = NoteKind::Endnote,
                              .content = QStringLiteral("<p>One</p><p>Two</p>")});
        cursor.insertText(QString(QChar::ObjectReplacementCharacter), endnote);

        const QString kml = serializer.toKml(&doc);
        CHECK(kml.contains(QStringLiteral(
            "Text<footnote id=\"f00a1b\">A <i>note</i></footnote> and"
            "<endnote id=\"f00a1c\"><p>One</p><p>Two</p></endnote>")));
        CHECK_FALSE(kml.contains(QStringLiteral("number=")));
    }
}

// =============================================================================
// Round-Trip Tests (CRITICAL)
// =============================================================================

TEST_CASE("KmlSerializer - Round trip plain text", "[editor][kml_serializer][roundtrip]") {
    const KmlSerializer serializer;

    SECTION("Simple paragraph round-trip") {
        const QString originalKml = "<kml><p>Hello world</p></kml>";

        // Parse
        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        // Serialize
        const QString serializedKml = serializer.toKml(doc.get());

        // Parse again
        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        // Compare content
        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));
        REQUIRE(blockCount(doc.get()) == blockCount(doc2.get()));
    }

    SECTION("Multiple paragraphs round-trip") {
        const QString originalKml = "<kml><p>First</p><p>Second</p><p>Third</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(blockCount(doc.get()) == blockCount(doc2.get()));
        REQUIRE(blockText(doc.get(), 0) == blockText(doc2.get(), 0));
        REQUIRE(blockText(doc.get(), 1) == blockText(doc2.get(), 1));
        REQUIRE(blockText(doc.get(), 2) == blockText(doc2.get(), 2));
    }
}

TEST_CASE("KmlSerializer - Round trip formatted text", "[editor][kml_serializer][roundtrip]") {
    const KmlSerializer serializer;

    SECTION("Bold text round-trip") {
        const QString originalKml = "<kml><p><b>bold text</b></p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));

        // Check formatting preserved
        const QTextCharFormat fmt = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt.fontWeight() == QFont::Bold);
    }

    SECTION("Italic text round-trip") {
        const QString originalKml = "<kml><p><i>italic text</i></p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt.fontItalic());
    }

    SECTION("Mixed formatting round-trip") {
        const QString originalKml = "<kml><p>Normal <b>bold</b> normal</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));

        // Check formatting at specific positions
        // "Normal " - not bold
        const QTextCharFormat fmtNormal = getFormatAt(doc2.get(), 0);
        REQUIRE(fmtNormal.fontWeight() != QFont::Bold);

        // "bold" - bold (position 7)
        const QTextCharFormat fmtBold = getFormatAt(doc2.get(), 7);
        REQUIRE(fmtBold.fontWeight() == QFont::Bold);
    }

    SECTION("Subscript round-trip") {
        const QString originalKml = "<kml><p>H<sub>2</sub>O</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(getPlainText(doc.get()) == "H2O");
        REQUIRE(getPlainText(doc2.get()) == "H2O");

        // Check subscript at position 1 (the "2")
        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 1);
        REQUIRE(fmt2.verticalAlignment() == QTextCharFormat::AlignSubScript);
    }

    SECTION("Superscript round-trip") {
        const QString originalKml = "<kml><p>x<sup>2</sup></p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(getPlainText(doc.get()) == "x2");
        REQUIRE(getPlainText(doc2.get()) == "x2");

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 1);
        REQUIRE(fmt2.verticalAlignment() == QTextCharFormat::AlignSuperScript);
    }
}

TEST_CASE("KmlSerializer - Round trip complex document", "[editor][kml_serializer][roundtrip]") {
    const KmlSerializer serializer;

    SECTION("Document with multiple formatting types") {
        const QString originalKml = R"(<kml>
            <p>Normal text with <b>bold</b> and <i>italic</i></p>
            <p>Formula: H<sub>2</sub>O and E=mc<sup>2</sup></p>
            <p><b><i>Bold italic</i></b> text</p>
        </kml>)";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(blockCount(doc.get()) == blockCount(doc2.get()));
        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));
    }
}

TEST_CASE("KmlSerializer - Round trip metadata", "[editor][kml_serializer][roundtrip]") {
    const KmlSerializer serializer;

    SECTION("Annotation round-trip") {
        QString originalKml = R"(<kml><annotations><annotation id="c1" kind="comment" author="Jan">Why?</annotation><annotation id="t1" kind="todo" done="true">Do</annotation></annotations><p>Text <anchor ref="c1">annotated</anchor> text<anchor ref="t1"/></p></kml>)";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        QString serializedKml = serializer.toKml(doc.get());
        CHECK(serializedKml == originalKml);

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));

        // "annotated" starts at position 5
        const AnnotationList annotations = annotationsOf(getFormatAt(doc2.get(), 5));
        REQUIRE(annotations.size() == 1);
        CHECK(annotations[0].id == QStringLiteral("c1"));
        CHECK(annotations[0].author == QStringLiteral("Jan"));
    }

    SECTION("Note round-trip") {
        const QString originalKml = QStringLiteral(
            "<kml><p>Text<footnote id=\"f1\">A <b>note</b><br/>of two lines</footnote> on</p></kml>");

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);
        REQUIRE(doc->toPlainText() == QStringLiteral("Text") + QChar(QChar::ObjectReplacementCharacter) +
                                          QStringLiteral(" on"));

        const QString serializedKml = serializer.toKml(doc.get());
        CHECK(serializedKml.contains(QStringLiteral(
            "Text<footnote id=\"f1\">A <b>note</b><br/>of two lines</footnote> on")));

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        const std::optional<Footnote> note = footnoteOf(getFormatAt(doc2.get(), 4));
        REQUIRE(note.has_value());
        CHECK(note->id == QStringLiteral("f1"));
        CHECK(note->kind == NoteKind::Footnote);
        CHECK(notePlainText(note->content) == QStringLiteral("A note of two lines"));
    }

    SECTION("The old footnote on a range of the text keeps its text, without a mark") {
        const LoadedKml doc = loadKml(QStringLiteral(
            "<kml><p>Text <footnote id=\"f1\" number=\"1\">kept</footnote> here</p></kml>"));
        REQUIRE(doc != nullptr);
        CHECK(doc->toPlainText() == QStringLiteral("Text kept here"));
        CHECK(notesIn(*doc.get()).empty());
        const QString serializedKml = serializer.toKml(doc.get());
        CHECK(serializedKml.contains(QStringLiteral("<p>Text kept here</p>")));
        CHECK_FALSE(serializedKml.contains(QStringLiteral("footnote")));
    }
}

// =============================================================================
// Edge Cases
// =============================================================================

TEST_CASE("KmlSerializer - XML special characters", "[editor][kml_serializer][edge]") {
    const KmlSerializer serializer;
    SECTION("Less than and greater than escaped") {
        const std::unique_ptr<QTextDocument> doc(createDocWithText("<tag>"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("&lt;tag&gt;"));
        REQUIRE_FALSE(kml.contains("<tag>"));  // Not raw (except in markup)
    }

    SECTION("Ampersand escaped") {
        const std::unique_ptr<QTextDocument> doc(createDocWithText("Rock & Roll"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("Rock &amp; Roll"));
    }

    SECTION("Quotes escaped") {
        const std::unique_ptr<QTextDocument> doc(createDocWithText("\"quoted\""));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("&quot;quoted&quot;"));
    }

    SECTION("Special characters round-trip") {
        const QString originalKml = "<kml><p>&lt;tag&gt; &amp; &quot;text&quot;</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);
        REQUIRE(getPlainText(doc.get()) == "<tag> & \"text\"");

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == "<tag> & \"text\"");
    }
}

TEST_CASE("KmlSerializer - Empty paragraphs", "[editor][kml_serializer][edge]") {
    const KmlSerializer serializer;
    SECTION("Empty paragraph preserved") {
        const QString originalKml = "<kml><p>First</p><p></p><p>Third</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(blockCount(doc.get()) == blockCount(doc2.get()));
        REQUIRE(blockText(doc2.get(), 0) == "First");
        REQUIRE(blockText(doc2.get(), 1) == "");
        REQUIRE(blockText(doc2.get(), 2) == "Third");
    }
}

TEST_CASE("KmlSerializer - Unicode text", "[editor][kml_serializer][edge]") {
    const KmlSerializer serializer;
    SECTION("Polish characters round-trip") {
        QString polishText = QString::fromUtf8("Zażółć gęślą jaźń");
        const std::unique_ptr<QTextDocument> doc(createDocWithText(polishText));

        const QString kml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == polishText);
    }

    SECTION("Chinese characters round-trip") {
        QString chineseText = QString::fromUtf8("\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95");
        const std::unique_ptr<QTextDocument> doc(createDocWithText(chineseText));

        const QString kml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == chineseText);
    }

    SECTION("Emoji characters round-trip") {
        QString emojiText = QString::fromUtf8("Hello \xF0\x9F\x91\x8B world \xF0\x9F\x8C\x8D");
        const std::unique_ptr<QTextDocument> doc(createDocWithText(emojiText));

        const QString kml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == emojiText);
    }

    SECTION("Mixed scripts round-trip") {
        QString mixedText = QString::fromUtf8("English, Русский");
        const std::unique_ptr<QTextDocument> doc(createDocWithText(mixedText));

        const QString kml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == mixedText);
    }
}

TEST_CASE("KmlSerializer - Whitespace preservation", "[editor][kml_serializer][edge]") {
    const KmlSerializer serializer;
    SECTION("Leading spaces preserved") {
        const QString originalKml = "<kml><p>   Leading spaces</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == "   Leading spaces");
    }

    SECTION("Trailing spaces preserved") {
        const QString originalKml = "<kml><p>Trailing spaces   </p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == "Trailing spaces   ");
    }

    SECTION("Multiple internal spaces preserved") {
        const QString originalKml = "<kml><p>Multiple   spaces   here</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == "Multiple   spaces   here");
    }

    SECTION("Tabs preserved") {
        const QString originalKml = "<kml><p>Tab\there\tthere</p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(getPlainText(doc2.get()) == "Tab\there\tthere");
    }
}

// =============================================================================
// Options Tests
// =============================================================================

TEST_CASE("KmlSerializer - Indentation option", "[editor][kml_serializer][options]") {
    KmlSerializer serializer;

    SECTION("Default is not indented") {
        REQUIRE_FALSE(serializer.isIndented());
    }

    SECTION("Can enable indentation") {
        serializer.setIndented(true);
        REQUIRE(serializer.isIndented());
    }

    SECTION("Indented output contains newlines") {
        serializer.setIndented(true);
        const std::unique_ptr<QTextDocument> doc(createDocWithText("Hello"));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE(kml.contains("\n"));
    }

    SECTION("Non-indented output is compact") {
        serializer.setIndented(false);
        const std::unique_ptr<QTextDocument> doc(createDocWithText("Hello"));
        const QString kml = serializer.toKml(doc.get());

        // Should be single line (no newlines except possibly at end)
        const QString trimmed = kml.trimmed();
        REQUIRE_FALSE(trimmed.contains("\n"));
    }
}

// =============================================================================
// Block Serialization Tests
// =============================================================================

TEST_CASE("KmlSerializer - blockToKml", "[editor][kml_serializer][block]") {
    const KmlSerializer serializer;

    SECTION("Single block serialization without wrapper") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText("Block content");

        const QTextBlock block = doc.begin();
        QString blockKml = serializer.blockToKml(block);

        // blockToKml returns content without <p> wrapper
        REQUIRE(blockKml == "Block content");
        REQUIRE_FALSE(blockKml.contains("<p>"));
    }

    SECTION("Block with formatting") {
        QTextDocument doc;
        QTextCursor cursor(&doc);

        QTextCharFormat boldFmt;
        boldFmt.setFontWeight(QFont::Bold);
        cursor.insertText("bold", boldFmt);

        const QTextBlock block = doc.begin();
        const QString blockKml = serializer.blockToKml(block);

        REQUIRE(blockKml.contains("<b>bold</b>"));
    }

    SECTION("Invalid block returns empty string") {
        const QTextBlock invalidBlock;
        const QString blockKml = serializer.blockToKml(invalidBlock);

        REQUIRE(blockKml.isEmpty());
    }
}

// =============================================================================
// Serializer Reusability Tests
// =============================================================================

TEST_CASE("KmlSerializer - Serializer reusability", "[editor][kml_serializer][reuse]") {
    KmlSerializer serializer;

    SECTION("Serializer can serialize multiple documents") {
        const std::unique_ptr<QTextDocument> doc1(createDocWithText("First"));
        const QString kml1 = serializer.toKml(doc1.get());
        REQUIRE(kml1.contains("First"));

        const std::unique_ptr<QTextDocument> doc2(createDocWithText("Second"));
        const QString kml2 = serializer.toKml(doc2.get());
        REQUIRE(kml2.contains("Second"));

        // First result should still be valid
        REQUIRE(kml1.contains("First"));
    }

    SECTION("Options persist between serializations") {
        serializer.setIndented(true);

        const std::unique_ptr<QTextDocument> doc1(createDocWithText("First"));
        const QString kml1 = serializer.toKml(doc1.get());

        const std::unique_ptr<QTextDocument> doc2(createDocWithText("Second"));
        const QString kml2 = serializer.toKml(doc2.get());

        // Both should be indented
        REQUIRE(kml1.contains("\n"));
        REQUIRE(kml2.contains("\n"));
    }
}

// =============================================================================
// Performance Sanity Tests
// =============================================================================

TEST_CASE("KmlSerializer - Performance sanity", "[editor][kml_serializer][performance]") {
    const KmlSerializer serializer;
    SECTION("Serialize 100 paragraphs") {
        QTextDocument doc;
        QTextCursor cursor(&doc);

        for (int i = 0; i < 100; ++i) {
            if (i > 0) cursor.insertBlock();
            cursor.insertText(QString("Paragraph %1 with some text").arg(i));
        }

        const QString kml = serializer.toKml(&doc);

        REQUIRE_FALSE(kml.isEmpty());
        REQUIRE(kml.contains("<p>Paragraph 0"));
        REQUIRE(kml.contains("<p>Paragraph 99"));
    }

    SECTION("Round-trip 100 paragraphs") {
        QString originalKml = "<kml>";
        for (int i = 0; i < 100; ++i) {
            originalKml += QString("<p>Paragraph %1 with <b>bold</b> text</p>").arg(i);
        }
        originalKml += "</kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(blockCount(doc.get()) == blockCount(doc2.get()));
        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));
    }

    SECTION("Serialize large paragraph") {
        QString longText;
        for (int i = 0; i < 1000; ++i) {
            longText += QString("Word%1 ").arg(i);
        }

        const std::unique_ptr<QTextDocument> doc(createDocWithText(longText.trimmed()));
        const QString kml = serializer.toKml(doc.get());

        REQUIRE_FALSE(kml.isEmpty());
        REQUIRE(kml.contains("Word0"));
        REQUIRE(kml.contains("Word999"));
    }
}

// =============================================================================
// Formatting Combinations Tests
// =============================================================================

TEST_CASE("KmlSerializer - All formatting combinations", "[editor][kml_serializer][comprehensive]") {
    const KmlSerializer serializer;
    SECTION("All basic formats in one document") {
        const QString originalKml = R"(<kml>
            <p><b>Bold</b> <i>Italic</i> <u>Underline</u> <s>Strike</s></p>
            <p>H<sub>2</sub>O and x<sup>2</sup></p>
        </kml>)";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        REQUIRE(getPlainText(doc.get()) == getPlainText(doc2.get()));
    }

    SECTION("Nested formatting preserved") {
        const QString originalKml = "<kml><p><b><i>bold italic</i></b></p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt.fontWeight() == QFont::Bold);
        REQUIRE(fmt.fontItalic());
    }

    SECTION("Three-level nesting preserved") {
        const QString originalKml = "<kml><p><b><i><u>formatted</u></i></b></p></kml>";

        const LoadedKml doc = loadKml(originalKml);
        REQUIRE(doc != nullptr);

        const QString serializedKml = serializer.toKml(doc.get());

        const LoadedKml doc2 = loadKml(serializedKml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt.fontWeight() == QFont::Bold);
        REQUIRE(fmt.fontItalic());
        REQUIRE(fmt.fontUnderline());
    }
}

// =============================================================================
// Inline Style Round-Trip Tests (OpenSpec #00044A)
// =============================================================================

TEST_CASE("KmlSerializer - Alignment round-trip", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Center alignment survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextBlockFormat blockFmt;
        blockFmt.setAlignment(Qt::AlignHCenter);
        cursor.setBlockFormat(blockFmt);
        cursor.insertText("Centered text");

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("align=\"center\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(doc2->begin().blockFormat().alignment() == Qt::AlignHCenter);
        REQUIRE(getPlainText(doc2.get()) == "Centered text");
    }

    SECTION("Right alignment survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextBlockFormat blockFmt;
        blockFmt.setAlignment(Qt::AlignRight);
        cursor.setBlockFormat(blockFmt);
        cursor.insertText("Right text");

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("align=\"right\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(doc2->begin().blockFormat().alignment() == Qt::AlignRight);
    }

    SECTION("Justify alignment survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextBlockFormat blockFmt;
        blockFmt.setAlignment(Qt::AlignJustify);
        cursor.setBlockFormat(blockFmt);
        cursor.insertText("Justified text");

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("align=\"justify\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(doc2->begin().blockFormat().alignment() == Qt::AlignJustify);
    }

    SECTION("A paragraph without its own alignment has no attribute") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        cursor.insertText("Default text");

        const QString kml = serializer.toKml(&doc);
        REQUIRE_FALSE(kml.contains("align="));
    }

    SECTION("Left alignment set on purpose survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextBlockFormat blockFmt;
        blockFmt.setAlignment(Qt::AlignLeft);
        cursor.setBlockFormat(blockFmt);
        cursor.insertText("Left text");

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("align=\"left\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);
        REQUIRE(doc2->begin().blockFormat().intProperty(QTextFormat::BlockAlignment) == Qt::AlignLeft);
    }
}

TEST_CASE("KmlSerializer - Font family round-trip", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Custom font family survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontFamilies({"Courier New"});
        cursor.insertText("Monospace text", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("font=\"Courier New\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.fontFamilies().toStringList().contains("Courier New"));
    }

    SECTION("Bold with custom font — attributes on <b> tag") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        fmt.setFontFamilies({"Courier New"});
        cursor.insertText("Bold mono", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<b font=\"Courier New\">Bold mono</b>"));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.fontWeight() == QFont::Bold);
        REQUIRE(fmt2.fontFamilies().toStringList().contains("Courier New"));
    }
}

TEST_CASE("KmlSerializer - Font size round-trip", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Custom font size survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontPointSize(24);
        cursor.insertText("Big text", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("size=\"24\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.fontPointSize() == 24);
    }
}

TEST_CASE("KmlSerializer - Text color round-trip", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Red text color survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setForeground(QBrush(QColor("#ff0000")));
        cursor.insertText("Red text", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("color=\"#ff0000\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.foreground().color() == QColor("#ff0000"));
    }

    SECTION("Black text color is NOT emitted (default)") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setForeground(QBrush(QColor(Qt::black)));
        cursor.insertText("Black text", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE_FALSE(kml.contains("color="));
    }
}

TEST_CASE("KmlSerializer - Background color round-trip", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Yellow background survives round-trip") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setBackground(QBrush(QColor("#ffff00")));
        cursor.insertText("Highlighted", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("bg=\"#ffff00\""));

        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.background().color() == QColor("#ffff00"));
    }
}

TEST_CASE("KmlSerializer - Span wrapper for style-only text", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Text with color but no B/I/U/S uses <span>") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setForeground(QBrush(QColor("#ff0000")));
        cursor.insertText("Red text", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<span color=\"#ff0000\">Red text</span>"));
    }

    SECTION("Span with multiple attributes") {
        QTextDocument doc;
        QTextCursor cursor(&doc);
        QTextCharFormat fmt;
        fmt.setFontFamilies({"Arial"});
        fmt.setFontPointSize(18);
        fmt.setForeground(QBrush(QColor("#0000ff")));
        cursor.insertText("Styled", fmt);

        const QString kml = serializer.toKml(&doc);
        REQUIRE(kml.contains("<span"));
        REQUIRE(kml.contains("font=\"Arial\""));
        REQUIRE(kml.contains("size=\"18\""));
        REQUIRE(kml.contains("color=\"#0000ff\""));
        REQUIRE(kml.contains("</span>"));

        // Round-trip
        const LoadedKml doc2 = loadKml(kml);
        REQUIRE(doc2 != nullptr);

        const QTextCharFormat fmt2 = getFormatAt(doc2.get(), 0);
        REQUIRE(fmt2.fontFamilies().toStringList().contains("Arial"));
        REQUIRE(fmt2.fontPointSize() == 18);
        REQUIRE(fmt2.foreground().color() == QColor("#0000ff"));
    }
}

TEST_CASE("KmlSerializer - Small and all capitals and the letter spacing of <span>",
          "[editor][kml_serializer][roundtrip]") {
    // Format > Font: Small Caps, All Caps and the letter spacing in points
    const KmlSerializer serializer;
    QTextDocument doc;
    QTextCursor cursor(&doc);
    QTextCharFormat small;
    small.setFontCapitalization(QFont::SmallCaps);
    cursor.insertText("Small", small);
    QTextCharFormat all;
    all.setFontCapitalization(QFont::AllUppercase);
    all.setProperty(KmlPropLetterSpacing, 1.5);
    cursor.insertText("All", all);
    QTextCharFormat condensed;
    condensed.setFontWeight(QFont::Bold);
    condensed.setProperty(KmlPropLetterSpacing, -0.75);
    cursor.insertText("Tight", condensed);

    const QString kml = serializer.toKml(&doc);
    CHECK(kml.contains(QStringLiteral("<span caps=\"small\">Small</span>")));
    CHECK(kml.contains(QStringLiteral("<span caps=\"all\" spacing=\"1.5\">All</span>")));
    CHECK(kml.contains(QStringLiteral("<b spacing=\"-0.75\">Tight</b>")));

    const LoadedKml loaded = loadKml(kml);
    REQUIRE(loaded != nullptr);
    CHECK(getFormatAt(loaded.get(), 0).fontCapitalization() == QFont::SmallCaps);
    CHECK_FALSE(getFormatAt(loaded.get(), 0).hasProperty(KmlPropLetterSpacing));
    CHECK(getFormatAt(loaded.get(), 5).fontCapitalization() == QFont::AllUppercase);
    CHECK(getFormatAt(loaded.get(), 5).doubleProperty(KmlPropLetterSpacing) == 1.5);
    CHECK(getFormatAt(loaded.get(), 8).doubleProperty(KmlPropLetterSpacing) == -0.75);
    CHECK(getFormatAt(loaded.get(), 8).fontWeight() == QFont::Bold);

    SECTION("A spacing out of its range is brought into it; an unknown caps is ignored") {
        const LoadedKml odd = loadKml(QStringLiteral(
            "<kml><p><span spacing=\"500\" caps=\"title\">Wide</span>"
            "<span spacing=\"x\">Plain</span></p></kml>"));
        REQUIRE(odd != nullptr);
        CHECK(getFormatAt(odd.get(), 0).doubleProperty(KmlPropLetterSpacing) == MAX_LETTER_SPACING);
        CHECK(getFormatAt(odd.get(), 0).fontCapitalization() == QFont::MixedCase);
        CHECK_FALSE(getFormatAt(odd.get(), 4).hasProperty(KmlPropLetterSpacing));
    }
}

TEST_CASE("KmlSerializer - Backward compatibility", "[editor][kml_serializer][roundtrip][00044A]") {
    const KmlSerializer serializer;

    SECTION("Old KML without style attributes loads correctly") {
        const QString oldKml = "<kml><p><b>bold</b> and <i>italic</i></p></kml>";

        const LoadedKml doc = loadKml(oldKml);
        REQUIRE(doc != nullptr);
        REQUIRE(getPlainText(doc.get()) == "bold and italic");

        const QTextCharFormat fmtBold = getFormatAt(doc.get(), 0);
        REQUIRE(fmtBold.fontWeight() == QFont::Bold);

        const QTextCharFormat fmtItalic = getFormatAt(doc.get(), 9);
        REQUIRE(fmtItalic.fontItalic());
    }

    SECTION("Old KML without align attribute loads without errors") {
        const QString oldKml = "<kml><p>No alignment</p><p>Second paragraph</p></kml>";

        const LoadedKml doc = loadKml(oldKml);
        REQUIRE(doc != nullptr);
        REQUIRE(blockCount(doc.get()) == 2);
        REQUIRE(getPlainText(doc.get()).contains("No alignment"));
    }

    SECTION("Mixed old and new KML tags") {
        const QString mixedKml =
            R"(<kml><p><b>old bold</b></p><p align="center"><b font="Arial">new styled</b></p></kml>)";

        const LoadedKml doc = loadKml(mixedKml);
        REQUIRE(doc != nullptr);
        REQUIRE(blockCount(doc.get()) == 2);

        // First paragraph: plain bold
        const QTextCharFormat fmt1 = getFormatAt(doc.get(), 0);
        REQUIRE(fmt1.fontWeight() == QFont::Bold);

        // Second paragraph: centered, bold with font
        const QTextBlock block2 = doc->begin().next();
        REQUIRE(block2.blockFormat().alignment() == Qt::AlignHCenter);

        const int pos2 = block2.position();
        const QTextCharFormat fmt2 = getFormatAt(doc.get(), pos2);
        REQUIRE(fmt2.fontWeight() == QFont::Bold);
        REQUIRE(fmt2.fontFamilies().toStringList().contains("Arial"));
    }
}

}  // namespace kalahari::editor
