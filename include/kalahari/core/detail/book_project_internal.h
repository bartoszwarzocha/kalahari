// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_project_internal.h
/// @brief What the source files of BookProject share (not part of its API): the parts of a
///        book and the fields of the plot of a scene, with their keys in the .klh file

#ifndef KALAHARI_CORE_DETAIL_BOOK_PROJECT_INTERNAL_H
#define KALAHARI_CORE_DETAIL_BOOK_PROJECT_INTERNAL_H

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>

#include <QList>
#include <QString>

#include <array>

namespace kalahari::core::klh {

/// @brief A part of a book: its key in the .klh file and the list of its elements
struct BookPart {
    BookPlace place;                                ///< The part
    const char* key;                                ///< Key in the .klh file
    QList<ProjectElement> ProjectBook::*elements;  ///< Elements of the part
};

/// @brief The parts of a book in reading order
using BookParts = std::array<BookPart, 3>;

/// @brief The front, main and back part of a book, in reading order
inline constexpr BookParts BOOK_PARTS{{
    {.place = BookPlace::Front, .key = "front", .elements = &ProjectBook::frontElements},
    {.place = BookPlace::Main, .key = "main", .elements = &ProjectBook::mainElements},
    {.place = BookPlace::Back, .key = "back", .elements = &ProjectBook::backElements},
}};

/// @brief A field of the plot of a scene: its key and where ScenePlot keeps it
struct SceneField {
    const char* key;             ///< Key in the .klh file and attribute of a scene break
    QString ScenePlot::*member;  ///< The field of ScenePlot
};

/// @brief The fields of the plot of a scene (ScenePlot::toAttributes()), in the order they are
/// written
inline constexpr std::array<SceneField, 7> SCENE_FIELDS{{
    {.key = "title", .member = &ScenePlot::title},
    {.key = "description", .member = &ScenePlot::description},
    {.key = "pov", .member = &ScenePlot::pov},
    {.key = "place", .member = &ScenePlot::place},
    {.key = "time", .member = &ScenePlot::time},
    {.key = "color", .member = &ScenePlot::color},
    {.key = "status", .member = &ScenePlot::status},
}};

}  // namespace kalahari::core::klh

#endif  // KALAHARI_CORE_DETAIL_BOOK_PROJECT_INTERNAL_H
