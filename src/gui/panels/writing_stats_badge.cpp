// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_badge.cpp
/// @brief The badge won last, large, in the view Achievements of the Statistics panel

#include "kalahari/gui/panels/detail/writing_stats_widgets.h"

#include "kalahari/core/writing_awards.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/widgets/badge_painter.h"

#include <QFontMetrics>
#include <QKeyEvent>
#include <QPainter>
#include <QPen>
#include <QRectF>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// @brief The room around the ring and the lines
constexpr int PADDING = 12;
/// @brief The smallest ring
constexpr int SMALLEST_CIRCLE = 40;
/// @brief The room between the ring and the lines
constexpr int RING_GAP = 8;
/// @brief The narrowest lines
constexpr int LINES_MIN_WIDTH = 20;
/// @brief A height no line reaches, to measure a wrapped line in
constexpr int UNLIMITED_HEIGHT = 10000;
/// @brief The width the button asks for, and the narrowest it takes
constexpr int BUTTON_WIDTH = 200;
constexpr int BUTTON_MIN_WIDTH = 100;
/// @brief The corners of the frame, and its pen with the focus
constexpr double FRAME_RADIUS = 6.0;
constexpr double FOCUS_PEN = 2.0;
/// @brief A line in the middle of a pixel
constexpr double HALF_PIXEL = 0.5;
/// @brief The ring of a badge won
constexpr double RING_WIDTH = 3.0;
/// @brief The dashed ring when no badge is won: its pen, its dashes and its gaps
constexpr double DASHED_RING_PEN = 2.0;
constexpr double DASH = 2.0;
constexpr double DASH_GAP = 1.6;
/// @brief The first line, this many times the font
constexpr qreal NAME_SCALE = 1.1;

/// @brief The size of the ring in @p width
int circle(int width)
{
    return std::max(SMALLEST_CIRCLE, std::min(BigBadgeButton::CIRCLE, width - (2 * PADDING)));
}

/// @brief The width of the lines in @p width
int linesWidth(int width)
{
    return std::max(LINES_MIN_WIDTH, width - (2 * PADDING));
}

}  // namespace

BigBadgeButton::BigBadgeButton(QWidget* parent)
    : QAbstractButton(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

void BigBadgeButton::setBadge(bool won, core::BadgeKind kind, int level, const QStringList& lines)
{
    m_won = won;
    m_kind = kind;
    m_level = level;
    m_lines = lines;
    setAccessibleName(lines.join(QStringLiteral(". ")));
    updateGeometry();
    update();
}

QSize BigBadgeButton::sizeHint() const
{
    return {BUTTON_WIDTH, heightForWidth(BUTTON_WIDTH)};
}

QSize BigBadgeButton::minimumSizeHint() const
{
    return {BUTTON_MIN_WIDTH, heightForWidth(BUTTON_MIN_WIDTH)};
}

bool BigBadgeButton::hasHeightForWidth() const
{
    return true;
}

int BigBadgeButton::heightForWidth(int width) const
{
    const int textWidth = linesWidth(width);
    int height = PADDING + circle(width) + RING_GAP;
    for (qsizetype i = 0; i < m_lines.size(); ++i) {
        const QFontMetrics metrics(fontOf(i));
        height += metrics
                      .boundingRect(QRect(0, 0, textWidth, UNLIMITED_HEIGHT),
                                    Qt::AlignHCenter | Qt::TextWordWrap, m_lines[i])
                      .height() +
                  2;
    }
    return height + PADDING;
}

void BigBadgeButton::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor muted = SettingsPage::noteColor();
    const bool lit = hasFocus() || underMouse();
    const QRectF frame = QRectF(rect()).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL);
    painter.setPen(QPen(palette().color(lit ? QPalette::Highlight : QPalette::Mid),
                        hasFocus() ? FOCUS_PEN : 1.0));
    painter.setBrush(palette().color(QPalette::Base));
    painter.drawRoundedRect(frame, FRAME_RADIUS, FRAME_RADIUS);

    const int side = circle(width());
    QRectF ring(0, PADDING, side, side);
    ring.moveCenter({QRectF(rect()).center().x(), ring.center().y()});
    paintRing(painter, ring, muted);

    int top = static_cast<int>(ring.bottom()) + RING_GAP;
    const int textWidth = linesWidth(width());
    for (qsizetype i = 0; i < m_lines.size(); ++i) {
        const QFont font = fontOf(i);
        painter.setFont(font);
        painter.setPen(i == 0 ? palette().color(QPalette::Text) : muted);
        const QRect bounds = QFontMetrics(font).boundingRect(
            QRect(PADDING, top, textWidth, UNLIMITED_HEIGHT), Qt::AlignHCenter | Qt::TextWordWrap,
            m_lines[i]);
        painter.drawText(QRect(PADDING, top, textWidth, bounds.height()),
                         Qt::AlignHCenter | Qt::TextWordWrap, m_lines[i]);
        top += bounds.height() + 2;
    }
}

void BigBadgeButton::paintRing(QPainter& painter, const QRectF& ring, const QColor& muted) const
{
    if (m_won) {
        badge_painter::drawBadge(painter, ring, m_kind, StatsColors::current().badge(m_level), true,
                                 RING_WIDTH);
        return;
    }
    QPen pen(muted, DASHED_RING_PEN);
    pen.setStyle(Qt::DashLine);
    pen.setDashPattern({DASH, DASH_GAP});
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(ring.adjusted(1, 1, -1, -1));
    const double inset = ring.width() / 4;
    badge_painter::drawTrophy(painter, ring.adjusted(inset, inset, -inset, -inset), muted);
}

void BigBadgeButton::keyPressEvent(QKeyEvent* event)
{
    // Enter opens the tab too, as Space does
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        click();
        event->accept();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

QFont BigBadgeButton::fontOf(qsizetype line) const
{
    if (line == 0) {
        QFont bold = statsFont(font(), NAME_SCALE);
        bold.setBold(true);
        return bold;
    }
    return font();
}

}  // namespace kalahari::gui
