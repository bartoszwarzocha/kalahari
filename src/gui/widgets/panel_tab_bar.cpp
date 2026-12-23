// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file panel_tab_bar.cpp
/// @brief The tabs of panels docked one over another

#include "kalahari/gui/widgets/panel_tab_bar.h"

#include "kalahari/editor/render_context.h"
#include "kalahari/gui/utils/text_flags.h"
#include "kalahari/gui/widgets/detail/panel_tab_bar_internal.h"

#include <QCoreApplication>
#include <QHelpEvent>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QStyleOptionFocusRect>
#include <QStyleOptionTabBarBase>
#include <QTabBar>
#include <QToolTip>

#include <algorithm>
#include <numeric>
#include <utility>

namespace kalahari::gui {

using panel_tab_bar::BORDER;
using panel_tab_bar::ICON_GAP;
using panel_tab_bar::MARK;
using panel_tab_bar::NARROW_PADDING;

namespace {

/// @brief Between the tabs and the left and right of the bar
constexpr int MARGIN_X = 4;

/// @brief Between the tabs and the top and bottom of the bar
constexpr int MARGIN_Y = 3;

/// @brief Between the tabs, and between the rows
constexpr int SPACING = 2;

/// @brief The corners of a tab
constexpr qreal RADIUS = 3.0;

/// @brief The border of a tab on the middle of a pixel
using editor::HALF_PIXEL;

/// @brief Between the border of the tab in front and the frame of its focus
constexpr int FOCUS_INSET = BORDER + 2;

/// @brief The colour a flat tab is filled with: the tab in front, one under the mouse or
/// dragged (@p lit), or another
QPalette::ColorRole fillRole(bool current, bool lit) {
    if (current) {
        return QPalette::Light;
    }
    return lit ? QPalette::Midlight : QPalette::Button;
}

/// @brief Where a tab stands in its row, first and last, as the style draws it
QStyleOptionTab::TabPosition tabPosition(bool first, bool last) {
    if (first && last) {
        return QStyleOptionTab::OnlyOneTab;
    }
    if (first) {
        return QStyleOptionTab::Beginning;
    }
    return last ? QStyleOptionTab::End : QStyleOptionTab::Middle;
}

} // anonymous namespace

PanelTabBar::PanelTabBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panelTabBar"));
    setAccessibleName(tr("Panel tabs"));
    // A tab bar's focus: by the Tab key, not by a click, as Qt's tabs
    setFocusPolicy(Qt::TabFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void PanelTabBar::setTabs(const QList<Tab>& tabs, int current) {
    // A drag goes on over the same tabs in another order (a tab moved, another panel shown)
    m_pressed = -1;
    for (int i = 0; i < tabs.size(); ++i) {
        if (m_pressedKey != nullptr && tabs.at(i).key == m_pressedKey) {
            m_pressed = i;
        }
    }
    if (m_pressed < 0) {
        cancelDrag();
    }
    m_tabs = tabs;
    m_current = tabs.isEmpty() ? -1 : std::clamp(current, 0, static_cast<int>(tabs.size()) - 1);
    m_hover = -1;
    m_dropGap = -1;
    m_dropLine = QRect();
    relayout();
    updateGeometry();
}

void PanelTabBar::setCurrentIndex(int index) {
    if (index < 0 || index >= count() || index == m_current) {
        return;
    }
    m_current = index;
    update();
}

void PanelTabBar::setLook(Look look) {
    if (look == m_look) {
        return;
    }
    m_look = look;
    relayout();
    updateGeometry();
}

void PanelTabBar::setRows(Rows rows) {
    if (rows == m_rows) {
        return;
    }
    m_rows = rows;
    relayout();
    updateGeometry();
}

void PanelTabBar::setSide(Side side) {
    if (side == m_side) {
        return;
    }
    m_side = side;
    update();
}

void PanelTabBar::setIconSize(int size) {
    if (size == m_iconSize || size <= 0) {
        return;
    }
    m_iconSize = size;
    relayout();
    updateGeometry();
}

void PanelTabBar::setDrawing(Drawing drawing) {
    if (drawing == m_drawing) {
        return;
    }
    m_drawing = drawing;
    relayout();
    updateGeometry();
}

void PanelTabBar::setClosable(bool closable) {
    if (closable == m_closable) {
        return;
    }
    m_closable = closable;
    m_hoverClose = -1;
    m_pressedClose = -1;
    relayout();
    updateGeometry();
}

int PanelTabBar::marginX() const {
    return m_drawing == Drawing::Own ? MARGIN_X : 0;
}

int PanelTabBar::marginY() const {
    return m_drawing == Drawing::Own ? MARGIN_Y : 0;
}

int PanelTabBar::spacing() const {
    return m_drawing == Drawing::Own ? SPACING : 0;
}

QSize PanelTabBar::closeSize() const {
    return {style()->pixelMetric(QStyle::PM_TabCloseIndicatorWidth, nullptr, this),
            style()->pixelMetric(QStyle::PM_TabCloseIndicatorHeight, nullptr, this)};
}

QStyleOptionTab PanelTabBar::styleOption(int index) const {
    QStyleOptionTab option;
    option.initFrom(this);
    option.state &= ~(QStyle::State_HasFocus | QStyle::State_MouseOver);
    option.shape = m_side == Side::Above ? QTabBar::RoundedNorth : QTabBar::RoundedSouth;
    option.documentMode = true;
    option.tabIndex = index;
    option.text = m_tabs.at(index).name;
    if (showsIcons()) {
        option.icon = m_tabs.at(index).icon;
        option.iconSize = QSize(m_iconSize, m_iconSize);
    }
    if (m_closable && m_drawing == Drawing::Style) {
        option.rightButtonSize = closeSize();
    }
    return option;
}

QSize PanelTabBar::styleTabSize(int index, const QString& text) const {
    QStyleOptionTab option = styleOption(index);
    option.text = text;
    const QFontMetrics metrics = fontMetrics();
    const int hframe = style()->pixelMetric(QStyle::PM_TabBarTabHSpace, &option, this);
    const int vframe = style()->pixelMetric(QStyle::PM_TabBarTabVSpace, &option, this);
    const QSize icon = option.icon.isNull() ? QSize(0, 0) : option.iconSize;
    const QSize button = option.rightButtonSize.isValid() ? option.rightButtonSize : QSize(0, 0);
    // Four pixels beside the button and beside the icon, as QTabBar::tabSizeHint()
    const int padding = (button.isEmpty() ? 0 : 4) + (icon.isEmpty() ? 0 : 4);
    const QSize contents(metrics.size(Qt::TextShowMnemonic, text).width() + icon.width() +
                             hframe + button.width() + padding,
                         std::max({button.height(), metrics.height(), icon.height()}) + vframe);
    return style()->sizeFromContents(QStyle::CT_TabBarTab, &option, contents, this);
}

QRect PanelTabBar::closeRect(int index) const {
    if (!m_closable || m_drawing != Drawing::Style || index < 0 || index >= m_placed.size()) {
        return {};
    }
    // Where Qt's tab bar puts the close button of the tab, at its own size
    const QRect place = styleRect(QStyle::SE_TabBarTabRightButton, index, m_placed.at(index).rect);
    return {place.topLeft(), closeSize()};
}

QRect PanelTabBar::styleRect(QStyle::SubElement element, int index, const QRect& rect) const {
    // The style places the parts of a tab as in Qt's one row, at the top of the bar: the tab
    // goes there, and its part back to its row
    QStyleOptionTab option = styleOption(index);
    option.rect = rect.translated(0, -rect.top());
    return style()->subElementRect(element, &option, this).translated(0, rect.top());
}

int PanelTabBar::closeAt(const QPoint& pos) const {
    for (int i = 0; i < m_placed.size(); ++i) {
        if (closeRect(i).contains(pos)) {
            return i;
        }
    }
    return -1;
}

QRect PanelTabBar::tabRect(int index) const {
    return index >= 0 && index < m_placed.size() ? m_placed.at(index).rect : QRect();
}

QString PanelTabBar::shownName(int index) const {
    return index >= 0 && index < m_placed.size() ? m_placed.at(index).shown : QString();
}

QString PanelTabBar::toolTipOf(int index) const {
    if (index < 0 || index >= m_tabs.size()) {
        return {};
    }
    const Tab& tab = m_tabs.at(index);
    QString text = tab.toolTip.isEmpty() ? tab.name : tab.toolTip;
    // A name seen whole says it all, unless the tooltip says more (the panel's keys)
    if (showsNames() && shownName(index) == tab.name && text == tab.name) {
        return {};
    }
    return text;
}

int PanelTabBar::rowCount() const {
    return m_placed.isEmpty() ? 0 : m_placed.constLast().row + 1;
}

int PanelTabBar::tabAt(const QPoint& pos) const {
    for (int i = 0; i < m_placed.size(); ++i) {
        if (m_placed.at(i).rect.contains(pos)) {
            return i;
        }
    }
    return -1;
}

void PanelTabBar::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
        relayout();
        updateGeometry();
        break;
    case QEvent::PaletteChange:
    case QEvent::EnabledChange:
    case QEvent::ActivationChange:
        update();
        break;
    default:
        break;
    }
}

bool PanelTabBar::event(QEvent* event) {
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const int index = m_dragging ? -1 : tabAt(help->pos());
        const int close = m_dragging ? -1 : closeAt(help->pos());
        if (close >= 0) {
            // Qt's words for its close buttons, translated with Qt's texts
            QToolTip::showText(help->globalPos(),
                               QCoreApplication::translate("CloseButton", "Close Tab"), this,
                               closeRect(close));
            return true;
        }
        const QString text = toolTipOf(index);
        if (text.isEmpty()) {
            QToolTip::hideText();
            event->ignore();
        } else {
            QToolTip::showText(help->globalPos(), text, this, tabRect(index));
        }
        return true;
    }
    return QWidget::event(event);
}

void PanelTabBar::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    if (m_drawing == Drawing::Style) {
        paintStyleTabs(painter);
        return;
    }

    // The line between the tabs and the panel
    painter.setPen(palette().color(QPalette::Mid));
    const int lineY = m_side == Side::Above ? height() - 1 : 0;
    painter.drawLine(0, lineY, width() - 1, lineY);

    painter.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < m_placed.size(); ++i) {
        paintFlatTab(painter, i);
    }
    paintDropLine(painter);
}

void PanelTabBar::paintFlatTab(QPainter& painter, int index) const {
    const QPalette& colors = palette();
    const QRect rect = m_placed.at(index).rect;
    const bool current = index == m_current;
    const bool hover = index == m_hover && !m_dragging;
    const bool dragged = m_dragging && index == m_pressed;

    const QColor fill = colors.color(fillRole(current, hover || dragged));
    painter.setPen(colors.color(current || dragged ? QPalette::Highlight : QPalette::Mid));
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL),
                            RADIUS, RADIUS);
    if (current) {
        // The line on the side toward the panel joins the tab to it
        const int markY =
            m_side == Side::Above ? rect.bottom() - BORDER - MARK + 1 : rect.top() + BORDER;
        painter.fillRect(
            QRect(rect.left() + BORDER + 1, markY, rect.width() - (2 * BORDER) - 2, MARK),
            colors.color(QPalette::Highlight));
    }
    paintFlatContent(painter, index);
    if (current && hasFocus()) {
        QStyleOptionFocusRect focus;
        focus.initFrom(this);
        focus.rect = rect.adjusted(FOCUS_INSET, FOCUS_INSET, -FOCUS_INSET, -FOCUS_INSET);
        focus.backgroundColor = fill;
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &painter, this);
    }
}

void PanelTabBar::paintFlatContent(QPainter& painter, int index) const {
    // The icon and the name, together in the middle of the tab
    const QRect rect = m_placed.at(index).rect;
    const QString& shown = m_placed.at(index).shown;
    const bool named = !shown.isEmpty();
    const int iconWidth = showsIcons() ? m_iconSize : 0;
    const int gap = showsIcons() && named ? ICON_GAP : 0;
    const int contentWidth = iconWidth + gap + (named ? fontMetrics().horizontalAdvance(shown) : 0);
    int x = rect.left() + std::max(BORDER + NARROW_PADDING, (rect.width() - contentWidth) / 2);
    if (showsIcons()) {
        const QRect iconRect(x, rect.top() + ((rect.height() - m_iconSize) / 2), m_iconSize,
                             m_iconSize);
        m_tabs.at(index).icon.paint(&painter, iconRect, Qt::AlignCenter,
                                    isEnabled() ? QIcon::Normal : QIcon::Disabled);
        x += m_iconSize + ICON_GAP;
    }
    if (named) {
        painter.setPen(palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled,
                                       QPalette::ButtonText));
        const QRect nameRect(x, rect.top(), rect.right() - BORDER - NARROW_PADDING - x + 1,
                             rect.height());
        painter.drawText(nameRect, utils::textFlags(Qt::AlignLeft | Qt::AlignVCenter,
                                                    {Qt::TextSingleLine}),
                         shown);
    }
}

void PanelTabBar::paintDropLine(QPainter& painter) const {
    // Where a dragged tab goes
    if (m_dragging && m_dropLine.isValid()) {
        painter.fillRect(m_dropLine, palette().color(QPalette::Highlight));
    }
}

void PanelTabBar::paintStyleTabs(QPainter& painter) const {
    // Under each row the line the tabs stand on, open under the tab in front
    for (int row = 0; row < rowCount(); ++row) {
        paintStyleBase(painter, row);
    }

    // The tab in front last, over its neighbours, as Qt's tab bar draws them
    QList<int> order(count());
    std::iota(order.begin(), order.end(), 0);
    if (m_current >= 0) {
        order.move(m_current, count() - 1);
    }
    for (const int i : std::as_const(order)) {
        // Each tab drawn at the top of the bar, as in Qt's one row, and moved to its row; the
        // tab in front stays in its row, which the style would draw it beyond
        const QRect& rect = m_placed.at(i).rect;
        painter.save();
        painter.translate(0, rect.top());
        painter.setClipRect(QRect(0, 0, width(), rect.height()));
        const QStyleOptionTab option = placedOption(i);
        style()->drawControl(QStyle::CE_TabBarTab, &option, &painter, this);
        if (m_closable) {
            paintStyleClose(painter, i);
        }
        painter.restore();
    }
    paintDropLine(painter);
}

void PanelTabBar::paintStyleBase(QPainter& painter, int row) const {
    QStyleOptionTabBarBase base;
    base.initFrom(this);
    base.shape = m_side == Side::Above ? QTabBar::RoundedNorth : QTabBar::RoundedSouth;
    base.documentMode = true;
    for (int i = 0; i < m_placed.size(); ++i) {
        if (m_placed.at(i).row != row) {
            continue;
        }
        base.tabBarRect |= m_placed.at(i).rect;
        if (i == m_current) {
            base.selectedTabRect = m_placed.at(i).rect;
        }
    }
    const int overlap = style()->pixelMetric(QStyle::PM_TabBarBaseOverlap, nullptr, this);
    base.rect = m_side == Side::Above
                    ? QRect(0, base.tabBarRect.bottom() - overlap + 1, width(), overlap)
                    : QRect(0, base.tabBarRect.top(), width(), overlap);
    style()->drawPrimitive(QStyle::PE_FrameTabBarBase, &base, &painter, this);
}

QStyleOptionTab PanelTabBar::placedOption(int index) const {
    const Placed& placed = m_placed.at(index);
    QStyleOptionTab option = styleOption(index);
    option.rect = placed.rect.translated(0, -placed.rect.top());
    option.text = placed.shown;
    option.row = placed.row;
    placeInRow(option, index);
    if (index == m_current) {
        option.state |= QStyle::State_Selected;
        if (hasFocus()) {
            option.state |= QStyle::State_HasFocus;
        }
    }
    if (index == m_hover && !m_dragging) {
        option.state |= QStyle::State_MouseOver;
    }
    if (index == m_pressed && !m_dragging) {
        option.state |= QStyle::State_Sunken;
    }
    return option;
}

void PanelTabBar::placeInRow(QStyleOptionTab& option, int index) const {
    const int row = m_placed.at(index).row;
    const bool first = index == 0 || m_placed.at(index - 1).row != row;
    const bool last = index == count() - 1 || m_placed.at(index + 1).row != row;
    option.position = tabPosition(first, last);
    if (!first && index - 1 == m_current) {
        option.selectedPosition = QStyleOptionTab::PreviousIsSelected;
    } else if (!last && index + 1 == m_current) {
        option.selectedPosition = QStyleOptionTab::NextIsSelected;
    }
}

void PanelTabBar::paintStyleClose(QPainter& painter, int index) const {
    // The close button as Qt's tab bar draws it
    QStyleOption button;
    button.initFrom(this);
    button.state &= ~(QStyle::State_HasFocus | QStyle::State_MouseOver);
    button.state |= QStyle::State_AutoRaise;
    button.rect = closeRect(index).translated(0, -m_placed.at(index).rect.top());
    if (m_hoverClose == index) {
        button.state |= m_pressedClose == index ? QStyle::State_Sunken : QStyle::State_Raised;
    }
    if (index == m_current) {
        button.state |= QStyle::State_Selected;
    }
    style()->drawPrimitive(QStyle::PE_IndicatorTabClose, &button, &painter, this);
}

} // namespace kalahari::gui
