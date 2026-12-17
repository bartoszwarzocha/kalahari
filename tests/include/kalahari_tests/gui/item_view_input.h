// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file item_view_input.h
/// @brief The mouse on the rows of a list, as the writer uses it: a double click on a row, the
///        menu of a row, the colors painted on a row or an item

#ifndef KALAHARI_TESTS_GUI_ITEM_VIEW_INPUT_H
#define KALAHARI_TESTS_GUI_ITEM_VIEW_INPUT_H

#include <catch2/catch_test_macros.hpp>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QApplication>
#include <QColor>
#include <QContextMenuEvent>
#include <QEvent>
#include <QImage>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QRgb>
#include <QSet>
#include <QWidget>

namespace kalahari::test {

/// @brief The rectangle of row @p row of @p view in its viewport
inline QRect rowRect(const QAbstractItemView& view, int row) {
    const QRect rect = view.visualRect(view.model()->index(row, 0));
    REQUIRE(rect.isValid());
    return rect;
}

/// @brief A double click with the left button on the middle of row @p row of @p view
inline void doubleClickRow(QAbstractItemView& view, int row) {
    QWidget* viewport = view.viewport();
    const QPointF at = rowRect(view, row).center();
    const QPointF global = viewport->mapToGlobal(at);
    for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease,
                                    QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
        QMouseEvent event(type, at, global, Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(viewport, &event);
    }
}

/// @brief The menu of the mouse asked for on the middle of row @p row of @p view
inline void menuOnRow(QAbstractItemView& view, int row) {
    QWidget* viewport = view.viewport();
    const QPoint at = rowRect(view, row).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, at, viewport->mapToGlobal(at));
    QApplication::sendEvent(viewport, &event);
}

/// @brief The menu asked for from the keyboard on @p widget
inline void menuFromKeys(QWidget& widget) {
    QContextMenuEvent event(QContextMenuEvent::Keyboard, QPoint(), widget.mapToGlobal(QPoint()));
    QApplication::sendEvent(&widget, &event);
}

/// @brief The colors painted in item @p index of @p view, as its viewport shows it now
inline QSet<QRgb> colorsOfItem(QAbstractItemView& view, const QModelIndex& index) {
    const QImage painted = view.viewport()->grab().toImage();
    REQUIRE_FALSE(painted.isNull());
    const QRect item = view.visualRect(index);
    REQUIRE(item.isValid());
    const QRect rect = item.intersected(painted.rect());
    QSet<QRgb> colors;
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        for (int x = rect.left(); x <= rect.right(); ++x) {
            colors.insert(painted.pixel(x, y));
        }
    }
    return colors;
}

/// @brief The colors painted in row @p row of @p view, as its viewport shows it now
inline QSet<QRgb> colorsOfRow(QAbstractItemView& view, int row) {
    return colorsOfItem(view, view.model()->index(row, 0));
}

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_ITEM_VIEW_INPUT_H
