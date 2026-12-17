// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_filter.cpp
/// @brief The rows of a list of materials that its search and its filters let through, sorted:
///        in the list of the cover the groups in their order

#include "kalahari/gui/panels/detail/material_list_filter.h"

#include "kalahari/core/cover_material.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"
#include "kalahari/gui/panels/material_list_panel.h"

#include <QDateTime>
#include <QHash>
#include <QMetaType>
#include <QModelIndex>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <limits>
#include <optional>
#include <utility>

namespace kalahari::gui {

namespace {

/// The place of the group of @p part in the list: the parts of the cover in their order, then
/// those the program does not know
int groupOrderOf(const QString& part) {
    const QStringList& parts = core::CoverMaterial::parts();
    return parts.contains(part) ? static_cast<int>(parts.indexOf(part))
                                : static_cast<int>(parts.size());
}

/// The place of the group of @p row in the list: by its volume of a series, then by its part;
/// the row that names a volume before the groups of the volume
std::pair<int, int> groupPlaceOf(const MaterialRow& row) {
    return {row.volumeOrder,
            row.volumeHeading ? std::numeric_limits<int>::min() : groupOrderOf(row.group)};
}

/// -1, 0 or 1 as @p first is less than, the same as or more than @p second
template <typename T>
int compareOf(const T& first, const T& second) {
    if (first < second) {
        return -1;
    }
    return second < first ? 1 : 0;
}

}  // namespace

MaterialListFilter::MaterialListFilter(QObject* parent) : QSortFilterProxyModel(parent) {
    m_collator.setNumericMode(true);
    m_collator.setCaseSensitivity(Qt::CaseInsensitive);
    setSortRole(MaterialListPanel::SORT_ROLE);
}

void MaterialListFilter::setFilters(const QString& search, const QString& linkedWith,
                                    bool withoutLinks,
                                    const QHash<QString, QString>& columnFilter, bool groups,
                                    const QString& part) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
#endif
    const bool regroup = groups != m_groups;
    m_groups = groups;
    m_part = part;
    m_words = search.toLower().split(u' ', Qt::SkipEmptyParts);
    m_linkedWith = linkedWith;
    m_withoutLinks = withoutLinks;
    m_columnFilter.clear();
    for (auto it = columnFilter.cbegin(); it != columnFilter.cend(); ++it) {
        const QString words = it.value().trimmed().toLower();
        if (!words.isEmpty()) {
            m_columnFilter.insert(it.key(), words);
        }
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateRowsFilter();
#endif
    // The groups come first in the order of the rows, or not at all
    if (regroup) {
        invalidate();
    }
}

bool MaterialListFilter::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    Q_UNUSED(sourceParent);
    const auto* model = static_cast<const MaterialListModel*>(sourceModel());
    const MaterialRow* row = model->rowAt(sourceRow);
    if (row == nullptr) {
        return false;
    }
    // A row that names a group while the group has a material shown
    if (!row->heading.isEmpty()) {
        if (!m_groups) {
            return false;
        }
        for (int other = 0; other < model->rowCount(); ++other) {
            const MaterialRow* material = model->materialAt(other);
            if (material != nullptr && material_list::isUnder(*material, *row) &&
                accepts(*material)) {
                return true;
            }
        }
        return false;
    }
    return accepts(*row);
}

bool MaterialListFilter::accepts(const MaterialRow& material) const {
    const MaterialRow* row = &material;
    if (!m_part.isEmpty() && row->group != m_part) {
        return false;
    }
    for (const QString& word : m_words) {
        if (!row->search.contains(word)) {
            return false;
        }
    }
    if (!m_linkedWith.isEmpty() && !row->links.contains(m_linkedWith)) {
        return false;
    }
    if (m_withoutLinks && !row->links.isEmpty()) {
        return false;
    }
    for (auto it = m_columnFilter.cbegin(); it != m_columnFilter.cend(); ++it) {
        if (!row->texts.value(it.key()).toLower().contains(it.value())) {
            return false;
        }
    }
    return true;
}

bool MaterialListFilter::lessThan(const QModelIndex& left, const QModelIndex& right) const {
    if (const std::optional<bool> grouped = groupLessThan(left, right)) {
        return *grouped;
    }
    if (const int compared = compareValues(left.data(MaterialListPanel::SORT_ROLE),
                                           right.data(MaterialListPanel::SORT_ROLE));
        compared != 0) {
        return compared < 0;
    }
    // The same value: by the titles
    const auto* model = static_cast<const MaterialListModel*>(sourceModel());
    const int title = model->titleColumn();
    if (title < 0 || title == left.column()) {
        return left.row() < right.row();
    }
    return m_collator.compare(left.siblingAtColumn(title).data().toString(),
                              right.siblingAtColumn(title).data().toString()) < 0;
}

std::optional<bool> MaterialListFilter::groupLessThan(const QModelIndex& left,
                                                      const QModelIndex& right) const {
    const auto* model = static_cast<const MaterialListModel*>(sourceModel());
    const MaterialRow* first = m_groups ? model->rowAt(left.row()) : nullptr;
    const MaterialRow* second = m_groups ? model->rowAt(right.row()) : nullptr;
    if (first == nullptr || second == nullptr) {
        return std::nullopt;
    }
    const bool ascending = sortOrder() == Qt::AscendingOrder;
    const std::pair<int, int> firstPlace = groupPlaceOf(*first);
    const std::pair<int, int> secondPlace = groupPlaceOf(*second);
    if (firstPlace != secondPlace) {
        return ascending ? firstPlace < secondPlace : firstPlace > secondPlace;
    }
    const bool firstHeading = !first->heading.isEmpty();
    const bool secondHeading = !second->heading.isEmpty();
    if (firstHeading != secondHeading) {
        return ascending ? firstHeading : secondHeading;
    }
    return std::nullopt;
}

int MaterialListFilter::compareValues(const QVariant& first, const QVariant& second) const {
    if (first.typeId() == QMetaType::QDateTime && second.typeId() == QMetaType::QDateTime) {
        return compareOf(first.toDateTime(), second.toDateTime());
    }
    if (first.typeId() != QMetaType::QString && second.typeId() != QMetaType::QString &&
        first.canConvert<qlonglong>() && second.canConvert<qlonglong>()) {
        return compareOf(first.toLongLong(), second.toLongLong());
    }
    const QString firstText = first.toString();
    const QString secondText = second.toString();
    // A material without a value comes after those with one, whichever way the column sorts
    if (firstText.isEmpty() != secondText.isEmpty()) {
        return secondText.isEmpty() == (sortOrder() == Qt::AscendingOrder) ? -1 : 1;
    }
    return m_collator.compare(firstText, secondText);
}

}  // namespace kalahari::gui
