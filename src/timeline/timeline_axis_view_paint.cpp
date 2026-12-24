// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_axis_view_paint.cpp
/// @brief The axis of a timeline: its painting

#include <kalahari/timeline/timeline_axis_view.h>

#include <kalahari/core/theme.h>
#include <kalahari/editor/render_context.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_document.h>
#include <kalahari/timeline/timeline_edits.h>
#include <kalahari/timeline/timeline_index.h>
#include <kalahari/timeline/timeline_scene.h>

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>

#include <algorithm>
#include <cmath>

namespace kalahari::timeline {

namespace {

using editor::HALF_PIXEL;

constexpr double CARD_RADIUS = 4.0;
constexpr double BAR_HEIGHT = 3.0;
constexpr double PADDING_X = 7.0;
constexpr double DOT = 8.0;
constexpr double HALF_DOT = DOT / 2.0;
constexpr double DOT_LEFT = 6.0;
constexpr double LABEL_TEXT_LEFT = 18.0;
constexpr double DIM_OPACITY = 0.25;
constexpr double DRAGGED_OPACITY = 0.35;
constexpr double HINT_MARGIN = 24.0;  ///< Around the hint of a timeline without events
constexpr double GHOST_OPACITY = 0.85;
constexpr double CHIP_GAP = 4.0;
constexpr double CHIP_PADDING = 4.0;
constexpr double CHIP_WIDEST = 90.0;
constexpr double CHIP_RADIUS = 3.0;  ///< Of the corners of a chip
constexpr double GUIDE_Y = 14.0;
constexpr double TICK_MAJOR = 7.0;
constexpr double TICK_MINOR = 4.0;
constexpr double LABEL_BOTTOM = 8.0;
constexpr double MAJOR_LABEL_GAP = 3.0;  ///< The label of a major tick: right of its line
constexpr double UPPER_BOTTOM = 23.0;
constexpr double HEAD_PADDING = 8.0;
constexpr double HEAD_DOT = 9.0;
constexpr double HEAD_DOT_DOWN = 2.0;  ///< The dot of a lane: lower than the padding
constexpr double HEAD_NAME_UP = 2.0;   ///< The name of a lane: higher than the padding
constexpr double HEAD_NAME_GAP = 6.0;  ///< Between the dot of a lane and its name
constexpr double TRAY_TINT = 0.12;
constexpr double LINK_OPACITY = 0.6;
constexpr double LINK_LEFT = 10.0;
constexpr double LINK_WIDTH = 2.0;  ///< Of the line through the lanes of an event's characters
constexpr double DROP_WIDTH = 2.0;
constexpr double DROP_LABEL_PADDING = 6.0;
constexpr double SELECTION_WIDTH = 2.0;
/// The frame of a chosen event: outside its edge by this much, its corners rounder by a pixel
constexpr double SELECTION_OUTSIDE = 1.5;
constexpr double FLASH = 0.5;
constexpr double GAP_LABEL_TOP = 6.0;  ///< The length of a gap: below the top of the lanes
constexpr double GAP_LABEL_PADDING = 4.0;
constexpr double UPWARD_TEXT = -90.0;  ///< The turn of a text read from the bottom up, in degrees

/// A gap drawn short over @p rect, as the axis shows it: its stripes between two lines
void paintGap(QPainter& painter, const QRectF& rect, const TimelineLook& look) {
    look.paintGapStripes(painter, rect);
    painter.setPen(QPen(look.tick, 1.0));
    painter.drawLine(rect.topLeft(), rect.bottomLeft());
    painter.drawLine(rect.topRight(), rect.bottomRight());
}

/// The text in the corner of the axis: the scale of the axis
QString cornerText(TimelineView::Scale scale) {
    switch (scale) {
        case TimelineView::Scale::Order:
            //: The corner of the axis of a timeline in the order of the story. In Polish:
            //: kolejność
            return TimelineAxisView::tr("order");
        case TimelineView::Scale::Days:
            //: The corner of the axis of a timeline in days of the story. In Polish: dni
            //: opowieści
            return TimelineAxisView::tr("days of the story");
        case TimelineView::Scale::Dates:
            break;
    }
    //: The corner of the axis of a timeline in dates. In Polish: daty
    return TimelineAxisView::tr("dates");
}

}  // namespace

void TimelineAxisView::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(viewport()->rect(), m_look.lane);
    paintLanes(painter);
    paintHeads(painter);
    paintTray(painter);
    paintHeader(painter);
    paintDrag(painter);
    paintEmptyHint(painter);
}

QString TimelineAxisView::emptyHint() {
    //: On a timeline without events. In Polish: Na tej osi nie ma jeszcze wydarzeń. Dodaj
    //: pierwsze przyciskiem „Nowe wydarzenie” na pasku nad osią, klawiszem Insert albo
    //: dwukrotnym kliknięciem osi.
    return tr("This timeline has no events yet. Add the first one with New Event in the bar "
              "above it, with Insert or with a double click on the axis.");
}

void TimelineAxisView::paintEmptyHint(QPainter& painter) const {
    if (!m_document.timeline().events().isEmpty()) {
        return;
    }
    const QRectF room = QRectF(viewport()->rect())
                            .adjusted(TimelineScene::HEAD_WIDTH + HINT_MARGIN,
                                      TimelineScene::AXIS_HEIGHT + m_scene->trayHeight() +
                                          HINT_MARGIN,
                                      -HINT_MARGIN, -HINT_MARGIN);
    painter.setFont(m_scene->titleFont());
    painter.setPen(m_look.mutedText);
    painter.drawText(room, Qt::AlignCenter | Qt::TextWordWrap, emptyHint());
}

// =============================================================================
// The axis above the lanes
// =============================================================================

void TimelineAxisView::paintHeader(QPainter& painter) const {
    const QRectF band(0.0, 0.0, viewport()->width(), TimelineScene::AXIS_HEIGHT);
    painter.fillRect(band, m_look.window);
    painter.setPen(m_look.mid);
    painter.drawLine(band.bottomLeft(), band.bottomRight());

    // The corner: what the axis measures
    painter.setFont(m_scene->smallFont());
    painter.setPen(m_look.mutedText);
    painter.drawText(QRectF(HEAD_PADDING, 0.0, TimelineScene::HEAD_WIDTH - (2 * HEAD_PADDING),
                            TimelineScene::AXIS_HEIGHT),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     cornerText(m_document.timeline().view().scale));
    painter.drawLine(QPointF(TimelineScene::HEAD_WIDTH, 0.0),
                     QPointF(TimelineScene::HEAD_WIDTH, TimelineScene::AXIS_HEIGHT));

    painter.save();
    painter.setClipRect(QRectF(TimelineScene::HEAD_WIDTH, 0.0,
                               viewport()->width() - TimelineScene::HEAD_WIDTH,
                               TimelineScene::AXIS_HEIGHT));
    painter.translate(TimelineScene::HEAD_WIDTH - horizontalScrollBar()->value(), 0.0);
    const double bottom = TimelineScene::AXIS_HEIGHT;
    const QFontMetricsF metrics(m_scene->smallFont());
    if (m_scene->ordered()) {
        painter.setPen(m_look.mutedText);
        for (qsizetype i = 0; i < m_scene->onAxis().size(); ++i) {
            const QString label = QString::number(i + 1) + QLatin1Char('.');
            const double x = m_scene->xOfSlot(static_cast<int>(i)) + 12.0;
            const double width = metrics.horizontalAdvance(label);
            painter.drawText(QPointF(x - (width / 2), bottom - LABEL_BOTTOM), label);
        }
    } else {
        for (const TimelineTick& tick : m_scene->ticks()) {
            switch (tick.kind) {
                case TimelineTick::Kind::Minor:
                    painter.setPen(core::mixedColor(m_look.window, m_look.mutedText, FLASH));
                    painter.drawLine(QPointF(tick.x, bottom - TICK_MINOR),
                                     QPointF(tick.x, bottom));
                    break;
                case TimelineTick::Kind::Major:
                    painter.setPen(m_look.mutedText);
                    painter.drawLine(QPointF(tick.x, bottom - TICK_MAJOR),
                                     QPointF(tick.x, bottom));
                    painter.setPen(m_look.text);
                    painter.drawText(QPointF(tick.x + MAJOR_LABEL_GAP, bottom - LABEL_BOTTOM),
                                     tick.label);
                    break;
                case TimelineTick::Kind::Middle: {
                    painter.setPen(m_look.text);
                    const double width = metrics.horizontalAdvance(tick.label);
                    painter.drawText(QPointF(tick.x - (width / 2), bottom - LABEL_BOTTOM),
                                     tick.label);
                    break;
                }
                case TimelineTick::Kind::Upper: {
                    QFont bold = m_scene->smallFont();
                    bold.setWeight(QFont::DemiBold);
                    painter.setFont(bold);
                    painter.setPen(m_look.mutedText);
                    painter.drawText(QPointF(tick.x, bottom - UPPER_BOTTOM), tick.label);
                    painter.setFont(m_scene->smallFont());
                    break;
                }
            }
        }
        for (const TimelineGapMark& gap : m_scene->gaps()) {
            const QRectF rect(gap.x, 0.0, gap.width, bottom);
            painter.fillRect(rect, m_look.window);
            paintGap(painter, rect, m_look);
        }
    }
    painter.restore();
}

// =============================================================================
// The tray of the events without a time
// =============================================================================

void TimelineAxisView::paintTray(QPainter& painter) const {
    if (m_scene->trayHeight() <= 0.0) {
        return;
    }
    const QRectF band(0.0, TimelineScene::AXIS_HEIGHT, viewport()->width(),
                      m_scene->trayHeight());
    painter.fillRect(band, core::mixedColor(m_look.window, m_look.palette.at(1), TRAY_TINT));
    painter.setPen(m_look.mid);
    painter.drawLine(band.bottomLeft(), band.bottomRight());
    painter.setFont(m_scene->smallFont());
    painter.setPen(m_look.mutedText);
    painter.drawText(m_scene->trayTextRect().translated(0.0, TimelineScene::AXIS_HEIGHT),
                     Qt::AlignLeft | Qt::AlignVCenter, m_scene->trayText());
    painter.save();
    painter.translate(0.0, TimelineScene::AXIS_HEIGHT);
    painter.setClipRect(QRectF(0.0, 0.0, band.width(), band.height()));
    for (const TimelineItem& item : m_scene->trayItems()) {
        paintItem(painter, item, true);
    }
    painter.restore();
}

// =============================================================================
// The lanes
// =============================================================================

void TimelineAxisView::paintLanes(QPainter& painter) const {
    const double top = m_scene->lanesTop();
    painter.save();
    painter.setClipRect(QRectF(TimelineScene::HEAD_WIDTH, top,
                               viewport()->width() - TimelineScene::HEAD_WIDTH,
                               viewport()->height() - top));
    painter.translate(TimelineScene::HEAD_WIDTH - horizontalScrollBar()->value(),
                      top - verticalScrollBar()->value());
    const double width = std::max(m_scene->width(), horizontalScrollBar()->value() +
                                                        static_cast<double>(viewport()->width()));
    const QList<TimelineLane>& lanes = m_scene->lanes();
    for (qsizetype i = 0; i < lanes.size(); ++i) {
        const TimelineLane& lane = lanes.at(i);
        const QRectF rect(0.0, lane.top, width, lane.height);
        painter.fillRect(rect, i % 2 == 0 ? m_look.lane : m_look.laneAlternate);
        painter.setPen(QPen(m_look.tick, 1.0, Qt::DashLine));
        painter.drawLine(QPointF(0.0, lane.top + GUIDE_Y), QPointF(width, lane.top + GUIDE_Y));
        painter.setPen(core::mixedColor(m_look.lane, m_look.mid, FLASH));
        painter.drawLine(rect.bottomLeft(), rect.bottomRight());
    }
    paintGaps(painter);
    if (m_document.timeline().view().lanes == TimelineView::Lanes::Characters) {
        paintCharacterLines(painter);
    }

    for (const TimelineItem& item : m_scene->items()) {
        if (m_drag && m_drag->started && m_drag->id == item.id) {
            painter.setOpacity(DRAGGED_OPACITY);
        }
        paintItem(painter, item, false);
        painter.setOpacity(1.0);
    }

    // Where a dragged event goes
    if (m_drag && m_drag->started && m_drag->valid) {
        painter.setPen(QPen(m_look.drop, DROP_WIDTH));
        painter.drawLine(QPointF(m_drag->dropX, 0.0),
                         QPointF(m_drag->dropX, m_scene->lanesHeight()));
    }
    painter.restore();
}

void TimelineAxisView::paintGaps(QPainter& painter) const {
    // The gaps drawn short, each with its length down its stripes, at the top of what shows
    const QFontMetricsF small(m_scene->smallFont());
    painter.setFont(m_scene->smallFont());
    for (const TimelineGapMark& gap : m_scene->gaps()) {
        const QRectF area(gap.x, 0.0, gap.width, m_scene->lanesHeight());
        paintGap(painter, area, m_look);
        // The label read from the bottom up, its middle at the origin, its end at the top
        QRectF label(0.0, 0.0, small.horizontalAdvance(gap.length) + (2 * GAP_LABEL_PADDING),
                     small.height());
        label.moveCenter(QPointF());
        painter.save();
        painter.translate(area.center().x(),
                          verticalScrollBar()->value() + GAP_LABEL_TOP + label.right());
        painter.rotate(UPWARD_TEXT);
        painter.fillRect(label, m_look.window);
        painter.setPen(m_look.mutedText);
        painter.drawText(label, Qt::AlignCenter, gap.length);
        painter.restore();
    }
}

void TimelineAxisView::paintCharacterLines(QPainter& painter) const {
    // An event of several characters: a line through its lanes
    for (const TimelineEvent* event : m_scene->onAxis()) {
        const QList<const TimelineItem*> items = m_scene->itemsOf(event->id);
        if (items.size() < 2) {
            continue;
        }
        double from = items.constFirst()->rect.top();
        double to = from;
        for (const TimelineItem* item : items) {
            from = std::min(from, item->rect.top());
            to = std::max(to, item->rect.top());
        }
        QColor color = m_scene->colorOf(*event);
        color.setAlphaF(static_cast<float>(LINK_OPACITY));
        painter.setPen(QPen(color, LINK_WIDTH));
        const double x = items.constFirst()->rect.left() + LINK_LEFT;
        painter.drawLine(QPointF(x, from + TimelineScene::CARD_TOP_ROOM),
                         QPointF(x, to + TimelineScene::CARD_TOP_ROOM));
    }
}

void TimelineAxisView::paintHeads(QPainter& painter) const {
    const double top = m_scene->lanesTop();
    const QRectF band(0.0, top, TimelineScene::HEAD_WIDTH, viewport()->height() - top);
    painter.fillRect(band, m_look.window);
    painter.save();
    painter.setClipRect(band);
    painter.translate(0.0, top - verticalScrollBar()->value());
    const QFontMetricsF titles(m_scene->titleFont());
    const double nameLeft = HEAD_PADDING + HEAD_DOT + HEAD_NAME_GAP;
    const double nameWidth = TimelineScene::HEAD_WIDTH - nameLeft - HEAD_PADDING;
    for (const TimelineLane& lane : m_scene->lanes()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(lane.color);
        painter.drawEllipse(QRectF(HEAD_PADDING, lane.top + HEAD_PADDING + HEAD_DOT_DOWN,
                                   HEAD_DOT, HEAD_DOT));
        painter.setFont(m_scene->titleFont());
        painter.setPen(m_look.text);
        painter.drawText(QRectF(nameLeft, lane.top + HEAD_PADDING - HEAD_NAME_UP, nameWidth,
                                titles.height()),
                         Qt::AlignLeft | Qt::AlignTop,
                         titles.elidedText(lane.name, Qt::ElideRight, nameWidth));
        //: How many events a lane of a timeline has. In Polish: %n wydarzenie / wydarzenia /
        //: wydarzeń
        const QString count = tr("%n event(s)", nullptr, lane.count);
        // "thread · 3 events", or the number alone where both do not fit
        const QFontMetricsF smallMetrics(m_scene->smallFont());
        const QString both = lane.kind + QStringLiteral(" · ") + count;
        const QString under =
            lane.kind.isEmpty() || smallMetrics.horizontalAdvance(both) > nameWidth ? count
                                                                                     : both;
        painter.setFont(m_scene->smallFont());
        painter.setPen(m_look.mutedText);
        painter.drawText(QRectF(nameLeft, lane.top + HEAD_PADDING - HEAD_NAME_UP + titles.height(),
                                nameWidth, m_scene->smallHeight()),
                         Qt::AlignLeft | Qt::AlignTop,
                         smallMetrics.elidedText(under, Qt::ElideRight, nameWidth));
        painter.setPen(m_look.mid);
        painter.drawLine(QPointF(0.0, lane.top + lane.height),
                         QPointF(TimelineScene::HEAD_WIDTH, lane.top + lane.height));
    }
    painter.restore();
    painter.setPen(m_look.mid);
    painter.drawLine(band.topRight(), band.bottomRight());
}

// =============================================================================
// An event
// =============================================================================

void TimelineAxisView::paintItem(QPainter& painter, const TimelineItem& item, bool tray) const {
    const TimelineEvent* event = m_document.timeline().event(item.id);
    if (event == nullptr) {
        return;
    }
    const QRectF& rect = item.rect;
    const bool cards = m_scene->cards();
    const QColor color = m_scene->colorOf(*event);
    const double opacity = painter.opacity();
    if (!TimelineEdits::matches(*event, m_highlight)) {
        painter.setOpacity(opacity * DIM_OPACITY);
    }
    const double radius = cards ? CARD_RADIUS : rect.height() / 2;
    QPainterPath shape;
    shape.addRoundedRect(rect.adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL), radius,
                         radius);
    QPen frame(m_look.mid, 1.0);
    if (TimelineScene::rough(*event)) {
        frame.setStyle(Qt::DashLine);
    }
    painter.setPen(frame);
    painter.setBrush(m_look.card);
    painter.drawPath(shape);

    if (cards) {
        painter.save();
        painter.setClipPath(shape);
        paintCard(painter, item, *event, color, tray);
        painter.restore();
    } else {
        paintLabel(painter, rect, *event, color);
    }
    if (isSelected(item, tray)) {
        painter.setPen(QPen(m_look.selection, SELECTION_WIDTH));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(rect.adjusted(-SELECTION_OUTSIDE, -SELECTION_OUTSIDE,
                                              SELECTION_OUTSIDE, SELECTION_OUTSIDE),
                                radius + 1.0, radius + 1.0);
    }
    painter.setOpacity(opacity);
}

bool TimelineAxisView::isSelected(const TimelineItem& item, bool tray) const {
    const QString& lane = m_document.selectedLane();
    return m_document.selected() == item.id &&
           (tray || lane.isEmpty() || lane == item.lane ||
            m_scene->itemOf(item.id, lane) == &item);
}

void TimelineAxisView::paintCard(QPainter& painter, const TimelineItem& item,
                                 const TimelineEvent& event, const QColor& color,
                                 bool tray) const {
    const QRectF& rect = item.rect;
    const QFontMetricsF small(m_scene->smallFont());
    const double bar = item.span > 0.0 ? item.span : rect.width();
    painter.fillRect(QRectF(rect.left(), rect.top(), bar, BAR_HEIGHT), color);
    double y = rect.top() + TimelineScene::CARD_TOP_ROOM;
    const double width = rect.width() - (2 * PADDING_X);
    painter.setFont(m_scene->titleFont());
    painter.setPen(m_look.text);
    painter.drawText(QRectF(rect.left() + PADDING_X, y, width, m_scene->titleHeight()),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(m_scene->titleFont())
                         .elidedText(event.title, Qt::ElideRight, width));
    y += m_scene->titleHeight() + TimelineScene::CARD_LINE_SPACING;
    painter.setFont(m_scene->smallFont());
    painter.setPen(m_look.mutedText);
    if (m_look.showTime) {
        // An event of the tray without a time says what the writer wrote of it
        QString when;
        if (!tray || event.time) {
            when = m_scene->whenOf(event);
        } else {
            when = event.timeText.isEmpty() ? TimelineWords::noTime() : event.timeText;
        }
        painter.drawText(QRectF(rect.left() + PADDING_X, y, width, m_scene->smallHeight()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         small.elidedText(when, Qt::ElideRight, width));
        y += m_scene->smallHeight() + TimelineScene::CARD_LINE_SPACING;
    }
    if (m_look.showCharacters || m_look.showPlace) {
        painter.drawText(QRectF(rect.left() + PADDING_X, y, width, m_scene->smallHeight()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         small.elidedText(m_scene->detailsOf(event), Qt::ElideRight, width));
        y += m_scene->smallHeight() + TimelineScene::CARD_LINE_SPACING;
    }
    if (m_look.showChapters) {
        paintChapterChips(painter, rect, y, event);
    }
}

void TimelineAxisView::paintChapterChips(QPainter& painter, const QRectF& rect, double y,
                                         const TimelineEvent& event) const {
    double x = rect.left() + PADDING_X;
    if (event.chapters.isEmpty()) {
        //: An event that no chapter tells. In Polish: poza książką
        x = paintChip(painter, rect, x, y, tr("not in the book"), true);
    }
    for (const QString& chapter : event.chapters) {
        const TimelineIndex::Entry* entry = m_scene->index().chapter(chapter);
        //: A chapter that was deleted. In Polish: (usunięty)
        x = paintChip(painter, rect, x, y, entry != nullptr ? entry->name : tr("(deleted)"),
                      false);
    }
}

double TimelineAxisView::paintChip(QPainter& painter, const QRectF& rect, double x, double y,
                                   const QString& text, bool off) const {
    const double room = rect.right() - PADDING_X - x;
    if (room < (2 * CHIP_PADDING) + QFontMetricsF(m_scene->smallFont()).averageCharWidth()) {
        return x;
    }
    // A chip of a deleted chapter or of none is in italics, measured as it is drawn
    QFont font = m_scene->smallFont();
    font.setItalic(off);
    const QFontMetricsF chipMetrics(font);
    const double textWidth =
        std::min({chipMetrics.horizontalAdvance(text), CHIP_WIDEST, room - (2 * CHIP_PADDING)});
    const QRectF box(x, y + 1.0, textWidth + (2 * CHIP_PADDING), m_scene->smallHeight() + 2.0);
    QPen pen(m_look.mid, 1.0);
    if (off) {
        pen.setStyle(Qt::DashLine);
    }
    painter.setPen(pen);
    painter.setBrush(m_look.window);
    painter.drawRoundedRect(box, CHIP_RADIUS, CHIP_RADIUS);
    painter.setFont(font);
    painter.setPen(m_look.mutedText);
    painter.drawText(box.adjusted(CHIP_PADDING, 0.0, -CHIP_PADDING, 0.0),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     chipMetrics.elidedText(text, Qt::ElideRight, textWidth));
    return box.right() + CHIP_GAP;
}

void TimelineAxisView::paintLabel(QPainter& painter, const QRectF& rect,
                                  const TimelineEvent& event, const QColor& color) const {
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(rect.left() + DOT_LEFT, rect.center().y() - HALF_DOT, DOT, DOT));
    painter.setFont(m_scene->font());
    painter.setPen(m_look.text);
    const double width = rect.width() - LABEL_TEXT_LEFT - PADDING_X;
    painter.drawText(QRectF(rect.left() + LABEL_TEXT_LEFT, rect.top(), width, rect.height()),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(m_scene->font()).elidedText(event.title, Qt::ElideRight, width));
}

void TimelineAxisView::paintDrag(QPainter& painter) const {
    if (!m_drag || !m_drag->started) {
        return;
    }
    const TimelineItem* item = m_scene->itemOf(m_drag->id, m_drag->lane);
    if (item == nullptr) {
        return;
    }
    // The card follows the mouse
    TimelineItem ghost = *item;
    ghost.rect = QRectF(QPointF(m_drag->at) - m_drag->grip, m_drag->size);
    painter.setOpacity(GHOST_OPACITY);
    paintItem(painter, ghost, true);
    painter.setOpacity(1.0);
    if (!m_drag->valid || m_drag->label.isEmpty()) {
        return;
    }
    // What the drop does, beside the line
    painter.setFont(m_scene->smallFont());
    const QFontMetricsF metrics(m_scene->smallFont());
    const QPointF line = fromLanes(QPointF(m_drag->dropX, 0.0));
    const double width = metrics.horizontalAdvance(m_drag->label) + (2 * DROP_LABEL_PADDING);
    const double height = metrics.height() + 4.0;
    const QRectF box(std::min(line.x() + 4.0, viewport()->width() - width - 2.0),
                     m_scene->lanesTop() + 4.0, width, height);
    painter.setPen(m_look.drop);
    painter.setBrush(m_look.window);
    painter.drawRoundedRect(box, height / 2, height / 2);
    painter.setPen(m_look.text);
    painter.drawText(box, Qt::AlignCenter, m_drag->label);
}

}  // namespace kalahari::timeline
