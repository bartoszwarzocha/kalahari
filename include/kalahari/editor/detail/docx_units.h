// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file docx_units.h
/// @brief The units of WordprocessingML the reader and the writer of Word documents share (not
///        part of the editor's API)

#ifndef KALAHARI_EDITOR_DETAIL_DOCX_UNITS_H
#define KALAHARI_EDITOR_DETAIL_DOCX_UNITS_H

namespace kalahari::editor::docx {

/// @brief Twentieths of a point (twips) in a point: the lengths of WordprocessingML
inline constexpr double TWIPS_PER_POINT = 20.0;

/// @brief Half points in a point: the sizes of the fonts of WordprocessingML (w:sz)
inline constexpr double HALF_POINTS_PER_POINT = 2.0;

/// @brief The line spacing of a single line (w:line with w:lineRule="auto"): a multiple of
///        the line counts in 240ths of a line
inline constexpr double SINGLE_LINE = 240.0;

}  // namespace kalahari::editor::docx

#endif  // KALAHARI_EDITOR_DETAIL_DOCX_UNITS_H
