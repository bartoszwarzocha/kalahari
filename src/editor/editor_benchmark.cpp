// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file editor_benchmark.cpp
/// @brief Performance benchmarks for BookEditor (OpenSpec #00043)

#include <kalahari/editor/editor_benchmark.h>

#include <kalahari/core/logger.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QElapsedTimer>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>
#include <chrono>
#include <functional>
#include <vector>

namespace kalahari::editor {

// =============================================================================
// BenchmarkResult
// =============================================================================

QString BenchmarkResult::toString() const
{
    return QString("%1: %2 ops in %3 ms (avg: %4 ms/op, %5 ops/sec, min: %6 ms, max: %7 ms)")
        .arg(name)
        .arg(iterations)
        .arg(totalMs, 0, 'f', 2)
        .arg(avgMs, 0, 'f', 4)
        .arg(opsPerSecond, 0, 'f', 0)
        .arg(minMs, 0, 'f', 4)
        .arg(maxMs, 0, 'f', 4);
}

// =============================================================================
// EditorBenchmark
// =============================================================================

EditorBenchmark::EditorBenchmark(BookEditor* editor, QObject* parent)
    : QObject(parent)
    , m_editor(editor)
{
}

// =============================================================================
// Individual Benchmarks
// =============================================================================

namespace {

/// The height of a page that holds a whole document: one layout of all of it
constexpr qreal WHOLE_DOCUMENT_HEIGHT = 100000;

/// The paragraphs of the benchmarks of moving the cursor
constexpr int NAVIGATION_LINES = 200;

/// The paragraph the cursor starts in when moving it, in the middle of the text
constexpr int NAVIGATION_START = 100;

/// The offset in its paragraph the cursor starts at when moving it
constexpr int NAVIGATION_OFFSET = 20;

/// The width of the editor's margins, left out of the width of its text
constexpr int EDITOR_MARGINS = 40;

/// The moves up and down logged at the start
constexpr int LOGGED_MOVES = 5;

/// The paragraphs of the benchmark of scrolling
constexpr int SCROLLING_LINES = 1000;

/// The benchmark of scrolling: the step and how far down it goes before it turns back, in pixels
constexpr double SCROLL_STEP = 20;
constexpr double SCROLL_DEPTH = 5000;

/// The lines of ten words of the benchmark of moving by words
constexpr int WORD_LINES = 50;

/// The events are let through every so many iterations: of the warm-up and of the measured ones
/// (with the progress)
constexpr int WARMUP_EVENTS_EVERY = 10;
constexpr int EVENTS_EVERY = 100;

/// @brief A time of QElapsedTimer::nsecsElapsed() in milliseconds
double millisecondsOf(qint64 nanoseconds)
{
    return std::chrono::duration<double, std::milli>(std::chrono::nanoseconds(nanoseconds))
        .count();
}

/// @brief A time of QElapsedTimer::nsecsElapsed() in seconds
double secondsOf(qint64 nanoseconds)
{
    return std::chrono::duration<double>(std::chrono::nanoseconds(nanoseconds)).count();
}

/// @brief @p count lines of a text, each "Line <its number>: " and @p content
QString numberedLines(int count, const QString& content)
{
    QString text;
    for (int i = 0; i < count; ++i) {
        text += QStringLiteral("Line %1: ").arg(i) + content + QLatin1Char('\n');
    }
    return text;
}

/// @brief The lines of a paragraph's layout, @p width wide
void layOutLines(QTextLayout& layout, qreal width)
{
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
    }
    layout.endLayout();
}

/// @brief A document laid out now (Qt lays out lazily, while painting): its size, and the
///        lines of the paragraphs from @p first to @p last that have none yet
void layOutNow(QTextDocument& document, qreal width, int first, int last)
{
    // The size of the pages, and the size of the document: a layout of all of it
    document.setPageSize(QSizeF(width, WHOLE_DOCUMENT_HEIGHT));
    if (document.documentLayout() != nullptr) {
        document.documentLayout()->documentSize();
    }
    for (int i = first; i <= last && i < document.blockCount(); ++i) {
        const QTextBlock block = document.findBlockByNumber(i);
        if (block.isValid() && block.layout() != nullptr && block.layout()->lineCount() == 0) {
            layOutLines(*block.layout(), width);
        }
    }
}

/// @brief Where the cursor is when moving up and down starts, and the lines of its paragraph
void logUpDownSetup(const BookEditor& editor)
{
    const QTextDocument* doc = editor.textDocument();
    if (doc == nullptr) {
        return;
    }
    const CursorPosition pos = editor.cursorPosition();
    const QTextBlock block = doc->findBlockByNumber(NAVIGATION_START);
    const int lineCount =
        (block.isValid() && block.layout() != nullptr) ? block.layout()->lineCount() : -1;
    core::Logger::getInstance().info("Up/Down setup: cursor at ({},{}), block {} lineCount={}",
                                     pos.paragraph, pos.offset, NAVIGATION_START, lineCount);
}

/// @brief A step of moving up and down: up, the next time down; the first five logged
void stepUpDown(BookEditor& editor)
{
    static bool goUp = true;
    static int debugCount = 0;
    const CursorPosition posBefore = editor.cursorPosition();
    if (goUp) {
        editor.moveCursorUp();
    } else {
        editor.moveCursorDown();
    }
    goUp = !goUp;
    if (debugCount < LOGGED_MOVES) {
        const CursorPosition posAfter = editor.cursorPosition();
        core::Logger::getInstance().info("Up/Down #{}: ({},{}) -> ({},{})", debugCount,
                                         posBefore.paragraph, posBefore.offset,
                                         posAfter.paragraph, posAfter.offset);
        debugCount++;
    }
}

}  // namespace

BenchmarkResult EditorBenchmark::benchCursorLeftRight()
{
    return runBenchmark(
        QStringLiteral("Cursor Left/Right"),
        [this]() {
            // Setup: Use SAME structure as Up/Down (short paragraphs)
            // This isolates whether slowness is from movement type or document structure
            prepareEditor(numberedLines(
                NAVIGATION_LINES, QStringLiteral("This is test content for cursor navigation.")));
            m_editor->setCursorPosition({.paragraph = NAVIGATION_START, .offset = NAVIGATION_OFFSET});
        },
        [this]() {
            // Alternate left and right
            static bool goLeft = true;
            if (goLeft) {
                m_editor->moveCursorLeft();
            } else {
                m_editor->moveCursorRight();
            }
            goLeft = !goLeft;
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchCursorUpDown()
{
    return runBenchmark(
        QStringLiteral("Cursor Up/Down"),
        [this]() {
            // Setup: Create multiple paragraphs
            prepareEditor(numberedLines(
                NAVIGATION_LINES, QStringLiteral("This is test content for up/down navigation.")));
            // FORCE layout creation - Qt layouts are lazy, created during paint
            // We need to ensure the document is fully laid out before benchmarking
            if (QTextDocument* doc = m_editor->textDocument()) {
                layOutNow(*doc, m_editor->width() - EDITOR_MARGINS, NAVIGATION_START - 1,
                          NAVIGATION_START + 1);
            }
            m_editor->setCursorPosition({.paragraph = NAVIGATION_START, .offset = NAVIGATION_OFFSET});
            m_editor->repaint();
            QApplication::processEvents();
            logUpDownSetup(*m_editor);
        },
        [this]() {
            stepUpDown(*m_editor);
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchCursorWordNavigation()
{
    return runBenchmark(
        QStringLiteral("Cursor Word Navigation"),
        [this]() {
            // Setup: Create text with many words
            QString text;
            for (int i = 0; i < WORD_LINES; ++i) {
                text += QStringLiteral("word1 word2 word3 word4 word5 word6 word7 word8 word9 word10 ");
            }
            prepareEditor(text);
            m_editor->setCursorPosition(
                {.paragraph = 0, .offset = static_cast<int>(text.length() / 2)});
        },
        [this]() {
            // Alternate word left and word right
            static bool goLeft = true;
            if (goLeft) {
                m_editor->moveCursorWordLeft();
            } else {
                m_editor->moveCursorWordRight();
            }
            goLeft = !goLeft;
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchCharacterInsertion()
{
    return runBenchmark(
        QStringLiteral("Character Insertion"),
        [this]() {
            // Setup: Start with some text
            prepareEditor(QStringLiteral("Initial text for insertion benchmark. "));
            m_editor->setCursorPosition({.paragraph = 0, .offset = 0});
        },
        [this]() {
            // Insert single character
            m_editor->insertText(QStringLiteral("x"));
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchBackspaceDeletion()
{
    return runBenchmark(
        QStringLiteral("Backspace Deletion"),
        [this]() {
            // Setup: Create text to delete
            const QString text(m_iterations + m_warmupIterations + 100, 'x');
            prepareEditor(text);
            m_editor->setCursorPosition({.paragraph = 0, .offset = static_cast<int>(text.length())});
        },
        [this]() {
            m_editor->deleteBackward();
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchDeleteKeyDeletion()
{
    return runBenchmark(
        QStringLiteral("Delete Key Deletion"),
        [this]() {
            // Setup: Create text to delete
            const QString text(m_iterations + m_warmupIterations + 100, 'x');
            prepareEditor(text);
            m_editor->setCursorPosition({.paragraph = 0, .offset = 0});
        },
        [this]() {
            m_editor->deleteForward();
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchRapidTyping()
{
    // Simulate typing at ~60 WPM (5 chars/word, 300 chars/min, 5 chars/sec)
    // We're measuring how fast the editor CAN handle typing, not limiting to 60 WPM
    return runBenchmark(
        QStringLiteral("Rapid Typing (simulated)"),
        [this]() {
            prepareEditor(QString());
            m_editor->setCursorPosition({.paragraph = 0, .offset = 0});
        },
        [this]() {
            // Cycle through common characters
            static const QString chars = QStringLiteral("The quick brown fox jumps over the lazy dog. ");
            static int charIndex = 0;
            m_editor->insertText(QString(chars[charIndex % chars.length()]));
            charIndex++;
        },
        [this]() {
            restoreEditor();
        });
}

BenchmarkResult EditorBenchmark::benchScrolling()
{
    return runBenchmark(
        QStringLiteral("Scrolling"),
        [this]() {
            // Setup: Create large document
            prepareEditor(numberedLines(
                SCROLLING_LINES, QStringLiteral("This is content for scroll benchmarking.")));
            m_editor->setScrollOffset(0);
        },
        [this]() {
            // Scroll up and down
            static double scrollPos = 0;
            static bool scrollDown = true;
            if (scrollDown) {
                scrollPos += SCROLL_STEP;
                if (scrollPos > SCROLL_DEPTH) {
                    scrollDown = false;
                }
            } else {
                scrollPos -= SCROLL_STEP;
                if (scrollPos < 0) {
                    scrollDown = true;
                }
            }
            m_editor->setScrollOffset(scrollPos);
        },
        [this]() {
            restoreEditor();
        });
}

// =============================================================================
// Batch Operations
// =============================================================================

std::vector<BenchmarkResult> EditorBenchmark::runAll()
{
    m_lastResults.clear();

    auto& logger = core::Logger::getInstance();
    logger.info("========================================");
    logger.info("EDITOR BENCHMARK - Running all benchmarks");
    logger.info("Iterations: {}, Warmup: {}", m_iterations, m_warmupIterations);
    logger.info("========================================");

    // Run cursor benchmarks
    auto cursorResults = runCursorBenchmarks();
    m_lastResults.insert(m_lastResults.end(), cursorResults.begin(), cursorResults.end());

    // Run editing benchmarks
    auto editResults = runEditingBenchmarks();
    m_lastResults.insert(m_lastResults.end(), editResults.begin(), editResults.end());

    // Run scroll benchmark
    m_lastResults.push_back(benchScrolling());

    // Summary
    logger.info("========================================");
    logger.info("BENCHMARK SUMMARY");
    logger.info("========================================");
    for (const auto& result : m_lastResults) {
        const double refOps = referenceOpsPerSecond(result.name);
        QString comparison;
        if (refOps > 0) {
            const double ratio = result.opsPerSecond / refOps;
            if (ratio >= 1.0) {
                comparison = QString(" [OK: %1x reference]").arg(ratio, 0, 'f', 1);
            } else {
                comparison = QString(" [SLOW: %1x reference]").arg(ratio, 0, 'f', 1);
            }
        }
        logger.info("{}{}", result.toString().toStdString(), comparison.toStdString());
    }
    logger.info("========================================");

    return m_lastResults;
}

std::vector<BenchmarkResult> EditorBenchmark::runCursorBenchmarks()
{
    std::vector<BenchmarkResult> results;

    results.push_back(benchCursorLeftRight());
    results.push_back(benchCursorUpDown());
    results.push_back(benchCursorWordNavigation());

    return results;
}

std::vector<BenchmarkResult> EditorBenchmark::runEditingBenchmarks()
{
    std::vector<BenchmarkResult> results;

    results.push_back(benchCharacterInsertion());
    results.push_back(benchBackspaceDeletion());
    results.push_back(benchDeleteKeyDeletion());
    results.push_back(benchRapidTyping());

    return results;
}

// =============================================================================
// Reference Values
// =============================================================================

double EditorBenchmark::referenceOpsPerSecond(const QString& benchmarkName)
{
    // Reference values based on achieved performance with 30% headroom
    //
    // These are AMBITIOUS targets based on actual benchmark results:
    // - Cursor Left/Right achieved: ~3,000 ops/sec
    // - Cursor Up/Down achieved: ~2,200 ops/sec
    // - Cursor Word Nav achieved: ~2,150 ops/sec
    // - Character Insertion achieved: ~1,380 ops/sec
    // - Backspace Deletion achieved: ~1,320 ops/sec
    // - Delete Key Deletion achieved: ~1,740 ops/sec
    // - Rapid Typing achieved: ~1,590 ops/sec
    // - Scrolling achieved: ~3,350 ops/sec
    //
    // Reference = ~70% of achieved (leaves 30% headroom for system variations)
    // Below these = performance regression detected!
    //
    static const QMap<QString, double> references = {
        // Cursor operations: ~70% of achieved performance
        {QStringLiteral("Cursor Left/Right"), 2000},       // achieved ~3,000
        {QStringLiteral("Cursor Up/Down"), 1500},          // achieved ~2,200
        {QStringLiteral("Cursor Word Navigation"), 1500},  // achieved ~2,150

        // Editing operations: ~70% of achieved performance
        {QStringLiteral("Character Insertion"), 1000},     // achieved ~1,380
        {QStringLiteral("Backspace Deletion"), 900},       // achieved ~1,320
        {QStringLiteral("Delete Key Deletion"), 1200},     // achieved ~1,740
        {QStringLiteral("Rapid Typing (simulated)"), 1100},// achieved ~1,590

        // Scrolling: ~70% of achieved performance
        {QStringLiteral("Scrolling"), 2300}                // achieved ~3,350
    };

    return references.value(benchmarkName, 0);
}

// =============================================================================
// Private Methods
// =============================================================================

BenchmarkResult EditorBenchmark::runBenchmark(
    const QString& name,
    const std::function<void()>& setup,
    const std::function<void()>& operation,
    const std::function<void()>& teardown)
{
    auto& logger = core::Logger::getInstance();
    logger.info("Starting benchmark: {}", name.toStdString());

    emit benchmarkStarted(name);

    // Run setup
    if (setup) {
        setup();
    }

    // Process events to ensure editor is ready
    QApplication::processEvents();

    // Warmup iterations (not measured)
    for (int i = 0; i < m_warmupIterations; ++i) {
        operation();
        if (i % WARMUP_EVENTS_EVERY == 0) {
            QApplication::processEvents();
        }
    }

    // Benchmark iterations
    std::vector<double> times;
    times.reserve(m_iterations);

    QElapsedTimer totalTimer;
    QElapsedTimer opTimer;

    totalTimer.start();

    for (int i = 0; i < m_iterations; ++i) {
        opTimer.start();
        operation();
        times.push_back(millisecondsOf(opTimer.nsecsElapsed()));

        // Process events periodically to keep UI responsive
        if (i % EVENTS_EVERY == 0) {
            QApplication::processEvents();
            emit progressUpdated(i, m_iterations);
        }
    }

    const qint64 totalNs = totalTimer.nsecsElapsed();
    const double totalMs = millisecondsOf(totalNs);

    // Calculate statistics
    BenchmarkResult result;
    result.name = name;
    result.iterations = m_iterations;
    result.totalMs = totalMs;
    result.avgMs = totalMs / m_iterations;
    result.opsPerSecond = m_iterations / secondsOf(totalNs);
    result.minMs = *std::ranges::min_element(times);
    result.maxMs = *std::ranges::max_element(times);

    // Teardown
    if (teardown) {
        teardown();
    }

    logger.info("  Result: {}", result.toString().toStdString());

    emit benchmarkCompleted(result);

    return result;
}

void EditorBenchmark::prepareEditor(const QString& textContent)
{
    // Save current state
    auto pos = m_editor->cursorPosition();
    m_savedCursorPara = pos.paragraph;
    m_savedCursorOffset = pos.offset;

    // For benchmark, we use existing editor content modification methods
    // Select all and delete, then insert new content
    m_editor->selectAll();
    if (m_editor->hasSelection()) {
        m_editor->deleteBackward();  // deleteBackward removes selection if one exists
    }

    // Insert test content
    if (!textContent.isEmpty()) {
        m_editor->insertText(textContent);
    }

    // Move cursor to start
    m_editor->setCursorPosition({.paragraph = 0, .offset = 0});

    // CRITICAL: Force layout calculation
    // QTextDocument layouts are created lazily during paint.
    // We need to ensure the widget is fully painted before benchmarking.
    m_editor->repaint();
    QApplication::processEvents();
}

void EditorBenchmark::restoreEditor()
{
    // Restore is simplified - benchmarks are typically run in isolation
    // Clear and add message
    m_editor->selectAll();
    if (m_editor->hasSelection()) {
        m_editor->deleteBackward();  // deleteBackward removes selection if one exists
    }
    m_editor->insertText(QStringLiteral("Benchmark complete. Original content not preserved."));
    m_editor->setCursorPosition({.paragraph = 0, .offset = 0});
}

} // namespace kalahari::editor
