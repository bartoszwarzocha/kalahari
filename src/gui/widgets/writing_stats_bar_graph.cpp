// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_bar_graph.cpp
/// @brief The graph of the statistics bar: the grid of the hours, the words of the pieces and of
/// the day, now, the hours and the texts

#include "kalahari/gui/widgets/writing_stats_bar.h"

#include "kalahari/editor/render_context.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <algorithm>
#include <cmath>

namespace kalahari::gui {

namespace {

/// The labels of the hours: every two hours, or a multiple of it where they would not fit
constexpr int LABEL_STEP_MINUTES = 2 * core::MINUTES_PER_HOUR;
/// The rows of the grid, from the top to the bottom of the graph
constexpr int GRID_ROWS = 4;
/// A line on the middle of a pixel
using editor::HALF_PIXEL;
/// The narrowest an hour is for the grid to show it
constexpr double MIN_HOUR_WIDTH = 2;
/// The middle of a piece, in pieces from its start
constexpr double PIECE_MIDDLE = 0.5;
/// The width of the line of the words of each piece
constexpr double PIECES_LINE = 1.2;
/// The width of the line of the words of today
constexpr double CUMULATIVE_LINE = 1.6;
/// The dash, and the gap after it, of the line of the daily goal
constexpr qreal GOAL_DASH = 3;
/// The radius of the dot of now on the line of the words of today
constexpr double NOW_DOT = 2.4;
/// The opacity of the line of now
constexpr float NOW_OPACITY = 0.45F;
/// The smallest print of the hours
constexpr double HOURS_MIN_POINTS = 6.5;
/// The print of the hours against the small print of the texts
constexpr double HOURS_SCALE = 0.92;
/// The opacity of the hours
constexpr float HOURS_OPACITY = 0.8F;
/// The room a label of an hour needs beside its text
constexpr double LABEL_ROOM = 6;
/// The label of the hour at the left edge of the data starts this far right of it
constexpr double LABEL_INDENT = 3;
/// The labels of the hours stand this far above the bottom of the graph
constexpr double LABEL_BOTTOM = 3;
/// The labels may reach this far beyond the right edge of the data
constexpr double LABEL_OVERHANG = 2;
/// An hour within this many minutes of the left edge of the data is at that edge
constexpr double AT_EDGE_MINUTES = 0.5;
/// The opacity of the box of the texts
constexpr float TEXTS_OPACITY = 0.72F;
/// The corners of the box of the texts
constexpr double TEXTS_RADIUS = 3;
/// The words of today and the daily goal stay below the top of the graph: so many times them
constexpr double GOAL_ROOM = 1.15;
constexpr double WORDS_ROOM = 1.05;
/// The words at the top of the graph of the words of today, at least
constexpr double MIN_WORDS_TOP = 10;

/// @brief The minute of the day at or before @p minute where an hour of the clock starts
int hourBefore(int minute, int dayStart)
{
    const int clock = (((minute + dayStart) % core::MINUTES_PER_HOUR) + core::MINUTES_PER_HOUR) %
                      core::MINUTES_PER_HOUR;
    return minute - clock;
}

/// @brief The minute of the day at or after @p minute where an hour of the clock starts
int hourAfter(int minute, int dayStart)
{
    const int before = hourBefore(minute, dayStart);
    return before == minute ? minute : before + core::MINUTES_PER_HOUR;
}

}  // namespace

double WritingStatsBar::wordsTop() const
{
    return std::max({m_goal * GOAL_ROOM, m_words * WORDS_ROOM, MIN_WORDS_TOP});
}

double WritingStatsBar::wordsY(double words) const
{
    return m_plot.bottom() - ((words / wordsTop()) * m_plot.height());
}

double WritingStatsBar::wordsBefore(int end) const
{
    double sum = 0;
    for (int i = 0; i < end && i < m_pieces.size(); ++i) {
        sum += m_pieces[i].counted(m_counting);
    }
    return sum;
}

void WritingStatsBar::paintGraph(QPainter& painter) const
{
    // Layer 1: the grid of the hours, on the whole bar, also under the texts and the buttons
    paintGrid(painter);

    const int nowPiece = std::min(static_cast<int>(m_nowMinute / m_pieceMinutes),
                                  static_cast<int>(m_pieces.size()) - 1);
    const int lastPiece = std::min(nowPiece, m_endPiece - 1);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // The data within the hours of the graph: now in the middle, a piece may begin before them
    painter.save();
    painter.setClipRect(QRectF(m_plot.left(), 0, m_plot.width(), height()));
    // Layer 2: the words of each piece, a thin line with a translucent fill
    if (m_showPieces && lastPiece >= m_firstPiece) {
        paintPieces(painter, lastPiece);
    }
    // Layer 2: the words of today adding up toward the line of the daily goal
    if (m_showCumulative) {
        paintCumulative(painter, lastPiece);
    }
    painter.restore();
    paintNow(painter, lastPiece);

    // Layer 1: the hours in small print at the bottom of the grid, every two hours
    paintHours(painter);

    // Layer 4: the texts, in one place, in small print
    if (!m_texts.isEmpty()) {
        paintGraphTexts(painter);
    }

    // The frame
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(m_colors.frame, 1));
    painter.drawRect(QRectF(HALF_PIXEL, HALF_PIXEL, width() - 1, height() - 1));
}

void WritingStatsBar::paintGrid(QPainter& painter) const
{
    const double w = width();
    const double h = height();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(m_colors.grid, 1));
    if (xOfMinute(core::MINUTES_PER_HOUR) - xOfMinute(0) > MIN_HOUR_WIDTH) {
        int minute = hourBefore(static_cast<int>(std::floor(m_fromMinute)), m_dayStart);
        while (xOfMinute(minute) > 1) {
            minute -= core::MINUTES_PER_HOUR;
        }
        for (; xOfMinute(minute) < w - 1; minute += core::MINUTES_PER_HOUR) {
            const double x = std::round(xOfMinute(minute)) + HALF_PIXEL;
            if (x > 1 && x < w - 1) {
                painter.drawLine(QPointF(x, 0), QPointF(x, h));
            }
        }
    }
    for (int i = 1; i < GRID_ROWS; ++i) {
        const double y = std::round((h * i) / GRID_ROWS) + HALF_PIXEL;
        painter.drawLine(QPointF(0, y), QPointF(w, y));
    }
}

void WritingStatsBar::paintPieces(QPainter& painter, int lastPiece) const
{
    int top = 0;
    for (int i = m_firstPiece; i <= lastPiece; ++i) {
        top = std::max(top, m_pieces[i].counted(m_counting));
    }
    const double max = stats_painter::niceMax(top);
    const auto pointOf = [this, max](int piece) {
        const double words = std::max(0, m_pieces[piece].counted(m_counting));
        return QPointF(xOfMinute((piece + PIECE_MIDDLE) * m_pieceMinutes),
                       m_plot.bottom() - ((words / max) * m_plot.height()));
    };
    QPainterPath line(pointOf(m_firstPiece));
    for (int i = m_firstPiece + 1; i <= lastPiece; ++i) {
        line.lineTo(pointOf(i));
    }
    QPainterPath area = line;
    area.lineTo(line.currentPosition().x(), height());
    area.lineTo(xOfMinute((m_firstPiece + PIECE_MIDDLE) * m_pieceMinutes), height());
    area.closeSubpath();
    painter.fillPath(area, m_colors.fill());
    painter.setPen(QPen(m_colors.line, PIECES_LINE));
    painter.drawPath(line);
}

void WritingStatsBar::paintCumulative(QPainter& painter, int lastPiece) const
{
    if (m_goal > 0) {
        QPen dashed(m_colors.goal, 1);
        dashed.setDashPattern({GOAL_DASH, GOAL_DASH});
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(dashed);
        const double goalY = std::round(wordsY(m_goal)) + HALF_PIXEL;
        painter.drawLine(QPointF(0, goalY), QPointF(width(), goalY));
        painter.setRenderHint(QPainter::Antialiasing, true);
    }
    if (lastPiece < m_firstPiece) {
        return;
    }
    double sum = wordsBefore(m_firstPiece);
    QPainterPath words(
        QPointF(xOfMinute(m_firstPiece * m_pieceMinutes), wordsY(std::max(0.0, sum))));
    for (int i = m_firstPiece; i <= lastPiece; ++i) {
        sum += m_pieces[i].counted(m_counting);
        words.lineTo(xOfMinute((i + 1) * m_pieceMinutes), wordsY(std::max(0.0, sum)));
    }
    painter.setPen(QPen(m_stateColor, CUMULATIVE_LINE));
    painter.drawPath(words);
}

void WritingStatsBar::paintNow(QPainter& painter, int lastPiece) const
{
    const double nowX = xOfMinute(static_cast<double>(m_nowMinute));
    if (nowX < m_plot.left() || nowX > m_plot.right()) {
        return;
    }
    QColor nowColor = m_colors.text;
    nowColor.setAlphaF(NOW_OPACITY);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(nowColor, 1));
    const double lineX = std::round(nowX) + HALF_PIXEL;
    painter.drawLine(QPointF(lineX, 0), QPointF(lineX, height()));
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (m_showCumulative) {
        // The words of today up to now, on their line
        const double words = wordsBefore(std::max(m_firstPiece, lastPiece + 1));
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_stateColor);
        painter.drawEllipse(QPointF(nowX, wordsY(std::max(0.0, words))), NOW_DOT, NOW_DOT);
        painter.setBrush(Qt::NoBrush);
    }
}

int WritingStatsBar::hoursStep(double labelWidth) const
{
    int step = LABEL_STEP_MINUTES;
    while (step < core::MINUTES_PER_DAY && (xOfMinute(step) - xOfMinute(0)) < labelWidth) {
        step += LABEL_STEP_MINUTES;
    }
    return step;
}

void WritingStatsBar::paintHours(QPainter& painter) const
{
    QFont hours = smallFont();
    hours.setPointSizeF(std::max(HOURS_MIN_POINTS, hours.pointSizeF() * HOURS_SCALE));
    painter.setFont(hours);
    QColor hoursColor = m_colors.text;
    hoursColor.setAlphaF(HOURS_OPACITY);
    painter.setPen(hoursColor);
    const QFontMetricsF metrics(hours);
    const int step = hoursStep(metrics.horizontalAdvance(QStringLiteral("00:00")) + LABEL_ROOM);
    const int firstHour = hourAfter(static_cast<int>(std::ceil(m_fromMinute)), m_dayStart);
    for (int minute = firstHour; minute <= m_toMinute; minute += core::MINUTES_PER_HOUR) {
        const int clock = ((((minute + m_dayStart) % core::MINUTES_PER_DAY) +
                            core::MINUTES_PER_DAY) %
                           core::MINUTES_PER_DAY) /
                          core::MINUTES_PER_HOUR;
        // From the left, the first hour has its label; with now in the middle the labels keep
        // their step as they move
        const bool first = minute == firstHour && m_graphMode == GraphMode::Day;
        if (clock % (step / core::MINUTES_PER_HOUR) == 0 || first) {
            paintHour(painter, metrics, minute, QStringLiteral("%1:00").arg(clock));
        }
    }
}

void WritingStatsBar::paintHour(QPainter& painter, const QFontMetricsF& metrics, int minute,
                                const QString& label) const
{
    const double labelWidth = metrics.horizontalAdvance(label);
    const double x = xOfMinute(minute);
    const double labelX = std::abs(minute - m_fromMinute) < AT_EDGE_MINUTES
                              ? x + LABEL_INDENT
                              : x - (labelWidth / 2);
    if (labelX >= m_plot.left() && labelX + labelWidth <= m_plot.right() + LABEL_OVERHANG) {
        painter.drawText(QPointF(labelX, height() - LABEL_BOTTOM), label);
    }
}

void WritingStatsBar::paintGraphTexts(QPainter& painter) const
{
    QColor box = m_colors.background;
    box.setAlphaF(TEXTS_OPACITY);
    painter.setPen(Qt::NoPen);
    painter.setBrush(box);
    painter.drawRoundedRect(m_textsRect, TEXTS_RADIUS, TEXTS_RADIUS);
    painter.setBrush(Qt::NoBrush);
    const QFontMetricsF metrics(smallFont());
    double baseline = m_textsRect.top() + 1 + metrics.ascent();
    for (const Text& text : m_texts) {
        const double x = m_textsLeft ? m_textsRect.left() + TEXTS_PADDING
                                     : m_textsRect.right() - TEXTS_PADDING - textWidth(text);
        drawText(painter, text, x, baseline);
        baseline += rowHeight();
    }
}

}  // namespace kalahari::gui
