// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file schedule_view_input.cpp
/// @brief ScheduleView: the mouse and the keys - a bar dragged, moved and changed

#include "kalahari/core/writing_plan.h"
#include "kalahari/gui/widgets/schedule_view.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QDate>
#include <QEvent>
#include <QFocusEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPoint>
#include <QRect>
#include <QScrollBar>
#include <QString>
#include <QToolTip>

#include <algorithm>
#include <cstdlib>
#include <optional>

namespace kalahari::gui {

namespace {

/// @brief The part of the right edge of a bar that changes its end
constexpr int GRIP_PIXELS = 5;

}  // namespace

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
