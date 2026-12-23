// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_checks.h
/// @brief The checks of the tests of the whole program on a window as it shows: whether the
///        writer can read it whole, on a small screen too, and use it from the keyboard and
///        with a screen reader

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_CHECKS_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_CHECKS_H

#include "kalahari_tests/program/findings.h"

#include <QList>
#include <QString>
#include <QStringList>

class QWidget;

namespace kalahari::test {

/// @brief The texts of @p window that do not show whole: a label, a check box or a button
///        smaller than its text, a label of several lines lower than its lines (check
///        "cut text")
[[nodiscard]] QList<Finding> cutTexts(const QWidget& window);

/// @brief The elements of @p window that do not show whole, as their parent is smaller,
///        outside the contents that scroll (check "cut off")
[[nodiscard]] QList<Finding> cutOffElements(const QWidget& window);

/// @brief The elements of @p window that show a text, an icon or a picture and lie over each
///        other, so that one hides a part of the other (check "covered")
[[nodiscard]] QList<Finding> coveredElements(const QWidget& window);

/// @brief @p window on the smallest screen it has to fit (smallScreen()): whether it can be
///        that small (check "small screen"), and the texts and elements it cuts or covers
///        then (checks "small screen: cut text", "small screen: cut off", "small screen:
///        covered"); the window is as before after it
[[nodiscard]] QList<Finding> smallScreenProblems(QWidget& window);

/// @brief The texts of @p window that the writer reads with difficulty: a contrast with their
///        background below 4.5:1, or 3:1 for a large text (WCAG 2.1, 1.4.3); a text that does
///        not work now (greyed out) does not count (check "contrast")
[[nodiscard]] QList<Finding> contrastProblems(QWidget& window);

/// @brief The access keys of @p window shown together that are the same, or that Alt does
///        not reach (not a Latin letter or a digit) (check "access keys")
[[nodiscard]] QList<Finding> accessKeyProblems(const QWidget& window);

/// @brief The fields, lists and buttons without a text of @p window that a screen reader has
///        no name for: no label of theirs, no name of their own (check "screen reader")
[[nodiscard]] QList<Finding> unnamedControls(const QWidget& window);

/// @brief The texts of @p window in English in the program in @p language: its title, the
///        texts and the tips of its elements, the tabs of its bars of tabs and the items of a
///        menu that are a text of the program in English (ProgramTranslation::isEnglish()),
///        but a piece of what the writer wrote, @p written, which shows as it is written
///        (check "in English")
[[nodiscard]] QList<Finding> englishTexts(const QWidget& window, const QString& language,
                                          const QStringList& written);

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_CHECKS_H
