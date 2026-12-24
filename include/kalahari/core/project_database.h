// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_database.h
/// @brief SQLite database for project metadata and settings
///
/// ProjectDatabase provides CRUD operations for all project data stored in SQLite.
/// Content files (.kchapter) remain as files - only metadata is in the database.
///
/// OpenSpec #00041: SQLite Project Database

#ifndef KALAHARI_CORE_PROJECT_DATABASE_H
#define KALAHARI_CORE_PROJECT_DATABASE_H

#include "kalahari/core/database_types.h"
#include "kalahari/core/writing_activity.h"

#include <QDateTime>
#include <QLatin1String>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QVariant>

#include <functional>

namespace kalahari::core {

/// @brief SQLite database wrapper for project data
///
/// Manages project.db file with:
/// - Book metadata (title, author, etc.)
/// - Chapter metadata (not content)
/// - Session statistics
/// - Styles and settings
class ProjectDatabase {
public:
    /// @brief A database not open yet (open())
    ProjectDatabase();
    /// @brief Closes the database
    ~ProjectDatabase();

    ProjectDatabase(const ProjectDatabase&) = delete;
    ProjectDatabase& operator=(const ProjectDatabase&) = delete;
    ProjectDatabase(ProjectDatabase&&) = delete;
    ProjectDatabase& operator=(ProjectDatabase&&) = delete;

    /// @name The files of the database in a book's folder
    /// @{
    /// @brief The database
    static constexpr QLatin1String FILE_NAME{"project.db"};
    /// @brief Its write-ahead log: the changes not yet written to the database file
    static constexpr QLatin1String LOG_FILE{"project.db-wal"};
    /// @brief The shared memory of the log, which serves only the program that has it open
    static constexpr QLatin1String SHARED_MEMORY_FILE{"project.db-shm"};
    /// @brief The journal of a transaction of a database without a write-ahead log
    static constexpr QLatin1String JOURNAL_FILE{"project.db-journal"};
    /// @}

    // =========================================================================
    // Connection Management
    // =========================================================================

    /// @brief Open database for project
    /// @param projectPath Path to project directory
    /// @return true on success
    bool open(const QString& projectPath);

    /// @brief Close database connection
    void close();

    /// @brief Check if database is open
    [[nodiscard]] bool isOpen() const;

    /// @brief Write what the database's write-ahead log holds to the database file, so that a
    /// copy of project.db alone has everything
    /// @return false when the database is not open or the log cannot be written
    bool checkpoint();

    /// @brief Get project path
    [[nodiscard]] QString projectPath() const { return m_projectPath; }

    // =========================================================================
    // Book Metadata
    // =========================================================================

    /// @brief The value of the book's metadata @p key; @p defaultValue when it has none
    [[nodiscard]] QString getMetadata(const QString& key, const QString& defaultValue = {}) const;
    /// @brief Sets the book's metadata @p key to @p value, adding or replacing it
    void setMetadata(const QString& key, const QString& value);

    // =========================================================================
    // Chapters
    // =========================================================================

    /// @brief All the chapters, in their order
    [[nodiscard]] QList<ChapterInfo> getAllChapters() const;
    /// @brief The chapter @p id; an empty ChapterInfo when there is none
    [[nodiscard]] ChapterInfo getChapter(const QString& id) const;
    /// @brief Adds @p chapter, or replaces the one of its id
    void saveChapter(const ChapterInfo& chapter);
    /// @brief Removes the chapter @p id
    void deleteChapter(const QString& id);
    /// @brief Adds @p action of @p author on the chapter @p chapterId, now, to the chapters'
    /// history
    void addChapterHistory(const QString& chapterId, const QString& action,
                          const QString& author = {});

    // =========================================================================
    // Session Statistics
    // =========================================================================

    /// @brief Adds a session of writing to the statistics
    void recordSessionStats(const SessionStats& stats);
    /// @brief The sessions of writing from @p from to @p to (both included), in the order of time
    [[nodiscard]] QList<SessionStats> getStatsBetween(const QDateTime& from,
                                                      const QDateTime& to) const;
    /// @brief The totals of the chapters and of the sessions of writing
    [[nodiscard]] AggregatedStats getAggregatedStats() const;

    // =========================================================================
    // Record of writing (the statistics and goals of writing)
    // =========================================================================

    /// @brief Adds what was written in this book to its record of writing
    bool addWritingActivity(const QList<WritingActivity>& activity);

    /// @brief The record of writing of this book on the days of the calendar from @p from to
    /// @p to (both included)
    [[nodiscard]] QList<WritingActivity> writingActivity(const QDate& from, const QDate& to) const;

    // =========================================================================
    // Styles
    // =========================================================================

    /// @brief All the paragraph styles, by name
    [[nodiscard]] QList<ParagraphStyle> getParagraphStyles() const;
    /// @brief Adds @p style, or replaces the one of its id
    void saveParagraphStyle(const ParagraphStyle& style);
    /// @brief Removes the paragraph style @p id
    void deleteParagraphStyle(const QString& id);

    /// @brief All the character styles, by name
    [[nodiscard]] QList<CharacterStyle> getCharacterStyles() const;
    /// @brief Adds @p style, or replaces the one of its id
    void saveCharacterStyle(const CharacterStyle& style);
    /// @brief Removes the character style @p id
    void deleteCharacterStyle(const QString& id);

    // =========================================================================
    // Settings
    // =========================================================================

    /// @brief The value of the project's setting @p key; @p defaultValue when it has none
    [[nodiscard]] QVariant getSetting(const QString& key, const QVariant& defaultValue = {}) const;
    /// @brief Sets the project's setting @p key to @p value, adding or replacing it
    void setSetting(const QString& key, const QVariant& value);

    // =========================================================================
    // Utility
    // =========================================================================

    /// @brief Runs @p operation in a transaction: committed when it returns true, else rolled back
    bool executeInTransaction(const std::function<bool()>& operation);
    /// @brief What went wrong last
    [[nodiscard]] QString lastError() const { return m_lastError; }

private:
    bool execSql(const QString& sql);
    void configurePragmas();

    QSqlDatabase m_db;
    QString m_projectPath;
    QString m_connectionName;
    QString m_lastError;
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_PROJECT_DATABASE_H
