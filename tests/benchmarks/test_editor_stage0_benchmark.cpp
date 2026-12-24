// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_editor_stage0_benchmark.cpp
/// @brief Editor benchmark on a ~150k-word document (written in Stage 0, kept up to date)
///
/// Hidden from the normal suite (tag [.]). Run explicitly:
///   build-windows\bin\kalahari-tests.exe "[benchmark][stage0]"
///
/// Results are printed (Catch2 WARN) as a Markdown table and also written to
/// stage0_benchmark_results.md in the current directory (override with the
/// KALAHARI_BENCH_OUT environment variable).
///
/// The copy step builds the clipboard data without putting it on the system clipboard,
/// so a run leaves the user's clipboard alone.
///
/// Every timing goes through the real BookEditor entry points. Painting is measured with
/// QWidget::render() into a QPixmap, which calls BookEditor::paintEvent() without showing
/// a window. Since Stage 2 a load, a width or a font change leaves the paragraphs waiting
/// for layout: the paint lays out the ones it shows, a background pass the others (here
/// run at once with layoutPendingBlocks(), as there is no event loop).
///
/// The document has headings, dialog in the style Dialogue and scene breaks, and the editor
/// the paragraph styles of the base book type, as a chapter of a book in the program.
///
/// The benchmark of tables ("[benchmark][tables]", results in tables_benchmark_results.md)
/// takes the same chapter with a table every 200 paragraphs and a long table in the middle:
/// loading, the pages (the header rows repeated, a row higher than a page split), typing in a
/// cell, and the commands of the Table menu.
///
/// The benchmark of notes ("[benchmark][footnotes]", results in footnotes_benchmark_results.md)
/// takes the chapter with a footnote at the end of every 5th paragraph and an endnote of every
/// 50th: loading, the footnotes under their paragraphs and at the bottom of the pages, typing
/// before a note, a new note at the start (all the numbers after it change), copying all of it
/// and pasting its HTML.
///
/// The benchmark of Find in Book ("[benchmark][search]", results in
/// find_in_book_benchmark_results.md) takes the chapter with the same notes: reading it closed
/// (its KML) and open (its editor's document) as the search reads it, the searches with each
/// option, the lines around the matches the Search panel lists, and Replace All in Book in a
/// closed chapter and in an open one, with its undo.
///
/// The benchmark of Chapter Break ("[benchmark][chapterbreak]", results in
/// chapter_break_benchmark_results.md) splits the chapter with the same notes in the middle:
/// in the editor (the text from the cursor as KML, taken away, and back with its undo), and as
/// the whole command in a book, with its saving, the tab of the new text and Undo.
///
/// The benchmark of fields ("[benchmark][fields]", results in fields_benchmark_results.md)
/// takes the chapter with the same notes and a field at the end of every 20th paragraph (the
/// page, the page count, the date, the words, the book's title, in turn): loading, the book's
/// values given, the text brought to the front, typing before a field, the word count after
/// a pause, the page view with the numbers of the pages, copying it as text and saving it.

#include "kalahari_tests/benchmarks/test_document_generator.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/built_in_book_types.h"
#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/clipboard_handler.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/kalahari_text_document_layout.h>
#include <kalahari/editor/kml_document_model.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/search_engine.h>
#include <kalahari/editor/table_editing.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_places.h>
#include <kalahari/editor/text_sorting.h>
#include <kalahari/editor/text_tables.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/editor/viewport_manager.h>
#include <kalahari/gui/book_search_coordinator.h>
#include <kalahari/gui/chapter_break_coordinator.h>
#include <kalahari/gui/panels/search_panel.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QPixmap>
#include <QScreen>
#include <QTextDocument>
#include <QTextStream>
#include <QTextTable>
#include <QWheelEvent>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// After windows.h: the Windows headers below need its types
#include <psapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "psapi.lib")
#endif
#elif defined(Q_OS_LINUX)
#include <unistd.h>
#endif

namespace kalahari::editor {

using benchmarks::TestDocumentGenerator;
using gui::BookSearchCoordinator;
using gui::ChapterBreakCoordinator;
using gui::chapterBreakTitle;
using gui::SearchPanelHit;
using gui::shownSearchHit;
using test::LaidOutBlockCounter;
using test::OpenNovel;
using test::resizeWidget;
using test::Window;

namespace {

struct BenchRow {
    QString operation;
    double ms;
    QString note = {};  ///< Empty: nothing to add to the time
};

double timeMs(const std::function<void()>& fn) {
    QElapsedTimer timer;
    timer.start();
    fn();
    return static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
}

QString generateKml(int words) {
    TestDocumentGenerator::Config config;
    config.targetWordCount = words;
    TestDocumentGenerator generator(config);
    return generator.generateKml();
}

/// The paragraph styles of the base book type, which every book type of the program uses
const ParagraphStyleSet& bookStyles() {
    static const ParagraphStyleSet styles = [] {
        kalahari::core::BookTypeRegistry registry;
        registry.load({test::builtInBookTypes()});
        return ParagraphStyleSet::fromPackage(
            registry.paragraphStyles(QString::fromLatin1(kalahari::core::ProjectManager::BASE_PACKAGE)),
            QStringLiteral("pl"));
    }();
    return styles;
}

/// Show or hide the formatting marks (View > Show Formatting Marks)
void showFormattingMarks(BookEditor& editor, bool show) {
    EditorAppearance appearance = editor.appearance();
    appearance.showFormattingMarks = show;
    editor.setAppearance(appearance);
}

void paint(QWidget& widget) {
    QPixmap target(widget.size());
    widget.render(&target);
}

/// How many paints the mean time of a paint is taken from
constexpr int PAINT_REPEATS = 10;

/// The mean time of one paint of the widget, in milliseconds
double meanPaintMs(QWidget& widget) {
    const double totalMs = timeMs([&] {
        for (int i = 0; i < PAINT_REPEATS; ++i) {
            paint(widget);
        }
    });
    return totalMs / PAINT_REPEATS;
}

KalahariTextDocumentLayout* layoutOf(const BookEditor& editor) {
    return qobject_cast<KalahariTextDocumentLayout*>(editor.textDocument()->documentLayout());
}

/// Memory the process holds in RAM, in MB (-1 where the platform is not covered)
double residentMemoryMb() {
#if defined(Q_OS_WIN)
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) != FALSE) {
        return static_cast<double>(counters.WorkingSetSize) / (1024.0 * 1024.0);
    }
#elif defined(Q_OS_LINUX)
    QFile statm(QStringLiteral("/proc/self/statm"));
    if (statm.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> fields = statm.readAll().split(' ');
        if (fields.size() > 1) {
            return fields[1].toDouble() * static_cast<double>(sysconf(_SC_PAGESIZE)) /
                   (1024.0 * 1024.0);
        }
    }
#endif
    return -1.0;
}

void typeChar(QWidget& widget, QChar c) {
    QKeyEvent press(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QString(c));
    QCoreApplication::sendEvent(&widget, &press);
}

void report(const std::vector<BenchRow>& rows, const QStringList& header,
            const QString& defaultPath = QStringLiteral("stage0_benchmark_results.md")) {
    QString out;
    QTextStream s(&out);
    for (const auto& line : header) {
        s << line << "\n";
    }
    s << "\n| Operacja | Czas [ms] | Uwagi |\n|---|---:|---|\n";
    for (const auto& r : rows) {
        s << "| " << r.operation << " | " << QString::number(r.ms, 'f', 1) << " | " << r.note
          << " |\n";
    }
    s.flush();

    WARN(out.toStdString());  // Catch2 always prints WARN messages

    QString path = qEnvironmentVariable("KALAHARI_BENCH_OUT");
    if (path.isEmpty()) {
        path = defaultPath;
    }
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        file.write(out.toUtf8());
    }
}

/// The configuration and the screen, the first lines of a report
QStringList reportHeader() {
    QStringList header;
#ifdef NDEBUG
    header << QStringLiteral("Konfiguracja: Release");
#else
    header << QStringLiteral("Konfiguracja: Debug (czasy zawyżone względem Release)");
#endif
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        header << QStringLiteral("Ekran: physicalDotsPerInch=%1, logicalDotsPerInch=%2, "
                                 "devicePixelRatio=%3")
                      .arg(screen->physicalDotsPerInch(), 0, 'f', 1)
                      .arg(screen->logicalDotsPerInch(), 0, 'f', 1)
                      .arg(screen->devicePixelRatio(), 0, 'f', 2);
    }
    return header;
}

/// A table of KML: a header row and @p rows rows of four cells (a name, a description of two
/// paragraphs, a date and a number); with @p tallRow, a row of a cell of 120 paragraphs, higher
/// than a page
QString tableKml(int rows, int number, bool tallRow) {
    QString kml = QStringLiteral("<table><col width=\"20%\"/><col width=\"50%\"/>"
                                 "<col width=\"15%\"/><col width=\"15%\"/>"
                                 "<tr><th><p>Postać</p></th><th><p>Opis</p></th>"
                                 "<th><p>Data</p></th><th><p>Liczba</p></th></tr>");
    for (int row = 0; row < rows; ++row) {
        const int value = ((row * 7919) + (number * 31)) % 1000;
        kml += QStringLiteral("<tr><td><p>Postać %1</p></td><td><p>Opis postaci %1, która "
                              "pojawia się w rozdziale i ma swoją rolę w opowieści.</p>"
                              "<p>Drugi akapit opisu.</p></td><td><p>%2.%3.2026</p></td>"
                              "<td><p>%4</p></td></tr>")
                   .arg(value)
                   .arg((row % 28) + 1)
                   .arg((row % 12) + 1)
                   .arg(value * 3);
        if (tallRow && row == rows / 2) {
            kml += QStringLiteral("<tr><td><p>Wysoki wiersz</p></td><td>") +
                   QStringLiteral("<p>Akapit wysokiego wiersza, który nie mieści się na stronie.</p>")
                       .repeated(120) +
                   QStringLiteral("</td><td><p>1.1.2026</p></td><td><p>1</p></td></tr>");
        }
    }
    return kml + QStringLiteral("</table>");
}

/// The chapter with a table of 12 rows after every 200th paragraph, and one of @p longRows rows
/// (with a row higher than a page) in the middle; @p tables gets their number
QString withTables(const QString& kml, int longRows, int* tables) {
    const QString end = QStringLiteral("</p>");
    const qsizetype total = kml.count(end);
    QString result;
    result.reserve(kml.size() * 3 / 2);
    qsizetype from = 0;
    qsizetype paragraph = 0;
    int count = 0;
    for (qsizetype at = kml.indexOf(end); at >= 0; at = kml.indexOf(end, from)) {
        const qsizetype after = at + end.size();
        result += QStringView(kml).mid(from, after - from);
        from = after;
        ++paragraph;
        if (paragraph == total / 2) {
            result += tableKml(longRows, count++, true);
        } else if (paragraph % 200 == 0) {
            result += tableKml(12, count++, false);
        }
    }
    result += QStringView(kml).mid(from);
    *tables = count;
    return result;
}

/// The chapter with a footnote at the end of every 5th paragraph and an endnote at the end of
/// every 50th; @p notes gets their number
QString withNotes(const QString& kml, int* notes) {
    const QString end = QStringLiteral("</p>");
    QString result;
    result.reserve(kml.size() * 5 / 4);
    qsizetype from = 0;
    int paragraph = 0;
    int count = 0;
    for (qsizetype at = kml.indexOf(end); at >= 0; at = kml.indexOf(end, from)) {
        result += QStringView(kml).mid(from, at - from);
        ++paragraph;
        if (paragraph % 50 == 0) {
            result += QStringLiteral("<endnote id=\"e%1\">Przypis końcowy %1, ze źródłem i "
                                     "rokiem wydania.</endnote>")
                          .arg(count++);
        } else if (paragraph % 5 == 0) {
            result += QStringLiteral("<footnote id=\"f%1\">Przypis %1 objaśnia słowo z akapitu "
                                     "i podaje <i>tytuł</i> dzieła, z którego pochodzi.</footnote>")
                          .arg(count++);
        }
        result += end;
        from = at + end.size();
    }
    result += QStringView(kml).mid(from);
    *notes = count;
    return result;
}

/// The chapter with a field at the end of every 20th paragraph: the page, the page count, the
/// date, the words and the book's title, in turn; @p fields gets their number
QString withFields(const QString& kml, int* fields) {
    static const QStringList FIELDS = {
        QStringLiteral(" (s. <field type=\"page\"/>)"),
        QStringLiteral(" (z <field type=\"pages\"/>)"),
        QStringLiteral(" <field type=\"date\" format=\"short\"/>"),
        QStringLiteral(" (<field type=\"words\"/> słów)"),
        QStringLiteral(" – <field type=\"book-title\"/>")};
    const QString end = QStringLiteral("</p>");
    QString result;
    result.reserve(kml.size() * 21 / 20);
    qsizetype from = 0;
    int paragraph = 0;
    int count = 0;
    for (qsizetype at = kml.indexOf(end); at >= 0; at = kml.indexOf(end, from)) {
        result += QStringView(kml).mid(from, at - from);
        if (++paragraph % 20 == 0) {
            result += FIELDS.at(count++ % FIELDS.size());
        }
        result += end;
        from = at + end.size();
    }
    result += QStringView(kml).mid(from);
    *fields = count;
    return result;
}

/// The first paragraph from the given one on with a field
int paragraphWithField(const BookEditor& editor, int from) {
    for (QTextBlock block = editor.textDocument()->findBlockByNumber(from); block.isValid();
         block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (textFieldOf(it.fragment().charFormat())) {
                return block.blockNumber();
            }
        }
    }
    return from;
}

/// The position of the first field of @p type; -1: none
int firstField(const BookEditor& editor, FieldType type) {
    for (QTextBlock block = editor.textDocument()->begin(); block.isValid(); block = block.next()) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (const std::optional<TextField> field = textFieldOf(it.fragment().charFormat());
                field && field->type == type) {
                return it.fragment().position();
            }
        }
    }
    return -1;
}

/// The first paragraph from the given one on with a note
int paragraphWithNote(const BookEditor& editor, int from) {
    for (QTextBlock block = editor.textDocument()->findBlockByNumber(from); block.isValid();
         block = block.next()) {
        if (hasNotes(block)) {
            return block.blockNumber();
        }
    }
    return from;
}

/// The first table with at least @p rows rows
QTextTable* tableWithRows(const BookEditor& editor, int rows) {
    for (QTextBlock block = editor.textDocument()->begin(); block.isValid(); block = block.next()) {
        if (QTextTable* table = tableOf(block); table != nullptr && table->rows() >= rows) {
            return table;
        }
    }
    return nullptr;
}

/// The first paragraph from the given one on that is not in a table
int paragraphOutsideTables(const BookEditor& editor, int from) {
    for (QTextBlock block = editor.textDocument()->findBlockByNumber(from); block.isValid();
         block = block.next()) {
        if (tableOf(block) == nullptr && block.length() > 1) {
            return block.blockNumber();
        }
    }
    return from;
}

/// The place of the start of a cell, for the cursor
CursorPosition cellPlace(const QTextTable& table, int row, int column) {
    const QTextBlock block = table.document()->findBlock(table.cellAt(row, column).firstPosition());
    return {.paragraph = block.blockNumber(), .offset = 0};
}

}  // anonymous namespace

TEST_CASE("Stage0 benchmark: editor operations on a 150k-word document",
          "[.][benchmark][stage0]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();

    // -------------------------------------------------------------------------
    // 1. Load scaling: fromKml at growing sizes (quadratic => ~4x per 2x)
    // -------------------------------------------------------------------------
    // Memory is taken before the first document: memory a document frees stays with the
    // process and is reused by the next one, so a later baseline would hide it
    const double memoryBefore = residentMemoryMb();
    double memoryLoaded = -1.0;
    for (const int words : {25000, 50000, 100000, 150000}) {
        const QString kml = generateKml(words);

        KmlDocumentModel model;
        const double parseMs = timeMs([&] { model.loadKml(kml); });

        BookEditor editor;
        resizeWidget(editor, QSize(1000, 800));
        editor.setParagraphStyles(bookStyles());
        const double loadMs = timeMs([&] { editor.fromKml(kml); });
        const double firstPaintMs = timeMs([&] { paint(editor); });
        const double restMs = timeMs([&] { layoutOf(editor)->layoutPendingBlocks(); });
        if (words == 150000) {
            memoryLoaded = residentMemoryMb();
        }

        rows.push_back(
            {.operation = QStringLiteral("fromKml – %1k słów").arg(words / 1000),
             .ms = loadMs,
             .note = QStringLiteral("%1 akapitów; w tym parsowanie KmlDocumentModel %2 ms; "
                                    "pierwszy paintEvent %3 ms; łamanie reszty w tle %4 ms")
                         .arg(editor.paragraphCount())
                         .arg(parseMs, 0, 'f', 1)
                         .arg(firstPaintMs, 0, 'f', 1)
                         .arg(restMs, 0, 'f', 1)});
    }
    rows.push_back(
        {.operation = QStringLiteral("Pamięć zajęta przez rozdział 150k słów (wczytany i złamany "
                                     "w całości)"),
         .ms = memoryLoaded - memoryBefore,
         .note = QStringLiteral("MB, a nie ms; proces przed wczytaniem %1 MB, potem %2 MB")
                     .arg(memoryBefore, 0, 'f', 0)
                     .arg(memoryLoaded, 0, 'f', 0)});

    // -------------------------------------------------------------------------
    // 2. Operations on the full 150k document
    // -------------------------------------------------------------------------
    const QString kml = generateKml(150000);
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    editor.fromKml(kml);
    KalahariTextDocumentLayout* layout = layoutOf(editor);
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 znaków; w tym %4 nagłówków, "
                             "%5 akapitów w stylu Dialog i %6 podziałów sceny")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(editor.characterCount())
                  .arg(kml.count(QStringLiteral("<h2>")))
                  .arg(kml.count(QStringLiteral("style=\"dialogue\"")))
                  .arg(kml.count(QStringLiteral("<scene-break/>")));

    rows.push_back({.operation = QStringLiteral("Ctrl+End zaraz po wczytaniu (+ paintEvent)"),
                    .ms = timeMs([&] {
                        editor.moveCursorToDocEnd();
                        paint(editor);
                    }),
                    .note = QStringLiteral("akapitów czekających na złamanie: %1")
                        .arg(layout->pendingBlockCount())});
    editor.moveCursorToDocStart();
    layout->layoutPendingBlocks();  // what the background pass does after a load
    paint(editor);  // warm-up
    rows.push_back({.operation = QStringLiteral("paintEvent – Continuous (średnio z 10)"),
                    .ms = meanPaintMs(editor)});

    // View > Show Formatting Marks: drawn over the text, the lines stay as they are
    {
        const LaidOutBlockCounter laidOut(editor);
        rows.push_back({.operation = QStringLiteral(
                            "Pokazanie znaków formatowania (Ctrl+Shift+8) + paintEvent"),
                        .ms = timeMs([&] {
                            showFormattingMarks(editor, true);
                            paint(editor);
                        }),
                        .note = QStringLiteral("złamanych akapitów: %1").arg(laidOut.count())});
        rows.push_back({.operation = QStringLiteral(
                            "paintEvent ze znakami formatowania – Continuous (średnio z 10)"),
                        .ms = meanPaintMs(editor),
                        .note = QStringLiteral("porównaj z Continuous bez znaków")});
        showFormattingMarks(editor, false);
        paint(editor);
    }

    // Format > Text Style: one paragraph (Alt+1), and the whole text at once
    {
        const int middleParagraph = static_cast<int>(editor.paragraphCount() / 2);
        editor.setCursorPosition({.paragraph = middleParagraph, .offset = 0});
        rows.push_back(
            {.operation = QStringLiteral("Nagłówek 1 dla akapitu w środku (Alt+1) + paintEvent"),
             .ms = timeMs([&] {
                 editor.applyParagraphStyle(QStringLiteral("heading_1"));
                 paint(editor);
             })});
        CHECK(editor.currentParagraphStyle() == QStringLiteral("heading_1"));
        editor.undo();
        editor.selectAll();
        rows.push_back({.operation = QStringLiteral(
                            "Styl Cytat dla całego tekstu (Ctrl+A, Format > Styl tekstu)"),
                        .ms = timeMs([&] { editor.applyParagraphStyle(QStringLiteral("quote")); }),
                        .note = QStringLiteral("jeden krok cofania")});
        CHECK(editor.currentParagraphStyle() == QStringLiteral("quote"));
        rows.push_back({.operation = QStringLiteral("paintEvent po zmianie stylu całego tekstu"),
                        .ms = timeMs([&] { paint(editor); })});
        rows.push_back(
            {.operation = QStringLiteral("Łamanie pozostałych akapitów po zmianie stylu"),
             .ms = timeMs([&] { layout->layoutPendingBlocks(); })});
        rows.push_back(
            {.operation = QStringLiteral("Cofnięcie zmiany stylu całego tekstu (Ctrl+Z)"),
             .ms = timeMs([&] { editor.undo(); })});
        editor.clearSelection();
        editor.moveCursorToDocStart();
        paint(editor);
        layout->layoutPendingBlocks();
    }

    // Resize (width change): applied at once; the paint lays out what it shows
    {
        const LaidOutBlockCounter laidOut(editor);
        const double ms = timeMs([&] { resizeWidget(editor, QSize(1200, 800)); });
        rows.push_back({.operation = QStringLiteral("Zmiana szerokości 1000→1200 px"), .ms = ms,
                        .note = QStringLiteral("złamanych akapitów: %1").arg(laidOut.count())});
        rows.push_back(
            {.operation = QStringLiteral("paintEvent po zmianie szerokości"),
             .ms = timeMs([&] { paint(editor); }),
             .note = QStringLiteral("złamanych akapitów łącznie: %1").arg(laidOut.count())});
        rows.push_back(
            {.operation = QStringLiteral("Łamanie pozostałych akapitów (cała praca tła)"),
             .ms = timeMs([&] { layout->layoutPendingBlocks(); }),
             .note = QStringLiteral("tło dzieli ją na kroki po 4 ms")});
    }

    // Zoom in Continuous mode
    {
        const LaidOutBlockCounter laidOut(editor);
        const double ms = timeMs([&] { editor.setZoomFactor(1.25); });
        rows.push_back({.operation = QStringLiteral("Zmiana powiększenia 100→125% (Continuous)"),
                        .ms = ms,
                        .note = QStringLiteral("złamanych akapitów: %1").arg(laidOut.count())});
        rows.push_back(
            {.operation = QStringLiteral("paintEvent po zmianie powiększenia"),
             .ms = timeMs([&] { paint(editor); }),
             .note = QStringLiteral("złamanych akapitów łącznie: %1").arg(laidOut.count())});
        rows.push_back(
            {.operation = QStringLiteral("Łamanie pozostałych akapitów (cała praca tła)"),
             .ms = timeMs([&] { layout->layoutPendingBlocks(); })});
        editor.setZoomFactor(1.0);
        paint(editor);
        layout->layoutPendingBlocks();
    }

    // Ctrl+wheel zoom: five notches in a row, each applied and painted at once
    {
        const LaidOutBlockCounter laidOut(editor);
        const double wheelMs = timeMs([&] {
            for (int notch = 0; notch < 5; ++notch) {
                QWheelEvent wheel(QPointF(100, 100), QPointF(100, 100), QPoint(), QPoint(0, 120),
                                  Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(&editor, &wheel);
                paint(editor);
            }
        });
        rows.push_back({.operation = QStringLiteral(
                            "Ctrl+kółko – 5 ząbków, paintEvent po każdym (Continuous)"),
                        .ms = wheelMs,
                        .note = QStringLiteral("złamanych akapitów: %1").arg(laidOut.count())});
        editor.setZoomFactor(1.0);
        paint(editor);
        layout->layoutPendingBlocks();
    }

    // Typing 100 characters in the middle of the document
    const QString typed = QStringLiteral("lorem ipsum dolor sit amet ").repeated(4).left(100);
    auto typeHundred = [&](bool withPaint) {
        return timeMs([&] {
            for (const QChar c : typed) {
                typeChar(editor, c);
                if (withPaint) {
                    paint(editor);
                }
            }
        });
    };
    const int middle = static_cast<int>(editor.paragraphCount() / 2);

    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    rows.push_back({.operation = QStringLiteral("Wpisanie 100 znaków – Continuous (bez malowania)"),
                    .ms = typeHundred(false)});
    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    {
        const double ms = typeHundred(true);
        rows.push_back({.operation = QStringLiteral(
                            "Wpisanie 100 znaków – Continuous (z paintEvent po każdym)"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    editor.setViewMode(ViewMode::Page);
    rows.push_back(
        {.operation = QStringLiteral("Przełączenie na Page + pierwszy paintEvent (paginacja)"),
         .ms = timeMs([&] { paint(editor); }),
         .note = QStringLiteral("nagłówki nie zostają same u dołu strony")});
    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    const size_t paragraphsBefore = editor.paragraphCount();
    rows.push_back(
        {.operation = QStringLiteral("Podział strony w środku (Ctrl+Enter) + paintEvent – Page"),
         .ms = timeMs([&] {
             editor.insertTextObject(TextObject::PageBreak);
             paint(editor);
         }),
         .note = QStringLiteral("strony za nim przesuwają się")});
    CHECK(editor.paragraphCount() == paragraphsBefore + 1);
    editor.undo();
    CHECK(editor.paragraphCount() == paragraphsBefore);
    paint(editor);
    showFormattingMarks(editor, true);
    paint(editor);
    rows.push_back(
        {.operation = QStringLiteral("paintEvent ze znakami formatowania – Page (średnio z 10)"),
         .ms = meanPaintMs(editor)});
    showFormattingMarks(editor, false);
    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    rows.push_back({.operation = QStringLiteral("Wpisanie 100 znaków – Page (bez malowania)"),
                    .ms = typeHundred(false)});
    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    {
        const double ms = typeHundred(true);
        rows.push_back(
            {.operation = QStringLiteral("Wpisanie 100 znaków – Page (z paintEvent po każdym)"),
             .ms = ms,
             .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }
    editor.setViewMode(ViewMode::Continuous);
    paint(editor);

    // Scroll to the end
    rows.push_back({.operation = QStringLiteral("Przewinięcie na koniec (scrollTo + paintEvent)"),
                    .ms = timeMs([&] {
                        editor.scrollTo(1.0e12);
                        paint(editor);
                    })});
    rows.push_back({.operation = QStringLiteral("Ctrl+End (kursor na koniec + paintEvent)"),
                    .ms = timeMs([&] {
                        editor.scrollTo(0.0);
                        editor.moveCursorToDocEnd();
                        paint(editor);
                    })});

    // ViewportManager linear scans (same document, standalone manager)
    {
        ViewportManager vm;
        vm.setViewportSize(editor.size());
        vm.setDocument(editor.textDocument());
        const size_t last = editor.paragraphCount() - 1;
        double sink = 0.0;
        const double yMs = timeMs([&] {
            for (int i = 0; i < 100; ++i) {
                sink += vm.paragraphY(last);
            }
        });
        const double total = vm.totalDocumentHeight();
        const double atMs = timeMs([&] {
            for (int i = 0; i < 100; ++i) {
                sink += static_cast<double>(vm.paragraphAtY(total - 1.0));
            }
        });
        const double scrollMs = timeMs([&] { vm.setScrollPosition(total); });
        rows.push_back({.operation = QStringLiteral("ViewportManager::paragraphY(ostatni) ×100"),
                        .ms = yMs,
                        .note = QStringLiteral("%1 ms/wywołanie").arg(yMs / 100.0, 0, 'f', 3)});
        rows.push_back({.operation = QStringLiteral("ViewportManager::paragraphAtY(koniec) ×100"),
                        .ms = atMs,
                        .note = QStringLiteral("%1 ms/wywołanie").arg(atMs / 100.0, 0, 'f', 3)});
        rows.push_back({.operation = QStringLiteral("ViewportManager::setScrollPosition(koniec)"),
                        .ms = scrollMs,
                        .note = QStringLiteral("updateVisibleRange skanuje od początku")});
        CHECK(sink > 0.0);
    }

    // Distraction-free painting (word count on every paint?)
    editor.scrollTo(0.0);
    editor.setDistractionFree(true);
    paint(editor);
    rows.push_back({.operation = QStringLiteral("paintEvent – DistractionFree (średnio z 10)"),
                    .ms = meanPaintMs(editor),
                    .note = QStringLiteral("porównaj z Continuous")});
    editor.setDistractionFree(false);

    // Search highlights: a very common letter gives many thousands of matches
    {
        editor.showFind();  // creates the search engine, as Ctrl+F does
        SearchEngine* search = editor.searchEngine();
        search->setSearchText(QStringLiteral("a"));
        int matchCount = 0;
        const double searchMs = timeMs([&] { matchCount = search->totalMatchCount(); });
        rows.push_back({.operation = QStringLiteral("Wyszukanie „a” (lista wszystkich trafień)"),
                        .ms = searchMs,
                        .note = QStringLiteral("%1 trafień").arg(matchCount)});
        paint(editor);
        rows.push_back(
            {.operation = QStringLiteral("paintEvent z wyróżnieniem wyników wyszukiwania"),
             .ms = timeMs([&] { paint(editor); })});
        editor.hideFindReplace();
        paint(editor);
    }

    // Select All + copy: the clipboard data (KML, HTML, text) is the work, putting it on
    // the system clipboard would overwrite what the user has there
    rows.push_back(
        {.operation = QStringLiteral("Select All"), .ms = timeMs([&] { editor.selectAll(); })});
    rows.push_back(
        {.operation = QStringLiteral("Copy (cały dokument)"),
         .ms = timeMs([&] { static_cast<void>(editor.createMimeDataFromSelection()); }),
         .note = QStringLiteral("dane dla schowka (KML, HTML, tekst), bez zapisu do schowka")});
    rows.push_back({.operation = QStringLiteral("paintEvent z zaznaczonym całym dokumentem"),
                    .ms = timeMs([&] { paint(editor); })});

    // Replacing the whole text as one edit (restoring a snapshot), and undoing it
    editor.clearSelection();
    rows.push_back({.operation = QStringLiteral("Podmiana całej treści (replaceWithKml)"),
                    .ms = timeMs([&] { editor.replaceWithKml(kml); }),
                    .note = QStringLiteral("jeden krok cofania")});
    rows.push_back({.operation = QStringLiteral("paintEvent po podmianie"),
                    .ms = timeMs([&] { paint(editor); })});
    rows.push_back({.operation = QStringLiteral("Cofnięcie podmiany (Ctrl+Z)"),
                    .ms = timeMs([&] { editor.undo(); })});
    rows.push_back({.operation = QStringLiteral("Ponowienie podmiany (Ctrl+Y)"),
                    .ms = timeMs([&] { editor.redo(); })});

    report(rows, header);
    CHECK(editor.paragraphCount() > 0);
}

TEST_CASE("Tables benchmark: the Table menu on a 150k-word chapter with tables",
          "[.][benchmark][tables]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();
    constexpr int LONG_ROWS = 400;

    // -------------------------------------------------------------------------
    // 1. Loading
    // -------------------------------------------------------------------------
    int tables = 0;
    const QString kml = withTables(generateKml(150000), LONG_ROWS, &tables);
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    const double loadMs = timeMs([&] { editor.fromKml(kml); });
    const double firstPaintMs = timeMs([&] { paint(editor); });
    KalahariTextDocumentLayout* layout = layoutOf(editor);
    const double restMs = timeMs([&] { layout->layoutPendingBlocks(); });
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów (z akapitami komórek), %3 tabel: po "
                             "12 wierszy co 200 akapitów i jedna z %4 wierszami, a w niej wiersz "
                             "wyższy od strony (komórka ze 120 akapitami)")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(tables)
                  .arg(LONG_ROWS);
    rows.push_back({.operation = QStringLiteral("fromKml – 150k słów z tabelami"), .ms = loadMs,
                    .note = QStringLiteral("pierwszy paintEvent %1 ms; łamanie reszty w tle %2 ms")
                        .arg(firstPaintMs, 0, 'f', 1)
                        .arg(restMs, 0, 'f', 1)});

    QTextTable* big = tableWithRows(editor, LONG_ROWS);
    REQUIRE(big != nullptr);
    const int bigRows = big->rows();
    const auto toCell = [&](int row, int column) {
        editor.clearSelection();
        editor.setCursorPosition(cellPlace(*big, row, column));
        paint(editor);
    };

    // -------------------------------------------------------------------------
    // 2. Continuous: painting and typing in a cell
    // -------------------------------------------------------------------------
    const QString typed = QStringLiteral("lorem ipsum dolor sit amet ").repeated(4).left(100);
    const auto typeHundred = [&]() {
        return timeMs([&] {
            for (const QChar c : typed) {
                typeChar(editor, c);
                paint(editor);
            }
        });
    };
    // For comparison: a paragraph outside the tables, and a cell of a table of 12 rows
    {
        const int outside = paragraphOutsideTables(editor, static_cast<int>(editor.paragraphCount() / 4));
        REQUIRE(tableOf(editor.textDocument()->findBlockByNumber(outside)) == nullptr);
        editor.setCursorPosition({.paragraph = outside, .offset = 0});
        paint(editor);
        const double ms = typeHundred();
        rows.push_back({.operation = QStringLiteral(
                            "Wpisanie 100 znaków w akapicie poza tabelą – Continuous (z "
                            "paintEvent po każdym)"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
        // ("small" is a macro of the Windows headers)
        QTextTable* shortTable = tableWithRows(editor, 12);
        REQUIRE(shortTable != nullptr);
        editor.setCursorPosition(cellPlace(*shortTable, 5, 1));
        paint(editor);
        const double cellMs = typeHundred();
        rows.push_back(
            {.operation = QStringLiteral("Wpisanie 100 znaków w komórce tabeli z 12 wierszami – "
                                         "Continuous (z paintEvent po każdym)"),
             .ms = cellMs,
             .note = QStringLiteral("%1 ms/znak").arg(cellMs / 100.0, 0, 'f', 2)});
    }
    toCell(100, 1);
    rows.push_back(
        {.operation = QStringLiteral("paintEvent – Continuous, tabela w widoku (średnio z 10)"),
         .ms = meanPaintMs(editor)});
    {
        const double ms = typeHundred();
        rows.push_back(
            {.operation = QStringLiteral("Wpisanie 100 znaków w komórce tabeli z %1 wierszami – "
                                         "Continuous (z paintEvent po każdym)")
                              .arg(bigRows),
             .ms = ms,
             .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    // -------------------------------------------------------------------------
    // 3. Page view: the header rows on each page, the row higher than a page split
    // -------------------------------------------------------------------------
    editor.setViewMode(ViewMode::Page);
    {
        const double ms = timeMs([&] { paint(editor); });
        int splitRows = 0;
        for (const auto& row : layout->tableRows(*big)) {
            splitRows += row.parts.size() > 1 ? 1 : 0;
        }
        rows.push_back(
            {.operation = QStringLiteral("Przełączenie na Page + pierwszy paintEvent (paginacja)"),
             .ms = ms,
             .note = QStringLiteral("nagłówek długiej tabeli powtórzony %1 razy; wierszy "
                                    "podzielonych między strony: %2")
                         .arg(layout->headerRepeats(*big).size())
                         .arg(splitRows)});
        CHECK(!layout->headerRepeats(*big).empty());
        CHECK(splitRows >= 1);
    }
    toCell(300, 1);
    rows.push_back({.operation = QStringLiteral(
                        "paintEvent – Page, tabela z powtórzonym nagłówkiem (średnio z 10)"),
                    .ms = meanPaintMs(editor)});
    {
        const double ms = typeHundred();
        rows.push_back({.operation = QStringLiteral(
                            "Wpisanie 100 znaków w komórce – Page (z paintEvent po każdym)"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    // -------------------------------------------------------------------------
    // 4. The commands of the Table menu on the long table, in the page view
    // -------------------------------------------------------------------------
    const auto step = [&](const QString& name, const std::function<void()>& command,
                          const QString& note = QString()) {
        rows.push_back({.operation = name + QStringLiteral(" + paintEvent"), .ms = timeMs([&] {
                            command();
                            paint(editor);
                        }),
                        .note = note});
        rows.push_back(
            {.operation = QStringLiteral("    cofnięcie (Ctrl+Z) + paintEvent"), .ms = timeMs([&] {
                                                                                     editor.undo();
                                                                                     paint(editor);
                                                                                 })});
        big = tableWithRows(editor, LONG_ROWS);
        REQUIRE(big != nullptr);
        CHECK(big->rows() == bigRows);
    };

    toCell(50, 1);
    step(QStringLiteral("Wstaw > Wiersze poniżej"), [&] { editor.insertTableRows(true); },
         QStringLiteral("strony za nim przesuwają się"));
    toCell(50, 1);
    step(QStringLiteral("Usuń > Wiersze"), [&] { editor.deleteTableRows(); });
    toCell(50, 1);
    step(QStringLiteral("Wstaw > Kolumny z prawej"), [&] { editor.insertTableColumns(true); },
         QStringLiteral("%1 nowych komórek").arg(bigRows));

    // A rectangle of 100 rows: Shift+Down, copy, Delete
    toCell(10, 0);
    rows.push_back({.operation = QStringLiteral(
                        "Zaznaczenie prostokąta komórek: Shift+↓ ×100 (paintEvent po każdym)"),
                    .ms = timeMs([&] {
                        for (int i = 0; i < 100; ++i) {
                            QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::ShiftModifier);
                            QCoreApplication::sendEvent(&editor, &down);
                            paint(editor);
                        }
                    })});
    {
        const std::optional<TableCellRange> cells = editor.selectedCellRange();
        REQUIRE(cells.has_value());
        CHECK(cells->rows() > 50);
        rows.push_back(
            {.operation = QStringLiteral("Kopiowanie zaznaczonych komórek"),
             .ms = timeMs([&] { static_cast<void>(editor.createMimeDataFromSelection()); }),
             .note = QStringLiteral("%1 wierszy; dane dla schowka (KML, HTML, tekst)")
                         .arg(cells->rows())});
    }
    step(QStringLiteral("Delete – wyczyszczenie zaznaczonych komórek"), [&] {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        QCoreApplication::sendEvent(&editor, &key);
    });

    toCell(50, 1);
    step(QStringLiteral("Sortuj… – według kolumny Liczba, malejąco"), [&] {
        SortOptions options;
        options.keys.push_back({.column = 3, .type = SortType::Numbers, .descending = true});
        editor.sortSelection(options);
    }, QStringLiteral("%1 wierszy pod nagłówkiem").arg(bigRows - 1));
    toCell(50, 1);
    step(QStringLiteral("Sortuj… – według kolumny Postać (tekst), potem Data"), [&] {
        SortOptions options;
        options.keys.push_back({.column = 0, .type = SortType::Text, .descending = false});
        options.keys.push_back({.column = 2, .type = SortType::Dates, .descending = false});
        editor.sortSelection(options);
    });

    toCell(50, 1);
    rows.push_back({.operation = QStringLiteral("Alt+Shift+↓ ×10 (paintEvent po każdym)"),
                    .ms = timeMs([&] {
                        for (int i = 0; i < 10; ++i) {
                            editor.moveParagraphsOrRows(true);
                            paint(editor);
                        }
                    }),
                    .note = QStringLiteral("każde przesunięcie to krok cofania")});
    for (int i = 0; i < 10; ++i) {
        editor.undo();
    }

    toCell(50, 1);
    step(QStringLiteral("Właściwości tabeli… – do środka, ramka, wiersz wysoki na 1 cm"), [&] {
        std::optional<TablePropertiesData> data = editor.tablePropertiesData();
        REQUIRE(data.has_value());
        data->table.alignment = TableAlignment::Center;
        data->table.width = 360.0;
        data->table.borders.lines = BORDER_BOX;
        data->rows[50].minHeight = 72.0 / 2.54;
        editor.setTablePropertiesData(*data);
    });
    toCell(50, 1);
    step(QStringLiteral("Przeciągnięcie krawędzi kolumny"), [&] {
        const std::vector<qreal> edges = layout->tableColumnEdges(*big);
        editor.setColumnEdge(*big, 1, edges[1] + 40.0);
    });
    toCell(50, 1);
    step(QStringLiteral("Rozłóż kolumny równomiernie"), [&] { editor.distributeTableColumns(); });

    // Table to text and back
    toCell(50, 1);
    int firstParagraph = 0;
    rows.push_back({.operation = QStringLiteral("Tabelę na tekst… (tabulatory) + paintEvent"),
                    .ms = timeMs([&] {
                        editor.convertTableToText(QLatin1Char('\t'));
                        paint(editor);
                    }),
                    .note = QStringLiteral("%1 akapitów").arg(bigRows)});
    firstParagraph = editor.cursorPosition().paragraph;
    CHECK(tableWithRows(editor, LONG_ROWS) == nullptr);
    {
        const int last = firstParagraph + bigRows - 1;
        const QTextBlock lastBlock = editor.textDocument()->findBlockByNumber(last);
        editor.setCursorPosition({.paragraph = last, .offset = lastBlock.length() - 1});
        editor.setSelection({.start = {.paragraph = firstParagraph, .offset = 0},
                             .end = {.paragraph = last, .offset = lastBlock.length() - 1}});
    }
    rows.push_back({.operation = QStringLiteral("Tekst na tabelę… (tabulatory) + paintEvent"),
                    .ms = timeMs([&] {
                        editor.convertTextToTable(QLatin1Char('\t'), 0, true);
                        paint(editor);
                    })});
    CHECK(tableWithRows(editor, LONG_ROWS) != nullptr);
    rows.push_back({.operation = QStringLiteral("Cofnięcie obu zamian (Ctrl+Z ×2) + paintEvent"),
                    .ms = timeMs([&] {
                        editor.undo();
                        editor.undo();
                        paint(editor);
                    })});
    big = tableWithRows(editor, LONG_ROWS);
    REQUIRE(big != nullptr);
    CHECK(big->rows() == bigRows);

    // Saving: the whole chapter with its tables as KML
    rows.push_back({.operation = QStringLiteral("toKml – cały rozdział z tabelami"),
                    .ms = timeMs([&] { CHECK(!editor.toKml().isEmpty()); })});

    report(rows, header, QStringLiteral("tables_benchmark_results.md"));
}

TEST_CASE("Notes benchmark: a 150k-word chapter with footnotes and endnotes",
          "[.][benchmark][footnotes]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();

    // -------------------------------------------------------------------------
    // 1. Loading
    // -------------------------------------------------------------------------
    int notes = 0;
    const QString kml = withNotes(generateKml(150000), &notes);
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    const double loadMs = timeMs([&] { editor.fromKml(kml); });
    const double firstPaintMs = timeMs([&] { paint(editor); });
    KalahariTextDocumentLayout* layout = layoutOf(editor);
    const double restMs = timeMs([&] { layout->layoutPendingBlocks(); });
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 przypisów: dolny na końcu co "
                             "5. akapitu, końcowy co 50.")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(notes);
    CHECK(notesIn(*editor.textDocument()).size() == static_cast<size_t>(notes));
    rows.push_back({.operation = QStringLiteral("fromKml – 150k słów z przypisami"), .ms = loadMs,
                    .note = QStringLiteral("pierwszy paintEvent %1 ms; łamanie reszty w tle %2 ms")
                        .arg(firstPaintMs, 0, 'f', 1)
                        .arg(restMs, 0, 'f', 1)});

    const QString typed = QStringLiteral("lorem ipsum dolor sit amet ").repeated(4).left(100);
    const auto typeHundred = [&]() {
        return timeMs([&] {
            for (const QChar c : typed) {
                typeChar(editor, c);
                paint(editor);
            }
        });
    };
    const auto beforeNote = [&](int paragraph) {
        const int block = paragraphWithNote(editor, paragraph);
        editor.clearSelection();
        editor.setCursorPosition({.paragraph = block, .offset = 10});
        paint(editor);
    };

    // -------------------------------------------------------------------------
    // 2. Continuous: the footnotes under their paragraphs
    // -------------------------------------------------------------------------
    beforeNote(static_cast<int>(editor.paragraphCount() / 2));
    rows.push_back({.operation = QStringLiteral(
                        "paintEvent – Continuous, przypisy pod akapitami (średnio z 10)"),
                    .ms = meanPaintMs(editor)});
    {
        const double ms = typeHundred();
        rows.push_back(
            {.operation = QStringLiteral("Wpisanie 100 znaków w akapicie z przypisem – Continuous "
                                         "(z paintEvent po każdym)"),
             .ms = ms,
             .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    // A new note at the start: the numbers of all the others change
    editor.clearSelection();
    editor.setCursorPosition({.paragraph = 0, .offset = 3});
    paint(editor);
    QString added;
    rows.push_back(
        {.operation = QStringLiteral("Wstaw > Przypis dolny na początku + tekst + paintEvent"),
         .ms = timeMs([&] {
             added = editor.insertNote(NoteKind::Footnote);
             editor.setNoteContent(added, QStringLiteral("Nowy przypis."), true);
             paint(editor);
         }),
         .note = QStringLiteral("numery %1 przypisów za nim się zmieniają").arg(notes)});
    CHECK(editor.noteNumber(added) == QStringLiteral("1"));
    rows.push_back(
        {.operation = QStringLiteral("    cofnięcie (Ctrl+Z) + paintEvent"), .ms = timeMs([&] {
                                                                                 editor.undo();
                                                                                 paint(editor);
                                                                             })});
    CHECK(notesIn(*editor.textDocument()).size() == static_cast<size_t>(notes));

    // -------------------------------------------------------------------------
    // 3. Page view: the footnotes at the bottom of the pages
    // -------------------------------------------------------------------------
    rows.push_back(
        {.operation = QStringLiteral("Przełączenie na Page + pierwszy paintEvent (paginacja)"),
         .ms = timeMs([&] {
             editor.setViewMode(ViewMode::Page);
             paint(editor);
         })});
    beforeNote(static_cast<int>(editor.paragraphCount() / 2));
    rows.push_back(
        {.operation = QStringLiteral("paintEvent – Page, przypisy u dołu stron (średnio z 10)"),
         .ms = meanPaintMs(editor)});
    {
        const double ms = typeHundred();
        rows.push_back(
            {.operation = QStringLiteral("Wpisanie 100 znaków w akapicie z przypisem – Page (z "
                                         "paintEvent po każdym)"),
             .ms = ms,
             .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    // -------------------------------------------------------------------------
    // 4. The words and the search of the notes' texts (Page view)
    // -------------------------------------------------------------------------
    {
        kalahari::core::WordCountRules rules = editor.wordCountRules();
        rules.notesAreWords = false;
        size_t without = 0;
        const double offMs = timeMs([&] {
            editor.setWordCountRules(rules);
            without = editor.wordCount();
        });
        rules.notesAreWords = true;
        size_t with = 0;
        const double onMs = timeMs([&] {
            editor.setWordCountRules(rules);
            with = editor.wordCount();
        });
        CHECK(with > without);
        rows.push_back(
            {.operation = QStringLiteral("Liczba słów po włączeniu „Licz słowa w przypisach”"),
             .ms = onMs,
             .note = QStringLiteral("%1 słów, bez przypisów %2 (wyłączenie %3 ms)")
                         .arg(with)
                         .arg(without)
                         .arg(offMs, 0, 'f', 1)});
    }
    {
        // A word only the footnotes have: every match is in the text of a note
        const QString word = QStringLiteral("objaśnia");
        editor.showFind();  // creates the search engine, as Ctrl+F does
        SearchEngine* search = editor.searchEngine();
        search->setSearchText(word);
        int matchCount = 0;
        rows.push_back(
            {.operation = QStringLiteral("Wyszukanie słowa z treści przypisów (lista trafień)"),
             .ms = timeMs([&] { matchCount = search->totalMatchCount(); }),
             .note = QStringLiteral("%1 trafień w przypisach").arg(matchCount)});
        CHECK(matchCount == static_cast<int>(kml.count(word)));
        rows.push_back(
            {.operation = QStringLiteral("paintEvent z wyróżnieniem trafień w przypisach (Page)"),
             .ms = timeMs([&] { paint(editor); })});
        editor.clearSelection();
        editor.setCursorPosition({.paragraph = 0, .offset = 0});
        const double nextMs = timeMs([&] {
            for (int i = 0; i < 10; ++i) {
                editor.findNext();
                paint(editor);
            }
        });
        CHECK(editor.noteSelection().has_value());
        rows.push_back({.operation = QStringLiteral(
                            "Znajdź następny – 10 × w treści przypisów (z paintEvent)"),
                        .ms = nextMs,
                        .note = QStringLiteral("%1 ms/krok").arg(nextMs / 10.0, 0, 'f', 2)});
        editor.hideFindReplace();
        paint(editor);
    }

    // -------------------------------------------------------------------------
    // 5. The clipboard and saving
    // -------------------------------------------------------------------------
    editor.clearSelection();
    editor.selectAll();
    std::unique_ptr<QMimeData> copied;
    rows.push_back(
        {.operation = QStringLiteral("Kopiowanie całości (Ctrl+A, Ctrl+C)"),
         .ms = timeMs([&] { copied = editor.createMimeDataFromSelection(); }),
         .note = QStringLiteral("dane dla schowka (KML, HTML z przypisami jak LibreOffice, tekst "
                                "z przypisami na końcu)")});
    REQUIRE(copied);
    QString pasted;
    rows.push_back({.operation = QStringLiteral(
                        "Odczyt HTML całości z przypisami (wklejenie z innego programu)"),
                    .ms = timeMs([&] { pasted = ClipboardHandler::htmlToKml(copied->html()); }),
                    .note = QStringLiteral("bez wstawienia do tekstu")});
    CHECK(pasted.count(QStringLiteral("<footnote ")) + pasted.count(QStringLiteral("<endnote ")) ==
          notes);
    editor.clearSelection();
    rows.push_back({.operation = QStringLiteral("toKml – cały rozdział z przypisami"),
                    .ms = timeMs([&] { CHECK(!editor.toKml().isEmpty()); })});

    report(rows, header, QStringLiteral("footnotes_benchmark_results.md"));
}

TEST_CASE("Find in Book benchmark: a 150k-word chapter with notes", "[.][benchmark][search]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();
    int notes = 0;
    const QString kml = withNotes(generateKml(150000), &notes);

    // -------------------------------------------------------------------------
    // 1. Reading the chapter: closed (its KML), open (its editor's document)
    // -------------------------------------------------------------------------
    std::vector<SearchableParagraph> closed;
    const double closedMs = timeMs([&] { closed = searchableParagraphsOfKml(kml); });
    rows.push_back(
        {.operation = QStringLiteral("Odczyt zamkniętego rozdziału (KML → akapity do szukania)"),
         .ms = closedMs,
         .note = QStringLiteral("%1 akapitów").arg(closed.size())});

    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    editor.fromKml(kml);
    paint(editor);
    layoutOf(editor)->layoutPendingBlocks();
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 przypisów: dolny na końcu co "
                             "5. akapitu, końcowy co 50.")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(notes);
    std::vector<SearchableParagraph> open;
    const double openMs = timeMs([&] { open = searchableParagraphs(*editor.textDocument()); });
    rows.push_back(
        {.operation = QStringLiteral("Odczyt otwartego rozdziału (dokument edytora → akapity)"),
         .ms = openMs,
         .note = QStringLiteral("po każdej zmianie tekstu, gdy panel ma wyniki")});
    CHECK(open == closed);

    // -------------------------------------------------------------------------
    // 2. Searching the paragraphs read
    // -------------------------------------------------------------------------
    const auto searchRow = [&](const QString& operation, const QString& text,
                               const SearchOptions& options) {
        SearchEngine engine;
        engine.setSearchText(text);
        engine.setOptions(options);
        std::vector<SearchMatch> matches;
        const double ms = timeMs([&] { matches = engine.findIn(closed); });
        rows.push_back({.operation = operation,
                        .ms = ms,
                        .note = QStringLiteral("%1 trafień").arg(matches.size())});
        return matches;
    };
    const std::vector<SearchMatch> shadows =
        searchRow(QStringLiteral("Szukanie słowa „shadow”"), QStringLiteral("shadow"), {});
    CHECK_FALSE(shadows.empty());
    SearchOptions wholeWord;
    wholeWord.wholeWord = true;
    searchRow(QStringLiteral("Szukanie „light” – tylko całe wyrazy"), QStringLiteral("light"),
              wholeWord);
    SearchOptions regex;
    regex.useRegex = true;
    searchRow(QStringLiteral("Szukanie wyrażenia „\\b\\w+ness\\b”"), QStringLiteral("\\b\\w+ness\\b"),
              regex);
    const std::vector<SearchMatch> inNotes = searchRow(
        QStringLiteral("Szukanie „tytuł” (tylko w przypisach dolnych)"), QStringLiteral("tytuł"), {});
    CHECK(static_cast<qsizetype>(inNotes.size()) == kml.count(QStringLiteral("<footnote ")));
    const std::vector<SearchMatch> common =
        searchRow(QStringLiteral("Szukanie słowa „the” (najczęstszego)"), QStringLiteral("the"), {});
    REQUIRE(common.size() >= static_cast<size_t>(BookSearchCoordinator::MAX_LISTED_MATCHES));

    // The panel's list: the line around each of the first matches
    QList<SearchPanelHit> hits;
    rows.push_back({.operation = QStringLiteral(
                                     "Fragmenty tekstu dla listy panelu (pierwsze %1 trafień)")
                                     .arg(BookSearchCoordinator::MAX_LISTED_MATCHES),
                    .ms = timeMs([&] {
                        for (int i = 0; i < BookSearchCoordinator::MAX_LISTED_MATCHES; ++i) {
                            const SearchMatch& match = common[static_cast<size_t>(i)];
                            hits.append(shownSearchHit(
                                closed[static_cast<size_t>(match.paragraph)].text,
                                match.paragraphOffset, static_cast<int>(match.length)));
                        }
                    })});
    CHECK(hits.size() == BookSearchCoordinator::MAX_LISTED_MATCHES);

    // -------------------------------------------------------------------------
    // 3. Replace All in Book: a closed chapter (its KML), an open one (its editor)
    // -------------------------------------------------------------------------
    const QString kept = editor.toKml();
    int replaced = 0;
    QString changed;
    rows.push_back({.operation = QStringLiteral(
                        "Zamiana „shadow” → „cień” w zamkniętym rozdziale (KML)"),
                    .ms = timeMs([&] {
                        changed = replacedInKml(kml, QStringLiteral("shadow"),
                                                QStringLiteral("cień"), {}, &replaced);
                    }),
                    .note = QStringLiteral("odczyt, zamiana i zapis KML")});
    CHECK(std::cmp_equal(replaced, shadows.size()));
    rows.push_back({.operation = QStringLiteral(
                        "Zamiana „shadow” → „cień” w otwartym rozdziale + paintEvent"),
                    .ms = timeMs([&] {
                        replaced = editor.replaceAllInText(QStringLiteral("shadow"),
                                                           QStringLiteral("cień"), {});
                        paint(editor);
                    }),
                    .note = QStringLiteral("jeden krok cofania")});
    CHECK(std::cmp_equal(replaced, shadows.size()));
    rows.push_back(
        {.operation = QStringLiteral("    cofnięcie (Ctrl+Z) + paintEvent"), .ms = timeMs([&] {
                                                                                 editor.undo();
                                                                                 paint(editor);
                                                                             })});
    CHECK(editor.toKml() == kept);

    report(rows, header, QStringLiteral("find_in_book_benchmark_results.md"));
}

TEST_CASE("Chapter Break benchmark: a 150k-word chapter with notes split in the middle",
          "[.][benchmark][chapterbreak]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();
    int notes = 0;
    const QString kml = withNotes(generateKml(150000), &notes);

    // -------------------------------------------------------------------------
    // 1. The editor: the text from the middle as KML, taken away, and back
    // -------------------------------------------------------------------------
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    editor.fromKml(kml);
    paint(editor);
    layoutOf(editor)->layoutPendingBlocks();
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 przypisów: dolny na końcu co "
                             "5. akapitu, końcowy co 50; podział w połowie.")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(notes);
    const CursorPosition middle{.paragraph = static_cast<int>(editor.paragraphCount() / 2),
                                .offset = 0};
    editor.setCursorPosition(middle);
    paint(editor);
    const int from = editor.textDocument()->findBlockByNumber(middle.paragraph).position();
    QString title;
    rows.push_back({.operation = QStringLiteral("Tytuł nowego tekstu (nagłówek od kursora)"),
                    .ms = timeMs([&] { title = chapterBreakTitle(*editor.textDocument(), from); }),
                    .note = title.isEmpty() ? QStringLiteral("bez nagłówka")
                                    : QStringLiteral("„%1”").arg(title)});
    const QString kept = editor.toKml();
    QString moved;
    rows.push_back({.operation = QStringLiteral("KML tekstu od kursora do końca (kmlFrom)"),
                    .ms = timeMs([&] { moved = editor.kmlFrom(middle); }),
                    .note = QStringLiteral("%1 przypisów")
                                .arg(moved.count(QStringLiteral("<footnote ")) +
                                     moved.count(QStringLiteral("<endnote ")))});
    CHECK_FALSE(moved.isEmpty());
    rows.push_back(
        {.operation = QStringLiteral("Usunięcie tekstu od kursora (removeTextFrom) + paintEvent"),
         .ms = timeMs([&] {
             REQUIRE(editor.removeTextFrom(middle));
             paint(editor);
         }),
         .note = QStringLiteral("jeden krok cofania")});
    rows.push_back(
        {.operation = QStringLiteral("    cofnięcie (Ctrl+Z) + paintEvent"), .ms = timeMs([&] {
                                                                                 editor.undo();
                                                                                 paint(editor);
                                                                             })});
    CHECK(editor.toKml() == kept);

    // -------------------------------------------------------------------------
    // 2. The whole command in a book: saving, the new text, its tab, and Undo
    // -------------------------------------------------------------------------
    OpenNovel book(QStringLiteral("Break"));
    book.pm.setChapterContent(book.chapterId, kml);
    REQUIRE(book.pm.saveChapterContent(book.chapterId));
    Window window;
    window.navigator.onElementSelected(book.chapterId, QStringLiteral("The Storm"));
    BookEditor* text = window.editor(window.tabs->currentIndex())->getBookEditor();
    text->setCursorPosition(middle);
    ChapterBreakCoordinator coordinator(kalahari::test::book(), kalahari::test::commands(),
                                        {.centralTabs = window.tabs,
                                         .statusBar = &window.statusBar,
                                         .window = &window.window},
                                        &window.navigator, {}, {});
    QString added;
    rows.push_back(
        {.operation = QStringLiteral("Książka > Podział rozdziału – całość"),
         .ms = timeMs([&] { added = coordinator.breakText(text); }),
         .note = QStringLiteral("zapis obu tekstów, nowy element, otwarcie jego karty")});
    REQUIRE_FALSE(added.isEmpty());
    rows.push_back({.operation = QStringLiteral("    „Cofnij” w komunikacie"),
                    .ms = timeMs([&] { CHECK(coordinator.undo()); }),
                    .note = QStringLiteral("usunięcie nowego tekstu z plikiem, cofnięcie, zapis")});
    CHECK(book.pm.findElement(added) == nullptr);

    report(rows, header, QStringLiteral("chapter_break_benchmark_results.md"));
}

TEST_CASE("Fields benchmark: a 150k-word chapter with notes and fields",
          "[.][benchmark][fields]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();

    // -------------------------------------------------------------------------
    // 1. Loading and the book's values
    // -------------------------------------------------------------------------
    int notes = 0;
    int fields = 0;
    const QString kml = withFields(withNotes(generateKml(150000), &notes), &fields);
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    const double loadMs = timeMs([&] { editor.fromKml(kml); });
    const double firstPaintMs = timeMs([&] { paint(editor); });
    KalahariTextDocumentLayout* layout = layoutOf(editor);
    const double restMs = timeMs([&] { layout->layoutPendingBlocks(); });
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 przypisów, %4 pól (strona, "
                             "liczba stron, data, liczba słów, tytuł książki) co 20. akapit")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(notes)
                  .arg(fields);
    rows.push_back({.operation = QStringLiteral("fromKml – 150k słów z przypisami i polami"),
                    .ms = loadMs,
                    .note = QStringLiteral("pierwszy paintEvent %1 ms; łamanie reszty w tle %2 ms")
                        .arg(firstPaintMs, 0, 'f', 1)
                        .arg(restMs, 0, 'f', 1)});

    FieldContext context;
    context.bookTitle = QStringLiteral("Pustynia i puszcza");
    context.author = QStringLiteral("Henryk Sienkiewicz");
    context.textTitle = QStringLiteral("Rozdział pierwszy");
    context.language = QStringLiteral("pl");
    context.now = QDateTime::currentDateTime();
    rows.push_back({.operation =
                        QStringLiteral("Wartości książki dla pól (otwarcie tekstu) + paintEvent"),
                    .ms = timeMs([&] {
                        editor.setFieldContext(context);
                        paint(editor);
                    }),
                    .note = QStringLiteral("tytuł, autor i język: wszystkie pola od nowa")});
    CHECK(editor.fieldTextAt(firstField(editor, FieldType::BookTitle)) == context.bookTitle);
    context.now = context.now.addSecs(1);
    rows.push_back({.operation =
                        QStringLiteral("Tekst wysunięty na wierzch (inna godzina) + paintEvent"),
                    .ms = timeMs([&] {
                        editor.setFieldContext(context);
                        paint(editor);
                    }),
                    .note = QStringLiteral("tylko daty mogą się zmienić")});

    const QString typed = QStringLiteral("lorem ipsum dolor sit amet ").repeated(4).left(100);
    const auto typeHundred = [&]() {
        return timeMs([&] {
            for (const QChar c : typed) {
                typeChar(editor, c);
                paint(editor);
            }
        });
    };
    const auto beforeField = [&](int paragraph) {
        const int block = paragraphWithField(editor, paragraph);
        editor.clearSelection();
        editor.setCursorPosition({.paragraph = block, .offset = 10});
        paint(editor);
    };

    // -------------------------------------------------------------------------
    // 2. Continuous: typing beside a field, the word count after a pause
    // -------------------------------------------------------------------------
    beforeField(static_cast<int>(editor.paragraphCount() / 2));
    {
        const double ms = typeHundred();
        rows.push_back({.operation = QStringLiteral("Wpisanie 100 znaków w akapicie z polem – "
                                                    "Continuous (z paintEvent po każdym)"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }
    int words = 0;
    rows.push_back({.operation =
                        QStringLiteral("Liczba słów w polach po przerwie w pisaniu + paintEvent"),
                    .ms = timeMs([&] {
                        words = editor.textCounts().words;
                        layout->setFieldWords(words);
                        paint(editor);
                    }),
                    .note = QStringLiteral("liczenie słów tekstu i odświeżenie %1 pól")
                                .arg(fields / 5)});
    CHECK(layout->fieldWords() == words);

    // -------------------------------------------------------------------------
    // 3. Page view: the numbers of the pages
    // -------------------------------------------------------------------------
    rows.push_back({.operation = QStringLiteral("Przełączenie na Page + paintEvent"),
                    .ms = timeMs([&] {
                        editor.setViewMode(ViewMode::Page);
                        paint(editor);
                    })});
    rows.push_back(
        {.operation = QStringLiteral("    łamanie reszty stron w tle + numery stron w polach"),
         .ms = timeMs([&] {
             layout->layoutPendingBlocks();
             QCoreApplication::processEvents();  // the page count, queued
             paint(editor);
         })});
    CHECK(editor.fieldTextAt(firstField(editor, FieldType::Pages)) ==
          QString::number(editor.totalPages()));
    beforeField(static_cast<int>(editor.paragraphCount() / 2));
    {
        const double ms = timeMs([&] {
            for (const QChar c : typed) {
                typeChar(editor, c);
                paint(editor);
                QCoreApplication::processEvents();
            }
        });
        rows.push_back({.operation = QStringLiteral("Wpisanie 100 znaków w akapicie z polem – Page "
                                                    "(z paintEvent po każdym)"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }
    {
        // For comparison: a paragraph without a field near it
        int plain = static_cast<int>(editor.paragraphCount() / 2) + 3;
        while (editor.textDocument()->findBlockByNumber(plain).length() < 20) {
            ++plain;
        }
        editor.clearSelection();
        editor.setCursorPosition({.paragraph = plain, .offset = 10});
        paint(editor);
        const double ms = typeHundred();
        rows.push_back({.operation =
                            QStringLiteral("    dla porównania: w akapicie bez pola – Page"),
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/znak").arg(ms / 100.0, 0, 'f', 2)});
    }

    // -------------------------------------------------------------------------
    // 4. The clipboard and saving
    // -------------------------------------------------------------------------
    editor.selectAll();
    std::unique_ptr<QMimeData> copied;
    rows.push_back({.operation = QStringLiteral("Kopiowanie całości (Ctrl+A, Ctrl+C)"),
                    .ms = timeMs([&] { copied = editor.createMimeDataFromSelection(); }),
                    .note = QStringLiteral("pola jako tekst, który pokazują")});
    REQUIRE(copied);
    CHECK(copied->text().contains(context.bookTitle));
    editor.clearSelection();
    QString saved;
    rows.push_back({.operation = QStringLiteral("toKml – cały rozdział z polami"),
                    .ms = timeMs([&] { saved = editor.toKml(); })});
    CHECK(saved.count(QStringLiteral("<field ")) == fields);

    report(rows, header, QStringLiteral("fields_benchmark_results.md"));
}

TEST_CASE("Paste Special and Go To benchmark: a 150k-word chapter with headings and notes",
          "[.][benchmark][goto]") {
    std::vector<BenchRow> rows;
    QStringList header = reportHeader();

    // -------------------------------------------------------------------------
    // 1. Loading
    // -------------------------------------------------------------------------
    int notes = 0;
    const QString kml = withNotes(generateKml(150000), &notes);
    BookEditor editor;
    resizeWidget(editor, QSize(1000, 800));
    editor.setParagraphStyles(bookStyles());
    const double loadMs = timeMs([&] { editor.fromKml(kml); });
    paint(editor);
    KalahariTextDocumentLayout* layout = layoutOf(editor);
    layout->layoutPendingBlocks();
    const int headings = static_cast<int>(editor.placePositions(PlaceKind::Heading).size());
    header << QStringLiteral("Dokument: %1 słów, %2 akapitów, %3 nagłówków, %4 przypisów")
                  .arg(editor.wordCount())
                  .arg(editor.paragraphCount())
                  .arg(headings)
                  .arg(notes);
    rows.push_back({.operation = QStringLiteral("fromKml – 150k słów z nagłówkami i przypisami"),
                    .ms = loadMs});
    REQUIRE(headings > 20);

    // -------------------------------------------------------------------------
    // 2. Go To in the continuous view: each step with its paintEvent
    // -------------------------------------------------------------------------
    const auto steps = [&](const QString& name, PlaceKind kind, bool next) {
        int done = 0;
        const double ms = timeMs([&] {
            for (int i = 0; i < 10; ++i) {
                done += editor.goToAdjacentPlace(kind, next).result == GoToResult::Done ? 1 : 0;
                paint(editor);
            }
        });
        CHECK(done == 10);
        rows.push_back({.operation = name,
                        .ms = ms,
                        .note = QStringLiteral("%1 ms/krok").arg(ms / 10.0, 0, 'f', 2)});
    };
    editor.setCursorPosition({.paragraph = 0, .offset = 0});
    steps(QStringLiteral("Przejdź do – 10 × Następny nagłówek (Continuous, z paintEvent)"),
          PlaceKind::Heading, true);
    const auto byNumber = [&](const QString& name, PlaceKind kind, const QString& number) {
        GoToOutcome outcome;
        const double ms = timeMs([&] {
            outcome = editor.goToPlace(kind, number);
            paint(editor);
        });
        CHECK(outcome.result == GoToResult::Done);
        rows.push_back({.operation = name, .ms = ms});
    };
    byNumber(QStringLiteral("Przejdź do – nagłówek w połowie tekstu (po numerze)"),
             PlaceKind::Heading, QString::number(headings / 2));
    byNumber(QStringLiteral("Przejdź do – ostatni nagłówek (po numerze)"), PlaceKind::Heading,
             QString::number(headings));
    editor.setCursorPosition({.paragraph = 0, .offset = 0});
    steps(QStringLiteral("Przejdź do – 10 × Następny przypis (Continuous, z paintEvent)"),
          PlaceKind::Note, true);
    byNumber(QStringLiteral("Przejdź do – przypis o numerze z końca tekstu"), PlaceKind::Note,
             QStringLiteral("+%1").arg(notes - 20));
    steps(QStringLiteral("Przejdź do – 10 × Poprzedni przypis"), PlaceKind::Note, false);

    // -------------------------------------------------------------------------
    // 3. Go To in the page view
    // -------------------------------------------------------------------------
    editor.setViewMode(ViewMode::Page);
    layout->layoutPendingBlocks();
    QCoreApplication::processEvents();
    paint(editor);
    const int pages = editor.totalPages();
    header << QStringLiteral("Stron w widoku Page: %1").arg(pages);
    byNumber(QStringLiteral("Przejdź do – strona w połowie tekstu (Page)"), PlaceKind::Page,
             QString::number(pages / 2));
    steps(QStringLiteral("Przejdź do – 10 × Następna strona (Page, z paintEvent)"),
          PlaceKind::Page, true);
    steps(QStringLiteral("Przejdź do – 10 × Następny nagłówek (Page, z paintEvent)"),
          PlaceKind::Heading, true);
    editor.setViewMode(ViewMode::Continuous);
    paint(editor);

    // -------------------------------------------------------------------------
    // 4. Paste Special in the middle of the text: each form, then Undo
    // -------------------------------------------------------------------------
    const int middle = static_cast<int>(editor.paragraphCount() / 2);
    editor.setCursorPosition({.paragraph = middle, .offset = 0});
    editor.setSelection({.start = {.paragraph = middle, .offset = 0},
                         .end = {.paragraph = middle + 40, .offset = 0}});
    const std::unique_ptr<QMimeData> copied = editor.createMimeDataFromSelection();
    REQUIRE(copied);
    editor.clearSelection();
    std::vector<PasteForm> forms;
    rows.push_back({.operation =
                        QStringLiteral("Postacie schowka (40 akapitów skopiowanych w Kalahari)"),
                    .ms = timeMs([&] { forms = editor.pasteFormsOf(copied.get()); }),
                    .note = QStringLiteral("to, co okno pokazuje przy otwarciu")});
    CHECK(forms.size() == 4);
    const auto pasteIn = [&](const QString& name, PasteForm form) {
        editor.setCursorPosition({.paragraph = middle + 100, .offset = 0});
        const QString before = editor.textDocument()->findBlockByNumber(middle + 100).text();
        const double ms = timeMs([&] {
            editor.insertInForm(copied.get(), form);
            paint(editor);
        });
        const double undoMs = timeMs([&] {
            editor.undo();
            paint(editor);
        });
        CHECK(editor.textDocument()->findBlockByNumber(middle + 100).text() == before);
        rows.push_back({.operation = name,
                        .ms = ms,
                        .note = QStringLiteral("cofnięcie %1 ms").arg(undoMs, 0, 'f', 1)});
    };
    pasteIn(QStringLiteral("Wklej specjalnie – format Kalahari (40 akapitów) + paintEvent"),
            PasteForm::Kalahari);
    pasteIn(QStringLiteral("Wklej specjalnie – zachowaj formatowanie źródła (z HTML)"),
            PasteForm::Source);
    pasteIn(QStringLiteral("Wklej specjalnie – scal formatowanie (z HTML)"), PasteForm::Merge);
    pasteIn(QStringLiteral("Wklej specjalnie – tylko tekst"), PasteForm::Text);

    report(rows, header, QStringLiteral("paste_goto_benchmark_results.md"));
}

}  // namespace kalahari::editor
