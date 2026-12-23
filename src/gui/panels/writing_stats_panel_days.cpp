// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel_days.cpp
/// @brief The views Week and 30 Days of the Statistics panel: the columns of the days and
///        what the days of the period add up to

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QLocale>

#include <algorithm>
#include <cmath>
#include <limits>

namespace kalahari::gui {

using stats_painter::number;
using writing_stats::Context;
using writing_stats::ViewData;

namespace {

/// @brief The days of the view 30 Days
constexpr int MONTH_DAYS = 30;
/// @brief The scale of the columns reaches this much over the daily goal
constexpr double GOAL_HEADROOM = 1.2;

/// @brief What the days of a period add up to, up to today
struct PeriodSums {
    int words = 0;
    int writingWords = 0;  ///< On the writing days
    int offWords = 0;      ///< On the days off
    qint64 activeMs = 0;
    int writingDays = 0;
    int goalDays = 0;  ///< The writing days with the daily goal reached
    int missed = 0;    ///< The writing days without writing, after the record started
    QDate lastMissed;
    int bestWords = 0;
    QDate best;  ///< The day with the most words

    /// @brief Add a day of the period
    void add(const QDate& day, const Context& context)
    {
        const core::WritingTotals totals = context.statistics.day(day);
        const int dayWords = totals.counted(context.rules.counting);
        words += dayWords;
        activeMs += totals.activeMs;
        if (dayWords > bestWords) {
            bestWords = dayWords;
            best = day;
        }
        if (!context.rules.isWritingDay(day)) {
            offWords += dayWords;
            return;
        }
        writingWords += dayWords;
        ++writingDays;
        const int goal = context.rules.dailyGoalOn(day);
        goalDays += goal > 0 && dayWords >= goal ? 1 : 0;
        // A writing day without writing, after the record started and before today
        const QDate start = context.statistics.firstDay();
        if (totals.isEmpty() && start.isValid() && day >= start && day < context.today) {
            ++missed;
            lastMissed = day;
        }
    }
};

/// @brief What the days from @p from to @p to add up to, up to today
PeriodSums sumOf(const Context& context, const QDate& from, const QDate& to)
{
    PeriodSums sums;
    for (QDate day = from; day <= to && day <= context.today; day = day.addDays(1)) {
        sums.add(day, context);
    }
    return sums;
}

/// @brief The columns of the days from @p from to @p to: their words, the days off, the goal
/// reached and the tooltips
void fillDays(GraphData& graph, const Context& context, const QDate& from, const QDate& to)
{
    const core::WritingRules& rules = context.rules;
    graph.kind = GraphData::Kind::Columns;
    double most = 0.0;
    for (QDate day = from; day <= to; day = day.addDays(1)) {
        const QString name = context.longDate(day);
        graph.off.append(!rules.isWritingDay(day));
        if (day > context.today) {
            graph.values.append(std::numeric_limits<double>::quiet_NaN());
            graph.done.append(false);
            graph.tips.append(name);
            continue;
        }
        const int words = context.statistics.day(day).counted(rules.counting);
        const int goal = rules.dailyGoalOn(day);
        graph.values.append(words);
        graph.done.append(goal > 0 && words >= goal);
        graph.tips.append(WritingStatsPanel::tr("%1: %2").arg(name, stats_painter::words(words)));
        most = std::max(most, static_cast<double>(words));
    }
    graph.goal = rules.dailyGoal;
    graph.max = stats_painter::niceMax(std::max(most, graph.goal * GOAL_HEADROOM));
    graph.topLeft = rules.dailyGoal > 0 ? WritingStatsPanel::tr("Words a day · line: goal %1")
                                              .arg(stats_painter::number(rules.dailyGoal))
                                        : WritingStatsPanel::tr("Words a day");
    graph.topRight = stats_painter::number(static_cast<qint64>(graph.max));
    graph.bottomLeft = context.shortDate(from);
    graph.bottomRight = context.shortDate(to);
}

/// @brief The weekly goal: its words, or how the daily goals of the writing days make it
QString weeklyGoalText(const core::WritingRules& rules)
{
    const int weekly = rules.weeklyGoalWords();
    if (rules.weeklyGoal > 0) {
        return stats_painter::words(weekly);
    }
    const int days = rules.writingDaysOfWeek();
    //: The weekly goal: %1 words, %2 writing days, %3 the daily goal. In Polish: %1 (%2 × %3)
    return WritingStatsPanel::tr("%1 (%2 × %3)")
        .arg(stats_painter::words(weekly),
             days == 1
                 //: In Polish: 1 dzień pisania
                 ? WritingStatsPanel::tr("1 writing day")
                 //: In Polish: %1 dzień pisania / %1 dni pisania
                 : WritingStatsPanel::tr("%1 writing days", nullptr, days).arg(number(days)),
             number(rules.dailyGoal));
}

/// @brief The names of the days off of a week
QString daysOffOf(const Context& context, const QDate& monday)
{
    QStringList names;
    for (QDate day = monday; day < monday.addDays(core::DAYS_PER_WEEK); day = day.addDays(1)) {
        if (!context.rules.isWritingDay(day)) {
            names.append(context.locale.dayName(day.dayOfWeek()));
        }
    }
    return names.isEmpty() ? WritingStatsPanel::tr("none") : names.join(QStringLiteral(", "));
}

}  // namespace

void WritingStatsPanel::showWeek(const Context& context, ViewData& viewData) const
{
    const core::WritingRules& rules = context.rules;
    const QDate monday = context.today.addDays(1 - context.today.dayOfWeek() +
                                               (core::DAYS_PER_WEEK * m_offset));
    const QDate sunday = monday.addDays(core::DAYS_PER_WEEK - 1);
    viewData.periods = true;
    viewData.later = m_offset < 0;
    viewData.subtitle = tr("%1 – %2").arg(context.shortDate(monday), context.shortDate(sunday));
    fillDays(viewData.graph, context, monday, sunday);
    for (QDate day = monday; day <= sunday; day = day.addDays(1)) {
        viewData.graph.labels.append(
            QStringLiteral("%1 %2")
                .arg(context.locale.dayName(day.dayOfWeek(), QLocale::ShortFormat))
                .arg(day.day()));
    }

    const PeriodSums sums = sumOf(context, monday, sunday);
    const int weekly = rules.weeklyGoalWords();
    viewData.listText = weekly > 0 ? tr("%1 of %2 words").arg(number(sums.words), number(weekly))
                                   : stats_painter::words(sums.words);
    viewData.numbers.append(
        {m_offset == 0 ? tr("This week") : tr("In the week"), number(sums.words)});
    if (weekly > 0) {
        viewData.numbers.append(
            {tr("Weekly goal"), stats_painter::percent(static_cast<double>(sums.words) / weekly)});
        viewData.progress = static_cast<double>(sums.words) / weekly;
    }
    viewData.numbers.append(
        {tr("Average"),
         number(sums.writingDays > 0
                    ? std::lround(static_cast<double>(sums.words) / sums.writingDays)
                    : 0),
         tr("words/day")});

    if (weekly > 0) {
        viewData.details.append({tr("Weekly goal"), weeklyGoalText(rules)});
    }
    if (weekly > 0 && m_offset == 0) {
        viewData.details.append(
            {tr("Left"),
             sums.words >= weekly ? tr("goal reached") : stats_painter::words(weekly - sums.words),
             sums.words >= weekly ? context.colors.done : QColor()});
    }
    if (sums.best.isValid()) {
        viewData.details.append(
            {tr("Best day"), tr("%1, %2").arg(context.locale.dayName(sums.best.dayOfWeek()),
                                              stats_painter::words(sums.bestWords))});
    }
    if (rules.dailyGoal > 0) {
        viewData.details.append(
            {tr("Days with the goal"),
             tr("%1 of %2").arg(number(sums.goalDays), number(sums.writingDays))});
    }
    viewData.details.append({tr("Time of writing"), stats_painter::hoursMinutes(sums.activeMs)});
    viewData.details.append({tr("Days off"), daysOffOf(context, monday)});
    viewData.goals = true;
}

void WritingStatsPanel::showMonth(const Context& context, ViewData& viewData) const
{
    const QDate last = context.today.addDays(static_cast<qint64>(MONTH_DAYS) * m_offset);
    const QDate first = last.addDays(1 - MONTH_DAYS);
    viewData.periods = true;
    viewData.later = m_offset < 0;
    viewData.subtitle = tr("%1 – %2").arg(context.shortDate(first), context.shortDate(last));
    fillDays(viewData.graph, context, first, last);

    const PeriodSums sums = sumOf(context, first, last);
    viewData.listText = stats_painter::words(sums.words);
    viewData.numbers.append({tr("Total"), number(sums.words)});
    viewData.numbers.append(
        {tr("Average"), number(std::lround(context.statistics.averagePerWritingDay(first, last))),
         tr("on a writing day")});
    if (context.rules.dailyGoal > 0) {
        viewData.numbers.append({tr("Days with the goal"), number(sums.goalDays)});
    }
    if (sums.best.isValid()) {
        viewData.details.append(
            {tr("Best day"),
             tr("%1 – %2").arg(context.longDate(sums.best), stats_painter::words(sums.bestWords))});
    }
    if (sums.words > 0) {
        viewData.details.append({tr("Writing days and days off"),
                                 tr("%1% and %2%")
                                     .arg(std::lround(100.0 * sums.writingWords / sums.words))
                                     .arg(std::lround(100.0 * sums.offWords / sums.words))});
    }
    viewData.details.append(
        {tr("Writing days missed"),
         sums.missed == 0
             ? tr("none")
             : tr("%1 (the last: %2)").arg(number(sums.missed), context.longDate(sums.lastMissed))});
    viewData.details.append({tr("Time of writing"), stats_painter::hoursMinutes(sums.activeMs)});
}

}  // namespace kalahari::gui
