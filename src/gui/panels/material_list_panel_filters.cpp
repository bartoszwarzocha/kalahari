// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_filters.cpp
/// @brief The search and the filters of a list of materials

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_filter.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"
#include "kalahari/gui/panels/detail/material_list_views.h"
#include "kalahari/gui/widgets/cover_plan.h"

#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QHash>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QString>
#include <QStringList>
#include <QToolButton>

#include <algorithm>

namespace kalahari::gui {

void MaterialListPanel::setPartFilter(const QString& part) {
    const int index = m_partBox->findData(part);
    m_partBox->setCurrentIndex(std::max(0, index));
}

void MaterialListPanel::showColumnFilters(bool shown) {
    if (m_columnFiltersButton->isChecked() != shown) {
        const QSignalBlocker blocker(m_columnFiltersButton);
        m_columnFiltersButton->setChecked(shown);
    }
    m_states[m_list].columnFilters = shown;
    m_header->setFieldsShown(shown);
    if (shown) {
        // The first field of the columns shown gets the keys
        for (int visual = 0; visual < m_header->count(); ++visual) {
            const int logical = m_header->logicalIndex(visual);
            QLineEdit* field = m_header->fieldOf(m_model->columnId(logical));
            if (!m_header->isSectionHidden(logical) && field != nullptr && field->isEnabled()) {
                if (m_columnFiltersButton->hasFocus()) {
                    field->setFocus(Qt::OtherFocusReason);
                }
                break;
            }
        }
    }
    applyFilters();
}

void MaterialListPanel::setColumnFilter(const QString& columnId, const QString& text) {
    showColumnFilters(true);
    if (QLineEdit* field = m_header->fieldOf(columnId)) {
        field->setText(text);
    }
}

void MaterialListPanel::applyFilters() {
    if (m_model == nullptr || m_filter == nullptr) {
        return;
    }
    const State& state = m_states[m_list];
    // The filter of a hidden column does not hide rows
    QHash<QString, QString> columnFilter;
    if (m_header->fieldsShown()) {
        for (auto it = state.columnFilter.cbegin(); it != state.columnFilter.cend(); ++it) {
            const int column = columnOf(it.key());
            if (column >= 0 && !m_header->isSectionHidden(column)) {
                columnFilter.insert(it.key(), it.value());
            }
        }
    }
    const QString current = currentMaterial();
    const bool loading = m_loading;
    m_loading = true;
    m_filter->setFilters(m_search->text(), m_linkedWith->currentData().toString(),
                         m_withoutLinks->isChecked(), columnFilter, groupsApply(),
                         MaterialList::hasGroups(m_list) ? m_partBox->currentData().toString()
                                                         : QString());
    if (!current.isEmpty()) {
        selectMaterial(current);
    }
    m_loading = loading;
    const bool filtered = !m_search->text().isEmpty() || m_linkedWith->currentIndex() > 0 ||
                          m_withoutLinks->isChecked() || !columnFilter.isEmpty() ||
                          m_partBox->currentIndex() > 0;
    m_clearButton->setVisible(filtered);
    updatePlan();
    updateFooter();
    updateCommands();
}

void MaterialListPanel::fillLinkedWith() {
    const QString chosen = m_linkedWith->currentData().toString();
    const QSignalBlocker blocker(m_linkedWith);
    m_linkedWith->clear();
    //: The filter "Linked with:" that lets every material through. In Polish: dowolnym
    //: elementem
    m_linkedWith->addItem(MaterialList::tr("any element"), QString());
    // What the materials of the list are linked with, by title
    QStringList targets;
    for (int row = 0; row < m_model->rowCount(); ++row) {
        for (const QString& link : m_model->rowAt(row)->links) {
            if (!targets.contains(link) && !linkTitle(m_book, link).isEmpty()) {
                targets << link;
            }
        }
    }
    QCollator collator;
    collator.setNumericMode(true);
    std::ranges::sort(targets, [this, &collator](const QString& first, const QString& second) {
        return collator.compare(linkTitle(m_book, first), linkTitle(m_book, second)) < 0;
    });
    for (const QString& target : targets) {
        m_linkedWith->addItem(linkIcon(m_book, target, core::IconContext::ComboBox),
                              linkTitle(m_book, target), target);
    }
    m_linkedWith->setCurrentIndex(std::max(0, m_linkedWith->findData(chosen)));
}

void MaterialListPanel::clearFilters() {
    const QSignalBlocker blockSearch(m_search);
    const QSignalBlocker blockLinked(m_linkedWith);
    const QSignalBlocker blockWithout(m_withoutLinks);
    const QSignalBlocker blockPart(m_partBox);
    m_search->clear();
    m_linkedWith->setCurrentIndex(0);
    m_withoutLinks->setChecked(false);
    m_partBox->setCurrentIndex(0);
    m_states[m_list].part.clear();
    for (const MaterialColumn& column : m_columns) {
        if (QLineEdit* field = m_header->fieldOf(column.id)) {
            const QSignalBlocker blockField(field);
            field->clear();
        }
    }
    m_states[m_list].columnFilter.clear();
    applyFilters();
    focusList();
}

}  // namespace kalahari::gui
