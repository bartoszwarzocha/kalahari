// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view_paint.cpp
/// @brief ScheduleView: the chart painted - its columns, bars, deadlines and axis

#include "kalahari/core/art_provider.h"
#include "kalahari/core/writing_goals.h"
#include "kalahari/core/writing_plan.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/plot_board.h"
#include "kalahari/gui/widgets/detail/schedule_view_internal.h"
#include "kalahari/gui/widgets/schedule_view.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QBrush>
#include <QColor>
#include <QDate>
#include <QFont>
#include <QFontMetrics>
#include <QIcon>
#include <QList>
#include <QLocale>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRectF>
#include <QScrollBar>
#include <QString>

#include <algorithm>
#include <utility>

namespace kalahari::gui {

using schedule_view::MIDDLE;
using schedule_view::PADDING;

namespace {

/// @brief The indent of a text in a part, after the icon
constexpr int INDENT = 18;

/// @brief The size of the icons of the rows
constexpr int ICON_SIZE = 16;

/// @brief The words a day that make the tallest mark of a day of writing, and its height
constexpr int TALL_TICK_WORDS = 1000;
constexpr int TALL_TICK = 6;

/// @brief The room a month's name keeps from the start of the next month
constexpr int MONTH_NAME_ROOM = 8;

/// @brief The radius of the corners of a bar
constexpr double BAR_RADIUS = 3.0;

/// @brief The selected row: its shade with the keys in the chart, and without them
constexpr float SELECTION_ALPHA_FOCUSED = 0.28F;
constexpr float SELECTION_ALPHA = 0.14F;

/// @brief The shade of the days off, and of a bar of revisions under its stripes
constexpr float DAY_OFF_ALPHA = 0.45F;
constexpr float REVISION_ALPHA = 0.25F;

/// @brief Lines of one pixel lie on the pixels: shapes drawn half a pixel inside their rect
using editor::HALF_PIXEL;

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
    int x = m_columns.title;
    // The state of a text
    if (shown.kind == ScheduleRow::Kind::Text && !shown.status.isEmpty()) {
        paintStatus(painter, shown.status, rect, x);
    }
    x += m_columns.status;

    // The words and the plan
    const auto [words, target] = wordsAndTargetOf(row);
    QString wordsText = stats_painter::number(words);
    if (target > 0) {
        wordsText += QStringLiteral(" / ") + stats_painter::number(target);
    }
    painter.setPen(m_colors.text);
    painter.drawText(QRect(x, rect.top(), m_columns.words - PADDING, rect.height()),
                     Qt::AlignVCenter | Qt::AlignRight, wordsText);
    x += m_columns.words;
    const auto [first, last] = plannedSpanOf(shown);
    const QString planText = first.isValid() && last.isValid()
                                 ? dayText(first) + QStringLiteral("–") + dayText(last)
                                 : QStringLiteral("–");
    painter.setPen(first.isValid() ? m_colors.text : m_muted);
    painter.drawText(QRect(x, rect.top(), m_columns.plan - PADDING, rect.height()),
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
    const int titleWidth = m_columns.title - x - PADDING;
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
                painter.drawText(QRect(x + 3, line + 2, core::DAYS_PER_WEEK * dayWidth(), line),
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
    painter.drawText(QRect(x, top, m_columns.title, line), Qt::AlignVCenter | Qt::AlignLeft,
                     tr("Text"));
    x = m_columns.title;
    //: In Polish: Stan
    painter.drawText(QRect(x + (PADDING / 2), top, m_columns.status, line),
                     Qt::AlignVCenter | Qt::AlignLeft, tr("State"));
    x += m_columns.status;
    //: In Polish: Słowa
    painter.drawText(QRect(x, top, m_columns.words - PADDING, line),
                     Qt::AlignVCenter | Qt::AlignRight, tr("Words"));
    x += m_columns.words;
    //: In Polish: Plan
    painter.drawText(QRect(x, top, m_columns.plan - PADDING, line),
                     Qt::AlignVCenter | Qt::AlignRight, tr("Plan"));
    painter.restore();
}

}  // namespace kalahari::gui
