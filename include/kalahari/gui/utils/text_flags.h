// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file text_flags.h
/// @brief The flags of a text drawn in a rectangle: its alignment and how it is laid out

#ifndef KALAHARI_GUI_UTILS_TEXT_FLAGS_H
#define KALAHARI_GUI_UTILS_TEXT_FLAGS_H

#include <Qt>

#include <initializer_list>

namespace kalahari::gui::utils {

/// @brief The flags of QPainter::drawText() and QStyle::drawItemText(): @p alignment with
///        @p flags
///
/// Qt takes them together in one int; its flags are unsigned bits, put together here as such.
/// @param alignment Where the text goes in its rectangle
/// @param flags How it is laid out (one line, wrapped, its access key shown or hidden)
[[nodiscard]] int textFlags(Qt::Alignment alignment, std::initializer_list<Qt::TextFlag> flags);

} // namespace kalahari::gui::utils

#endif // KALAHARI_GUI_UTILS_TEXT_FLAGS_H
