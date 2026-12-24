// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_journal.h
/// @brief The places that keep the record of writing: the table of a database, and the
/// writer's journal of all the books
///
/// A project keeps the record of its own book in its project.db (ProjectDatabase), and the
/// writer's journal keeps the record of all the books in writing_journal.db next to the
/// settings, for the goals of the writer that are not the goals of one book. Both keep it in
/// the same table, by the functions of writing_activity_store.

#ifndef KALAHARI_CORE_WRITING_JOURNAL_H
#define KALAHARI_CORE_WRITING_JOURNAL_H

#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_awards.h"

#include <QDate>
#include <QList>
#include <QMap>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace kalahari::core {

namespace writing_activity_store {

/// @brief Makes the table of the record of writing when the database does not have it
/// @return false when it cannot be made
bool createTable(QSqlDatabase& db);

/// @brief Adds @p activity to the record: an entry of a slot, book and text already there
/// grows by its counts
/// @return false when it cannot be written; then nothing of it is written
bool add(QSqlDatabase& db, const QList<WritingActivity>& activity);

/// @brief The record of the days of the calendar from @p from to @p to (both included), of all
/// the books, or of the book @p bookId when it is not empty, by day and slot
QList<WritingActivity> read(const QSqlDatabase& db, const QDate& from, const QDate& to,
                            const QString& bookId = {});

}  // namespace writing_activity_store

/// @brief The writer's journal: the record of writing of all the books, the badges of the writer
/// and of the months, the goals each day had, the books finished and the challenges
class WritingJournal {
public:
    WritingJournal() = default;
    /// @brief Closes the journal
    ~WritingJournal();

    WritingJournal(const WritingJournal&) = delete;
    WritingJournal& operator=(const WritingJournal&) = delete;
    WritingJournal(WritingJournal&&) = delete;
    WritingJournal& operator=(WritingJournal&&) = delete;

    /// @brief The journal of the writer: writing_journal.db in the folder of the settings
    static QString defaultPath();

    /// @brief Opens the journal in the file @p path, made when it does not exist
    /// @return false when it cannot be opened (lastError() says why)
    bool open(const QString& path = defaultPath());

    /// @brief Closes the journal; nothing when it is not open
    void close();
    /// @brief Whether the journal is open
    [[nodiscard]] bool isOpen() const;

    /// @brief Adds what was written to the journal
    bool add(const QList<WritingActivity>& activity);

    /// @brief The record of the days of the calendar from @p from to @p to, of all the books or
    /// of one
    [[nodiscard]] QList<WritingActivity> activity(const QDate& from, const QDate& to,
                                                  const QString& bookId = {}) const;

    /// @brief The badges won by the writer and in the months (EarnedBadge::scope), by date
    [[nodiscard]] QList<EarnedBadge> badges() const;

    /// @brief Keep @p badges won; one won before stays as it was
    bool addBadges(const QList<EarnedBadge>& badges);

    /// @brief The daily goal each day had, as setDayGoals() kept it
    [[nodiscard]] QMap<QDate, int> dailyGoals() const;

    /// @brief The weekly goal each day had, as setDayGoals() kept it
    [[nodiscard]] QMap<QDate, int> weeklyGoals() const;

    /// @brief Keep the goals of @p day: its daily goal and the goal of its week
    bool setDayGoals(const QDate& day, int dailyGoal, int weeklyGoal);

    /// @brief The books that reached their length, by their ids
    [[nodiscard]] QStringList finishedBooks() const;

    /// @brief Keep that the book @p bookId reached its length on @p day; once
    bool addFinishedBook(const QString& bookId, const QDate& day);

    /// @brief The writer's challenges, in the order they were set
    [[nodiscard]] QList<WritingChallenge> challenges() const;

    /// @brief Keep a new challenge
    /// @return Its number (WritingChallenge::id); 0 when it cannot be kept
    int addChallenge(const WritingChallenge& challenge);

    /// @brief Keep that the challenge @p id was done on @p day
    bool setChallengeDone(int id, const QDate& day);

    /// @brief Forget the challenge @p id
    bool removeChallenge(int id);

    /// @brief Why opening the journal or a change of it failed last
    [[nodiscard]] QString lastError() const { return m_lastError; }

private:
    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_lastError;
};

}  // namespace kalahari::core

#endif  // KALAHARI_CORE_WRITING_JOURNAL_H
