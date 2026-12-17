// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_internal.h
/// @brief What the views of the Statistics panel count from and what they show (not part of
///        the API of WritingStatsPanel)

#ifndef KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_INTERNAL_H
#define KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_INTERNAL_H

#include "kalahari/core/writing_awards.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/panels/detail/writing_stats_widgets.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QLocale>
#include <QString>
#include <QStringList>

namespace kalahari::gui {

class WritingStatsModel;

namespace writing_stats {

/// @brief What every view counts from, once for each refresh
struct Context {
    const WritingStatsModel* model = nullptr;  ///< The statistics of the writer and of the book
    core::WritingRules rules;                  ///< How the writing is counted
    core::WritingStatistics statistics;        ///< The record the daily goals count
    QDate today;                               ///< The writing day of now
    QDateTime now;                             ///< Now (the tests set their own clock)
    StatsColors colors;                        ///< The colors of the graphs
    QLocale locale;                            ///< The language of the dates and the numbers
    int pieceMinutes = 0;  ///< The piece of the graph of a day (stats.bar.pieceMinutes)
    int fromHour = 0;      ///< The first hour of the graph of a day (stats.bar.fromHour)
    int toHour = 0;        ///< The last hour of the graph of a day (stats.bar.toHour)

    /// @brief A day with its weekday: "Monday, 7 December"
    [[nodiscard]] QString longDate(const QDate& day) const
    {
        return locale.toString(day, QStringLiteral("dddd, d MMMM"));
    }

    /// @brief A day: "7 December"
    [[nodiscard]] QString shortDate(const QDate& day) const
    {
        return locale.toString(day, QStringLiteral("d MMMM"));
    }
};

/// @brief What a view shows
struct ViewData {
    QString title;                        ///< Over the view
    QString subtitle;                     ///< Under the title
    QString listText;                     ///< The line of the view in the list
    QString note;                         ///< A sentence instead of the graph and the numbers
    GraphData graph;                      ///< The large graph; Kind::None: no graph
    QList<StatsKpiGrid::Number> numbers;  ///< The big numbers
    double progress = -1.0;               ///< The share of the bar; below 0: no bar
    QList<StatsDetails::Detail> details;  ///< The details under the numbers
    bool goals = false;                   ///< The button of the goals
    bool awards = false;                  ///< Add Challenge and the badge won last
    bool badgeWon = false;                ///< A badge was won: the last one
    core::BadgeKind badgeKind = core::BadgeKind::Words;  ///< The kind of the badge won last
    int badgeLevel = 0;                                  ///< The level of the badge won last
    QStringList badgeLines;  ///< Its name, the day it was won, the badges and challenges
    bool periods = false;    ///< The arrows to earlier and later periods
    bool later = false;      ///< A later period is there
};

}  // namespace writing_stats

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_INTERNAL_H
