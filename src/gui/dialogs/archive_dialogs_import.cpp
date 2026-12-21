// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file archive_dialogs_import.cpp
/// @brief Import Project Archive: the archive, what the book in it has, the folder of the
/// book, and the import

#include "kalahari/gui/dialogs/archive_dialogs.h"

#include "kalahari/core/archive_problem.h"
#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/element_tree.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/fitting_scroll_area.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>

#include <algorithm>
#include <memory>
#include <utility>

namespace kalahari::gui::dialogs {

// =============================================================================
// ImportArchiveDialog
// =============================================================================

ImportArchiveDialog::ImportArchiveDialog(const core::BookTypeRegistry& registry,
                                         const QString& folder, Importer importer,
                                         QWidget* parent)
    : ArchiveDialog(parent)
    , m_registry(&registry)
    , m_importer(std::move(importer))
{
    //: The title of the window. In Polish: Importuj archiwum projektu
    setHeading(tr("Import Project Archive"),
               //: In Polish: Książka z archiwum trafi do nowego folderu i otworzy się
               //: w programie.
               tr("The book from the archive goes to a new folder and opens in the program."));
    setHeadingIcon(QStringLiteral("file.import.archive"));

    // The archive and its book
    QGridLayout* archive = addGroup(tr("Archive"));
    QPushButton* browseArchiveButton = nullptr;
    //: In Polish: Plik:
    addRow(archive, tr("File:"), newPathField(&m_archiveField, &browseArchiveButton));
    //: In the empty field of the archive. In Polish: Wybierz archiwum przyciskiem Przeglądaj...
    m_archiveField->setPlaceholderText(tr("Choose the archive with Browse..."));
    browseArchiveButton->setToolTip(tr("Choose the archive in the system window"));
    m_archiveNote = addNote(archive);
    const auto addBookRow = [this, archive](const QString& label, QLabel** value) {
        *value = newValue(this);
        QLabel* rowLabel = addRow(archive, label, *value);
        m_bookRows.emplaceBack(rowLabel, *value);
        setRowVisible(*value, false);
        return rowLabel;
    };
    //: A row of the book of the archive. In Polish: Tytuł:
    addBookRow(tr("Title:"), &m_titleValue);
    //: In Polish: Autor:
    addBookRow(tr("Author:"), &m_authorValue);
    //: In Polish: Typ:
    addBookRow(tr("Type:"), &m_typeValue);
    //: The elements of the book: "8 elements: 5 chapters, a prologue...". In Polish:
    //: Zawartość:
    addBookRow(tr("Contents:"), &m_contentsValue);
    //: The elements of the Workshop of the book. In Polish: Warsztat:
    m_workshopLabel = addBookRow(tr("Workshop:"), &m_workshopValue);
    //: The backups of the database in the archive. In Polish: Kopie zapasowe:
    addBookRow(tr("Backups:"), &m_backupsValue);
    connect(browseArchiveButton, &QPushButton::clicked, this,
            &ImportArchiveDialog::browseArchive);

    // The folder in which the folder of the book is made
    //: A group of the window: where the imported book goes. In Polish: Miejsce
    QGridLayout* place = addGroup(tr("Place"));
    QPushButton* browseFolderButton = nullptr;
    addRow(place, tr("Folder:"), newPathField(&m_folderField, &browseFolderButton));
    browseFolderButton->setToolTip(tr("Choose the folder in the system window"));
    m_folderNote = addNote(place);
    connect(browseFolderButton, &QPushButton::clicked, this, &ImportArchiveDialog::browseFolder);
    fieldsLayout()->addStretch();

    //: In Polish: Postęp importu pokaże się tutaj. Gdy coś się nie uda, opis błędu zostanie
    //: w tym oknie i skopiujesz go przyciskiem „Kopiuj”.
    setHint(tr("The progress of the import will show here. When something goes wrong, the "
               "description of the error stays in this window, and Copy puts it on the "
               "clipboard."));

    //: The button that imports the archive. In Polish: Importuj
    setAcceptText(tr("Import"));
    setFolder(folder);
    browseArchiveButton->setFocus();
}

void ImportArchiveDialog::setOpeningQuestion(OpeningQuestion question)
{
    m_openingQuestion = std::move(question);
}

void ImportArchiveDialog::setArchive(const QString& path)
{
    m_archive = path;
    showPath(m_archiveField, path);
    m_archiveProblem = core::ArchiveProblem();
    m_project.reset();
    m_backups = 0;
    if (!path.isEmpty()) {
        m_project = core::ProjectManager::readArchive(path, &m_archiveProblem, &m_backups);
    }

    // The type and the kinds that the program does not have are named after the archive's
    // cards of their packages, as the book will show them after the import
    m_cards.clear();
    m_cardsFolder.reset();
    if (m_project && !m_project->missingPackages(*m_registry).isEmpty()) {
        m_cardsFolder = std::make_unique<QTemporaryDir>();
        if (m_cardsFolder->isValid() &&
            core::ProjectManager::unpackArchiveCards(path, m_cardsFolder->path())) {
            m_cards = core::PackageCards::readAll(m_cardsFolder->path(), *m_project);
        }
    }
    dropFailure();
    showBook();
    updateFields();
}

void ImportArchiveDialog::setFolder(const QString& folder)
{
    m_folder = ProgramFolders::cleanPath(folder);
    showPath(m_folderField, m_folder);
    dropFailure();
    updateFields();
}

QString ImportArchiveDialog::bookFolder() const
{
    return QDir(m_folder).filePath(core::ProjectManager::archiveProjectName(m_archive));
}

QString ImportArchiveDialog::bookText() const
{
    QStringList lines;
    for (const auto& [label, value] : m_bookRows) {
        if (value->isVisibleTo(this)) {
            lines << label->text() + QLatin1Char(' ') + value->text();
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QString ImportArchiveDialog::contentsOf(const core::BookTypeRegistry& registry,
                                        const QList<const core::ProjectElement*>& elements,
                                        const QHash<QString, core::PackageCard>& cards)
{
    if (elements.isEmpty()) {
        //: The contents of a book without elements. In Polish: brak elementów
        return tr("no elements");
    }

    // The kinds with their numbers of elements, the kinds of more elements first
    struct KindCount {
        const core::ProjectElement* first;
        int count;
    };
    QList<KindCount> kinds;
    for (const core::ProjectElement* element : elements) {
        const auto found = std::ranges::find_if(kinds, [&registry, element](const KindCount& kind) {
            return sameKind(registry, *kind.first, *element);
        });
        if (found != kinds.end()) {
            ++found->count;
        } else {
            kinds.append({.first = element, .count = 1});
        }
    }
    std::ranges::stable_sort(kinds, [](const KindCount& a, const KindCount& b) {
        return a.count > b.count;
    });

    const auto counted = [&registry, &cards](const KindCount& kind, bool alone) {
        const auto card = cards.constFind(kind.first->kind.packageId);
        const QHash<QString, core::KindWords> nouns{
            {QStringLiteral("kind"),
             wordsOf(registry, *kind.first, card != cards.cend() ? &*card : nullptr)}};
        if (kind.count > 1) {
            //: How many elements of a kind: "5 chapters". In Polish: %n {kind} |
            //: %n {kind:plural} | %n {kind:genitivePlural}
            return core::fillWords(tr("%n {kind:plural}", nullptr, kind.count), nouns);
        }
        if (alone) {
            //: The one element of a book: "1 chapter". In Polish: 1 {kind}
            return core::fillWords(tr("1 {kind}"), nouns);
        }
        //: One element among the elements of other kinds: "a prologue". In Polish: {kind}
        return core::fillWords(tr("{kind:indefinite}"), nouns);
    };
    if (kinds.size() == 1) {
        return counted(kinds.first(), true);
    }
    QStringList parts;
    for (const KindCount& kind : std::as_const(kinds)) {
        parts << counted(kind, false);
    }
    //: %1: the elements of each kind, "5 chapters, a prologue and an epilogue". In Polish:
    //: %n element: %1 | %n elementy: %1 | %n elementów: %1
    return tr("%n elements: %1", nullptr, static_cast<int>(elements.size()))
        .arg(QLocale(programLanguage()).createSeparatedList(parts));
}

void ImportArchiveDialog::run()
{
    if (!m_project) {
        return;
    }

    // The question about the open book comes before the work; Cancel returns to the window
    bool open = true;
    if (m_openingQuestion) {
        switch (m_openingQuestion(bookTitle())) {
            case Opening::Open:
                break;
            case Opening::DontOpen:
                open = false;
                break;
            case Opening::Cancel:
                return;
        }
    }

    startWork();
    const QString folder = bookFolder();
    core::ArchiveProblem problem;
    if (m_importer(m_archive, m_folder, open, progress(), &problem)) {
        const QString shown = QDir::toNativeSeparators(folder);
        QString text;
        if (open) {
            //: %1: the title of the book; %2: its folder. In Polish: Zaimportowano „%1” do
            //: folderu %2. Książka jest już otwarta.
            text = tr("Imported \"%1\" to the folder %2. The book is open.");
        } else {
            //: %1: the title of the book; %2: its folder. In Polish: Zaimportowano „%1” do
            //: folderu %2. Książkę znajdziesz na Pulpicie programu i w menu Plik > Ostatnie
            //: książki.
            text = tr("Imported \"%1\" to the folder %2. The book is on the Dashboard and in "
                      "File > Recent Books.");
        }
        finishWork(text.arg(bookTitle(), shown), folder);
    } else {
        //: In Polish: Nie udało się zaimportować archiwum.
        failWork(tr("The archive could not be imported."), reasonOf(problem), problem.lines);
        updateFields();
    }
}

void ImportArchiveDialog::browseArchive()
{
    const QString start =
        m_archive.isEmpty()
            ? ProgramFolders::windowFolder(ProgramFolders::Operation::ImportArchive)
            : QFileInfo(m_archive).absolutePath();
    //: The title of the system window that chooses the archive. In Polish: Wybierz archiwum
    const QString chosen = QFileDialog::getOpenFileName(this, tr("Choose the Archive"), start,
                                                        tr("Kalahari Archive (*.klh.zip)"));
    if (chosen.isEmpty()) {
        return;
    }
    ProgramFolders::remember(ProgramFolders::Operation::ImportArchive,
                             QFileInfo(chosen).absolutePath());
    setArchive(chosen);
}

void ImportArchiveDialog::browseFolder()
{
    // A folder that does not exist yet opens the window in the nearest one that does
    QString start = ProgramFolders::existingFolderAt(m_folder);
    if (start.isEmpty()) {
        start = ProgramFolders::documentsFolder();
    }
    //: The title of the system window that chooses where the imported book goes. In Polish:
    //: Miejsce książki
    const QString chosen = QFileDialog::getExistingDirectory(
        this, tr("Place of the Book"), start,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!chosen.isEmpty()) {
        setFolder(chosen);
    }
}

void ImportArchiveDialog::updateFields()
{
    // The archive: why its book cannot be read, with Copy for how
    if (!m_archive.isEmpty() && !m_project) {
        QString text = reasonOf(m_archiveProblem);
        if (text.isEmpty()) {
            // A cause the window does not name is in the details
            //: Under an archive whose book cannot be read. In Polish: Kalahari nie może
            //: odczytać książki z tego archiwum.
            text = tr("Kalahari cannot read the book of this archive.");
            if (!m_archiveProblem.lines.isEmpty()) {
                text += QLatin1Char(' ') + copyHint();
            }
        }
        showNote(m_archiveNote, text, QStringLiteral("common.warning"));
        setFieldProblem(text, m_archiveProblem.lines);
    } else {
        showNote(m_archiveNote, QString());
        setFieldProblem(QString(), {});
    }

    // The folder: where the book of the archive goes, or why it cannot go there
    bool folderUsable = true;
    const QString problem = ProgramFolders::problemOf(m_folder);
    if (!problem.isEmpty()) {
        folderUsable = false;
        showNote(m_folderNote, problem, QStringLiteral("common.warning"));
    } else if (m_project) {
        const QString name = core::ProjectManager::archiveProjectName(m_archive);
        if (QFileInfo::exists(bookFolder())) {
            folderUsable = false;
            //: %1: the name of the folder of the book. In Polish: W tym miejscu jest już
            //: folder „%1”. Wybierz dla książki inne miejsce.
            showNote(m_folderNote,
                     tr("The folder \"%1\" is already here. Choose another place for the book.")
                         .arg(name),
                     QStringLiteral("common.warning"));
        } else {
            //: %1: the name of the folder of the book. In Polish: Książka powstanie w folderze
            //: „%1”.
            showNote(m_folderNote, tr("The book goes to the folder \"%1\".").arg(name));
        }
    } else {
        showNote(m_folderNote, QString());
    }

    acceptButton()->setEnabled(m_project.has_value() && folderUsable);
}

void ImportArchiveDialog::showBook()
{
    const core::ProjectBook* book =
        m_project && !m_project->books.isEmpty() ? &m_project->books.first() : nullptr;
    setRowVisible(m_titleValue, m_project.has_value());
    setRowVisible(m_typeValue, m_project.has_value());
    setRowVisible(m_contentsValue, m_project.has_value());
    if (!m_project) {
        setRowVisible(m_authorValue, false);
        setRowVisible(m_workshopValue, false);
        setRowVisible(m_backupsValue, false);
        return;
    }
    const core::BookProject& project = *m_project;

    m_titleValue->setText(bookTitle());
    const QString author = book != nullptr ? book->author.trimmed() : QString();
    m_authorValue->setText(author);
    setRowVisible(m_authorValue, !author.isEmpty());
    // A type the program does not have is greyed out: the book opens read-only
    const bool typeMissing =
        project.type && m_registry->package(project.type->id) == nullptr;
    const auto typeCard = project.type ? m_cards.constFind(project.type->id) : m_cards.cend();
    m_typeValue->setText(typeNameOf(*m_registry, project,
                                    typeCard != m_cards.cend() ? &*typeCard : nullptr));
    m_typeValue->setEnabled(!typeMissing);

    // The elements of the book: the main part first, as it holds the most of them
    QList<const core::ProjectElement*> elements;
    if (book != nullptr) {
        elements << core::allElementsIn(book->mainElements)
                 << core::allElementsIn(book->frontElements)
                 << core::allElementsIn(book->backElements);
    }
    m_contentsValue->setText(contentsOf(*m_registry, elements, m_cards));

    // The Workshop, when it has elements, by the name of its node
    const QList<const core::ProjectElement*> workshop =
        core::allElementsIn(std::as_const(project.workshop.elements));
    m_workshopLabel->setText(project.workshop.name.isEmpty()
                                 ? tr("Workshop:")
                                 : project.workshop.name + QLatin1Char(':'));
    m_workshopValue->setText(contentsOf(*m_registry, workshop, m_cards));
    setRowVisible(m_workshopValue, !workshop.isEmpty());

    // The backups of the database, which go where Kalahari keeps the backups of books
    if (m_backups == 1) {
        //: The one backup of the database in the archive. In Polish: 1 kopia bazy
        m_backupsValue->setText(tr("1 database backup"));
    } else {
        //: How many backups of the database the archive has. In Polish: %n kopia bazy |
        //: %n kopie bazy | %n kopii bazy
        m_backupsValue->setText(tr("%n database backups", nullptr, m_backups));
    }
    m_backupsValue->setToolTip(
        //: In Polish: Po imporcie kopie trafią tam, gdzie program trzyma kopie zapasowe
        //: (Ustawienia > Pliki > Foldery).
        tr("After the import the backups are where Kalahari keeps backups (Settings > Files > "
           "Folders)."));
    setRowVisible(m_backupsValue, m_backups > 0);
}

QString ImportArchiveDialog::reasonOf(const core::ArchiveProblem& problem) const
{
    using Kind = core::ArchiveProblem::Kind;
    switch (problem.kind) {
        case Kind::None:
            return {};
        case Kind::NotFound:
            //: Under an archive, or why it could not be imported. In Polish: Ten plik już nie
            //: istnieje.
            return tr("This file no longer exists.");
        case Kind::CannotRead:
            //: In Polish: Kalahari nie może odczytać tego pliku. Sprawdź, czy masz do niego
            //: dostęp.
            return tr("Kalahari cannot read this file. Check that you have access to it.");
        case Kind::NotArchive:
            //: In Polish: Ten plik nie jest archiwum ZIP albo jest uszkodzony.
            return tr("This file is not a ZIP archive, or it is damaged.");
        case Kind::Damaged:
            //: In Polish: To archiwum jest uszkodzone.
            return tr("This archive is damaged.");
        case Kind::Unsupported:
            //: In Polish: To archiwum jest zaszyfrowane albo spakowane w sposób, którego
            //: Kalahari nie obsługuje.
            return tr("This archive is encrypted or packed in a way that Kalahari does not "
                      "support.");
        case Kind::NoBook:
            //: In Polish: W tym archiwum nie ma książki programu Kalahari.
            return tr("This archive has no Kalahari book.");
        case Kind::DamagedBook:
            //: In Polish: Plik książki w tym archiwum jest uszkodzony.
            return tr("The book file in this archive is damaged.");
        case Kind::NewerBook:
            // Not a damaged archive: the writer needs a newer program
            //: Under an archive with a book of a newer version of the program. In Polish: Tę
            //: książkę zapisano w nowszej wersji programu Kalahari. Zaktualizuj program, aby
            //: ją zaimportować.
            return tr("This book was saved in a newer version of Kalahari. Update the program "
                      "to import it.");
        case Kind::FolderExists:
            //: %1: the name of the folder of the book. In Polish: W tym miejscu jest już
            //: folder „%1”. Wybierz dla książki inne miejsce.
            return tr("The folder \"%1\" is already here. Choose another place for the book.")
                .arg(core::ProjectManager::archiveProjectName(m_archive));
        case Kind::CannotWrite:
            //: %1: the folder in which the folder of the book is made. In Polish: Kalahari nie
            //: może zapisywać plików w folderze %1. Wybierz dla książki inne miejsce.
            return tr("Kalahari cannot save files in the folder %1. Choose another place for "
                      "the book.")
                .arg(QDir::toNativeSeparators(m_folder));
        case Kind::DiskFull:
            //: In Polish: Na dysku zabrakło miejsca. Zwolnij miejsce albo wybierz dla książki
            //: inne miejsce.
            return tr("There is no room left on the disk. Free some space or choose another "
                      "place for the book.");
        case Kind::NotOpened:
            //: In Polish: Kalahari nie może otworzyć książki z tego archiwum.
            return tr("Kalahari cannot open the book of this archive.");
        case Kind::Other:
        case Kind::ChangesNotSaved:
        case Kind::UnreadableFile:
            break;  // Not named, or not of an import
    }
    return {};
}

QString ImportArchiveDialog::bookTitle() const
{
    if (m_project && !m_project->books.isEmpty() &&
        !m_project->books.first().title.trimmed().isEmpty()) {
        return m_project->books.first().title;
    }
    return core::ProjectManager::archiveProjectName(m_archive);
}

} // namespace kalahari::gui::dialogs
