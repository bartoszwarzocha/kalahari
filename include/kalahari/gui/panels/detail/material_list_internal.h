// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_internal.h
/// @brief What the parts of the list of materials share (not part of the API of
///        MaterialListPanel): the sizes of its rows and tiles, the groups of the cover and Edit

#ifndef KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_INTERNAL_H
#define KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_INTERNAL_H

#include <QSize>

class QFont;

namespace kalahari::gui {
struct MaterialRow;
}  // namespace kalahari::gui

namespace kalahari::gui::material_list {

/// The width of a thumbnail in the table
constexpr int THUMBNAIL_WIDTH = 48;
/// The height of a thumbnail in the table
constexpr int THUMBNAIL_HEIGHT = 36;

/// The width of a tile
constexpr int TILE_WIDTH = 150;
/// The height of a tile
constexpr int TILE_HEIGHT = 150;
/// The height of the picture of a tile
constexpr int TILE_PICTURE_HEIGHT = 96;
/// The margins of a tile
constexpr int TILE_MARGIN = 6;
/// The room between the tiles
constexpr int TILE_SPACING = 8;

/// The side of the portrait of a card beside its name in the table
constexpr int CARD_ICON = 24;

/// @brief The size of the tile of a card in @p font: its portrait, its name, its kind and In
/// Short
[[nodiscard]] QSize cardTileSize(const QFont& font);

/// @brief Whether material @p row is under heading @p heading: in its group, or in its volume
/// of a series for the row that names the volume
[[nodiscard]] bool isUnder(const MaterialRow& row, const MaterialRow& heading);

/// @brief Whether Edit of @p row gives the keys to its text: the words of a quote, the text of
/// a material of the cover
[[nodiscard]] bool editsText(const MaterialRow& row);

}  // namespace kalahari::gui::material_list

#endif  // KALAHARI_GUI_PANELS_DETAIL_MATERIAL_LIST_INTERNAL_H
