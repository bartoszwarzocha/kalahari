// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file mind_map_view_internal.h
/// @brief MindMapView: what its sources share; used only by the sources of the map

#ifndef KALAHARI_MINDMAP_DETAIL_MIND_MAP_VIEW_INTERNAL_H
#define KALAHARI_MINDMAP_DETAIL_MIND_MAP_VIEW_INTERNAL_H

#include <QString>

namespace kalahari::mindmap::view {

/// @brief The order of the kinds of cards: a character, an item, a place, then the others. A
///        link saves the relation of the card first in it; a map arranged shows the cards in it
int kindRank(const QString& kind);

}  // namespace kalahari::mindmap::view

#endif  // KALAHARI_MINDMAP_DETAIL_MIND_MAP_VIEW_INTERNAL_H
