// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_scene.cpp
/// @brief Where the axis of a timeline draws each lane, event, tick and gap

#include <kalahari/timeline/timeline_scene.h>

#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/time_axis.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_index.h>
#include <kalahari/timeline/timeline_look.h>

#include <QFontMetricsF>
#include <QHash>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <ranges>
#include <utility>

namespace kalahari::timeline {

namespace {

constexpr double LABEL_HEIGHT = 22.0;
constexpr double LABEL_ROW = 28.0;
constexpr double LABEL_ROOM = 190.0;
constexpr double LABEL_PADDING = 30.0;
constexpr double ROW_GAP = 8.0;
constexpr double CARD_TOP = 22.0;
constexpr double LABEL_TOP = 18.0;
constexpr double LANE_BOTTOM = 4.0;
constexpr double ROOM_AFTER = 26.0;
constexpr double ORDER_LABEL_WIDTH = 150.0;
constexpr double END_ROOM = 70.0;
constexpr double LEAST_SPAN = 8.0;
constexpr double SMALL_FONT = 0.9;
constexpr double TRAY_PADDING = 8.0;
constexpr double TRAY_LABEL_HEIGHT = 24.0;
constexpr double EMPTY_ROOM = 40.0;

// The gaps of the axis: wider than this, in pixels, they are drawn short, so wide
constexpr double SHORT_FROM = 90.0;
constexpr double GAP_WIDTH = 44.0;

// The ticks: how many pixels a day needs for each kind of them
constexpr double DAYS_FROM = 12.0;     ///< A tick for each day
constexpr double EVERY_DAY_FROM = 25.0;  ///< A label for each day, else every other day
constexpr double WEEKS_FROM = 2.0;     ///< Labels of weeks, months in the upper row
constexpr double MINOR_FROM = 4.0;     ///< Minor ticks between the weeks
constexpr double LEAST_SEGMENT = 30.0;
constexpr double UPPER_ROOM = 96.0;
constexpr double UPPER_END = 20.0;
constexpr int DAYS_PER_WEEK = 7;
/// The weeks of a month on the axis: from its days 1, 8, 15 and 22
constexpr int WEEKS_OF_MONTH = 4;
/// A label of the upper row: right of where its part of the axis starts
constexpr double UPPER_LEFT = 4.0;
/// A label of the upper row: right of the tick of its day
constexpr double UPPER_DAY_LEFT = 2.0;
/// A day ends where its part of the axis ends when it is closer to it than this
constexpr double DAY_END_EPSILON = 1e-9;

/// "maj 1043": the month and the year of @p day
QString monthText(const CalendarDay& day, TimeLanguage language) {
    return StoryTime::monthName(day.month, language) + QLatin1Char(' ') +
           StoryTime::yearText(day.year, language);
}

/// Whether a day of an axis with a tick for each day has its label: each day where there is
/// room (@p everyDay), else every other day of the story (@p days) or of the month
bool labelledDay(bool days, bool everyDay, int number, int dayOfMonth) {
    if (everyDay) {
        return true;
    }
    return days ? number % 2 != 0 : (dayOfMonth - 1) % 2 == 0;
}

/// Whether a day starts a week of the axis: of the story (@p days), else of the month
bool startsWeek(bool days, int number, int dayOfMonth) {
    if (days) {
        return (number - 1) % DAYS_PER_WEEK == 0;
    }
    return (dayOfMonth - 1) % DAYS_PER_WEEK == 0 && (dayOfMonth - 1) / DAYS_PER_WEEK < WEEKS_OF_MONTH;
}

/// The ticks of a time axis and the labels of its upper row: days, weeks, months or years, as
/// many as its scale has room for
class AxisTicks {
public:
    /// The ticks of @p axis in days of the story from @p dayOne (@p days), else in dates
    /// @param daysLabel The label of a part of an axis in days of the story: "days %1 … %2"
    AxisTicks(TimeAxis axis, bool days, qint64 dayOne, TimeLanguage language, QString daysLabel)
        : m_axis(std::move(axis)),
          m_days(days),
          m_dayOne(dayOne),
          m_language(language),
          m_daysLabel(std::move(daysLabel)),
          m_perDay(m_axis.pixelsPerDay()) {}

    /// The ticks of all the parts of the axis drawn to scale
    [[nodiscard]] QList<TimelineTick> take() && {
        for (const TimeAxis::Segment& segment : m_axis.segments()) {
            addSegment(segment);
        }
        return std::move(m_ticks);
    }

private:
    /// The ticks of @p segment, and its label in the upper row, when it has room for them
    void addSegment(const TimeAxis::Segment& segment) {
        const double x0 = TimelineScene::ORIGIN + segment.x;
        const double x1 = x0 + ((segment.to - segment.from) * m_perDay);
        if (x1 - x0 < LEAST_SEGMENT) {
            return;
        }
        const auto first = static_cast<qint64>(std::ceil(segment.from));
        const auto last = static_cast<qint64>(std::floor(segment.to));
        m_lastUpper = -std::numeric_limits<double>::infinity();
        m_upperEnd = x1;
        addUpper(x0 + UPPER_LEFT, segmentLabel(first, last));
        for (qint64 day = first; day <= last; ++day) {
            const double x = x0 + ((static_cast<double>(day) - segment.from) * m_perDay);
            if (!m_days) {
                addUpperOfDay(x + UPPER_DAY_LEFT, CalendarDay::of(day));
            }
            addDay(x, day, segment.to);
        }
    }

    /// The label of the upper row at the start of a segment from @p first to @p last
    [[nodiscard]] QString segmentLabel(qint64 first, qint64 last) const {
        if (m_days) {
            return m_daysLabel.arg(StoryTime::dayNumberText(StoryTime::dayNumber(first, m_dayOne)),
                                   StoryTime::dayNumberText(StoryTime::dayNumber(last, m_dayOne)));
        }
        const CalendarDay start = CalendarDay::of(first);
        return m_perDay < WEEKS_FROM ? StoryTime::yearText(start.year, m_language)
                                     : monthText(start, m_language);
    }

    /// A label of the upper row at @p x, where there is room for it in its segment
    void addUpper(double x, const QString& label) {
        if (x - m_lastUpper > UPPER_ROOM && x < m_upperEnd - UPPER_END) {
            m_ticks.append(TimelineTick{.x = x, .label = label, .kind = TimelineTick::Kind::Upper});
            m_lastUpper = x;
        }
    }

    /// The label of the upper row where a month starts, on @p date: the month, or the year
    /// when the axis shows years
    void addUpperOfDay(double x, const CalendarDay& date) {
        if (date.day != 1) {
            return;
        }
        if (m_perDay >= WEEKS_FROM) {
            addUpper(x, monthText(date, m_language));
        } else if (date.month == 1) {
            addUpper(x, StoryTime::yearText(date.year, m_language));
        }
    }

    /// The ticks of @p day at @p x, in a segment that ends at @p segmentEnd
    void addDay(double x, qint64 day, double segmentEnd) {
        const CalendarDay date = CalendarDay::of(day);
        const int number = StoryTime::dayNumber(day, m_dayOne);
        const QString label = m_days ? StoryTime::dayNumberText(number) : QString::number(date.day);
        if (m_perDay >= DAYS_FROM) {
            m_ticks.append(TimelineTick{.x = x,
                                        .label = QString(),
                                        .kind = TimelineTick::Kind::Minor});
            if (labelledDay(m_days, m_perDay >= EVERY_DAY_FROM, number, date.day) &&
                static_cast<double>(day + 1) <= segmentEnd + DAY_END_EPSILON) {
                m_ticks.append(TimelineTick{.x = std::midpoint(x, x + m_perDay),
                                            .label = label,
                                            .kind = TimelineTick::Kind::Middle});
            }
        } else if (m_perDay >= WEEKS_FROM) {
            if (startsWeek(m_days, number, date.day)) {
                m_ticks.append(TimelineTick{.x = x,
                                            .label = label,
                                            .kind = TimelineTick::Kind::Major});
            } else if (m_perDay >= MINOR_FROM) {
                m_ticks.append(TimelineTick{.x = x,
                                            .label = QString(),
                                            .kind = TimelineTick::Kind::Minor});
            }
        } else if (date.day == 1) {
            m_ticks.append(TimelineTick{.x = x, .label = StoryTime::monthName(date.month, m_language).left(3),
                                        .kind = TimelineTick::Kind::Major});
        }
    }

    TimeAxis m_axis;              ///< The axis
    bool m_days;                  ///< In days of the story, else in dates
    qint64 m_dayOne;              ///< Day one of the story
    TimeLanguage m_language;      ///< The language of the labels
    QString m_daysLabel;          ///< "days %1 … %2"
    double m_perDay;              ///< The pixels of a day
    /// The last label of the upper row in the segment
    double m_lastUpper = -std::numeric_limits<double>::infinity();
    double m_upperEnd = 0.0;      ///< Where the segment ends
    QList<TimelineTick> m_ticks;  ///< The ticks so far
};

}  // namespace

TimelineScene::TimelineScene(const Timeline& timeline, const TimelineIndex& index,
                             const TimelineLook& look, const QFont& font)
    : m_timeline(&timeline),
      m_index(&index),
      m_look(look),
      m_font(font),
      m_titleFont(font),
      m_smallFont(font) {
    m_titleFont.setWeight(QFont::DemiBold);
    if (font.pointSizeF() > 0) {
        m_smallFont.setPointSizeF(font.pointSizeF() * SMALL_FONT);
    } else if (font.pixelSize() > 0) {
        m_smallFont.setPixelSize(std::max(1, static_cast<int>(font.pixelSize() * SMALL_FONT)));
    }
    m_titleHeight = QFontMetricsF(m_titleFont).height();
    m_smallHeight = QFontMetricsF(m_smallFont).height();
    m_cardHeight = CARD_TOP_ROOM + m_titleHeight + CARD_BOTTOM_ROOM;
    if (m_look.showTime) {
        m_cardHeight += m_smallHeight + CARD_LINE_SPACING;
    }
    if (m_look.showCharacters || m_look.showPlace) {
        m_cardHeight += m_smallHeight + CARD_LINE_SPACING;
    }
    if (m_look.showChapters) {
        m_cardHeight += m_smallHeight + CARD_CHAPTERS_ROOM;
    }
}

bool TimelineScene::ordered() const {
    return m_timeline->view().scale == TimelineView::Scale::Order;
}

bool TimelineScene::cards() const {
    return m_timeline->view().look == TimelineView::Look::Cards;
}

// =============================================================================
// The layout
// =============================================================================

void TimelineScene::layout(double trayWidth) {
    m_onAxis = ordered() ? m_timeline->eventsInOrder() : m_timeline->eventsInTime();
    m_axis.reset();
    m_step = 0.0;
    if (ordered()) {
        m_step = (cards() ? CARD_WIDTH : ORDER_LABEL_WIDTH) + ROOM_AFTER;
        m_width = ORIGIN + (static_cast<double>(m_onAxis.size()) * m_step) + EMPTY_ROOM;
    } else {
        QList<TimeAxis::Span> spans;
        for (const TimelineEvent* event : m_onAxis) {
            if (event->time) {
                spans.append(
                    TimeAxis::Span{.start = event->time->start(), .end = event->time->end()});
            }
        }
        const TimeAxis::Options options{
            .pixelsPerDay = TimeAxis::pixelsPerDayOf(m_timeline->view().zoom),
            .roomBefore = ORIGIN,
            .roomAfter = (cards() ? CARD_WIDTH : LABEL_ROOM) + ROOM_AFTER,
            .compress = m_timeline->view().compress,
            .shortFrom = SHORT_FROM,
            .gapWidth = GAP_WIDTH};
        m_axis.emplace(spans, options, static_cast<double>(m_timeline->dayOne()) + MIDDLE_OF_DAY);
        m_width = ORIGIN + m_axis->width() + END_ROOM;
    }
    layoutLanes();
    layoutTicks();
    layoutTray(trayWidth);
}

double TimelineScene::spanOf(const TimelineEvent& event) const {
    if (ordered() || !event.time || !event.time->isSpan() || !m_axis) {
        return 0.0;
    }
    return std::max(LEAST_SPAN,
                    m_axis->x(event.time->end()) - m_axis->x(event.time->start()));
}

double TimelineScene::widthOf(const TimelineEvent& event, double span) const {
    if (cards()) {
        return std::max(CARD_WIDTH, span);
    }
    const double text = QFontMetricsF(m_font).horizontalAdvance(event.title);
    return std::max(std::ceil(text) + LABEL_PADDING, span);
}

double TimelineScene::xOf(const TimelineEvent& event) const {
    if (ordered()) {
        return xOfSlot(static_cast<int>(m_onAxis.indexOf(&event)));
    }
    return event.time && m_axis ? ORIGIN + m_axis->x(event.time->start()) : ORIGIN;
}

QStringList TimelineScene::laneKeysOf(const TimelineEvent& event) const {
    switch (m_timeline->view().lanes) {
        case TimelineView::Lanes::Threads:
            return {m_timeline->thread(event.thread) != nullptr ? event.thread : QString()};
        case TimelineView::Lanes::Characters:
            return event.characters.isEmpty() ? QStringList{QString()} : event.characters;
        case TimelineView::Lanes::Places:
            return {event.place};
        case TimelineView::Lanes::One:
            break;
    }
    return {QStringLiteral("*")};
}

void TimelineScene::layoutLanes() {
    m_lanes.clear();
    m_items.clear();
    addLanes(m_timeline->view().lanes);
    const QHash<QString, QList<TimelineItem>> byLane = itemsByLane();
    double y = 0.0;
    QList<TimelineLane> shown;
    for (TimelineLane laneOf : m_lanes) {
        QList<TimelineItem> items = byLane.value(laneOf.key);
        if (items.isEmpty() && laneOf.key.isEmpty()) {
            continue;  // The lane of the events without a thread, while there are none
        }
        laneOf.top = y;
        laneOf.height = placeItems(items, y);
        laneOf.count = static_cast<int>(items.size());
        y += laneOf.height;
        shown.append(laneOf);
    }
    m_lanes = shown;
    m_lanesHeight = y;
}

void TimelineScene::addLanes(TimelineView::Lanes kind) {
    const QString kindName = TimelineWords::laneKind(kind);
    switch (kind) {
        case TimelineView::Lanes::Threads:
            for (const TimelineThread& thread : m_timeline->threads()) {
                const QColor color = m_look.paletteColor(thread.color);
                m_lanes.append(TimelineLane{.key = thread.id, .name = thread.name, .kind = kindName,
                                            .color = color.isValid() ? color : m_look.none});
            }
            break;
        case TimelineView::Lanes::Characters:
        case TimelineView::Lanes::Places:
            addCardLanes(kind == TimelineView::Lanes::Characters, kindName);
            break;
        case TimelineView::Lanes::One:
            m_lanes.append(TimelineLane{.key = QStringLiteral("*"),
                                        .name = TimelineWords::withoutLane(kind),
                                        .kind = QString(),
                                        .color = m_look.mutedText});
            return;
    }
    m_lanes.append(
        TimelineLane{.key = QString(),
                     .name = TimelineWords::withoutLane(kind),
                     .kind = QString(),
                     .color = m_look.none});
}

void TimelineScene::addCardLanes(bool characters, const QString& kindName) {
    // The characters without a color of their own take the colors of the palette in turn
    std::size_t next = 0;
    const auto colorOf = [this, characters, &next](const QColor& own) {
        if (own.isValid()) {
            return own;
        }
        return characters ? m_look.palette.at(next++ % m_look.palette.size()) : m_look.mutedText;
    };
    for (const TimelineIndex::Entry& card : characters ? m_index->characters : m_index->places) {
        m_lanes.append(TimelineLane{.key = card.id,
                                    .name = card.name,
                                    .kind = kindName,
                                    .color = colorOf(card.color)});
    }
    for (const QString& name : namesWithoutCard(characters)) {
        m_lanes.append(TimelineLane{.key = name,
                                    .name = name,
                                    .kind = kindName,
                                    .color = colorOf(QColor())});
    }
}

QStringList TimelineScene::namesWithoutCard(bool characters) const {
    QStringList names;
    for (const TimelineEvent* event : m_timeline->eventsInOrder()) {
        for (const QString& name : characters ? event->characters : QStringList{event->place}) {
            if (!name.isEmpty() && lane(name) == nullptr && !names.contains(name)) {
                names.append(name);
            }
        }
    }
    return names;
}

QHash<QString, QList<TimelineItem>> TimelineScene::itemsByLane() const {
    QHash<QString, QList<TimelineItem>> byLane;
    const double height = cards() ? m_cardHeight : LABEL_HEIGHT;
    for (const TimelineEvent* event : m_onAxis) {
        const double span = spanOf(*event);
        const double x = xOf(*event);
        for (const QString& key : laneKeysOf(*event)) {
            byLane[key].append(
                TimelineItem{.id = event->id,
                             .lane = key,
                             .rect = QRectF(x, 0.0, widthOf(*event, span), height),
                             .span = span});
        }
    }
    return byLane;
}

double TimelineScene::placeItems(QList<TimelineItem>& items, double top) {
    const double rowHeight = cards() ? m_cardHeight + ROW_GAP : LABEL_ROW;
    const double rowsTop = cards() ? CARD_TOP : LABEL_TOP;
    std::ranges::stable_sort(items, [](const TimelineItem& a, const TimelineItem& b) {
        return a.rect.x() < b.rect.x();
    });
    QList<double> ends;
    for (TimelineItem& item : items) {
        qsizetype row = 0;
        while (row < ends.size() && ends.at(row) + ROW_GAP > item.rect.x()) {
            ++row;
        }
        if (row == ends.size()) {
            ends.append(0.0);
        }
        ends[row] = item.rect.right();
        item.rect.moveTop(top + rowsTop + (static_cast<double>(row) * rowHeight));
        m_items.append(item);
    }
    return rowsTop + (static_cast<double>(std::max<qsizetype>(1, ends.size())) * rowHeight) +
           LANE_BOTTOM;
}

void TimelineScene::layoutTicks() {
    m_ticks.clear();
    m_gaps.clear();
    if (!m_axis) {
        return;
    }
    const TimeLanguage language = m_look.style.language;
    //: The upper row of the axis of a timeline in days of the story. In Polish:
    //: dni %1 … %2
    const QString daysLabel = tr("days %1 … %2");
    m_ticks = AxisTicks(*m_axis, m_timeline->view().scale == TimelineView::Scale::Days,
                        m_timeline->dayOne(), language, daysLabel)
                  .take();
    for (const TimeAxis::Gap& gap : m_axis->gaps()) {
        m_gaps.append(TimelineGapMark{.x = ORIGIN + gap.x, .width = gap.width,
                                      .length = StoryTime::lengthText(gap.days, language)});
    }
}

void TimelineScene::layoutTray(double trayWidth) {
    m_tray.clear();
    m_trayText.clear();
    m_trayTextRect = QRectF();
    m_trayHeight = 0.0;
    if (ordered()) {
        return;
    }
    const QList<const TimelineEvent*> waiting = m_timeline->eventsWithoutTime();
    if (waiting.isEmpty()) {
        return;
    }
    //: Before the events of a timeline without a time. %1: the tray; %2: how many. In
    //: Polish: %1 (%2) – przeciągnij na oś albo wpisz czas:
    m_trayText = tr("%1 (%2) – drag onto the axis or give a time:")
                     .arg(TimelineWords::trayName())
                     .arg(waiting.size());
    const QFontMetricsF metrics(m_smallFont);
    const double height = cards() ? m_cardHeight : TRAY_LABEL_HEIGHT;
    const double textWidth = std::ceil(metrics.horizontalAdvance(m_trayText));
    m_trayTextRect = QRectF(TRAY_PADDING, TRAY_PADDING, textWidth, height);
    double x = TRAY_PADDING + textWidth + TRAY_PADDING;
    double y = TRAY_PADDING;
    const double right = std::max(trayWidth, TRAY_CARD_WIDTH * 2.0) - TRAY_PADDING;
    for (const TimelineEvent* event : waiting) {
        const double width =
            cards() ? TRAY_CARD_WIDTH
                    : std::ceil(QFontMetricsF(m_font).horizontalAdvance(event->title)) +
                          LABEL_PADDING;
        if (x + width > right && x > TRAY_PADDING) {
            x = TRAY_PADDING;
            y += height + TRAY_PADDING;
        }
        m_tray.append(TimelineItem{
            .id = event->id, .lane = QString(), .rect = QRectF(x, y, width, height), .span = 0.0});
        x += width + TRAY_PADDING;
    }
    m_trayHeight = y + height + TRAY_PADDING;
}

// =============================================================================
// Where things are
// =============================================================================

double TimelineScene::xOfDay(double day) const {
    return m_axis ? ORIGIN + m_axis->x(day) : ORIGIN;
}

double TimelineScene::dayAt(double x) const {
    return m_axis ? m_axis->dayAt(x - ORIGIN) : static_cast<double>(m_timeline->dayOne());
}

int TimelineScene::slotAt(double x) const {
    if (m_step <= 0.0) {
        return 0;
    }
    const auto slot = static_cast<int>(std::lround((x - ORIGIN) / m_step));
    return std::clamp(slot, 0, std::max(0, static_cast<int>(m_onAxis.size()) - 1));
}

double TimelineScene::xOfSlot(int slot) const {
    return ORIGIN + (static_cast<double>(slot) * m_step);
}

double TimelineScene::pixelsPerDay() const {
    return m_axis ? m_axis->pixelsPerDay() : 0.0;
}

const TimelineItem* TimelineScene::itemAt(const QPointF& point) const {
    // The last drawn is on top
    for (const TimelineItem& item : std::views::reverse(m_items)) {
        if (item.rect.contains(point)) {
            return &item;
        }
    }
    return nullptr;
}

const TimelineItem* TimelineScene::trayItemAt(const QPointF& point) const {
    for (const TimelineItem& item : m_tray) {
        if (item.rect.contains(point)) {
            return &item;
        }
    }
    return nullptr;
}

const TimelineLane* TimelineScene::laneAt(double y) const {
    for (const TimelineLane& laneOf : m_lanes) {
        if (y >= laneOf.top && y < laneOf.top + laneOf.height) {
            return &laneOf;
        }
    }
    return nullptr;
}

const TimelineLane* TimelineScene::lane(const QString& key) const {
    for (const TimelineLane& laneOf : m_lanes) {
        if (laneOf.key == key) {
            return &laneOf;
        }
    }
    return nullptr;
}

const TimelineItem* TimelineScene::itemOf(const QString& id, const QString& lane) const {
    const TimelineItem* first = nullptr;
    for (const TimelineItem& item : m_items) {
        if (item.id == id) {
            if (item.lane == lane) {
                return &item;
            }
            if (first == nullptr) {
                first = &item;
            }
        }
    }
    if (first != nullptr) {
        return first;
    }
    for (const TimelineItem& item : m_tray) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

QList<const TimelineItem*> TimelineScene::itemsOf(const QString& id) const {
    QList<const TimelineItem*> found;
    for (const TimelineItem& item : m_items) {
        if (item.id == id) {
            found.append(&item);
        }
    }
    return found;
}

QColor TimelineScene::colorOf(const TimelineEvent& event) const {
    const QColor own = m_look.paletteColor(event.color);
    if (own.isValid()) {
        return own;
    }
    if (const TimelineThread* thread = m_timeline->thread(event.thread); thread != nullptr) {
        const QColor color = m_look.paletteColor(thread->color);
        if (color.isValid()) {
            return color;
        }
    }
    return m_look.none;
}

bool TimelineScene::rough(const TimelineEvent& event) {
    return event.time &&
           (event.time->approximate || event.time->precision != StoryTime::Precision::Day);
}

QString TimelineScene::whenOf(const TimelineEvent& event) const {
    return TimelineWords::when(*m_timeline, event, m_look);
}

QString TimelineScene::detailsOf(const TimelineEvent& event) const {
    QStringList parts;
    if (m_look.showCharacters && !event.characters.isEmpty()) {
        parts.append(m_index->namesOf(event.characters));
    }
    if (m_look.showPlace && !event.place.isEmpty()) {
        parts.append(m_index->nameOf(event.place));
    }
    return parts.join(QStringLiteral(" · "));
}

}  // namespace kalahari::timeline
