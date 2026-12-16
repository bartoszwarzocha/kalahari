// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_tree.h
/// @brief The tree of the Navigator (not part of the API of NavigatorPanel): the drag and drop
///        of its elements and materials, and the marks at the right of its rows

#ifndef KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_TREE_H
#define KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_TREE_H

#include "kalahari/core/book_project.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/paste_target.h"

#include <QBasicTimer>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QStyledItemDelegate>
#include <QTreeWidget>

#include <functional>
#include <optional>

class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QFontMetrics;
class QMimeData;
class QPaintEvent;
class QTimerEvent;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui {
struct IncomingMaterials;
}  // namespace kalahari::gui

namespace kalahari::gui::navigator {

/// @brief Draws at the right of the row the number of a node that has one (COUNT_ROLE), grey,
/// the note of a text in the plan (NOTE_ROLE), or the color of a card (COLOR_ROLE) as a dot,
/// and shortens the name to leave room for it
class CountDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override;
};

/// @brief Tree of the Navigator. An element is dragged to any place of the book its kind can
/// have (NavigatorPanel::dropPlaceOf()); the drop does not change the tree, it asks for the
/// move, and the tree shows the book as it is once it is loaded again. In a book without
/// sections the elements of the three sections are all under the book's item, each section
/// after the one before it.
///
/// Files and web addresses dragged from outside the program, and Paste of the clipboard, give
/// new materials (Requests::addMaterials); a dashed frame shows the node the drop links them
/// with, or the whole tree when it links them with none.
class NavigatorTree : public QTreeWidget, public PasteTarget {
public:
    /// What the tree asks of its panel
    struct Requests {
        /// After a drop: the dragged element, its new place and the id of the volume of a
        /// series it was dropped in (empty: its own book)
        std::function<void(const QString& elementId, const core::ElementPlace& place,
                           const QString& bookId)>
            move;
        /// After a drop: the dragged volume of a series and its new index among the volumes
        std::function<void(const QString& bookId, qsizetype index)> moveVolume;
        /// The materials dropped from outside the program or pasted, and the link of the node
        /// they were dropped or pasted on (empty: none)
        std::function<void(const IncomingMaterials& incoming, const QString& link)>
            addMaterials;
        /// Whether the book takes new materials now
        std::function<bool()> takesMaterials;
        /// Whether new materials are linked with the node @p item they are dropped on
        std::function<bool(const QTreeWidgetItem* item)> linksMaterials;
    };

    /// @param book The book the tree shows
    /// @param requests What the tree asks of its panel; each of them is given
    NavigatorTree(const core::ProjectManager& book, Requests requests, QWidget* parent);

    [[nodiscard]] bool canPasteHere() const override;
    void pasteHere() override;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    /// The dashed frame of a drop from outside the program
    void paintEvent(QPaintEvent* event) override;
    /// The dragged nodes also give their links, which the links of a material take
    /// (NavigatorPanel::LINKS_MIME_TYPE)
    [[nodiscard]] QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override;
    /// A collapsed group or section that the dragged element rests on opens, so that the
    /// element can go inside it. An open one stays open: the view's own autoExpandDelay
    /// would close it.
    void timerEvent(QTimerEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    /// Whether @p event brings files, web addresses or a picture from outside the program that
    /// the book takes now
    [[nodiscard]] bool takesFromOutside(const QDropEvent* event) const;

    /// Accept the drop from outside the program of @p event as a copy, with the frame of the
    /// node it links the materials with
    void showDrop(QDragMoveEvent* event);

    /// Hide the frame of a drop from outside the program
    void hideDrop();

    /// Ask for the materials dropped from outside the program with @p event
    void dropMaterials(QDropEvent* event);

    /// The link new materials get from node @p item; empty when it gives none
    [[nodiscard]] QString materialLinkOf(const QTreeWidgetItem* item) const;

    /// Where the line or the frame of the drop is; none beside the items
    [[nodiscard]] std::optional<NavigatorPanel::DropSpot> dropSpot() const;

    /// The new place of the dragged element when it is dropped at @p pos; none when it cannot
    /// go there or stays where it is
    [[nodiscard]] std::optional<core::ElementPlace> dropPlace(const QPoint& pos) const;

    /// The new index of the dragged volume of a series when it is dropped at @p pos; none when
    /// it is no volume or stays where it is
    [[nodiscard]] std::optional<qsizetype> volumeDrop(const QPoint& pos) const;

    const core::ProjectManager& m_book;  ///< The book the tree shows
    Requests m_requests;
    QBasicTimer m_openTimer;             ///< Opens the item under the dragged element
    QPoint m_openPos;                    ///< Where the dragged element is in the viewport
    bool m_outsideDrop = false;          ///< Files or addresses are dragged over the tree
    QPersistentModelIndex m_dropIndex;   ///< The node they would be linked with
};

}  // namespace kalahari::gui::navigator

#endif  // KALAHARI_GUI_PANELS_DETAIL_NAVIGATOR_TREE_H
