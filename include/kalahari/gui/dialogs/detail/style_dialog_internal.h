// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file style_dialog_internal.h
/// @brief What the source files of StyleDialog share (not part of its API): the room of its
///        pages, the sizes of the letters a style can have, its line spacings and alignments,
///        the numbers of its fields and the fonts it offers

#ifndef KALAHARI_GUI_DIALOGS_DETAIL_STYLE_DIALOG_INTERNAL_H
#define KALAHARI_GUI_DIALOGS_DETAIL_STYLE_DIALOG_INTERNAL_H

#include <QString>
#include <QStringList>
#include <Qt>

#include <array>
#include <cstddef>
#include <optional>

namespace kalahari::gui::dialogs::style_dialog {

/// @brief The room between the columns of a page, in pixels
inline constexpr int COLUMN_SPACING = 16;

/// @brief The room between the fields of a page, in pixels
inline constexpr int FIELD_SPACING = 6;

/// @brief The smallest size of the letters a style can have, in points (as in Format > Font)
inline constexpr double MIN_SIZE = 1.0;

/// @brief The largest size of the letters a style can have, in points (as in Format > Font)
inline constexpr double MAX_SIZE = 1638.0;

/// @brief The multiples of single, 1.5 lines and double line spacing
inline constexpr std::array<double, 3> LINE_MULTIPLES = {1.0, 1.5, 2.0};

/// @brief How far apart two numbers may be and still be the same to a hundredth
inline constexpr double SAME_NUMBER = 0.005;

/// @brief An alignment of a paragraph the window offers
struct Alignment {
    const char* name = nullptr;              ///< As a style has it
    Qt::AlignmentFlag flag = Qt::AlignLeft;  ///< As the text has it
    const char* iconId = nullptr;            ///< The icon of its button
};

/// @brief The alignments, in the order of their buttons and of their list
inline constexpr std::array<Alignment, 4> ALIGNMENTS = {
    {{.name = "left", .flag = Qt::AlignLeft, .iconId = "format.alignLeft"},
     {.name = "center", .flag = Qt::AlignHCenter, .iconId = "format.alignCenter"},
     {.name = "right", .flag = Qt::AlignRight, .iconId = "format.alignRight"},
     {.name = "justify", .flag = Qt::AlignJustify, .iconId = "format.justify"}}};

/// @brief The name of the alignment @p index of ALIGNMENTS, with the key that gives it
QString alignmentText(std::size_t index);

/// @brief Whether @p a and @p b are the same to a hundredth
bool sameNumber(double a, double b);

/// @brief A number of points as the fields show it: "12", "10,5"
QString pointsText(double points);

/// @brief A number of points read from a field; nothing for a size a style cannot have
std::optional<double> pointsOf(const QString& text);

/// @brief The row of the lists of line spacings for @p multiple: Multiple for another one
int lineSpacingRow(double multiple);

/// @brief The fonts of the system, without the private ones
QStringList systemFamilies();

}  // namespace kalahari::gui::dialogs::style_dialog

#endif  // KALAHARI_GUI_DIALOGS_DETAIL_STYLE_DIALOG_INTERNAL_H
