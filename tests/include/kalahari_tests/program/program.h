// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program.h
/// @brief The program as the writer starts it (src/main.cpp), for the tests of the whole program

#ifndef KALAHARI_TESTS_PROGRAM_PROGRAM_H
#define KALAHARI_TESTS_PROGRAM_PROGRAM_H

#include "kalahari_tests/mindmap/registered_mind_maps.h"
#include "kalahari_tests/timeline/registered_timelines.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

namespace kalahari::test {

/// @brief What src/main.cpp gives the application before its first window, until the test
///        ends: the program's style (KalahariStyle), the keys of Windows in the fields, the wheel
///        that changes only the field with the focus, the editor for screen readers, the icons,
///        the types of books, and the modules of the mind maps and the timelines
///
/// Tab goes to every control, as with the keyboard navigation of macOS on: the writer works
/// from the keyboard. The plugins (Python) are left out: the tests of the plugins start them.
/// The cursor of the texts does not blink, so that a window looks the same at any moment. It
/// starts only in a new process, as the program does (ranInOwnProcess()).
class Program {
public:
    /// @brief Give the application what src/main.cpp gives it
    Program();
    /// @brief The style, the cursor and the event filters as before
    ~Program();
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    Program(Program&&) = delete;
    Program& operator=(Program&&) = delete;

private:
    QString m_style;                    ///< The style of the application before, back at the end
    int m_cursorFlashTime;              ///< The blinking of the cursor before, back at the end
    QList<QPointer<QObject>> m_filters; ///< The filters of the keys and the wheel of the program
    RegisteredMindMaps m_mindMaps;
    RegisteredTimelines m_timelines;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_PROGRAM_H
