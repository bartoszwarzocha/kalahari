// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_model.h
/// @brief The rows of a list of materials (not part of the API of MaterialListPanel): its
///        materials in the columns of its kind, and in the list of the cover a row that names
///        each group

#ifndef KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_MODEL_H
#define KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_MODEL_H

#include "kalahari/gui/material_list.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include <QPixmap>
#include <QSet>
#include <QString>
#include <QVariant>

#include <functional>
#include <utility>

namespace kalahari::gui {

/// @brief The materials of a list (MaterialList::rowsOf()) in the columns of its kind
class MaterialListModel : public QAbstractTableModel {
public:
    using QAbstractTableModel::QAbstractTableModel;

    /// What gives the portraits of the cards: the card and the side in pixels
    using PortraitSource = std::function<QPixmap(const QString& cardId, int side)>;

    /// The portraits of the cards from @p source
    void setPortraits(PortraitSource source) { m_portraitOf = std::move(source); }

    /// The materials @p rows in the columns @p columns; @p leadIcon: the icon of a material
    /// beside its kind or its title; @p groups: a row that names each group of the cover
    void setContents(const QList<MaterialColumn>& columns, const QList<MaterialRow>& rows,
                     bool leadIcon, bool groups);

    /// The icons again (another theme)
    void refreshIcons();

    /// The row @p row: a material or a row that names a group; nullptr past the rows
    [[nodiscard]] const MaterialRow* rowAt(int row) const;

    /// A material at @p row; nullptr for a row that names a group
    [[nodiscard]] const MaterialRow* materialAt(int row) const;

    /// The materials, without the rows that name groups
    [[nodiscard]] int materialCount() const { return m_materials; }

    /// The volumes of a series whose groups are collapsed (MaterialRow::volumeOrder), as the
    /// rows that name them show it
    void setCollapsed(const QSet<int>& volumes);

    /// The id of column @p column (MaterialColumn::id); empty past the columns
    [[nodiscard]] QString columnId(int column) const;

    /// The column of the titles; -1: the kind has none
    [[nodiscard]] int titleColumn() const { return m_titleColumn; }

    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;

private:
    /// What a row that names a group, or a volume of a series, has in @p role
    [[nodiscard]] QVariant headingData(const MaterialRow& row, int role) const;

    /// What material @p row has in column @p column in @p role: what the whole row has, else
    /// what its cell has (cellData())
    [[nodiscard]] QVariant materialData(const MaterialRow& row, int column, int role) const;

    /// What the cell of material @p row in column @p column has in @p role: its text, font,
    /// tooltip, icon, text for the screen readers and value to sort by
    [[nodiscard]] QVariant cellData(const MaterialRow& row, int column, int role) const;

    /// The icon of @p row in column @p column: the thumbnail of a picture, the portrait of a
    /// card beside its name, else the icon of its kind beside its kind or its title
    [[nodiscard]] QVariant decorationOf(const MaterialRow& row, int column,
                                        bool thumbnail) const;

    /// The picture of the tile of @p row: that of a picture, the portrait of a card, else the
    /// icon of its kind
    [[nodiscard]] QPixmap tileOf(const MaterialRow& row) const;

    /// The portrait of card @p cardId at @p side pixels, kept while the list has its rows
    [[nodiscard]] QPixmap portraitOf(const QString& cardId, int side) const;

    /// The line of a tile under its title: what a material of the kind is told by at once
    [[nodiscard]] static QString detailOf(const MaterialRow& row);

    QList<MaterialColumn> m_columns;
    QList<MaterialRow> m_rows;  ///< The materials, then the rows that name the groups
    PortraitSource m_portraitOf;
    mutable QHash<QString, QPixmap> m_portraits;  ///< By the card and the side
    int m_materials = 0;
    int m_leadColumn = -1;
    int m_titleColumn = -1;
    QSet<int> m_collapsed;  ///< setCollapsed()
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_MODEL_H
