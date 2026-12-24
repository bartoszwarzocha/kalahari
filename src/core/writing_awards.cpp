// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_awards.cpp
/// @brief The badges of writing and the writer's challenges

#include "kalahari/core/writing_awards.h"

#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_statistics.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace kalahari::core {

namespace {

// The values of the badges of each kind, rising
/// All the words written
constexpr std::array<int, BADGE_LEVELS> WORDS_BADGES{10000, 50000, 100000, 500000};
/// The writing days
constexpr std::array<int, BADGE_LEVELS> WRITING_DAYS_BADGES{7, 30, 100, 365};
/// The days in a row
constexpr std::array<int, BADGE_LEVELS> STREAK_BADGES{7, 30, 60, 100};
/// The days with the daily goal
constexpr std::array<int, BADGE_LEVELS> DAILY_GOALS_BADGES{10, 50, 100, 250};
/// The weeks with the weekly goal
constexpr std::array<int, BADGE_LEVELS> WEEKLY_GOALS_BADGES{4, 12, 26, 52};
/// The weeks written mostly in the morning, or in the evening and at night
constexpr std::array<int, BADGE_LEVELS> TIME_OF_DAY_BADGES{1, 4, 12, 26};
/// The finished books
constexpr std::array<int, BADGE_LEVELS> FINISHED_BOOKS_BADGES{1, 3, 5, 10};
/// The length of the book reached, in percent
constexpr std::array<int, BADGE_LEVELS> BOOK_GOAL_BADGES{25, 50, 75, 100};
/// The deadlines kept
constexpr std::array<int, BADGE_LEVELS> DEADLINES_BADGES{1, 2, 3, 5};
/// The weeks in a row with the weekly goal, in the book
constexpr std::array<int, BADGE_LEVELS> STEADY_PACE_BADGES{2, 4, 8, 12};
/// The writing days of the month with the daily goal, in percent
constexpr std::array<int, BADGE_LEVELS> MONTH_GOAL_DAYS_BADGES{50, 75, 90, 100};
/// The words of the month against its plan, in percent
constexpr std::array<int, BADGE_LEVELS> MONTH_WORDS_BADGES{50, 75, 100, 125};

// The times of the day of EarlyBird and NightOwl: hours of the day
constexpr int MORNING_FROM = 5;     ///< The morning starts
constexpr int AFTERNOON_FROM = 12;  ///< The afternoon starts
constexpr int EVENING_FROM = 18;    ///< The evening starts
constexpr int NIGHT_UNTIL = 4;      ///< The night ends

constexpr qint64 TO_SUNDAY = DAYS_PER_WEEK - 1;  ///< Days from a Monday to the Sunday of its week
constexpr int PERCENT = 100;                  ///< A whole in percent
constexpr int MOST_PERCENT = 1000;            ///< The most percent of a badge shown
constexpr qint64 MOST_WORDS = 2'000'000'000;  ///< The most words a total of a badge holds

/// The names of the kinds in the records, in the order of BadgeKind
const std::array<const char*, 15> BADGE_IDS{
    "words",      "writingDays",  "streak",    "dailyGoals",    "weeklyGoals",
    "earlyBird",  "nightOwl",     "finishedBooks", "bookGoal",  "chaptersDone",
    "deadlines",  "steadyPace",   "monthGoalDays", "monthWords", "monthWeeks"};

/// The Monday of the week of @p day
QDate mondayOf(const QDate& day)
{
    return day.addDays(1 - day.dayOfWeek());
}

/// The words of a writing day that count toward the goals
int countedOn(const WritingStatistics& statistics, const QDate& day)
{
    return statistics.day(day).counted(statistics.rules().counting);
}

/// The words of the writing days from @p from to @p to that count toward the goals
int countedIn(const WritingStatistics& statistics, const QDate& from, const QDate& to)
{
    return from <= to ? statistics.period(from, to).counted(statistics.rules().counting) : 0;
}

/// The weeks from the week of @p from to the week of @p today whose weekly goal is reached;
/// with @p longestRun, the longest run of them in a row (the week of today does not break it
/// before it is over)
int weeksWithGoal(const AwardsInput& input, const WritingStatistics& statistics,
                  const QDate& from, const QDate& today, bool longestRun)
{
    if (!from.isValid() || from > today) {
        return 0;
    }
    int count = 0;
    int run = 0;
    int best = 0;
    for (QDate monday = mondayOf(from); monday <= today; monday = monday.addDays(DAYS_PER_WEEK)) {
        const QDate sunday = monday.addDays(TO_SUNDAY);
        const int goal = input.weeklyGoalOf(monday);
        const bool reached =
            goal > 0 && countedIn(statistics, std::max(monday, from), std::min(sunday, today)) >= goal;
        if (reached) {
            ++count;
            best = std::max(best, ++run);
        } else if (sunday < today) {
            run = 0;
        }
    }
    return longestRun ? best : count;
}

/// The words written at the times of the day
struct DayTimes {
    qint64 mornings = 0;    ///< From 5 to 12
    qint64 afternoons = 0;  ///< From 12 to 18
    qint64 nights = 0;      ///< From 18 to 4

    /// Add @p words written in hour @p hour
    void add(int hour, qint64 words)
    {
        if (hour >= MORNING_FROM && hour < AFTERNOON_FROM) {
            mornings += words;
        } else if (hour >= AFTERNOON_FROM && hour < EVENING_FROM) {
            afternoons += words;
        } else if (hour >= EVENING_FROM || hour < NIGHT_UNTIL) {
            nights += words;
        }
    }

    /// Whether the words were written mostly in the morning (@p morning) or in the evening and
    /// at night
    [[nodiscard]] bool mostly(bool morning) const
    {
        return morning ? (mornings > afternoons && mornings > nights)
                       : (nights > mornings && nights > afternoons);
    }
};

/// The words of the week of Monday @p monday by the times of the day they were written at
DayTimes dayTimesOfWeek(const WritingStatistics& statistics, const QDate& monday)
{
    DayTimes times;
    for (QDate day = monday; day <= monday.addDays(TO_SUNDAY); day = day.addDays(1)) {
        const auto entries = statistics.record().find(day);
        if (entries == statistics.record().cend()) {
            continue;
        }
        for (const WritingActivity& entry : *entries) {
            times.add(entry.slot * ACTIVITY_SLOT_MINUTES / MINUTES_PER_HOUR,
                      statistics.counted(entry).written);
        }
    }
    return times;
}

/// The weeks over, from the week of @p from, whose words were written mostly at a time of
/// the day: in the morning (@p morning) or in the evening and at night
int weeksWrittenMostly(const WritingStatistics& statistics, const QDate& from,
                       const QDate& today, bool morning)
{
    if (!from.isValid()) {
        return 0;
    }
    int weeks = 0;
    for (QDate monday = mondayOf(from); monday.addDays(TO_SUNDAY) < today;
         monday = monday.addDays(DAYS_PER_WEEK)) {
        if (dayTimesOfWeek(statistics, monday).mostly(morning)) {
            ++weeks;
        }
    }
    return weeks;
}

/// A whole number of percent of @p part in @p whole, not more than 1000
int percentOf(qint64 part, qint64 whole)
{
    return whole > 0 ? static_cast<int>(std::clamp<qint64>(PERCENT * part / whole, 0, MOST_PERCENT))
                     : 0;
}

QJsonArray badgesToJson(const QList<EarnedBadge>& badges)
{
    QJsonArray array;
    for (const EarnedBadge& badge : badges) {
        array.append(QJsonObject{{QStringLiteral("badge"), badgeIdOf(badge.kind)},
                                 {QStringLiteral("level"), badge.level},
                                 {QStringLiteral("date"),
                                  badge.date.toString(WRITING_DAY_FORMAT)}});
    }
    return array;
}

QList<EarnedBadge> badgesFromJson(const QJsonArray& array)
{
    QList<EarnedBadge> badges;
    for (qsizetype i = 0; i < array.size(); ++i) {
        const QJsonObject object = array.at(i).toObject();
        const std::optional<BadgeKind> kind = badgeKindOf(object.value(QStringLiteral("badge")).toString());
        const int level = object.value(QStringLiteral("level")).toInt(-1);
        if (!kind || level < 0 || level >= BADGE_LEVELS) {
            continue;
        }
        badges.append(
            {.kind = *kind,
             .level = level,
             .date = QDate::fromString(object.value(QStringLiteral("date")).toString(),
                                       WRITING_DAY_FORMAT),
             .scope = QString()});
    }
    return badges;
}

/// The writing days from @p from to @p to: the days with at least @p minimumWords (1 at least)
/// counted; none when @p from is not a day
int writingDaysIn(const WritingStatistics& statistics, const QDate& from, const QDate& to,
                  int minimumWords)
{
    int days = 0;
    if (!from.isValid()) {
        return days;
    }
    for (QDate day = from; day <= to; day = day.addDays(1)) {
        if (countedOn(statistics, day) >= std::max(1, minimumWords)) {
            ++days;
        }
    }
    return days;
}

/// The days from @p from to @p to with their daily goal reached; none when @p from is not a day
int dailyGoalsReached(const AwardsInput& input, const QDate& from, const QDate& to)
{
    int days = 0;
    if (!from.isValid()) {
        return days;
    }
    for (QDate day = from; day <= to; day = day.addDays(1)) {
        const int goal = input.dailyGoalOf(day);
        if (goal > 0 && countedOn(input.goals, day) >= goal) {
            ++days;
        }
    }
    return days;
}

/// The writing days of the month from @p first to @p last, so far (@p asOf), with the daily
/// goal reached; today counts once it is reached
BadgeProgress monthGoalDays(const AwardsInput& input, const QDate& first, const QDate& last,
                            const QDate& asOf)
{
    BadgeProgress goalDays;
    goalDays.kind = BadgeKind::MonthGoalDays;
    goalDays.thresholds = MONTH_GOAL_DAYS_BADGES;
    for (QDate day = first; day <= std::min(last, asOf); day = day.addDays(1)) {
        const int goal = input.dailyGoalOf(day);
        const bool reached = goal > 0 && countedOn(input.goals, day) >= goal;
        if (goal > 0 && (reached || day != asOf)) {
            ++goalDays.total;
            goalDays.done += reached ? 1 : 0;
        }
    }
    goalDays.value = percentOf(goalDays.done, goalDays.total);
    goalDays.available = goalDays.total > 0;
    return goalDays;
}

/// The words of the month from @p first to @p last, so far (@p asOf), against its plan: the
/// daily goal of each of its days
BadgeProgress monthWords(const AwardsInput& input, const QDate& first, const QDate& last,
                         const QDate& asOf)
{
    BadgeProgress words;
    words.kind = BadgeKind::MonthWords;
    words.thresholds = MONTH_WORDS_BADGES;
    qint64 plan = 0;
    for (QDate day = first; day <= last; day = day.addDays(1)) {
        plan += input.dailyGoalOf(day);
    }
    words.done = countedIn(input.goals, first, std::min(last, asOf));
    words.total = static_cast<int>(std::min(plan, MOST_WORDS));
    words.value = percentOf(words.done, plan);
    words.available = plan > 0;
    return words;
}

/// The weeks of the month from @p first to @p last (weeksOfMonth()), so far (@p asOf), with the
/// weekly goal reached
BadgeProgress monthWeeks(const AwardsInput& input, const QDate& first, const QDate& last,
                         const QDate& asOf)
{
    BadgeProgress weeks;
    weeks.kind = BadgeKind::MonthWeeks;
    const QList<QDate> mondays = weeksOfMonth(first);
    for (const QDate& monday : mondays) {
        if (monday > std::min(last, asOf)) {
            continue;
        }
        const int goal = input.weeklyGoalOf(monday);
        if (goal > 0 &&
            countedIn(input.goals, monday, std::min(monday.addDays(TO_SUNDAY), asOf)) >= goal) {
            ++weeks.value;
        }
    }
    weeks.done = weeks.value;
    weeks.total = static_cast<int>(mondays.size());
    weeks.thresholds = {1, 2, 3, weeks.total};
    return weeks;
}

/// The days of a challenge in a row from @p start to @p end, of those since it started: the
/// run may have begun before it
int daysInRowSince(const WritingStatistics& goals, const QDate& start, const QDate& end)
{
    if (end < start) {
        return 0;
    }
    int since = 0;
    for (QDate day = start; day <= end; day = day.addDays(1)) {
        since += goals.countsToStreak(day) ? 1 : 0;
    }
    return std::min(goals.streak(end), since);
}

/// What challenge @p challenge has reached up to @p end, as its kind counts
int challengeValue(const WritingChallenge& challenge, const WritingStatistics& goals,
                   const QDate& end)
{
    switch (challenge.kind) {
    case ChallengeKind::DaysInRow:
        return daysInRowSince(goals, challenge.start, end);
    case ChallengeKind::WritingDays:
        return writingDaysIn(goals, challenge.start, end, goals.rules().streakMinimumWords);
    case ChallengeKind::Words:
        break;
    }
    return countedIn(goals, challenge.start, end);
}

}  // namespace

// =============================================================================
// The kinds
// =============================================================================

BadgeGroup badgeGroupOf(BadgeKind kind)
{
    switch (kind) {
    case BadgeKind::BookGoal:
    case BadgeKind::ChaptersDone:
    case BadgeKind::Deadlines:
    case BadgeKind::SteadyPace:
        return BadgeGroup::Book;
    case BadgeKind::MonthGoalDays:
    case BadgeKind::MonthWords:
    case BadgeKind::MonthWeeks:
        return BadgeGroup::Month;
    default:
        return BadgeGroup::Yours;
    }
}

QString badgeIdOf(BadgeKind kind)
{
    return QString::fromLatin1(BADGE_IDS[static_cast<std::size_t>(kind)]);
}

std::optional<BadgeKind> badgeKindOf(const QString& id)
{
    for (std::size_t i = 0; i < BADGE_IDS.size(); ++i) {
        if (id == QLatin1String(BADGE_IDS[i])) {
            return BadgeKind(i);
        }
    }
    return std::nullopt;
}

int BadgeProgress::level() const
{
    if (!available) {
        return 0;
    }
    int reached = 0;
    for (const int threshold : thresholds) {
        if (threshold > 0 && value >= threshold) {
            ++reached;
        }
    }
    return reached;
}

double BadgeProgress::share(int level) const
{
    if (level < 0 || level >= BADGE_LEVELS || thresholds[static_cast<std::size_t>(level)] <= 0 ||
        !available) {
        return 0.0;
    }
    return std::clamp(static_cast<double>(value) / thresholds[static_cast<std::size_t>(level)], 0.0,
                      1.0);
}

// =============================================================================
// Counting
// =============================================================================

int AwardsInput::dailyGoalOf(const QDate& day) const
{
    const auto kept = dailyGoals.find(day);
    return kept != dailyGoals.cend() ? *kept : goals.rules().dailyGoalOn(day);
}

int AwardsInput::weeklyGoalOf(const QDate& monday) const
{
    // The goal of its last day kept
    auto kept = weeklyGoals.upperBound(monday.addDays(TO_SUNDAY));
    if (kept != weeklyGoals.cbegin()) {
        --kept;
        if (kept.key() >= monday) {
            return *kept;
        }
    }
    return goals.rules().weeklyGoalWords();
}

int longestStreak(const WritingStatistics& statistics, const QDate& from, const QDate& today)
{
    if (!from.isValid() || from > today) {
        return 0;
    }
    int run = 0;
    int best = 0;
    for (QDate day = from; day <= today; day = day.addDays(1)) {
        if (statistics.countsToStreak(day)) {
            best = std::max(best, ++run);
        } else if (statistics.rules().isWritingDay(day) && day != today) {
            run = 0;
        }
    }
    return best;
}

QList<QDate> weeksOfMonth(const QDate& month)
{
    QList<QDate> mondays;
    const QDate first(month.year(), month.month(), 1);
    // The first Thursday of the month, and the Mondays of the weeks of the Thursdays
    QDate thursday =
        first.addDays((Qt::Thursday - first.dayOfWeek() + DAYS_PER_WEEK) % DAYS_PER_WEEK);
    for (; thursday.month() == month.month(); thursday = thursday.addDays(DAYS_PER_WEEK)) {
        mondays.append(thursday.addDays(-3));
    }
    return mondays;
}

QString monthScope(const QDate& day)
{
    return day.toString(QStringLiteral("yyyy-MM"));
}

QList<BadgeProgress> monthBadgeProgress(const AwardsInput& input, const QDate& month,
                                        const QDate& asOf)
{
    const QDate first(month.year(), month.month(), 1);
    const QDate last = first.addMonths(1).addDays(-1);
    return {monthGoalDays(input, first, last, asOf), monthWords(input, first, last, asOf),
            monthWeeks(input, first, last, asOf)};
}

QList<BadgeProgress> badgeProgress(const AwardsInput& input)
{
    const QDate today = input.today;
    const WritingRules& rules = input.goals.rules();
    QList<BadgeProgress> all;
    auto add = [&all](BadgeKind kind, int value, std::array<int, BADGE_LEVELS> thresholds) {
        BadgeProgress progress;
        progress.kind = kind;
        progress.value = value;
        progress.thresholds = thresholds;
        all.append(progress);
        return &all.last();
    };

    // The writer's own
    const QDate first = input.journal.firstDay();
    const QDate goalsFirst = input.goals.firstDay();
    const bool wrote = first.isValid() && first <= today;
    add(BadgeKind::Words, wrote ? input.journal.period(first, today).written : 0, WORDS_BADGES);
    add(BadgeKind::WritingDays,
        writingDaysIn(input.journal, first, today, rules.streakMinimumWords),
        WRITING_DAYS_BADGES);
    add(BadgeKind::Streak, longestStreak(input.journal, first, today), STREAK_BADGES);
    add(BadgeKind::DailyGoals, dailyGoalsReached(input, goalsFirst, today), DAILY_GOALS_BADGES);
    add(BadgeKind::WeeklyGoals, weeksWithGoal(input, input.goals, goalsFirst, today, false),
        WEEKLY_GOALS_BADGES);
    add(BadgeKind::EarlyBird, weeksWrittenMostly(input.journal, first, today, true),
        TIME_OF_DAY_BADGES);
    add(BadgeKind::NightOwl, weeksWrittenMostly(input.journal, first, today, false),
        TIME_OF_DAY_BADGES);
    add(BadgeKind::FinishedBooks, input.finishedBooks, FINISHED_BOOKS_BADGES);

    // The open book's
    BadgeProgress* bookGoal = add(BadgeKind::BookGoal, percentOf(input.bookWords, input.bookTarget),
                                  BOOK_GOAL_BADGES);
    bookGoal->done = input.bookWords;
    bookGoal->total = input.bookTarget;
    bookGoal->available = input.hasBook && input.bookTarget > 0;
    const int chapters = std::max(1, input.chapters);
    BadgeProgress* done = add(BadgeKind::ChaptersDone, input.chaptersDone,
                              {1, std::max(1, (chapters + 3) / 4), std::max(1, (chapters + 1) / 2),
                               chapters});
    done->done = input.chaptersDone;
    done->total = input.chapters;
    done->available = input.hasBook && input.chapters > 0;
    add(BadgeKind::Deadlines, input.deadlinesKept, DEADLINES_BADGES)->available = input.hasBook;
    const QDate bookFrom = input.bookSince.isValid() ? input.bookSince : input.book.firstDay();
    add(BadgeKind::SteadyPace,
        input.hasBook ? weeksWithGoal(input, input.book, bookFrom, today, true) : 0,
        STEADY_PACE_BADGES)
        ->available = input.hasBook;

    // The month's
    all.append(monthBadgeProgress(input, today, today));
    return all;
}

// =============================================================================
// The badges of a book
// =============================================================================

QString BookBadges::toJson() const
{
    QJsonObject object;
    if (since.isValid()) {
        object.insert(QStringLiteral("since"), since.toString(WRITING_DAY_FORMAT));
    }
    object.insert(QStringLiteral("earned"), badgesToJson(earned));
    if (!history.isEmpty()) {
        object.insert(QStringLiteral("history"), badgesToJson(history));
    }
    if (!keptDeadlines.isEmpty()) {
        object.insert(QStringLiteral("kept"), QJsonArray::fromStringList(keptDeadlines));
    }
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

BookBadges BookBadges::fromJson(const QString& text)
{
    BookBadges badges;
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    badges.since = QDate::fromString(object.value(QStringLiteral("since")).toString(),
                                     WRITING_DAY_FORMAT);
    badges.earned = badgesFromJson(object.value(QStringLiteral("earned")).toArray());
    badges.history = badgesFromJson(object.value(QStringLiteral("history")).toArray());
    const QJsonArray kept = object.value(QStringLiteral("kept")).toArray();
    for (qsizetype i = 0; i < kept.size(); ++i) {
        const QJsonValue value = kept.at(i);
        if (value.isString()) {
            badges.keptDeadlines.append(value.toString());
        }
    }
    return badges;
}

// =============================================================================
// Challenges
// =============================================================================

QString challengeIdOf(ChallengeKind kind)
{
    switch (kind) {
    case ChallengeKind::DaysInRow:
        return QStringLiteral("daysInRow");
    case ChallengeKind::WritingDays:
        return QStringLiteral("writingDays");
    default:
        return QStringLiteral("words");
    }
}

ChallengeKind challengeKindOf(const QString& id)
{
    if (id == QLatin1String("daysInRow")) {
        return ChallengeKind::DaysInRow;
    }
    if (id == QLatin1String("writingDays")) {
        return ChallengeKind::WritingDays;
    }
    return ChallengeKind::Words;
}

ChallengeProgress challengeProgress(const WritingChallenge& challenge,
                                    const WritingStatistics& goals, const QDate& today)
{
    ChallengeProgress progress;
    progress.value = challengeValue(challenge, goals, std::min(challenge.end, today));
    progress.done = challenge.done.isValid() ||
                    (challenge.target > 0 && progress.value >= challenge.target);
    progress.over = !progress.done && today > challenge.end;
    progress.daysLeft = progress.done || progress.over
                            ? 0
                            : static_cast<int>(today.daysTo(challenge.end)) + 1;
    return progress;
}

}  // namespace kalahari::core
