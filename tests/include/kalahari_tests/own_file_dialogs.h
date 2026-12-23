// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file own_file_dialogs.h
/// @brief Qt's own windows that choose a file, not the ones of the system, until the test ends

#ifndef KALAHARI_TESTS_OWN_FILE_DIALOGS_H
#define KALAHARI_TESTS_OWN_FILE_DIALOGS_H

#include <QCoreApplication>

namespace kalahari::test {

/// @brief The program's own window that saves a file, not the one of the system, until the
/// test ends: a test can choose the file in it on every system
class OwnFileDialogs {
public:
    /// @brief Qt's own windows for files
    OwnFileDialogs()
        : m_saved(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs)) {
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    }
    /// @brief The windows for files as before
    ~OwnFileDialogs() { QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, m_saved); }
    OwnFileDialogs(const OwnFileDialogs&) = delete;
    OwnFileDialogs& operator=(const OwnFileDialogs&) = delete;
    OwnFileDialogs(OwnFileDialogs&&) = delete;
    OwnFileDialogs& operator=(OwnFileDialogs&&) = delete;

private:
    bool m_saved;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_OWN_FILE_DIALOGS_H
