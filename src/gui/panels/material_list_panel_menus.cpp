// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_menus.cpp
/// @brief The menu of a row of a list of materials (the right button, the menu key)

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/art_provider.h"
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
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/card_cell_delegate.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractItemView>
#include <QAction>
#include <QMenu>
#include <QModelIndex>
#include <QPoint>
#include <QString>
#include <QTableView>
#include <QToolButton>

#include <optional>

namespace kalahari::gui {

void MaterialListPanel::fillMenu(QMenu& menu) {
    auto& art = core::ArtProvider::getInstance();
    auto& pm = m_book;
    const QModelIndex current = view()->currentIndex();
    // The row of a volume of a series: collapse it, expand it
    if (const std::optional<int> volume = view() == m_table ? volumeHeadingAt(current)
                                                            : std::nullopt) {
        addVolumeItems(menu, *volume);
        menu.addSeparator();
    }
    const MaterialRow* row = m_model->materialAt(m_filter->mapToSource(current).row());
    const bool changing = !pm.isReadOnly();
    if (row != nullptr && row->card) {
        fillCardMenu(menu, *row);
    } else if (row != nullptr) {
        const QString id = row->id;
        const bool quote = material_list::editsText(*row);
        //: Edits a material: its card in the middle of the window, or the editor of a working
        //: note. In Polish: &Edytuj
        QAction* edit = menu.addAction(art.getIcon(QStringLiteral("edit.rename"),
                                                   core::IconContext::Menu),
                                       ShortcutRules::menuText(MaterialList::tr("&Edit"),
                                                QKeyCombination(Qt::NoModifier, Qt::Key_Return)));
        QFont bold = edit->font();
        bold.setBold(true);
        edit->setFont(bold);
        connect(edit, &QAction::triggered, this,
                [this, id, quote]() { emit requestEdit(id, quote); });
        if (!row->text) {
            //: Opens a material as the settings say (a double-click): its preview, the system
            //: program, the browser. In Polish: &Otwórz
            QAction* open = menu.addAction(
                art.getIcon(QStringLiteral("common.openExternal"), core::IconContext::Menu),
                MaterialList::tr("&Open"));
            connect(open, &QAction::triggered, this, [this, id]() { emit requestOpen(id); });
            if (!row->texts.value(QString::fromLatin1(MaterialList::FILE)).isEmpty()) {
                //: In Polish: Pokaż w &folderze
                QAction* folder = menu.addAction(
                    art.getIcon(QStringLiteral("common.folder"), core::IconContext::Menu),
                    MaterialList::tr("Show in &Folder"));
                connect(folder, &QAction::triggered, this,
                        [this, id]() { emit requestShowInFolder(id); });
            }
        }
        // A material of the cover is chosen for it, rejected, or a draft again
        if (MaterialList::isCover(m_list) || !row->group.isEmpty()) {
            addCoverActions(menu, *row);
        }
        addClippingItems(menu, *row);
        menu.addSeparator();
        QAction* copy = menu.addAction(
            art.getIcon(QStringLiteral("edit.copy"), core::IconContext::Menu),
            //: In Polish: &Kopiuj
            ShortcutRules::menuText(MaterialList::tr("&Copy"),
                     QKeyCombination(Qt::ControlModifier, Qt::Key_C)));
        connect(copy, &QAction::triggered, this, &MaterialListPanel::copyCurrent);
        if (!row->text) {
            //: In Polish: &Powiąż...
            QAction* link = menu.addAction(
                art.getIcon(QStringLiteral("common.link"), core::IconContext::Menu),
                MaterialList::tr("&Link..."));
            link->setEnabled(changing);
            connect(link, &QAction::triggered, this, [this, id]() { emit requestLink(id); });
        }
        //: In Polish: Zmień &nazwę...
        QAction* rename = menu.addAction(ShortcutRules::menuText(MaterialList::tr("Rena&me..."),
                                                  QKeyCombination(Qt::NoModifier, Qt::Key_F2)));
        rename->setEnabled(changing);
        connect(rename, &QAction::triggered, this, [this, id]() { emit requestRename(id); });
        menu.addSeparator();
        //: In Polish: &Usuń...
        QAction* remove = menu.addAction(
            art.getIcon(QStringLiteral("edit.delete"), core::IconContext::Menu),
            ShortcutRules::menuText(MaterialList::tr("&Delete..."),
                     QKeyCombination(Qt::NoModifier, Qt::Key_Delete)));
        remove->setEnabled(changing);
        connect(remove, &QAction::triggered, this, [this, id]() { emit requestDelete(id); });
        //: In Polish: Właś&ciwości
        QAction* properties = menu.addAction(
            ShortcutRules::menuText(MaterialList::tr("P&roperties"),
                     QKeyCombination(Qt::AltModifier, Qt::Key_Return)));
        connect(properties, &QAction::triggered, this,
                [this, id]() { emit requestProperties(id); });
        menu.addSeparator();
    }
    QAction* add = menu.addAction(m_addButton->icon(),
                                  ShortcutRules::menuText(m_addButton->text(),
                                           QKeyCombination(Qt::NoModifier, Qt::Key_Insert)));
    add->setEnabled(m_addButton->isEnabled());
    connect(add, &QAction::triggered, this, [this]() { emit requestAdd(m_list); });
}

void MaterialListPanel::fillCardMenu(QMenu& menu, const MaterialRow& row) {
    auto& art = core::ArtProvider::getInstance();
    const bool changing = !m_book.isReadOnly();
    const QString id = row.id;
    //: Opens the full card of a character, a location or an item. In Polish: &Edytuj
    QAction* edit = menu.addAction(
        art.getIcon(QStringLiteral("edit.rename"), core::IconContext::Menu),
        ShortcutRules::menuText(MaterialList::tr("&Edit"),
                                QKeyCombination(Qt::NoModifier, Qt::Key_Return)));
    QFont bold = edit->font();
    bold.setBold(true);
    edit->setFont(bold);
    connect(edit, &QAction::triggered, this, [this, id]() { emit requestEdit(id, false); });
    //: Adds a relation of a card with another card in the window Relation. In Polish:
    //: Re&lacja...
    QAction* relation = menu.addAction(
        art.getIcon(QStringLiteral("common.link"), core::IconContext::Menu),
        CardList::tr("Re&lation..."));
    relation->setEnabled(changing);
    connect(relation, &QAction::triggered, this, [this, id]() { emit requestLink(id); });
    //: In Polish: Zmień &nazwę...
    QAction* rename = menu.addAction(MaterialList::tr("Rena&me..."));
    rename->setEnabled(changing);
    connect(rename, &QAction::triggered, this, [this, id]() { emit requestRename(id); });
    //: In Polish: &Kopiuj
    QAction* copy = menu.addAction(
        art.getIcon(QStringLiteral("edit.copy"), core::IconContext::Menu),
        ShortcutRules::menuText(MaterialList::tr("&Copy"),
                                QKeyCombination(Qt::ControlModifier, Qt::Key_C)));
    connect(copy, &QAction::triggered, this, &MaterialListPanel::copyCurrent);
    menu.addSeparator();
    //: In Polish: &Usuń...
    QAction* remove = menu.addAction(
        art.getIcon(QStringLiteral("edit.delete"), core::IconContext::Menu),
        ShortcutRules::menuText(MaterialList::tr("&Delete..."),
                                QKeyCombination(Qt::NoModifier, Qt::Key_Delete)));
    remove->setEnabled(changing);
    connect(remove, &QAction::triggered, this, [this, id]() { emit requestDelete(id); });
    //: In Polish: Właś&ciwości
    QAction* properties = menu.addAction(ShortcutRules::menuText(
        MaterialList::tr("P&roperties"), QKeyCombination(Qt::AltModifier, Qt::Key_Return)));
    connect(properties, &QAction::triggered, this, [this, id]() { emit requestProperties(id); });
    menu.addSeparator();
}

void MaterialListPanel::showMenuAt(QAbstractItemView* view, const QPoint& pos) {
    QMenu menu(this);
    const QModelIndex index = view->indexAt(pos);
    if (!index.isValid()) {
        view->selectionModel()->clearCurrentIndex();
        view->clearSelection();
    }
    fillMenu(menu);
    menu.exec(view->viewport()->mapToGlobal(pos));
}

}  // namespace kalahari::gui
