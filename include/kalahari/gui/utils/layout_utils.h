// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file layout_utils.h
/// @brief Layout utilities for Qt widgets: the room of the layouts and functions
///
/// Provides common layout manipulation utilities that handle edge cases
/// correctly, such as recursive clearing of nested layouts.

#ifndef KALAHARI_GUI_UTILS_LAYOUT_UTILS_H
#define KALAHARI_GUI_UTILS_LAYOUT_UTILS_H

#include <QMargins>

class QLayout;
class QSize;
class QWidget;

namespace kalahari::gui::utils {

/// @brief The small room of the layouts of the windows and the panels, in pixels: between the
/// controls of a group and around the content of a panel
constexpr int SMALL_SPACING = 6;
/// @brief The large room, in pixels: around a group and the content of a window, and between the
/// groups and the columns
constexpr int LARGE_SPACING = 11;

/// @brief Margins of the small room on every side
constexpr QMargins SMALL_MARGINS{SMALL_SPACING, SMALL_SPACING, SMALL_SPACING, SMALL_SPACING};
/// @brief Margins of the large room on every side
constexpr QMargins LARGE_MARGINS{LARGE_SPACING, LARGE_SPACING, LARGE_SPACING, LARGE_SPACING};

/// @brief Clear a layout and delete all its items, also those of the layouts inside it
///
/// Properly handles:
/// - Widgets (hidden at once and deleted via deleteLater())
/// - Nested layouts (cleared, then deleted)
/// - Spacer items
///
/// This function is safer than the common pattern of just checking
/// item->widget(), which misses nested layouts and causes memory leaks.
///
/// @param layout The layout to clear. If nullptr, does nothing.
///
/// Example usage:
/// @code
/// #include "kalahari/gui/utils/layout_utils.h"
///
/// void MyWidget::refreshContent() {
///     kalahari::gui::utils::clearLayout(m_contentLayout);
///     // Now add new widgets to the cleared layout
///     m_contentLayout->addWidget(new QLabel(tr("New content")));
/// }
/// @endcode
void clearLayout(QLayout* layout);

/// @brief Give a window its preferred size, or less where the screen is smaller
///
/// A window larger than the screen (e.g. 1366x768 at 150%) would hide its buttons;
/// it keeps a margin for the title bar and the taskbar instead.
///
/// @param window The window to resize
/// @param preferred The size the window has on a screen big enough for it
void resizeWithinScreen(QWidget* window, const QSize& preferred);

} // namespace kalahari::gui::utils

#endif // KALAHARI_GUI_UTILS_LAYOUT_UTILS_H
