// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file sealed_system.h
/// @brief The system around the program, sealed for the tests of the whole program: nothing
///        the program does reaches outside the test

#ifndef KALAHARI_TESTS_PROGRAM_SEALED_SYSTEM_H
#define KALAHARI_TESTS_PROGRAM_SEALED_SYSTEM_H

#include "kalahari_tests/gui/association_stand_in.h"
#include "kalahari_tests/own_file_dialogs.h"

#include <QStringList>

#include <memory>

namespace kalahari::test {

class AddressBook;
class WindowManager;

/// @brief The system around the program while it lives: what the program would give the
///        system is noted instead, in the order it came
///
/// Web pages, e-mails and folders do not open: their addresses are noted, also the files the
/// system would open and the folders its file manager would show. Files are chosen in Qt's
/// own windows, which a test answers on every system. The programs of the files are a
/// stand-in that has the window of the system's settings when the system has one, so the
/// windows look as on that system. A window that closes in front puts the window it was over
/// in front again, as the window manager of every system does.
class SealedSystem {
public:
    /// @brief The system sealed
    SealedSystem();
    /// @brief The real system back
    ~SealedSystem();
    SealedSystem(const SealedSystem&) = delete;
    SealedSystem& operator=(const SealedSystem&) = delete;
    SealedSystem(SealedSystem&&) = delete;
    SealedSystem& operator=(SealedSystem&&) = delete;

    /// @brief What the program gave the system: "browser: <address>", "address: <address>"
    ///        (an e-mail, a folder, a page opened without the browser of the program),
    ///        "file manager: <path>", "open: <path>", "settings of the system"
    [[nodiscard]] QStringList given() const;

private:
    OwnFileDialogs m_fileDialogs;
    AssociationStandInGuard m_associations;
    std::unique_ptr<AddressBook> m_addresses;
    std::unique_ptr<WindowManager> m_windows;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_SEALED_SYSTEM_H
