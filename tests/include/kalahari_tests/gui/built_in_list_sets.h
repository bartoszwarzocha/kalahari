// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file built_in_list_sets.h
/// @brief Only the program's own list sets for one test, and the settings of the sets as they
///        were again when it ends

#ifndef KALAHARI_TESTS_GUI_BUILT_IN_LIST_SETS_H
#define KALAHARI_TESTS_GUI_BUILT_IN_LIST_SETS_H

#include "kalahari/editor/text_lists.h"
#include "kalahari/gui/list_sets.h"
#include "kalahari_tests/changed_setting.h"

#include <QString>

namespace kalahari::test {

/// @brief For a test no sets of the writer's and the built-in defaults, 1. – a) – i. and
///        • – ◦ – ▪; when the test ends the settings of the sets are as they were
struct BuiltInListSets {
    BuiltInListSets() {
        gui::list_sets::setProgram({});
        gui::list_sets::setDefault(editor::ListKind::Numbered,
                                   QString::fromLatin1(gui::list_sets::NUMBERED_ID));
        gui::list_sets::setDefault(editor::ListKind::Bulleted,
                                   QString::fromLatin1(gui::list_sets::BULLETED_ID));
    }

    KeptSettings kept{{gui::list_sets::PROGRAM_SETS_KEY, gui::list_sets::NUMBERED_DEFAULT_KEY,
                       gui::list_sets::BULLETED_DEFAULT_KEY}};
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_BUILT_IN_LIST_SETS_H
