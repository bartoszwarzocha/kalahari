// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_bar.h
/// @brief The statistics bar above the tabs of the texts: the graph of today's writing, or one
/// line

#ifndef KALAHARI_GUI_WIDGETS_WRITING_STATS_BAR_H
#define KALAHARI_GUI_WIDGETS_WRITING_STATS_BAR_H

#include <kalahari/core/writing_statistics.h>
#include <kalahari/gui/widgets/stats_painter.h>
#include <kalahari/gui/writing_stats_model.h>

#include <QList>
#include <QWidget>

#include <utility>

class QFontMetricsF;
class QToolButton;

namespace kalahari::gui {

/// @brief The statistics bar
///
/// One graph on the whole bar, from the top to the bottom, in layers: the grid of the hours,
/// the words of each piece of the day (a thin line with a translucent fill), the words of today
/// adding up toward the dashed line of the daily goal (in the color of the pace of work, or of
/// the goal reached), "now", and in small print the words of today with the goal and the pace
/// of work, the time of writing and the days in a row. The texts and the buttons never cover
/// the data: the hours of the graph end before them, and the grid runs on under them.
///
/// The graph shows the day from the left, filling up toward the right as the day goes on, or
/// "now" in the middle, with the graph moving through it from the right to the left; the
/// button beside the fold button switches them (stats.bar.graphMode).
///
/// Folded, the bar is one line with the same texts and a mini graph (today, the last 7 or 30
/// days; a click goes on to the next), filling up with the color of the pace of work as the
/// words of the day grow.
///
/// The button that folds and unfolds it is always in its top right corner; beside it are the
/// buttons of the goals, the Statistics panel and the settings. The settings
/// "stats.bar.*" say how it looks; it follows them and the colors of the theme.
class WritingStatsBar : public QWidget {
    Q_OBJECT

public:
    /// @brief The least height of the graph: all the texts and buttons fit
    static constexpr int MIN_GRAPH_HEIGHT = 83;
    /// @brief The greatest height of the graph
    static constexpr int MAX_GRAPH_HEIGHT = 400;
    /// @brief The height of the folded bar
    static constexpr int LINE_HEIGHT = 24;
    /// @brief The size of the buttons
    static constexpr int BUTTON_SIZE = 20;

    /// @brief What the mini graph of the line shows
    enum class MiniGraph {
        Today,  ///< The words of today, piece by piece
        Week,   ///< The words of the last 7 days, day by day
        Month   ///< The words of the last 30 days, day by day
    };

    /// @brief How the graph shows the day: from the left ("day"), or with now in the middle
    /// and the hours moving to the left ("now")
    enum class GraphMode {
        Day,         ///< The day from its start on the left
        NowInMiddle  ///< Now in the middle, the hours moving to the left
    };

    /// @brief The bar of the numbers of @p model
    explicit WritingStatsBar(WritingStatsModel* model, QWidget* parent = nullptr);

    /// @brief Read the settings and the numbers again and repaint
    void refresh();

    /// @brief The bar is folded to one line (stats.bar.mode is "line", or foldForScreen())
    [[nodiscard]] bool isFolded() const { return m_folded; }

    /// @brief Fold the bar on a small screen, where the text needs the height: in this window,
    ///        until the writer unfolds it; stats.bar.mode stays as the writer chose
    void foldForScreen();

    /// @brief What the mini graph shows (stats.bar.miniGraph)
    [[nodiscard]] MiniGraph miniGraph() const { return m_miniGraph; }

    /// @brief How the graph shows the day (stats.bar.graphMode)
    [[nodiscard]] GraphMode graphMode() const { return m_graphMode; }

    /// @brief The texts of the bar, as they are shown now (for the tests and the readers of
    /// the screen): words and the pace of work, time, days in a row
    [[nodiscard]] QStringList texts() const;

    /// @brief What the texts mean, with the numbers of now: the tooltip of the texts
    [[nodiscard]] QString textsToolTip() const;

    /// @brief The minutes of the day at the left and the right edges of the data of the graph
    /// (now in the middle: before the start and after the end of the day too)
    [[nodiscard]] std::pair<double, double> shownMinutes() const {
        return {m_fromMinute, m_toMinute};
    }

    /// @brief Now, in minutes from the start of the writing day
    [[nodiscard]] qint64 nowMinute() const { return m_nowMinute; }

    /// @brief The x of @p minute of the day on the graph
    [[nodiscard]] double xOfMinute(double minute) const;

    /// @brief The rectangle of the data of the graph, without the texts and the buttons
    [[nodiscard]] QRectF plotRect() const { return m_plot; }

    /// @brief The rectangle of the texts on the graph
    [[nodiscard]] QRectF textsRect() const { return m_textsRect; }

    /// @brief The button that folds and unfolds the bar
    [[nodiscard]] QToolButton* foldButton() const { return m_fold; }

    /// @brief The button of the mini graph of the line
    [[nodiscard]] QToolButton* miniGraphButton() const { return m_mini; }

    /// @brief The button that puts now in the middle of the graph, and back (checked: now in
    /// the middle)
    [[nodiscard]] QToolButton* graphModeButton() const { return m_graphModeButton; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

signals:
    /// @brief The button of the goals was clicked
    void goalsRequested();
    /// @brief The button of the Statistics panel was clicked
    void panelRequested();
    /// @brief The button of the settings was clicked
    void settingsRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    /// @brief A part of a text in one color
    struct Run {
        QString text;
        QColor color;
        bool bold = false;
    };

    /// @brief One text of the bar, with its mark
    struct Text {
        QList<Run> runs;
        bool hasGlyph = false;
        stats_painter::Glyph glyph = stats_painter::Glyph::Clock;
        QColor glyphColor;

        [[nodiscard]] QString plain() const;
    };

    /// @brief The margin of the texts on the graph, at each side
    static constexpr int TEXTS_PADDING = 6;

    /// @brief The settings of the bar
    void readSettings();
    /// @brief The numbers of now, from the model, and the texts
    void readNumbers();
    /// @brief The pieces, the words, the goal, the pace of work and now of @p today
    void readToday(const core::WritingStatistics& statistics, const QDate& today);
    /// @brief The pieces and the minutes of the day the graph shows
    void placeHours();
    /// @brief The values and the sum of the mini graph of the line
    void readMiniGraph(const core::WritingStatistics& statistics, const QDate& today);
    /// @brief The texts of the graph and of the line, and the color of the pace of work
    void makeTexts();
    /// @brief The words of today and the pace of work, or the goal reached (@p done)
    void addWordsTexts(bool done);
    /// @brief The sentence of the words of today, with %1 for them and %2 for the goal
    [[nodiscard]] QString wordsPattern() const;
    /// @brief The words of today with the goal, the numbers in their colors
    [[nodiscard]] Text wordsText(const QColor& wordsColor) const;
    /// @brief The buttons and the places of the parts of the bar
    void layoutParts();
    /// @brief The buttons in the top right corner, at @p top: in one row or in a column
    void placeButtons(int top);
    /// @brief The mini graph of the line in its place, with its text
    void placeMiniGraph();
    /// @brief The width of the mini graph of the line
    [[nodiscard]] int miniGraphWidth() const;
    /// @brief The data of the graph and its texts in their places
    void placeGraph();
    /// @brief The texts of the graph, @p box wide, under the line of the goal
    void placeGraphTexts(double box);
    void updateIcons();
    void paintGraph(QPainter& painter) const;
    /// @brief The grid of the hours and its rows, on the whole bar
    void paintGrid(QPainter& painter) const;
    /// @brief The words of each piece up to @p lastPiece, a thin line with a translucent fill
    void paintPieces(QPainter& painter, int lastPiece) const;
    /// @brief The line of the daily goal and the words of today adding up to @p lastPiece
    void paintCumulative(QPainter& painter, int lastPiece) const;
    /// @brief The line of now and, with the words of today, their dot
    void paintNow(QPainter& painter, int lastPiece) const;
    /// @brief The hours in small print at the bottom of the grid
    void paintHours(QPainter& painter) const;
    /// @brief The label of the hour at @p minute, where it fits on the data
    void paintHour(QPainter& painter, const QFontMetricsF& metrics, int minute,
                   const QString& label) const;
    /// @brief The texts of the graph in their box
    void paintGraphTexts(QPainter& painter) const;
    /// @brief The minutes between the labels of the hours: a step of two hours that fits
    ///        labels @p labelWidth wide
    [[nodiscard]] int hoursStep(double labelWidth) const;
    /// @brief The words at the top of the graph of the words of today
    [[nodiscard]] double wordsTop() const;
    /// @brief The height on the graph of @p words of today
    [[nodiscard]] double wordsY(double words) const;
    /// @brief The words of the pieces before @p end
    [[nodiscard]] double wordsBefore(int end) const;
    void paintLine(QPainter& painter);
    /// @brief The mini graph of the line and its text, in its button
    void paintMiniGraph(QPainter& painter, const QRect& area) const;
    /// @brief Draw a text with its mark, from @p x on the line of @p baseline
    /// @return The x after it
    double drawText(QPainter& painter, const Text& text, double x, double baseline) const;
    [[nodiscard]] double textWidth(const Text& text) const;
    [[nodiscard]] QFont smallFont(bool bold = false) const;
    /// @brief The height of a row of the texts on the graph
    [[nodiscard]] int rowHeight() const;
    /// @brief The height the graph needs: the settings, the buttons and the texts
    [[nodiscard]] int graphHeight() const;
    /// @brief The piece under @p x on the graph; -1 outside
    [[nodiscard]] int pieceAt(double x) const;
    [[nodiscard]] QString pieceToolTip(int piece) const;
    [[nodiscard]] QString miniGraphText() const;
    /// @brief The texts in the order the line shows them, or the rows of the graph
    [[nodiscard]] QList<const Text*> lineParts() const;
    void cycleMiniGraph();

    // Plain, cleared when the statistics go: clang-tidy's analyzer reports a QPointer as a use
    // of freed memory
    WritingStatsModel* m_model{nullptr};
    QToolButton* m_fold{nullptr};
    QToolButton* m_goals{nullptr};
    QToolButton* m_panel{nullptr};
    QToolButton* m_settings{nullptr};
    QToolButton* m_mini{nullptr};
    QToolButton* m_graphModeButton{nullptr};

    // Settings
    bool m_folded = false;
    bool m_foldedForScreen = false;  ///< Folded by foldForScreen(), not by the writer
    int m_graphHeight = MIN_GRAPH_HEIGHT;
    bool m_textsLeft = false;
    bool m_showWords = true;
    bool m_showTime = true;
    bool m_showStreak = true;
    bool m_showPieces = true;
    bool m_showCumulative = true;
    MiniGraph m_miniGraph = MiniGraph::Week;
    GraphMode m_graphMode = GraphMode::Day;
    // The whole day in the shortest pieces, until readSettings()
    int m_pieceMinutes = core::ACTIVITY_SLOT_MINUTES;
    int m_fromHour = 0;
    int m_toHour = core::HOURS_PER_DAY;

    // Numbers
    StatsColors m_colors;
    QList<DayPiece> m_pieces;      ///< The pieces of today
    /// The minutes of the clock a writing day starts at
    int m_dayStart = core::WritingRules().dayStartMinutes;
    qint64 m_nowMinute = 0;        ///< Now, in minutes from the start of the day
    int m_firstPiece = 0;          ///< The first piece on the graph
    int m_endPiece = 0;            ///< The piece after the last on the graph
    int m_dayFirstPiece = 0;       ///< The first piece of the hours of the settings
    double m_fromMinute = 0;       ///< The minute of the day at the left edge of the data
    double m_toMinute = 0;         ///< At the right edge
    int m_words = 0;               ///< The words of today that count
    int m_goal = 0;                ///< The daily goal of today; 0: none
    qint64 m_activeMs = 0;
    int m_streak = 0;
    core::WritingTemperature m_temperature = core::WritingTemperature::Unknown;
    QList<int> m_miniValues;
    int m_miniSum = 0;
    core::GoalCounting m_counting = core::GoalCounting::Net;
    QColor m_stateColor;           ///< The pace of work, or the goal reached
    QList<Text> m_texts;           ///< The rows of the texts on the graph
    Text m_lineText;               ///< The words and the pace of work in one line

    // Places
    QRectF m_plot;
    QRectF m_textsRect;
    QRect m_miniRect;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_WRITING_STATS_BAR_H
