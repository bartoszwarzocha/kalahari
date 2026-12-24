// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file context_menu_reader.h
/// @brief Reads the context menus a widget opens, as they are about to show

#ifndef KALAHARI_TESTS_GUI_CONTEXT_MENU_READER_H
#define KALAHARI_TESTS_GUI_CONTEXT_MENU_READER_H

#include "kalahari_tests/editor/editor_test_utils.h"

#include <QAction>
#include <QChar>
#include <QChildEvent>
#include <QCoreApplication>
#include <QEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QList>
#include <QMenu>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QWidget>
#include <QWidgetAction>

#include <utility>
#include <vector>

namespace kalahari::test {

/// @brief An item of a menu as it was while the menu was open
struct MenuItem {
    QString text;            ///< Its text
    bool separator = false;  ///< A separator, not an item
    bool enabled = true;     ///< Not greyed out
    QString toolTip;         ///< What it says under the mouse (its text when it says nothing more)
    bool widget = false;     ///< A widget in the menu (the swatches of a color submenu), no text
    QIcon icon;              ///< Its icon (null: none)
    QList<MenuItem> items;   ///< The items of its submenu
    /// Its action, only to compare: one the menu made for itself is gone with the menu
    const QAction* action = nullptr;
};

/// @brief The items of a menu, and of its submenus
inline QList<MenuItem> menuItems(const QList<QAction*>& actions) {
    QList<MenuItem> items;
    // The lists of items still to fill, each with the actions of its menu; a list is whole
    // before the lists of its items are filled, so they stay where they are
    std::vector<std::pair<QList<MenuItem>*, QList<QAction*>>> waiting{{&items, actions}};
    while (!waiting.empty()) {
        auto [list, menuActions] = std::move(waiting.back());
        waiting.pop_back();
        for (const QAction* action : std::as_const(menuActions)) {
            list->append({.text = action->text(),
                          .separator = action->isSeparator(),
                          .enabled = action->isEnabled(),
                          .toolTip = action->toolTip(),
                          .widget = qobject_cast<const QWidgetAction*>(action) != nullptr,
                          .icon = action->icon(),
                          .items = {},
                          .action = action});
        }
        for (qsizetype i = 0; i < menuActions.size(); ++i) {
            if (const QMenu* submenu = menuActions.at(i)->menu()) {
                waiting.emplace_back(&(*list)[i].items, submenu->actions());
            }
        }
    }
    return items;
}

/// @brief Reads each context menu a widget opens as the menu is about to show, and closes it
///
/// The menu runs as for the writer, with the texts the program and the filters of the
/// application gave its items as it was polished. It gets no window on the screen, where the
/// platform decides about a popup (on macOS and Windows the popup of a test window was
/// sometimes closed before the test could read it). A style that polishes a menu more than
/// once (Windows 11) has it read once. The menu of a misspelled word whose words the
/// dictionary is still finding is read once they are in it (at most DICTIONARY_WAIT_MS).
class ContextMenuReader : public QObject {
public:
    /// @param owner The widget the menus belong to: the parent Qt or the program gives them
    explicit ContextMenuReader(QWidget* owner) : m_owner(owner) {
        m_owner->installEventFilter(this);
    }
    ~ContextMenuReader() override { m_owner->removeEventFilter(this); }
    ContextMenuReader(const ContextMenuReader&) = delete;
    ContextMenuReader& operator=(const ContextMenuReader&) = delete;
    ContextMenuReader(ContextMenuReader&&) = delete;
    ContextMenuReader& operator=(ContextMenuReader&&) = delete;

    /// @brief How many menus were read
    [[nodiscard]] int menusRead() const { return m_menusRead; }

    /// @brief The items of the last menu read
    [[nodiscard]] const QList<MenuItem>& items() const { return m_items; }

    /// @brief The next menu read: choose its item with this access key, as the writer does,
    ///        instead of closing the menu (a key no item has, or a disabled item's, chooses
    ///        nothing, and the menu closes)
    void chooseWith(QChar key) { m_key = key; }

    /// @brief The next menu read: choose its item whose text begins with @p text, as with the
    ///        mouse, instead of closing the menu (macOS has no access keys); a disabled item
    ///        chooses nothing
    void chooseItem(const QString& text) { m_item = text; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == m_owner && event->type() == QEvent::ChildPolished) {
            if (auto* menu = qobject_cast<QMenu*>(static_cast<QChildEvent*>(event)->child())) {
                connect(menu, &QMenu::aboutToShow, this, &ContextMenuReader::read,
                        Qt::UniqueConnection);
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void read() {
        auto* menu = qobject_cast<QMenu*>(sender());
        if (menu == nullptr) {
            return;
        }
        menu->setAttribute(Qt::WA_DontShowOnScreen);
        if (isFindingWords(menu)) {
            readWhenFound(menu);
        } else {
            readNow(menu);
        }
    }

    /// Read once the words of a misspelled one are in the menu, while it runs (the timer goes
    /// with the menu, and its connection with the reader)
    void readWhenFound(QMenu* menu) {
        auto* poll = new QTimer(menu);
        int ticks = 0;
        connect(poll, &QTimer::timeout, this, [this, menu, poll, ticks]() mutable {
            if (isFindingWords(menu) && ++ticks * POLL_MS < DICTIONARY_WAIT_MS) {
                return;
            }
            poll->stop();
            poll->deleteLater();
            readNow(menu);
        });
        poll->start(POLL_MS);
    }

    /// Note the menu's items, then close it or choose the item asked for once it is open
    void readNow(QMenu* menu) {
        m_items = menuItems(menu->actions());
        ++m_menusRead;
        // Closed once it is open, the menu ends its event loop; an item chosen closes it
        QTimer::singleShot(0, menu, [menu, key = std::exchange(m_key, QChar()),
                                     text = std::exchange(m_item, QString())]() {
            if (!key.isNull()) {
                QKeyEvent press(QEvent::KeyPress, key.toUpper().unicode(), Qt::NoModifier,
                                QString(key));
                QCoreApplication::sendEvent(menu, &press);
            }
            // As a click: the menu closes, then its item does what it does
            const QList<QAction*> actions = text.isEmpty() ? QList<QAction*>() : menu->actions();
            for (QAction* action : actions) {
                if (action->isEnabled() && action->text().startsWith(text)) {
                    menu->close();
                    action->trigger();
                    break;
                }
            }
            if (menu->isVisible()) {
                menu->close();
            }
        });
    }

    static constexpr int POLL_MS = 5;
    QWidget* m_owner;
    QList<MenuItem> m_items;
    int m_menusRead = 0;
    QChar m_key;  ///< The access key that chooses an item of the next menu (none: closes it)
    QString m_item;  ///< The beginning of the text of the item to choose in the next menu
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_CONTEXT_MENU_READER_H
