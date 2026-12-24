// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_goals.cpp
/// @brief The goals of a book and its deadlines, and the reckoning of the words they need

#include "kalahari/core/writing_goals.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_statistics.h"

#include <QChar>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <bit>
#include <climits>
#include <cmath>

namespace kalahari::core {

namespace {

/// @brief The furthest day a forecast gives: a hundred of the longest years from today; a
/// later one is no date
constexpr double LONGEST_FORECAST_DAYS = 100 * 366.0;

/// @brief The writing days of the week; every day when the writer has none
unsigned writingDayMask(const WritingRules& rules)
{
    const unsigned mask = rules.writingDays & ALL_WEEK_DAYS;
    return mask != 0U ? mask : ALL_WEEK_DAYS;
}

bool isWritingDay(unsigned mask, const QDate& day)
{
    return (mask & weekDayFlag(day.dayOfWeek() - 1)) != 0U;
}

}  // namespace

// =============================================================================
// WritingDeadline
// =============================================================================

QString WritingDeadline::key() const
{
    constexpr QChar KEY_SEPARATOR = u'\x1f';  // the unit separator, which no text has
    return name + KEY_SEPARATOR + date.toString(Qt::ISODate) + KEY_SEPARATOR + elementId +
           KEY_SEPARATOR + QString::number(targetWords);
}

// =============================================================================
// BookGoals
// =============================================================================

bool BookGoals::isEmpty() const
{
    return targetWords <= 0 && !deadline.isValid() && deadlines.isEmpty();
}

void BookGoals::sortDeadlines()
{
    std::ranges::stable_sort(deadlines, [](const WritingDeadline& a, const WritingDeadline& b) {
        if (a.date.isValid() != b.date.isValid()) {
            return a.date.isValid();
        }
        return a.date < b.date;
    });
}

bool BookGoals::hasDeadlineAhead(const QDate& today) const
{
    return targetWords > 0 && deadline.isValid() && today.isValid() && deadline >= today;
}

int BookGoals::nextDeadline(const QDate& today) const
{
    int next = -1;
    for (int i = 0; i < deadlines.size(); ++i) {
        const QDate& date = deadlines[i].date;
        if (date.isValid() && date >= today && (next < 0 || date < deadlines[next].date)) {
            next = i;
        }
    }
    return next;
}

QString BookGoals::toJson() const
{
    QJsonObject object;
    if (targetWords > 0) {
        object.insert(QStringLiteral("targetWords"), targetWords);
    }
    if (deadline.isValid()) {
        object.insert(QStringLiteral("deadline"), deadline.toString(WRITING_DAY_FORMAT));
    }
    if (dailyGoalFromDeadline) {
        object.insert(QStringLiteral("dailyGoalFromDeadline"), true);
    } else if (dailyGoalFromPlan) {
        object.insert(QStringLiteral("dailyGoalFromPlan"), true);
    }
    QJsonArray list;
    for (const WritingDeadline& item : deadlines) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), item.name);
        if (item.date.isValid()) {
            entry.insert(QStringLiteral("date"), item.date.toString(WRITING_DAY_FORMAT));
        }
        if (!item.elementId.isEmpty()) {
            entry.insert(QStringLiteral("elementId"), item.elementId);
        }
        if (item.targetWords > 0) {
            entry.insert(QStringLiteral("targetWords"), item.targetWords);
        }
        list.append(entry);
    }
    if (!list.isEmpty()) {
        object.insert(QStringLiteral("deadlines"), list);
    }
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString BookGoals::settingKeyOf(const ProjectBook& book)
{
    if (book.folder == QLatin1String(BookProject::BOOK_FOLDER)) {
        return QString::fromLatin1(SETTING_KEY);
    }
    return QString::fromLatin1(SETTING_KEY) + QLatin1Char('.') + book.id;
}

BookGoals BookGoals::fromJson(const QString& text)
{
    BookGoals goals;
    const QJsonObject object = QJsonDocument::fromJson(text.toUtf8()).object();
    goals.targetWords = std::max(0, object.value(QStringLiteral("targetWords")).toInt());
    goals.deadline = QDate::fromString(object.value(QStringLiteral("deadline")).toString(),
                                       WRITING_DAY_FORMAT);
    goals.dailyGoalFromDeadline = object.value(QStringLiteral("dailyGoalFromDeadline")).toBool();
    goals.dailyGoalFromPlan = !goals.dailyGoalFromDeadline
                              && object.value(QStringLiteral("dailyGoalFromPlan")).toBool();
    const QJsonArray list = object.value(QStringLiteral("deadlines")).toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        const QJsonObject entry = list.at(i).toObject();
        WritingDeadline item;
        item.name = entry.value(QStringLiteral("name")).toString();
        item.date = QDate::fromString(entry.value(QStringLiteral("date")).toString(),
                                      WRITING_DAY_FORMAT);
        item.elementId = entry.value(QStringLiteral("elementId")).toString();
        item.targetWords = std::max(0, entry.value(QStringLiteral("targetWords")).toInt());
        goals.deadlines.append(item);
    }
    goals.sortDeadlines();
    return goals;
}

// =============================================================================
// The reckoning
// =============================================================================

int writingDaysBetween(const WritingRules& rules, const QDate& from, const QDate& to)
{
    if (!from.isValid() || !to.isValid() || to < from) {
        return 0;
    }
    const unsigned mask = writingDayMask(rules);
    const qint64 days = from.daysTo(to) + 1;
    qint64 count = (days / DAYS_PER_WEEK) * std::popcount(mask);
    for (QDate day = from.addDays((days / DAYS_PER_WEEK) * DAYS_PER_WEEK); day <= to;
         day = day.addDays(1)) {
        if (isWritingDay(mask, day)) {
            ++count;
        }
    }
    return static_cast<int>(std::min<qint64>(count, INT_MAX));
}

int wordsPerWritingDay(int wordsLeft, int writingDays)
{
    if (wordsLeft <= 0) {
        return 0;
    }
    if (writingDays <= 0) {
        return wordsLeft;
    }
    return static_cast<int>((static_cast<qint64>(wordsLeft) + writingDays - 1) / writingDays);
}

QDate forecastDate(const WritingRules& rules, const QDate& today, int wordsLeft,
                   double averagePerDay)
{
    if (!today.isValid()) {
        return {};
    }
    if (wordsLeft <= 0) {
        return today;
    }
    if (!(averagePerDay > 0.0)) {
        return {};
    }
    const double needed = std::ceil(wordsLeft / averagePerDay);
    const unsigned mask = writingDayMask(rules);
    const int perWeek = std::popcount(mask);
    if (needed / perWeek * DAYS_PER_WEEK > LONGEST_FORECAST_DAYS) {
        return {};
    }
    // Whole weeks first, then day by day
    auto days = static_cast<qint64>(needed);
    const qint64 weeks = (days - 1) / perWeek;
    QDate day = today.addDays(weeks * DAYS_PER_WEEK);
    days -= weeks * perWeek;
    while (days > 0) {
        day = day.addDays(1);
        if (isWritingDay(mask, day)) {
            --days;
        }
    }
    return day;
}

int dailyGoalForDeadline(const WritingRules& rules, const BookGoals& goals,
                         int wordsAtStartOfToday, const QDate& today)
{
    if (!goals.hasDeadlineAhead(today)) {
        return 0;
    }
    return wordsPerWritingDay(goals.targetWords - wordsAtStartOfToday,
                              writingDaysBetween(rules, today, goals.deadline));
}

}  // namespace kalahari::core
