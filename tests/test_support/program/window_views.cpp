// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_views.cpp
/// @brief The views of a window the writer goes through: its tabs and its pages

#include "kalahari_tests/program/window_views.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/window_elements.h"

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QList>
#include <QListWidget>
#include <QModelIndex>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QStackedWidget>
#include <QStringList>
#include <QTabBar>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QWidget>
#include <QWindow>

#include <functional>
#include <utility>

namespace kalahari::test {

namespace {

/// The choices of a list or a switch that may show no page before they count as no choice
/// of pages: the first one shows the page that is there already
constexpr int CHOICES_WITHOUT_PAGE = 2;

/// The most rounds of laying out after a change: a layout that asks for itself again and
/// again past them is a fault of its own, which the checks of the window then show
constexpr int MOST_LAYOUT_ROUNDS = 50;

/// How long the program does what it does a moment after a change, in milliseconds
/// (catchUp())
constexpr int CATCH_UP_MS = 2500;

/// The requests to lay out a widget that the program handles while it lives
class LayoutRequests final : public QObject {
public:
    LayoutRequests() { QCoreApplication::instance()->installEventFilter(this); }
    ~LayoutRequests() override { QCoreApplication::instance()->removeEventFilter(this); }
    LayoutRequests(const LayoutRequests&) = delete;
    LayoutRequests& operator=(const LayoutRequests&) = delete;
    LayoutRequests(LayoutRequests&&) = delete;
    LayoutRequests& operator=(LayoutRequests&&) = delete;

    /// @brief The requests handled since the last take
    int take() { return std::exchange(m_handled, 0); }

protected:
    bool eventFilter(QObject* /*watched*/, QEvent* event) override {
        if (event->type() == QEvent::LayoutRequest) {
            ++m_handled;
        }
        return false;
    }

private:
    int m_handled = 0;
};

/// The widgets of class T of @p window that show now
template <typename T>
QList<T*> shownOf(const QWidget& window) {
    QList<T*> shown;
    for (T* widget : window.findChildren<T*>()) {
        if (widget->window() == &window && widget->isVisibleTo(&window)) {
            shown << widget;
        }
    }
    return shown;
}

/// Whether @p window still shows after a look, which may have closed it
bool stillShows(const QPointer<QWidget>& window) {
    return !window.isNull() && window->isVisible();
}

/// @p widgets, each followed while it lives
template <typename T>
QList<QPointer<T>> asPointers(const QList<T*>& widgets) {
    return {widgets.cbegin(), widgets.cend()};
}

/// Each tab of @p tabs of @p window in front in turn, then the tab before
void forEachTab(const QPointer<QWidget>& window, QTabWidget& tabs,
                const std::function<void(const QString&)>& look) {
    const QPointer<QTabWidget> still(&tabs);
    const int before = tabs.currentIndex();
    for (int tab = 0; tab < tabs.count(); ++tab) {
        if (tab != before && tabs.isTabVisible(tab) && tabs.isTabEnabled(tab)) {
            tabs.setCurrentIndex(tab);
            layOutNow();
            look(QStringLiteral("tab ") + tabs.tabText(tab));
            if (!stillShows(window) || still.isNull()) {
                return;
            }
        }
    }
    tabs.setCurrentIndex(before);
    layOutNow();
}

/// The pages of the stacks of @p window that show now, but the pages of tabs (their tab
/// chooses them)
QList<QWidget*> shownPages(const QWidget& window) {
    QList<QWidget*> pages;
    for (const QStackedWidget* stack : shownOf<QStackedWidget>(window)) {
        if (qobject_cast<QTabWidget*>(stack->parentWidget()) == nullptr) {
            pages << stack->currentWidget();
        }
    }
    return pages;
}

/// The way to @p item in its tree: the texts of the items it is in and its own text, which
/// tells apart two items of the same text in different places ("Statistics / Colors")
QString wayTo(const QTreeWidgetItem& item) {
    QStringList texts{item.text(0)};
    for (const QTreeWidgetItem* in = item.parent(); in != nullptr; in = in->parent()) {
        texts.prepend(in->text(0));
    }
    return texts.join(QStringLiteral(" / "));
}

/// A choice of a list or a switch of pages: the name of the page it may show, and how the
/// writer makes it
struct Choice {
    QString page;
    std::function<void()> make;
};

/// The choices of @p list: its items, each named by its text, while the list lives
QList<Choice> choicesOf(QAbstractItemView& list) {
    const QPointer<QAbstractItemView> still(&list);
    const auto choice = [&still](const QString& text, const QModelIndex& index) {
        return Choice{.page = QStringLiteral("page ") + text,
                      .make = [still, item = QPersistentModelIndex(index)]() {
                          if (!still.isNull()) {
                              still->setCurrentIndex(item);
                          }
                      }};
    };
    QList<Choice> choices;
    if (auto* tree = qobject_cast<QTreeWidget*>(&list)) {
        for (QTreeWidgetItemIterator each(tree); *each != nullptr; ++each) {
            choices << choice(wayTo(**each), tree->indexFromItem(*each));
        }
    } else if (const auto* plain = qobject_cast<const QListWidget*>(&list)) {
        for (int row = 0; row < plain->count(); ++row) {
            choices << choice(plain->item(row)->text(), plain->indexFromItem(plain->item(row)));
        }
    }
    return choices;
}

/// The choices of @p group, an exclusive group of buttons of @p window: its buttons that show
/// and work, each named by its text, while it lives
QList<Choice> choicesOf(const QButtonGroup& group, const QWidget& window) {
    QList<Choice> choices;
    for (QAbstractButton* button : group.buttons()) {
        if (button->window() == &window && button->isVisibleTo(&window) && button->isEnabled()) {
            const QString text = shownText(*button);
            choices << Choice{.page = QStringLiteral("switch ") +
                                      (text.isEmpty() ? describe(*button) : text),
                              .make = [still = QPointer<QAbstractButton>(button)]() {
                                  if (!still.isNull()) {
                                      still->click();
                                  }
                              }};
        }
    }
    return choices;
}

/// The choices of @p tabs, a bar of tabs without pages of its own: its tabs that show and
/// work, each named by its text (a count in it read as steady() reads it), while the bar
/// lives
QList<Choice> choicesOf(QTabBar& tabs) {
    QList<Choice> choices;
    for (int tab = 0; tab < tabs.count(); ++tab) {
        if (tabs.isTabVisible(tab) && tabs.isTabEnabled(tab)) {
            choices << Choice{.page = QStringLiteral("tab ") + steady(tabs.tabText(tab)),
                              .make = [still = QPointer<QTabBar>(&tabs), tab]() {
                                  if (!still.isNull()) {
                                      still->setCurrentIndex(tab);
                                  }
                              }};
        }
    }
    return choices;
}

/// Each page that @p choices of @p window show in turn, if they choose pages (the first ones
/// may show none: the page that is there already); then @p back, the choice made before
void forEachChosenPage(const QPointer<QWidget>& window, const QList<Choice>& choices,
                       const std::function<void()>& back,
                       const std::function<void(const QString&)>& look) {
    QList<QWidget*> pages = shownPages(*window);
    bool choosesPages = false;
    int tried = 0;
    for (const Choice& choice : choices) {
        if (!stillShows(window)) {
            return;
        }
        choice.make();
        layOutNow();
        const QList<QWidget*> now = shownPages(*window);
        if (now != pages) {
            choosesPages = true;
            pages = now;
            look(choice.page);
        } else if (!choosesPages && ++tried >= CHOICES_WITHOUT_PAGE) {
            break;
        }
    }
    if (stillShows(window)) {
        back();
        layOutNow();
    }
}

/// Each page that @p list of @p window chooses in turn, if it is a list of pages
void forEachPage(const QPointer<QWidget>& window, QAbstractItemView& list,
                 const std::function<void(const QString&)>& look) {
    const QPointer<QAbstractItemView> still(&list);
    forEachChosenPage(window, choicesOf(list),
                      [still, before = QPersistentModelIndex(list.currentIndex())]() {
                          if (!still.isNull()) {
                              still->setCurrentIndex(before);
                          }
                      },
                      look);
}

/// Each page that @p tabs of @p window show in turn, if they choose pages: a bar of tabs beside
/// pages, as the parts of the book dictionary
void forEachTabOfBar(const QPointer<QWidget>& window, QTabBar& tabs,
                     const std::function<void(const QString&)>& look) {
    forEachChosenPage(window, choicesOf(tabs),
                      [still = QPointer<QTabBar>(&tabs), before = tabs.currentIndex()]() {
                          if (!still.isNull()) {
                              still->setCurrentIndex(before);
                          }
                      },
                      look);
}

/// Each page that @p group of @p window shows in turn, if it is a switch of pages: the
/// buttons of an exclusive group, as Board | Outline | Chronology of the plot board
void forEachSwitch(const QPointer<QWidget>& window, const QButtonGroup& group,
                   const std::function<void(const QString&)>& look) {
    forEachChosenPage(window, choicesOf(group, *window),
                      [before = QPointer<QAbstractButton>(group.checkedButton())]() {
                          if (!before.isNull()) {
                              before->click();
                          }
                      },
                      look);
}

}  // namespace

void layOutNow() {
    // A layout handled posts the requests of the widgets around it: they are handled in the
    // next round, as in the event loop
    LayoutRequests requests;
    for (int round = 0; round < MOST_LAYOUT_ROUNDS; ++round) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        if (requests.take() == 0) {
            return;
        }
    }
}

void catchUp() {
    runEventLoop(CATCH_UP_MS);
    layOutNow();
}

void bringToFront(QWidget& window) {
    window.activateWindow();
    // The keys go to the window of the system that has them: after a menu closes, the
    // widget is active again while its window of the system has not got them back
    // (QGuiApplication::focusWindow() is none), so it asks for them as a click does
    if (QWindow* system = window.windowHandle();
        system != nullptr && QGuiApplication::focusWindow() != system) {
        system->requestActivate();
    }
    REQUIRE(waitUntil([&window] {
        return window.isActiveWindow() && QGuiApplication::focusWindow() == window.windowHandle();
    }));
}

void forEachView(QWidget& window, const std::function<void(const QString& view)>& look) {
    const QPointer<QWidget> still(&window);
    look(QString());
    for (const QPointer<QTabWidget>& tabs : asPointers(shownOf<QTabWidget>(window))) {
        if (!stillShows(still)) {
            return;
        }
        if (!tabs.isNull()) {
            forEachTab(still, *tabs, look);
        }
    }
    if (!stillShows(still) || shownPages(window).isEmpty()) {
        return;
    }
    for (const QPointer<QAbstractItemView>& list : asPointers(shownOf<QAbstractItemView>(window))) {
        if (!stillShows(still)) {
            return;
        }
        if (!list.isNull()) {
            forEachPage(still, *list, look);
        }
    }
    for (const QPointer<QTabBar>& tabs : asPointers(shownOf<QTabBar>(window))) {
        if (!stillShows(still)) {
            return;
        }
        if (!tabs.isNull() && qobject_cast<QTabWidget*>(tabs->parentWidget()) == nullptr) {
            forEachTabOfBar(still, *tabs, look);
        }
    }
    for (const QPointer<QButtonGroup>& group : asPointers(window.findChildren<QButtonGroup*>())) {
        if (!stillShows(still)) {
            return;
        }
        if (!group.isNull() && group->exclusive()) {
            forEachSwitch(still, *group, look);
        }
    }
}

}  // namespace kalahari::test
