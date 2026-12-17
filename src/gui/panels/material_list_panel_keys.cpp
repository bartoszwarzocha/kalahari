// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_keys.cpp
/// @brief The keys of a list of materials: Enter, F2, Delete, Ctrl+C... on its rows, and Esc
///        and Down in its search

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/project_manager.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_filter.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"
#include "kalahari/gui/panels/detail/material_list_views.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/card_cell_delegate.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QEvent>
#include <QKeyCombination>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QTableView>
#include <QToolButton>

#include <algorithm>
#include <array>
#include <optional>

namespace kalahari::gui {

namespace {

/// The fields of a key that a list takes for itself, and the same keys of the window's commands
/// wait while the list has the keys
enum class ListKey { None, Edit, Properties, Add, Rename, Delete, Copy };

/// A key of a list without the keypad: its key, its modifiers and what it does
struct ListKeyBinding {
    Qt::Key key;
    Qt::KeyboardModifiers modifiers;
    ListKey listKey;
};

/// The keys a list takes: Enter edits, Alt+Enter shows the properties, Insert or
/// Ctrl+Shift+Enter adds, F2 renames, Delete deletes, Ctrl+C copies
constexpr std::array<ListKeyBinding, 10> LIST_KEYS{{
    {.key = Qt::Key_Return, .modifiers = Qt::NoModifier, .listKey = ListKey::Edit},
    {.key = Qt::Key_Enter, .modifiers = Qt::NoModifier, .listKey = ListKey::Edit},
    {.key = Qt::Key_Return, .modifiers = Qt::AltModifier, .listKey = ListKey::Properties},
    {.key = Qt::Key_Enter, .modifiers = Qt::AltModifier, .listKey = ListKey::Properties},
    {.key = Qt::Key_Insert, .modifiers = Qt::NoModifier, .listKey = ListKey::Add},
    {.key = Qt::Key_Return,
     .modifiers = Qt::ControlModifier | Qt::ShiftModifier,
     .listKey = ListKey::Add},
    {.key = Qt::Key_Enter,
     .modifiers = Qt::ControlModifier | Qt::ShiftModifier,
     .listKey = ListKey::Add},
    {.key = Qt::Key_F2, .modifiers = Qt::NoModifier, .listKey = ListKey::Rename},
    {.key = Qt::Key_Delete, .modifiers = Qt::NoModifier, .listKey = ListKey::Delete},
    {.key = Qt::Key_C, .modifiers = Qt::ControlModifier, .listKey = ListKey::Copy},
}};

ListKey listKeyOf(QKeyEvent* event) {
    const QKeyCombination keys = ShortcutRules::keysOf(event);
    const auto* binding = std::ranges::find_if(LIST_KEYS, [&keys](const ListKeyBinding& each) {
        return each.key == keys.key() && each.modifiers == keys.keyboardModifiers();
    });
    return binding != LIST_KEYS.end() ? binding->listKey : ListKey::None;
}

}  // namespace

bool MaterialListPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_search && event->type() == QEvent::KeyPress &&
        handleSearchKey(static_cast<const QKeyEvent*>(event))) {
        return true;
    }
    const bool keys =
        event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress;
    if (!keys || (watched != m_table && watched != m_tiles)) {
        return QWidget::eventFilter(watched, event);
    }
    auto* key = static_cast<QKeyEvent*>(event);
    if (watched == m_table && handleVolumeKey(key)) {
        return true;
    }
    if (listKeyOf(key) == ListKey::None) {
        return QWidget::eventFilter(watched, event);
    }
    if (event->type() == QEvent::ShortcutOverride) {
        key->accept();
        return true;
    }
    return handleKey(static_cast<QAbstractItemView*>(watched), key);
}

bool MaterialListPanel::handleSearchKey(const QKeyEvent* key) {
    if (key->modifiers() != Qt::NoModifier) {
        return false;
    }
    // Esc clears the search, then gives the keys to the list; Down goes to the list
    if (key->key() == Qt::Key_Escape && !m_search->text().isEmpty()) {
        m_search->clear();
        return true;
    }
    if (key->key() == Qt::Key_Escape || key->key() == Qt::Key_Down) {
        focusList();
        return true;
    }
    return false;
}

bool MaterialListPanel::handleVolumeKey(QKeyEvent* key) {
    // On the row of a volume of a series: Left collapses it, Right expands it, Space and Enter
    // do one or the other
    const std::optional<int> volume = volumeHeadingAt(m_table->currentIndex());
    const int pressed = key->key();
    const bool volumeKey =
        volume.has_value() &&
        (key->modifiers() & ~Qt::KeyboardModifiers(Qt::KeypadModifier)) == Qt::NoModifier &&
        (pressed == Qt::Key_Left || pressed == Qt::Key_Right || pressed == Qt::Key_Space ||
         pressed == Qt::Key_Return || pressed == Qt::Key_Enter);
    if (!volumeKey) {
        return false;
    }
    if (key->type() == QEvent::KeyPress) {
        const bool collapse =
            pressed == Qt::Key_Left || (pressed != Qt::Key_Right && !isVolumeCollapsed(*volume));
        setVolumeCollapsed(*volume, collapse);
    }
    key->accept();
    return true;
}

bool MaterialListPanel::handleKey(QAbstractItemView* view, QKeyEvent* key) {
    const MaterialRow* row =
        m_model->materialAt(m_filter->mapToSource(view->currentIndex()).row());
    const ListKey what = listKeyOf(key);
    if (what == ListKey::Add) {
        if (m_addButton->isEnabled()) {
            emit requestAdd(m_list);
        }
        return true;
    }
    if (row == nullptr) {
        return true;
    }
    switch (what) {
    case ListKey::Edit:
        emit requestEdit(row->id, material_list::editsText(*row));
        break;
    case ListKey::Properties:
        emit requestProperties(row->id);
        break;
    case ListKey::Rename:
        renameFromKeys(view, row->id);
        break;
    case ListKey::Delete:
        if (!m_book.isReadOnly()) {
            emit requestDelete(row->id);
        }
        break;
    case ListKey::Copy:
        copyCurrent();
        break;
    default:
        break;
    }
    return true;
}

void MaterialListPanel::renameFromKeys(QAbstractItemView* view, const QString& id) {
    if (!m_book.isReadOnly() && !editCell(view)) {
        emit requestRename(id);
    }
}

bool MaterialListPanel::editCell(QAbstractItemView* view) {
    const QModelIndex index = view->currentIndex();
    if (!m_cards || view != m_table || !index.flags().testFlag(Qt::ItemIsEditable)) {
        return false;
    }
    m_table->edit(index);
    return true;
}

}  // namespace kalahari::gui
