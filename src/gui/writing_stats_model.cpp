// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_model.cpp
/// @brief The statistics of writing of the writer and of the open book

#include "kalahari/gui/writing_stats_model.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_database.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_goals.h"
#include "kalahari/core/writing_plan.h"
#include "kalahari/editor/statistics_collector.h"

#include <QTimer>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief The day the record is read from: all of it is later
const QDate& firstDay()
{
    static const QDate first(2000, 1, 1);
    return first;
}

/// @brief The day the record is read to: all of it is earlier
const QDate& lastDay()
{
    static const QDate last(2999, 12, 31);
    return last;
}

}  // namespace

WritingStatsModel::WritingStatsModel(QObject* parent)
    : QObject(parent)
    , m_rules(core::WritingRules::fromSettings())
    , m_journalRecord(m_rules)
    , m_bookRecord(m_rules)
    , m_changeTimer(new QTimer(this))
    , m_minuteTimer(new QTimer(this))
{
    m_changeTimer->setSingleShot(true);
    m_changeTimer->setInterval(CHANGE_INTERVAL_MS);
    connect(m_changeTimer, &QTimer::timeout, this, &WritingStatsModel::changed);

    m_minuteTimer->setInterval(static_cast<int>(core::MS_PER_MINUTE));
    connect(m_minuteTimer, &QTimer::timeout, this, &WritingStatsModel::changed);
    m_minuteTimer->start();

    // The settings may change on another thread: the rules change on this one
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (key.rfind("stats.", 0) == 0) {
                QMetaObject::invokeMethod(this, "reloadRules", Qt::QueuedConnection);
            }
        });
}

WritingStatsModel::~WritingStatsModel()
{
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

bool WritingStatsModel::openJournal(const QString& path)
{
    if (!m_journal.open(path)) {
        core::Logger::getInstance().warn("WritingStatsModel: the writer's journal cannot be "
                                         "opened: {}",
                                         m_journal.lastError().toStdString());
        return false;
    }
    m_journalRecord.setActivity(m_journal.activity(firstDay(), lastDay()));
    if (m_collector != nullptr) {
        m_collector->setJournal(&m_journal);
    }
    schedule();
    return true;
}

void WritingStatsModel::setCollector(editor::StatisticsCollector* collector)
{
    if (m_collector == collector) {
        return;
    }
    if (m_collector != nullptr) {
        disconnect(m_collector, nullptr, this, nullptr);
    }
    m_collector = collector;
    if (m_collector != nullptr) {
        m_collector->setJournal(m_journal.isOpen() ? &m_journal : nullptr);
        m_collector->setRules(m_rules);
        m_collector->setBookId(m_bookId);
        connect(m_collector, &QObject::destroyed, this, [this]() { m_collector = nullptr; });
        connect(m_collector, &editor::StatisticsCollector::writingRecorded, this,
                &WritingStatsModel::schedule);
        // What it saved is in the book and in the journal now
        connect(m_collector, &editor::StatisticsCollector::activitySaved, this,
                [this](const QList<core::WritingActivity>& activity) {
                    if (m_journal.isOpen()) {
                        m_journalRecord.addActivity(activity);
                    }
                    if (m_database != nullptr) {
                        m_bookRecord.addActivity(activity);
                    }
                    schedule();
                });
    }
    schedule();
}

editor::StatisticsCollector* WritingStatsModel::collector() const
{
    return m_collector;
}

void WritingStatsModel::setBook(core::ProjectDatabase* database, const QString& bookId,
                                bool readOnly)
{
    m_database = database;
    m_bookId = database != nullptr ? bookId : QString();
    m_bookReadOnly = database != nullptr && readOnly;
    // One book until setVolume() says which volume of a series
    m_goalsKey.clear();
    m_volumeTexts.clear();
    if (m_collector != nullptr) {
        m_collector->setBookId(m_bookId);
    }
    readBook();
    emit goalsChanged();
    emit planChanged();
    schedule();
}

void WritingStatsModel::readBook()
{
    m_bookRecord.setActivity({});
    if (m_database != nullptr && m_database->isOpen()) {
        m_bookRecord.setActivity(m_database->writingActivity(firstDay(), lastDay()));
    }
    readGoals();
}

void WritingStatsModel::readGoals()
{
    m_goals = {};
    m_plan = {};
    if (m_database == nullptr || !m_database->isOpen()) {
        return;
    }
    const QString key = goalsKey();
    m_goals = core::BookGoals::fromJson(m_database->getSetting(key).toString());
    m_plan = core::WritingPlan::fromJson(
        m_database->getSetting(core::WritingPlan::settingKeyOf(key)).toString());
}

QString WritingStatsModel::goalsKey() const
{
    return m_goalsKey.isEmpty() ? QString::fromLatin1(core::BookGoals::SETTING_KEY) : m_goalsKey;
}

void WritingStatsModel::setVolume(const QString& goalsKey, const QSet<QString>& elementIds)
{
    if (goalsKey == m_goalsKey && elementIds == m_volumeTexts) {
        return;
    }
    const bool otherGoals = goalsKey != m_goalsKey;
    m_goalsKey = goalsKey;
    m_volumeTexts = goalsKey.isEmpty() ? QSet<QString>() : elementIds;
    if (otherGoals) {
        readGoals();
        emit goalsChanged();
        emit planChanged();
    }
    schedule();
}

core::WritingStatistics WritingStatsModel::volumeStatistics() const
{
    if (m_goalsKey.isEmpty()) {
        return bookStatistics();
    }
    return bookStatistics().ofTexts(m_volumeTexts);
}

void WritingStatsModel::setSeriesWordsSource(std::function<int()> source)
{
    m_seriesWords = std::move(source);
    schedule();
}

int WritingStatsModel::seriesWords() const
{
    return m_database != nullptr && m_seriesWords ? m_seriesWords() : -1;
}

void WritingStatsModel::setBookWordsSource(std::function<int()> source)
{
    m_bookWords = std::move(source);
    schedule();
}

void WritingStatsModel::setPlannedTextsSource(
    std::function<QHash<QString, core::PlannedText>()> source)
{
    m_plannedTexts = std::move(source);
    schedule();
}

int WritingStatsModel::bookWords() const
{
    return m_database != nullptr && m_bookWords ? m_bookWords() : 0;
}

int WritingStatsModel::bookWordsAtStartOfToday() const
{
    return bookWords() - volumeStatistics().textGrowth(today());
}

bool WritingStatsModel::setGoals(const core::BookGoals& goals)
{
    if (m_database == nullptr || !m_database->isOpen() || m_bookReadOnly) {
        return false;
    }
    core::BookGoals sorted = goals;
    sorted.sortDeadlines();
    if (sorted == m_goals) {
        return true;
    }
    m_database->setSetting(goalsKey(), sorted.toJson());
    m_goals = sorted;
    emit goalsChanged();
    schedule();
    return true;
}

bool WritingStatsModel::setPlan(const core::WritingPlan& plan)
{
    if (m_database == nullptr || !m_database->isOpen() || m_bookReadOnly) {
        return false;
    }
    // As the setting keeps it: what an empty plan of a text means is the same on both sides
    const core::WritingPlan kept = core::WritingPlan::fromJson(plan.toJson());
    if (kept == m_plan) {
        return true;
    }
    m_database->setSetting(core::WritingPlan::settingKeyOf(goalsKey()), kept.toJson());
    m_plan = kept;
    emit planChanged();
    // The daily goal of the schedule changes with it
    if (m_goals.dailyGoalFromPlan) {
        emit goalsChanged();
    }
    return true;
}

void WritingStatsModel::reloadRules()
{
    const core::WritingRules rules = core::WritingRules::fromSettings();
    m_rules = rules;
    m_journalRecord.setRules(rules);
    m_bookRecord.setRules(rules);
    if (m_collector != nullptr) {
        m_collector->setRules(rules);
    }
    schedule();
}

core::WritingStatistics WritingStatsModel::goalStatistics() const
{
    return m_rules.allBooks ? journalStatistics() : bookStatistics();
}

core::WritingStatistics WritingStatsModel::bookStatistics() const
{
    core::WritingStatistics statistics = m_bookRecord;
    if (m_database != nullptr && m_collector != nullptr) {
        statistics.addActivity(m_collector->pendingActivity());
    }
    return statistics;
}

core::WritingStatistics WritingStatsModel::journalStatistics() const
{
    core::WritingStatistics statistics = m_journalRecord;
    if (m_collector != nullptr) {
        statistics.addActivity(m_collector->pendingActivity());
    }
    return statistics;
}

QDateTime WritingStatsModel::now() const
{
    return m_clock ? m_clock() : QDateTime::currentDateTime();
}

void WritingStatsModel::setClock(std::function<QDateTime()> clock)
{
    m_clock = std::move(clock);
    schedule();
}

QDate WritingStatsModel::today() const
{
    return m_journalRecord.writingDayOf(now());
}

QList<DayPiece> WritingStatsModel::dayPieces(const core::WritingStatistics& statistics,
                                             const QDate& day, int minutes)
{
    // The pieces of the graph of the day, as WritingStatistics::dayGraph() takes them
    int piece = std::clamp(minutes - (minutes % core::ACTIVITY_SLOT_MINUTES),
                           core::ACTIVITY_SLOT_MINUTES, core::MINUTES_PER_DAY);
    while (core::MINUTES_PER_DAY % piece != 0) {
        piece -= core::ACTIVITY_SLOT_MINUTES;
    }
    QList<DayPiece> pieces(core::MINUTES_PER_DAY / piece);
    const auto& record = statistics.record();
    const auto found = record.constFind(day);
    if (found == record.constEnd()) {
        return pieces;
    }
    const int dayStart = statistics.rules().dayStartMinutes;
    for (const core::WritingActivity& kept : found.value()) {
        const qint64 offset = (day.daysTo(kept.date) * core::MINUTES_PER_DAY) +
                              (static_cast<qint64>(kept.slot) * core::ACTIVITY_SLOT_MINUTES) -
                              dayStart;
        if (offset < 0 || offset >= core::MINUTES_PER_DAY) {
            continue;
        }
        // The words pasted as the rules count them
        const core::WritingActivity entry = statistics.counted(kept);
        DayPiece& target = pieces[static_cast<int>(offset / piece)];
        target.written += entry.written;
        target.deleted += entry.deleted;
        target.activeMs += entry.activeMs;
    }
    return pieces;
}

QTime WritingStatsModel::clockAt(int minute, int dayStart)
{
    const int clock =
        (((minute + dayStart) % core::MINUTES_PER_DAY) + core::MINUTES_PER_DAY) %
        core::MINUTES_PER_DAY;
    return {clock / core::MINUTES_PER_HOUR, clock % core::MINUTES_PER_HOUR};
}

std::pair<int, int> WritingStatsModel::shownMinutes(const QList<DayPiece>& pieces,
                                                    int pieceMinutes, int dayStart,
                                                    int fromHour, int toHour, int nowMinute)
{
    // The minute of the day at or before a minute where an hour of the clock starts
    const auto hourBefore = [dayStart](int minute) {
        const int clock =
            (((minute + dayStart) % core::MINUTES_PER_HOUR) + core::MINUTES_PER_HOUR) %
            core::MINUTES_PER_HOUR;
        return minute - clock;
    };
    const auto ofDay = [dayStart](int clockMinute) {
        return (((clockMinute - dayStart) % core::MINUTES_PER_DAY) + core::MINUTES_PER_DAY) %
               core::MINUTES_PER_DAY;
    };
    int from = ofDay(fromHour * core::MINUTES_PER_HOUR);
    int to = ofDay(toHour * core::MINUTES_PER_HOUR);
    if (to == 0) {
        to = core::MINUTES_PER_DAY;
    }
    // Hours across the start of the writing day (0:00 to 24:00 with a day that starts at
    // 4:00, or a night from 22:00 to 6:00) are two parts of it: the whole day shows them
    if (to <= from) {
        from = 0;
        to = core::MINUTES_PER_DAY;
    }
    for (int i = 0; i < pieces.size(); ++i) {
        if (pieces[i].written != 0 || pieces[i].deleted != 0) {
            from = std::min(from, i * pieceMinutes);
            to = std::max(to, (i + 1) * pieceMinutes);
        }
    }
    from = std::min(from, nowMinute);
    to = std::max(to, nowMinute + 1);
    from = std::max(0, hourBefore(from));
    const int before = hourBefore(to);
    to = std::min(core::MINUTES_PER_DAY, before == to ? to : before + core::MINUTES_PER_HOUR);
    return {from, to};
}

qint64 WritingStatsModel::minutesIntoDay(const QDate& day, const QDateTime& when) const
{
    // In minutes of the clock, as the slots of the record count them: a change of the clock
    // adds or takes no hour, and the day starts on its slot, as the record rounds it
    const int dayStart = m_journalRecord.rules().dayStartMinutes;
    return (day.daysTo(when.date()) * core::MINUTES_PER_DAY) +
           (when.time().msecsSinceStartOfDay() / core::MS_PER_MINUTE) - dayStart;
}

int WritingStatsModel::dailyGoalToday() const
{
    const QDate day = today();
    switch (dailyGoalSourceToday()) {
    case DailyGoalSource::Deadline: {
        const int goal =
            core::dailyGoalForDeadline(m_rules, m_goals, bookWordsAtStartOfToday(), day);
        return m_rules.isWritingDay(day) ? goal : 0;
    }
    case DailyGoalSource::Schedule:
        return m_rules.isWritingDay(day) ? dailyGoalForPlanToday() : 0;
    case DailyGoalSource::Own:
        break;
    }
    return m_rules.dailyGoalOn(day);
}

DailyGoalSource WritingStatsModel::dailyGoalSourceToday() const
{
    // Without a length or with the deadline passed, and with nothing planned, the writer's own
    // daily goal again, as the tab of the goals shows it
    if (m_database == nullptr) {
        return DailyGoalSource::Own;
    }
    if (m_goals.dailyGoalFromDeadline && m_goals.hasDeadlineAhead(today())) {
        return DailyGoalSource::Deadline;
    }
    if (m_goals.dailyGoalFromPlan && !m_plan.texts.isEmpty()) {
        return DailyGoalSource::Schedule;
    }
    return DailyGoalSource::Own;
}

int WritingStatsModel::dailyGoalForPlanToday(QStringList* texts) const
{
    if (texts != nullptr) {
        texts->clear();
    }
    if (m_database == nullptr || m_plan.texts.isEmpty() || !m_plannedTexts) {
        return 0;
    }
    // The words of the texts when today's writing day started: what the goal counts from, so
    // that it does not shrink while the writer writes
    const QDate day = today();
    QHash<QString, core::PlannedText> planned = m_plannedTexts();
    const core::WritingStatistics statistics = volumeStatistics();
    for (const core::WritingActivity& entry : statistics.record().value(day)) {
        const auto found = planned.find(entry.elementId);
        if (found != planned.end()) {
            found->words -= entry.written - entry.deleted + entry.pasted;
        }
    }
    return core::dailyGoalForPlan(m_rules, m_plan, planned, day, texts);
}

void WritingStatsModel::schedule()
{
    if (!m_changeTimer->isActive()) {
        m_changeTimer->start();
    }
}

}  // namespace kalahari::gui
