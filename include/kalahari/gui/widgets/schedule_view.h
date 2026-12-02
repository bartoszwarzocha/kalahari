// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view.h
/// @brief The chart of the schedule of a book: its texts on a time axis, a bar of writing and
/// a hatched bar of revisions for each, the days they were written on, today, the deadlines
/// and the forecast of the end of the book
///
/// The list of the texts stays on the left and the scale on top while the chart scrolls. The
/// bars move with the mouse and with the keyboard; each change is one planEdited().

#ifndef KALAHARI_GUI_WIDGETS_SCHEDULE_VIEW_H
#define KALAHARI_GUI_WIDGETS_SCHEDULE_VIEW_H

#include <kalahari/core/writing_goals.h>
#include <kalahari/core/writing_plan.h>
#include <kalahari/core/writing_statistics.h>
#include <kalahari/gui/widgets/stats_painter.h>

#include <QAbstractScrollArea>
#include <QDate>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>

#include <optional>
#include <utility>

namespace kalahari::gui {

/// @brief A row of the schedule: the book, a part of it or a text
struct ScheduleRow {
    /// @brief What the row is
    enum class Kind {
        Book,  ///< The whole book
        Part,  ///< A part of it
        Text   ///< A text
    };

    Kind kind = Kind::Text;  ///< What the row is
    QString id;        ///< The element; empty for the book
    QString title;     ///< Its title
    QString kindName;  ///< Of a text the name of its kind ("Chapter", "Prologue")
    QString iconId;    ///< ArtProvider id of its icon
    QString status;    ///< Of a text: "draft", "revision" or "final"
    int words = 0;     ///< Its words; of a part or the book those of its texts
    QString partId;    ///< Of a text: its part; empty outside the parts

    bool operator==(const ScheduleRow&) const = default;
};

/// @brief What the schedule shows besides the plan
struct ScheduleFacts {
    QDate today;                              ///< The writing day of now
    core::WritingRules rules;                 ///< The writing days and the days off
    int bookTargetWords = 0;                  ///< The length of the book; 0: none
    QDate bookDeadline;                       ///< The deadline of the book; invalid: none
    QDate forecast;                           ///< The day the book will be written; invalid: none
    QList<core::WritingDeadline> deadlines;   ///< The deadlines of the parts and texts
    QHash<QString, QMap<QDate, int>> written; ///< The words written on each day, by text
};

/// @brief The chart of the schedule (the tab Writing Schedule)
class ScheduleView : public QAbstractScrollArea {
    Q_OBJECT

public:
    /// @brief The scale of the time axis
    enum class Scale {
        Days,   ///< A column for each day
        Weeks,  ///< A column for each week
        Months  ///< A column for each month
    };

    /// @brief A bar of a text
    enum class Bar {
        Writing,  ///< Its writing
        Revision  ///< Its revisions
    };

    /// @brief An empty chart, until setRows() and setPlan()
    explicit ScheduleView(QWidget* parent = nullptr);

    /// @brief The book, its parts and its texts, in the order of the book
    void setRows(const QList<ScheduleRow>& rows);
    /// @brief The rows setRows() gave
    [[nodiscard]] const QList<ScheduleRow>& rows() const { return m_rows; }

    /// @brief The plan it shows
    void setPlan(const core::WritingPlan& plan);
    /// @brief The plan it shows, with the writer's changes
    [[nodiscard]] const core::WritingPlan& plan() const { return m_plan; }

    /// @brief Today, the deadlines, the forecast and the days written
    void setFacts(const ScheduleFacts& facts);
    /// @brief The facts setFacts() gave
    [[nodiscard]] const ScheduleFacts& facts() const { return m_facts; }

    /// @brief The scale of the axis; the day in the middle stays in the middle
    void setScale(Scale scale);
    /// @brief The scale of the axis
    [[nodiscard]] Scale scale() const { return m_scale; }

    /// @brief Whether the days off are shaded
    void setDaysOffShown(bool shown);
    /// @brief Whether the days off are shaded
    [[nodiscard]] bool daysOffShown() const { return m_daysOffShown; }

    /// @brief The plan does not change: the book is open read-only
    void setReadOnly(bool readOnly);
    /// @brief Whether the plan does not change
    [[nodiscard]] bool isReadOnly() const { return m_readOnly; }

    /// @brief The chosen row; -1 when there are none
    [[nodiscard]] int currentRow() const { return m_current; }
    /// @brief Choose row @p row and scroll to it
    void setCurrentRow(int row);

    /// @brief The text of the chosen row; empty when it is the book or a part
    [[nodiscard]] QString currentText() const;

    /// @brief The row of @p id (an empty id: the book); -1 when there is none
    [[nodiscard]] int rowOf(const QString& id) const;

    /// @brief Scroll so that @p day is near the left of the chart
    void showDate(const QDate& day);

    /// @brief What row @p row shows, in words: the line under the chart and the screen readers
    [[nodiscard]] QString describe(int row) const;

    /// @brief The colors of the theme again
    void refreshColors();

    /// @name The geometry, in the coordinates of the viewport (for the tests too)
    /// @{
    [[nodiscard]] QDate firstDay() const { return m_first; }  ///< The first day of the axis
    [[nodiscard]] QDate lastDay() const { return m_last; }    ///< The last day of the axis
    [[nodiscard]] int dayWidth() const;   ///< The width of a day on the chart
    [[nodiscard]] int leftWidth() const { return m_leftWidth; }  ///< The column of the titles
    [[nodiscard]] int headerHeight() const;  ///< The height of the axis above the rows
    [[nodiscard]] int rowHeight() const;     ///< The height of a row
    /// @brief The left edge of @p day on the chart
    [[nodiscard]] int xOf(const QDate& day) const;
    /// @brief The day at @p x on the chart
    [[nodiscard]] QDate dateAt(int x) const;
    /// @brief Row @p row on the chart
    [[nodiscard]] QRect rowRect(int row) const;
    /// @brief The bar @p bar of the text of row @p row; empty without one
    [[nodiscard]] QRect barRect(int row, Bar bar) const;
    /// @}

    /// @brief The bar is past its end and its work is not done: writing with fewer words than
    /// planned and not final, revisions of a text not final
    [[nodiscard]] bool isLate(int row, Bar bar) const;

    [[nodiscard]] QSize sizeHint() const override;

signals:
    /// @brief The writer changed the plan: the whole new plan
    void planEdited(const core::WritingPlan& plan);

    /// @brief Enter or a double click on a text: its plan in its window
    void editRequested(const QString& elementId);

    /// @brief Another row was chosen
    void currentChanged(int row);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool viewportEvent(QEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    /// @brief What a press of the mouse took hold of
    enum class Grip { None, Move, End, Create };

    struct Drag {
        Grip grip = Grip::None;
        Bar bar = Bar::Writing;
        int row = -1;
        QDate pressDay;
        core::TextPlan before;  ///< The plan of the text when the press came
        bool moved = false;
    };

    /// @brief The first and the last day of the axis and the scroll bars
    void updateAxis();
    void updateScrollBars();
    void updateLeftWidth();

    /// @brief The plan of @p elementId, an empty one with its id when it has none
    [[nodiscard]] core::TextPlan planOf(const QString& elementId) const;

    /// @brief Keep @p plan of a text and say so (planEdited())
    void changePlan(const core::TextPlan& plan);

    /// @brief The plan of row @p row while it is dragged, or as it is
    void applyDrag(const QDate& day);

    /// @brief The first and the last planned day of the texts of a part (@p partId) or of the
    /// book (empty @p partId with @p wholeBook)
    [[nodiscard]] std::pair<QDate, QDate> spanOf(const QString& partId, bool wholeBook) const;

    /// @brief The row under @p y; -1 when none
    [[nodiscard]] int rowAt(int y) const;

    /// @brief The deadlines shown in row @p row
    [[nodiscard]] QList<core::WritingDeadline> deadlinesOf(int row) const;

    /// @brief Paint parts of the chart
    void paintLeft(QPainter& painter, int row) const;
    void paintLane(QPainter& painter, int row) const;
    void paintTextBars(QPainter& painter, int row) const;
    void paintDeadlines(QPainter& painter, int row) const;
    void paintDaysOff(QPainter& painter, const QRect& body) const;
    void paintHeader(QPainter& painter) const;
    void paintLines(QPainter& painter, const QRect& body) const;
    /// @brief The row after the last one from @p firstRow that @p body shows
    [[nodiscard]] int visibleRowsEnd(int firstRow, const QRect& body) const;
    /// @brief The color of the selection of the row chosen: stronger with the focus
    [[nodiscard]] QColor selectionColor() const;
    /// @brief The list on the left over the chart: rows @p firstRow to @p endRow (without it)
    void paintLeftColumn(QPainter& painter, int firstRow, int endRow, const QRect& body) const;
    /// @brief The frame of the row chosen while the chart has the focus
    void paintFocusFrame(QPainter& painter, const QRect& body) const;
    /// @brief The icon and the title of row @p shown in @p rect of the list on the left
    void paintTitle(QPainter& painter, const ScheduleRow& shown, const QRect& rect) const;
    /// @brief State @p status of a text in its color, from @p x in @p rect
    void paintStatus(QPainter& painter, const QString& status, const QRect& rect, int x) const;
    /// @brief The planned days of row @p shown: of a text its writing, else its revisions; of
    ///        a part or the book the span of the plans of their texts
    [[nodiscard]] std::pair<QDate, QDate> plannedSpanOf(const ScheduleRow& shown) const;

    /// @brief What a press at @p pos in row @p row (a text) takes hold of: the end of a bar,
    ///        a bar, or the empty row to plan writing or revisions in
    [[nodiscard]] Drag dragFrom(int row, const QPoint& pos) const;
    /// @brief The bar of row @p row at @p x: at its end when @p end, else on it; none: none
    [[nodiscard]] std::optional<Bar> barAt(int row, int x, bool end) const;
    /// @brief The cursor over @p pos: what a press would take hold of
    [[nodiscard]] Qt::CursorShape cursorAt(const QPoint& pos) const;

    /// @brief The rows key @p key moves the row chosen by (the arrows, the pages); none for
    ///        another key
    [[nodiscard]] std::optional<int> rowStepOf(int key) const;
    /// @brief Key @p key choosing another row; false when it does not
    bool moveByKey(int key, Qt::KeyboardModifiers modifiers);
    /// @brief Key @p key changing the plan or the drag, scrolling, or editing the text chosen;
    ///        false when it does not
    bool changeByKey(int key, Qt::KeyboardModifiers modifiers);
    /// @brief Esc during a drag: the plan as it was before it; false without a drag
    bool cancelDrag();
    /// @brief Left or right (@p step): scroll, with Alt move the plan of the text chosen, with
    ///        Alt+Shift its end
    void changeByArrow(int step, Qt::KeyboardModifiers modifiers);
    /// @brief Enter: the text chosen to edit (editRequested()); false without one
    bool editCurrent();
    /// @brief Delete: the plan of the text chosen goes; false without one
    bool removeCurrentPlan();

    /// @brief Scroll so that @p day is @p share of the width of the chart from its left
    void scrollToDay(const QDate& day, double share);

    /// @brief The day at the left edge of the chart now
    [[nodiscard]] QDate leftDay() const;

    /// @brief The texts of the plan and the words of the texts of a part or of the book
    [[nodiscard]] std::pair<int, int> wordsAndTargetOf(int row) const;

    /// @brief A day as the chart writes it: short ("16 Nov") or with the year
    [[nodiscard]] static QString dayText(const QDate& day, bool withYear = false);
    /// @brief The days from @p from to @p to as the chart writes them, with the year at the end
    [[nodiscard]] static QString dayRange(const QDate& from, const QDate& to);

    /// @name The axis (paintHeader())
    /// @{
    /// @brief The months from @p from to @p to, their names from @p left on
    void paintMonths(QPainter& painter, const QDate& from, const QDate& to, int left,
                     int line) const;
    /// @brief The days or the weeks from @p from to @p to
    void paintDays(QPainter& painter, const QDate& from, const QDate& to, int line) const;
    /// @brief Today, the deadline and the forecast, as labels over their lines
    void paintDayLabels(QPainter& painter, int line) const;
    /// @brief The captions of the columns on the left, at @p top
    void paintCaptions(QPainter& painter, int top, int line) const;
    /// @}

    /// @name The bars of a text (paintTextBars())
    /// @{
    /// @brief The hint of a text without a plan
    void paintNoPlan(QPainter& painter, int row) const;
    /// @brief The bar of the writing with the share of its words written; where a label
    ///        after it may start, 0 without the bar
    int paintWritingBar(QPainter& painter, int row, const core::TextPlan& plan) const;
    /// @brief The hatched bar of the revisions; where a label after it may start, 0 without it
    int paintRevisionBar(QPainter& painter, int row) const;
    /// @brief What the label after the bars says: late, the words missing, the words written
    [[nodiscard]] QString barLabel(int row, const core::TextPlan& plan) const;
    /// @brief Label @p label at @p left in @p small, bold when the text is late
    void paintBarLabel(QPainter& painter, int row, int left, const QFont& small,
                       const QString& label) const;
    /// @brief The marks of the days the text was written on, under its bars
    void paintWrittenDays(QPainter& painter, int row) const;
    /// @}

    /// @name What describe() says of a row
    /// @{
    /// @brief The words of the row, with the words planned when there is a plan
    [[nodiscard]] QString wordsTextOf(int row) const;
    /// @brief Of the book: its words, its deadline, the forecast, the days planned
    [[nodiscard]] QStringList describeBook(int row) const;
    /// @brief Of a part: its texts, its words, the days planned
    [[nodiscard]] QStringList describePart(int row) const;
    /// @brief Of a text: its plan or that it has none, the days it was written on
    [[nodiscard]] QStringList describeText(int row) const;
    /// @brief Of the plan @p plan of a text: its writing, its words, its state, its revisions
    [[nodiscard]] QStringList describePlan(int row, const core::TextPlan& plan) const;
    /// @brief The state of the writing of a text: final, late, starting, the words a day left;
    ///        empty: none of them
    [[nodiscard]] QString writingState(int row, const core::TextPlan& plan) const;
    /// @brief The days the text @p id was written on
    [[nodiscard]] int writtenDaysOf(const QString& id) const;
    /// @}

    QList<ScheduleRow> m_rows;
    core::WritingPlan m_plan;
    ScheduleFacts m_facts;
    Scale m_scale = Scale::Weeks;
    bool m_daysOffShown = true;
    bool m_readOnly = false;
    int m_current = -1;
    QDate m_first;
    QDate m_last;
    int m_leftWidth = 0;
    /// @brief The widths of the columns on the left
    struct ColumnWidths {
        int title = 0;   ///< The title of a text
        int status = 0;  ///< Its state
        int words = 0;   ///< The words written of those its plan wants
        int plan = 0;    ///< The days of its plan
    };
    ColumnWidths m_columns;           ///< The widths of the columns on the left
    bool m_scrolledOnce = false;      ///< Scrolled to today once it was shown
    Drag m_drag;
    QPoint m_pressPos;
    StatsColors m_colors;
    QHash<QString, QColor> m_statusColors;  ///< By the state of a text
    QColor m_muted;                          ///< Texts less important
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_SCHEDULE_VIEW_H
