// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plan_chronology_layout.cpp
/// @brief The chronology of the Book Plan without its painting: its columns, bands and
/// flashbacks

#include <kalahari/timeline/plan_chronology_layout.h>

#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/timeline.h>

#include <QJsonObject>
#include <QJsonValue>

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <utility>

namespace kalahari::timeline {

namespace {

/// The name of a period or a band as it is compared: "Amara" is "amara"
QString folded(const QString& text) {
    return text.simplified().toCaseFolded();
}

QString capitalized(QString text) {
    if (!text.isEmpty()) {
        text[0] = text.at(0).toUpper();
    }
    return text;
}

/// Julian day of the day before the first day of the month after @p day's
qint64 lastDayOfMonth(const CalendarDay& day) {
    const CalendarDay next = day.month == MONTHS_PER_YEAR
                                 ? CalendarDay{.year = day.year + 1, .month = 1, .day = 1}
                                 : CalendarDay{.year = day.year, .month = day.month + 1, .day = 1};
    return next.julianDay().value_or(day.julianDay().value_or(0)) - 1;
}

/// Where @p time starts and ends, in days: a moment of a day with a part of the day, else its
/// whole days
std::pair<double, double> spanOf(const StoryTime& time) {
    if (time.precision == StoryTime::Precision::Day && !time.isSpan() &&
        time.part != StoryTime::Part::None) {
        const double at = time.start();
        return {at, at};
    }
    const auto [from, to] = ChronologyLayout::daysOf(time);
    return {static_cast<double>(from), static_cast<double>(to) + 1.0};
}

/// The time of a column without what only a card says: its part of the day, "about"
StoryTime columnTime(StoryTime time) {
    time.part = StoryTime::Part::None;
    time.minutes = 0;
    time.approximate = false;
    return time;
}

/// What a column of time @p time says on scale @p options.scale
QString labelOf(const StoryTime& time, const ChronologyOptions& options) {
    const StoryTime shown = columnTime(time);
    if (shown.precision == StoryTime::Precision::Day &&
        options.scale == TimelineView::Scale::Days) {
        return shown.dayText(options.dayOne, options.style);
    }
    return capitalized(shown.dateText(options.style));
}

/// The first card of a time: its place among the items and the time
struct FirstCard {
    int item = 0;
    StoryTime time;
};

/// The first card of each time of @p items (by its days), in the order of time
std::map<std::pair<qint64, qint64>, FirstCard> firstCardsOfTimes(
    const QList<ChronologyItem>& items) {
    std::map<std::pair<qint64, qint64>, FirstCard> first;
    for (int i = 0; i < items.size(); ++i) {
        if (const std::optional<StoryTime>& time = items.at(i).time) {
            first.try_emplace(ChronologyLayout::daysOf(*time), FirstCard{.item = i, .time = *time});
        }
    }
    return first;
}

/// The key of the band of @p item with bands of @p lanes: its point of view or its place as
/// they are compared, one key for all with one band
QString laneKeyOf(const ChronologyItem& item, TimelineView::Lanes lanes) {
    switch (lanes) {
    case TimelineView::Lanes::One:
        return QStringLiteral("*");
    case TimelineView::Lanes::Places:
        return folded(item.place);
    case TimelineView::Lanes::Characters:
    case TimelineView::Lanes::Threads:
        break;
    }
    return folded(item.pov);
}

/// The name of the band of @p item with bands of @p lanes: its place or its point of view;
/// none with one band
QString laneNameOf(const ChronologyItem& item, TimelineView::Lanes lanes) {
    if (lanes == TimelineView::Lanes::One) {
        return {};
    }
    return (lanes == TimelineView::Lanes::Places ? item.place : item.pov).simplified();
}
}  // namespace

// =============================================================================
// PlanPeriod
// =============================================================================

QList<PlanPeriod> PlanPeriod::fromJson(const QJsonArray& json) {
    QList<PlanPeriod> periods;
    for (const auto& value : json) {
        const QJsonObject object = value.toObject();
        const QString name = object.value(QStringLiteral("name")).toString().simplified();
        const std::optional<StoryTime> time =
            StoryTime::fromJson(object.value(QStringLiteral("time")).toObject());
        if (!name.isEmpty() && time) {
            periods.append(PlanPeriod{.name=name, .time=*time});
        }
    }
    return periods;
}

QJsonArray PlanPeriod::toJson(const QList<PlanPeriod>& periods) {
    QJsonArray json;
    for (const PlanPeriod& period : periods) {
        json.append(QJsonObject{{QStringLiteral("name"), period.name},
                                {QStringLiteral("time"), period.time.toJson()}});
    }
    return json;
}

// =============================================================================
// ChronologyLayout
// =============================================================================

std::optional<StoryTime> ChronologyLayout::timeOf(const QString& text, qint64 dayOne,
                                                  const QList<PlanPeriod>& periods) {
    const QString said = folded(text);
    if (said.isEmpty()) {
        return std::nullopt;
    }
    for (const PlanPeriod& period : periods) {
        const QString name = folded(period.name);
        if (said == name) {
            return period.time;
        }
        // "Wyprawa, wieczorem": a day of the writer with a part of the day
        if (said.startsWith(name + QLatin1Char(',')) &&
            period.time.precision == StoryTime::Precision::Day && !period.time.isSpan()) {
            const std::optional<StoryTime> part = StoryTime::parse(
                QStringLiteral("Day 1, ") + said.mid(name.size() + 1).trimmed(), dayOne);
            if (part && part->part != StoryTime::Part::None) {
                StoryTime time = period.time;
                time.part = part->part;
                time.minutes = part->minutes;
                return time;
            }
        }
    }
    return StoryTime::parse(text, dayOne);
}

std::pair<qint64, qint64> ChronologyLayout::daysOf(const StoryTime& time) {
    switch (time.precision) {
    case StoryTime::Precision::Month:
        return {time.first,
                time.isSpan() ? time.last : lastDayOfMonth(CalendarDay::of(time.first))};
    case StoryTime::Precision::Year: {
        const CalendarDay day = CalendarDay::of(time.first);
        return {time.first,
                lastDayOfMonth(CalendarDay{.year = day.year, .month = MONTHS_PER_YEAR, .day = 1})};
    }
    case StoryTime::Precision::Day:
        break;
    }
    return {time.first, time.last};
}

ChronologyLayout::ChronologyLayout(QList<ChronologyItem> items, const ChronologyOptions& options)
    : m_items(std::move(items)) {
    m_itemLane.fill(-1, m_items.size());
    m_itemColumn.fill(-1, m_items.size());
    for (int i = 0; i < m_items.size(); ++i) {
        if (!m_items.at(i).time) {
            m_untimed.append(i);
        }
    }
    layOutColumns(options);
    layOutLanes(options);
    markFlashbacks();
}

void ChronologyLayout::layOutColumns(const ChronologyOptions& options) {
    const bool ordered = options.scale == TimelineView::Scale::Order;
    std::map<std::pair<qint64, qint64>, int> columnOfDays;
    std::optional<qint64> reached;  // the last day of the times so far
    bool lastWasDay = false;
    for (const auto& [days, card] : firstCardsOfTimes(m_items)) {
        const StoryTime& time = card.time;
        const bool day = time.precision == StoryTime::Precision::Day && !time.isSpan();
        if (reached && !ordered && days.first > *reached + 1) {
            addGapColumns(*reached + 1, days.first - 1, day && lastWasDay, options);
        }
        ChronologyColumn column;
        column.label = ordered ? capitalized(m_items.at(card.item).timeText.simplified())
                               : labelOf(time, options);
        column.from = days.first;
        column.to = days.second;
        columnOfDays.emplace(days, static_cast<int>(m_columns.size()));
        m_columns.append(column);
        reached = std::max(reached.value_or(days.second), days.second);
        lastWasDay = day;
    }
    for (int i = 0; i < m_items.size(); ++i) {
        if (const std::optional<StoryTime>& time = m_items.at(i).time) {
            m_itemColumn[i] = columnOfDays.at(daysOf(*time));
        }
    }
}

void ChronologyLayout::addGapColumns(qint64 from, qint64 to, bool betweenDays,
                                     const ChronologyOptions& options) {
    const qint64 gap = to - from + 1;
    if (!options.compress && gap <= MOST_EMPTY_DAYS && betweenDays) {
        for (qint64 empty = from; empty <= to; ++empty) {
            ChronologyColumn column;
            column.label = labelOf(StoryTime::day(empty), options);
            column.from = empty;
            column.to = empty;
            m_columns.append(column);
        }
        return;
    }
    ChronologyColumn column;
    column.gap = true;
    column.label = StoryTime::lengthText(static_cast<double>(gap), options.style.language);
    column.from = from;
    column.to = to;
    m_columns.append(column);
}

void ChronologyLayout::layOutLanes(const ChronologyOptions& options) {
    bool none = false;
    for (const auto& item : m_items) {
        if (!item.time) {
            continue;
        }
        const QString key = laneKeyOf(item, options.lanes);
        if (key.isEmpty()) {
            none = true;
        } else if (std::ranges::none_of(
                       m_lanes, [&key](const ChronologyLane& lane) { return lane.key == key; })) {
            m_lanes.append(ChronologyLane{.key = key, .name = laneNameOf(item, options.lanes)});
        }
    }
    // The cards without a point of view (a place) in the last band
    if (none) {
        m_lanes.append(ChronologyLane{});
    }
    for (int i = 0; i < m_items.size(); ++i) {
        if (!m_items.at(i).time) {
            continue;
        }
        const QString key = laneKeyOf(m_items.at(i), options.lanes);
        const auto lane = std::ranges::find_if(
            m_lanes, [&key](const ChronologyLane& found) { return found.key == key; });
        m_itemLane[i] = static_cast<int>(std::distance(m_lanes.begin(), lane));
    }
}

void ChronologyLayout::markFlashbacks() {
    std::optional<std::pair<double, double>> before;
    for (ChronologyItem& item : m_items) {
        if (item.outside || !item.time) {
            continue;
        }
        const std::pair<double, double> span = spanOf(*item.time);
        if (before) {
            // Ends before the time of the card told before it starts; the same moment is no
            // flashback
            item.flashback = span.second < before->first ||
                             (span.second == before->first && span.second > span.first);
        }
        before = span;
    }
}

QList<int> ChronologyLayout::cell(int lane, int column) const {
    QList<int> found;
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_itemLane.at(i) == lane && m_itemColumn.at(i) == column) {
            found.append(i);
        }
    }
    std::ranges::stable_sort(found, [this](int left, int right) {
        return m_items.at(left).time->start() < m_items.at(right).time->start();
    });
    return found;
}

int ChronologyLayout::laneOf(int item) const {
    return item >= 0 && item < m_itemLane.size() ? m_itemLane.at(item) : -1;
}

int ChronologyLayout::columnOf(int item) const {
    return item >= 0 && item < m_itemColumn.size() ? m_itemColumn.at(item) : -1;
}

int ChronologyLayout::indexOf(const QString& id) const {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

}  // namespace kalahari::timeline
