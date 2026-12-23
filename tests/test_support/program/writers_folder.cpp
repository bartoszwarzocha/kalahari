// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writers_folder.cpp
/// @brief The writer's folder of the files of a book

#include "kalahari_tests/program/writers_folder.h"

#include "kalahari_tests/program/book_window.h"

#include <kalahari/gui/dialogs/archive_dialogs.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/dialogs/import_book_dialog.h>

#include <catch2/catch_test_macros.hpp>

#include <QFileInfo>
#include <QWidget>

namespace kalahari::test {

using gui::dialogs::ExportArchiveDialog;
using gui::dialogs::ExportBookDialog;
using gui::dialogs::ImportArchiveDialog;
using gui::dialogs::ImportBookDialog;

WritersFolder::WritersFolder() {
    REQUIRE(m_folder.isValid());
}

bool WritersFolder::exported() const {
    return !m_file.isEmpty() && QFileInfo::exists(m_file);
}

QList<ShownWindow> WritersFolder::run(ProgramTour& tour, const BookWindow& book,
                                      const QString& step, const char* command,
                                      const ProgramTour::Preparing& choices) {
    return tour.run(step, [&book, command]() { book.run(command); },
                    [this, &choices](QWidget& window) {
                        if (choices) {
                            choices(window);
                        }
                        prepare(window);
                    });
}

void WritersFolder::prepare(QWidget& window) {
    const QString books = m_folder.filePath(QStringLiteral("books"));
    if (auto* exporting = qobject_cast<ExportBookDialog*>(&window)) {
        exporting->setFolder(m_folder.path());
        m_file = exporting->filePath();
    } else if (auto* importing = qobject_cast<ImportBookDialog*>(&window)) {
        importing->addFiles({m_file});
        importing->setTarget(ImportBookDialog::Target::NewBook);
        importing->setNewBookFolder(books);
    } else if (auto* archiving = qobject_cast<ExportArchiveDialog*>(&window)) {
        archiving->setFolder(m_folder.path());
        m_file = archiving->archivePath();
    } else if (auto* unpacking = qobject_cast<ImportArchiveDialog*>(&window)) {
        unpacking->setArchive(m_file);
        unpacking->setFolder(books);
    }
}

}  // namespace kalahari::test
