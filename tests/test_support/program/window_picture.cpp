// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_picture.cpp
/// @brief What the writer sees of a window, part by part

#include "kalahari_tests/program/window_picture.h"

#include "kalahari_tests/program/window_elements.h"

#include <QAbstractButton>
#include <QAction>
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDockWidget>
#include <QEvent>
#include <QImage>
#include <QKeySequence>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QShowEvent>
#include <QStatusBar>
#include <QToolBar>
#include <QWidget>
#include <QWidgetAction>

#include <array>

namespace kalahari::test {

namespace {

/// The colors of an element that the writer sees
constexpr std::array<QPalette::ColorRole, 9> SEEN_COLORS = {
    QPalette::Window, QPalette::WindowText, QPalette::Base,
    QPalette::Text,   QPalette::Button,     QPalette::ButtonText,
    QPalette::Highlight, QPalette::HighlightedText, QPalette::PlaceholderText};

/// The name of @p widget among the parts of its kind: its name, else its title
QString nameOf(const QWidget& widget) {
    return widget.objectName().isEmpty() ? widget.windowTitle() : widget.objectName();
}

/// The part of @p window that @p widget is in, and whether @p widget is the whole part
QString partOf(const QWidget& widget, const QWidget& window) {
    const auto* main = qobject_cast<const QMainWindow*>(&window);
    for (const QWidget* each = &widget; each != nullptr && each != &window;
         each = each->parentWidget()) {
        if (qobject_cast<const QDockWidget*>(each) != nullptr) {
            return QStringLiteral("panel ") + nameOf(*each);
        }
        if (qobject_cast<const QToolBar*>(each) != nullptr) {
            return QStringLiteral("toolbar ") + nameOf(*each);
        }
        if (qobject_cast<const QMenuBar*>(each) != nullptr) {
            return QStringLiteral("menus");
        }
        if (qobject_cast<const QStatusBar*>(each) != nullptr) {
            return QStringLiteral("status bar");
        }
        if (main != nullptr && each == main->centralWidget()) {
            return QStringLiteral("middle");
        }
    }
    return QStringLiteral("window");
}

/// Whether @p widget is the whole of its part: a panel, a bar, the middle
bool isPart(const QWidget& widget, const QWidget& window) {
    const QWidget* parent = widget.parentWidget();
    return parent != nullptr && partOf(widget, window) != partOf(*parent, window);
}

/// A trait of yes or no
QString yesOrNo(bool yes) {
    return yes ? QStringLiteral("yes") : QStringLiteral("no");
}

/// What the writer sees of @p widget, an element that shows: the font of its
/// text; of the status bar also its message, which it draws itself
QMap<QString, QString> elementOf(const QWidget& widget) {
    const QString text = shownText(widget);
    QMap<QString, QString> seen{{QStringLiteral("works"), yesOrNo(widget.isEnabled())},
                                {QStringLiteral("text"), text},
                                {QStringLiteral("tip"), widget.toolTip()},
                                {QStringLiteral("place"), QStringLiteral("%1,%2 %3x%4")
                                                              .arg(widget.x())
                                                              .arg(widget.y())
                                                              .arg(widget.width())
                                                              .arg(widget.height())}};
    if (!text.isEmpty()) {
        seen.insert(QStringLiteral("font"), widget.font().key());
    }
    for (const QPalette::ColorRole role : SEEN_COLORS) {
        seen.insert(QStringLiteral("color %1").arg(static_cast<int>(role)),
                    widget.palette().color(role).name(QColor::HexArgb));
    }
    if (const auto* button = qobject_cast<const QAbstractButton*>(&widget)) {
        seen.insert(QStringLiteral("on"), yesOrNo(button->isChecked()));
    }
    if (const auto* bar = qobject_cast<const QStatusBar*>(&widget)) {
        seen.insert(QStringLiteral("message"), bar->currentMessage());
    }
    return seen;
}

/// Whether @p command shows a widget in its menu (QWidgetAction), as a row of colors: the
/// writer sees the widget, not the text of the command, nor the tip Qt makes of the text
bool showsWidget(const QAction& command) {
    const auto* shown = qobject_cast<const QWidgetAction*>(&command);
    return shown != nullptr && shown->defaultWidget() != nullptr;
}

/// What the writer sees of @p command: its text, its keys, and whether it shows, works and
/// is on
QMap<QString, QString> commandOf(const QAction& command) {
    const bool widget = showsWidget(command);
    return {{QStringLiteral("text"), widget ? QString() : command.text()},
            {QStringLiteral("keys"), command.shortcut().toString()},
            {QStringLiteral("tip"), widget ? QString() : command.toolTip()},
            {QStringLiteral("shows"), yesOrNo(command.isVisible())},
            {QStringLiteral("works"), yesOrNo(command.isEnabled())},
            {QStringLiteral("on"), yesOrNo(command.isChecked())}};
}

/// The name of @p command of @p window, the same in each picture: what it belongs to (a
/// widget where it is in the window) and its name, text or keys
QString commandNameOf(const QAction& command, const QWidget& window) {
    const QObject* owner = command.parent();
    const auto* widget = qobject_cast<const QWidget*>(owner);
    QString place;
    if (widget != nullptr) {
        place = pathOf(*widget, window);
    } else if (owner != nullptr) {
        place = QString::fromLatin1(owner->metaObject()->className());
    }
    QString name = command.objectName();
    if (name.isEmpty()) {
        const QString text = showsWidget(command) ? QString() : command.text();
        name = text.isEmpty() ? command.shortcut().toString() : text;
    }
    return place + QStringLiteral(": ") + name;
}

/// Name @p name of an element of @p elements, "(2)" after it for the second of the name
template <typename Elements>
QString freeNameIn(const Elements& elements, const QString& name) {
    QString free = name;
    for (int twin = 2; elements.contains(free); ++twin) {
        free = name + QStringLiteral(" (%1)").arg(twin);
    }
    return free;
}

/// The pixels of @p widget, as it shows now
QByteArray pixelsOf(QWidget& widget) {
    const QImage image = widget.grab().toImage();
    return QCryptographicHash::hash(
        QByteArrayView(image.constBits(), image.sizeInBytes()), QCryptographicHash::Sha1);
}

}  // namespace

void openMenusOf(const QWidget& window) {
    QList<QPointer<QMenu>> menus;
    for (QMenu* menu : window.findChildren<QMenu*>()) {
        menus << menu;
    }
    for (const QPointer<QMenu>& menu : menus) {
        if (!menu.isNull()) {
            emit menu->aboutToShow();
        }
        if (!menu.isNull()) {
            QShowEvent shown;
            QCoreApplication::sendEvent(menu, &shown);
        }
    }
    // The items a menu made before go, as the program asked (deleteLater())
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

WindowPicture::WindowPicture(QWidget& window) {
    for (QWidget* widget : window.findChildren<QWidget*>()) {
        if (widget->window() != &window || !widget->isVisibleTo(&window)) {
            continue;
        }
        Part& part = m_parts[partOf(*widget, window)];
        part.elements.insert(freeNameIn(part.elements, pathOf(*widget, window)),
                             elementOf(*widget));
        if (isPart(*widget, window)) {
            part.pixels = pixelsOf(*widget);
        }
    }
    // The commands the writer comes to: in a menu, a bar or another widget of the window; a
    // command in none of them (the command of Qt that shows a bar of a panel, which no menu
    // offers: qmainwindow.cpp:1479) the writer neither sees nor uses
    Part& commands = m_parts[QStringLiteral("commands")];
    for (const QAction* command : window.findChildren<QAction*>()) {
        if (!command->isSeparator() && !command->associatedObjects().isEmpty()) {
            commands.elements.insert(freeNameIn(commands.elements, commandNameOf(*command, window)),
                                     commandOf(*command));
        }
    }
    // Where the keys of the writer go when the window is in front again
    const QWidget* focus = window.focusWidget();
    m_parts[QStringLiteral("focus")].elements.insert(
        QStringLiteral("focus"),
        {{QStringLiteral("in"), focus != nullptr ? pathOf(*focus, window) : QString()}});
}

QStringList WindowPicture::partsChangedIn(const WindowPicture& other) const {
    QStringList parts;
    QMap<QString, Part> both = m_parts;
    both.insert(other.m_parts);
    for (auto each = both.cbegin(); each != both.cend(); ++each) {
        if (m_parts.value(each.key()) != other.m_parts.value(each.key())) {
            parts << each.key();
        }
    }
    return parts;
}

QMap<QString, QStringList> WindowPicture::changesIn(const WindowPicture& other,
                                                    qsizetype most) const {
    QMap<QString, QStringList> changes;
    for (const QString& name : partsChangedIn(other)) {
        const Part mine = m_parts.value(name);
        const Part theirs = other.m_parts.value(name);
        QStringList elements;
        QMap<QString, Element> both = mine.elements;
        both.insert(theirs.elements);
        for (auto each = both.cbegin(); each != both.cend(); ++each) {
            const QStringList traits = traitsChangedIn(mine.elements.value(each.key()),
                                                       theirs.elements.value(each.key()));
            if (!traits.isEmpty()) {
                elements << QStringLiteral("%1 (%2)").arg(each.key(),
                                                          traits.join(QStringLiteral(", ")));
            }
        }
        if (elements.isEmpty()) {
            elements << QStringLiteral("its pixels");
        }
        changes.insert(name, elements.mid(0, most));
    }
    return changes;
}

QStringList WindowPicture::traitsChangedIn(const Element& mine, const Element& other) {
    if (mine.isEmpty() != other.isEmpty()) {
        return {mine.isEmpty() ? QStringLiteral("shows") : QStringLiteral("gone")};
    }
    QStringList traits;
    Element both = mine;
    both.insert(other);
    for (auto each = both.cbegin(); each != both.cend(); ++each) {
        const QString was = mine.value(each.key());
        const QString is = other.value(each.key());
        if (was != is) {
            traits << QStringLiteral("%1: %2 > %3").arg(each.key(), was, is);
        }
    }
    return traits;
}

}  // namespace kalahari::test
