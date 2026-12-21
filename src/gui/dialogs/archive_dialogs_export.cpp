// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file archive_dialogs_export.cpp
/// @brief Export Project Archive: the folder and the name of the archive, the files that are
/// not ready, and the export

#include "kalahari/gui/dialogs/archive_dialogs.h"

#include "kalahari/core/archive_problem.h"
#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/add_to_book_dialog.h"
#include "kalahari/gui/dialogs/dialog_parts.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/utils/program_folders.h"
#include "kalahari/gui/widgets/fitting_scroll_area.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui::dialogs {

namespace {

/// Characters that file systems do not allow in a name
const QString& forbiddenCharacters() {
    static const QString characters = QStringLiteral("\\/:*?\"<>|");
    return characters;
}

} // anonymous namespace

// =============================================================================
// ExportArchiveDialog
// =============================================================================

ExportArchiveDialog::Book ExportArchiveDialog::openBook(const core::ProjectManager& projects)
{
    Book book;
    if (const core::ProjectBook* projectBook = projects.book()) {
        book.title = projectBook->title;
    }
    for (const auto& [id, status] : projects.getIncompleteElements()) {
        if (const core::ProjectElement* element = projects.findElement(id)) {
            book.unready.append(
                {.title = element->title,
                 .status = status,
                 .iconId =
                     NavigatorPanel::iconIdOf(core::ProjectManager::installedBookTypes(), *element)});
        }
    }
    book.backups = static_cast<int>(projects.databaseBackups().size());
    book.versions = projects.versionCount();
    return book;
}

ExportArchiveDialog::ExportArchiveDialog(Book book, const QString& folder, Exporter exporter,
                                         QWidget* parent)
    : ArchiveDialog(parent)
    , m_book(std::move(book))
    , m_exporter(std::move(exporter))
{
    //: The title of the window. In Polish: Eksportuj archiwum projektu
    setHeading(tr("Export Project Archive"),
               //: %1: the title of the book. In Polish: Archiwum zawiera całą książkę „%1”:
               //: plik projektu, pliki elementów i bazę.
               tr("The archive holds the whole book \"%1\": the project file, the files of the "
                  "elements and the database.")
                   .arg(m_book.title));
    setHeadingIcon(QStringLiteral("file.export.archive"));

    // The archive: its folder and its name
    //: A group of the window: the folder and the name of the archive. In Polish: Archiwum
    QGridLayout* archive = addGroup(tr("Archive"));
    QPushButton* browseButton = nullptr;
    //: In Polish: Folder:
    addRow(archive, tr("Folder:"), newPathField(&m_folderField, &browseButton));
    browseButton->setToolTip(tr("Choose the folder in the system window"));
    m_folderNote = addNote(archive);
    m_nameField = new QLineEdit(core::ProjectManager::archiveFileName(m_book.title), this);
    //: In Polish: Nazwa:
    addRow(archive, tr("Name:"), m_nameField);
    m_nameNote = addNote(archive);
    connect(browseButton, &QPushButton::clicked, this, &ExportArchiveDialog::browse);
    connect(m_nameField, &QLineEdit::textChanged, this, &ExportArchiveDialog::dropFailure);
    connect(m_nameField, &QLineEdit::textChanged, this, &ExportArchiveDialog::updateFields);

    // The backups of the database go only when the writer wants them
    //: A check box of the window; %1: how many backups the book has. In Polish: Dołącz kopie
    //: zapasowe bazy (%1)
    m_backupsBox = new QCheckBox(tr("Include the database backups (%1)").arg(m_book.backups),
                                 archive->parentWidget());
    m_backupsBox->setEnabled(m_book.backups > 0);
    connect(m_backupsBox, &QCheckBox::toggled, this, &ExportArchiveDialog::dropFailure);
    archive->addWidget(m_backupsBox, nextRow(archive), 1);
    m_backupsNote = addNote(archive);
    if (m_book.backups > 0) {
        //: Under the check box of the backups. In Polish: Archiwum zabierze kopie bazy
        //: zrobione przy zamykaniu książki, więc po imporcie na innym komputerze książka będzie
        //: miała swoje kopie zapasowe.
        showNote(m_backupsNote,
                 tr("The archive takes the copies of the database made when the book was "
                    "closed, so after an import on another computer the book has its "
                    "backups."));
    } else {
        //: Under the check box of the backups, which cannot be checked. In Polish: Książka nie
        //: ma jeszcze kopii bazy: program robi je przy zamykaniu książki.
        showNote(m_backupsNote, tr("The book has no backups of its database yet: Kalahari "
                                   "makes them when the book is closed."));
    }

    // The versions of the texts go unless the writer does not want them
    //: A check box of the window; %1: how many versions the texts of the book have. In Polish:
    //: Dołącz wersje rozdziałów (%1)
    m_versionsBox = new QCheckBox(tr("Include the versions of the chapters (%1)")
                                      .arg(m_book.versions),
                                  archive->parentWidget());
    m_versionsBox->setObjectName(QStringLiteral("archiveVersionsBox"));
    m_versionsBox->setEnabled(m_book.versions > 0);
    m_versionsBox->setChecked(m_book.versions > 0);
    connect(m_versionsBox, &QCheckBox::toggled, this, &ExportArchiveDialog::dropFailure);
    archive->addWidget(m_versionsBox, nextRow(archive), 1);
    m_versionsNote = addNote(archive);
    if (m_book.versions > 0) {
        //: Under the check box of the versions. In Polish: Archiwum zabierze zapisane wersje
        //: tekstów, więc po imporcie na innym komputerze historia wersji jest taka sama.
        showNote(m_versionsNote,
                 tr("The archive takes the versions of the texts, so after an import on another "
                    "computer the version history is the same."));
    } else {
        //: Under the check box of the versions, which cannot be checked. In Polish: Teksty
        //: książki nie mają jeszcze wersji.
        showNote(m_versionsNote, tr("The texts of the book have no versions yet."));
    }

    // The text elements that are not final go as they are
    //: A group of the window; %1: how many files it lists. In Polish: Niegotowe pliki (%1)
    m_unreadyGroup = new QGroupBox(tr("Files Not Ready (%1)").arg(m_book.unready.size()), this);
    auto* unreadyLayout = new QVBoxLayout(m_unreadyGroup);
    m_unreadyList = newRowList(m_unreadyGroup, tr("Files not ready"));
    auto& artProvider = core::ArtProvider::getInstance();
    for (const UnreadyFile& file : std::as_const(m_book.unready)) {
        auto* item = new QTreeWidgetItem(m_unreadyList);
        item->setIcon(0, artProvider.getIcon(file.iconId, core::IconContext::TreeView));
        item->setText(0, file.title);
        item->setText(1, AddToBookDialog::statusName(file.status));
        item->setForeground(1, m_unreadyList->palette().brush(QPalette::PlaceholderText));
    }
    m_unreadyList->setRows(static_cast<int>(m_book.unready.size()));
    unreadyLayout->addWidget(m_unreadyList, 1);
    auto* unreadyNote = newValue(m_unreadyGroup);
    //: Under the list of the files that are not ready. In Polish: Te pliki trafią do archiwum
    //: w obecnym stanie. Stan zmienisz w Nawigatorze.
    unreadyNote->setText(tr("These files go to the archive as they are. You change their "
                            "status in the Navigator."));
    unreadyNote->setForegroundRole(QPalette::PlaceholderText);
    unreadyLayout->addWidget(unreadyNote);
    m_unreadyGroup->setVisible(!m_book.unready.isEmpty());
    fieldsLayout()->addWidget(m_unreadyGroup, 1);
    fieldsLayout()->addStretch();

    QString hint;
    if (m_book.unsavedChanges) {
        //: In Polish: Niezapisane zmiany program zapisze przed eksportem.
        hint = tr("Kalahari saves the unsaved changes before the export.") + QLatin1Char(' ');
    }
    //: In Polish: Postęp i wynik pokażą się tutaj.
    setHint(hint + tr("The progress and the result will show here."));

    //: The button that writes the archive. In Polish: Eksportuj
    setAcceptText(tr("Export"));
    setFolder(folder);

    // The name is typed over, without its extension
    m_nameField->setFocus();
    const QString name = m_nameField->text();
    const auto extension = QLatin1String(core::ProjectManager::ARCHIVE_EXTENSION);
    m_nameField->setSelection(0, static_cast<int>(name.endsWith(extension)
                                                      ? name.size() - extension.size()
                                                      : name.size()));
}

void ExportArchiveDialog::setFolder(const QString& folder)
{
    m_folder = ProgramFolders::cleanPath(folder);
    showPath(m_folderField, m_folder);
    dropFailure();
    updateFields();
}

QString ExportArchiveDialog::archivePath() const
{
    if (!ProgramFolders::problemOf(m_folder).isEmpty() || !nameProblem().isEmpty()) {
        return {};
    }
    const QString path = QDir(m_folder).filePath(fileName());
    return QFileInfo(path).isDir() ? QString() : path;
}

QTreeWidget* ExportArchiveDialog::unreadyList() const
{
    return m_unreadyList;
}

void ExportArchiveDialog::run()
{
    const QString path = archivePath();
    if (path.isEmpty()) {
        return;
    }
    startWork();
    QString reason;
    core::ArchiveProblem problem;
    bool written = false;
    if (!QDir().mkpath(m_folder)) {
        //: %1: the folder of the archive. In Polish: Kalahari nie może utworzyć folderu %1.
        reason =
            tr("Kalahari cannot create the folder %1.").arg(QDir::toNativeSeparators(m_folder));
    } else {
        written = m_exporter(path, m_backupsBox->isChecked(), m_versionsBox->isChecked(),
                             progress(), &problem);
        reason = reasonOf(problem);
    }
    if (written) {
        //: %1: the path of the archive. In Polish: Zapisano archiwum %1.
        finishWork(tr("Saved the archive %1.").arg(QDir::toNativeSeparators(path)), path);
    } else {
        //: In Polish: Nie udało się zapisać archiwum.
        failWork(tr("The archive could not be saved."), reason, problem.lines);
        updateFields();
    }
}

QString ExportArchiveDialog::reasonOf(const core::ArchiveProblem& problem) const
{
    using Kind = core::ArchiveProblem::Kind;
    switch (problem.kind) {
        case Kind::None:
            return {};
        case Kind::ChangesNotSaved:
            //: In Polish: Nie udało się zapisać niektórych zmian w książce. Szczegóły są
            //: w dzienniku.
            return tr("Some changes in the book could not be saved. Check the log for details.");
        case Kind::UnreadableFile:
            //: In Polish: Kalahari nie może odczytać jednego z plików książki.
            return tr("Kalahari cannot read one of the files of the book.");
        case Kind::CannotWrite:
            //: %1: the folder of the archive. In Polish: Kalahari nie może zapisywać plików
            //: w folderze %1. Wybierz inny folder.
            return tr("Kalahari cannot save files in the folder %1. Choose another folder.")
                .arg(QDir::toNativeSeparators(m_folder));
        case Kind::DiskFull:
            //: In Polish: Na dysku zabrakło miejsca. Zwolnij miejsce albo wybierz inny folder.
            return tr("There is no room left on the disk. Free some space or choose another "
                      "folder.");
        case Kind::Other:
        case Kind::NotFound:
        case Kind::CannotRead:
        case Kind::NotArchive:
        case Kind::Damaged:
        case Kind::Unsupported:
        case Kind::NoBook:
        case Kind::DamagedBook:
        case Kind::NewerBook:
        case Kind::FolderExists:
        case Kind::NotOpened:
            break;  // Not named, or not of an export
    }
    return {};
}

void ExportArchiveDialog::browse()
{
    // A folder that does not exist yet opens the window in the nearest one that does
    QString start = ProgramFolders::existingFolderAt(m_folder);
    if (start.isEmpty()) {
        start = ProgramFolders::documentsFolder();
    }
    //: The title of the system window that chooses the folder of the archive. In Polish:
    //: Folder archiwum
    const QString chosen = QFileDialog::getExistingDirectory(
        this, tr("Folder of the Archive"), start,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (!chosen.isEmpty()) {
        setFolder(chosen);
    }
}

void ExportArchiveDialog::updateFields()
{
    // The folder: why the program cannot use it, or that it is made for the archive
    const QString folderProblem = ProgramFolders::problemOf(m_folder);
    if (!folderProblem.isEmpty()) {
        showNote(m_folderNote, folderProblem, QStringLiteral("common.warning"));
    } else if (!QFileInfo(m_folder).isDir()) {
        //: Under a folder that does not exist yet. In Polish: Kalahari utworzy ten folder
        //: podczas eksportu.
        showNote(m_folderNote, tr("Kalahari creates this folder during the export."));
    } else {
        showNote(m_folderNote, QString());
    }

    // The name: why it cannot be the name of the archive, the name the archive gets, or the
    // archive it replaces
    bool nameUsable = true;
    const QString problem = nameProblem();
    if (!problem.isEmpty()) {
        nameUsable = false;
        showNote(m_nameNote, problem, QStringLiteral("common.warning"));
    } else if (!folderProblem.isEmpty()) {
        showNote(m_nameNote, QString());
    } else {
        const QFileInfo target(QDir(m_folder).filePath(fileName()));
        if (target.isDir()) {
            nameUsable = false;
            //: %1: the name of the archive. In Polish: W tym folderze jest folder „%1”. Wybierz
            //: inną nazwę.
            showNote(m_nameNote,
                     tr("The folder has a folder named \"%1\". Choose another name.")
                         .arg(fileName()),
                     QStringLiteral("common.warning"));
        } else if (target.exists()) {
            //: %1: the name of the archive. In Polish: W tym folderze jest już archiwum „%1”.
            //: Eksport je zastąpi.
            showNote(m_nameNote,
                     tr("The folder already has the archive \"%1\". The export replaces it.")
                         .arg(fileName()),
                     QStringLiteral("common.warning"));
        } else if (fileName() != m_nameField->text().trimmed()) {
            //: %1: the name with ".klh.zip". In Polish: Archiwum dostanie nazwę „%1”.
            showNote(m_nameNote, tr("The archive gets the name \"%1\".").arg(fileName()));
        } else {
            showNote(m_nameNote, QString());
        }
    }

    acceptButton()->setEnabled(folderProblem.isEmpty() && nameUsable);
}

QString ExportArchiveDialog::fileName() const
{
    const QString name = m_nameField->text().trimmed();
    if (name.isEmpty()) {
        return {};
    }
    const auto extension = QLatin1String(core::ProjectManager::ARCHIVE_EXTENSION);
    return name.endsWith(extension, Qt::CaseInsensitive) ? name : name + extension;
}

QString ExportArchiveDialog::nameProblem() const
{
    const QString name = m_nameField->text().trimmed();
    if (name.isEmpty()) {
        //: Under an empty name of the archive. In Polish: Wpisz nazwę archiwum.
        return tr("Type the name of the archive.");
    }
    // The characters of the file systems, and the control characters
    const bool forbidden = std::ranges::any_of(name, [](QChar character) {
        return forbiddenCharacters().contains(character) || character < QLatin1Char(' ');
    });
    if (forbidden) {
        QStringList characters;
        for (const QChar character : forbiddenCharacters()) {
            characters << QString(character);
        }
        //: %1: the characters, with spaces between them. In Polish: Nazwa nie może zawierać
        //: znaków %1.
        return tr("A name cannot have the characters %1.")
            .arg(characters.join(QLatin1Char(' ')));
    }
    return {};
}

} // namespace kalahari::gui::dialogs
