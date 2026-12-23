// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writers_folder.h
/// @brief The writer's folder of the files of a book, for the tests of the whole program:
///        the windows of the export and of the import take it, as Browse... does

#ifndef KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H
#define KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H

#include "kalahari_tests/program/program_tour.h"

#include <QList>
#include <QString>
#include <QTemporaryDir>

class QWidget;

namespace kalahari::test {

class BookWindow;

/// @brief The writer's folder of the files of the book: each window of the export and of the
///        import takes it, or the file the last export wrote there, as Browse... does; the
///        books the imports make go to its folder of books
class WritersFolder {
public:
    WritersFolder();

    /// @brief The folder
    [[nodiscard]] QString path() const { return m_folder.path(); }

    /// @brief The file of the last export; empty before it
    [[nodiscard]] const QString& file() const { return m_file; }

    /// @brief Whether the last export wrote its file
    [[nodiscard]] bool exported() const;

    /// @brief Window @p window given the folder, or the file: ProgramTour::Preparing
    void prepare(QWidget& window);

    /// @brief Command @p command of the export or the import run in @p book as its menu item
    ///        does, as the step @p step of @p tour: each window it shows first gets the
    ///        writer's choices of @p choices, then the folder or the file (prepare())
    /// @return The windows it showed
    QList<ShownWindow> run(ProgramTour& tour, const BookWindow& book, const QString& step,
                           const char* command, const ProgramTour::Preparing& choices = {});

private:
    QTemporaryDir m_folder;
    QString m_file;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WRITERS_FOLDER_H
