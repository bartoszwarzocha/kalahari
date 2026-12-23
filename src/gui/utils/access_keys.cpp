// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file access_keys.cpp
/// @brief The access keys of the menus of the window, and the labels of fields

#include "kalahari/gui/utils/access_keys.h"

#include <QAction>
#include <QLabel>
#include <QList>
#include <QMenu>
#include <QObject>
#include <QWidget>

namespace kalahari::gui {

namespace {

constexpr QChar MARK = QLatin1Char('&');

}  // namespace

QSet<QChar> accessKeysIn(const QMenu* menu, const QAction* except) {
    QSet<QChar> keys;
    for (const QAction* action : menu->actions()) {
        const QChar key = accessKeyOf(action->text());
        if (action != except && !key.isNull()) {
            keys.insert(key);
        }
    }
    return keys;
}

QString withFreeAccessKey(const QString& name, QSet<QChar>& used) {
    return withFreeAccessKeys(QStringList{name}, used).constFirst();
}

QStringList withFreeAccessKeys(const QStringList& names, QSet<QChar>& used) {
    const QList<QChar> keys = core::chosenAccessKeys(names, {}, used);
    for (const QChar key : keys) {
        if (!key.isNull()) {
            used.insert(key);
        }
    }
    // A free key that is not in a name: the letters, then the digits
    const auto freeKey = [&used]() {
        for (const char key : "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890") {
            if (key != '\0' && !used.contains(QLatin1Char(key))) {
                return QChar(QLatin1Char(key));
            }
        }
        return QChar();
    };
    QStringList texts;
    texts.reserve(names.size());
    for (qsizetype index = 0; index < names.size(); ++index) {
        const QString& name = names.at(index);
        if (!keys.at(index).isNull()) {
            texts.append(core::withAccessKey(name, keys.at(index)));
            continue;
        }
        // Each of its letters taken: a free key after it, as Windows shows one in names
        // without it ("Tom & Jerry (&Q)"), or none when the menu has every key
        const QChar key = freeKey();
        if (key.isNull()) {
            texts.append(literalMenuText(name));
            continue;
        }
        used.insert(key);
        texts.append(literalMenuText(name) + QStringLiteral(" (") + MARK + key +
                     QLatin1Char(')'));
    }
    return texts;
}

void giveFreeAccessKeys(QMenu* menu) {
    // The menu's own items without a key: a command of the window keeps its text
    QList<QAction*> keyless;
    QStringList names;
    for (QAction* action : menu->actions()) {
        const QString text = action->text();
        if (action->isSeparator() || !action->isEnabled() || !accessKeyOf(text).isNull()) {
            continue;
        }
        const QMenu* submenu = action->menu();
        const QObject* owner = submenu != nullptr ? submenu->parent() : action->parent();
        if (owner == menu) {
            keyless.append(action);
            names.append(withoutAccessKey(text.section(QLatin1Char('\t'), 0, 0)));
        }
    }
    if (keyless.isEmpty()) {
        return;
    }

    QSet<QChar> used = accessKeysIn(menu);
    const QStringList keyed = withFreeAccessKeys(names, used);
    for (qsizetype index = 0; index < keyless.size(); ++index) {
        if (accessKeyOf(keyed.at(index)).isNull()) {
            continue;  // each of its letters taken
        }
        // The keys of the item, after a tab, stay
        const QString text = keyless.at(index)->text();
        const qsizetype tab = text.indexOf(QLatin1Char('\t'));
        keyless.at(index)->setText(tab < 0 ? keyed.at(index) : keyed.at(index) + text.mid(tab));
    }
}

QMenu* menuWithAccessKeys(const QMenu& menu, QWidget* parent) {
    // The items the menu shows: not those hidden (a toolbar not in use)
    QList<QAction*> items;
    for (QAction* item : menu.actions()) {
        if (item->isVisible()) {
            items.append(item);
        }
    }
    QStringList names;
    for (const QAction* item : items) {
        if (!item->isSeparator()) {
            names.append(item->text());
        }
    }
    QSet<QChar> used;
    const QStringList texts = withFreeAccessKeys(names, used);

    auto* copy = new QMenu(parent);
    qsizetype next = 0;
    for (QAction* item : items) {
        if (item->isSeparator()) {
            copy->addSeparator();
            continue;
        }
        QAction* own = copy->addAction(item->icon(), texts.at(next++));
        own->setCheckable(item->isCheckable());
        own->setChecked(item->isChecked());
        own->setEnabled(item->isEnabled());
        QObject::connect(own, &QAction::triggered, item, &QAction::trigger);
    }
    return copy;
}

void setLabelOf(QLabel* label, QWidget* field) {
    // QLabel gives its key only to a buddy that takes the focus itself, not to a row that hands
    // it on
    QWidget* keys = field->focusProxy() != nullptr ? field->focusProxy() : field;
    label->setBuddy(keys);
    if (keys->focusPolicy() != Qt::NoFocus && keys->accessibleName().isEmpty()) {
        keys->setAccessibleName(withoutAccessKey(label->text()));
    }
}

} // namespace kalahari::gui
