// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_archive.cpp
/// @brief ProjectManager: the archive of a project – its name, writing it, the backups of
///        the database it takes, and opening an archive with libzip

#include <kalahari/core/project_manager.h>

#include <kalahari/core/archive_problem.h>
#include <kalahari/core/backup_manager.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/project_database.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/unicode_paths.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <zip.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cerrno>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace kalahari::core {

using projects::BACKUPS_FOLDER;
using projects::FULL_PROGRESS;
using projects::ZipFailure;
using projects::failureOf;
using projects::openZip;
using projects::safeFileName;

namespace {

/// Whether file @p path of a project, relative to its folder, serves only the project open
/// in this place: its lock, the log files of its database and the database's backups
bool isLocalFile(const QString& path) {
    static const QStringList files{QStringLiteral(".kalahari.lock"),
                                   QString(ProjectDatabase::LOG_FILE),
                                   QString(ProjectDatabase::SHARED_MEMORY_FILE),
                                   QString(ProjectDatabase::JOURNAL_FILE)};
    static const QStringList folders{QString(BACKUPS_FOLDER), QStringLiteral(".kalahari")};
    const QString first = path.section(QLatin1Char('/'), 0, 0);
    return files.contains(path) || (path.contains(QLatin1Char('/')) && folders.contains(first));
}

/// Files of project folder @p projectDir that go to its archive, relative to it, with "/";
/// without file @p skipped (the archive, when it is written to the project's folder) and,
/// unless @p withVersions, without the kept versions of the chapters
QStringList archivedFiles(const QString& projectDir, const QString& skipped, bool withVersions) {
    QStringList files;
    const QDir dir(projectDir);
    const QString skippedPath = dir.relativeFilePath(QFileInfo(skipped).absoluteFilePath());
    const QString versions = QString::fromLatin1(ChapterVersions::FOLDER) + QLatin1Char('/');
    QDirIterator it(projectDir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = dir.relativeFilePath(it.next());
        if (!isLocalFile(path) && path != skippedPath &&
            (withVersions || !path.startsWith(versions))) {
            files.append(path);
        }
    }
    files.sort();
    return files;
}

/// A file that goes to an archive
struct ArchiveEntry {
    QString name;  ///< Its name in the archive
    QString path;  ///< Its path
};

/// The entries of the archive of project folder @p projectDir: its @p files, relative to it,
/// and the backups of its database @p backups, from wherever they are kept
QList<ArchiveEntry> archiveEntries(const QString& projectDir, const QStringList& files,
                                   const QStringList& backups) {
    const QDir dir(projectDir);
    QList<ArchiveEntry> entries;
    for (const QString& name : files) {
        entries.append({.name = name, .path = dir.filePath(name)});
    }
    for (const QString& backup : backups) {
        entries.append(
            {.name = QString(BACKUPS_FOLDER) + QLatin1Char('/') + QFileInfo(backup).fileName(),
             .path = backup});
    }
    return entries;
}

/// Whether the error of the system @p systemError says that the disk has no room left
bool isDiskFull(int systemError) {
#ifdef EDQUOT
    if (systemError == EDQUOT) {
        return true;
    }
#endif
    return systemError == ENOSPC;
}

/// What went wrong when libzip wrote an archive, as @p failure says it; @p readsFiles: whether
/// libzip was reading the files that go to the archive, as it does when the archive is closed
ArchiveProblem::Kind writingKind(const ZipFailure& failure, bool readsFiles) {
    using Kind = ArchiveProblem::Kind;
    if (readsFiles && (failure.zipError == ZIP_ER_OPEN || failure.zipError == ZIP_ER_READ)) {
        return Kind::UnreadableFile;
    }
    switch (failure.zipError) {
        case ZIP_ER_OPEN:  // the archive that the new one replaces
        case ZIP_ER_READ:
        case ZIP_ER_TMPOPEN:
        case ZIP_ER_WRITE:
        case ZIP_ER_RENAME:
        case ZIP_ER_CLOSE:
        case ZIP_ER_REMOVE:
        case ZIP_ER_SEEK:
        case ZIP_ER_TELL:
        case ZIP_ER_RDONLY:
            return isDiskFull(failure.systemError) ? Kind::DiskFull : Kind::CannotWrite;
        default:
            return Kind::Other;
    }
}

/// Adds file @p entry to @p archive
ArchiveProblem addEntry(zip_t* archive, const ArchiveEntry& entry) {
    zip_error_t sourceError;
    zip_error_init(&sourceError);
    ArchiveProblem problem;
    zip_source_t* source = zipFileSource(pathOfText(entry.path.toStdString()), &sourceError);
    if (source == nullptr) {
        // A file of the book that cannot be read
        problem = {.kind = ArchiveProblem::Kind::UnreadableFile,
                   .lines = {QStringLiteral("%1: %2").arg(entry.name,
                                                          failureOf(&sourceError).text)}};
    } else if (zip_file_add(archive, entry.name.toUtf8().constData(), source,
                            ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE) < 0) {
        // An entry libzip does not take; entries are named with "/" in UTF-8, so the archive
        // opens on every system
        zip_source_free(source);
        problem = {.kind = ArchiveProblem::Kind::Other,
                   .lines = {QStringLiteral("%1: %2").arg(
                       entry.name, failureOf(zip_get_error(archive)).text)}};
    }
    zip_error_fini(&sourceError);
    return problem;
}

/// Writes the archive @p outputPath of @p entries, telling @p progressCallback, when there is
/// one, how much of it is written; nothing of an archive that cannot be written stays behind
ArchiveProblem writeArchive(const QString& outputPath, const QList<ArchiveEntry>& entries,
                            const std::function<void(int)>& progressCallback) {
    const auto problemOf = [&outputPath](ArchiveProblem::Kind kind, const ZipFailure& failure) {
        return ArchiveProblem{
            .kind = kind,
            .lines = {QStringLiteral("%1: %2").arg(QFileInfo(outputPath).fileName(),
                                                   failure.text)}};
    };
    ZipFailure failure;
    zip_t* archive = openZip(outputPath, ZIP_CREATE | ZIP_TRUNCATE, &failure);
    if (archive == nullptr) {
        return problemOf(writingKind(failure, false), failure);
    }
    for (const ArchiveEntry& entry : entries) {
        if (ArchiveProblem adding = addEntry(archive, entry);
            adding.kind != ArchiveProblem::Kind::None) {
            zip_discard(archive);
            QFile::remove(outputPath);
            return adding;
        }
    }

    // The files are read and packed here, so the progress is that of closing the archive
    std::function<void(int)> progress = progressCallback;
    if (progress) {
        zip_register_progress_callback_with_state(
            archive, 1.0 / FULL_PROGRESS,
            [](zip_t*, double done, void* callback) {
                (*static_cast<std::function<void(int)>*>(callback))(
                    static_cast<int>(done * FULL_PROGRESS));
            },
            nullptr, &progress);
    }
    if (zip_close(archive) < 0) {
        failure = failureOf(zip_get_error(archive));
        zip_discard(archive);
        QFile::remove(outputPath);
        return problemOf(writingKind(failure, true), failure);
    }
    if (progress) {
        progress(FULL_PROGRESS);
    }
    return {};
}

}  // namespace

namespace projects {

ZipFailure failureOf(zip_error_t* error) {
    return {.text = QString::fromUtf8(zip_error_strerror(error)),
            .zipError = zip_error_code_zip(error),
            .systemError =
                zip_error_system_type(error) == ZIP_ET_SYS ? zip_error_code_system(error) : 0};
}

zip_t* openZip(const QString& path, int flags, ZipFailure* failure) {
    zip_error_t zipError;
    zip_error_init(&zipError);
    zip_t* archive = openZipFile(pathOfText(path.toStdString()), flags, &zipError);
    if (archive == nullptr) {
        *failure = failureOf(&zipError);
    }
    zip_error_fini(&zipError);
    return archive;
}

}  // namespace projects

QStringList ProjectManager::databaseBackups() const {
    if (!isProjectOpen()) {
        return {};
    }
    const QString projectDir = getProjectPath();
    BackupManager kept(projectDir);
    kept.setCommonFolder(QString::fromStdString(SettingsManager::getInstance().get<std::string>(
                             BackupManager::FOLDER_SETTING)),
                         m_project->id);
    QStringList backups = kept.availableBackups();

    // The backups made before a common folder was chosen stay in the project's own folder
    QStringList names;
    for (const QString& backup : std::as_const(backups)) {
        names.append(QFileInfo(backup).fileName());
    }
    for (const QString& backup : BackupManager(projectDir).availableBackups()) {
        if (!names.contains(QFileInfo(backup).fileName())) {
            backups.append(backup);
        }
    }
    std::ranges::stable_sort(backups, [](const QString& a, const QString& b) {
        return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
    });
    return backups;
}

bool ProjectManager::exportArchive(const QString& outputPath,
                                   const std::function<void(int)>& progressCallback,
                                   ArchiveProblem* problem, bool withBackups,
                                   bool withVersions) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problem](const ArchiveProblem& failure) {
        for (const QString& line : failure.lines) {
            logger.error("exportArchive: {}", line.toStdString());
        }
        if (problem) {
            problem->kind = failure.kind;
            problem->lines.append(failure.lines);
        }
        return false;
    };

    if (!isProjectOpen()) {
        return fail({.kind = ArchiveProblem::Kind::Other,
                     .lines = {QStringLiteral("no project is open")}});
    }
    logger.info("Exporting project to: {}", outputPath.toStdString());

    // The database file alone has everything, so its log files stay out of the archive; a log
    // that cannot be written to it goes with it
    const QString projectDir = getProjectPath();
    QStringList files = archivedFiles(projectDir, outputPath, withVersions);
    if (m_database && m_database->isOpen() && !m_database->checkpoint()) {
        logger.warn("exportArchive: The database log cannot be written to project.db, so the "
                    "archive has the log");
        if (QFileInfo::exists(QDir(projectDir).filePath(ProjectDatabase::LOG_FILE))) {
            files.append(ProjectDatabase::LOG_FILE);
        }
    }
    if (files.isEmpty()) {
        return fail({.kind = ArchiveProblem::Kind::Other,
                     .lines = {QStringLiteral("the project folder has no files")}});
    }

    const QList<ArchiveEntry> entries =
        archiveEntries(projectDir, files, withBackups ? databaseBackups() : QStringList());
    if (const ArchiveProblem writing = writeArchive(outputPath, entries, progressCallback);
        writing.kind != ArchiveProblem::Kind::None) {
        return fail(writing);
    }
    logger.info("exportArchive: Exported {} files", entries.size());
    return true;
}

QString ProjectManager::archiveFileName(const QString& title) {
    const QString name = safeFileName(title);
    return (name.isEmpty() ? QStringLiteral("project") : name) + QLatin1String(ARCHIVE_EXTENSION);
}

}  // namespace kalahari::core
