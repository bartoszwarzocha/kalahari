// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_widgets.h
/// @brief The parts of a view of the Statistics panel (not part of the API of
///        WritingStatsPanel): its graph, its big numbers, the bar of a share, its details and
///        the badge won last

#ifndef KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_WIDGETS_H
#define KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_WIDGETS_H

#include "kalahari/core/writing_awards.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/gui/utils/scaled_font.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QAbstractButton>
#include <QColor>
#include <QFont>
#include <QList>
#include <QPixmap>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <utility>

class QEvent;
class QFontMetrics;
class QKeyEvent;
class QLabel;
class QPaintEvent;
class QPoint;
class QResizeEvent;

namespace kalahari::gui {

/// @brief The days of a week, as the map of the times of writing has them
/// (core::WritingHourMap)
constexpr int WEEK_DAYS = 7;
/// @brief The hours of a day, as the map of the times of writing has them
constexpr int DAY_HOURS = 24;
/// @brief The lines of the map of the times of writing, and the hours under it: every 6 hours
constexpr int MAP_LINE_HOURS = 6;

/// @brief @p font at @p scale times its size, but not below 7 pt (9 px): the small texts of
/// the panel stay readable
[[nodiscard]] inline QFont statsFont(const QFont& font, qreal scale)
{
    constexpr qreal SMALLEST_POINTS = 7.0;
    constexpr int SMALLEST_PIXELS = 9;
    QFont scaled = utils::scaledFont(font, scale);
    if (scaled.pointSizeF() > 0) {
        scaled.setPointSizeF(std::max(SMALLEST_POINTS, scaled.pointSizeF()));
    } else if (scaled.pixelSize() > 0) {
        scaled.setPixelSize(std::max(SMALLEST_PIXELS, scaled.pixelSize()));
    }
    return scaled;
}

/// @brief What a graph of the panel shows
struct GraphData {
    /// @brief What the plot draws
    enum class Kind {
        None,     ///< The grid alone
        Day,      ///< The pieces of a day
        Columns,  ///< A column for each day
        Book,     ///< The words of the book, day after day
        Hours,    ///< The map of the times of writing
        Trophy    ///< The cup of the awards, not a graph
    };
    Kind kind = Kind::None;  ///< What the plot draws
    /// Day: the pieces of the day; Columns: the days (NaN: still to come); Book: the words at
    /// the end of each day, up to today
    QList<double> values;
    QList<bool> off;     ///< Columns: the days off
    QList<bool> done;    ///< Columns: the days with the goal reached
    QStringList tips;    ///< The tooltip of each piece or column
    QStringList labels;  ///< Columns: under the columns, when they fit
    double max = 1.0;   ///< The top of the scale
    double goal = 0.0;   ///< Columns: the daily goal; Book: the length of the book
    double now = -1.0;   ///< Day: where now is, 0 to 1 of the width
    int days = 0;        ///< Book: the days of the graph
    int deadline = -1;   ///< Book: the day of the deadline in the graph
    int forecast = -1;   ///< Book: the day the forecast reaches the length (may be later)
    decltype(core::WritingHourMap::words) heat{};  ///< Hours: Monday first
    QString topLeft;      ///< Over the plot, on the left: what the graph shows
    QString topRight;     ///< Over the plot, on the right: the top of the scale or the units
    QString bottomLeft;   ///< Under the plot, on the left: its first day or its hours
    QString bottomRight;  ///< Under the plot, on the right: its last day
    QStringList rowLabels;  ///< Hours: the days, left of the map
};

/// @brief The small graph of an item of the list of views
[[nodiscard]] QPixmap miniGraph(const GraphData& graph, const StatsColors& colors, qreal ratio);

/// @brief A large graph of a view: its captions, its plot and the texts under it
class StatsGraph : public QWidget {
public:
    /// @brief An empty graph in @p parent
    explicit StatsGraph(QWidget* parent);

    /// @brief Show @p graph in @p colors
    void setGraph(const GraphData& graph, const StatsColors& colors);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] QFont captionFont() const;
    [[nodiscard]] int captionHeight() const;
    /// @brief Where the plot is: under the captions, right of the days of the times of writing
    [[nodiscard]] QRectF plot() const;
    /// @brief Whether the labels of the columns fit under them
    [[nodiscard]] bool labelsFit(const QFontMetrics& metrics) const;
    /// @brief The days left of the map of the times of writing
    void paintRowLabels(QPainter& painter, const QRectF& plotRect) const;
    /// @brief Under the plot: the labels of the columns when they fit, or the texts at its ends
    void paintUnder(QPainter& painter, const QRectF& plotRect, const QFontMetrics& metrics) const;
    [[nodiscard]] QString tipAt(const QPoint& pos) const;

    GraphData m_graph;
    StatsColors m_colors;
};

/// @brief The big numbers of a view, in as many columns as fit
class StatsKpiGrid : public QWidget {
public:
    /// @brief A big number: its value, what it is and its unit
    struct Number {
        /// @brief A number of @p numberValue under @p numberCaption, followed by @p numberUnit
        Number(QString numberCaption, QString numberValue, QString numberUnit = {});

        QString caption;  ///< Over the value
        QString value;    ///< The number, as it is shown
        QString unit;  ///< After the value, smaller; may be empty
    };

    /// @brief A grid without numbers in @p parent
    explicit StatsKpiGrid(QWidget* parent);

    /// @brief Show @p numbers, their values in @p big
    void setNumbers(const QList<Number>& numbers, const QFont& big);

    [[nodiscard]] bool hasHeightForWidth() const override;
    [[nodiscard]] int heightForWidth(int width) const override;
    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    /// @brief A cell of a number: its caption over its value and its unit
    [[nodiscard]] QWidget* cellOf(const Number& number, const QFont& big);
    [[nodiscard]] int columnsFor(int width) const;
    [[nodiscard]] int cellHeight() const;
    void placeCells();

    QList<QWidget*> m_cells;
};

/// @brief A thin bar of a share: of the weekly goal, of the length of the book
class StatsProgress : public QWidget {
public:
    /// @brief An empty bar in @p parent
    explicit StatsProgress(QWidget* parent);

    /// @brief Fill @p share (0 to 1) of the bar, in @p colors
    void setShare(double share, const StatsColors& colors);

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    double m_share = 0.0;
    StatsColors m_colors;
};

/// @brief The details of a view: a name and its value on one line, or the value under the
/// name when the panel is too narrow for both
class StatsDetails : public QWidget {
public:
    /// @brief A detail: its name and its value
    struct Detail {
        /// @brief A detail @p detailName of @p detailValue in @p valueColor, with
        /// @p detailToolTip on its name
        Detail(QString detailName, QString detailValue, const QColor& valueColor = {},
               QString detailToolTip = {});

        QString name;   ///< What the value is
        QString value;  ///< The value, as it is shown
        QColor color;     ///< Of the value; invalid: the color of the text
        QString toolTip;  ///< What the name means, when it needs saying
    };

    /// @brief A list without details in @p parent
    explicit StatsDetails(QWidget* parent);

    /// @brief Show @p details
    void setDetails(const QList<Detail>& details);

    [[nodiscard]] bool hasHeightForWidth() const override;
    [[nodiscard]] int heightForWidth(int width) const override;
    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    /// @brief Where the names and the values go in a width, and the height they take
    struct Layout {
        QList<std::pair<QRect, QRect>> places;  ///< Of each name and its value
        int height = 0;
    };

    [[nodiscard]] Layout layoutIn(int width) const;
    /// @brief Place the details in the width of the widget
    void place();

    QList<QLabel*> m_names;
    QList<QLabel*> m_values;
};

/// @brief The badge won last, large: its ring, its name, the day it was won and the badges and
/// challenges; a click opens the tab Challenges and Badges
class BigBadgeButton : public QAbstractButton {
public:
    /// @brief The size of the ring
    static constexpr int CIRCLE = 88;

    /// @brief A button without a badge in @p parent
    explicit BigBadgeButton(QWidget* parent);

    /// @brief What it shows: a badge won (@p won) of @p kind and @p level, or none yet
    void setBadge(bool won, core::BadgeKind kind, int level, const QStringList& lines);

    /// @brief Its lines: the name in bold, then the smaller ones
    [[nodiscard]] QStringList lines() const { return m_lines; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] bool hasHeightForWidth() const override;
    [[nodiscard]] int heightForWidth(int width) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    /// @brief The ring of the badge won, or a dashed one with a cup when none is
    void paintRing(QPainter& painter, const QRectF& ring, const QColor& muted) const;
    /// @brief The first line a little larger and bold, the others smaller
    [[nodiscard]] QFont fontOf(qsizetype line) const;

    bool m_won = false;
    core::BadgeKind m_kind = core::BadgeKind::Words;
    int m_level = 0;
    QStringList m_lines;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_DETAIL_WRITING_STATS_WIDGETS_H
