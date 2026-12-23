// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writers_folder.h
/// @brief The writer's folder of the files of a book, for the tests of the whole program:
///        the windows of the export and of the import take it, as Browse... does

#ifndef KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H
#define KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H

#include <QString>
#include <QTemporaryDir>

class QWidget;

namespace kalahari::test {

/// @brief The writer's folder of the files of the book: each window of the export and of the
///        import takes it, or the file the last export wrote there, as Browse... does; the
///        books the imports make go to its folder of books
class WritersFolder {
public:
    WritersFolder();

    /// @brief The folder
    [[nodiscard]] QString path() const { return m_folder.path(); }

    /// @brief The file the last export wrote; empty before it
    [[nodiscard]] const QString& file() const { return m_file; }

    /// @brief Window @p window given the folder, or the file: ProgramTour::Preparing
    void prepare(QWidget& window);

private:
    QTemporaryDir m_folder;
    QString m_file;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H
