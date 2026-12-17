// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_coordinator_open_errors.cpp
/// @brief DocumentCoordinator: why a book does not open, in plain words, and a book of an older
///        version converted

#include "kalahari/gui/document_coordinator.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"

#include <QChar>
#include <QDir>
#include <QFileInfo>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <optional>

namespace kalahari::gui {

void DocumentCoordinator::showOpenError(const QString& path, const QStringList& problems,
                                        core::OpenFailure failure) {
    const QFileInfo file(path);
    const QString nativePath = QDir::toNativeSeparators(file.absoluteFilePath());

    // A book of a newer version is not damaged: the writer needs a newer program
    if (failure == core::OpenFailure::Newer) {
        dialogs::MessageDialog::warning(
            m_mainWindow, tr("Book of a Newer Version"),
            tr("This book was saved in a newer version of Kalahari. Update the program to "
               "open it."),
            nativePath);
        return;
    }

    // A book of an older version can be converted to the format of this version
    if (failure == core::OpenFailure::Older) {
        offerConversion(path);
        return;
    }

    // Under Show Details: the file, then what is wrong, in the words of the log
    //: The first line of the details of a book that cannot be opened. In Polish: Plik: %1
    const QString details = (QStringList{tr("File: %1").arg(nativePath)} + problems).join(u'\n');

    // Another copy of the program has the book open (another build of it, which runs on its
    // own): the book can be closed there and tried again
    if (failure == core::OpenFailure::OpenElsewhere) {
        QStringList ignored;
        const std::optional<core::BookProject> project = core::BookProject::load(path, ignored);
        QString title = project && !project->books.isEmpty() ? project->books.first().title
                                                             : QString();
        if (title.isEmpty()) {
            title = file.completeBaseName();
        }
        //: The window of a book that another copy of the program has open. In Polish:
        //: Książka jest już otwarta
        dialogs::MessageDialog message(
            dialogs::MessageDialog::Kind::Information, tr("Book Already Open"),
            //: %1: the title of the book. In Polish: Książka „%1” jest już otwarta w innym
            //: oknie programu Kalahari. Zamknij ją tam i kliknij „Spróbuj ponownie”.
            tr("The book \"%1\" is already open in another window of Kalahari. Close it there "
               "and click Try Again.")
                .arg(title),
            m_mainWindow);
        message.setDetails(details);
        //: In Polish: &Spróbuj ponownie
        message.setQuestionButtons(tr("&Try Again"), tr("Close"));
        message.exec();
        if (message.answer() == dialogs::MessageDialog::Answer::Accept) {
            // The same way as from the recent books: the open book is asked about again
            QTimer::singleShot(0, this, [this, path]() { onOpenRecentFile(path); });
        }
        return;
    }

    QString title;
    QString text;
    switch (failure) {
        case core::OpenFailure::Missing:
            //: In Polish: Nie znaleziono książki
            title = tr("Book Not Found");
            //: %1: the name of the book file, %2: its folder. In Polish: W folderze „%2” nie
            //: ma pliku książki „%1”. Plik mógł zostać przeniesiony, usunięty albo mieć
            //: zmienioną nazwę.
            text = tr("There is no book file \"%1\" in the folder \"%2\". The file may have "
                      "been moved, deleted or renamed.")
                       .arg(file.fileName(), QDir::toNativeSeparators(file.absolutePath()));
            break;
        case core::OpenFailure::NotBook:
            //: In Polish: To nie jest książka
            title = tr("Not a Book");
            //: %1: the name of the file. In Polish: „%1” nie jest książką programu Kalahari.
            //: Plik książki ma rozszerzenie .klh.
            text = tr("\"%1\" is not a Kalahari book. A book file has the extension .klh.")
                       .arg(file.fileName());
            break;
        case core::OpenFailure::Database:
            //: In Polish: Nie można otworzyć książki
            title = tr("Book Cannot Be Opened");
            //: In Polish: Nie można otworzyć bazy danych książki: plik project.db w jej
            //: folderze może być uszkodzony albo używany przez inny program.
            text = tr("The database of the book cannot be opened: the file project.db in its "
                      "folder may be damaged or used by another program.");
            break;
        case core::OpenFailure::CloseFailed:
            title = tr("Book Cannot Be Opened");
            //: In Polish: Nie można zamknąć otwartej książki, więc nie otwarto drugiej.
            //: Szczegóły są w dzienniku programu.
            text = tr("The open book cannot be closed, so the other one was not opened. The "
                      "program's log has the details.");
            break;
        default:
            //: In Polish: Nie można odczytać książki
            title = tr("Book Cannot Be Read");
            //: %1: the name of the book file. In Polish: Plik książki „%1” jest uszkodzony
            //: albo niepełny, więc program nie może go odczytać. Co jest w nim nie tak, pokazuje
            //: przycisk „Pokaż szczegóły”.
            text = tr("The book file \"%1\" is damaged or incomplete, so the program cannot "
                      "read it. Show Details says what is wrong in it.")
                       .arg(file.fileName());
            break;
    }
    dialogs::MessageDialog::error(m_mainWindow, title, text, details);
}

void DocumentCoordinator::offerConversion(const QString& path) {
    const QString nativePath = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    const QString fileLine = tr("File: %1").arg(nativePath);

    //: The question about a book of the first format. In Polish: Przenieść książkę do nowego
    //: formatu?
    const QString heading = tr("Convert the book to the new format?");
    dialogs::MessageDialog question(
        dialogs::MessageDialog::Kind::Question, heading,
        //: In Polish: Program przeniesie tytuł, autora, części i rozdziały z tekstami,
        //: notatkami i statusami. Niczego nie usunie, a stary plik książki zostawi obok jako
        //: kopię.
        tr("The program will convert the title, the author, the parts and the chapters with "
           "their texts, notes and statuses. It will delete nothing, and it will leave the old "
           "file of the book beside it as a copy."),
        m_mainWindow);
    //: In Polish: Tę książkę zapisała starsza wersja programu Kalahari.
    question.setHeading(heading, tr("This book was saved by an older version of Kalahari."));
    //: In Polish: Książka starszej wersji
    question.setWindowTitle(tr("Book of an Older Version"));
    question.setDetails(fileLine);
    //: In Polish: &Przenieś
    question.setQuestionButtons(tr("&Convert"));
    question.exec();
    if (question.answer() != dialogs::MessageDialog::Answer::Accept) {
        return;
    }

    QString copyPath;
    QStringList otherFiles;
    QStringList problems;
    if (!core::ProjectManager::convertOlderBook(path, &copyPath, &otherFiles, &problems)) {
        dialogs::MessageDialog::error(
            //: In Polish: Nie przeniesiono książki
            m_mainWindow, tr("Book Not Converted"),
            //: In Polish: Nie można przenieść tej książki do nowego formatu, więc nic w niej nie
            //: zmieniono. Przyczynę pokazuje przycisk „Pokaż szczegóły”.
            tr("This book cannot be converted to the new format, so nothing in it was changed. "
               "Show Details gives the reason."),
            (QStringList{fileLine} + problems).join(u'\n'));
        return;
    }

    //: %1: the path of the copy, on a line of its own. In Polish: Książka jest teraz w nowym
    //: formacie. Jej stary plik pozostał obok jako kopia:
    //: %1
    QString text = tr("The book is now in the new format. Its old file stays beside it as a "
                      "copy:\n%1")
                       .arg(QDir::toNativeSeparators(copyPath));
    if (!otherFiles.isEmpty()) {
        //: %1: the titles of the elements, one per line. In Polish: Te elementy nie pasują do
        //: nowego formatu powieści, więc są w grupie „Inne pliki”:
        //: %1
        text += QStringLiteral("\n\n") +
                tr("These elements do not fit the new format of a novel, so they are in the "
                   "group Other Files:\n%1")
                    .arg(otherFiles.join(QLatin1Char('\n')));
    }
    //: In Polish: Książka w nowym formacie
    dialogs::MessageDialog::information(m_mainWindow, tr("Book in the New Format"), text);

    // The same way as from the recent books: the open book is asked about
    QTimer::singleShot(0, this, [this, path]() { onOpenRecentFile(path); });
}

} // namespace kalahari::gui
