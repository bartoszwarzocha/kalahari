// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_cover.cpp
/// @brief The list of the cover: its plan, its groups by kind, Add with the kinds and the choice
///        of a material for the cover

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/material_kinds.h"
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
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/card_cell_delegate.h"
#include "kalahari/gui/widgets/cover_plan.h"

#include <QAbstractItemView>
#include <QAction>
#include <QComboBox>
#include <QLatin1String>
#include <QList>
#include <QMenu>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QString>
#include <QTableView>
#include <QToolButton>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// The pictures of @p book an endpaper can be filled with: of the cover first, then of the
/// pictures
QList<CoverPlanPicture> endpaperPictures(const core::ProjectManager& book) {
    QList<CoverPlanPicture> covers;
    QList<CoverPlanPicture> pictures;
    for (const MaterialRow& row :
         MaterialList::rowsOf(book, QString::fromLatin1(MaterialList::ALL))) {
        const core::ProjectElement* element = book.findElement(row.id);
        if (element == nullptr || row.picture.isEmpty()) {
            continue;
        }
        const bool cover = CoverNames::isCoverMaterial(*element);
        if (!cover && SourceNames::baseKindOf(*element) !=
                          QLatin1String(core::MaterialKinds::PICTURE)) {
            continue;
        }
        CoverPlanPicture picture;
        picture.id = row.id;
        picture.title = row.texts.value(QString::fromLatin1(MaterialList::TITLE));
        picture.group = MaterialList::nameOf(row.kind);
        picture.picture = row.picture;
        picture.rotation = row.rotation;
        (cover ? covers : pictures) << picture;
    }
    return covers + pictures;
}

}  // namespace

void MaterialListPanel::showPlan(bool plan) {
    const bool hasPlan = MaterialList::isCover(m_list);
    plan = plan && hasPlan;
    if (hasPlan && MaterialList::planShown(m_list) != plan) {
        MaterialList::setPlanShown(m_list, plan);
    }
    if (!plan) {
        if (planShowing()) {
            showTiles(MaterialList::tilesShown(m_list));
        }
        return;
    }
    const bool focused = view()->hasFocus();
    m_stack->setCurrentWidget(m_planArea);
    setFocusProxy(m_plan);
    m_tableButton->setChecked(false);
    m_tilesButton->setChecked(false);
    m_planButton->setChecked(true);
    m_columnsButton->setEnabled(false);
    m_columnFiltersButton->setEnabled(false);
    m_groupsButton->setEnabled(false);
    applyFilters();
    if (focused) {
        focusList();
    }
}

void MaterialListPanel::showGroups(bool groups) {
    if (!MaterialList::hasGroups(m_list)) {
        return;
    }
    if (m_groupsButton->isChecked() != groups) {
        const QSignalBlocker blocker(m_groupsButton);
        m_groupsButton->setChecked(groups);
    }
    if (MaterialList::groupsShown(m_list) != groups) {
        MaterialList::setGroupsShown(m_list, groups);
    }
    // The groups say what the materials are: the column Kind waits for the table without them
    const QString partColumn = MaterialList::partColumnOf(m_list);
    if (const int part = columnOf(partColumn); part >= 0) {
        m_header->setSectionHidden(
            part, groups || !MaterialList::shownColumns(m_book, m_list).contains(partColumn));
        widenColumn(part);
        m_header->placeFields();
    }
    applyFilters();
}

bool MaterialListPanel::groupsApply() const {
    return MaterialList::hasGroups(m_list) && m_groupsButton->isChecked() &&
           m_stack->currentWidget() == m_table;
}

void MaterialListPanel::updatePlan() {
    if (m_stack->currentWidget() != m_planArea) {
        return;
    }
    // The cover of the current volume of a series: its own materials and the whole series'
    QList<CoverPlanItem> items;
    const int volume = static_cast<int>(m_book.currentBookIndex() + 1);
    for (int proxyRow = 0; proxyRow < m_filter->rowCount(); ++proxyRow) {
        const MaterialRow* row =
            m_model->materialAt(m_filter->mapToSource(m_filter->index(proxyRow, 0)).row());
        if (row == nullptr || (row->volumeOrder != 0 && row->volumeOrder != volume)) {
            continue;
        }
        CoverPlanItem item;
        item.id = row->id;
        item.part = row->group;
        item.place = row->place;
        item.state = row->state;
        item.title = row->texts.value(QString::fromLatin1(MaterialList::TITLE));
        item.text = row->body;
        item.author = row->texts.value(QString::fromLatin1(MaterialList::COVER_AUTHOR));
        item.picture = row->picture;
        item.rotation = row->rotation;
        item.iconId = row->iconId;
        items << item;
    }
    const core::CoverParts parts = m_book.coverParts();
    if (!(m_plan->parts() == parts)) {
        m_plan->setParts(parts);
    }
    m_plan->setEditable(!m_book.isReadOnly());
    m_plan->setPictures(endpaperPictures(m_book));
    m_plan->setItems(items);
    m_plan->setCurrent(currentMaterial());
}

bool MaterialListPanel::planShowing() const {
    return m_stack->currentWidget() == m_planArea;
}

void MaterialListPanel::fillCoverChoices() {
    const QString chosen = m_states.value(m_list).part;
    {
        const QSignalBlocker blocker(m_partBox);
        m_partBox->clear();
        //: The filter Kind of the list of the cover that shows all of them. In Polish:
        //: wszystkie
        m_partBox->addItem(MaterialList::tr("all"), QString());
        for (const QString& part : core::CoverMaterial::parts()) {
            m_partBox->addItem(core::ArtProvider::getInstance().getIcon(
                                   CoverNames::partIconId(part), core::IconContext::ComboBox),
                               CoverNames::partName(part), part);
        }
        m_partBox->setCurrentIndex(std::max(0, m_partBox->findData(chosen)));
    }
    m_addMenu->clear();
    if (!MaterialList::isCover(m_list)) {
        m_addButton->setMenu(nullptr);
        m_addButton->setPopupMode(QToolButton::DelayedPopup);
        return;
    }
    // Add with the kind chosen last (Insert), or a kind of its menu
    for (const QString& part : core::CoverMaterial::parts()) {
        QAction* action = m_addMenu->addAction(CoverNames::partName(part) + QStringLiteral("..."));
        action->setProperty("iconId", CoverNames::partIconId(part));
        connect(action, &QAction::triggered, this,
                [this, part]() { emit requestAddCover(m_list, part); });
    }
    m_addButton->setMenu(m_addMenu);
    m_addButton->setPopupMode(QToolButton::MenuButtonPopup);
}

void MaterialListPanel::addCoverActions(QMenu& menu, const MaterialRow& row) {
    auto& art = core::ArtProvider::getInstance();
    const bool changing = !m_book.isReadOnly();
    const QString id = row.id;
    using core::CoverMaterial;
    const QString state = row.state;
    //: Chooses a material for the cover; a description, a tagline or a design of the
    //: same place is no longer chosen. In Polish: &Wybierz na okładkę
    QAction* choose = menu.addAction(
        art.getIcon(QStringLiteral("cover.choose"), core::IconContext::Menu),
        MaterialList::tr("C&hoose for the Cover"));
    choose->setEnabled(changing && state != QLatin1String(CoverMaterial::CHOSEN));
    connect(choose, &QAction::triggered, this, [this, id]() {
        emit requestCoverState(id, QString::fromLatin1(core::CoverMaterial::CHOSEN));
    });
    //: Rejects a material of the cover; it stays in the list. In Polish: O&drzuć
    QAction* reject = menu.addAction(
        art.getIcon(QStringLiteral("cover.reject"), core::IconContext::Menu),
        MaterialList::tr("Re&ject"));
    reject->setEnabled(changing && state != QLatin1String(CoverMaterial::REJECTED));
    connect(reject, &QAction::triggered, this, [this, id]() {
        emit requestCoverState(id, QString::fromLatin1(core::CoverMaterial::REJECTED));
    });
    if (!state.isEmpty()) {
        //: Makes a material of the cover chosen or rejected a draft again. In Polish:
        //: Przywróć jako &roboczy
        QAction* draft = menu.addAction(MaterialList::tr("&Back to Draft"));
        draft->setEnabled(changing);
        connect(draft, &QAction::triggered, this,
                [this, id]() { emit requestCoverState(id, QString()); });
    }
}

}  // namespace kalahari::gui
