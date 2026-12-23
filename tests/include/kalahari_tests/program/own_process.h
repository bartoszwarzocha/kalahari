// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file own_process.h
/// @brief Each test of the whole program in a process of its own, as the writer starts the
///        program

#ifndef KALAHARI_TESTS_PROGRAM_OWN_PROCESS_H
#define KALAHARI_TESTS_PROGRAM_OWN_PROCESS_H

namespace kalahari::test {

/// @brief Whether the process is new for the test case that runs: it is the first test case
///        the process started
[[nodiscard]] bool processIsNew();

/// @brief Run the test case in a process of its own, unless this process is new for it
///
/// A test of the whole program checks the program as the writer starts it, in a new process:
/// some parts the program makes once in a run, as it starts, in the language of the program
/// (the templates of the New Book window, TemplateRegistry). CTest gives each test case a
/// process of its own (catch_discover_tests); in a run of several test cases in one process,
/// the test case runs again, alone, in a new process of the tests, and what it reports comes
/// back to this one: each failure as a failure, each warning as a warning. A test of the whole
/// program begins with it; Program requires a new process.
/// @return Whether the test case ran in a process of its own: the test then ends
[[nodiscard]] bool ranInOwnProcess();

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_OWN_PROCESS_H
