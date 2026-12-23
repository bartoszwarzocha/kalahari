// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file layout_utils.cpp
/// @brief Implementation of layout utility functions

#include "kalahari/gui/utils/layout_utils.h"

#include <QLayout>
#include <QLayoutItem>
#include <QList>
#include <QScreen>
#include <QSize>
#include <QWidget>

namespace kalahari::gui::utils {

void clearLayout(QLayout* layout) {
    if (layout == nullptr) {
        return;
    }

    // The layouts being emptied, the innermost last; a nested one goes once it is empty
    QList<QLayout*> emptying{layout};
    while (!emptying.isEmpty()) {
        QLayoutItem* item = emptying.constLast()->takeAt(0);
        if (item == nullptr) {
            QLayout* empty = emptying.takeLast();
            if (empty != layout) {
                delete empty;
            }
        } else if (QLayout* nested = item->layout()) {
            emptying.append(nested);
        } else {
            // A widget is hidden at once and deleted later: inside a modal dialog the deletion
            // waits until the dialog closes, and a visible widget taken out of its layout stays
            // drawn in the top-left corner. The item goes at once (spacers too)
            if (QWidget* widget = item->widget()) {
                widget->hide();
                widget->deleteLater();
            }
            delete item;
        }
    }
}

void resizeWithinScreen(QWidget* window, const QSize& preferred) {
    if (window == nullptr) {
        return;
    }
    constexpr double SCREEN_SHARE = 0.9;   ///< Room left for the title bar and the taskbar
    QSize size = preferred;
    if (const QScreen* screen = window->screen()) {
        size = size.boundedTo(screen->availableGeometry().size() * SCREEN_SHARE);
    }
    window->resize(size.expandedTo(window->minimumSize()));
}

} // namespace kalahari::gui::utils
