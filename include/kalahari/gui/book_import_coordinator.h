// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_import_coordinator.h
/// @brief File > Import > DOCX, Markdown, Plain Text and Scrivener Project: the window of the
///        import, with the choice of the files in it, and the texts added to the open book or
///        to a new one

#ifndef KALAHARI_GUI_BOOK_IMPORT_COORDINATOR_H
#define KALAHARI_GUI_BOOK_IMPORT_COORDINATOR_H

#include "kalahari/gui/book_import_plan.h"
#include "kalahari/gui/dialogs/import_book_dialog.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QWidget;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui {

class CommandRegistry;

/// @brief Imports Word documents, Markdown, plain text and projects of Scrivener into the book
///        of the window or into a new book
///
/// The commands work always: without an open book the import makes a new one; Other Formats
/// while a plugin imports a format of its own (core::IImporter). A command opens the window
/// of the import at once; its Add... chooses the files of the format. After the import the
/// Navigator shows the book as it is; a new book opens as a book of File > Open Book does,
/// when the window closes.
class BookImportCoordinator : public QObject {
    Q_OBJECT

   public:
    /// @brief What the coordinator does in the book window
    struct Window {
        std::function<void()> refresh;                    ///< Show the book again (the Navigator)
        std::function<void(const QString&)> showElement;  ///< Show an element in the Navigator
        std::function<void(const QString&)> openElement;  ///< Open a text in the editor
        std::function<void(const QString&)> openBook;     ///< Open a book (its .klh file)
    };

    /// @param book The book of the window
    /// @param commands The commands of the window
    /// @param window What the coordinator does in the book window
    /// @param parent The window over which the windows of the import open
    BookImportCoordinator(core::ProjectManager& book, CommandRegistry& commands, Window window,
                          QWidget* parent);

    BookImportCoordinator(const BookImportCoordinator&) = delete;
    BookImportCoordinator& operator=(const BookImportCoordinator&) = delete;

    /// @brief Give File > Import > DOCX, Markdown, Plain Text, Scrivener Project and Other
    ///        Formats their callbacks
    /// @note Call after the commands are registered
    void connectCommands();

    /// @brief Open the window of the import of @p format, without files: its Add... chooses them
    void importFormat(ImportFormat format);

    /// @brief File > Import > Other Formats: open the window of the import of the first format
    ///        of a plugin, without files; its list of the formats chooses another
    void importPluginFormat();

    /// @brief Open the window of the import of @p files of @p format; of ImportFormat::Plugin,
    ///        of the format @p plugin
    void importFiles(ImportFormat format, const QStringList& files,
                     const QString& plugin = QString());

    /// @brief What the window says about the book of the window
    dialogs::ImportBookDialog::Book dialogBook() const;

    /// @brief Add the texts of the checked @p rows to @p book as @p choice says (the open book
    ///        or its Other Files): the new styles, the images and the texts
    ///
    /// When a text cannot be added, what the import added before goes, and the book is as it
    /// was.
    static bool importInto(core::ProjectManager& book,
                           const dialogs::ImportBookDialog::Choice& choice,
                           const std::vector<ImportFile>& files, const std::vector<ImportRow>& rows,
                           const ImportKinds& kinds,
                           const dialogs::ArchiveDialog::Progress& progress,
                           dialogs::ImportBookDialog::Outcome* outcome, QString* problem,
                           QStringList* details);

    /// @brief Make the new book of @p choice and add the texts to it; the book is closed after
    ///        it, and the outcome names its .klh file
    static bool importIntoNewBook(const dialogs::ImportBookDialog::Choice& choice,
                                  const std::vector<ImportFile>& files,
                                  const std::vector<ImportRow>& rows, const ImportKinds& kinds,
                                  const dialogs::ArchiveDialog::Progress& progress,
                                  dialogs::ImportBookDialog::Outcome* outcome, QString* problem,
                                  QStringList* details);

   private:
    /// @brief Import the texts of the checked @p rows as @p choice says: into a new book, or
    ///        into the book of the window, which then shows them (ImportBookDialog::Importer)
    bool importChosen(const dialogs::ImportBookDialog::Choice& choice,
                      const std::vector<ImportFile>& files, const std::vector<ImportRow>& rows,
                      const ImportKinds& kinds, const dialogs::ArchiveDialog::Progress& progress,
                      dialogs::ImportBookDialog::Outcome* outcome, QString* problem,
                      QStringList* details);

    /// @brief Undo Import: what @p outcome added goes from the book of the window
    bool undoImport(const dialogs::ImportBookDialog::Outcome& outcome);

    /// @brief Show in Navigator: the first element that @p outcome added
    void showImported(const dialogs::ImportBookDialog::Outcome& outcome) const;

    /// @brief Open First Text: the first text that @p outcome added
    void openFirstImported(const dialogs::ImportBookDialog::Outcome& outcome) const;

    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;   ///< The commands of its window
    Window m_window;
    QWidget* m_parent;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_BOOK_IMPORT_COORDINATOR_H
