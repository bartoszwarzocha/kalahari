// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file kalahari_style.cpp
/// @brief Implementation of KalahariStyle for dynamic icon sizing, grey menu items under the
/// keys, tooltips, check boxes and checked buttons
///
/// OpenSpec #00026: KalahariStyle reads icon sizes from ArtProvider (central visual resource manager)
/// and forces style refresh when sizes change via resourcesChanged() signal.

#include "kalahari/gui/kalahari_style.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/theme.h"
#include "kalahari/editor/render_context.h"

#include <QAbstractButton>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QRect>
#include <QStyle>
#include <QStyleOption>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QWidget>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// How much of the highlight color a grey menu item under the keys gets, over the menu
constexpr double GREY_ITEM_HIGHLIGHT = 0.3;

/// How much of the highlight color a checked button with an icon gets, over the button's
constexpr double CHECKED_ICON_TINT = 0.3;

/// How much of the button's color a checked button under the mouse gets, over the highlight
constexpr double CHECKED_HOVER_SHADE = 0.15;

/// The frame of a checked button: on the edge pixels (HALF_PIXEL inside), its corners slightly
/// round
using editor::HALF_PIXEL;
constexpr double FRAME_RADIUS = 2.0;

/// A check box: its frame in the color of the text at this opacity, its corners slightly round
constexpr float CHECK_BOX_FRAME_ALPHA = 0.55F;
constexpr double CHECK_BOX_RADIUS = 2.0;

/// The tick of a checked box through three points, and the line of a partly checked one with
/// this room on both sides: shares of the box
constexpr QPointF TICK_START{0.22, 0.52};
constexpr QPointF TICK_BOTTOM{0.42, 0.72};
constexpr QPointF TICK_END{0.78, 0.30};
constexpr double PARTIAL_LINE_ROOM = 0.25;

/// How a checked button shows that it is on
enum class CheckedLook {
    None,    ///< Not a checked button: as Fusion draws it
    Filled,  ///< Text alone: in the highlight color, its text in the highlighted text's
    Tinted,  ///< With an icon (in the color of the highlight): a tint of it, framed in it
};

/// @brief How the button @p widget drawn with @p option shows that it is checked
///
/// Fusion draws a checked button only a little darker than one that is not, which is hard to
/// see (the days of writing, the buttons of a choice)
CheckedLook checkedLook(const QStyleOption* option, const QWidget* widget)
{
    const auto* button = qobject_cast<const QAbstractButton*>(widget);
    if (option == nullptr || (option->state & QStyle::State_On) == 0 || button == nullptr ||
        !button->isCheckable()) {
        return CheckedLook::None;
    }
    bool icon = !button->icon().isNull();
    if (const auto* tool = qobject_cast<const QToolButton*>(button)) {
        icon = icon && tool->toolButtonStyle() != Qt::ToolButtonTextOnly;
    }
    return icon ? CheckedLook::Tinted : CheckedLook::Filled;
}

/// @brief The panel of a checked button: filled with the highlight, or tinted and framed
void drawCheckedPanel(CheckedLook look, const QStyleOption& option, QPainter& painter)
{
    const QPalette::ColorGroup group =
        ((option.state & QStyle::State_Enabled) != 0) ? QPalette::Active : QPalette::Disabled;
    const QColor highlight = option.palette.color(group, QPalette::Highlight);
    const QColor button = option.palette.color(group, QPalette::Button);
    const bool hovered =
        ((option.state & QStyle::State_MouseOver) != 0) && ((option.state & QStyle::State_Enabled) != 0);
    QColor fill = look == CheckedLook::Filled ? highlight
                                              : core::mixedColor(button, highlight, CHECKED_ICON_TINT);
    if (hovered) {
        fill = core::mixedColor(fill, button, CHECKED_HOVER_SHADE);
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(highlight, 1.0));
    painter.setBrush(fill);
    painter.drawRoundedRect(
        QRectF(option.rect).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL),
        FRAME_RADIUS, FRAME_RADIUS);
    painter.restore();
}

/// Lines of Fusion's frame of a page of tabs on each side: its outline and the light line
/// inside it
constexpr int TAB_FRAME_LINES = 2;

/// @brief The inside of the frame of a page of tabs that Fusion draws with @p option
///
/// Within the outline and the light line inside it, and above the shadow under the frame,
/// which Fusion draws unless the tabs are at the bottom. Without the options of a tab widget
/// Fusion draws no lines.
QRect insideTabFrame(const QStyleOption& option)
{
    const auto* frame = qstyleoption_cast<const QStyleOptionTabWidgetFrame*>(&option);
    if (frame == nullptr) {
        return option.rect;
    }
    const int shadow = frame->shape == QTabBar::RoundedSouth ? 0 : 1;
    return option.rect.adjusted(TAB_FRAME_LINES, TAB_FRAME_LINES, -TAB_FRAME_LINES,
                                -(TAB_FRAME_LINES + shadow));
}

/// @brief The highlight of a grey menu item of @p option that the arrow keys or the mouse
///        rest on, softer than an enabled one's and framed; nothing for another item
///
/// The menu's color is Fusion's (PE_PanelMenu).
void drawGreyItemHighlight(const QStyleOption* option, QPainter* painter)
{
    const auto* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
    const bool greyUnderKeys = item != nullptr &&
                               item->menuItemType != QStyleOptionMenuItem::Separator &&
                               item->state.testFlag(QStyle::State_Selected) &&
                               !item->state.testFlag(QStyle::State_Enabled);
    if (!greyUnderKeys) {
        return;
    }
    const QColor highlight = item->palette.color(QPalette::Active, QPalette::Highlight);
    const QColor menu = item->palette.color(QPalette::Active, QPalette::Base).lighter(108);
    painter->save();
    painter->fillRect(item->rect, core::mixedColor(menu, highlight, GREY_ITEM_HIGHLIGHT));
    painter->setPen(highlight);
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(
        QRectF(item->rect).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL));
    painter->restore();
}

} // namespace

KalahariStyle::KalahariStyle()
    : QProxyStyle("Fusion")
{
    // Connect to ArtProvider::resourcesChanged() to force style refresh
    QObject::connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged,
                     this, &KalahariStyle::onResourcesChanged);
}

int KalahariStyle::pixelMetric(PixelMetric metric,
                                const QStyleOption* option,
                                const QWidget* widget) const {
    // Get icon sizes from ArtProvider (central source of truth)
    auto& artProvider = core::ArtProvider::getInstance();

    switch (metric) {
        case PM_SmallIconSize:
            // Used by QMenu for menu item icons
            return artProvider.getIconSize(core::IconContext::Menu);

        case PM_ToolBarIconSize:
            // Used by QToolBar
            return artProvider.getIconSize(core::IconContext::Toolbar);

        case PM_ListViewIconSize:
        case PM_IconViewIconSize:
            // Used by tree views and list views
            return artProvider.getIconSize(core::IconContext::TreeView);

        case PM_TabBarIconSize:
            // Used by tab bars
            return artProvider.getIconSize(core::IconContext::TabBar);

        case PM_ButtonIconSize:
            // Used by push buttons
            return artProvider.getIconSize(core::IconContext::Button);

        default:
            // Fall back to base Fusion style
            return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

int KalahariStyle::styleHint(StyleHint hint,
                             const QStyleOption* option,
                             const QWidget* widget,
                             QStyleHintReturn* returnData) const {
    // The mouse and the arrow keys rest also on grey menu items, as on Windows, so the status
    // bar says that such a command is in preparation (Fusion skips them)
    if (hint == SH_Menu_AllowActiveAndDisabled) {
        return 1;
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

QIcon KalahariStyle::standardIcon(StandardPixmap standardIcon,
                                   const QStyleOption* option,
                                   const QWidget* widget) const {
    auto& artProvider = core::ArtProvider::getInstance();

    // Override toolbar extension button icons to use theme-aware chevrons
    // These are the ">>" buttons shown when toolbar overflows
    switch (standardIcon) {
        case SP_ToolBarHorizontalExtensionButton:
            return artProvider.getIcon("common.chevronRight", core::IconContext::Toolbar);

        case SP_ToolBarVerticalExtensionButton:
            return artProvider.getIcon("navigation.down", core::IconContext::Toolbar);

        default:
            return QProxyStyle::standardIcon(standardIcon, option, widget);
    }
}

void KalahariStyle::polish(QWidget* widget) {
    QProxyStyle::polish(widget);
    auto* arrow = qobject_cast<QToolButton*>(widget);
    if (arrow == nullptr || !arrow->inherits("QToolBarExtension")) {
        return;
    }
    // Its icon for the toolbar's orientation, as Qt gives it (QToolBarExtension::setOrientation)
    const auto* bar = qobject_cast<const QToolBar*>(arrow->parentWidget());
    const bool vertical = bar != nullptr && bar->orientation() == Qt::Vertical;
    arrow->setIcon(standardIcon(vertical ? SP_ToolBarVerticalExtensionButton
                                         : SP_ToolBarHorizontalExtensionButton,
                                nullptr, arrow));
}

void KalahariStyle::drawControl(ControlElement element,
                                const QStyleOption* option,
                                QPainter* painter,
                                const QWidget* widget) const {
    if (element == CE_TabBarTabShape) {
        drawTabShape(option, painter, widget);
        return;
    }
    // The text of a checked button filled with the highlight: in the highlighted text's color
    if ((element == CE_ToolButtonLabel || element == CE_PushButtonLabel) &&
        checkedLook(option, widget) == CheckedLook::Filled) {
        const QPalette::ColorGroup group =
            ((option->state & State_Enabled) != 0) ? QPalette::Active : QPalette::Disabled;
        const QColor text = option->palette.color(group, QPalette::HighlightedText);
        if (const auto* tool = qstyleoption_cast<const QStyleOptionToolButton*>(option)) {
            QStyleOptionToolButton checked(*tool);
            checked.palette.setColor(group, QPalette::ButtonText, text);
            QProxyStyle::drawControl(element, &checked, painter, widget);
            return;
        }
        if (const auto* push = qstyleoption_cast<const QStyleOptionButton*>(option)) {
            QStyleOptionButton checked(*push);
            checked.palette.setColor(group, QPalette::ButtonText, text);
            QProxyStyle::drawControl(element, &checked, painter, widget);
            return;
        }
    }
    if (element == CE_MenuItem) {
        // Under the highlight the item as Fusion draws it, with its grey text: Fusion skips
        // only the highlight of a grey item
        drawGreyItemHighlight(option, painter);
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

void KalahariStyle::drawTabShape(const QStyleOption* option,
                                 QPainter* painter,
                                 const QWidget* widget) const {
    // The tab of the page in front has the page's color, which Fusion gives a tab without a
    // frame; the others keep Fusion's color, made from the buttons'
    const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(option);
    if (tab == nullptr || !tab->state.testFlag(State_Selected)) {
        QProxyStyle::drawControl(CE_TabBarTabShape, option, painter, widget);
        return;
    }
    QStyleOptionTab front(*tab);
    front.features.setFlag(QStyleOptionTab::HasFrame, false);
    QProxyStyle::drawControl(CE_TabBarTabShape, &front, painter, widget);
}

void KalahariStyle::drawPrimitive(PrimitiveElement element,
                                  const QStyleOption* option,
                                  QPainter* painter,
                                  const QWidget* widget) const {
    if (element == PE_FrameTabWidget && option != nullptr) {
        // A page of tabs in the window's color: Fusion fills it with a color made from the
        // buttons', much lighter than the window in a dark theme, where the notes of the page
        // lost their contrast. Fusion draws the frame.
        QProxyStyle::drawPrimitive(element, option, painter, widget);
        painter->fillRect(insideTabFrame(*option), option->palette.window());
        return;
    }
    if (element == PE_PanelTipLabel && option != nullptr) {
        // Tooltip: theme background with a thin frame (the palette's mid color)
        painter->save();
        painter->fillRect(option->rect, option->palette.color(QPalette::ToolTipBase));
        painter->setPen(option->palette.color(QPalette::Mid));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
        painter->restore();
        return;
    }
    // A checked button: clearly on (Fusion's tool buttons are drawn as its push buttons)
    if (element == PE_PanelButtonCommand || element == PE_PanelButtonTool) {
        if (const CheckedLook look = checkedLook(option, widget); look != CheckedLook::None) {
            drawCheckedPanel(look, *option, *painter);
            return;
        }
    }
    if (element != PE_IndicatorCheckBox || option == nullptr) {
        QProxyStyle::drawPrimitive(element, option, painter, widget);
        return;
    }
    drawCheckBox(option, painter);
}

void KalahariStyle::drawCheckBox(const QStyleOption* option, QPainter* painter) {
    const QPalette::ColorGroup group =
        option->state.testFlag(State_Enabled) ? QPalette::Active : QPalette::Disabled;
    const QPalette& palette = option->palette;
    const bool checked = (option->state & State_On) != 0;
    const bool partial = (option->state & State_NoChange) != 0;
    const bool hovered = option->state.testFlag(State_MouseOver) &&
                         option->state.testFlag(State_Enabled);

    const QRectF box = QRectF(option->rect).adjusted(1.5, 1.5, -1.5, -1.5);
    const QColor highlight = palette.color(group, QPalette::Highlight);
    QColor frame = palette.color(group, QPalette::Text);
    frame.setAlphaF(CHECK_BOX_FRAME_ALPHA);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    if (checked || partial) {
        painter->setPen(QPen(highlight, 1.0));
        painter->setBrush(highlight);
    } else {
        painter->setPen(QPen(hovered ? highlight : frame, 1.0));
        painter->setBrush(palette.color(group, QPalette::Base));
    }
    painter->drawRoundedRect(box, CHECK_BOX_RADIUS, CHECK_BOX_RADIUS);

    const QColor markColor = palette.color(group, QPalette::HighlightedText);
    const qreal penWidth = std::max<qreal>(1.5, box.width() / 7.0);
    painter->setPen(QPen(markColor, penWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    if (checked) {
        const auto inBox = [&box](QPointF share) {
            return QPointF(box.left() + (box.width() * share.x()),
                           box.top() + (box.height() * share.y()));
        };
        QPainterPath mark;
        mark.moveTo(inBox(TICK_START));
        mark.lineTo(inBox(TICK_BOTTOM));
        mark.lineTo(inBox(TICK_END));
        painter->drawPath(mark);
    } else if (partial) {
        const qreal y = box.center().y();
        painter->drawLine(QPointF(box.left() + (box.width() * PARTIAL_LINE_ROOM), y),
                          QPointF(box.right() - (box.width() * PARTIAL_LINE_ROOM), y));
    }

    painter->restore();
}

void KalahariStyle::onResourcesChanged() {
    // Force all widgets to re-query style metrics
    // This triggers repaint with new icon sizes
    if (qApp) {
        for (QWidget* widget : qApp->allWidgets()) {
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
            widget->update();
        }
    }
}

} // namespace kalahari::gui
