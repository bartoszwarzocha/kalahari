// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file publishing_card_internal.h
/// @brief PublishingCardPanel: its pages, the role of the ids of the versions and the parts of
///        the cover; used only by the sources of the card

#ifndef KALAHARI_GUI_PANELS_DETAIL_PUBLISHING_CARD_INTERNAL_H
#define KALAHARI_GUI_PANELS_DETAIL_PUBLISHING_CARD_INTERNAL_H

#include <QString>
#include <Qt>

namespace kalahari::gui::publishing_card {

// The pages of the text
constexpr int EDITOR_PAGE = 0;   ///< The page of the text: the editor
constexpr int OUTSIDE_PAGE = 1;  ///< The page of the text: a text from elsewhere
constexpr int EMPTY_PAGE = 2;    ///< The page of the text: a part without versions

// The pages of the body
constexpr int VERSIONS_PAGE = 0;  ///< The page of the body: the versions with the text
constexpr int PREVIEW_PAGE = 1;   ///< The page of the body: the preview of the set

/// @brief The role of the versions with their ids
constexpr int ID_ROLE = Qt::UserRole;

/// @brief Whether @p part is a description or a tagline, which the cover has
[[nodiscard]] bool ofCover(const QString& part);

}  // namespace kalahari::gui::publishing_card

#endif  // KALAHARI_GUI_PANELS_DETAIL_PUBLISHING_CARD_INTERNAL_H
