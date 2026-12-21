// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_windows_menu.cpp
/// @brief The Window menu: moving the tabs between the windows, the windows of the program

#include "kalahari/gui/document_windows.h"

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/widgets/central_tabs.h"

#include <QAction>
#include <QApplication>
#include <QLatin1Char>
#include <QMenu>
#include <QString>
#include <QTabBar>
#include <QTabWidget>
#include <QWidget>

#include <functional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// The commands of the Window menu
constexpr const char* NEW_WINDOW_COMMAND = "window.new";
constexpr const char* MOVE_TAB_COMMAND = "window.moveTabToNewWindow";
constexpr const char* RETURN_TAB_COMMAND = "window.returnTab";
constexpr const char* NEXT_WINDOW_COMMAND = "window.next";
constexpr const char* PREVIOUS_WINDOW_COMMAND = "window.previous";
constexpr const char* TAB_LIST_COMMAND = "window.tabList";
constexpr const char* SETTINGS_COMMAND = "window.settings";

/// The windows listed in the Window menu that get their number as the access key: 1 to 9
constexpr int NUMBERED_WINDOWS = 9;

/// The texts of a book window, given when a command of the Window menu runs (none: no book
/// window in front)
using WindowsInFront = std::function<DocumentWindows*()>;

/// What a command does with the texts of the book window in front
using FrontAction = void (*)(DocumentWindows&);

/// Whether a command works on the texts of the book window in front
using FrontTest = bool (*)(const DocumentWindows&);

/// A command of the Window menu
struct WindowCommand {
    const char* id = nullptr;
    const char* menuText = nullptr;  ///< Not translated yet (QT_TR_NOOP)
    bool separatorAfter = false;
    KeyboardShortcut shortcut = {};
    std::function<void()> execute = {};
    std::function<bool()> enabled = {};          ///< None: always
    std::function<QString()> disabledReason = {};  ///< Why it is greyed out
};

/// Register @p command in @p registry, at @p order in the Window menu (1: the first)
void registerIn(CommandRegistry& registry, WindowCommand command, int order) {
    const QString text = DocumentWindows::tr(command.menuText);
    Command cmd;
    cmd.id = command.id;
    cmd.menuText = text.toStdString();
    cmd.label = withoutAccessKey(text).toStdString();
    cmd.tooltip = cmd.label;
    cmd.category = "WINDOW";
    cmd.menuPath = std::string("WINDOW/") + command.id;
    cmd.menuOrder = order;
    cmd.addSeparatorAfter = command.separatorAfter;
    cmd.showInMenu = true;
    cmd.shortcut = command.shortcut;
    cmd.execute = std::move(command.execute);
    cmd.isEnabled = std::move(command.enabled);
    cmd.disabledReason = std::move(command.disabledReason);
    registry.registerCommand(cmd);
}

/// @p action on the texts of the book window in front; nothing without them
std::function<void()> onFront(const WindowsInFront& windows, FrontAction action) {
    return [windows, action]() {
        if (DocumentWindows* front = windows()) {
            action(*front);
        }
    };
}

/// Whether @p test holds for the texts of the book window in front; not without them
std::function<bool()> whenFront(const WindowsInFront& windows, FrontTest test) {
    return [windows, test]() {
        const DocumentWindows* front = windows();
        return front != nullptr && test(*front);
    };
}

/// Whether the text in front of @p windows can go to a new window of its own: not when it is
/// alone in one already
bool canMoveFront(const DocumentWindows& windows) {
    const QWidget* page = windows.frontPage();
    return DocumentWindows::canDetach(page) &&
           (!windows.isDetached(page) || windows.frontTabs()->count() != 1);
}

/// Why Window > Move Tab to New Window is greyed out over the texts @p windows (none: no book
/// window in front)
QString whyFrontStays(const DocumentWindows* windows) {
    const QWidget* page = windows != nullptr ? windows->frontPage() : nullptr;
    if (page == nullptr) {
        //: Why Window > Move Tab to New Window is greyed out. In Polish: Żadna karta nie jest
        //: otwarta
        return DocumentWindows::tr("No tab is open");
    }
    if (!DocumentWindows::canDetach(page)) {
        //: Why Window > Move Tab to New Window is greyed out over the Dashboard. In Polish: Do
        //: osobnego okna można przenieść tylko kartę tekstu
        return DocumentWindows::tr("Only the tab of a text moves to a window of its own");
    }
    //: Why Window > Move Tab to New Window is greyed out. In Polish: Karta jest jedyna w
    //: swoim oknie
    return windows->isDetached(page)
               ? DocumentWindows::tr("The tab is alone in a window of its own")
               : QString();
}

/// The list of all the tabs of the window in front of @p windows, under the end of their bar
void showTabList(const DocumentWindows& windows) {
    QTabWidget* tabs = windows.frontTabs();
    if (auto* central = qobject_cast<CentralTabs*>(tabs)) {
        central->showTabList();
    } else if (tabs != nullptr) {
        const QWidget* bar = tabs->tabBar();
        CentralTabs::showTabList(*tabs, bar->mapToGlobal(bar->rect().bottomRight()));
    }
}

/// The window title of the book window without the name of the program: "Rain"
QString withoutProgramName(QString title) {
    for (const QString& suffix : {QStringLiteral(" - Kalahari"), QStringLiteral("Kalahari")}) {
        if (title.endsWith(suffix)) {
            title.chop(suffix.size());
            break;
        }
    }
    return title.trimmed();
}

/// The text of @p window, listed in the Window menu as the window number @p number: its
/// access key and its title, "&1 Rain"
QString listedWindowText(int number, const QWidget& window) {
    QString title = withoutProgramName(window.windowTitle());
    title.replace(QLatin1Char('&'), QStringLiteral("&&"));
    if (title.isEmpty()) {
        title = QStringLiteral("Kalahari");
    }
    const QString text = QStringLiteral("%1 %2").arg(number).arg(title);
    return number <= NUMBERED_WINDOWS ? QLatin1Char('&') + text : text;
}

}  // namespace

int DocumentWindows::registerCommands(CommandRegistry& registry, const WindowsInFront& windows,
                                      const std::function<void()>& newWindow) {
    // In the order of the menu
    int order = 0;
    const auto add = [&registry, &order](WindowCommand command) {
        registerIn(registry, std::move(command), ++order);
    };
    if (newWindow) {
        add({
            .id = NEW_WINDOW_COMMAND,
            //: Window menu: a new book window, with the Dashboard. In Polish: N&owe okno
            .menuText = QT_TR_NOOP("Ne&w Window"),
            .execute = newWindow,
        });
    }
    add({
        .id = MOVE_TAB_COMMAND,
        //: Window menu: the text in front goes to a window of its own. In Polish: &Przenieś
        //: kartę do nowego okna
        .menuText = QT_TR_NOOP("&Move Tab to New Window"),
        .execute = onFront(windows, [](DocumentWindows& front) {
            front.detach(front.frontPage());
        }),
        .enabled = whenFront(windows, canMoveFront),
        .disabledReason = [windows]() { return whyFrontStays(windows()); },
    });
    add({
        .id = RETURN_TAB_COMMAND,
        //: Window menu: the text in front, in a window of its own, goes back to the book
        //: window. In Polish: Przy&wróć kartę do okna książki
        .menuText = QT_TR_NOOP("&Return Tab to Book Window"),
        .separatorAfter = true,
        .execute = onFront(windows, [](DocumentWindows& front) {
            front.returnToBook(front.frontPage());
        }),
        .enabled = whenFront(windows, [](const DocumentWindows& front) {
            return front.isDetached(front.frontPage());
        }),
        //: Why Window > Return Tab to Book Window is greyed out. In Polish: Karta na wierzchu
        //: jest w oknie książki
        .disabledReason = [windows]() {
            return windows() != nullptr ? tr("The tab in front is in the book window")
                                        : QString();
        },
    });
    add({
        .id = NEXT_WINDOW_COMMAND,
        //: Window menu: the next window of the program comes to the front. In Polish:
        //: &Następne okno
        .menuText = QT_TR_NOOP("&Next Window"),
        .shortcut = KeyboardShortcut(Qt::Key_F6, Qt::ControlModifier),
        .execute = onFront(windows,
                           [](DocumentWindows& front) { front.activateNextWindow(+1); }),
    });
    add({
        .id = PREVIOUS_WINDOW_COMMAND,
        //: Window menu: the previous window of the program comes to the front. In Polish:
        //: Popr&zednie okno
        .menuText = QT_TR_NOOP("&Previous Window"),
        .separatorAfter = true,
        .shortcut = KeyboardShortcut(Qt::Key_F6, Qt::ControlModifier | Qt::ShiftModifier),
        .execute = onFront(windows,
                           [](DocumentWindows& front) { front.activateNextWindow(-1); }),
    });
    add({
        .id = TAB_LIST_COMMAND,
        //: Window menu: the list of all the tabs of the window in front, to choose one (as
        //: the button with an arrow down after the tabs). In Polish: &Lista kart
        .menuText = QT_TR_NOOP("&Tab List"),
        .separatorAfter = true,
        .execute = onFront(windows, [](DocumentWindows& front) { showTabList(front); }),
        .enabled = whenFront(windows, [](const DocumentWindows& front) {
            return front.frontTabs() != nullptr && front.frontTabs()->count() > 0;
        }),
        //: Why Window > Tab List is greyed out. In Polish: Żadna karta nie jest otwarta
        .disabledReason = []() { return tr("No tab is open"); },
    });
    add({
        .id = SETTINGS_COMMAND,
        //: Window menu: Settings > General at the options of the windows. In Polish:
        //: &Ustawienia okien...
        .menuText = QT_TR_NOOP("Window &Settings..."),
        .execute = onFront(windows,
                           [](DocumentWindows& front) { emit front.settingsRequested(); }),
    });

    return order;
}

void DocumentWindows::updateWindowCommands() const {
    // The commands that work on the page in front follow it
    if (m_commands != nullptr && m_commands->getCommand(MOVE_TAB_COMMAND) != nullptr) {
        m_commands->updateActionState(MOVE_TAB_COMMAND);
        m_commands->updateActionState(RETURN_TAB_COMMAND);
        m_commands->updateActionState(TAB_LIST_COMMAND);
    }
}

void DocumentWindows::listWindowsIn(QMenu* windowMenu) {
    if (windowMenu == nullptr) {
        return;
    }
    connect(windowMenu, &QMenu::aboutToShow, this, [this, windowMenu]() {
        qDeleteAll(m_windowActions);
        m_windowActions.clear();

        // Before Window Settings...: each book window of the program, then its windows of
        // their own
        QAction* settings =
            m_commands != nullptr ? m_commands->getAction(QString::fromLatin1(SETTINGS_COMMAND))
                                  : nullptr;
        QAction* before = windowMenu->actions().contains(settings) ? settings : nullptr;
        const QWidget* active = QApplication::activeWindow();
        const QList<QWidget*> list = programWindows();
        for (qsizetype i = 0; i < list.size(); ++i) {
            QWidget* window = list.at(i);
            auto* action =
                new QAction(listedWindowText(static_cast<int>(i) + 1, *window), windowMenu);
            action->setCheckable(true);
            action->setChecked(window == active);
            // Gone with the window
            connect(action, &QAction::triggered, window,
                    [window]() { DocumentWindows::showWindow(window); });
            windowMenu->insertAction(before, action);
            m_windowActions.append(action);
        }
        auto* separator = new QAction(windowMenu);
        separator->setSeparator(true);
        windowMenu->insertAction(before, separator);
        m_windowActions.append(separator);
    });
}

} // namespace kalahari::gui
