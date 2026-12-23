// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_watch.cpp
/// @brief The windows the program shows while a test of the whole program runs

#include "kalahari_tests/program/window_watch.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/window_views.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QEvent>
#include <QMetaObject>
#include <QStringList>

#include <algorithm>
#include <functional>
#include <utility>

namespace kalahari::test {

namespace {

/// The rounds of the events a window gets before the test looks at it: what its showing
/// set off (a layout, a size of its own, a list filled once it shows) is done then
constexpr int SETTLING_ROUNDS = 2;

/// How long the watch waits for the windows of an action to close
constexpr int CLOSING_MS = 10000;

/// How long nothing has to happen after an action before it is over: a window that the
/// action shows a moment later shows then
constexpr int QUIET_MS = 20;

/// Close @p window as the writer does: Cancel (Esc) of a dialog, the closing of another
/// window; one that stays (it asks whether to lose what was typed, and the question was
/// cancelled) is hidden, which ends its loop
void close(QWidget& window) {
    if (auto* dialog = qobject_cast<QDialog*>(&window)) {
        dialog->reject();
    } else {
        window.close();
    }
    if (window.isVisible()) {
        window.hide();
    }
}

}  // namespace

QString classOf(const QWidget& window) {
    return QString::fromLatin1(window.metaObject()->className());
}

QString titlesOf(const QList<ShownWindow>& shown) {
    QStringList titles;
    for (const ShownWindow& window : shown) {
        titles << (window.title.isEmpty() ? window.className : window.title);
    }
    return titles.isEmpty() ? QStringLiteral("no window") : titles.join(QStringLiteral(", "));
}

bool showed(const QList<ShownWindow>& shown, const QString& title) {
    return std::ranges::any_of(shown, [&title](const ShownWindow& window) {
        return window.title.contains(title, Qt::CaseInsensitive);
    });
}

QString bareName(const char* className) {
    return QString::fromLatin1(className).section(QStringLiteral("::"), -1);
}

WindowWatch::WindowWatch(Visitor visitor) : m_visitor(std::move(visitor)) {
    qApp->installEventFilter(this);
}

WindowWatch::~WindowWatch() {
    qApp->removeEventFilter(this);
}

QList<ShownWindow> WindowWatch::run(const QString& step, const std::function<void()>& action) {
    noteWindowsBefore();
    const qsizetype first = m_shown.size();
    m_way << step;
    action();
    // Over when every window is closed and nothing happened for a moment
    const qsizetype depth = m_way.size();
    const auto over = [this, depth] {
        return waitUntil([this, depth] { return settled(depth); }, CLOSING_MS);
    };
    const bool closed = over();
    runEventLoop(QUIET_MS);
    CHECK((closed && over()));
    m_way.removeLast();
    return m_shown.mid(first);
}

void WindowWatch::look(const QString& step, QWidget& window) {
    noteWindowsBefore();
    m_way << step;
    showToTest(window);
    m_way.removeLast();
}

void WindowWatch::noteWindowsBefore() {
    if (!m_way.isEmpty()) {
        return;
    }
    m_before.clear();
    for (const QWidget* widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible()) {
            m_before.insert(widget);
        }
    }
}

bool WindowWatch::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Show && !m_way.isEmpty()) {
        auto* widget = qobject_cast<QWidget*>(watched);
        if (isNewWindow(widget)) {
            m_open << Watched{.window = widget, .depth = m_way.size(), .shown = m_shown.size()};
            m_shown << ShownWindow{.className = classOf(*widget),
                                   .title = widget->windowTitle(),
                                   .way = m_way};
            visitLater(widget, SETTLING_ROUNDS);
        }
    }
    return QObject::eventFilter(watched, event);
}

bool WindowWatch::isNewWindow(const QWidget* widget) const {
    return widget != nullptr && widget->isWindow() && widget->windowType() != Qt::ToolTip &&
           !m_before.contains(widget) &&
           std::ranges::none_of(m_open, [widget](const Watched& open) {
               return open.window.data() == widget;
           });
}

void WindowWatch::visitLater(const QPointer<QWidget>& window, int rounds) {
    QMetaObject::invokeMethod(
        this,
        [this, window, rounds]() {
            if (rounds > 1) {
                visitLater(window, rounds - 1);
            } else {
                visit(window);
            }
        },
        Qt::QueuedConnection);
}

void WindowWatch::visit(const QPointer<QWidget>& window) {
    const auto watched = std::ranges::find_if(
        m_open, [&window](const Watched& open) { return open.window == window; });
    ShownWindow& shown = m_shown[watched->shown];
    if (!window.isNull() && window->isVisible()) {
        shown.fate = window->isWindow() ? ShownWindow::Fate::Visited : ShownWindow::Fate::Widget;
        if (window->isWindow()) {
            lookAt(*window);
        }
    }
    m_open.removeIf([&window](const Watched& open) { return open.window == window; });
}

void WindowWatch::lookAt(QWidget& window) {
    const QPointer<QWidget> still(&window);
    showToTest(window);
    // A window the test answered itself (OK) keeps its answer
    if (!still.isNull() && still->isVisible()) {
        close(*still);
    }
}

void WindowWatch::showToTest(QWidget& window) {
    layOutNow();
    // A menu has no title: its class names it
    m_way << (window.windowTitle().isEmpty() ? classOf(window) : window.windowTitle());
    try {
        m_visitor(window, m_way);
    } catch (...) {
        // A check that stopped has said why; the window still closes
        FAIL_CHECK("The checks of a window stopped: " << classOf(window).toStdString());
    }
    m_way.removeLast();
}

bool WindowWatch::settled(qsizetype depth) const {
    return std::ranges::none_of(m_open,
                                [depth](const Watched& open) { return open.depth >= depth; });
}

}  // namespace kalahari::test
