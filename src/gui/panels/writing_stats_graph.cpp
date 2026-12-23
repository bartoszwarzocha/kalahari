// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_graph.cpp
/// @brief The graphs of the Statistics panel: the plot of each kind of graph, the large graph
///        of a view and the small one of the list

#include "kalahari/gui/panels/detail/writing_stats_widgets.h"

#include "kalahari/core/theme.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/panels/writing_stats_panel.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/widgets/badge_painter.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QEvent>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace kalahari::gui {

namespace {

/// @brief The captions of a graph, this many times the panel's font
constexpr qreal CAPTION_SCALE = 0.85;
/// @brief The width the large graph asks for, and the narrowest it takes
constexpr int GRAPH_WIDTH = 200;
constexpr int GRAPH_MIN_WIDTH = 120;
/// @brief The narrowest plot
constexpr int PLOT_MIN_WIDTH = 10;
/// @brief The room between a caption and the next one, and between the days and the map
constexpr int LABEL_GAP = 6;
/// @brief The days end this far left of the map
constexpr int LABEL_MARGIN = 4;
/// @brief The vertical lines of the grid; of a large graph of a day and of the columns of
/// more than a week
constexpr int GRID_COLUMNS = 4;
constexpr int FINE_GRID_COLUMNS = 6;
/// @brief The room on each side of a column, a share of its slot: of a week, and of longer
constexpr double WEEK_COLUMN_PAD = 0.2;
constexpr double MONTH_COLUMN_PAD = 0.14;
/// @brief The height of the mark of a day off without writing
constexpr double DAY_OFF_MARK = 3.0;
/// @brief The cup of the achievements: at most this large, this much smaller than the plot
constexpr double TROPHY_SIZE = 20.0;
constexpr double TROPHY_MARGIN = 6.0;
/// @brief The line of the forecast of the book, and the dot of today on it
constexpr double FORECAST_PEN = 1.2;
constexpr double TODAY_DOT = 2.5;

using editor::HALF_PIXEL;

/// @brief Where a plot is drawn
struct PlotArea {
    QRectF rect;         ///< With its frame
    QRectF inner;        ///< Inside the frame
    double max = 1.0;    ///< The top of the scale
    bool small = false;  ///< The small graph of the list

    /// @brief The horizontal lines of the grid
    [[nodiscard]] int rows() const { return small ? 2 : 4; }

    /// @brief The height of @p value on the scale
    [[nodiscard]] double valueY(double value) const
    {
        return inner.bottom() - (std::clamp(value / max, 0.0, 1.0) * inner.height());
    }
};

/// @brief A column of a day
struct Column {
    double left = 0.0;
    double width = 0.0;
    double value = 0.0;  ///< Its words
    bool off = false;    ///< A day off
    bool done = false;   ///< The goal reached
};

QPen dashedPen(const QColor& color)
{
    QPen pen(color, 1);
    pen.setDashPattern({4, 3});
    return pen;
}

/// @brief A dashed line across the plot at @p value: a goal
void paintGoalLine(QPainter& painter, const PlotArea& area, double value, const QColor& color)
{
    painter.setPen(dashedPen(color));
    const double y = std::round(area.valueY(value)) + HALF_PIXEL;
    painter.drawLine(QPointF(area.inner.left(), y), QPointF(area.inner.right(), y));
}

/// @brief The cup alone, as on the button of the tab: not a graph
void paintTrophy(QPainter& painter, const PlotArea& area, const StatsColors& colors)
{
    const double side = std::min(area.inner.height() - TROPHY_MARGIN, TROPHY_SIZE);
    QRectF cup(0, 0, side, side);
    cup.moveCenter(area.inner.center());
    badge_painter::drawTrophy(painter, cup, colors.line);
}

/// @brief The words in each piece of a day, and where now is
void paintDay(QPainter& painter, const PlotArea& area, const GraphData& graph,
              const StatsColors& colors)
{
    stats_painter::drawGrid(painter, area.rect, area.small ? GRID_COLUMNS : FINE_GRID_COLUMNS,
                            area.rows(), colors.grid);
    stats_painter::drawArea(painter, area.inner, graph.values, graph.max, colors.line,
                            colors.fill());
    if (graph.now >= 0.0 && !area.small) {
        const double x = area.inner.left() + (graph.now * area.inner.width());
        painter.setPen(QPen(colors.text, 1));
        painter.drawLine(QPointF(x, area.inner.top()), QPointF(x, area.inner.bottom()));
    }
}

/// @brief A column of a day: its words, dashed on a day off, in the color of the goal reached
void paintColumn(QPainter& painter, const PlotArea& area, const Column& column,
                 const StatsColors& colors)
{
    if (column.value <= 0.0) {
        // A day off without writing: a dashed mark at the bottom
        if (column.off && !area.small) {
            painter.setPen(dashedPen(colors.frame));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRectF(column.left, area.inner.bottom() - DAY_OFF_MARK, column.width,
                                    DAY_OFF_MARK));
        }
        return;
    }
    const QColor line = column.done ? colors.done : colors.line;
    QColor fill = line;
    fill.setAlpha(colors.fill().alpha());
    const double top = area.valueY(column.value);
    const QRectF bar(column.left, top, column.width, area.inner.bottom() - top);
    painter.setPen(column.off ? dashedPen(line) : QPen(line, 1));
    painter.setBrush(fill);
    painter.drawRect(bar.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, 0));
}

/// @brief The columns of the days, and the line of the daily goal
void paintColumns(QPainter& painter, const PlotArea& area, const GraphData& graph,
                  const StatsColors& colors)
{
    const auto count = graph.values.size();
    const bool week = count <= core::DAYS_PER_WEEK;
    stats_painter::drawGrid(painter, area.rect, week ? static_cast<int>(count) : FINE_GRID_COLUMNS,
                            area.rows(), colors.grid);
    if (count == 0) {
        return;
    }
    const double slot = area.inner.width() / static_cast<double>(count);
    const double pad = slot * (week ? WEEK_COLUMN_PAD : MONTH_COLUMN_PAD);
    for (qsizetype i = 0; i < count; ++i) {
        // NaN: a day still to come
        if (!std::isnan(graph.values[i])) {
            paintColumn(painter, area,
                        {.left = area.inner.left() + (static_cast<double>(i) * slot) + pad,
                         .width = std::max(1.0, slot - (2 * pad)),
                         .value = graph.values[i],
                         .off = graph.off.value(i),
                         .done = graph.done.value(i)},
                        colors);
        }
    }
    if (graph.goal > 0.0 && !area.small) {
        paintGoalLine(painter, area, graph.goal, colors.goal);
    }
}

/// @brief Where @p day of the graph of the book is
double bookDayX(const PlotArea& area, const GraphData& graph, double day)
{
    return area.inner.left() + (day / std::max(1, graph.days - 1) * area.inner.width());
}

/// @brief The dotted line from today to the day the forecast reaches the length of the book
/// (cut where the graph ends), and the dot of today
void paintForecast(QPainter& painter, const PlotArea& area, const GraphData& graph,
                   const StatsColors& colors)
{
    const auto today = static_cast<double>(graph.values.size() - 1);
    const QPointF from(bookDayX(area, graph, today), area.valueY(graph.values.last()));
    if (graph.forecast > today && graph.goal > 0.0) {
        QPointF to(bookDayX(area, graph, graph.forecast), area.valueY(graph.goal));
        if (to.x() > area.inner.right()) {
            const double t = (area.inner.right() - from.x()) / (to.x() - from.x());
            to = QPointF(area.inner.right(), from.y() + ((to.y() - from.y()) * t));
        }
        QPen pen(colors.line, FORECAST_PEN);
        pen.setStyle(Qt::DotLine);
        painter.setPen(pen);
        painter.drawLine(from, to);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(colors.line);
    painter.drawEllipse(from, TODAY_DOT, TODAY_DOT);
}

/// @brief The words in the book up to today; on the large graph also the lines of the goal and
/// the deadline, and the forecast
void paintBook(QPainter& painter, const PlotArea& area, const GraphData& graph,
               const StatsColors& colors)
{
    stats_painter::drawGrid(painter, area.rect, GRID_COLUMNS, area.rows(), colors.grid);
    if (!graph.values.isEmpty()) {
        const double right = bookDayX(area, graph, static_cast<double>(graph.values.size() - 1));
        const QRectF upToToday(area.inner.left(), area.inner.top(), right - area.inner.left(),
                               area.inner.height());
        stats_painter::drawArea(painter, upToToday, graph.values, graph.max, colors.line,
                                colors.fill());
    }
    if (area.small) {
        return;
    }
    if (graph.goal > 0.0) {
        paintGoalLine(painter, area, graph.goal, colors.goal);
    }
    if (graph.deadline >= 0) {
        painter.setPen(dashedPen(colors.goal));
        const double x = std::round(bookDayX(area, graph, graph.deadline)) + HALF_PIXEL;
        painter.drawLine(QPointF(x, area.inner.top()), QPointF(x, area.inner.bottom()));
    }
    if (!graph.values.isEmpty()) {
        paintForecast(painter, area, graph, colors);
    }
}

/// @brief The map of the times of writing: the deeper the color, the more words
void paintHours(QPainter& painter, const PlotArea& area, const GraphData& graph,
                const StatsColors& colors)
{
    double max = 0.0;
    for (const auto& day : graph.heat) {
        max = std::max(max, *std::ranges::max_element(day));
    }
    const double cell = area.inner.width() / core::HOURS_PER_DAY;
    const double row = area.inner.height() / core::DAYS_PER_WEEK;
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int d = 0; d < core::DAYS_PER_WEEK; ++d) {
        for (int h = 0; h < core::HOURS_PER_DAY; ++h) {
            const double value = graph.heat.at(d).at(h);
            if (value > 0.0 && max > 0.0) {
                const QRectF box(area.inner.left() + (h * cell), area.inner.top() + (d * row), cell,
                                 row);
                painter.fillRect(box.adjusted(0, 0, -HALF_PIXEL, -HALF_PIXEL),
                                 core::mixedColor(colors.hoursLow, colors.hoursHigh, value / max));
            }
        }
    }
    painter.setPen(QPen(colors.grid, 1));
    for (int h = MAP_LINE_HOURS; h < core::HOURS_PER_DAY; h += MAP_LINE_HOURS) {
        const double x = std::round(area.inner.left() + (h * cell)) + HALF_PIXEL;
        painter.drawLine(QPointF(x, area.inner.top()), QPointF(x, area.inner.bottom()));
    }
}

/// @brief The plot of a graph in @p rect: the large one of a view or the small one of the list
void paintPlot(QPainter& painter, const QRectF& rect, const GraphData& graph,
               const StatsColors& colors, bool small)
{
    painter.save();
    painter.fillRect(rect, colors.background);
    const PlotArea area{
        .rect = rect, .inner = rect.adjusted(1, 1, -1, -1), .max = graph.max, .small = small};
    painter.setRenderHint(QPainter::Antialiasing, true);
    switch (graph.kind) {
    case GraphData::Kind::None:
        stats_painter::drawGrid(painter, rect, GRID_COLUMNS, area.rows(), colors.grid);
        break;
    case GraphData::Kind::Trophy:
        paintTrophy(painter, area, colors);
        break;
    case GraphData::Kind::Day:
        paintDay(painter, area, graph, colors);
        break;
    case GraphData::Kind::Columns:
        paintColumns(painter, area, graph, colors);
        break;
    case GraphData::Kind::Book:
        paintBook(painter, area, graph, colors);
        break;
    case GraphData::Kind::Hours:
        paintHours(painter, area, graph, colors);
        break;
    }
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(colors.frame, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL));
    painter.restore();
}

}  // namespace

QPixmap miniGraph(const GraphData& graph, const StatsColors& colors, qreal ratio)
{
    const QSize size(WritingStatsPanel::MINI_WIDTH, WritingStatsPanel::MINI_HEIGHT);
    QPixmap pixmap(size * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintPlot(painter, QRectF(QPointF(0, 0), size), graph, colors, true);
    return pixmap;
}

// =============================================================================
// The large graph of a view
// =============================================================================

StatsGraph::StatsGraph(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void StatsGraph::setGraph(const GraphData& graph, const StatsColors& colors)
{
    m_graph = graph;
    m_colors = colors;
    updateGeometry();
    update();
}

QSize StatsGraph::sizeHint() const
{
    return {GRAPH_WIDTH, (captionHeight() * 2) + WritingStatsPanel::GRAPH_HEIGHT};
}

QSize StatsGraph::minimumSizeHint() const
{
    return {GRAPH_MIN_WIDTH, sizeHint().height()};
}

bool StatsGraph::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const QString tip = tipAt(help->pos());
        if (tip.isEmpty()) {
            QToolTip::hideText();
        } else {
            QToolTip::showText(help->globalPos(), tip, this);
        }
        return true;
    }
    return QWidget::event(event);
}

void StatsGraph::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    const QFont small = captionFont();
    painter.setFont(small);
    const int caption = captionHeight();
    const QRectF plotRect = plot();
    painter.setPen(SettingsPage::noteColor());
    // The captions: what it shows on the left, the top of the scale on the right
    const QFontMetrics metrics(small);
    const int leftWidth = width() - metrics.horizontalAdvance(m_graph.topRight) - LABEL_GAP;
    painter.drawText(QRect(0, 0, leftWidth, caption), Qt::AlignLeft | Qt::AlignVCenter,
                     metrics.elidedText(m_graph.topLeft, Qt::ElideRight, leftWidth));
    painter.drawText(QRect(0, 0, width(), caption), Qt::AlignRight | Qt::AlignVCenter,
                     m_graph.topRight);

    paintPlot(painter, plotRect, m_graph, m_colors, false);

    painter.setPen(SettingsPage::noteColor());
    paintRowLabels(painter, plotRect);
    paintUnder(painter, plotRect, metrics);
}

void StatsGraph::paintRowLabels(QPainter& painter, const QRectF& plotRect) const
{
    if (m_graph.kind != GraphData::Kind::Hours) {
        return;
    }
    const double row = (plotRect.height() - 2) / core::DAYS_PER_WEEK;
    for (qsizetype d = 0; d < m_graph.rowLabels.size() && d < core::DAYS_PER_WEEK; ++d) {
        painter.drawText(QRectF(0, plotRect.top() + 1 + (static_cast<double>(d) * row),
                                plotRect.left() - LABEL_MARGIN, row),
                         Qt::AlignRight | Qt::AlignVCenter, m_graph.rowLabels[d]);
    }
}

void StatsGraph::paintUnder(QPainter& painter, const QRectF& plotRect,
                            const QFontMetrics& metrics) const
{
    const QRectF under(plotRect.left(), plotRect.bottom() + 1, plotRect.width(), captionHeight());
    if (!labelsFit(metrics)) {
        painter.drawText(under, Qt::AlignLeft | Qt::AlignVCenter, m_graph.bottomLeft);
        painter.drawText(under, Qt::AlignRight | Qt::AlignVCenter, m_graph.bottomRight);
        return;
    }
    const auto count = static_cast<double>(m_graph.labels.size());
    for (qsizetype i = 0; i < m_graph.labels.size(); ++i) {
        const QString& label = m_graph.labels[i];
        if (m_graph.kind == GraphData::Kind::Hours) {
            // The hours at the lines of the map: 0, 6, 12, 18, 24
            const double x = under.left() + (under.width() * static_cast<double>(i) / (count - 1));
            QRectF box(0, under.top(), metrics.horizontalAdvance(label), under.height());
            box.moveCenter({x, box.center().y()});
            box.moveLeft(std::clamp(box.left(), under.left(), under.right() - box.width()));
            painter.drawText(box, Qt::AlignCenter, label);
        } else {
            const double slot = under.width() / count;
            painter.drawText(QRectF(under.left() + (static_cast<double>(i) * slot), under.top(),
                                    slot, under.height()),
                             Qt::AlignCenter, label);
        }
    }
}

QFont StatsGraph::captionFont() const
{
    return statsFont(font(), CAPTION_SCALE);
}

int StatsGraph::captionHeight() const
{
    return QFontMetrics(captionFont()).height() + 2;
}

QRectF StatsGraph::plot() const
{
    int left = 0;
    if (m_graph.kind == GraphData::Kind::Hours) {
        const QFontMetrics metrics(captionFont());
        for (const QString& label : m_graph.rowLabels) {
            left = std::max(left, metrics.horizontalAdvance(label) + LABEL_GAP);
        }
    }
    return {QPointF(left, captionHeight()),
            QSizeF(std::max(PLOT_MIN_WIDTH, width() - left), WritingStatsPanel::GRAPH_HEIGHT)};
}

bool StatsGraph::labelsFit(const QFontMetrics& metrics) const
{
    if (m_graph.labels.isEmpty()) {
        return false;
    }
    if (m_graph.kind == GraphData::Kind::Hours) {
        return true;
    }
    const double slot = plot().width() / static_cast<double>(m_graph.labels.size());
    return std::ranges::all_of(m_graph.labels, [&](const QString& label) {
        return metrics.horizontalAdvance(label) + 2 <= slot;
    });
}

QString StatsGraph::tipAt(const QPoint& pos) const
{
    const QRectF rect = plot();
    if (!rect.contains(pos) || m_graph.tips.isEmpty()) {
        return {};
    }
    if (m_graph.kind == GraphData::Kind::Hours) {
        const int d = std::clamp(static_cast<int>((pos.y() - rect.top()) / rect.height() *
                                                  core::DAYS_PER_WEEK),
                                 0, core::DAYS_PER_WEEK - 1);
        const int h = std::clamp(static_cast<int>((pos.x() - rect.left()) / rect.width() *
                                                  core::HOURS_PER_DAY),
                                 0, core::HOURS_PER_DAY - 1);
        return m_graph.tips.value((d * core::HOURS_PER_DAY) + h);
    }
    const qsizetype count = m_graph.tips.size();
    const auto i = static_cast<qsizetype>((pos.x() - rect.left()) / rect.width() *
                                          static_cast<double>(count));
    return m_graph.tips.value(std::clamp<qsizetype>(i, 0, count - 1));
}

}  // namespace kalahari::gui
