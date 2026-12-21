// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_export_coordinator_internal.h
/// @brief What the source files of BookExportCoordinator share (not part of its API): the
///        cover of an e-book

#ifndef KALAHARI_GUI_DETAIL_BOOK_EXPORT_COORDINATOR_INTERNAL_H
#define KALAHARI_GUI_DETAIL_BOOK_EXPORT_COORDINATOR_INTERNAL_H

namespace kalahari::core {
class ProjectManager;
struct ProjectBook;
struct ProjectElement;
}  // namespace kalahari::core

namespace kalahari::gui::book_export {

/// @brief The materials of the cover an e-book takes: the design of its front and its
///        description
struct CoverOfBook {
    const core::ProjectElement* design = nullptr;       ///< None: no design is chosen
    const core::ProjectElement* description = nullptr;  ///< None: no description is chosen
};

/// @brief The chosen materials of the cover of @p volume in the Workshop (and in its
///        libraries): the design of the front (else of the whole cover) with its picture, the
///        description of the back (else of a flap); of the volume of a series first, else of
///        the whole series
[[nodiscard]] CoverOfBook coverOfBook(const core::ProjectManager& projects,
                                      const core::ProjectBook& volume);

}  // namespace kalahari::gui::book_export

#endif  // KALAHARI_GUI_DETAIL_BOOK_EXPORT_COORDINATOR_INTERNAL_H
