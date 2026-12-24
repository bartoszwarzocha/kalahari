// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_book_view.h
/// @brief The time and the book: the chapters top to bottom, the time of their events left to
/// right, so that flashbacks and jumps in time show

#ifndef KALAHARI_TIMELINE_TIMELINE_BOOK_VIEW_H
#define KALAHARI_TIMELINE_TIMELINE_BOOK_VIEW_H

#include <kalahari/timeline/time_axis.h>
#include <kalahari/timeline/timeline_index.h>
#include <kalahari/timeline/timeline_look.h>

#include <QAbstractScrollArea>
#include <QList>
#include <QRectF>
#include <QSet>
#include <QString>

#include <optional>

class QFontMetricsF;
class QPainter;

namespace kalahari::timeline {

class TimelineDocument;

/// @brief The time and the book
///
/// +-------------------+----------------------------------------------+
/// |                   | 14 kwietnia 1931       ≈ 11 mies.   marzec   |
/// | Prolog            |  o                                           |
/// | Rozdział 1        |      o--                                     |
/// | Rozdział 5        |  (o)        o                                |  (o): a flashback
/// +-------------------+----------------------------------------------+
/// The book does not tell yet (2): [Ktoś zasypuje źródło] [...]
///
/// A dashed line joins the chapters in the order of reading; a ring marks a flashback: an
/// event earlier than what happened in the chapter before. A click selects an event, a double
/// click opens the window "Event"; Insert asks for a new event, Delete for the deletion of the
/// event selected (the tab adds it in the window "Event" and deletes it).
class TimelineBookView : public QAbstractScrollArea {
    Q_OBJECT

public:
    /// @brief The chapters of the book against the time of @p document
    explicit TimelineBookView(TimelineDocument& document, QWidget* parent = nullptr);

    /// @brief What the timeline knows of its book; the editor owns it
    void setIndex(const TimelineIndex* index);
    /// @brief Draw the view in @p look, and lay it out again
    void setLook(const TimelineLook& look);
    /// @brief The events that @p filter does not match are dimmed (TimelineEdits::matches())
    void setHighlight(const QString& filter);
    /// @brief Lay the view out again, after a change of the timeline or of its view
    void refresh();

    /// @brief An event of a chapter, where it is drawn
    struct Mark {
        QString id;              ///< Its event
        int row = 0;             ///< The row of its chapter, in the order of reading
        double from = 0.0;       ///< In the coordinates of the content
        double to = 0.0;         ///< Its end; from for a moment
        double y = 0.0;          ///< The middle of its row
        bool flashback = false;  ///< Earlier than what happened in the chapter before (a ring)
    };

    /// @brief An event outside the drawing: not in the book, or without a time
    struct Chip {
        QString id;   ///< Its event
        QRectF rect;  ///< Where it is drawn, in the coordinates of the content
    };

    /// @brief The events of the chapters, as drawn
    [[nodiscard]] const QList<Mark>& marks() const { return m_marks; }
    /// @brief The events outside the drawing, as drawn
    [[nodiscard]] const QList<Chip>& chips() const { return m_chips; }

signals:
    /// @brief The view says @p message in the bar under it; @p undoable offers Undo
    void told(const QString& message, bool undoable);
    /// @brief Enter or a double click: open the window "Event" of event @p id
    void eventRequested(const QString& id);
    /// @brief Ctrl+Enter: open the first chapter of event @p id
    void chapterRequested(const QString& id);
    /// @brief Insert: a new event
    void addRequested();
    /// @brief Delete: the event selected deleted
    void deleteRequested();

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    void layout();
    /// @brief Makes the time axis of the events @p linked: the widest scale at which the whole
    /// story fits the window; its width with the room after it
    double fitAxis(const QList<const TimelineEvent*>& linked);
    void layoutChips(double top);
    [[nodiscard]] QString idAt(const QPointF& point) const;
    [[nodiscard]] static QRectF markRect(const Mark& mark);
    [[nodiscard]] QColor colorOf(const QString& id) const;
    /// @brief The rows of the chapters: their stripes and their names
    void paintRows(QPainter& painter, const QFontMetricsF& metrics) const;
    /// @brief The gaps of @p axis drawn short down to @p bottom, with their lengths
    void paintGaps(QPainter& painter, const TimeAxis& axis, const QFontMetricsF& metrics,
                   double bottom) const;
    /// @brief The ticks of time axis @p axis down to @p bottom, with the days where they fit
    void paintTicks(QPainter& painter, const TimeAxis& axis, const QFontMetricsF& metrics,
                    double bottom) const;
    /// @brief The dashed path of reading: through the main event of each chapter
    void paintReadingPath(QPainter& painter) const;
    /// @brief The mark of an event: its ring of a flashback, its dot or bar, its selection
    void paintMark(QPainter& painter, const Mark& mark) const;
    /// @brief A frame around @p mark: @p around with @p corner for a bar, else a circle of
    /// @p radius
    static void paintMarkShape(QPainter& painter, const Mark& mark, const QRectF& around,
                               double corner, double radius);
    /// @brief The events outside the drawing, and the legend
    void paintOutside(QPainter& painter) const;
    void selectAcross(int direction);
    void selectDown(int direction);
    /// @brief The keys that move the selection: false for another key
    bool moveSelection(int key);
    /// @brief The other keys of the view: false for one it does not take
    bool handleKey(int key, Qt::KeyboardModifiers modifiers);

    TimelineDocument& m_document;
    const TimelineIndex* m_index;
    TimelineLook m_look;
    QString m_highlight;
    std::optional<TimeAxis> m_axis;
    QList<Mark> m_marks;
    QList<Chip> m_chips;
    QList<int> m_mainOfRow;     ///< The index in m_marks of the main event of each row; -1
    QString m_unbookedText;     ///< "The book does not tell yet (2):"
    QString m_untimedText;      ///< "In the book, but without a time (1):"
    QString m_legend;           ///< What the drawing shows
    QRectF m_unbookedRect;
    QRectF m_untimedRect;
    QRectF m_legendRect;
    double m_contentWidth = 0.0;
    double m_contentHeight = 0.0;
};

}  // namespace kalahari::timeline

#endif  // KALAHARI_TIMELINE_TIMELINE_BOOK_VIEW_H
