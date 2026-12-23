// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_checks.cpp
/// @brief The checks of a window: whether the writer can read it whole, on a small screen too

#include "kalahari_tests/program/window_checks.h"

#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_views.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/test_support/dialog_checks.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QFontMetrics>
#include <QLabel>
#include <QPoint>
#include <QPushButton>
#include <QRadioButton>
#include <QRect>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionToolButton>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <optional>

namespace kalahari::test {

namespace {

/// The pixels a text may lack before it counts as cut: the rounding of the layouts
constexpr int SLACK = 1;

/// The room that @p label needs for its text: its lines at its width when its text wraps
QSize neededByLabel(const QLabel& label) {
    if (label.wordWrap()) {
        return {0, label.heightForWidth(label.width())};
    }
    return label.minimumSizeHint();
}

/// The room that the text and the icon of @p button need inside its frame
int neededInsidePushButton(const QPushButton& button) {
    int needed = button.fontMetrics().horizontalAdvance(shownText(button));
    if (!button.icon().isNull()) {
        needed += button.iconSize().width() +
                  button.fontMetrics().horizontalAdvance(QLatin1Char(' '));
    }
    return needed;
}

/// The width inside the frame of @p button, where its text and its icon show
int widthInsideFrameOf(const QPushButton& button) {
    QStyleOptionButton option;
    option.initFrom(&button);
    const int frame = button.style()->pixelMetric(QStyle::PM_DefaultFrameWidth, &option, &button);
    return button.width() - (2 * frame);
}

/// The pixels between the icon and the text of a tool button (QToolButton::sizeHint())
constexpr int TOOL_ICON_SPACE = 4;

/// How @p button shows its text and its icon: its own choice, or that of the style
Qt::ToolButtonStyle shownStyleOf(const QToolButton& button) {
    return button.toolButtonStyle() == Qt::ToolButtonFollowStyle
               ? static_cast<Qt::ToolButtonStyle>(
                     button.style()->styleHint(QStyle::SH_ToolButtonStyle, nullptr, &button))
               : button.toolButtonStyle();
}

/// The room that the text and the icon of @p button need where they show, as Qt lays them
/// out (QCommonStyle, CE_ToolButtonLabel); none for a button that shows its icon only
std::optional<int> neededInsideToolButton(const QToolButton& button) {
    const int text = button.fontMetrics().horizontalAdvance(shownText(button));
    const int icon = button.icon().isNull() ? 0 : button.iconSize().width();
    switch (shownStyleOf(button)) {
    case Qt::ToolButtonTextOnly:
        return text;
    case Qt::ToolButtonTextBesideIcon:
        return icon > 0 ? icon + TOOL_ICON_SPACE + text : text;
    case Qt::ToolButtonTextUnderIcon:
        return std::max(icon, text);
    case Qt::ToolButtonIconOnly:
    case Qt::ToolButtonFollowStyle:
        break;
    }
    return std::nullopt;
}

/// The width inside the frame of @p button where its text and its icon show: without the
/// arrow of its menu when the arrow has a part of its own (QCommonStyle, CC_ToolButton)
int widthInsideFrameOf(const QToolButton& button) {
    QStyleOptionToolButton option;
    option.initFrom(&button);
    option.subControls = QStyle::SC_ToolButton;
    if (button.popupMode() == QToolButton::MenuButtonPopup) {
        option.features |= QStyleOptionToolButton::MenuButtonPopup;
        option.subControls |= QStyle::SC_ToolButtonMenu;
    }
    const QStyle* style = button.style();
    const int frame = style->pixelMetric(QStyle::PM_DefaultFrameWidth, &option, &button);
    return style->subControlRect(QStyle::CC_ToolButton, &option, QStyle::SC_ToolButton, &button)
               .width() -
           (2 * frame);
}

/// What of the text of @p widget does not show: "needs 120x18, has 100x18"; none when it
/// shows whole or the widget has no text of its own
std::optional<QString> cutTextOf(const QWidget& widget) {
    if (shownText(widget).isEmpty()) {
        return std::nullopt;
    }
    QSize needed;
    QSize has = widget.size();
    if (const auto* label = qobject_cast<const QLabel*>(&widget)) {
        needed = neededByLabel(*label);
    } else if (const auto* button = qobject_cast<const QPushButton*>(&widget)) {
        needed = {neededInsidePushButton(*button), 0};
        has = {widthInsideFrameOf(*button), 0};
    } else if (const auto* tool = qobject_cast<const QToolButton*>(&widget)) {
        const std::optional<int> inside = neededInsideToolButton(*tool);
        if (!inside) {
            return std::nullopt;
        }
        needed = {*inside, 0};
        has = {widthInsideFrameOf(*tool), 0};
    } else if (qobject_cast<const QCheckBox*>(&widget) != nullptr ||
               qobject_cast<const QRadioButton*>(&widget) != nullptr) {
        needed = widget.sizeHint();
    } else {
        return std::nullopt;
    }
    if (has.width() + SLACK >= needed.width() && has.height() + SLACK >= needed.height()) {
        return std::nullopt;
    }
    return QStringLiteral("needs %1x%2, has %3x%4")
        .arg(needed.width())
        .arg(needed.height())
        .arg(has.width())
        .arg(has.height());
}

/// Whether a part of @p widget only shows inside its parent: one wholly outside it does not
/// show at all, as Qt puts aside a part it does not show
bool partlyOutsideItsParent(const QWidget& widget) {
    const QWidget* parent = widget.parentWidget();
    if (parent == nullptr) {
        return false;
    }
    const QRect room = parent->rect().adjusted(-SLACK, -SLACK, SLACK, SLACK);
    return room.intersects(widget.geometry()) && !room.contains(widget.geometry());
}

/// Whether @p widget shows something the writer reads or uses: a text, an icon, a picture
bool showsContent(const QWidget& widget) {
    if (!shownText(widget).isEmpty()) {
        return true;
    }
    if (const auto* button = qobject_cast<const QAbstractButton*>(&widget)) {
        return !button->icon().isNull();
    }
    if (const auto* label = qobject_cast<const QLabel*>(&widget)) {
        return !label->pixmap().isNull();
    }
    return false;
}

/// The part of @p widget that shows in @p window: its rectangle, cut by those of the widgets
/// it is in (a list shows only the part of its contents in its view)
QRect shownPartOf(const QWidget& widget, const QWidget& window) {
    QRect part(widget.mapTo(&window, QPoint(0, 0)), widget.size());
    for (const QWidget* outer = widget.parentWidget(); outer != &window;
         outer = outer->parentWidget()) {
        part &= QRect(outer->mapTo(&window, QPoint(0, 0)), outer->size());
    }
    return part & window.rect();
}

/// The findings of @p window with @p check before the name of each check
QList<Finding> named(const QString& check, QList<Finding> findings) {
    for (Finding& finding : findings) {
        finding.check = check + finding.check;
    }
    return findings;
}

}  // namespace

QList<Finding> cutTexts(const QWidget& window) {
    QList<Finding> found;
    for (const QWidget* widget : shownWidgets(window)) {
        if (const std::optional<QString> cut = cutTextOf(*widget)) {
            found << Finding{.check = QStringLiteral("cut text"),
                             .window = classOf(window),
                             .element = describe(*widget),
                             .detail = *cut};
        }
    }
    return found;
}

QList<Finding> cutOffElements(const QWidget& window) {
    QList<Finding> found;
    QList<const QWidget*> cut;
    for (const QWidget* widget : shownWidgets(window)) {
        const bool inCut = std::ranges::any_of(
            cut, [widget](const QWidget* each) { return each->isAncestorOf(widget); });
        if (inCut || scrolls(*widget, window) || !partlyOutsideItsParent(*widget)) {
            continue;
        }
        cut << widget;
        const QRect place = widget->geometry();
        found << Finding{.check = QStringLiteral("cut off"),
                         .window = classOf(window),
                         .element = describe(*widget),
                         .detail = QStringLiteral("at %1,%2 %3x%4 in %5x%6")
                                       .arg(place.x())
                                       .arg(place.y())
                                       .arg(place.width())
                                       .arg(place.height())
                                       .arg(widget->parentWidget()->width())
                                       .arg(widget->parentWidget()->height())};
    }
    return found;
}

QList<Finding> coveredElements(const QWidget& window) {
    struct Shown {
        const QWidget* widget;
        QRect part;
    };
    QList<Shown> elements;
    for (const QWidget* widget : shownWidgets(window)) {
        const QRect part = shownPartOf(*widget, window);
        if (showsContent(*widget) && !part.isEmpty()) {
            elements << Shown{.widget = widget, .part = part};
        }
    }
    QList<Finding> found;
    for (qsizetype first = 0; first < elements.size(); ++first) {
        for (qsizetype second = first + 1; second < elements.size(); ++second) {
            const Shown& one = elements.at(first);
            const Shown& other = elements.at(second);
            const QRect common = one.part & other.part;
            if (common.width() <= SLACK || common.height() <= SLACK ||
                one.widget->isAncestorOf(other.widget) || other.widget->isAncestorOf(one.widget)) {
                continue;
            }
            found << Finding{.check = QStringLiteral("covered"),
                             .window = classOf(window),
                             .element = describe(*one.widget),
                             .detail = QStringLiteral("and %1 by %2x%3")
                                           .arg(describe(*other.widget))
                                           .arg(common.width())
                                           .arg(common.height())};
        }
    }
    return found;
}

QList<Finding> smallScreenProblems(QWidget& window) {
    const QSize room = smallScreen();
    const QSize least = window.minimumSize().expandedTo(window.minimumSizeHint());
    if (least.width() > room.width() || least.height() > room.height()) {
        return {Finding{.check = QStringLiteral("small screen"),
                        .window = classOf(window),
                        .element = QString(),
                        .detail = QStringLiteral("at least %1x%2, the screen has %3x%4")
                                      .arg(least.width())
                                      .arg(least.height())
                                      .arg(room.width())
                                      .arg(room.height())}};
    }
    const QSize before = window.size();
    window.resize(before.boundedTo(room));
    layOutNow();
    QList<Finding> found = named(QStringLiteral("small screen: "), cutTexts(window));
    found << named(QStringLiteral("small screen: "), cutOffElements(window));
    found << named(QStringLiteral("small screen: "), coveredElements(window));
    window.resize(before);
    layOutNow();
    return found;
}

}  // namespace kalahari::test
