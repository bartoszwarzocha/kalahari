// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_filter.h
/// @brief The rows of a list of materials that its search and its filters let through, sorted
///        (not part of the API of MaterialListPanel)

#ifndef KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_FILTER_H
#define KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_FILTER_H

#include <QCollator>
#include <QHash>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <optional>

namespace kalahari::gui {

struct MaterialRow;

/// @brief The rows of a list that the search and the filters let through, sorted
class MaterialListFilter : public QSortFilterProxyModel {
public:
    /// The rows of the model set with setSourceModel(), sorted by MaterialListPanel::SORT_ROLE
    explicit MaterialListFilter(QObject* parent = nullptr);

    /// The words of @p search; the materials linked with @p linkedWith (empty: any) or
    /// @p withoutLinks; the words typed under the columns (@p columnFilter: column -> words);
    /// @p groups: the rows that name the groups of the cover; @p part: only the materials of
    /// the cover of this part (empty: all)
    void setFilters(const QString& search, const QString& linkedWith, bool withoutLinks,
                    const QHash<QString, QString>& columnFilter, bool groups,
                    const QString& part);

protected:
    [[nodiscard]] bool filterAcceptsRow(int sourceRow,
                                        const QModelIndex& sourceParent) const override;

    [[nodiscard]] bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    /// Whether the search and the filters let material @p material through
    [[nodiscard]] bool accepts(const MaterialRow& material) const;

    /// In groups, whether row @p left goes before row @p right by their groups: the groups in
    /// their order, each after the row that names it, whichever way the column sorts; none in
    /// one group or without groups
    [[nodiscard]] std::optional<bool> groupLessThan(const QModelIndex& left,
                                                    const QModelIndex& right) const;

    /// -1, 0 or 1 as value @p first of a column goes before, with or after @p second: dates,
    /// numbers, else texts in the order of the language; no value after a value
    [[nodiscard]] int compareValues(const QVariant& first, const QVariant& second) const;

    QCollator m_collator;
    QStringList m_words;
    QString m_linkedWith;
    bool m_withoutLinks = false;
    QHash<QString, QString> m_columnFilter;
    bool m_groups = false;  ///< The rows that name the groups of the cover are shown
    QString m_part;         ///< Only the materials of the cover of this part; empty: all
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_FILTER_H
