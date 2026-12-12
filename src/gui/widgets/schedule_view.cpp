// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view.cpp
/// @brief The chart of the schedule of a book

#include "kalahari/gui/widgets/schedule_view.h"

#include "kalahari/core/writing_goals.h"
#include "kalahari/core/writing_plan.h"
#include "kalahari/gui/plot_board.h"
#include "kalahari/gui/widgets/detail/schedule_view_internal.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QAccessible>
#include <QColor>
#include <QDate>
#include <QFontMetrics>
#include <QFrame>
#include <QList>
#include <QLocale>
#include <QRect>
#include <QScrollBar>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <utility>

namespace kalahari::gui {

using schedule_view::MIDDLE;
using schedule_view::PADDING;
using schedule_view::WEEK_DAYS;

namespace {

/// @brief The width of a day at each scale
constexpr int DAY_PIXELS_DAYS = 30;
constexpr int DAY_PIXELS_WEEKS = 10;
constexpr int DAY_PIXELS_MONTHS = 4;

/// @brief Days of the axis before the first and after the last day it shows
constexpr qint64 MARGIN_DAYS = 14;

/// @brief A forecast further than this from today is not on the axis
constexpr int FAR_DAYS = 3 * 366;

/// @brief The size the chart asks for: days of the scale of weeks, and rows
constexpr int HINT_DAYS = 60;
constexpr int HINT_ROWS = 12;

/// @brief Where showDate() puts its day: this share of the chart from its left, more at the
///        scale of days
constexpr double SHOWN_DAY_SHARE = 0.1;
constexpr double SHOWN_DAY_SHARE_DAYS = 0.2;

/// @brief How much of the background the muted text has
constexpr double MUTED_SHARE = 0.62;

/// @brief The room of a row besides its line of text
constexpr int ROW_ROOM = 14;

/// @brief A bar: the room above it in its row, the room of the row it leaves free and its least
///        height
constexpr int BAR_TOP = 5;
constexpr int BAR_ROOM = 16;
constexpr int MIN_BAR_HEIGHT = 6;

/// @brief The column of the titles: at least so many average characters and pixels wide
constexpr int TITLE_CHARACTERS = 30;
constexpr int MIN_TITLE_WIDTH = 200;

/// @brief The widest number the column of the words shows
constexpr int WIDEST_WORDS = 888888;

/// @brief The days of a month: a step of the scroll bar
constexpr int MONTH_DAYS = 30;

QDate mondayOf(const QDate& day)
{
    return day.addDays(1 - day.dayOfWeek());
}

/// @brief @p a over @p b in the share @p share of @p a
QColor blend(const QColor& a, const QColor& b, double share)
{
    const auto mix = [share](int from, int to) { return qRound(to + ((from - to) * share)); };
    return {mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue())};
}

}  // namespace

ScheduleView::ScheduleView(QWidget* parent)
    : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("scheduleView"));
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    //: In Polish: Harmonogram: teksty książki na osi czasu
    setAccessibleName(tr("Schedule: the texts of the book on a time axis"));
    refreshColors();
    updateLeftWidth();
    updateAxis();
}

QSize ScheduleView::sizeHint() const
{
    return {m_leftWidth + (HINT_DAYS * DAY_PIXELS_WEEKS),
            headerHeight() + (HINT_ROWS * rowHeight())};
}

// =============================================================================
// What it shows
// =============================================================================

void ScheduleView::setRows(const QList<ScheduleRow>& rows)
{
    if (rows == m_rows) {
        return;
    }
    const QString kept = m_current >= 0 && m_current < m_rows.size() ? m_rows[m_current].id
                                                                       : QString();
    const bool hadRow = m_current >= 0;
    m_rows = rows;
    int current = hadRow ? rowOf(kept) : -1;
    if (current < 0 && !m_rows.isEmpty()) {
        current = 0;
    }
    m_current = -1;
    updateAxis();
    setCurrentRow(current);
    viewport()->update();
}

void ScheduleView::setPlan(const core::WritingPlan& plan)
{
    if (m_drag.grip != Grip::None) {
        m_drag = {};
    }
    m_plan = plan;
    updateAxis();
    setAccessibleDescription(describe(m_current));
    viewport()->update();
}

void ScheduleView::setFacts(const ScheduleFacts& facts)
{
    m_facts = facts;
    updateAxis();
    setAccessibleDescription(describe(m_current));
    viewport()->update();
}

void ScheduleView::setScale(Scale scale)
{
    if (scale == m_scale) {
        return;
    }
    const int lanes = std::max(1, viewport()->width() - m_leftWidth);
    const QDate middle = dateAt(m_leftWidth + (lanes / 2));
    m_scale = scale;
    updateAxis();
    scrollToDay(middle, MIDDLE);
    viewport()->update();
}

void ScheduleView::setDaysOffShown(bool shown)
{
    m_daysOffShown = shown;
    viewport()->update();
}

void ScheduleView::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    if (readOnly) {
        m_drag = {};
    }
    setAccessibleDescription(describe(m_current));
    viewport()->update();
}

void ScheduleView::setCurrentRow(int row)
{
    const int clamped = m_rows.isEmpty() ? -1 : std::clamp(row, 0, static_cast<int>(m_rows.size()) - 1);
    if (clamped == m_current) {
        return;
    }
    m_current = clamped;
    if (m_current >= 0) {
        // Into sight
        const int top = m_current * rowHeight();
        const int body = std::max(0, viewport()->height() - headerHeight());
        QScrollBar* bar = verticalScrollBar();
        if (top < bar->value()) {
            bar->setValue(top);
        } else if (top + rowHeight() > bar->value() + body) {
            bar->setValue(top + rowHeight() - body);
        }
    }
    setAccessibleDescription(describe(m_current));
    if (hasFocus()) {
        QAccessibleEvent event(this, QAccessible::DescriptionChanged);
        QAccessible::updateAccessibility(&event);
    }
    viewport()->update();
    emit currentChanged(m_current);
}

QString ScheduleView::currentText() const
{
    if (m_current < 0 || m_current >= m_rows.size()
        || m_rows[m_current].kind != ScheduleRow::Kind::Text) {
        return {};
    }
    return m_rows[m_current].id;
}

int ScheduleView::rowOf(const QString& id) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].id == id) {
            return i;
        }
    }
    return -1;
}

void ScheduleView::showDate(const QDate& day)
{
    if (!day.isValid()) {
        return;
    }
    // A little before it, so that the days before it are in sight too
    const double share = m_scale == Scale::Days ? SHOWN_DAY_SHARE_DAYS : SHOWN_DAY_SHARE;
    scrollToDay(day, share);
}

void ScheduleView::scrollToDay(const QDate& day, double share)
{
    if (!day.isValid() || !m_first.isValid()) {
        return;
    }
    const int lanes = std::max(0, viewport()->width() - m_leftWidth);
    const int x = (static_cast<int>(m_first.daysTo(day)) * dayWidth()) - qRound(lanes * share);
    horizontalScrollBar()->setValue(x);
}

QDate ScheduleView::leftDay() const
{
    return m_first.isValid() ? dateAt(m_leftWidth) : QDate();
}

void ScheduleView::refreshColors()
{
    m_colors = StatsColors::current();
    const PlotColors plot = PlotColors::current();
    m_statusColors.clear();
    for (const char* status : {"draft", "revision", "final"}) {
        m_statusColors.insert(QString::fromLatin1(status), plot.ofStatus(QString::fromLatin1(status)));
    }
    m_muted = blend(m_colors.text, m_colors.background, MUTED_SHARE);
    viewport()->update();
}

// =============================================================================
// The geometry
// =============================================================================

int ScheduleView::dayWidth() const
{
    switch (m_scale) {
    case Scale::Days:
        return DAY_PIXELS_DAYS;
    case Scale::Weeks:
        return DAY_PIXELS_WEEKS;
    case Scale::Months:
        return DAY_PIXELS_MONTHS;
    }
    return DAY_PIXELS_WEEKS;
}

int ScheduleView::headerHeight() const
{
    return (3 * (fontMetrics().height() + 4)) + 2;
}

int ScheduleView::rowHeight() const
{
    return fontMetrics().height() + ROW_ROOM;
}

int ScheduleView::xOf(const QDate& day) const
{
    if (!day.isValid() || !m_first.isValid()) {
        return m_leftWidth;
    }
    return m_leftWidth + (static_cast<int>(m_first.daysTo(day)) * dayWidth()) - horizontalScrollBar()->value();
}

QDate ScheduleView::dateAt(int x) const
{
    if (!m_first.isValid()) {
        return {};
    }
    const int offset = x - m_leftWidth + horizontalScrollBar()->value();
    return m_first.addDays(static_cast<int>(std::floor(static_cast<double>(offset) / dayWidth())));
}

QRect ScheduleView::rowRect(int row) const
{
    return {0, headerHeight() + (row * rowHeight()) - verticalScrollBar()->value(),
            viewport()->width(), rowHeight()};
}

int ScheduleView::rowAt(int y) const
{
    if (y < headerHeight()) {
        return -1;
    }
    const int row = (y - headerHeight() + verticalScrollBar()->value()) / rowHeight();
    return row >= 0 && row < m_rows.size() ? row : -1;
}

QRect ScheduleView::barRect(int row, Bar bar) const
{
    if (row < 0 || row >= m_rows.size() || m_rows[row].kind != ScheduleRow::Kind::Text) {
        return {};
    }
    const core::TextPlan* plan = m_plan.find(m_rows[row].id);
    if (plan == nullptr) {
        return {};
    }
    const bool writing = bar == Bar::Writing;
    if (writing ? !plan->hasWriting() : !plan->hasRevision()) {
        return {};
    }
    const QDate& start = writing ? plan->start : plan->revisionStart;
    const QDate& end = writing ? plan->end : plan->revisionEnd;
    const QRect rect = rowRect(row);
    const int height = std::max(MIN_BAR_HEIGHT, rect.height() - BAR_ROOM);
    const int left = xOf(start);
    return {left, rect.top() + BAR_TOP, xOf(end.addDays(1)) - left, height};
}

void ScheduleView::updateLeftWidth()
{
    const QFontMetrics metrics = fontMetrics();
    m_columns.title =
        std::max(metrics.averageCharWidth() * TITLE_CHARACTERS, MIN_TITLE_WIDTH);
    int status = 0;
    for (const char* name : {"draft", "revision", "final"}) {
        status = std::max(status,
                          metrics.horizontalAdvance(PlotBoard::statusName(QString::fromLatin1(name))));
    }
    m_columns.status = status + (4 * PADDING);
    m_columns.words =
        metrics.horizontalAdvance(QStringLiteral("%1 / %1").arg(stats_painter::number(WIDEST_WORDS)))
        + (2 * PADDING);
    const QDate wide(2026, 12, 28);
    m_columns.plan =
        metrics.horizontalAdvance(dayText(wide) + QStringLiteral("–") + dayText(wide))
        + (2 * PADDING);
    m_leftWidth = m_columns.title + m_columns.status + m_columns.words + m_columns.plan;
}

void ScheduleView::updateAxis()
{
    if (m_drag.grip != Grip::None) {
        // The axis stays as it is under a bar being dragged
        updateScrollBars();
        return;
    }
    const QDate kept = leftDay();
    QDate low = m_facts.today.isValid() ? m_facts.today : QDate::currentDate();
    QDate high = low;
    const QDate today = low;
    const auto take = [&low, &high](const QDate& day) {
        if (day.isValid()) {
            low = std::min(low, day);
            high = std::max(high, day);
        }
    };
    take(m_plan.firstDay());
    take(m_plan.lastDay());
    take(m_facts.bookDeadline);
    if (m_facts.forecast.isValid() && std::abs(today.daysTo(m_facts.forecast)) <= FAR_DAYS) {
        take(m_facts.forecast);
    }
    for (const core::WritingDeadline& deadline : m_facts.deadlines) {
        take(deadline.date);
    }
    QDate first;
    QDate last;
    switch (m_scale) {
    case Scale::Days:
        first = mondayOf(low.addDays(-MARGIN_DAYS / 2));
        last = mondayOf(high.addDays(MARGIN_DAYS)).addDays(WEEK_DAYS - 1);
        break;
    case Scale::Weeks:
        first = mondayOf(low.addDays(-MARGIN_DAYS));
        last = mondayOf(high.addDays(2 * MARGIN_DAYS)).addDays(WEEK_DAYS - 1);
        break;
    case Scale::Months:
        first = QDate(low.year(), low.month(), 1).addMonths(-1);
        last = QDate(high.year(), high.month(), 1).addMonths(2).addDays(-1);
        break;
    }
    // The chart fills the window
    const int lanes = std::max(0, viewport()->width() - m_leftWidth);
    const int days = (lanes / dayWidth()) + 1;
    if (first.daysTo(last) + 1 < days) {
        last = first.addDays(days - 1);
    }
    m_first = first;
    m_last = last;
    updateScrollBars();
    if (!m_scrolledOnce && lanes > 0 && m_facts.today.isValid()) {
        m_scrolledOnce = true;
        showDate(today);
    } else if (kept.isValid()) {
        horizontalScrollBar()->setValue(static_cast<int>(m_first.daysTo(kept)) * dayWidth());
    }
}

void ScheduleView::updateScrollBars()
{
    const int lanes = std::max(0, viewport()->width() - m_leftWidth);
    const int total = m_first.isValid() ? static_cast<int>(m_first.daysTo(m_last) + 1) * dayWidth() : 0;
    QScrollBar* across = horizontalScrollBar();
    across->setRange(0, std::max(0, total - lanes));
    across->setPageStep(std::max(1, lanes));
    int step = dayWidth();
    if (m_scale == Scale::Weeks) {
        step *= WEEK_DAYS;
    } else if (m_scale == Scale::Months) {
        step *= MONTH_DAYS;
    }
    across->setSingleStep(step);
    const int body = std::max(0, viewport()->height() - headerHeight());
    QScrollBar* down = verticalScrollBar();
    down->setRange(0, std::max(0, (static_cast<int>(m_rows.size()) * rowHeight()) - body));
    down->setPageStep(std::max(1, body));
    down->setSingleStep(rowHeight());
}

// =============================================================================
// The plan of the texts
// =============================================================================

core::TextPlan ScheduleView::planOf(const QString& elementId) const
{
    if (const core::TextPlan* plan = m_plan.find(elementId)) {
        return *plan;
    }
    core::TextPlan plan;
    plan.elementId = elementId;
    return plan;
}

void ScheduleView::changePlan(const core::TextPlan& plan)
{
    if (m_readOnly || plan.elementId.isEmpty()) {
        return;
    }
    core::WritingPlan changed = m_plan;
    changed.set(plan);
    if (changed == m_plan) {
        return;
    }
    m_plan = changed;
    updateAxis();
    setAccessibleDescription(describe(m_current));
    viewport()->update();
    emit planEdited(m_plan);
}

std::pair<QDate, QDate> ScheduleView::spanOf(const QString& partId, bool wholeBook) const
{
    // The plans of the texts of the span, as a plan of their own: its first and last day
    core::WritingPlan span;
    for (const ScheduleRow& row : m_rows) {
        if (row.kind != ScheduleRow::Kind::Text || (!wholeBook && row.partId != partId)) {
            continue;
        }
        if (const core::TextPlan* plan = m_plan.find(row.id)) {
            span.set(*plan);
        }
    }
    return {span.firstDay(), span.lastDay()};
}

std::pair<int, int> ScheduleView::wordsAndTargetOf(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return {0, 0};
    }
    const ScheduleRow& shown = m_rows[row];
    if (shown.kind == ScheduleRow::Kind::Text) {
        const core::TextPlan* plan = m_plan.find(shown.id);
        return {shown.words, plan != nullptr ? plan->targetWords : 0};
    }
    if (shown.kind == ScheduleRow::Kind::Book) {
        return {shown.words, m_facts.bookTargetWords};
    }
    int target = 0;
    for (const ScheduleRow& text : m_rows) {
        if (text.kind == ScheduleRow::Kind::Text && text.partId == shown.id) {
            if (const core::TextPlan* plan = m_plan.find(text.id)) {
                target += plan->targetWords;
            }
        }
    }
    return {shown.words, target};
}

bool ScheduleView::isLate(int row, Bar bar) const
{
    if (row < 0 || row >= m_rows.size() || m_rows[row].kind != ScheduleRow::Kind::Text
        || !m_facts.today.isValid()) {
        return false;
    }
    const ScheduleRow& text = m_rows[row];
    const core::TextPlan* plan = m_plan.find(text.id);
    if (plan == nullptr || text.status == QLatin1String("final")) {
        return false;
    }
    if (bar == Bar::Writing) {
        // Written: in revision, or as long as planned
        return plan->hasWriting() && plan->end < m_facts.today
               && text.status == QLatin1String("draft")
               && (plan->targetWords <= 0 || text.words < plan->targetWords);
    }
    return plan->hasRevision() && plan->revisionEnd < m_facts.today;
}

QList<core::WritingDeadline> ScheduleView::deadlinesOf(int row) const
{
    QList<core::WritingDeadline> found;
    if (row < 0 || row >= m_rows.size()) {
        return found;
    }
    const ScheduleRow& shown = m_rows[row];
    for (const core::WritingDeadline& deadline : m_facts.deadlines) {
        if (!deadline.date.isValid()) {
            continue;
        }
        // The deadlines of the whole book, and of parts not shown, on the row of the book
        const bool ofBook = deadline.elementId.isEmpty() || rowOf(deadline.elementId) < 0;
        if (shown.kind == ScheduleRow::Kind::Book ? ofBook : deadline.elementId == shown.id) {
            found.append(deadline);
        }
    }
    return found;
}

// =============================================================================
// In words
// =============================================================================

QString ScheduleView::dayRange(const QDate& from, const QDate& to)
{
    return dayText(from) + QStringLiteral("–") + dayText(to, true);
}

QString ScheduleView::dayText(const QDate& day, bool withYear)
{
    if (!day.isValid()) {
        return QStringLiteral("–");
    }
    return QLocale().toString(day, withYear ? QStringLiteral("d MMM yyyy") : QStringLiteral("d MMM"));
}

QString ScheduleView::describe(int row) const
{
    if (row < 0 || row >= m_rows.size()) {
        return {};
    }
    const ScheduleRow& shown = m_rows[row];
    QStringList parts;
    switch (shown.kind) {
    case ScheduleRow::Kind::Book:
        parts = describeBook(row);
        break;
    case ScheduleRow::Kind::Part:
        parts = describePart(row);
        break;
    case ScheduleRow::Kind::Text:
        parts = describeText(row);
        break;
    }
    for (const core::WritingDeadline& deadline : deadlinesOf(row)) {
        //: %1: the name of a deadline, %2: its day. In Polish: termin „%1” %2
        parts << tr("deadline “%1” %2").arg(deadline.name, dayText(deadline.date, true));
    }
    //: %1: the title of a text, a part or the book, %2: what the schedule has of it. In
    //: Polish: %1: %2.
    return tr("%1: %2.").arg(shown.title, parts.join(QStringLiteral(", ")));
}

QString ScheduleView::wordsTextOf(int row) const
{
    const auto [words, target] = wordsAndTargetOf(row);
    return target > 0
               //: %1: words written, %2: the words planned. In Polish: %1 z %2
               ? tr("%1 of %2").arg(stats_painter::number(words), stats_painter::words(target))
               : stats_painter::words(words);
}

QStringList ScheduleView::describeBook(int row) const
{
    QStringList parts{wordsTextOf(row)};
    if (m_facts.bookDeadline.isValid()) {
        //: In Polish: termin %1
        parts << tr("deadline %1").arg(dayText(m_facts.bookDeadline, true));
    }
    if (m_facts.forecast.isValid()) {
        //: In Polish: w obecnym tempie koniec około %1
        parts << tr("at the present pace done about %1").arg(dayText(m_facts.forecast, true));
    }
    if (const auto [first, last] = spanOf(QString(), true); first.isValid()) {
        //: In Polish: plan %1
        parts << tr("planned %1").arg(dayRange(first, last));
    }
    return parts;
}

QStringList ScheduleView::describePart(int row) const
{
    const ScheduleRow& part = m_rows[row];
    int texts = 0;
    for (const ScheduleRow& text : m_rows) {
        if (text.kind == ScheduleRow::Kind::Text && text.partId == part.id) {
            ++texts;
        }
    }
    QStringList parts{PlotBoard::textsText(texts), wordsTextOf(row)};
    if (const auto [first, last] = spanOf(part.id, false); first.isValid()) {
        parts << tr("planned %1").arg(dayRange(first, last));
    }
    return parts;
}

QStringList ScheduleView::describeText(int row) const
{
    const ScheduleRow& text = m_rows[row];
    const core::TextPlan plan = planOf(text.id);
    QStringList parts;
    if (!plan.hasWriting() && !plan.hasRevision()) {
        parts << wordsTextOf(row);
        parts << (m_readOnly
                      //: In Polish: bez planu
                      ? tr("no plan")
                      //: In Polish: bez planu; Enter albo przeciągnięcie w wierszu tworzy plan
                      : tr("no plan; Enter or a drag in its row plans it"));
    } else {
        parts << describePlan(row, plan);
    }
    if (const int days = writtenDaysOf(text.id); days > 0) {
        //: In Polish: pisany %n dzień / dni
        parts << tr("written on %n days", nullptr, days);
    }
    return parts;
}

QStringList ScheduleView::describePlan(int row, const core::TextPlan& plan) const
{
    QStringList parts;
    if (plan.hasWriting()) {
        const int days = core::writingDaysBetween(m_facts.rules, plan.start, plan.end);
        //: %1: the days. In Polish: pisanie %1 (%n dzień pisania / dni pisania)
        parts << tr("writing %1 (%n writing days)", nullptr, days)
                     .arg(dayRange(plan.start, plan.end));
    }
    parts << wordsTextOf(row);
    if (const QString state = writingState(row, plan); !state.isEmpty()) {
        parts << state;
    }
    if (plan.hasRevision()) {
        const int days =
            core::writingDaysBetween(m_facts.rules, plan.revisionStart, plan.revisionEnd);
        //: %1: the days. In Polish: poprawki %1 (%n dzień pisania / dni pisania)
        const QString revision = tr("revisions %1 (%n writing days)", nullptr, days)
                                     .arg(dayRange(plan.revisionStart, plan.revisionEnd));
        //: In Polish: %1, po terminie
        parts << (isLate(row, Bar::Revision) ? tr("%1, late").arg(revision) : revision);
    }
    return parts;
}

QString ScheduleView::writingState(int row, const core::TextPlan& plan) const
{
    const ScheduleRow& text = m_rows[row];
    const auto [words, target] = wordsAndTargetOf(row);
    if (text.status == QLatin1String("final")) {
        //: The state of a text. In Polish: gotowy
        return tr("final");
    }
    if (isLate(row, Bar::Writing)) {
        return target > words
                   //: In Polish: po terminie, brakuje %1
                   ? tr("late, %1 missing").arg(stats_painter::words(target - words))
                   //: In Polish: po terminie
                   : tr("late");
    }
    const bool planned = plan.hasWriting() && m_facts.today.isValid();
    if (planned && plan.start > m_facts.today) {
        //: In Polish: zaczyna się za %n dzień / dni
        return tr("starts in %n days", nullptr,
                  static_cast<int>(m_facts.today.daysTo(plan.start)));
    }
    if (planned && plan.end >= m_facts.today && target > words &&
        text.status == QLatin1String("draft")) {
        const int left = target - words;
        const int days = core::writingDaysBetween(m_facts.rules, m_facts.today, plan.end);
        //: %1: the words left, %2: the words of a writing day. In Polish: zostało %1,
        //: %2 na dzień pisania
        return tr("%1 left, %2 a writing day")
            .arg(stats_painter::words(left),
                 stats_painter::words(core::wordsPerWritingDay(left, days)));
    }
    return {};
}

int ScheduleView::writtenDaysOf(const QString& id) const
{
    int days = 0;
    const auto found = m_facts.written.constFind(id);
    if (found != m_facts.written.constEnd()) {
        for (const int words : *found) {
            if (words > 0) {
                ++days;
            }
        }
    }
    return days;
}

}  // namespace kalahari::gui
