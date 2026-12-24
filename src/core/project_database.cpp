// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_database.cpp
/// @brief Implementation of ProjectDatabase
///
/// OpenSpec #00041: SQLite Project Database

#include "kalahari/core/project_database.h"

#include "kalahari/core/database_schema_manager.h"
#include "kalahari/core/database_types.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_journal.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <functional>

namespace kalahari::core {

namespace {

/// The chapter in the row @p query is on; its query selects the columns of the chapters
ChapterInfo chapterOf(const QSqlQuery& query)
{
    const auto date = [&query](const QString& column) {
        return QDateTime::fromString(query.value(column).toString(), Qt::ISODate);
    };
    ChapterInfo ch;
    ch.id = query.value(QStringLiteral("id")).toString();
    ch.path = query.value(QStringLiteral("path")).toString();
    ch.title = query.value(QStringLiteral("title")).toString();
    ch.status = query.value(QStringLiteral("status")).toString();
    ch.wordCount = query.value(QStringLiteral("word_count")).toInt();
    ch.characterCount = query.value(QStringLiteral("character_count")).toInt();
    ch.orderIndex = query.value(QStringLiteral("order_index")).toInt();
    ch.createdAt = date(QStringLiteral("created_at"));
    ch.modifiedAt = date(QStringLiteral("modified_at"));
    return ch;
}

}  // namespace

ProjectDatabase::ProjectDatabase() = default;

ProjectDatabase::~ProjectDatabase()
{
    close();
}

// =============================================================================
// Connection Management
// =============================================================================

bool ProjectDatabase::open(const QString& projectPath)
{
    if (isOpen()) {
        close();
    }

    m_projectPath = projectPath;
    m_connectionName = "project_" + QUuid::createUuid().toString(QUuid::WithoutBraces);

    const QString dbPath = QDir(projectPath).filePath("project.db");

    // Create database if it doesn't exist
    if (!QFile::exists(dbPath)) {
        Logger::getInstance().info("ProjectDatabase: Creating new database");
        if (!DatabaseSchemaManager::createEmptyDatabase(dbPath)) {
            m_lastError = "Failed to create database";
            return false;
        }
    }

    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    m_db.setDatabaseName(dbPath);

    if (!m_db.open()) {
        m_lastError = m_db.lastError().text();
        Logger::getInstance().error("ProjectDatabase: Cannot open: {}", m_lastError.toStdString());
        return false;
    }

    configurePragmas();
    // Books made before the record of writing get its table now
    if (!writing_activity_store::createTable(m_db)) {
        Logger::getInstance().warn("ProjectDatabase: No table of the record of writing: {}",
                                   m_db.lastError().text().toStdString());
    }

    Logger::getInstance().info("ProjectDatabase: Opened {}", dbPath.toStdString());
    return true;
}

void ProjectDatabase::close()
{
    if (!isOpen()) {
        return;
    }

    const QString connName = m_connectionName;
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connName);
    m_connectionName.clear();

    Logger::getInstance().info("ProjectDatabase: Closed");
}

bool ProjectDatabase::isOpen() const
{
    return m_db.isOpen();
}

bool ProjectDatabase::checkpoint()
{
    if (!isOpen()) {
        return false;
    }
    // TRUNCATE also empties the log, so nothing is left only in it
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("PRAGMA wal_checkpoint(TRUNCATE)")) || !query.next()) {
        m_lastError = query.lastError().text();
        return false;
    }
    // The first column is 1 when another connection kept the checkpoint from finishing
    return query.value(0).toInt() == 0;
}

void ProjectDatabase::configurePragmas()
{
    QSqlQuery query(m_db);
    query.exec("PRAGMA journal_mode=WAL");
    query.exec("PRAGMA synchronous=NORMAL");
    query.exec("PRAGMA foreign_keys=ON");
}

bool ProjectDatabase::execSql(const QString& sql)
{
    QSqlQuery query(m_db);
    if (!query.exec(sql)) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool ProjectDatabase::executeInTransaction(const std::function<bool()>& operation)
{
    if (!m_db.transaction()) {
        m_lastError = "Failed to start transaction";
        return false;
    }

    if (operation()) {
        m_db.commit();
        return true;
    } else {
        m_db.rollback();
        return false;
    }
}

// =============================================================================
// Book Metadata
// =============================================================================

QString ProjectDatabase::getMetadata(const QString& key, const QString& defaultValue) const
{
    QSqlQuery query(m_db);
    query.prepare("SELECT value FROM book_metadata WHERE key = ?");
    query.addBindValue(key);

    if (query.exec() && query.next()) {
        return query.value(0).toString();
    }
    return defaultValue;
}

void ProjectDatabase::setMetadata(const QString& key, const QString& value)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO book_metadata (key, value) VALUES (?, ?)");
    query.addBindValue(key);
    query.addBindValue(value);
    query.exec();
}

// =============================================================================
// Chapters
// =============================================================================

QList<ChapterInfo> ProjectDatabase::getAllChapters() const
{
    QList<ChapterInfo> chapters;
    QSqlQuery query(m_db);
    query.exec("SELECT id, path, title, status, word_count, character_count, "
               "order_index, created_at, modified_at FROM chapters ORDER BY order_index");

    while (query.next()) {
        chapters.append(chapterOf(query));
    }
    return chapters;
}

ChapterInfo ProjectDatabase::getChapter(const QString& id) const
{
    QSqlQuery query(m_db);
    query.prepare("SELECT id, path, title, status, word_count, character_count, "
                  "order_index, created_at, modified_at FROM chapters WHERE id = ?");
    query.addBindValue(id);

    return query.exec() && query.next() ? chapterOf(query) : ChapterInfo();
}

void ProjectDatabase::saveChapter(const ChapterInfo& chapter)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO chapters "
                  "(id, path, title, status, word_count, character_count, order_index, created_at, modified_at) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(chapter.id);
    query.addBindValue(chapter.path);
    query.addBindValue(chapter.title);
    query.addBindValue(chapter.status);
    query.addBindValue(chapter.wordCount);
    query.addBindValue(chapter.characterCount);
    query.addBindValue(chapter.orderIndex);
    query.addBindValue(chapter.createdAt.toString(Qt::ISODate));
    query.addBindValue(chapter.modifiedAt.toString(Qt::ISODate));
    query.exec();
}

void ProjectDatabase::deleteChapter(const QString& id)
{
    QSqlQuery query(m_db);
    query.prepare("DELETE FROM chapters WHERE id = ?");
    query.addBindValue(id);
    query.exec();
}

void ProjectDatabase::addChapterHistory(const QString& chapterId, const QString& action,
                                        const QString& author)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT INTO chapter_history (chapter_id, action, author, timestamp) "
                  "VALUES (?, ?, ?, ?)");
    query.addBindValue(chapterId);
    query.addBindValue(action);
    query.addBindValue(author);
    query.addBindValue(QDateTime::currentDateTime().toString(Qt::ISODate));
    query.exec();
}

// =============================================================================
// Session Statistics
// =============================================================================

void ProjectDatabase::recordSessionStats(const SessionStats& stats)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT INTO session_stats "
                  "(timestamp, document_id, words_written, words_deleted, active_minutes, hour) "
                  "VALUES (?, ?, ?, ?, ?, ?)");
    query.addBindValue(stats.timestamp.toString(Qt::ISODate));
    query.addBindValue(stats.documentId);
    query.addBindValue(stats.wordsWritten);
    query.addBindValue(stats.wordsDeleted);
    query.addBindValue(stats.activeMinutes);
    query.addBindValue(stats.hour);
    query.exec();
}

QList<SessionStats> ProjectDatabase::getStatsBetween(const QDateTime& from,
                                                     const QDateTime& to) const
{
    QList<SessionStats> stats;
    QSqlQuery query(m_db);
    query.prepare("SELECT id, timestamp, document_id, words_written, words_deleted, "
                  "active_minutes, hour FROM session_stats "
                  "WHERE timestamp >= ? AND timestamp <= ? ORDER BY timestamp");
    query.addBindValue(from.toString(Qt::ISODate));
    query.addBindValue(to.toString(Qt::ISODate));

    if (query.exec()) {
        while (query.next()) {
            SessionStats s;
            s.id = query.value(QStringLiteral("id")).toInt();
            s.timestamp = QDateTime::fromString(query.value(QStringLiteral("timestamp")).toString(),
                                                Qt::ISODate);
            s.documentId = query.value(QStringLiteral("document_id")).toString();
            s.wordsWritten = query.value(QStringLiteral("words_written")).toInt();
            s.wordsDeleted = query.value(QStringLiteral("words_deleted")).toInt();
            s.activeMinutes = query.value(QStringLiteral("active_minutes")).toInt();
            s.hour = query.value(QStringLiteral("hour")).toInt();
            stats.append(s);
        }
    }
    return stats;
}

AggregatedStats ProjectDatabase::getAggregatedStats() const
{
    AggregatedStats agg;
    QSqlQuery query(m_db);

    query.exec("SELECT COUNT(*), SUM(word_count), SUM(character_count) FROM chapters");
    if (query.next()) {
        agg.totalChapters = query.value(0).toInt();
        agg.totalWords = query.value(1).toInt();
        agg.totalCharacters = query.value(2).toInt();
    }

    query.exec("SELECT COUNT(*), SUM(active_minutes), MIN(timestamp), MAX(timestamp) "
               "FROM session_stats");
    if (query.next()) {
        agg.totalSessions = query.value(0).toInt();
        agg.totalActiveMinutes = query.value(1).toInt();
        agg.firstSession = QDateTime::fromString(query.value(2).toString(), Qt::ISODate);
        agg.lastSession = QDateTime::fromString(query.value(3).toString(), Qt::ISODate);
    }

    query.exec("SELECT AVG(words_written) FROM session_stats");
    if (query.next()) {
        agg.averageWordsPerSession = query.value(0).toInt();
    }

    return agg;
}

// =============================================================================
// Styles
// =============================================================================

QList<ParagraphStyle> ProjectDatabase::getParagraphStyles() const
{
    QList<ParagraphStyle> styles;
    QSqlQuery query(m_db);
    query.exec("SELECT id, name, base_style, properties FROM paragraph_styles ORDER BY name");

    while (query.next()) {
        ParagraphStyle s;
        s.id = query.value(0).toString();
        s.name = query.value(1).toString();
        s.baseStyle = query.value(2).toString();

        const QString propsJson = query.value(3).toString();
        if (!propsJson.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(propsJson.toUtf8());
            s.properties = doc.object().toVariantMap();
        }
        styles.append(s);
    }
    return styles;
}

void ProjectDatabase::saveParagraphStyle(const ParagraphStyle& style)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO paragraph_styles "
                  "(id, name, base_style, properties) VALUES (?, ?, ?, ?)");
    query.addBindValue(style.id);
    query.addBindValue(style.name);
    query.addBindValue(style.baseStyle);

    const QJsonDocument doc(QJsonObject::fromVariantMap(style.properties));
    query.addBindValue(QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
    query.exec();
}

void ProjectDatabase::deleteParagraphStyle(const QString& id)
{
    QSqlQuery query(m_db);
    query.prepare("DELETE FROM paragraph_styles WHERE id = ?");
    query.addBindValue(id);
    query.exec();
}

QList<CharacterStyle> ProjectDatabase::getCharacterStyles() const
{
    QList<CharacterStyle> styles;
    QSqlQuery query(m_db);
    query.exec("SELECT id, name, properties FROM character_styles ORDER BY name");

    while (query.next()) {
        CharacterStyle s;
        s.id = query.value(0).toString();
        s.name = query.value(1).toString();

        const QString propsJson = query.value(2).toString();
        if (!propsJson.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(propsJson.toUtf8());
            s.properties = doc.object().toVariantMap();
        }
        styles.append(s);
    }
    return styles;
}

void ProjectDatabase::saveCharacterStyle(const CharacterStyle& style)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO character_styles "
                  "(id, name, properties) VALUES (?, ?, ?)");
    query.addBindValue(style.id);
    query.addBindValue(style.name);

    const QJsonDocument doc(QJsonObject::fromVariantMap(style.properties));
    query.addBindValue(QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
    query.exec();
}

void ProjectDatabase::deleteCharacterStyle(const QString& id)
{
    QSqlQuery query(m_db);
    query.prepare("DELETE FROM character_styles WHERE id = ?");
    query.addBindValue(id);
    query.exec();
}

// =============================================================================
// Record of writing
// =============================================================================

bool ProjectDatabase::addWritingActivity(const QList<WritingActivity>& activity)
{
    if (!isOpen()) {
        return false;
    }
    return writing_activity_store::add(m_db, activity);
}

QList<WritingActivity> ProjectDatabase::writingActivity(const QDate& from, const QDate& to) const
{
    if (!isOpen()) {
        return {};
    }
    return writing_activity_store::read(m_db, from, to);
}

// =============================================================================
// Settings
// =============================================================================

QVariant ProjectDatabase::getSetting(const QString& key, const QVariant& defaultValue) const
{
    QSqlQuery query(m_db);
    query.prepare("SELECT value FROM settings WHERE key = ?");
    query.addBindValue(key);

    if (query.exec() && query.next()) {
        return query.value(0);
    }
    return defaultValue;
}

void ProjectDatabase::setSetting(const QString& key, const QVariant& value)
{
    QSqlQuery query(m_db);
    query.prepare("INSERT OR REPLACE INTO settings (key, value) VALUES (?, ?)");
    query.addBindValue(key);
    query.addBindValue(value.toString());
    query.exec();
}

} // namespace kalahari::core
