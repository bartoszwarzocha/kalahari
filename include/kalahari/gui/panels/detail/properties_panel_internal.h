// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file properties_panel_internal.h
/// @brief What the source files of PropertiesPanel share (not part of its API): the frame of
///        its pages and of their groups, and how the pages write numbers and give the keys

#ifndef KALAHARI_GUI_PANELS_DETAIL_PROPERTIES_PANEL_INTERNAL_H
#define KALAHARI_GUI_PANELS_DETAIL_PROPERTIES_PANEL_INTERNAL_H

#include "kalahari/gui/utils/layout_utils.h"

#include <QString>

class QLabel;
class QVBoxLayout;
class QWidget;

namespace kalahari::gui::properties {

/// @brief The margins of a page and of its groups, and the room between the groups (pixels)
constexpr int PAGE_MARGIN = utils::LARGE_SPACING;
/// @brief The room between the rows of a group (pixels)
constexpr int GROUP_SPACING = utils::SMALL_SPACING;

/// @brief A page of the panel that scrolls when it is longer than the panel
struct ScrollPage {
    QWidget* page = nullptr;       ///< The page, for the stack of the panel
    QWidget* content = nullptr;    ///< What scrolls: the parent of the groups
    QVBoxLayout* layout = nullptr;  ///< The groups, one below the other, with the margins
};

/// @brief A new page that scrolls, with no groups yet
[[nodiscard]] ScrollPage scrollPage();

/// @brief A new layout @p Layout (QFormLayout, QVBoxLayout) of @p group, with the margins and
/// the room between the rows of the groups of the pages
template <class Layout>
Layout* groupLayout(QWidget* group) {
    auto* layout = new Layout(group);
    layout->setSpacing(GROUP_SPACING);
    layout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    return layout;
}

/// @brief A new title of a page in bold over its groups: the name of a section, of a part, or
/// "Document Statistics"
[[nodiscard]] QLabel* pageTitle(QWidget* parent);

/// @brief @p number as the system writes numbers: 12 345 in Polish, 12,345 in English, as the
///        status bar and the counts of the editor write them
[[nodiscard]] QString numberText(int number);

/// @brief Give the keys to @p widget, scrolled to it in its page
void focusInPage(QWidget* widget);

}  // namespace kalahari::gui::properties

#endif  // KALAHARI_GUI_PANELS_DETAIL_PROPERTIES_PANEL_INTERNAL_H
