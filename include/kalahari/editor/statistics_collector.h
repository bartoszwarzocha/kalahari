// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file statistics_collector.h
/// @brief Real-time document statistics collection and session tracking (OpenSpec #00042 Phase 6)
///
/// StatisticsCollector provides:
/// - Real-time word/character/paragraph counting
/// - Writing session tracking (words written/deleted, time of writing)
/// - The record of writing in 5-minute slots (core::WritingRecorder), saved every minute to
///   the book's project.db and to the writer's journal of all the books
///
/// The collector uses an observer pattern to track document changes.

#ifndef KALAHARI_EDITOR_STATISTICS_COLLECTOR_H
#define KALAHARI_EDITOR_STATISTICS_COLLECTOR_H

#include <kalahari/core/writing_activity.h>

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

// Forward declarations
namespace kalahari::editor {
class BookEditor;
} // namespace kalahari::editor

namespace kalahari::core {
class ProjectDatabase;
class WritingJournal;
struct WritingRules;
} // namespace kalahari::core

namespace kalahari::editor {

/// @brief Real-time statistics collector for document editing
///
/// Tracks document statistics (words, characters, paragraphs) and session
/// metrics (words written/deleted, active time). Integrates with ProjectDatabase
/// for persistent storage of hourly statistics.
///
/// Usage:
/// @code
/// auto collector = new StatisticsCollector(this);
/// collector->setDocument(document);
/// collector->setDatabase(database);
/// collector->startSession();
///
/// // Connect to statistics updates
/// connect(collector, &StatisticsCollector::statisticsChanged,
///         this, &MyWidget::updateStatusBar);
/// @endcode
class StatisticsCollector : public QObject {
    Q_OBJECT

public:
    /// @brief Construct a statistics collector
    /// @param parent Parent QObject for ownership
    explicit StatisticsCollector(QObject* parent = nullptr);

    /// @brief Destructor - automatically ends session if active
    ~StatisticsCollector() override;

    StatisticsCollector(const StatisticsCollector&) = delete;
    StatisticsCollector& operator=(const StatisticsCollector&) = delete;
    StatisticsCollector(StatisticsCollector&&) = delete;
    StatisticsCollector& operator=(StatisticsCollector&&) = delete;

    // =========================================================================
    // Setup
    // =========================================================================

    /// @brief Set the editor to track
    ///
    /// The words written and deleted are counted in it from now on: its text as it is now,
    /// a text loaded into it later and new rules of counting are not words written. An
    /// editor destroyed while it is tracked is forgotten.
    /// @param editor BookEditor to monitor (nullptr to disconnect)
    /// @note Previous editor is automatically disconnected
    void setBookEditor(BookEditor* editor);

    /// @brief Set the database for statistics persistence
    /// @param database ProjectDatabase that keeps the record of writing of the book (nullptr
    ///        to disable)
    void setDatabase(core::ProjectDatabase* database);

    /// @brief The writer's journal of all the books, which gets the record of writing too
    /// (nullptr: none)
    void setJournal(core::WritingJournal* journal);

    /// @brief The id of the book the record of writing is about (its project id)
    void setBookId(const QString& bookId);

    /// @brief The rules of the writer: the idle time and the limit of a change that is not
    /// writing
    void setRules(const core::WritingRules& rules);

    /// @brief The record of writing not saved yet
    [[nodiscard]] const QList<core::WritingActivity>& pendingActivity() const;

    // =========================================================================
    // Real-time Statistics (from current document)
    // =========================================================================

    /// @brief Get the word count of the current document
    /// @return Number of words (0 if no document)
    [[nodiscard]] int wordCount() const;

    /// @brief Get the character count including spaces
    /// @return Number of characters, without the paragraph and line breaks (0 if no
    ///         document)
    [[nodiscard]] int characterCount() const;

    /// @brief Get the character count excluding spaces
    /// @return Number of characters without spaces (0 if no document)
    [[nodiscard]] int characterCountNoSpaces() const;

    /// @brief Get the paragraph count
    /// @return Number of paragraphs with text, as core::countText() counts them (0 if no
    ///         document)
    [[nodiscard]] int paragraphCount() const;

    /// @brief Get estimated reading time in minutes
    /// @return core::readingMinutes() of the words
    [[nodiscard]] int estimatedReadingTime() const;

    // =========================================================================
    // Session Tracking
    // =========================================================================

    /// @brief Start a new writing session
    /// @note If a session is already active, this is a no-op
    void startSession();

    /// @brief End the current writing session
    /// @note Flushes statistics to database before ending
    void endSession();

    /// @brief Check if a session is currently active
    /// @return true if session is active
    [[nodiscard]] bool isSessionActive() const;

    /// @brief Force flush statistics to database
    /// @note Normally called automatically by timer
    void flush();

    // =========================================================================
    // Session Statistics Getters
    // =========================================================================

    /// @brief Get words written in current session
    /// @return Number of new words added this session
    [[nodiscard]] int wordsWrittenThisSession() const;

    /// @brief Get words deleted in current session
    /// @return Number of words removed this session
    [[nodiscard]] int wordsDeletedThisSession() const;

    /// @brief Words pasted or dropped in the current session, less the pastes undone; they
    /// are kept apart from the words written
    [[nodiscard]] int wordsPastedThisSession() const;

    /// @brief Get active editing time in current session
    /// @return Minutes of active editing (excludes idle time)
    [[nodiscard]] int activeMinutesThisSession() const;

    /// @brief Time of writing in the current session, without the pauses longer than the idle
    /// time
    [[nodiscard]] qint64 activeMsThisSession() const;

    /// @brief Get session duration in minutes
    /// @return Total minutes since session start
    [[nodiscard]] int sessionDurationMinutes() const;

signals:
    /// @brief Emitted when statistics change
    /// @param words Current word count
    /// @param chars Current character count
    /// @param paragraphs Current paragraph count
    void statisticsChanged(int words, int chars, int paragraphs);

    /// @brief Emitted when session statistics are updated
    /// @param wordsWritten Total words written this session
    /// @param wordsDeleted Total words deleted this session
    /// @param activeMinutes Active editing minutes this session
    void sessionStatsUpdated(int wordsWritten, int wordsDeleted, int activeMinutes);

    /// @brief Emitted when words or time of writing were recorded (pendingActivity() changed)
    void writingRecorded();

    /// @brief Emitted when the record not saved yet was saved: it is no longer in
    /// pendingActivity(), and it is @p activity
    void activitySaved(const QList<kalahari::core::WritingActivity>& activity);

    /// @brief Emitted when a change of more words at once than the limit was not counted
    void largeChangeSkipped(int words);

private slots:
    /// @brief Handle flush timer timeout
    void onFlushTimer();

    /// @brief Tell the counts (statisticsChanged()) once the editing stops for a moment
    void announceStatistics();

    /// @brief Count from the counts of now, with no words written or deleted
    void rebase();

    /// @brief Forget the tracked editor when it is destroyed
    void onEditorDestroyed(QObject* object);

    /// @brief Text was pasted, or a paste undone or redone: its words are pasted words (the
    /// words typed into the level of undo of a paste, written or deleted)
    void onPastingFinished(int level, bool undoOrRedo);

    /// @brief A paste or text moved to or from another text follows: it is counted when it is
    /// made (onPastingFinished(), rebase()), not as the change it makes
    void startAnnouncedChange();

private:
    /// @brief Called when editor content changes
    void onContentChanged();

    /// @brief Count the change just made: its words are written or deleted when it is the
    /// writer's own @p writing (BookEditor::isWriting())
    void countChange(bool writing);

    /// @brief Recalculate all statistics from document
    void recalculateStats();

    /// @brief The text of the book that @p editor shows: the "elementId" of the panel it is in
    static QString elementIdOf(const BookEditor* editor);

    // Editor and database
    BookEditor* m_editor{nullptr};
    core::ProjectDatabase* m_database{nullptr};
    core::WritingJournal* m_journal{nullptr};
    QString m_bookId;
    QString m_elementId;

    // The record of writing in 5-minute slots, until it is saved
    core::WritingRecorder m_recorder;

    // Cached statistics (real-time)
    int m_wordCount{0};
    int m_characterCount{0};
    int m_characterCountNoSpaces{0};
    int m_paragraphCount{0};

    // Session tracking
    bool m_sessionActive{false};
    QDateTime m_sessionStart;
    bool m_announcedChange{false};  ///< startAnnouncedChange() until the change is made
    /// The words each paste brought, by its level of undo (BookEditor::pastingFinished()),
    /// for each editor: an editor keeps its undo while another one is followed
    QHash<const QObject*, QHash<int, int>> m_pastedAtLevel;

    // Auto-flush timer
    QTimer* m_flushTimer{nullptr};

    // statisticsChanged() once the editing stops for a moment
    QTimer* m_debounceTimer{nullptr};

    // Constants
    static constexpr int FLUSH_INTERVAL_MS = 60 * 1000;  ///< The record is saved every minute
    static constexpr int STATS_DEBOUNCE_MS = 250;        ///< announceStatistics() after it
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_STATISTICS_COLLECTOR_H
