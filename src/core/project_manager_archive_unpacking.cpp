// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_archive_unpacking.cpp
/// @brief ProjectManager: reading and unpacking an archive – its book, the cards
///        of its packages, a new folder for it, and opening the book unpacked

#include <kalahari/core/project_manager.h>

#include <kalahari/core/archive_problem.h>
#include <kalahari/core/backup_manager.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/core/zip_handles.h>

#include <zip.h>

#include <QByteArray>
#include <QByteArrayView>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <string>

namespace kalahari::core {

using projects::BACKUPS_FOLDER;
using projects::FULL_PROGRESS;
using projects::ZipFailure;
using projects::failureOf;
using projects::openZip;

namespace {

/// Largest .klh file that readArchive() reads from an archive; a book's has a few kilobytes
constexpr qsizetype MAX_ARCHIVED_MANIFEST = qsizetype{16} * 1024 * 1024;

/// Largest file of a card of a package that unpackArchiveCards() unpacks; a card and the SVG
/// files of its icons have a few kilobytes
constexpr qsizetype MAX_ARCHIVED_CARD_FILE = qsizetype{16} * 1024 * 1024;

/// Bytes of a file of an archive that libzip reads at a time
constexpr std::size_t READ_CHUNK = 8192;

/// Whether archive entry @p path is a backup of the database: a file project_*.db in the
/// .backups folder
bool isArchivedBackup(const QString& path) {
    const QString name = path.section(QLatin1Char('/'), 1);
    return path.section(QLatin1Char('/'), 0, 0) == BACKUPS_FOLDER &&
           !name.contains(QLatin1Char('/')) && name.startsWith(QLatin1String("project_")) &&
           name.endsWith(QLatin1String(".db"), Qt::CaseInsensitive);
}

/// Whether archive entry @p path served only the project where it was archived: its lock and
/// the shared memory of its database, which archives of earlier versions have. The log of the
/// database stays, as it may have changes that the database file does not have.
bool isArchivedLocalFile(const QString& path) {
    return path == QLatin1String(".kalahari.lock") || path == QLatin1String("project.db-shm");
}

/// Whether archive entry @p path is a .klh file at the top of the project
bool isArchivedManifest(const QString& path) {
    return !path.contains(QLatin1Char('/')) &&
           path.endsWith(QLatin1String(BookProject::FILE_EXTENSION), Qt::CaseInsensitive);
}

/// Path inside the project's folder of archive entry @p name, with "/"; empty for an entry
/// that would land outside the folder (an absolute path, a drive or "..")
QString entryPath(const QString& name) {
    QString path = name;
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));  // archives of earlier versions
    if (path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char(':'))) {
        return {};
    }
    QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    parts.removeAll(QStringLiteral("."));
    if (parts.contains(QStringLiteral(".."))) {
        return {};
    }
    return parts.join(QLatin1Char('/'));
}

/// Whether archive entry @p name is a folder; archives of earlier versions end it with "\"
bool isFolderName(const QString& name) {
    return name.endsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('\\'));
}

/// Number of the entries of @p archive
zip_uint64_t entryCount(zip_t* archive) {
    return static_cast<zip_uint64_t>(std::max<zip_int64_t>(zip_get_num_entries(archive, 0), 0));
}

/// Name of entry @p index of @p archive, as libzip gives it in UTF-8; empty when it has none
QString entryName(zip_t* archive, zip_uint64_t index) {
    const char* name = zip_get_name(archive, index, 0);
    return name != nullptr ? QString::fromUtf8(name) : QString();
}

/// What went wrong when libzip read an archive, as @p failure says it
ArchiveProblem::Kind readingKind(const ZipFailure& failure) {
    using Kind = ArchiveProblem::Kind;
    switch (failure.zipError) {
        case ZIP_ER_NOENT:
            return Kind::NotFound;
        case ZIP_ER_OPEN:
        case ZIP_ER_READ:
        case ZIP_ER_SEEK:
        case ZIP_ER_TELL:
            return failure.systemError == ENOENT ? Kind::NotFound : Kind::CannotRead;
        case ZIP_ER_NOZIP:  // also an archive without its end
            return Kind::NotArchive;
        case ZIP_ER_INCONS:
        case ZIP_ER_CRC:
        case ZIP_ER_ZLIB:
        case ZIP_ER_EOF:
#ifdef ZIP_ER_COMPRESSED_DATA
        case ZIP_ER_COMPRESSED_DATA:  // libzip 1.6
#endif
#ifdef ZIP_ER_TRUNCATED_ZIP
        case ZIP_ER_TRUNCATED_ZIP:  // libzip 1.11
#endif
            return Kind::Damaged;
        case ZIP_ER_MULTIDISK:
        case ZIP_ER_COMPNOTSUPP:
        case ZIP_ER_ENCRNOTSUPP:
        case ZIP_ER_NOPASSWD:
        case ZIP_ER_WRONGPASSWD:
            return Kind::Unsupported;
        default:
            return Kind::Other;
    }
}

/// The problem of @p what – an archive or one of its entries – that libzip could not read, as
/// @p failure says it
ArchiveProblem readingProblem(const QString& what, const ZipFailure& failure) {
    return {.kind = readingKind(failure),
            .lines = {QStringLiteral("%1: %2").arg(what, failure.text)}};
}

/// The problem of archive entry @p path whose file @p file could not be written
ArchiveProblem writingProblem(const QString& path, const QFileDevice& file) {
    // Qt says that the disk has no room left with ResourceError
    return {.kind = file.error() == QFileDevice::ResourceError ? ArchiveProblem::Kind::DiskFull
                                                                : ArchiveProblem::Kind::CannotWrite,
            .lines = {QStringLiteral("%1: %2").arg(path, file.errorString())}};
}

/// @brief A file of an archive, read with libzip chunk by chunk
class EntryReader {
public:
    /// Opens entry @p index of @p archive; failure() says when it does not open
    EntryReader(zip_t* archive, zip_uint64_t index) : m_file(zip_fopen_index(archive, index, 0)) {
        if (!m_file) {
            m_failure = failureOf(zip_get_error(archive));
        }
    }

    /// The next chunk of the file; empty at its end, and when it cannot be read
    QByteArrayView next() {
        if (!m_file || m_failure) {
            return {};
        }
        const zip_int64_t read = zip_fread(m_file.get(), m_buffer.data(), m_buffer.size());
        if (read < 0) {
            m_failure = failureOf(zip_file_get_error(m_file.get()));
            return {};
        }
        return {m_buffer.data(), static_cast<qsizetype>(read)};
    }

    /// What went wrong when the file did not open or could not be read; nullptr when nothing did
    [[nodiscard]] const ZipFailure* failure() const {
        return m_failure.has_value() ? &m_failure.value() : nullptr;
    }

private:
    ZipFile m_file;
    std::optional<ZipFailure> m_failure;
    std::array<char, READ_CHUNK> m_buffer{};
};

/// Reads entry @p index of @p archive, the .klh file @p path, to @p data
ArchiveProblem readManifest(zip_t* archive, zip_uint64_t index, const QString& path,
                            QByteArray& data) {
    EntryReader entry(archive, index);
    for (QByteArrayView chunk = entry.next(); !chunk.isEmpty(); chunk = entry.next()) {
        data.append(chunk);
        if (data.size() > MAX_ARCHIVED_MANIFEST) {
            return {.kind = ArchiveProblem::Kind::DamagedBook,
                    .lines = {QStringLiteral("%1: too large for the file of a book").arg(path)}};
        }
    }
    if (const ZipFailure* failure = entry.failure()) {
        return readingProblem(path, *failure);
    }
    return {};
}

/// Unpacks entry @p index of @p archive, @p path in the project, to file @p filePath, with its
/// folder; an entry of more than @p limit bytes is not unpacked
ArchiveProblem unpackEntry(zip_t* archive, zip_uint64_t index, const QString& path,
                           const QString& filePath,
                           qsizetype limit = std::numeric_limits<qsizetype>::max()) {
    EntryReader entry(archive, index);
    if (const ZipFailure* failure = entry.failure()) {
        return readingProblem(path, *failure);
    }
    QSaveFile file(filePath);
    if (!QDir().mkpath(QFileInfo(filePath).absolutePath()) || !file.open(QIODevice::WriteOnly)) {
        return writingProblem(path, file);
    }
    qsizetype size = 0;
    for (QByteArrayView chunk = entry.next(); !chunk.isEmpty(); chunk = entry.next()) {
        size += chunk.size();
        if (size > limit) {
            return {.kind = ArchiveProblem::Kind::Other,
                    .lines = {QStringLiteral("%1: larger than %2 bytes").arg(path).arg(limit)}};
        }
        if (file.write(chunk.data(), chunk.size()) != chunk.size()) {
            return writingProblem(path, file);
        }
    }
    if (const ZipFailure* failure = entry.failure()) {
        return readingProblem(path, *failure);
    }
    if (!file.commit()) {
        return writingProblem(path, file);
    }
    return {};
}

/// Gives file @p filePath the time of the last change of entry @p index of @p archive
void keepEntryTime(zip_t* archive, zip_uint64_t index, const QString& filePath) {
    zip_stat_t entryInfo;
    zip_stat_init(&entryInfo);
    if (zip_stat_index(archive, index, 0, &entryInfo) != 0 ||
        (entryInfo.valid & ZIP_STAT_MTIME) == 0) {
        return;
    }
    QFile file(filePath);
    if (file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
        file.setFileTime(QDateTime::fromSecsSinceEpoch(static_cast<qint64>(entryInfo.mtime)),
                         QFileDevice::FileModificationTime);
    }
}

/// The book of an archive and the backups of its database
struct ArchivedBook {
    QString manifest;        ///< Its .klh file that unpackArchive() finds, the first by name;
                             ///< empty when the archive has none
    zip_uint64_t index = 0;  ///< The entry of the .klh file
    int backups = 0;         ///< Number of the backups of the database
};

/// The book of @p archive and the backups of its database
ArchivedBook archivedBook(zip_t* archive) {
    ArchivedBook book;
    const zip_uint64_t count = entryCount(archive);
    for (zip_uint64_t i = 0; i < count; ++i) {
        const QString name = entryName(archive, i);
        const QString path = entryPath(name);
        if (isFolderName(name) || path.isEmpty()) {
            continue;
        }
        if (isArchivedBackup(path)) {
            ++book.backups;
        } else if (isArchivedManifest(path) &&
                   (book.manifest.isEmpty() ||
                    path.compare(book.manifest, Qt::CaseInsensitive) < 0)) {
            book.manifest = path;
            book.index = i;
        }
    }
    return book;
}

/// Whether unpackArchive() skips archive entry @p name, @p path in the project, and says so
/// in the log: an entry outside the project, and a file that served only the project where it
/// was archived
bool skipsEntry(const QString& name, const QString& path) {
    if (path.isEmpty()) {
        if (!name.isEmpty() && !name.endsWith(QLatin1Char('/'))) {
            Logger::getInstance().warn("unpackArchive: Skipped {}, which is outside the project",
                                       name.toStdString());
        }
        return true;
    }
    if (!isFolderName(name) && isArchivedLocalFile(path)) {
        Logger::getInstance().debug("unpackArchive: Skipped {}, which served the project where "
                                    "it was archived",
                                    path.toStdString());
        return true;
    }
    return false;
}

/// Unpacks the archive @p archivePath to the new folder @p extractDir, telling
/// @p progressCallback, when there is one, how much of it is unpacked
ArchiveProblem unpackFiles(const QString& archivePath, const QString& extractDir,
                           const std::function<void(int)>& progressCallback) {
    ZipFailure failure;
    const ZipArchive archive(openZip(archivePath, ZIP_RDONLY, &failure));
    if (!archive) {
        return readingProblem(QFileInfo(archivePath).fileName(), failure);
    }
    if (!QDir().mkpath(extractDir)) {
        return {.kind = ArchiveProblem::Kind::CannotWrite,
                .lines = {QStringLiteral("%1: the folder cannot be made")
                              .arg(QDir::toNativeSeparators(extractDir))}};
    }

    const QDir dir(extractDir);
    const zip_uint64_t count = entryCount(archive.get());
    for (zip_uint64_t i = 0; i < count; ++i) {
        const QString name = entryName(archive.get(), i);
        const QString path = entryPath(name);
        if (skipsEntry(name, path)) {
            continue;
        }
        if (isFolderName(name)) {
            dir.mkpath(path);
            continue;
        }
        const QString filePath = dir.filePath(path);
        if (ArchiveProblem unpacking = unpackEntry(archive.get(), i, path, filePath);
            unpacking.kind != ArchiveProblem::Kind::None) {
            return unpacking;
        }
        // A backup keeps its time, by which the backups of a book are sorted
        if (isArchivedBackup(path)) {
            keepEntryTime(archive.get(), i, filePath);
        }
        if (progressCallback) {
            progressCallback(static_cast<int>((i + 1) * FULL_PROGRESS / count));
        }
    }
    return {};
}

/// Moves the backups of the database of project @p projectId, unpacked to folder
/// @p projectDir, where the Folders page keeps the backups of books, when it names a folder
void moveBackupsToCommonFolder(const QString& projectDir, const QString& projectId) {
    const QString common = QString::fromStdString(
        SettingsManager::getInstance().get<std::string>(BackupManager::FOLDER_SETTING));
    if (common.trimmed().isEmpty()) {
        return;
    }
    BackupManager backups(projectDir);
    backups.setCommonFolder(common, projectId);
    const QString unpacked = QDir(projectDir).filePath(BACKUPS_FOLDER);
    if (!backups.takeBackupsFrom(unpacked)) {
        Logger::getInstance().warn("unpackArchive: Some backups of the database stay in {}",
                                   unpacked.toStdString());
    }
}

}  // namespace

std::optional<BookProject> ProjectManager::readArchive(const QString& archivePath,
                                                       ArchiveProblem* problem, int* backups) {
    if (backups != nullptr) {
        *backups = 0;
    }
    const auto fail = [problem](const ArchiveProblem& failure) -> std::optional<BookProject> {
        for (const QString& line : failure.lines) {
            Logger::getInstance().warn("readArchive: {}", line.toStdString());
        }
        if (problem) {
            problem->kind = failure.kind;
            problem->lines.append(failure.lines);
        }
        return std::nullopt;
    };

    const QString archiveName = QFileInfo(archivePath).fileName();
    ZipFailure failure;
    const ZipArchive archive(openZip(archivePath, ZIP_RDONLY, &failure));
    if (!archive) {
        return fail(readingProblem(archiveName, failure));
    }
    const ArchivedBook book = archivedBook(archive.get());
    if (book.manifest.isEmpty()) {
        return fail(
            {.kind = ArchiveProblem::Kind::NoBook,
             .lines = {QStringLiteral("%1: the archive has no .klh file").arg(archiveName)}});
    }
    QByteArray data;
    if (const ArchiveProblem reading = readManifest(archive.get(), book.index, book.manifest, data);
        reading.kind != ArchiveProblem::Kind::None) {
        return fail(reading);
    }

    QStringList found;
    std::optional<BookProject> project = BookProject::read(data, book.manifest, found);
    if (!project) {
        // A book of a newer version is not damaged: the writer needs a newer program
        return fail({.kind = BookProject::isNewerFormat(data) ? ArchiveProblem::Kind::NewerBook
                                                               : ArchiveProblem::Kind::DamagedBook,
                     .lines = found});
    }
    if (backups != nullptr) {
        *backups = book.backups;
    }
    return project;
}

bool ProjectManager::unpackArchiveCards(const QString& archivePath, const QString& targetDir) {
    ZipFailure failure;
    const ZipArchive archive(openZip(archivePath, ZIP_RDONLY, &failure));
    if (!archive) {
        Logger::getInstance().warn("unpackArchiveCards: {}: {}", archivePath.toStdString(),
                                   failure.text.toStdString());
        return false;
    }

    // The files of the folder types/ at the top of the project, as unpackArchive() writes them
    const QString prefix = QString::fromLatin1(BookProject::TYPES_FOLDER) + QLatin1Char('/');
    const QDir dir(targetDir);
    const zip_uint64_t count = entryCount(archive.get());
    for (zip_uint64_t i = 0; i < count; ++i) {
        const QString name = entryName(archive.get(), i);
        const QString path = entryPath(name);
        if (!path.startsWith(prefix) || isFolderName(name)) {
            continue;
        }
        const QString filePath = dir.filePath(path);
        const ArchiveProblem unpacking =
            unpackEntry(archive.get(), i, path, filePath, MAX_ARCHIVED_CARD_FILE);
        if (unpacking.kind != ArchiveProblem::Kind::None) {
            Logger::getInstance().warn("unpackArchiveCards: Cannot be unpacked to {}: {}",
                                       filePath.toStdString(),
                                       unpacking.lines.join(QLatin1String("; ")).toStdString());
            return false;
        }
    }
    return true;
}

QString ProjectManager::unpackArchive(const QString& archivePath,
                                      const QString& targetDir,
                                      const std::function<void(int)>& progressCallback,
                                      ArchiveProblem* problem) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problem](const ArchiveProblem& failure) {
        for (const QString& line : failure.lines) {
            logger.error("unpackArchive: {}", line.toStdString());
        }
        if (problem) {
            problem->kind = failure.kind;
            problem->lines.append(failure.lines);
        }
        return QString();
    };

    logger.info("Unpacking archive: {} to {}", archivePath.toStdString(), targetDir.toStdString());

    // The project goes to a new folder named after the archive
    const QString extractDir = QDir(targetDir).filePath(archiveProjectName(archivePath));
    if (QFileInfo::exists(extractDir)) {
        return fail({.kind = ArchiveProblem::Kind::FolderExists,
                     .lines = {QStringLiteral("%1: the folder already exists")
                                   .arg(QDir::toNativeSeparators(extractDir))}});
    }

    // Nothing of a failed import stays behind
    const auto undo = [&extractDir]() { QDir(extractDir).removeRecursively(); };
    if (const ArchiveProblem unpacking = unpackFiles(archivePath, extractDir, progressCallback);
        unpacking.kind != ArchiveProblem::Kind::None) {
        undo();
        return fail(unpacking);
    }

    // The manifest is at the top of the project
    const QDir dir(extractDir);
    const QStringList manifests = dir.entryList({QStringLiteral("*.klh")}, QDir::Files);
    if (manifests.isEmpty()) {
        undo();
        return fail({.kind = ArchiveProblem::Kind::NoBook,
                     .lines = {QStringLiteral("%1: the archive has no .klh file")
                                   .arg(QFileInfo(archivePath).fileName())}});
    }

    // A book whose .klh file cannot be read does not stay behind
    QString manifest = dir.filePath(manifests.first());
    QStringList found;
    const std::optional<BookProject> project = BookProject::load(manifest, found);
    if (!project) {
        if (found.isEmpty()) {
            found.append(QStringLiteral("%1: cannot be read").arg(manifests.first()));
        }
        // A book of a newer version is not damaged: the writer needs a newer program
        const ArchiveProblem::Kind kind = BookProject::isNewerFormatFile(manifest)
                                              ? ArchiveProblem::Kind::NewerBook
                                              : ArchiveProblem::Kind::DamagedBook;
        undo();
        return fail({.kind = kind, .lines = found});
    }

    moveBackupsToCommonFolder(extractDir, project->id);
    logger.info("unpackArchive: Unpacked {}", manifest.toStdString());
    return manifest;
}

bool ProjectManager::importArchive(const QString& archivePath,
                                   const QString& targetDir,
                                   const std::function<void(int)>& progressCallback,
                                   ArchiveProblem* problem) {
    const QString manifest = unpackArchive(archivePath, targetDir, progressCallback, problem);
    if (manifest.isEmpty()) {
        return false;
    }

    // Nothing of a book that cannot be opened stays behind
    Logger::getInstance().info("importArchive: Opening extracted project: {}",
                               manifest.toStdString());
    QStringList found;
    if (!openProject(manifest, &found)) {
        QDir(QFileInfo(manifest).absolutePath()).removeRecursively();
        if (problem != nullptr) {
            problem->kind = ArchiveProblem::Kind::NotOpened;
            problem->lines.append(found);
        }
        return false;
    }
    return true;
}

QString ProjectManager::archiveProjectName(const QString& archivePath) {
    QString name = QFileInfo(archivePath).fileName();
    for (const QLatin1String suffix : {QLatin1String(".zip"), QLatin1String(".klh")}) {
        if (name.endsWith(suffix, Qt::CaseInsensitive)) {
            name.chop(suffix.size());
        }
    }
    return name.isEmpty() ? QStringLiteral("project") : name;
}

}  // namespace kalahari::core
