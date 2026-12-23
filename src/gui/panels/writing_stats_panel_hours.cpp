// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel_hours.cpp
/// @brief The view When You Write of the Statistics panel: the map of the hours and days of
///        the last 4 weeks, and the best times

#include "kalahari/gui/panels/writing_stats_panel.h"

#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/panels/detail/writing_stats_internal.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QLocale>

#include <cmath>

namespace kalahari::gui {

using stats_painter::percent;
using writing_stats::Context;
using writing_stats::ViewData;

namespace {

/// @brief The times of writing count the last 4 weeks
constexpr int HOURS_DAYS = 28;
/// @brief The best time is this many hours in a row
constexpr int BEST_HOURS = 2;
/// @brief The parts of the day: the night ends, the afternoon and the evening start
constexpr int MORNING = 5;
constexpr int AFTERNOON = 12;
constexpr int EVENING = 18;
/// @brief Saturday, the first day of the weekend (1 is Monday)
constexpr int SATURDAY = 6;

/// @brief The hour @p count hours after @p start, 24 for midnight
int hourAfter(int start, int count)
{
    const int end = (start + count) % core::HOURS_PER_DAY;
    return end == 0 ? core::HOURS_PER_DAY : end;
}

/// @brief The map: the days left of it, the hours under it and the average of each hour
void fillHours(GraphData& graph, const Context& context, const core::WritingHourMap& map)
{
    graph.kind = GraphData::Kind::Hours;
    graph.heat = map.words;
    graph.topLeft = WritingStatsPanel::tr("Average words in an hour");
    graph.topRight = WritingStatsPanel::tr("days × hours");
    for (int d = 1; d <= core::DAYS_PER_WEEK; ++d) {
        graph.rowLabels.append(context.locale.dayName(d, QLocale::NarrowFormat));
    }
    for (int h = 0; h <= core::HOURS_PER_DAY; h += MAP_LINE_HOURS) {
        graph.labels.append(QString::number(h));
    }
    for (int d = 0; d < core::DAYS_PER_WEEK; ++d) {
        for (int h = 0; h < core::HOURS_PER_DAY; ++h) {
            //: %1: a day of the week, %2 and %3: hours, %4: words. In Polish: %1, %2:00–%3:00:
            //: średnio %4
            graph.tips.append(WritingStatsPanel::tr("%1, %2:00–%3:00: %4 on average")
                                  .arg(context.locale.dayName(d + 1))
                                  .arg(h)
                                  .arg(h + 1)
                                  .arg(stats_painter::words(std::lround(map.words.at(d).at(h)))));
        }
    }
}

}  // namespace

void WritingStatsPanel::showHours(const Context& context, ViewData& viewData)
{
    const QDate today = context.today;
    const core::WritingHourMap map = context.statistics.hourMap(today.addDays(1 - HOURS_DAYS),
                                                                today);
    //: In Polish: Średnia liczba słów w każdej godzinie każdego dnia tygodnia, z ostatnich 4
    //: tygodni. Im intensywniejszy kolor, tym więcej słów.
    viewData.subtitle = tr("The average words in each hour of each day of the week, in the "
                           "last 4 weeks. The deeper the color, the more words.");
    fillHours(viewData.graph, context, map);

    const int hours = map.bestHours(BEST_HOURS);
    if (hours < 0) {
        viewData.listText = tr("too little writing yet");
        viewData.note = tr("Too little writing in the last 4 weeks to tell.");
        return;
    }
    const QString bestHours = tr("%1–%2").arg(hours).arg(hourAfter(hours, BEST_HOURS));
    const int bestDay = map.bestDayOfWeek();
    viewData.listText = bestDay > 0
                            ? tr("best at %1, on %2").arg(bestHours, context.locale.dayName(bestDay))
                            : tr("best at %1").arg(bestHours);
    viewData.numbers.append({tr("Best time"), bestHours});
    if (bestDay > 0) {
        viewData.numbers.append({tr("Best day"), context.locale.dayName(bestDay)});
    }
    const auto [timeDay, timeHour] = map.bestTime(BEST_HOURS);
    if (timeDay > 0 && timeHour >= 0) {
        viewData.details.append({tr("Your best time"), tr("%1, %2:00–%3:00")
                                                           .arg(context.locale.dayName(timeDay))
                                                           .arg(timeHour)
                                                           .arg(hourAfter(timeHour, BEST_HOURS))});
    }
    viewData.details.append({tr("Morning (5–12)"), percent(map.shareOfHours(MORNING, AFTERNOON))});
    viewData.details.append(
        {tr("Afternoon (12–18)"), percent(map.shareOfHours(AFTERNOON, EVENING))});
    viewData.details.append(
        {tr("Evening (18–24)"), percent(map.shareOfHours(EVENING, core::HOURS_PER_DAY))});
    viewData.details.append({tr("Night (0–5)"), percent(map.shareOfHours(0, MORNING))});
    viewData.details.append({tr("Monday to Friday and weekend"),
                             tr("%1 and %2")
                                 .arg(percent(map.shareOfDays(1, SATURDAY - 1)),
                                      percent(map.shareOfDays(SATURDAY, core::DAYS_PER_WEEK)))});
}

}  // namespace kalahari::gui
