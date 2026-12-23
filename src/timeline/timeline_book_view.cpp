// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_book_view.cpp
/// @brief The time and the book

#include <kalahari/timeline/timeline_book_view.h>

#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/time_axis.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_document.h>
#include <kalahari/timeline/timeline_edits.h>
#include <kalahari/timeline/timeline_index.h>

#include <QFontMetricsF>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QToolTip>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace kalahari::timeline {

namespace {

constexpr double LABELS = 200.0;   ///< The column of the chapters
constexpr double AXIS_LEFT = 10.0;
constexpr double TOP = 40.0;
constexpr double ROW = 34.0;
constexpr double ORDER_STEP = 40.0;
constexpr double ORDER_LEFT = 14.0;
constexpr double ROOM_BESIDE = 110.0;
constexpr double ROOM_AFTER = 80.0;
constexpr double ROOM_END = 20.0;
constexpr double EDGE = 16.0;
constexpr double SHORT_FROM = 60.0;
constexpr double GAP_WIDTH = 38.0;
constexpr double LEAST_SEGMENT = 30.0;
constexpr double LABEL_ROOM = 90.0;
constexpr double HALF_LABEL_ROOM = LABEL_ROOM / 2.0;
constexpr double DOT = 6.0;
constexpr double RING = 10.0;
constexpr double BAR = 10.0;
constexpr double BAR_FROM = 6.0;
constexpr double DIM_OPACITY = 0.25;
constexpr double PADDING = 8.0;
constexpr double CHIP_PADDING = 6.0;
constexpr double CHIP_GAP = 6.0;
constexpr double CHIP_RADIUS = 3.0;         ///< Of the corners of a chip
constexpr double HIT_MARGIN = 4.0;          ///< A click this close to a mark is on it
constexpr double ORDER_TITLE_ABOVE = 14.0;  ///< The title of the order of the events, above it
constexpr double GAP_LABEL_ABOVE = 26.0;    ///< The length of a gap drawn short, above the rows
constexpr double TICK_ABOVE = 6.0;          ///< The top of a tick of the time, above the rows
constexpr double TICK_LABEL_LEFT = 3.0;     ///< A date of the time, right of its tick
constexpr double TICK_LABEL_ABOVE = 24.0;   ///< The top of a date of the time, above the rows
constexpr double READING_PATH_WIDTH = 1.2;  ///< The line of the path of reading
constexpr double OUTLINE_WIDTH = 2.0;       ///< The ring of a flashback, the selected mark, chip
constexpr double RING_MARGIN = 5.0;         ///< Around the mark of a flashback
constexpr double BAR_CORNER = BAR / 2.0;    ///< The mark of an event that lasts: round ends
constexpr double SELECTION_MARGIN = 3.0;    ///< Around the selected mark
constexpr double SELECTION_CORNER = 8.0;    ///< Of the ring of a selected bar
constexpr double TITLE_LEFT = 12.0;         ///< The title of the selected event, right of its mark
constexpr double TITLE_ABOVE = 9.0;         ///< The title's baseline, above the middle of the row
constexpr int DAYS_OF_FLASHBACK = 7;
constexpr int SCROLL_STEP = 20;
/// The scales the view tries, from the widest, until the whole story fits the window
constexpr std::array<double, 7> SCALES{26.0, 20.0, 16.0, 12.0, 9.0, 6.0, 4.0};

const TimelineIndex& emptyIndex() {
    static const TimelineIndex index;
    return index;
}

/// The events of @p inOrder in the drawing: told in a chapter and, unless the view shows the
/// order of the story (@p ordered), with a time
QList<const TimelineEvent*> linkedEvents(const QList<const TimelineEvent*>& inOrder,
                                         bool ordered) {
    QList<const TimelineEvent*> linked;
    for (const TimelineEvent* event : inOrder) {
        if (!event->chapters.isEmpty() && (ordered || event->time)) {
            linked.append(event);
        }
    }
    return linked;
}

/// Where the marks of the events stand in the drawing and when the events happen: on a time
/// axis, else in the order of the story (the events @p inOrder)
class MarkPlaces {
public:
    /// The places of the marks of events @p inOrder: on @p axis, else in this order
    MarkPlaces(const std::optional<TimeAxis>& axis, QList<const TimelineEvent*> inOrder)
        : m_axis(axis ? &*axis : nullptr), m_inOrder(std::move(inOrder)) {}

    /// Whether the drawing shows the order of the story
    [[nodiscard]] bool ordered() const { return m_axis == nullptr; }

    /// Where the mark of @p event starts, in the coordinates of the content
    [[nodiscard]] double from(const TimelineEvent& event) const {
        if (m_axis != nullptr && event.time) {
            return LABELS + AXIS_LEFT + m_axis->x(event.time->start());
        }
        return LABELS + AXIS_LEFT +
               (static_cast<double>(m_inOrder.indexOf(&event)) * ORDER_STEP) + ORDER_LEFT;
    }

    /// Where the mark of @p event ends: where it starts, for a moment
    [[nodiscard]] double to(const TimelineEvent& event) const {
        if (m_axis != nullptr && event.time && event.time->isSpan()) {
            return LABELS + AXIS_LEFT + m_axis->x(event.time->end());
        }
        return from(event);
    }

    /// When @p event happens: its first day, else its place in the order
    [[nodiscard]] double when(const TimelineEvent& event) const {
        return m_axis != nullptr && event.time ? event.time->start()
                                               : static_cast<double>(event.order);
    }

private:
    const TimeAxis* m_axis;                 ///< The time axis; null: the order of the story
    QList<const TimelineEvent*> m_inOrder;  ///< The events in the order of the story
};

/// The rows of the drawing, one for each chapter
struct BookRows {
    QList<TimelineBookView::Mark> marks;  ///< The marks of the events, row after row
    QList<int> mainOfRow;  ///< The index in marks of the main event of each row; -1 for none
};

/// Adds to @p marks the marks of the events of @p linked that chapter @p chapter, of row
/// @p row, tells; the index of the main one, the one that happens last; -1 for none
int addRow(QList<TimelineBookView::Mark>& marks, qsizetype row, const QString& chapter,
           const QList<const TimelineEvent*>& linked, const MarkPlaces& places,
           const Timeline& timeline) {
    const double y = TOP + (static_cast<double>(row) * ROW) + (ROW / 2.0);
    int main = -1;
    for (const TimelineEvent* event : linked) {
        if (!event->chapters.contains(chapter)) {
            continue;
        }
        marks.append(TimelineBookView::Mark{.id = event->id, .row = static_cast<int>(row), .from = places.from(*event),
                                            .to = places.to(*event), .y = y, .flashback = false});
        if (main < 0 ||
            places.when(*event) > places.when(*timeline.event(marks.at(main).id))) {
            main = static_cast<int>(marks.size() - 1);
        }
    }
    return main;
}

/// The rows of chapters @p rows with the marks of the events of @p linked that each tells; a
/// flashback is earlier than what happened in the chapter before
BookRows bookRows(const Timeline& timeline, const QList<TimelineIndex::Entry>& rows,
                  const QList<const TimelineEvent*>& linked, const MarkPlaces& places) {
    BookRows result;
    const double room = places.ordered() ? 1.0 : static_cast<double>(DAYS_OF_FLASHBACK);
    std::optional<double> before;
    for (qsizetype row = 0; row < rows.size(); ++row) {
        const qsizetype first = result.marks.size();
        const int main = addRow(result.marks, row, rows.at(row).id, linked, places, timeline);
        for (qsizetype i = first; i < result.marks.size(); ++i) {
            const TimelineEvent* event = timeline.event(result.marks.at(i).id);
            result.marks[i].flashback = before.has_value() && places.when(*event) < *before - room;
        }
        if (main >= 0) {
            before = places.when(*timeline.event(result.marks.at(main).id));
        }
        result.mainOfRow.append(main);
    }
    return result;
}

}  // namespace

TimelineBookView::TimelineBookView(TimelineDocument& document, QWidget* parent)
    : QAbstractScrollArea(parent),
      m_document(document),
      m_index(&emptyIndex()),
      m_look(TimelineLook::current()) {
    setFocusPolicy(Qt::StrongFocus);
    setFrameShape(QFrame::NoFrame);
    horizontalScrollBar()->setSingleStep(SCROLL_STEP);
    verticalScrollBar()->setSingleStep(SCROLL_STEP);
    //: The accessible name of the view of a timeline. In Polish: Czas i książka
    setAccessibleName(tr("Time and the book"));
    connect(&m_document, &TimelineDocument::changed, this, &TimelineBookView::refresh);
    connect(&m_document, &TimelineDocument::viewChanged, this, &TimelineBookView::refresh);
    connect(&m_document, &TimelineDocument::selectionChanged, viewport(),
            qOverload<>(&QWidget::update));
    refresh();
}

void TimelineBookView::setIndex(const TimelineIndex* index) {
    m_index = index != nullptr ? index : &emptyIndex();
    refresh();
}

void TimelineBookView::setLook(const TimelineLook& look) {
    m_look = look;
    refresh();
}

void TimelineBookView::setHighlight(const QString& filter) {
    m_highlight = filter;
    viewport()->update();
}

void TimelineBookView::refresh() {
    layout();
    viewport()->update();
}

void TimelineBookView::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    refresh();
}

// =============================================================================
// The layout
// =============================================================================

void TimelineBookView::layout() {
    const Timeline& timeline = m_document.timeline();
    const bool ordered = timeline.view().scale == TimelineView::Scale::Order;
    const QList<const TimelineEvent*> inOrder = timeline.eventsInOrder();
    const QList<const TimelineEvent*> linked = linkedEvents(inOrder, ordered);
    m_axis.reset();
    const double width = ordered
                             ? (static_cast<double>(inOrder.size()) * ORDER_STEP) + ROOM_END + EDGE
                             : fitAxis(linked);
    BookRows rows = bookRows(timeline, m_index->chapters, linked,
                             MarkPlaces(m_axis, inOrder));
    m_marks = std::move(rows.marks);
    m_mainOfRow = std::move(rows.mainOfRow);
    m_contentWidth = LABELS + width + ROOM_AFTER;
    layoutChips(TOP + (static_cast<double>(m_index->chapters.size()) * ROW) + (PADDING * 2));
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setRange(
        0, std::max(0, static_cast<int>(std::ceil(m_contentWidth - viewport()->width()))));
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(
        0, std::max(0, static_cast<int>(std::ceil(m_contentHeight - viewport()->height()))));
}

double TimelineBookView::fitAxis(const QList<const TimelineEvent*>& linked) {
    QList<TimeAxis::Span> spans;
    for (const TimelineEvent* event : linked) {
        if (event->time) {
            spans.append(TimeAxis::Span{.start = event->time->start(), .end = event->time->end()});
        }
    }
    // An overview: the days narrow until the whole story fits the window
    const double room = viewport()->width() - LABELS - ROOM_BESIDE;
    const double dayOne = static_cast<double>(m_document.timeline().dayOne()) + MIDDLE_OF_DAY;
    const TimeAxis* axis = nullptr;
    for (const double perDay : SCALES) {
        const TimeAxis::Options options{.pixelsPerDay = perDay,
                                        .roomBefore = EDGE,
                                        .roomAfter = EDGE,
                                        .compress = true,
                                        .shortFrom = SHORT_FROM,
                                        .gapWidth = GAP_WIDTH};
        axis = &m_axis.emplace(spans, options, dayOne);
        if (axis->width() + ROOM_END <= room) {
            break;
        }
    }
    return axis->width() + ROOM_END;
}

void TimelineBookView::layoutChips(double top) {
    const Timeline& timeline = m_document.timeline();
    const bool ordered = timeline.view().scale == TimelineView::Scale::Order;
    QList<const TimelineEvent*> unbooked;
    QList<const TimelineEvent*> untimed;
    for (const TimelineEvent* event : timeline.eventsInOrder()) {
        if (event->chapters.isEmpty()) {
            unbooked.append(event);
        } else if (!ordered && !event->time) {
            untimed.append(event);
        }
    }
    m_chips.clear();
    const QFontMetricsF metrics(font());
    const double right = std::max(static_cast<double>(viewport()->width()), 400.0) - PADDING;
    const double height = metrics.height() + 6.0;
    double y = top;
    const auto flow = [&](const QString& text, const QList<const TimelineEvent*>& events,
                          QRectF* rect) {
        *rect = QRectF();
        if (events.isEmpty()) {
            return;
        }
        const double textWidth = std::ceil(metrics.horizontalAdvance(text));
        *rect = QRectF(PADDING, y, textWidth, height);
        double x = PADDING + textWidth + CHIP_GAP;
        for (const TimelineEvent* event : events) {
            const double chipWidth =
                std::ceil(metrics.horizontalAdvance(event->title)) + (2 * CHIP_PADDING);
            if (x + chipWidth > right && x > PADDING) {
                x = PADDING;
                y += height + CHIP_GAP;
            }
            m_chips.append(Chip{.id = event->id, .rect = QRectF(x, y, chipWidth, height)});
            x += chipWidth + CHIP_GAP;
        }
        y += height + (CHIP_GAP * 2);
    };
    //: Under the time and the book. In Polish: Jeszcze poza książką (%1):
    m_unbookedText = tr("The book does not tell yet (%1):").arg(unbooked.size());
    //: In Polish: W książce, ale bez czasu (%1):
    m_untimedText = tr("In the book, but without a time (%1):").arg(untimed.size());
    flow(m_unbookedText, unbooked, &m_unbookedRect);
    flow(m_untimedText, untimed, &m_untimedRect);
    const double legendWidth = std::max(300.0, right - PADDING);
    //: In Polish: Przerywana linia łączy rozdziały w kolejności czytania. Obwódka oznacza
    //: retrospekcję: wydarzenie wcześniejsze niż to, co działo się w poprzednim rozdziale.
    //: Kliknięcie zaznacza wydarzenie, dwuklik otwiera okno „Wydarzenie”.
    m_legend =
        tr("The dashed line joins the chapters in the order of reading. A ring marks a "
           "flashback: an event earlier than what happened in the chapter before. A click "
           "selects an event, a double click opens the window “Event”.");
    const QRectF legendBox = metrics.boundingRect(QRectF(PADDING, y, legendWidth, 1000.0),
                                                  Qt::TextWordWrap | Qt::AlignLeft, m_legend);
    m_legendRect = QRectF(PADDING, y, legendWidth, legendBox.height());
    m_contentHeight = m_legendRect.bottom() + PADDING;
}

QRectF TimelineBookView::markRect(const Mark& mark) const {
    if (mark.to - mark.from > BAR_FROM) {
        return {mark.from, mark.y - (BAR / 2), mark.to - mark.from, BAR};
    }
    return {mark.from - DOT, mark.y - DOT, 2 * DOT, 2 * DOT};
}

QColor TimelineBookView::colorOf(const QString& id) const {
    const TimelineEvent* event = m_document.timeline().event(id);
    if (event == nullptr) {
        return m_look.none;
    }
    const QColor own = m_look.paletteColor(event->color);
    if (own.isValid()) {
        return own;
    }
    const TimelineThread* thread = m_document.timeline().thread(event->thread);
    const QColor color = thread != nullptr ? m_look.paletteColor(thread->color) : QColor();
    return color.isValid() ? color : m_look.none;
}

QString TimelineBookView::idAt(const QPointF& point) const {
    const QPointF at(point.x() + horizontalScrollBar()->value(),
                     point.y() + verticalScrollBar()->value());
    for (const Mark& mark : m_marks) {
        const QRectF hit =
            markRect(mark).adjusted(-HIT_MARGIN, -HIT_MARGIN, HIT_MARGIN, HIT_MARGIN);
        if (hit.contains(at)) {
            return mark.id;
        }
    }
    for (const Chip& chip : m_chips) {
        if (chip.rect.contains(at)) {
            return chip.id;
        }
    }
    return QString();
}

// =============================================================================
// Painting
// =============================================================================

void TimelineBookView::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(viewport()->rect(), m_look.card);
    painter.translate(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
    const QFontMetricsF metrics(font());
    const double bottom = TOP + (static_cast<double>(m_index->chapters.size()) * ROW);

    paintRows(painter, metrics);
    painter.setPen(m_look.mutedText);
    if (m_axis) {
        paintGaps(painter, *m_axis, metrics, bottom);
        paintTicks(painter, *m_axis, metrics, bottom);
    } else {
        //: Above the time and the book in the order of the story. In Polish: kolejność
        //: wydarzeń →
        painter.drawText(QPointF(LABELS + AXIS_LEFT, TOP - ORDER_TITLE_ABOVE),
                         tr("order of the events →"));
    }
    paintReadingPath(painter);
    for (const Mark& mark : m_marks) {
        paintMark(painter, mark);
    }
    paintOutside(painter);
}

void TimelineBookView::paintRows(QPainter& painter, const QFontMetricsF& metrics) const {
    const QList<TimelineIndex::Entry>& rows = m_index->chapters;
    const double width = std::max(m_contentWidth, static_cast<double>(viewport()->width()));
    for (qsizetype row = 0; row < rows.size(); ++row) {
        const QRectF rect(0.0, TOP + (static_cast<double>(row) * ROW), width, ROW);
        painter.fillRect(rect, row % 2 == 0 ? m_look.laneAlternate : m_look.lane);
        painter.setPen(m_look.text);
        painter.drawText(QRectF(PADDING, rect.top(), LABELS - (2 * PADDING), ROW),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         metrics.elidedText(rows.at(row).name, Qt::ElideRight,
                                            LABELS - (2 * PADDING)));
    }
}

void TimelineBookView::paintGaps(QPainter& painter, const TimeAxis& axis,
                                 const QFontMetricsF& metrics, double bottom) const {
    for (const TimeAxis::Gap& gap : axis.gaps()) {
        const QRectF rect(LABELS + AXIS_LEFT + gap.x, TOP - PADDING, gap.width,
                          bottom - TOP + PADDING);
        m_look.paintGapStripes(painter, rect);
        painter.setPen(m_look.mutedText);
        const QString length = StoryTime::lengthText(gap.days, m_look.style.language);
        painter.drawText(QRectF(rect.center().x() - HALF_LABEL_ROOM, TOP - GAP_LABEL_ABOVE,
                                LABEL_ROOM, metrics.height()),
                         Qt::AlignCenter, length);
    }
}

void TimelineBookView::paintTicks(QPainter& painter, const TimeAxis& axis,
                                  const QFontMetricsF& metrics, double bottom) const {
    const Timeline& timeline = m_document.timeline();
    double lastX = -std::numeric_limits<double>::infinity();
    for (const TimeAxis::Segment& segment : axis.segments()) {
        const double segmentWidth = (segment.to - segment.from) * axis.pixelsPerDay();
        if (segmentWidth < LEAST_SEGMENT) {
            continue;
        }
        const double x = LABELS + AXIS_LEFT + segment.x;
        painter.setPen(m_look.tick);
        painter.drawLine(QPointF(x, TOP - TICK_ABOVE), QPointF(x, bottom));
        if (x - lastX > LABEL_ROOM) {
            const StoryTime day = StoryTime::day(static_cast<qint64>(std::ceil(segment.from)));
            StoryTimeStyle style = m_look.style;
            style.dates = DateStyle::Words;
            const QString label = timeline.view().scale == TimelineView::Scale::Days
                                      ? day.dayText(timeline.dayOne(), style)
                                      : day.dateText(style);
            painter.setPen(m_look.mutedText);
            painter.drawText(QPointF(x + TICK_LABEL_LEFT, TOP - TICK_LABEL_ABOVE + metrics.ascent()),
                             label);
            lastX = x;
        }
    }
}

void TimelineBookView::paintReadingPath(QPainter& painter) const {
    // The path of reading: through the main event of each chapter
    QPainterPath path;
    bool started = false;
    for (const int main : m_mainOfRow) {
        if (main < 0) {
            continue;
        }
        const Mark& mark = m_marks.at(main);
        const QPointF point(std::midpoint(mark.from, mark.to), mark.y);
        if (started) {
            path.lineTo(point);
        } else {
            path.moveTo(point);
            started = true;
        }
    }
    painter.setPen(QPen(m_look.mutedText, READING_PATH_WIDTH, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

void TimelineBookView::paintMark(QPainter& painter, const Mark& mark) const {
    const TimelineEvent* event = m_document.timeline().event(mark.id);
    const QRectF rect = markRect(mark);
    const bool bar = mark.to - mark.from > BAR_FROM;
    if (mark.flashback) {
        painter.setPen(QPen(m_look.flashback, OUTLINE_WIDTH));
        painter.setBrush(Qt::NoBrush);
        paintMarkShape(painter, mark,
                       rect.adjusted(-RING_MARGIN, -RING_MARGIN, RING_MARGIN, RING_MARGIN), RING,
                       RING);
    }
    painter.setOpacity(event != nullptr && TimelineEdits::matches(*event, m_highlight)
                           ? 1.0
                           : DIM_OPACITY);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colorOf(mark.id));
    if (bar) {
        painter.drawRoundedRect(rect, BAR_CORNER, BAR_CORNER);
    } else {
        painter.drawEllipse(rect);
    }
    painter.setOpacity(1.0);
    if (mark.id == m_document.selected() && event != nullptr) {
        painter.setPen(QPen(m_look.selection, OUTLINE_WIDTH));
        painter.setBrush(Qt::NoBrush);
        paintMarkShape(painter, mark,
                       rect.adjusted(-SELECTION_MARGIN, -SELECTION_MARGIN, SELECTION_MARGIN,
                                     SELECTION_MARGIN),
                       SELECTION_CORNER, DOT + SELECTION_MARGIN);
        painter.setPen(m_look.text);
        painter.drawText(QPointF(mark.to + TITLE_LEFT, mark.y - TITLE_ABOVE), event->title);
    }
}

void TimelineBookView::paintMarkShape(QPainter& painter, const Mark& mark, const QRectF& around,
                                      double corner, double radius) {
    if (mark.to - mark.from > BAR_FROM) {
        painter.drawRoundedRect(around, corner, corner);
    } else {
        painter.drawEllipse(QPointF(mark.from, mark.y), radius, radius);
    }
}

void TimelineBookView::paintOutside(QPainter& painter) const {
    // The events outside the drawing
    painter.setPen(m_look.mutedText);
    if (!m_unbookedRect.isNull()) {
        painter.drawText(m_unbookedRect, Qt::AlignLeft | Qt::AlignVCenter, m_unbookedText);
    }
    if (!m_untimedRect.isNull()) {
        painter.drawText(m_untimedRect, Qt::AlignLeft | Qt::AlignVCenter, m_untimedText);
    }
    const QString selected = m_document.selected();
    for (const Chip& chip : m_chips) {
        const TimelineEvent* event = m_document.timeline().event(chip.id);
        if (event == nullptr) {
            continue;
        }
        painter.setPen(QPen(chip.id == selected ? m_look.selection : m_look.mid,
                            chip.id == selected ? OUTLINE_WIDTH : 1.0));
        painter.setBrush(m_look.window);
        painter.drawRoundedRect(chip.rect, CHIP_RADIUS, CHIP_RADIUS);
        painter.setPen(m_look.text);
        painter.drawText(chip.rect, Qt::AlignCenter, event->title);
    }
    painter.setPen(m_look.mutedText);
    painter.drawText(m_legendRect, Qt::TextWordWrap | Qt::AlignLeft, m_legend);
}

// =============================================================================
// The keys and the mouse
// =============================================================================

void TimelineBookView::selectAcross(int direction) {
    QList<const Mark*> sequence;
    for (const Mark& mark : m_marks) {
        sequence.append(&mark);
    }
    std::stable_sort(sequence.begin(), sequence.end(),
                     [](const Mark* a, const Mark* b) { return a->from < b->from; });
    QStringList ids;
    for (const Mark* mark : sequence) {
        if (!ids.contains(mark->id)) {
            ids.append(mark->id);
        }
    }
    if (ids.isEmpty()) {
        return;
    }
    const qsizetype at = ids.indexOf(m_document.selected());
    const qsizetype to = at < 0 ? 0 : std::clamp<qsizetype>(at + direction, 0, ids.size() - 1);
    m_document.select(ids.at(to));
}

void TimelineBookView::selectDown(int direction) {
    const Mark* current = nullptr;
    for (const Mark& mark : m_marks) {
        if (mark.id == m_document.selected()) {
            current = &mark;
            break;
        }
    }
    if (current == nullptr) {
        selectAcross(1);
        return;
    }
    const int rows = static_cast<int>(m_index->chapters.size());
    for (int row = current->row + direction; row >= 0 && row < rows; row += direction) {
        const Mark* nearest = nullptr;
        double distance = std::numeric_limits<double>::max();
        for (const Mark& mark : m_marks) {
            if (mark.row == row && std::abs(mark.from - current->from) < distance) {
                distance = std::abs(mark.from - current->from);
                nearest = &mark;
            }
        }
        if (nearest != nullptr) {
            m_document.select(nearest->id);
            return;
        }
    }
}

bool TimelineBookView::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride) {
        auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers modifiers = key->modifiers() & ~Qt::KeypadModifier;
        const int code = key->key();
        const bool own =
            (modifiers == Qt::NoModifier &&
             (code == Qt::Key_Return || code == Qt::Key_Enter || code == Qt::Key_Home ||
              code == Qt::Key_End || code == Qt::Key_Escape || code == Qt::Key_Left ||
              code == Qt::Key_Right || code == Qt::Key_Up || code == Qt::Key_Down)) ||
            (modifiers == Qt::ControlModifier &&
             (code == Qt::Key_Z || code == Qt::Key_Y || code == Qt::Key_Return ||
              code == Qt::Key_Enter));
        if (own) {
            event->accept();
            return true;
        }
    }
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const QString id = idAt(viewport()->mapFrom(this, help->pos()));
        const TimelineEvent* shown = m_document.timeline().event(id);
        if (shown != nullptr) {
            QToolTip::showText(help->globalPos(),
                               shown->title + QStringLiteral(" – ") +
                                   TimelineWords::when(m_document.timeline(), *shown, m_look),
                               this);
        } else {
            QToolTip::hideText();
            event->ignore();
        }
        return true;
    }
    return QAbstractScrollArea::event(event);
}

void TimelineBookView::keyPressEvent(QKeyEvent* event) {
    const int key = event->key();
    if (moveSelection(key) || handleKey(key, event->modifiers())) {
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

bool TimelineBookView::moveSelection(int key) {
    switch (key) {
    case Qt::Key_Left:
    case Qt::Key_Right:
        selectAcross(key == Qt::Key_Left ? -1 : 1);
        return true;
    case Qt::Key_Up:
    case Qt::Key_Down:
        selectDown(key == Qt::Key_Up ? -1 : 1);
        return true;
    case Qt::Key_Home:
    case Qt::Key_End:
        selectAcross(key == Qt::Key_Home ? -static_cast<int>(m_marks.size())
                                         : static_cast<int>(m_marks.size()));
        return true;
    default:
        return false;
    }
}

bool TimelineBookView::handleKey(int key, Qt::KeyboardModifiers modifiers) {
    const bool control = (modifiers & Qt::ControlModifier) != 0;
    const QString selected = m_document.selected();
    switch (key) {
    case Qt::Key_Escape:
        m_document.select(QString());
        return true;
    case Qt::Key_Insert:
        emit addRequested();
        return true;
    case Qt::Key_Delete:
        if (!selected.isEmpty()) {
            emit deleteRequested();
        }
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (selected.isEmpty()) {
            return true;
        }
        if (control) {
            emit chapterRequested(selected);
        } else {
            emit eventRequested(selected);
        }
        return true;
    case Qt::Key_Z:
    case Qt::Key_Y:
        if (!control) {
            return false;
        }
        emit told(TimelineEdits::undoOrRedo(
                      m_document, key == Qt::Key_Y || (modifiers & Qt::ShiftModifier) != 0),
                  false);
        return true;
    default:
        return false;
    }
}


void TimelineBookView::mousePressEvent(QMouseEvent* event) {
    setFocus(Qt::MouseFocusReason);
    m_document.select(idAt(event->position()));
}

void TimelineBookView::mouseDoubleClickEvent(QMouseEvent* event) {
    const QString id = idAt(event->position());
    if (!id.isEmpty()) {
        emit eventRequested(id);
    }
}

}  // namespace kalahari::timeline
