// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_volumes.cpp
/// @brief The volumes of a series in the list of the cover: the row that names each volume
///        collapses and expands its groups

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_filter.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"

#include <QAction>
#include <QList>
#include <QMenu>
#include <QSet>
#include <QTableView>

#include <optional>

namespace kalahari::gui {

void MaterialListPanel::setVolumeCollapsed(int volumeOrder, bool collapsed) {
    QSet<int>& volumes = m_states[m_list].collapsedVolumes;
    if (volumes.contains(volumeOrder) == collapsed) {
        return;
    }
    if (collapsed) {
        volumes.insert(volumeOrder);
    } else {
        volumes.remove(volumeOrder);
    }
    applyCollapsed();
}

bool MaterialListPanel::isVolumeCollapsed(int volumeOrder) const {
    return m_states.value(m_list).collapsedVolumes.contains(volumeOrder);
}

void MaterialListPanel::applyCollapsed() {
    if (m_model == nullptr || m_filter == nullptr || m_table == nullptr) {
        return;
    }
    const QSet<int> collapsed = groupsApply() ? m_states.value(m_list).collapsedVolumes
                                              : QSet<int>();
    m_model->setCollapsed(collapsed);
    for (int proxyRow = 0; proxyRow < m_filter->rowCount(); ++proxyRow) {
        const MaterialRow* row =
            m_model->rowAt(m_filter->mapToSource(m_filter->index(proxyRow, 0)).row());
        const bool hidden = row != nullptr && !row->volumeHeading && !row->volume.isEmpty() &&
                            collapsed.contains(row->volumeOrder);
        if (m_table->isRowHidden(proxyRow) != hidden) {
            m_table->setRowHidden(proxyRow, hidden);
        }
    }
    keepKeysShown();
}

void MaterialListPanel::keepKeysShown() {
    const QModelIndex current = m_table->currentIndex();
    if (!current.isValid() || !m_table->isRowHidden(current.row())) {
        return;
    }
    const MaterialRow* row = m_model->rowAt(m_filter->mapToSource(current).row());
    for (int proxyRow = 0; row != nullptr && proxyRow < m_filter->rowCount(); ++proxyRow) {
        const QModelIndex index = m_filter->index(proxyRow, 0);
        if (volumeHeadingAt(index) == row->volumeOrder) {
            m_table->selectionModel()->setCurrentIndex(
                index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            return;
        }
    }
}

std::optional<int> MaterialListPanel::volumeHeadingAt(const QModelIndex& index) const {
    if (!index.isValid() || index.model() != m_filter) {
        return std::nullopt;
    }
    const MaterialRow* row = m_model->rowAt(m_filter->mapToSource(index).row());
    return row != nullptr && row->volumeHeading ? std::optional<int>(row->volumeOrder)
                                                : std::nullopt;
}

void MaterialListPanel::addVolumeItems(QMenu& menu, int volumeOrder) {
    const bool collapsed = isVolumeCollapsed(volumeOrder);
    QAction* toggle = menu.addAction(collapsed
                                         //: The menu of the row of a volume of a series in a
                                         //: list of materials. In Polish: &Rozwiń tom
                                         ? MaterialList::tr("&Expand Volume")
                                         //: In Polish: &Zwiń tom
                                         : MaterialList::tr("&Collapse Volume"));
    connect(toggle, &QAction::triggered, this, [this, volumeOrder, collapsed]() {
        setVolumeCollapsed(volumeOrder, !collapsed);
    });
    // The volumes the list shows
    QList<int> volumes;
    for (int proxyRow = 0; proxyRow < m_filter->rowCount(); ++proxyRow) {
        if (const std::optional<int> volume = volumeHeadingAt(m_filter->index(proxyRow, 0))) {
            volumes << *volume;
        }
    }
    const auto all = [this, volumes](bool collapse) {
        for (const int volume : volumes) {
            setVolumeCollapsed(volume, collapse);
        }
    };
    //: In Polish: Zwiń &wszystkie tomy
    connect(menu.addAction(MaterialList::tr("Collapse &All Volumes")), &QAction::triggered, this,
            [all]() { all(true); });
    //: In Polish: Rozwiń wszystkie t&omy
    connect(menu.addAction(MaterialList::tr("Expand All Vol&umes")), &QAction::triggered, this,
            [all]() { all(false); });
}

}  // namespace kalahari::gui
