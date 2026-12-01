// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view.cpp
/// @brief The chart of the schedule of a book

#include "kalahari/gui/widgets/schedule_view.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/writing_goals.h"
#include "kalahari/core/writing_plan.h"
#include "kalahari/gui/plot_board.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QAccessible>
#include <QApplication>
#include <QEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief The width of a day at each scale
constexpr int DAY_PIXELS_DAYS = 30;
constexpr int DAY_PIXELS_WEEKS = 10;
constexpr int DAY_PIXELS_MONTHS = 4;

/// @brief The part of the right edge of a bar that changes its end
constexpr int GRIP_PIXELS = 5;

/// @brief The indent of a text in a part, after the icon
constexpr int INDENT = 18;

/// @brief The space around the texts of a cell
constexpr int PADDING = 6;

/// @brief The size of the icons of the rows
constexpr int ICON_SIZE = 16;

/// @brief Days of the axis before the first and after the last day it shows
constexpr int MARGIN_DAYS = 14;

/// @brief A forecast further than this from today is not on the axis
constexpr int FAR_DAYS = 3 * 366;

/// @brief The words a day that make the tallest mark of a day of writing, and its height
constexpr int TALL_TICK_WORDS = 1000;
constexpr int TALL_TICK = 6;

/// @brief The room a month's name keeps from the start of the next month
constexpr int MONTH_NAME_ROOM = 8;

/// @brief The size the chart asks for: days of the scale of weeks, and rows
constexpr int HINT_DAYS = 60;
constexpr int HINT_ROWS = 12;

/// @brief Where a new scale keeps the day that was in the middle: in the middle
constexpr double MIDDLE = 0.5;

/// @brief Where showDate() puts its day: this share of the chart from its left, more at the
///        scale of days
constexpr double SHOWN_DAY_SHARE = 0.1;
constexpr double SHOWN_DAY_SHARE_DAYS = 0.2;

/// @brief How much of the background the muted text has
constexpr double MUTED_SHARE = 0.62;

/// @brief The room of a row besides its line of text
constexpr int ROW_ROOM = 14;

/// @brief A bar: the room above it in its row, the room of the row it leaves free, its least
///        height and the radius of its corners
constexpr int BAR_TOP = 5;
constexpr int BAR_ROOM = 16;
constexpr int MIN_BAR_HEIGHT = 6;
constexpr double BAR_RADIUS = 3.0;

/// @brief The column of the titles: at least so many average characters and pixels wide
constexpr int TITLE_CHARACTERS = 30;
constexpr int MIN_TITLE_WIDTH = 200;

/// @brief The widest number the column of the words shows
constexpr int WIDEST_WORDS = 888888;

/// @brief The days of a week, and of a month for a step of the scroll bar
constexpr int WEEK_DAYS = 7;
constexpr int MONTH_DAYS = 30;

/// @brief The selected row: its shade with the keys in the chart, and without them
constexpr float SELECTION_ALPHA_FOCUSED = 0.28F;
constexpr float SELECTION_ALPHA = 0.14F;

/// @brief The shade of the days off, and of a bar of revisions under its stripes
constexpr float DAY_OFF_ALPHA = 0.45F;
constexpr float REVISION_ALPHA = 0.25F;

/// @brief Lines of one pixel lie on the pixels: shapes drawn half a pixel inside their rect
constexpr double HALF_PIXEL = 0.5;

/// @brief The mark of a deadline over the axis: its band, and the arrow at each of its ends
constexpr int MARK_BAND = 6;
constexpr int MARK_ARROW_HALF_WIDTH = 5;
constexpr int MARK_ARROW_TIP = 11;

/// @brief The small text of the chart, against the font of the program
constexpr double SMALL_TEXT = 0.9;

/// @brief Room for a line of text drawn from its start, wider than any
constexpr int TEXT_ROOM = 2000;

/// @brief The width of the lines that stand out: of a late bar, of today, a deadline and the
///        forecast
constexpr double STRONG_LINE = 2.0;

/// @brief The columns on the left
enum Column { TitleColumn, StatusColumn, WordsColumn, PlanColumn };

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

QDate earlierOf(const QDate& a, const QDate& b)
{
    return !a.isValid() ? b : (!b.isValid() ? a : std::min(a, b));
}

QDate laterOf(const QDate& a, const QDate& b)
{
    return !a.isValid() ? b : (!b.isValid() ? a : std::max(a, b));
}

/// @brief A small rotated square: a deadline
void drawDiamond(QPainter& painter, const QPointF& center, double size, const QColor& fill,
                 const QColor& edge)
{
    const double half = size / 2.0;
    QPainterPath path;
    path.moveTo(center.x(), center.y() - half);
    path.lineTo(center.x() + half, center.y());
    path.lineTo(center.x(), center.y() + half);
    path.lineTo(center.x() - half, center.y());
    path.closeSubpath();
    painter.setPen(QPen(edge, 1.0));
    painter.setBrush(fill);
    painter.drawPath(path);
}

/// @brief The share of the words of @p text written of those @p plan wants; of a final text
///        without a target all of them
double writtenShare(const ScheduleRow& text, const core::TextPlan& plan)
{
    if (plan.targetWords > 0) {
        return std::clamp(static_cast<double>(text.words) / plan.targetWords, 0.0, 1.0);
    }
    return text.status == QLatin1String("final") ? 1.0 : 0.0;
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
    m_columns[TitleColumn] =
        std::max(metrics.averageCharWidth() * TITLE_CHARACTERS, MIN_TITLE_WIDTH);
    int status = 0;
    for (const char* name : {"draft", "revision", "final"}) {
        status = std::max(status,
                          metrics.horizontalAdvance(PlotBoard::statusName(QString::fromLatin1(name))));
    }
    m_columns[StatusColumn] = status + (4 * PADDING);
    m_columns[WordsColumn] =
        metrics.horizontalAdvance(QStringLiteral("%1 / %1").arg(stats_painter::number(WIDEST_WORDS)))
        + (2 * PADDING);
    const QDate wide(2026, 12, 28);
    m_columns[PlanColumn] =
        metrics.horizontalAdvance(dayText(wide) + QStringLiteral("–") + dayText(wide))
        + (2 * PADDING);
    int width = 0;
    for (const int column : m_columns) {
        width += column;
    }
    m_leftWidth = width;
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

void ScheduleView::applyDrag(const QDate& day)
{
    if (m_drag.grip == Grip::None || !day.isValid() || m_drag.row < 0
        || m_drag.row >= m_rows.size()) {
        return;
    }
    const int delta = static_cast<int>(m_drag.pressDay.daysTo(day));
    const core::TextPlan& before = m_drag.before;
    core::TextPlan plan = before;
    const bool writing = m_drag.bar == Bar::Writing;
    switch (m_drag.grip) {
    case Grip::Move:
        if (writing) {
            plan.start = before.start.addDays(delta);
            plan.end = before.end.addDays(delta);
        } else {
            plan.revisionStart = before.revisionStart.addDays(delta);
            plan.revisionEnd = before.revisionEnd.addDays(delta);
        }
        break;
    case Grip::End:
        if (writing) {
            plan.end = std::max(before.start, before.end.addDays(delta));
        } else {
            plan.revisionEnd = std::max(before.revisionStart, before.revisionEnd.addDays(delta));
        }
        break;
    case Grip::Create: {
        const QDate from = std::min(m_drag.pressDay, day);
        const QDate to = std::max(m_drag.pressDay, day);
        if (writing) {
            plan.start = from;
            plan.end = to;
        } else {
            plan.revisionStart = from;
            plan.revisionEnd = to;
        }
        break;
    }
    case Grip::None:
        break;
    }
    m_plan.set(plan);
    viewport()->update();
}

std::pair<QDate, QDate> ScheduleView::spanOf(const QString& partId, bool wholeBook) const
{
    QDate first;
    QDate last;
    for (const ScheduleRow& row : m_rows) {
        if (row.kind != ScheduleRow::Kind::Text || (!wholeBook && row.partId != partId)) {
            continue;
        }
        if (const core::TextPlan* plan = m_plan.find(row.id)) {
            first = earlierOf(first, plan->firstDay());
            last = laterOf(last, plan->lastDay());
        }
    }
    return {first, last};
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

// =============================================================================
// Painting
// =============================================================================

void ScheduleView::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(viewport());
    const QRect all = viewport()->rect();
    painter.fillRect(all, m_colors.background);
    const QRect body(0, headerHeight(), all.width(), std::max(0, all.height() - headerHeight()));
    const QRect lanes(m_leftWidth, body.top(), std::max(0, all.width() - m_leftWidth),
                      body.height());
    const int firstRow = std::max(0, verticalScrollBar()->value() / rowHeight());
    const int endRow = visibleRowsEnd(firstRow, body);

    // The rows: the chosen one, the lanes with their bars
    painter.save();
    painter.setClipRect(body);
    if (m_current >= firstRow && m_current < endRow) {
        painter.fillRect(rowRect(m_current), selectionColor());
    }
    painter.setClipRect(lanes);
    paintDaysOff(painter, lanes);
    for (int row = firstRow; row < endRow; ++row) {
        const QRect rect = rowRect(row);
        paintLane(painter, row);
        painter.setPen(QPen(m_colors.grid, 1.0));
        painter.drawLine(QPoint(rect.left(), rect.bottom()), QPoint(rect.right(), rect.bottom()));
    }
    paintLines(painter, lanes);
    paintLeftColumn(painter, firstRow, endRow, body);
    painter.restore();

    paintHeader(painter);
    painter.setPen(QPen(m_colors.frame, 1.0));
    painter.drawLine(QPoint(m_leftWidth, 0), QPoint(m_leftWidth, all.bottom()));
    painter.drawLine(QPoint(0, body.top() - 1), QPoint(all.right(), body.top() - 1));
    paintFocusFrame(painter, body);
}

int ScheduleView::visibleRowsEnd(int firstRow, const QRect& body) const
{
    int row = firstRow;
    while (row < m_rows.size() && rowRect(row).top() <= body.bottom()) {
        ++row;
    }
    return row;
}

QColor ScheduleView::selectionColor() const
{
    QColor selection = palette().color(QPalette::Highlight);
    selection.setAlphaF(hasFocus() ? SELECTION_ALPHA_FOCUSED : SELECTION_ALPHA);
    return selection;
}

void ScheduleView::paintLeftColumn(QPainter& painter, int firstRow, int endRow,
                                   const QRect& body) const
{
    // The list on the left over the chart
    painter.setClipRect(QRect(0, body.top(), m_leftWidth, body.height()));
    painter.fillRect(QRect(0, body.top(), m_leftWidth, body.height()), m_colors.background);
    for (int row = firstRow; row < endRow; ++row) {
        const QRect rect = rowRect(row);
        if (row == m_current) {
            painter.fillRect(QRect(0, rect.top(), m_leftWidth, rect.height()), selectionColor());
        }
        paintLeft(painter, row);
        painter.setPen(QPen(m_colors.grid, 1.0));
        painter.drawLine(QPoint(0, rect.bottom()), QPoint(m_leftWidth, rect.bottom()));
    }
}

void ScheduleView::paintFocusFrame(QPainter& painter, const QRect& body) const
{
    // The chosen row has the focus
    if (!hasFocus() || m_current < 0) {
        return;
    }
    const QRect rect = rowRect(m_current).adjusted(0, 0, -1, -1);
    if (rect.bottom() < body.top()) {
        return;
    }
    painter.setClipRect(body);
    painter.setPen(QPen(palette().color(QPalette::Highlight), 1.0, Qt::DotLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect);
}

void ScheduleView::paintDaysOff(QPainter& painter, const QRect& body) const
{
    if (!m_daysOffShown || m_scale == Scale::Months || !m_first.isValid()) {
        return;
    }
    QColor shade = m_colors.grid;
    shade.setAlphaF(DAY_OFF_ALPHA);
    const QDate from = dateAt(body.left());
    const QDate to = dateAt(body.right());
    for (QDate day = from; day <= to; day = day.addDays(1)) {
        if (!m_facts.rules.isWritingDay(day)) {
            painter.fillRect(QRect(xOf(day), body.top(), dayWidth(), body.height()), shade);
        }
    }
    // The first days of the months
    painter.setPen(QPen(m_colors.grid, 1.0));
    for (QDate day = QDate(from.year(), from.month(), 1); day <= to; day = day.addMonths(1)) {
        if (day >= from) {
            painter.drawLine(QPoint(xOf(day), body.top()), QPoint(xOf(day), body.bottom()));
        }
    }
}

void ScheduleView::paintLeft(QPainter& painter, int row) const
{
    const ScheduleRow& shown = m_rows[row];
    const QRect rect = rowRect(row);
    paintTitle(painter, shown, rect);
    int x = m_columns[TitleColumn];
    // The state of a text
    if (shown.kind == ScheduleRow::Kind::Text && !shown.status.isEmpty()) {
        paintStatus(painter, shown.status, rect, x);
    }
    x += m_columns[StatusColumn];

    // The words and the plan
    const auto [words, target] = wordsAndTargetOf(row);
    QString wordsText = stats_painter::number(words);
    if (target > 0) {
        wordsText += QStringLiteral(" / ") + stats_painter::number(target);
    }
    painter.setPen(m_colors.text);
    painter.drawText(QRect(x, rect.top(), m_columns[WordsColumn] - PADDING, rect.height()),
                     Qt::AlignVCenter | Qt::AlignRight, wordsText);
    x += m_columns[WordsColumn];
    const auto [first, last] = plannedSpanOf(shown);
    const QString planText = first.isValid() && last.isValid()
                                 ? dayText(first) + QStringLiteral("–") + dayText(last)
                                 : QStringLiteral("–");
    painter.setPen(first.isValid() ? m_colors.text : m_muted);
    painter.drawText(QRect(x, rect.top(), m_columns[PlanColumn] - PADDING, rect.height()),
                     Qt::AlignVCenter | Qt::AlignRight, planText);
}

void ScheduleView::paintTitle(QPainter& painter, const ScheduleRow& shown,
                              const QRect& rect) const
{
    int x = PADDING;
    if (shown.kind == ScheduleRow::Kind::Text && !shown.partId.isEmpty()) {
        x += INDENT;
    }
    // The icon and the title
    if (!shown.iconId.isEmpty()) {
        const QIcon icon = core::ArtProvider::getInstance().getIcon(shown.iconId);
        icon.paint(&painter, QRect(x, rect.center().y() - (ICON_SIZE / 2), ICON_SIZE, ICON_SIZE));
    }
    x += ICON_SIZE + PADDING;
    QFont font = painter.font();
    font.setBold(shown.kind == ScheduleRow::Kind::Part);
    painter.setFont(font);
    painter.setPen(shown.kind == ScheduleRow::Kind::Book ? m_muted : m_colors.text);
    const int titleWidth = m_columns[TitleColumn] - x - PADDING;
    painter.drawText(QRect(x, rect.top(), titleWidth, rect.height()),
                     Qt::AlignVCenter | Qt::AlignLeft,
                     QFontMetrics(font).elidedText(shown.title, Qt::ElideRight, titleWidth));
    font.setBold(false);
    painter.setFont(font);
}

void ScheduleView::paintStatus(QPainter& painter, const QString& status, const QRect& rect,
                               int x) const
{
    const QFontMetrics metrics = fontMetrics();
    const QColor color = m_statusColors.value(status, m_muted);
    const QString name = PlotBoard::statusName(status);
    const int width = metrics.horizontalAdvance(name) + (2 * PADDING);
    const QRect chip(x + (PADDING / 2), rect.center().y() - (metrics.height() / 2) - 1, width,
                     metrics.height() + 2);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1.0));
    painter.setBrush(Qt::NoBrush);
    const double radius = chip.height() * MIDDLE;
    painter.drawRoundedRect(
        QRectF(chip).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL), radius, radius);
    painter.drawText(chip, Qt::AlignCenter, name);
    painter.restore();
}

std::pair<QDate, QDate> ScheduleView::plannedSpanOf(const ScheduleRow& shown) const
{
    if (shown.kind != ScheduleRow::Kind::Text) {
        return spanOf(shown.id, shown.kind == ScheduleRow::Kind::Book);
    }
    const core::TextPlan plan = planOf(shown.id);
    if (plan.hasWriting()) {
        return {plan.start, plan.end};
    }
    return {plan.revisionStart, plan.revisionEnd};
}

void ScheduleView::paintLane(QPainter& painter, int row) const
{
    const ScheduleRow& shown = m_rows[row];
    const QRect rect = rowRect(row);
    if (shown.kind != ScheduleRow::Kind::Text) {
        // The span of the plans of its texts: a thin bar with points at its ends
        const auto [first, last] = spanOf(shown.id, shown.kind == ScheduleRow::Kind::Book);
        if (first.isValid() && last.isValid()) {
            const int left = xOf(first);
            const int right = xOf(last.addDays(1));
            const int top = rect.center().y() - 3;
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(m_colors.frame);
            painter.drawRect(QRect(left, top, right - left, MARK_BAND));
            for (const int x : {left, right}) {
                QPainterPath point;
                point.moveTo(x - MARK_ARROW_HALF_WIDTH, top + MARK_BAND);
                point.lineTo(x + MARK_ARROW_HALF_WIDTH, top + MARK_BAND);
                point.lineTo(x, top + MARK_ARROW_TIP);
                point.closeSubpath();
                painter.drawPath(point);
            }
            painter.restore();
        }
    } else {
        paintTextBars(painter, row);
    }
    paintDeadlines(painter, row);
}

void ScheduleView::paintTextBars(QPainter& painter, int row) const
{
    const core::TextPlan plan = planOf(m_rows[row].id);
    QFont small = painter.font();
    small.setPointSizeF(small.pointSizeF() * SMALL_TEXT);
    painter.save();
    painter.setFont(small);
    if (!plan.hasWriting() && !plan.hasRevision()) {
        paintNoPlan(painter, row);
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const int afterWriting = paintWritingBar(painter, row, plan);
    const int afterRevision = paintRevisionBar(painter, row);
    // The words after the bars
    if (const int labelLeft = std::max(afterWriting, afterRevision); labelLeft > 0) {
        paintBarLabel(painter, row, labelLeft, small, barLabel(row, plan));
    }
    paintWrittenDays(painter, row);
    painter.restore();
}

void ScheduleView::paintNoPlan(QPainter& painter, int row) const
{
    QFont italic = painter.font();
    italic.setItalic(true);
    painter.setFont(italic);
    painter.setPen(m_muted);
    QString hint = tr("no plan");
    if (!m_readOnly) {
        //: In Polish: bez planu – przeciągnij w wierszu albo naciśnij Enter
        hint = tr("no plan – drag in the row or press Enter");
    }
    const QRect rect = rowRect(row);
    painter.drawText(QRect(m_leftWidth + (2 * PADDING), rect.top(), TEXT_ROOM, rect.height()),
                     Qt::AlignVCenter | Qt::AlignLeft, hint);
}

int ScheduleView::paintWritingBar(QPainter& painter, int row, const core::TextPlan& plan) const
{
    // Writing: the bar with the share of its words written
    const QRect writing = barRect(row, Bar::Writing);
    if (writing.isEmpty()) {
        return 0;
    }
    const ScheduleRow& text = m_rows[row];
    const bool final = text.status == QLatin1String("final");
    const bool late = isLate(row, Bar::Writing);
    QColor edge = final ? m_colors.done : m_colors.line;
    if (late) {
        edge = m_colors.planLate;
    }
    const QRectF bar = QRectF(writing).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL);
    painter.setPen(QPen(edge, late ? STRONG_LINE : 1.0));
    painter.setBrush(m_colors.planBar);
    painter.drawRoundedRect(bar, BAR_RADIUS, BAR_RADIUS);
    if (const double share = writtenShare(text, plan); share > 0.0) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(final ? m_colors.done : m_colors.line);
        painter.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * share, bar.height()),
                                BAR_RADIUS, BAR_RADIUS);
    }
    return writing.right() + PADDING;
}

int ScheduleView::paintRevisionBar(QPainter& painter, int row) const
{
    // Revisions: a hatched bar
    const QRect revision = barRect(row, Bar::Revision);
    if (revision.isEmpty()) {
        return 0;
    }
    const bool late = isLate(row, Bar::Revision);
    const QRectF bar = QRectF(revision).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL);
    QColor under = m_colors.planRevision;
    under.setAlphaF(REVISION_ALPHA);
    painter.setPen(Qt::NoPen);
    painter.setBrush(under);
    painter.drawRoundedRect(bar, BAR_RADIUS, BAR_RADIUS);
    painter.setBrush(QBrush(m_colors.planRevision, Qt::BDiagPattern));
    painter.drawRoundedRect(bar, BAR_RADIUS, BAR_RADIUS);
    painter.setPen(
        QPen(late ? m_colors.planLate : m_colors.planRevision, late ? STRONG_LINE : 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(bar, BAR_RADIUS, BAR_RADIUS);
    return revision.right() + PADDING;
}

QString ScheduleView::barLabel(int row, const core::TextPlan& plan) const
{
    const ScheduleRow& text = m_rows[row];
    const bool late = isLate(row, Bar::Writing);
    if (late && plan.targetWords > text.words) {
        //: After the bar of a text past its end. In Polish: po terminie, brakuje %1
        return tr("late, %1 missing").arg(stats_painter::number(plan.targetWords - text.words));
    }
    if (late || isLate(row, Bar::Revision)) {
        return tr("late");
    }
    if (m_scale == Scale::Months) {
        return {};
    }
    return plan.targetWords > 0
               ? QStringLiteral("%1 / %2").arg(stats_painter::number(text.words),
                                               stats_painter::number(plan.targetWords))
               : stats_painter::words(text.words);
}

void ScheduleView::paintBarLabel(QPainter& painter, int row, int left, const QFont& small,
                                 const QString& label) const
{
    if (label.isEmpty()) {
        return;
    }
    const bool late = isLate(row, Bar::Writing) || isLate(row, Bar::Revision);
    QFont labelFont = small;
    labelFont.setBold(late);
    painter.setFont(labelFont);
    painter.setPen(late ? m_colors.planLate : m_muted);
    const QFontMetrics smallMetrics(small);
    painter.drawText(QRect(left, rowRect(row).top() + 3, TEXT_ROOM, smallMetrics.height() + 2),
                     Qt::AlignVCenter | Qt::AlignLeft, label);
}

void ScheduleView::paintWrittenDays(QPainter& painter, int row) const
{
    // The days it was written on: marks under the bars, taller for more words
    const auto found = m_facts.written.constFind(m_rows[row].id);
    if (found == m_facts.written.constEnd() || !m_first.isValid()) {
        return;
    }
    const QRect rect = rowRect(row);
    const int width = std::clamp(dayWidth() - 1, 2, 4);
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_colors.done);
    for (auto it = found->constBegin(); it != found->constEnd(); ++it) {
        if (it.value() > 0 && it.key() >= m_first && it.key() <= m_last) {
            const int height = std::clamp(2 + (it.value() * 4 / TALL_TICK_WORDS), 2, TALL_TICK);
            const int x = xOf(it.key()) + std::max(0, (dayWidth() / 2) - (width / 2));
            painter.drawRect(QRect(x, rect.bottom() - 1 - height, width, height));
        }
    }
}

void ScheduleView::paintDeadlines(QPainter& painter, int row) const
{
    const QList<core::WritingDeadline> deadlines = deadlinesOf(row);
    if (deadlines.isEmpty()) {
        return;
    }
    const QRect rect = rowRect(row);
    QFont small = painter.font();
    small.setPointSizeF(small.pointSizeF() * SMALL_TEXT);
    painter.save();
    painter.setFont(small);
    painter.setRenderHint(QPainter::Antialiasing);
    const double size = std::min(12.0, rect.height() - 14.0);
    for (const core::WritingDeadline& deadline : deadlines) {
        const QPointF center(xOf(deadline.date) + (dayWidth() / 2.0), rect.center().y());
        drawDiamond(painter, center, size, m_colors.goal, m_colors.background);
        painter.setPen(m_colors.text);
        painter.drawText(
            QRect(static_cast<int>(center.x() + size), rect.top(), TEXT_ROOM, rect.height()),
                         Qt::AlignVCenter | Qt::AlignLeft,
                         QStringLiteral("%1 – %2").arg(deadline.name, dayText(deadline.date)));
    }
    painter.restore();
}

void ScheduleView::paintLines(QPainter& painter, const QRect& body) const
{
    const int bottom = std::min(body.bottom(), headerHeight() + (static_cast<int>(m_rows.size()) * rowHeight())
                                                   - verticalScrollBar()->value());
    const auto line = [&](const QDate& day, bool atEnd, const QPen& pen) {
        if (!day.isValid() || day < m_first || day > m_last) {
            return;
        }
        const int x = atEnd ? xOf(day.addDays(1)) : xOf(day);
        painter.setPen(pen);
        painter.drawLine(QPoint(x, body.top()), QPoint(x, bottom));
    };
    line(m_facts.forecast, true, QPen(m_muted, STRONG_LINE, Qt::DotLine));
    line(m_facts.bookDeadline, true, QPen(m_colors.goal, STRONG_LINE, Qt::DashLine));
    line(m_facts.today, false, QPen(m_colors.planToday, STRONG_LINE));
}

void ScheduleView::paintHeader(QPainter& painter) const
{
    const int line = fontMetrics().height() + 4;
    const QRect header(0, 0, viewport()->width(), headerHeight());
    painter.fillRect(header, m_colors.background);
    painter.save();
    const QRect scale(m_leftWidth, 0, std::max(0, header.width() - m_leftWidth), header.height());
    painter.setClipRect(scale);
    if (m_first.isValid()) {
        const QDate from = dateAt(scale.left());
        const QDate to = dateAt(scale.right());
        paintMonths(painter, from, to, scale.left(), line);
        painter.setFont(font());
        paintDays(painter, from, to, line);
        paintDayLabels(painter, line);
    }
    painter.restore();
    paintCaptions(painter, header.bottom() - line, line);
}

void ScheduleView::paintMonths(QPainter& painter, const QDate& from, const QDate& to, int left,
                               int line) const
{
    // The months, with the year in January and at the left
    const QLocale locale;
    QFont bold = painter.font();
    bold.setBold(true);
    const QFontMetrics boldMetrics(bold);
    for (QDate month(from.year(), from.month(), 1); month <= to; month = month.addMonths(1)) {
        painter.setPen(QPen(m_colors.grid, 1.0));
        painter.drawLine(QPoint(xOf(month), 2), QPoint(xOf(month), 2 * line));
        // Up to the next month: the month at the left may have only a few days in sight
        const int x = std::max(xOf(month), left);
        const int room = xOf(month.addMonths(1)) - x - MONTH_NAME_ROOM;
        if (room < boldMetrics.averageCharWidth() * 3) {
            continue;
        }
        QString name = locale.standaloneMonthName(month.month());
        if (month.month() == 1 || month <= from) {
            name += QLatin1Char(' ') + QString::number(month.year());
        }
        painter.setFont(bold);
        painter.setPen(m_colors.text);
        painter.drawText(QRect(x + 4, 2, room, line), Qt::AlignVCenter | Qt::AlignLeft,
                         boldMetrics.elidedText(name, Qt::ElideRight, room));
    }
}

void ScheduleView::paintDays(QPainter& painter, const QDate& from, const QDate& to,
                             int line) const
{
    // The days, the weeks
    for (QDate day = from; day <= to; day = day.addDays(1)) {
        const int x = xOf(day);
        if (m_scale == Scale::Days) {
            painter.setPen(m_facts.rules.isWritingDay(day) ? m_colors.text : m_muted);
            painter.drawText(QRect(x, line + 2, dayWidth(), line), Qt::AlignCenter,
                             QString::number(day.day()));
        } else if (day.dayOfWeek() == Qt::Monday) {
            painter.setPen(QPen(m_colors.grid, 1.0));
            painter.drawLine(QPoint(x, line + 4), QPoint(x, 2 * line));
            if (m_scale == Scale::Weeks) {
                painter.setPen(m_muted);
                painter.drawText(QRect(x + 3, line + 2, WEEK_DAYS * dayWidth(), line),
                                 Qt::AlignVCenter | Qt::AlignLeft, QString::number(day.day()));
            }
        }
    }
}

void ScheduleView::paintDayLabels(QPainter& painter, int line) const
{
    // Today, the deadline and the forecast, as labels over their lines
    struct Label {
        QDate day;
        bool atEnd;
        QColor color;
        QString text;
    };
    const QList<Label> labels{
        //: Over the line of the forecast of the end of the book. In Polish: prognoza
        {.day = m_facts.forecast, .atEnd = true, .color = m_muted, .text = tr("forecast")},
        //: Over the line of the deadline of the book. In Polish: termin
        {.day = m_facts.bookDeadline,
         .atEnd = true,
         .color = m_colors.goal,
         .text = tr("deadline")},
        //: Over the line of today. In Polish: dziś
        {.day = m_facts.today, .atEnd = false, .color = m_colors.planToday, .text = tr("today")},
    };
    const QFontMetrics metrics = fontMetrics();
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Label& label : labels) {
        if (!label.day.isValid() || label.day < m_first || label.day > m_last) {
            continue;
        }
        const int x = label.atEnd ? xOf(label.day.addDays(1)) : xOf(label.day);
        const int width = metrics.horizontalAdvance(label.text) + (2 * PADDING);
        const QRect pill(x - (width / 2), (2 * line) + 1, width, line - 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(label.color);
        painter.drawRoundedRect(pill, 3, 3);
        painter.setPen(m_colors.background);
        painter.drawText(pill, Qt::AlignCenter, label.text);
    }
}

void ScheduleView::paintCaptions(QPainter& painter, int top, int line) const
{
    // The captions of the columns
    painter.save();
    QFont bold = painter.font();
    bold.setBold(true);
    painter.setFont(bold);
    painter.setPen(m_muted);
    int x = PADDING;
    //: The column of the texts of the schedule. In Polish: Tekst
    painter.drawText(QRect(x, top, m_columns[TitleColumn], line), Qt::AlignVCenter | Qt::AlignLeft,
                     tr("Text"));
    x = m_columns[TitleColumn];
    //: In Polish: Stan
    painter.drawText(QRect(x + (PADDING / 2), top, m_columns[StatusColumn], line),
                     Qt::AlignVCenter | Qt::AlignLeft, tr("State"));
    x += m_columns[StatusColumn];
    //: In Polish: Słowa
    painter.drawText(QRect(x, top, m_columns[WordsColumn] - PADDING, line),
                     Qt::AlignVCenter | Qt::AlignRight, tr("Words"));
    x += m_columns[WordsColumn];
    //: In Polish: Plan
    painter.drawText(QRect(x, top, m_columns[PlanColumn] - PADDING, line),
                     Qt::AlignVCenter | Qt::AlignRight, tr("Plan"));
    painter.restore();
}

// =============================================================================
// The mouse and the keys
// =============================================================================

void ScheduleView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    const QPoint pos = event->position().toPoint();
    const int row = rowAt(pos.y());
    if (row < 0) {
        return;
    }
    setFocus(Qt::MouseFocusReason);
    setCurrentRow(row);
    if (pos.x() < m_leftWidth || m_readOnly || m_rows[row].kind != ScheduleRow::Kind::Text) {
        return;
    }
    m_drag = dragFrom(row, pos);
    m_pressPos = pos;
}

ScheduleView::Drag ScheduleView::dragFrom(int row, const QPoint& pos) const
{
    Drag drag;
    drag.row = row;
    drag.pressDay = dateAt(pos.x());
    drag.before = planOf(m_rows[row].id);
    // The ends first: a short bar is mostly its end
    if (const std::optional<Bar> end = barAt(row, pos.x(), true)) {
        drag.grip = Grip::End;
        drag.bar = *end;
    } else if (const std::optional<Bar> bar = barAt(row, pos.x(), false)) {
        drag.grip = Grip::Move;
        drag.bar = *bar;
    } else if (!drag.before.hasWriting()) {
        // A drag in the empty row plans writing, or revisions after it
        drag.grip = Grip::Create;
        drag.bar = Bar::Writing;
    } else if (!drag.before.hasRevision()) {
        drag.grip = Grip::Create;
        drag.bar = Bar::Revision;
    }
    return drag;
}

std::optional<ScheduleView::Bar> ScheduleView::barAt(int row, int x, bool end) const
{
    for (const Bar bar : {Bar::Revision, Bar::Writing}) {
        const QRect rect = barRect(row, bar);
        if (rect.isEmpty()) {
            continue;
        }
        const bool hit = end ? std::abs(x - (rect.right() + 1)) <= GRIP_PIXELS
                             : x >= rect.left() && x <= rect.right();
        if (hit) {
            return bar;
        }
    }
    return std::nullopt;
}

void ScheduleView::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();
    if (m_drag.grip == Grip::None) {
        // What a press would take hold of
        viewport()->setCursor(cursorAt(pos));
        return;
    }
    if (!m_drag.moved &&
        (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        m_drag.moved = true;
    }
    if (m_drag.moved) {
        applyDrag(dateAt(pos.x()));
    }
}

Qt::CursorShape ScheduleView::cursorAt(const QPoint& pos) const
{
    const int row = rowAt(pos.y());
    if (m_readOnly || row < 0 || pos.x() < m_leftWidth) {
        return Qt::ArrowCursor;
    }
    if (barAt(row, pos.x(), true)) {
        return Qt::SizeHorCursor;
    }
    return barAt(row, pos.x(), false) ? Qt::OpenHandCursor : Qt::ArrowCursor;
}

void ScheduleView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || m_drag.grip == Grip::None) {
        QAbstractScrollArea::mouseReleaseEvent(event);
        return;
    }
    const Drag drag = m_drag;
    if (drag.moved) {
        applyDrag(dateAt(event->position().toPoint().x()));
    }
    m_drag = {};
    const core::TextPlan after = planOf(drag.before.elementId);
    if (!drag.moved || after == drag.before) {
        // A click: nothing changes
        m_plan.set(drag.before);
        viewport()->update();
        return;
    }
    // One change for the whole drag, from the plan before it
    m_plan.set(drag.before);
    changePlan(after);
}

void ScheduleView::mouseDoubleClickEvent(QMouseEvent* event)
{
    const int row = rowAt(event->position().toPoint().y());
    if (event->button() == Qt::LeftButton && row >= 0
        && m_rows[row].kind == ScheduleRow::Kind::Text) {
        m_drag = {};
        setCurrentRow(row);
        emit editRequested(m_rows[row].id);
        return;
    }
    QAbstractScrollArea::mouseDoubleClickEvent(event);
}

void ScheduleView::keyPressEvent(QKeyEvent* event)
{
    Qt::KeyboardModifiers modifiers = event->modifiers();
    modifiers.setFlag(Qt::KeypadModifier, false);
    if (moveByKey(event->key(), modifiers) || changeByKey(event->key(), modifiers)) {
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

std::optional<int> ScheduleView::rowStepOf(int key) const
{
    const int page = std::max(1, (viewport()->height() - headerHeight()) / rowHeight());
    switch (key) {
    case Qt::Key_Up:
        return -1;
    case Qt::Key_Down:
        return 1;
    case Qt::Key_PageUp:
        return -page;
    case Qt::Key_PageDown:
        return page;
    default:
        return std::nullopt;
    }
}

bool ScheduleView::moveByKey(int key, Qt::KeyboardModifiers modifiers)
{
    if (const std::optional<int> step = rowStepOf(key)) {
        setCurrentRow(m_current + *step);
        return true;
    }
    const bool plain = modifiers == Qt::NoModifier || modifiers == Qt::ControlModifier;
    if (!plain || (key != Qt::Key_Home && key != Qt::Key_End)) {
        return false;
    }
    setCurrentRow(key == Qt::Key_Home ? 0 : static_cast<int>(m_rows.size()) - 1);
    return true;
}

bool ScheduleView::changeByKey(int key, Qt::KeyboardModifiers modifiers)
{
    switch (key) {
    case Qt::Key_Escape:
        return cancelDrag();
    case Qt::Key_Left:
    case Qt::Key_Right:
        changeByArrow(key == Qt::Key_Left ? -1 : 1, modifiers);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return editCurrent();
    case Qt::Key_Delete:
        return removeCurrentPlan();
    default:
        return false;
    }
}

bool ScheduleView::cancelDrag()
{
    if (m_drag.grip == Grip::None) {
        return false;
    }
    m_plan.set(m_drag.before);
    m_drag = {};
    viewport()->update();
    return true;
}

void ScheduleView::changeByArrow(int step, Qt::KeyboardModifiers modifiers)
{
    if (!modifiers.testFlag(Qt::AltModifier)) {
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() +
                                        (step * horizontalScrollBar()->singleStep()));
        return;
    }
    const QString text = currentText();
    if (text.isEmpty() || m_readOnly) {
        return;
    }
    core::TextPlan plan = planOf(text);
    if (!modifiers.testFlag(Qt::ShiftModifier)) {
        plan.shift(step);
    } else if (plan.hasWriting()) {
        // The end of writing, or of revisions when only they are planned
        plan.end = std::max(plan.start, plan.end.addDays(step));
    } else if (plan.hasRevision()) {
        plan.revisionEnd = std::max(plan.revisionStart, plan.revisionEnd.addDays(step));
    }
    changePlan(plan);
}

bool ScheduleView::editCurrent()
{
    const QString text = currentText();
    if (text.isEmpty()) {
        return false;
    }
    emit editRequested(text);
    return true;
}

bool ScheduleView::removeCurrentPlan()
{
    const QString text = currentText();
    if (text.isEmpty() || m_readOnly || m_plan.find(text) == nullptr) {
        return false;
    }
    core::TextPlan none;
    none.elementId = text;
    changePlan(none);
    return true;
}

void ScheduleView::focusInEvent(QFocusEvent* event)
{
    QAbstractScrollArea::focusInEvent(event);
    if (m_current < 0 && !m_rows.isEmpty()) {
        setCurrentRow(0);
    }
    viewport()->update();
}

void ScheduleView::focusOutEvent(QFocusEvent* event)
{
    QAbstractScrollArea::focusOutEvent(event);
    viewport()->update();
}

void ScheduleView::changeEvent(QEvent* event)
{
    QAbstractScrollArea::changeEvent(event);
    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::LanguageChange:
        updateLeftWidth();
        updateAxis();
        setAccessibleName(tr("Schedule: the texts of the book on a time axis"));
        setAccessibleDescription(describe(m_current));
        viewport()->update();
        break;
    case QEvent::PaletteChange:
        refreshColors();
        break;
    default:
        break;
    }
}

bool ScheduleView::viewportEvent(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const int row = rowAt(help->pos().y());
        if (row >= 0) {
            QToolTip::showText(help->globalPos(), describe(row), viewport());
        } else {
            QToolTip::hideText();
            event->ignore();
        }
        return true;
    }
    if (event->type() == QEvent::Resize) {
        const bool result = QAbstractScrollArea::viewportEvent(event);
        updateAxis();
        return result;
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void ScheduleView::scrollContentsBy(int dx, int dy)
{
    Q_UNUSED(dx)
    Q_UNUSED(dy)
    viewport()->update();
}

}  // namespace kalahari::gui
