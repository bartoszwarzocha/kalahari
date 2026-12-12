// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file new_file_kind_list.h
/// @brief New File: the list of the kinds, its tiles with the names of the parts of the book
///        between them; used only by the sources of NewFileDialog

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_KIND_LIST_H
#define KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_KIND_LIST_H

#include <QEvent>
#include <QFont>
#include <QItemSelectionModel>
#include <QListWidget>
#include <QModelIndex>
#include <QSize>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <Qt>

class QPainter;
class QWidget;

namespace kalahari::gui::dialogs::new_file {

constexpr int KIND_ROLE = Qt::UserRole;            ///< Index of the kind of a tile in Book::kinds
constexpr int HEADING_ROLE = Qt::UserRole + 1;     ///< The item names a part of the book
constexpr int EMPTY_FILE_ROLE = Qt::UserRole + 2;  ///< The tile of an empty text file

/// @brief The tiles of the kinds, with the names of the parts of the book between them: each
///        name has a row of its own, and only the tiles that are not greyed can be chosen
class KindList : public QListWidget {
public:
    /// @brief Constructor: tiles in rows, one of them chosen at a time
    explicit KindList(QWidget* parent);

    /// @brief The width of the name of a part of the book: the whole row of the tiles
    [[nodiscard]] int headingWidth() const;

    /// @brief After the tiles are laid out (when the list is shown, and at a new width), the
    ///        list starts at the top; when the chosen tile is not in view there, it starts at
    ///        the name of the part of the book of that tile, so that no name is cut in half
    ///        above the tiles.
    ///
    /// Qt lays the list out also while it draws it, and a scroll then breaks the drawing on
    /// macOS (Qt built with its checks stops the program): the list scrolls just after.
    void doItemsLayout() override;

protected:
    /// @brief Home and End go to the first and the last tile that can be chosen; the arrows
    ///        pass over the names of the parts and the greyed tiles
    QModelIndex moveCursor(CursorAction action, Qt::KeyboardModifiers modifiers) override;

    /// @brief A chosen tile stays chosen: Ctrl and a click do not unselect it
    [[nodiscard]] QItemSelectionModel::SelectionFlags
    selectionCommand(const QModelIndex& index, const QEvent* event) const override;

private:
    /// @brief The list at its start, as doItemsLayout() says
    void showStart();

    bool m_startPending = false;  ///< showStart() is to come
};

/// @brief Draws the names of the parts of the book as the palette of kinds does, in bold with
///        a line under them, and the tiles as an icon view does
class KindDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    /// @brief Draw a tile, or the name of a part of the book with its line
    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    /// @brief The size of a tile, or the row of the name of a part of the book
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override;

    /// @brief The height of the row of the name of a part of the book, with its line
    [[nodiscard]] static int headingHeight(const QFont& font);

private:
    /// @brief The font of the names of the parts of the book, for the list's font @p font
    [[nodiscard]] static QFont headingFont(QFont font);
};

}  // namespace kalahari::gui::dialogs::new_file

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_NEW_FILE_KIND_LIST_H
