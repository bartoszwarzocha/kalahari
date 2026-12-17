// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_views.h
/// @brief The views of a list of materials (not part of the API of MaterialListPanel): the
///        table with the fields that filter its columns under its header, the tiles, and how
///        they paint the materials

#ifndef KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_VIEWS_H
#define KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_VIEWS_H

#include "kalahari/gui/material_list.h"

#include <QHeaderView>
#include <QList>
#include <QListView>
#include <QPalette>
#include <QString>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTableView>

#include <functional>

class QLineEdit;

namespace kalahari::gui {

namespace material_list {

/// @brief The table of a list, which says why it has no rows
class ListTable : public QTableView {
public:
    using QTableView::QTableView;

    /// What the table says while it has no rows
    void setEmptyText(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_emptyText;
};

/// @brief The tiles of a list, which say why they have no tiles
class ListTiles : public QListView {
public:
    using QListView::QListView;

    /// What the tiles say while they have none
    void setEmptyText(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString m_emptyText;
};

/// @brief Paints a tile: the picture or the icon of the material, its title and a line under
/// it; the tile of a card with its portrait, its kind and In Short
class TileDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override;

private:
    /// The colors of a tile: of a list that has the keys, of one that has not, or disabled
    static QPalette::ColorGroup groupOf(const QStyleOptionViewItem& option);

    /// The tile of a card: its portrait on a stripe of its color, its name, its kind and In
    /// Short
    static void paintCard(QPainter* painter, const QStyleOptionViewItem& option,
                          const QModelIndex& index);
};

/// @brief Paints the rows of the table; a row that names a group of the list of the cover
/// across all its columns, each cell its part of the name, so that the columns may move
class TableDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

}  // namespace material_list

/// @brief The header of the table, with a field under each column that filters it
class FilterHeader : public QHeaderView {
public:
    /// A header of the columns that sorts them with a click and moves them with the mouse
    explicit FilterHeader(QWidget* parent = nullptr);

    /// The fields of columns @p columns; @p changed gets the column and the text typed
    void setColumns(const QList<MaterialColumn>& columns,
                    const std::function<void(const QString&, const QString&)>& changed);

    /// The field that filters column @p columnId; nullptr: none
    [[nodiscard]] QLineEdit* fieldOf(const QString& columnId) const;

    /// Show the fields under the headers, or hide them
    void setFieldsShown(bool shown);

    /// Whether the fields under the headers are shown
    [[nodiscard]] bool fieldsShown() const { return m_shown; }

    [[nodiscard]] QSize sizeHint() const override;

    /// The fields follow the columns: where they are, how wide, scrolled
    void placeFields();

protected:
    void updateGeometries() override;

private:
    [[nodiscard]] int fieldHeight() const;

    QList<QLineEdit*> m_fields;
    QStringList m_ids;
    bool m_shown = false;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_VIEWS_H
