// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel_today.cpp
/// @brief The view Today of the Statistics panel: the graph of the day, its numbers, its
///        sessions and where the daily goal comes from

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/writing_activity.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/widgets/stats_painter.h"
#include "kalahari/gui/writing_stats_model.h"

#include <QHash>
#include <QTime>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <utility>

namespace kalahari::gui {

using stats_painter::number;
using writing_stats::Context;
using writing_stats::ViewData;

namespace {

constexpr int HOUR_MINUTES = 60;
constexpr int DAY_MINUTES = DAY_HOURS * HOUR_MINUTES;
/// @brief The most texts the details name
constexpr qsizetype SHOWN_TEXTS = 3;

/// @brief A clock time of a minute after midnight, which may pass the next midnight: "6:05"
QString clockOf(int minutes)
{
    const int clock = ((minutes % DAY_MINUTES) + DAY_MINUTES) % DAY_MINUTES;
    return QTime(clock / HOUR_MINUTES, clock % HOUR_MINUTES).toString(QStringLiteral("H:mm"));
}

/// @brief The end of a range of the clock: midnight is "24:00"
QString clockEndOf(int minutes)
{
    const QString clock = clockOf(minutes);
    return clock == QLatin1String("0:00") ? QStringLiteral("24:00") : clock;
}

/// @brief The graph of the day: the words in each piece, in the hours of the bar
void fillDay(GraphData& graph, const Context& context)
{
    const int dayStart = context.statistics.rules().dayStartMinutes;
    const QList<DayPiece> pieces = WritingStatsModel::dayPieces(context.statistics, context.today,
                                                                context.pieceMinutes);
    const int piece = pieces.isEmpty() ? context.pieceMinutes
                                       : DAY_MINUTES / static_cast<int>(pieces.size());
    const int nowMinute = static_cast<int>(std::clamp<qint64>(
        context.model->minutesIntoDay(context.today, context.now), 0, DAY_MINUTES - 1));
    const auto [from, to] = WritingStatsModel::shownMinutes(pieces, piece, dayStart,
                                                            context.fromHour, context.toHour,
                                                            nowMinute);
    graph.kind = GraphData::Kind::Day;
    double most = 0.0;
    for (int i = from / piece; i < (to + piece - 1) / piece && i < pieces.size(); ++i) {
        const double value = std::max(0, pieces[i].counted(context.rules.counting));
        graph.values.append(value);
        most = std::max(most, value);
        const int start = dayStart + (i * piece);
        graph.tips.append(WritingStatsPanel::tr("%1–%2: %3")
                              .arg(clockOf(start), clockOf(start + piece),
                                   stats_painter::words(static_cast<qint64>(value))));
    }
    graph.max = stats_painter::niceMax(most);
    graph.now = to > from ? static_cast<double>(nowMinute - from) / static_cast<double>(to - from)
                          : -1.0;
    graph.topLeft = WritingStatsPanel::tr("Words in %1 min").arg(piece);
    graph.topRight = number(static_cast<qint64>(graph.max));
    graph.bottomLeft = QStringLiteral("%1 – %2").arg(clockOf(dayStart + from),
                                                     clockEndOf(dayStart + to));
}

/// @brief The sessions of the day: the slots with writing, with pauses not longer than the
/// idle time; each one as its first slot and the slot after its last
QList<std::pair<int, int>> sessionsOf(const Context& context)
{
    const QList<DayPiece> activity = WritingStatsModel::dayPieces(context.statistics, context.today,
                                                                  core::ACTIVITY_SLOT_MINUTES);
    const int allowedGap = std::max(1,
                                    (context.rules.idleMinutes + core::ACTIVITY_SLOT_MINUTES - 1) /
                                        core::ACTIVITY_SLOT_MINUTES);
    QList<std::pair<int, int>> sessions;
    for (int i = 0; i < activity.size(); ++i) {
        const DayPiece& slot = activity[i];
        if (slot.written == 0 && slot.deleted == 0 && slot.activeMs == 0) {
            continue;
        }
        if (!sessions.isEmpty() && i - sessions.last().second <= allowedGap) {
            sessions.last().second = i + 1;
        } else {
            sessions.append({i, i + 1});
        }
    }
    return sessions;
}

/// @brief The details of the sessions: their times, and the longest
void appendSessions(ViewData& viewData, const QList<std::pair<int, int>>& sessions, int dayStart)
{
    if (sessions.isEmpty()) {
        return;
    }
    QStringList times;
    int longest = 0;
    for (const auto& [first, end] : sessions) {
        times.append(
            QStringLiteral("%1–%2").arg(clockOf(dayStart + (first * core::ACTIVITY_SLOT_MINUTES)),
                                        clockOf(dayStart + (end * core::ACTIVITY_SLOT_MINUTES))));
        longest = std::max(longest, (end - first) * core::ACTIVITY_SLOT_MINUTES);
    }
    viewData.details.append({WritingStatsPanel::tr("Sessions"), times.join(QStringLiteral(", "))});
    const std::chrono::milliseconds longestTime = std::chrono::minutes(longest);
    viewData.details.append({WritingStatsPanel::tr("Longest session"),
                             stats_painter::hoursMinutes(longestTime.count())});
}

/// @brief The pace of work of the last 30 minutes, when it is known
void appendTemperature(const Context& context, ViewData& viewData)
{
    const core::WritingTemperature temperature = context.statistics.temperature(context.now);
    const QString temperatureName = stats_painter::temperatureName(temperature);
    if (temperatureName.isEmpty()) {
        return;
    }
    //: In Polish: Tempo pracy
    viewData.details.append({WritingStatsPanel::tr("Pace of work"), temperatureName,
                             context.colors.temperature(temperature),
                             //: In Polish: Ostatnie 30 minut w porównaniu ze zwykłym pisaniem
                             //: z ostatnich 4 tygodni
                             WritingStatsPanel::tr("The last 30 minutes compared with the usual "
                                                   "writing of the last 4 weeks")});
}

/// @brief The texts written most today, with their words: "Chapter One (850), ..."; empty
/// when none has a title
QString textsWrittenMost(const Context& context,
                         const std::function<QString(const QString&)>& textTitle)
{
    const QHash<QString, core::WritingTotals> texts = context.statistics.texts(context.today,
                                                                               context.today);
    QList<std::pair<int, QString>> written;
    for (auto it = texts.constBegin(); it != texts.constEnd(); ++it) {
        const QString title = it.key().isEmpty() ? QString() : textTitle(it.key());
        if (!title.isEmpty() && it.value().written > 0) {
            written.append({it.value().counted(context.rules.counting), title});
        }
    }
    std::ranges::sort(written, [](const auto& a, const auto& b) { return a.first > b.first; });
    QStringList shown;
    for (qsizetype i = 0; i < written.size() && i < SHOWN_TEXTS; ++i) {
        shown.append(
            WritingStatsPanel::tr("%1 (%2)").arg(written[i].second, number(written[i].first)));
    }
    return shown.join(QStringLiteral(", "));
}

}  // namespace

void WritingStatsPanel::showToday(const Context& context, ViewData& viewData) const
{
    const core::WritingStatistics& statistics = context.statistics;
    const core::WritingTotals totals = statistics.day(context.today);
    const int words = totals.counted(context.rules.counting);
    const int goal = context.model->dailyGoalToday();
    const QString time = stats_painter::hoursMinutes(totals.activeMs);
    const QList<std::pair<int, int>> sessions = sessionsOf(context);

    viewData.subtitle = context.longDate(context.today);
    viewData.listText = goal > 0 ? tr("%1 of %2 words · %3").arg(number(words), number(goal), time)
                                 : tr("%1 · %2").arg(stats_painter::words(words), time);
    fillDay(viewData.graph, context);

    viewData.numbers.append({tr("Words today"), number(words)});
    viewData.numbers.append({tr("Time of writing"), time});
    viewData.numbers.append({tr("Days in a row"), number(statistics.streak(context.today))});
    viewData.numbers.append({tr("Pace"),
                             number(std::lround(totals.wordsPerHour(context.rules.counting))),
                             tr("words/h")});
    if (goal > 0) {
        viewData.numbers.append(
            {tr("Daily goal"), stats_painter::percent(static_cast<double>(words) / goal)});
    }
    viewData.numbers.append({tr("Sessions"), number(sessions.size())});

    viewData.details.append({tr("Written"), number(totals.written)});
    viewData.details.append({tr("Deleted"), number(totals.deleted)});
    if (totals.pasted != 0) {
        //: In Polish: Wklejone; "%1 – wliczone" albo "%1 – niewliczone"
        viewData.details.append(
            {tr("Pasted"), statistics.rules().countPasted
                               ? tr("%1, counted").arg(number(totals.pasted))
                               : tr("%1, not counted").arg(number(totals.pasted))});
    }
    if (goal > 0) {
        viewData.details.append({tr("To the daily goal"),
                                 words >= goal ? tr("reached") : stats_painter::words(goal - words),
                                 words >= goal ? context.colors.done : QColor()});
    }
    appendGoalSource(context, viewData);
    appendTemperature(context, viewData);
    appendSessions(viewData, sessions, statistics.rules().dayStartMinutes);
    if (m_textTitle) {
        const QString texts = textsWrittenMost(context, m_textTitle);
        if (!texts.isEmpty()) {
            viewData.details.append({tr("Texts"), texts});
        }
    }
    viewData.goals = true;
}

void WritingStatsPanel::appendGoalSource(const Context& context, ViewData& viewData) const
{
    // Where the daily goal comes from, when it is not the writer's own
    switch (context.model->dailyGoalSourceToday()) {
    case DailyGoalSource::Deadline:
        //: The daily goal of today comes from... In Polish: Cel dzienny z
        viewData.details.append({tr("Daily goal from"),
                                 //: After "Daily goal from". In Polish: terminu książki
                                 tr("the deadline of the book")});
        break;
    case DailyGoalSource::Schedule:
        //: The daily goal of today comes from... In Polish: Cel dzienny z
        viewData.details.append({tr("Daily goal from"), scheduleGoalSource(context), QColor(),
                                 //: In Polish: Słowa, których brakuje tekstom zaplanowanym na
                                 //: dziś, przez dni pisania, które zostały w ich planie
                                 tr("The words the texts planned for today lack, over the "
                                    "writing days left in their plan")});
        break;
    case DailyGoalSource::Own:
        break;
    }
}

QString WritingStatsPanel::scheduleGoalSource(const Context& context) const
{
    QStringList ids;
    const int needed = context.model->dailyGoalForPlanToday(&ids);
    if (!context.rules.isWritingDay(context.today)) {
        //: In Polish: harmonogramu – dziś dzień wolny
        return tr("the schedule – today is a day off");
    }
    if (needed == 0) {
        //: In Polish: harmonogramu – nic na dziś
        return tr("the schedule – nothing planned for today");
    }
    QStringList titles;
    for (const QString& id : std::as_const(ids)) {
        const QString title = m_textTitle ? m_textTitle(id) : QString();
        if (!title.isEmpty()) {
            titles.append(title);
        }
    }
    // The texts it comes from; without their titles, the words
    //: %1: the texts planned for today. In Polish: harmonogramu: %1
    return tr("the schedule: %1")
        .arg(titles.isEmpty() ? stats_painter::words(needed) : titles.join(QStringLiteral(", ")));
}

}  // namespace kalahari::gui
