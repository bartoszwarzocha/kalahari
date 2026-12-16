// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager.cpp
/// @brief Implementation of ProjectManager: the book project open in the program

#include <kalahari/core/project_manager.h>

#include <kalahari/core/archive_problem.h>
#include <kalahari/core/backup_manager.h>
#include <kalahari/core/bibliography.h>
#include <kalahari/core/book_dictionary.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/busy_pulse.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_name_index.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/clipping.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/old_book_conversion.h>
#include <kalahari/core/package_card.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/project_database.h>
#include <kalahari/core/project_lock.h>
#include <kalahari/core/resource_paths.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/spread.h>
#include <kalahari/core/standalone_file.h>
#include <kalahari/core/text_file.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/editor/clipboard_handler.h>

#include <zip.h>

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimeZone>
#include <QUuid>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::core {

namespace {

/// Statuses of text elements, from the first draft to the final text
const QStringList& textStatuses() {
    static const QStringList statuses{QStringLiteral("draft"), QStringLiteral("revision"),
                                      QStringLiteral("final")};
    return statuses;
}

QString toQString(const std::filesystem::path& path) {
    return QString::fromStdWString(path.wstring());
}

/// The scenes of text @p kml, whose words are @p words: a text without scene breaks is one
/// scene, whose words need not be counted again
QList<KmlScene> scenesWith(const QString& kml, const WordTally& words) {
    if (!kml.contains(QLatin1String("<scene-break"))) {
        return {KmlScene{.plot = ScenePlot(), .words = words}};
    }
    return ChapterDocument::kmlScenes(kml);
}

/// @p title as a file or folder name: characters that file systems do not allow become "_"
QString safeFileName(const QString& title) {
    static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*]"));
    QString name = title.trimmed();
    name.replace(invalid, QStringLiteral("_"));
    return name;
}

void appendAll(const QList<ProjectElement>& elements, QList<const ProjectElement*>& all) {
    for (const ProjectElement& element : elements) {
        all.append(&element);
        appendAll(element.elements, all);
    }
}

/// Every element of @p project: of the books in reading order, each followed by the files of
/// the book outside its text, then of the Workshop
QList<const ProjectElement*> allElements(const BookProject& project) {
    QList<const ProjectElement*> all;
    for (qsizetype book = 0; book < project.books.size(); ++book) {
        all.append(project.readingOrder(book));
        appendAll(project.books.at(book).files, all);
    }
    appendAll(project.workshop.elements, all);
    return all;
}

/// The colors of the cards of @p project, as many times as cards have them
QStringList cardColorsOf(const BookProject& project) {
    QStringList colors;
    for (const ProjectElement* each : allElements(project)) {
        if (!each->card.color.isEmpty()) {
            colors << each->card.color;
        }
    }
    return colors;
}

/// What the elements of a project lost with elements removed from it, with what they had
struct Unlinked {
    QList<std::pair<QString, QList<ElementLink>>> links;       ///< Elements and their links
    QList<std::pair<QString, QList<CardPortrait>>> portraits;  ///< Cards and their portraits
};

/// The elements of @p project lose their links to the elements @p removedIds, and the cards
/// the portraits that are their pictures
Unlinked unlinkRemoved(BookProject& project, const QSet<QString>& removedIds) {
    const auto removedLink = [&removedIds](const ElementLink& link) {
        return removedIds.contains(link.to);
    };
    const auto removedPortrait = [&removedIds](const CardPortrait& portrait) {
        return removedIds.contains(portrait.image);
    };
    Unlinked unlinked;
    for (const ProjectElement* each : allElements(project)) {
        if (std::any_of(each->links.cbegin(), each->links.cend(), removedLink)) {
            unlinked.links.append({each->id, each->links});
        }
        const QList<CardPortrait>& portraits = each->card.portraits;
        if (std::any_of(portraits.cbegin(), portraits.cend(), removedPortrait)) {
            unlinked.portraits.append({each->id, portraits});
        }
    }
    for (const auto& [linkedId, links] : unlinked.links) {
        project.findElement(linkedId)->links.removeIf(removedLink);
    }
    for (const auto& [cardId, portraits] : unlinked.portraits) {
        project.findElement(cardId)->card.portraits.removeIf(removedPortrait);
    }
    return unlinked;
}

/// The elements of @p project get back what unlinkRemoved() took
void relink(BookProject& project, const Unlinked& unlinked) {
    for (const auto& [linkedId, links] : unlinked.links) {
        project.findElement(linkedId)->links = links;
    }
    for (const auto& [cardId, portraits] : unlinked.portraits) {
        project.findElement(cardId)->card.portraits = portraits;
    }
}

/// Elements of @p kind in @p project
qsizetype countOf(const BookTypeRegistry& registry, const BookProject& project,
                  const KindRef& kind) {
    const QList<const ProjectElement*> all = allElements(project);
    return std::count_if(all.cbegin(), all.cend(),
                         [&registry, &kind](const ProjectElement* element) {
                             return BookProject::kindOf(registry, *element).kind == kind.kind;
                         });
}

/// Whether the elements of @p kind in @p project reached the kind's limit
bool limitReached(const BookTypeRegistry& registry, const BookProject& project,
                  const KindRef& kind) {
    return kind.kind->limit > 0 && countOf(registry, project, kind) >= kind.kind->limit;
}

/// Seconds since 1970 in UTC, as the .klh file keeps them
QDateTime now() {
    return QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch(), QTimeZone::utc());
}

/// Folder of the files of @p place, relative to the project: the book's or the Workshop's
QString folderOf(BookPlace place, const ProjectBook* book) {
    if (place == BookPlace::Workshop) {
        return QString::fromLatin1(BookProject::WORKSHOP_FOLDER);
    }
    return book && !book->folder.isEmpty() ? book->folder
                                           : QString::fromLatin1(BookProject::BOOK_FOLDER);
}

/// @p path as the file system tells files apart: without the case of the letters on Windows
/// and macOS
QString fileKey(const QString& path) {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return QDir::cleanPath(path).toCaseFolded();
#else
    return QDir::cleanPath(path);
#endif
}

/// Files of the elements of @p project in @p projectDir, as fileKey() of their absolute
/// paths; the elements whose ids @p skipped has are left out
QSet<QString> fileKeysOf(const BookProject& project, const QString& projectDir,
                         const QSet<QString>& skipped = {}) {
    QSet<QString> keys;
    const QDir dir(projectDir);
    for (const ProjectElement* element : allElements(project)) {
        if (!element->file.isEmpty() && !skipped.contains(element->id)) {
            keys.insert(fileKey(dir.filePath(element->file)));
        }
    }
    return keys;
}

/// Chapter files (.kchapter) in folder @p folder (absolute) whose fileKey() @p used does not
/// have, as absolute paths by name
QStringList unassignedPathsIn(const QString& folder, const QSet<QString>& used) {
    const QDir dir(folder);
    QStringList paths;
    const QFileInfoList entries = dir.entryInfoList({QStringLiteral("*.kchapter")}, QDir::Files,
                                                    QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& entry : entries) {
        const QString path = QDir::cleanPath(entry.absoluteFilePath());
        if (!used.contains(fileKey(path))) {
            paths.append(path);
        }
    }
    return paths;
}

/// A chapter file that no element of @p project and no file of @p projectDir has, for a new
/// element of kind @p kindId in @p folder: <folder>/<kind>_001.kchapter, _002... A file whose
/// versions are still there (ChapterVersions: the file was deleted outside the program) is
/// not new: the new text would get them
QString freeChapterFile(const BookProject& project, const QString& projectDir,
                        const QString& folder, const QString& kindId) {
    static const QRegularExpression notPlain(QStringLiteral("[^A-Za-z0-9_]"));
    QString name = kindId.isEmpty() ? QStringLiteral("chapter") : kindId;
    name.replace(notPlain, QStringLiteral("_"));

    const QDir dir(projectDir);
    for (int number = 1;; ++number) {
        const QString file = QStringLiteral("%1/%2_%3.kchapter")
                                 .arg(folder, name)
                                 .arg(number, 3, 10, QLatin1Char('0'));
        if (!project.hasFile(file) && !QFileInfo::exists(dir.filePath(file)) &&
            !QFileInfo::exists(ChapterVersions::folderOf(projectDir, file))) {
            return file;
        }
    }
}

/// Name of the chapter files of the files of a book outside its text: file_001.kchapter
constexpr QLatin1String BOOK_FILE_NAME("file");

/// Log of the database of a project, which has the changes not yet written to project.db
constexpr QLatin1String DATABASE_LOG("project.db-wal");

/// Largest .klh file that readArchive() reads from an archive; a book's has a few kilobytes
constexpr qsizetype MAX_ARCHIVED_MANIFEST = 16 * 1024 * 1024;

/// Largest file of a card of a package that unpackArchiveCards() unpacks; a card and the SVG
/// files of its icons have a few kilobytes
constexpr qsizetype MAX_ARCHIVED_CARD_FILE = 16 * 1024 * 1024;

/// Whether file @p path of a project, relative to its folder, serves only the project open
/// in this place: its lock, the log files of its database and the database's backups
bool isLocalFile(const QString& path) {
    static const QStringList files{QStringLiteral(".kalahari.lock"), QString(DATABASE_LOG),
                                   QStringLiteral("project.db-shm"),
                                   QStringLiteral("project.db-journal")};
    static const QStringList folders{QStringLiteral(".backups"), QStringLiteral(".kalahari")};
    const QString first = path.section(QLatin1Char('/'), 0, 0);
    return files.contains(path) || (path.contains(QLatin1Char('/')) && folders.contains(first));
}

/// Folder of the backups of the database, in a project's folder and in its archive
constexpr QLatin1String BACKUPS_FOLDER(".backups");

/// Copy the database of the project in folder @p projectDir, with the log of the changes not
/// yet in it, to folder @p to, where the program can write it; a project without a database
/// copies nothing. A book open read-only reads its database there, and nothing is written into
/// its folder.
bool copyDatabase(const QString& projectDir, const QString& to) {
    for (const QString& name : {QStringLiteral("project.db"), QString(DATABASE_LOG)}) {
        const QString from = QDir(projectDir).filePath(name);
        const QString copy = QDir(to).filePath(name);
        if (!QFileInfo::exists(from)) {
            continue;
        }
        if (!QFile::copy(from, copy) ||
            !QFile::setPermissions(copy, QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
            return false;
        }
    }
    return true;
}

/// Whether archive entry @p path is a backup of the database: a file project_*.db in the
/// .backups folder
bool isArchivedBackup(const QString& path) {
    const QString name = path.section(QLatin1Char('/'), 1);
    return path.section(QLatin1Char('/'), 0, 0) == BACKUPS_FOLDER &&
           !name.contains(QLatin1Char('/')) && name.startsWith(QLatin1String("project_")) &&
           name.endsWith(QLatin1String(".db"), Qt::CaseInsensitive);
}

/// Give file @p path the time of its last change @p time
void setModificationTime(const QString& path, const QDateTime& time) {
    QFile file(path);
    if (file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)) {
        file.setFileTime(time, QFileDevice::FileModificationTime);
    }
}

/// Whether archive entry @p path served only the project where it was archived: its lock and
/// the shared memory of its database, which archives of earlier versions have. The log of the
/// database stays, as it may have changes that the database file does not have.
bool isArchivedLocalFile(const QString& path) {
    return path == QLatin1String(".kalahari.lock") || path == QLatin1String("project.db-shm");
}

/// Files of project folder @p projectDir that go to its archive, relative to it, with "/";
/// without file @p skipped (the archive, when it is written to the project's folder)
QStringList archivedFiles(const QString& projectDir, const QString& skipped) {
    QStringList files;
    const QDir dir(projectDir);
    const QString skippedPath = dir.relativeFilePath(QFileInfo(skipped).absoluteFilePath());
    QDirIterator it(projectDir, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = dir.relativeFilePath(it.next());
        if (!isLocalFile(path) && path != skippedPath) {
            files.append(path);
        }
    }
    files.sort();
    return files;
}

/// Path inside the project's folder of archive entry @p name, with "/"; empty for an entry
/// that would land outside the folder (an absolute path, a drive or "..")
QString entryPath(const QString& name) {
    QString path = name;
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));  // archives of earlier versions
    if (path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char(':'))) {
        return QString();
    }
    QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    parts.removeAll(QStringLiteral("."));
    if (parts.contains(QStringLiteral(".."))) {
        return QString();
    }
    return parts.join(QLatin1Char('/'));
}

/// A source of libzip for file @p path; libzip reads the file when the archive is closed
zip_source_t* fileSource(const QString& path, zip_error_t* error) {
#ifdef _WIN32
    // Narrow file names are not Unicode on Windows
    return zip_source_win32w_create(reinterpret_cast<const wchar_t*>(path.utf16()), 0, -1,
                                    error);
#else
    return zip_source_file_create(QFile::encodeName(path).constData(), 0, -1, error);
#endif
}

/// What libzip says went wrong
struct ZipFailure {
    QString text;              ///< Its description, in English
    int zipError = ZIP_ER_OK;  ///< Its error, ZIP_ER_*
    int systemError = 0;       ///< The error of the system (errno); 0 when it has none
};

/// The failure that libzip's @p error describes
ZipFailure failureOf(zip_error_t* error) {
    return {QString::fromUtf8(zip_error_strerror(error)), zip_error_code_zip(error),
            zip_error_system_type(error) == ZIP_ET_SYS ? zip_error_code_system(error) : 0};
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

/// What went wrong when @p file was written
ArchiveProblem::Kind writingKind(const QFileDevice& file) {
    // Qt says that the disk has no room left with ResourceError
    return file.error() == QFileDevice::ResourceError ? ArchiveProblem::Kind::DiskFull
                                                       : ArchiveProblem::Kind::CannotWrite;
}

/// Archive @p path opened with libzip's @p flags; nullptr, with what went wrong in @p failure,
/// when it cannot be opened
zip_t* openZip(const QString& path, int flags, ZipFailure* failure) {
    zip_error_t zipError;
    zip_error_init(&zipError);
    zip_source_t* source = fileSource(path, &zipError);
    zip_t* archive = source ? zip_open_from_source(source, flags, &zipError) : nullptr;
    if (!archive) {
        if (source) {
            zip_source_free(source);
        }
        *failure = failureOf(&zipError);
    }
    zip_error_fini(&zipError);
    return archive;
}

/// Write @p data as the whole of file @p path, which is replaced only once it is written
bool writeWhole(const QString& path, const QByteArray& data) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

}  // namespace

// =============================================================================
// Constructor / Destructor
// =============================================================================

ProjectManager::ProjectManager(QObject* parent)
    : QObject(parent)
{
    Logger::getInstance().info("ProjectManager initialized");
}

ProjectManager::~ProjectManager() {
    // Auto-save on destruction if dirty
    if (m_isDirty && m_project) {
        saveManifest();
    }
    Logger::getInstance().info("ProjectManager destroyed");
}

// =============================================================================
// Project Lifecycle
// =============================================================================

bool ProjectManager::createProject(const QString& parentDir,
                                   const QString& title,
                                   const QString& author,
                                   const QString& language,
                                   bool createSubfolder,
                                   const QString& typeId,
                                   QStringList* problems,
                                   const std::optional<BookSections>& sections) {
    NewProject project;
    project.parentDir = parentDir;
    project.title = title;
    project.author = author;
    project.language = language;
    project.createSubfolder = createSubfolder;
    project.typeId = typeId;
    project.sections = sections;
    return createProject(project, problems);
}

bool ProjectManager::createProject(const NewProject& project, QStringList* problems) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problems](const QStringList& found) {
        for (const QString& problem : found) {
            logger.error("createProject: {}", problem.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return false;
    };

    // What is wrong comes before anything changes: the open project stays open
    const QStringList wrong = newProjectProblems(project);
    if (!wrong.isEmpty()) {
        return fail(wrong);
    }
    if (isProjectOpen() && !closeProject(true)) {
        return fail({QStringLiteral("the open project cannot be closed")});
    }

    const QString projectDir =
        newProjectFolder(project.parentDir, project.title, project.createSubfolder);
    const bool folderExisted = QFileInfo(projectDir).exists();
    const QString manifestPath = createProjectWithoutOpening(project, problems);
    if (manifestPath.isEmpty()) {
        return false;
    }

    QStringList found;
    if (!openProject(manifestPath, &found)) {
        removeNewProject(projectDir, folderExisted);
        found.append(QStringLiteral("the new project cannot be opened"));
        return fail(found);
    }

    logger.info("Project created successfully: {}", manifestPath.toStdString());
    return true;
}

QString ProjectManager::createProjectWithoutOpening(const NewProject& request,
                                                    QStringList* problems) const {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problems](const QStringList& found) {
        for (const QString& problem : found) {
            logger.error("createProject: {}", problem.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return QString();
    };

    const QStringList wrong = newProjectProblems(request);
    if (!wrong.isEmpty()) {
        return fail(wrong);
    }
    // A new book takes its type and kinds from the installed packages, never from the copies
    // of the open book
    const BookTypeRegistry& installed = installedBookTypes();
    const BookTypePackage* type =
        request.typeId.isEmpty() ? nullptr : installed.package(request.typeId);

    const QString projectDir =
        newProjectFolder(request.parentDir, request.title, request.createSubfolder);
    const bool folderExisted = QFileInfo(projectDir).exists();
    if (!QDir().mkpath(projectDir)) {
        return fail({QStringLiteral("%1: the folder cannot be made")
                         .arg(QDir::toNativeSeparators(projectDir))});
    }

    BookProject project;
    project.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    project.created = now();
    project.modified = project.created;
    if (type) {
        project.type = ProjectType{type->id, type->version, {}};
    } else if (request.palette) {
        // A user project has the kinds the writer chose in the palette
        for (const KindRef& kind : request.palette->kinds) {
            project.kinds.append(KindReference{kind.package->id, kind.kind->id});
        }
    } else {
        // ... or, without the palette, the kinds of the base package
        for (const KindRef& kind : installed.allKinds()) {
            if (kind.package->id == QLatin1String(BASE_PACKAGE)) {
                project.kinds.append(KindReference{kind.package->id, kind.kind->id});
            }
        }
    }

    ProjectBook book;
    book.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    book.title = request.title.trimmed();
    book.author = request.author;
    book.language = request.language;
    book.partsLayer = type ? type->partsLayer : false;
    if (request.sections) {
        book.setSections(*request.sections);
    }
    book.folder = QString::fromLatin1(BookProject::BOOK_FOLDER);
    project.books.append(book);
    // The cards start with the fields that the Settings give new books
    giveDefaultCardFields(project);

    QString manifestPath = manifestPathOf(projectDir, request.title);
    logger.info("Creating project at: {}", manifestPath.toStdString());

    // Numbers of the default titles, for each kind: "Chapter 1", "Part I"
    QHash<const ElementKind*, int> numbers;
    const auto newElement = [&project, &numbers, &request](const KindRef& kind) {
        ProjectElement element;
        element.id = project.newElementId();
        element.kind = KindReference{kind.package->id, kind.kind->id};
        element.title = kind.kind->defaultTitle(request.language, ++numbers[kind.kind]);
        if (kind.kind->isCard()) {
            element.card.color = CardColors::next(CardColors::palette(), cardColorsOf(project));
        }
        return element;
    };

    // A text element with the text of its kind's template, put in @p list at @p index
    const auto addText = [&](const KindRef& kind, BookPlace place, QList<ProjectElement>& list,
                             qsizetype index) {
        const ProjectBook& first = project.books.first();
        ProjectElement element = newElement(kind);
        element.file = freeChapterFile(project, projectDir, folderOf(place, &first),
                                       kind.kind->id);
        element.status = QStringLiteral("draft");

        ChapterDocument chapter;
        chapter.setKml(startingText(kind, first));
        chapter.setTitle(element.title);
        chapter.setStatus(element.status);
        const QString path = QDir(projectDir).filePath(element.file);
        if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !chapter.save(path)) {
            return QStringLiteral("%1: the file cannot be written")
                .arg(QDir::toNativeSeparators(path));
        }
        list.insert(index, element);
        return QString();
    };

    // Kinds that open in a window of their own wait until the program has the window
    const auto notYet = [&logger](const KindRef& kind) {
        logger.debug("createProject: The book does not start with {}, which the program cannot "
                     "open yet",
                     kind.reference().toStdString());
    };

    if (type) {
        // The elements a book of the type starts with, in the order of the type
        for (const StartElement& start : installed.startElements(type->id)) {
            if (!start.kind || start.kind.kind->form != ElementForm::Text) {
                notYet(start.kind);
                continue;
            }
            QList<ProjectElement>& list = project.elementsIn(start.place);
            const QString problem = addText(start.kind, start.place, list, list.size());
            if (!problem.isEmpty()) {
                removeNewProject(projectDir, folderExisted);
                return fail({problem});
            }
        }
    } else if (request.palette) {
        // The elements the writer chose: the groups first, so that the text elements that can
        // be inside them go into them
        struct MadeGroup {
            BookPlace place;
            QString id;
            QString kindId;
        };
        QList<MadeGroup> groups;
        for (const StartElement& start : request.palette->elements) {
            if (start.kind.kind->form != ElementForm::Group) {
                continue;
            }
            QList<ProjectElement>& list = project.elementsIn(start.place);
            const ProjectElement group = newElement(start.kind);
            list.insert(BookProject::newIndexIn(installed, list, start.kind), group);
            groups.append(MadeGroup{start.place, group.id, start.kind.kind->id});
        }
        for (const StartElement& start : request.palette->elements) {
            if (start.kind.kind->form == ElementForm::Window) {
                notYet(start.kind);
                continue;
            }
            if (start.kind.kind->form != ElementForm::Text) {
                continue;  // a group, made above
            }
            // The first group of its place that can have it, unless it stands at the start or
            // at the end of the place
            QList<ProjectElement>* list = &project.elementsIn(start.place);
            if (start.kind.kind->position == KindPosition::Any) {
                const auto group = std::find_if(
                    groups.cbegin(), groups.cend(), [&start](const MadeGroup& made) {
                        return made.place == start.place &&
                               start.kind.kind->allowsInside(made.kindId);
                    });
                if (group != groups.cend()) {
                    list = &project.findElement(group->id)->elements;
                }
            }
            const QString problem = addText(start.kind, start.place, *list,
                                            BookProject::newIndexIn(installed, *list,
                                                                    start.kind));
            if (!problem.isEmpty()) {
                removeNewProject(projectDir, folderExisted);
                return fail({problem});
            }
        }
    }

    // The book keeps the cards of the packages it uses, so that it shows its type where the
    // program does not have it
    const PackageCardsUpdate cards = PackageCards::update(projectDir, project, installed);
    if (!cards.problems.isEmpty()) {
        removeNewProject(projectDir, folderExisted);
        return fail(cards.problems);
    }

    if (!project.save(manifestPath)) {
        removeNewProject(projectDir, folderExisted);
        return fail({QStringLiteral("%1: the file cannot be written")
                         .arg(QDir::toNativeSeparators(manifestPath))});
    }
    return manifestPath;
}

QStringList ProjectManager::newProjectProblems(const NewProject& project) const {
    QStringList problems;
    if (safeFileName(project.title).isEmpty()) {
        problems.append(QStringLiteral("the book has no title"));
    }

    if (!project.typeId.isEmpty()) {
        const BookTypePackage* type = installedBookTypes().package(project.typeId);
        if (!type) {
            problems.append(
                QStringLiteral("the book type %1 is not installed").arg(project.typeId));
        } else if (type->role != PackageRole::Type) {
            problems.append(QStringLiteral("%1 is not a book type").arg(project.typeId));
        }
        if (project.palette) {
            problems.append(QStringLiteral("a book of a type takes no palette"));
        }
    } else if (project.palette) {
        // The kinds of the palette, and its elements of these kinds, each in a place the kind
        // allows
        if (project.palette->kinds.isEmpty()) {
            problems.append(QStringLiteral("the project has no kinds"));
        }
        for (const KindRef& kind : project.palette->kinds) {
            if (!kind || !kind.package) {
                problems.append(QStringLiteral("a kind of the palette is not installed"));
            }
        }
        for (const StartElement& start : project.palette->elements) {
            if (!start.kind || !start.kind.package) {
                problems.append(QStringLiteral("an element of the palette has no kind"));
                continue;
            }
            const auto& kinds = project.palette->kinds;
            const bool ofProject =
                std::any_of(kinds.cbegin(), kinds.cend(), [&start](const KindRef& kind) {
                    return kind.kind == start.kind.kind;
                });
            if (!ofProject) {
                problems.append(QStringLiteral("%1 is not a kind of the project")
                                    .arg(start.kind.reference()));
            } else if (!start.kind.kind->allows(start.place)) {
                problems.append(QStringLiteral("%1 cannot be in %2")
                                    .arg(start.kind.reference(), bookPlaceName(start.place)));
            }
        }
    }

    // The project's folder must be new or empty
    const QString projectDir =
        newProjectFolder(project.parentDir, project.title, project.createSubfolder);
    if (!projectDir.isEmpty() && !canHoldNewProject(projectDir)) {
        problems.append(QStringLiteral("%1: the folder exists and is not empty")
                            .arg(QDir::toNativeSeparators(projectDir)));
    }
    return problems;
}

void ProjectManager::removeNewProject(const QString& projectDir, bool folderExisted) {
    QDir(projectDir).removeRecursively();
    if (folderExisted) {
        QDir().mkpath(projectDir);
    }
}

QString ProjectManager::newProjectFolder(const QString& parentDir, const QString& title,
                                         bool createSubfolder) {
    const QString fileName = safeFileName(title);
    if (fileName.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(createSubfolder ? QDir(parentDir).filePath(fileName) : parentDir);
}

QString ProjectManager::manifestPathOf(const QString& projectDir, const QString& title) {
    return QDir(projectDir).filePath(safeFileName(title) +
                                     QLatin1String(BookProject::FILE_EXTENSION));
}

bool ProjectManager::canHoldNewProject(const QString& folder) {
    const QFileInfo info(folder);
    return !info.exists() || (info.isDir() && QDir(folder).isEmpty());
}

QStringList ProjectManager::projectFileProblems(const QString& manifestPath) {
    const QFileInfo manifestInfo(manifestPath);
    if (!manifestInfo.isFile()) {
        return {QStringLiteral("%1: the file does not exist").arg(manifestInfo.fileName())};
    }
    if (manifestInfo.suffix().compare(QStringLiteral("klh"), Qt::CaseInsensitive) != 0) {
        return {QStringLiteral("%1: not a .klh file").arg(manifestInfo.fileName())};
    }
    QStringList problems;
    if (!BookProject::load(manifestPath, problems) && problems.isEmpty()) {
        problems.append(QStringLiteral("%1: cannot be read").arg(manifestInfo.fileName()));
    }
    return problems;
}

OpenFailure ProjectManager::openFailure(const QString& manifestPath, QStringList* problems) {
    const QFileInfo manifestInfo(manifestPath);
    const QStringList found = projectFileProblems(manifestPath);
    if (problems) {
        problems->append(found);
    }
    if (!found.isEmpty()) {
        if (!manifestInfo.isFile()) {
            return OpenFailure::Missing;
        }
        if (manifestInfo.suffix().compare(QStringLiteral("klh"), Qt::CaseInsensitive) != 0) {
            return OpenFailure::NotBook;
        }
        if (BookProject::isNewerFormatFile(manifestPath)) {
            return OpenFailure::Newer;
        }
        return BookProject::isOlderFormatFile(manifestPath) ? OpenFailure::Older
                                                             : OpenFailure::Unreadable;
    }

    // Another copy of the program that runs on this computer has the book open
    if (ProjectLock::isHeldByOther(manifestInfo.absolutePath())) {
        if (problems) {
            problems->append(QStringLiteral("%1: the book is open in another program that is "
                                            "running (%2)")
                                 .arg(manifestInfo.fileName(),
                                      QDir::toNativeSeparators(
                                          ProjectLock::lockFilePath(manifestInfo.absolutePath()))));
        }
        return OpenFailure::OpenElsewhere;
    }
    return OpenFailure::None;
}

bool ProjectManager::openProject(const QString& manifestPath, QStringList* problems) {
    auto& logger = Logger::getInstance();
    const QFileInfo manifestInfo(manifestPath);

    QStringList found;
    const auto fail = [this, &logger, &found, problems](OpenFailure failure,
                                                        const QString& problem) {
        m_lastOpenFailure = failure;
        if (!problem.isEmpty()) {
            found.append(problem);
        }
        for (const QString& line : found) {
            logger.error("openProject: {}", line.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return false;
    };
    m_lastOpenFailure = OpenFailure::None;

    // The file is read, and the lock of the book looked at, before the open project is
    // closed, so the open project stays open when the book cannot be opened
    if (const OpenFailure failure = openFailure(manifestPath, &found);
        failure != OpenFailure::None) {
        return fail(failure, QString());
    }

    // Close any existing project first
    if (isProjectOpen() && !closeProject(true)) {
        return fail(OpenFailure::CloseFailed, QStringLiteral("the open project cannot be closed"));
    }

    // Read again: closing saved the open project, which can be this one
    logger.info("Opening project: {}", manifestPath.toStdString());
    std::optional<BookProject> project = BookProject::load(manifestPath, found);
    if (!project) {
        return fail(OpenFailure::Unreadable, QString());
    }
    // A spinner that waits for the book turns between the steps of the opening (test of 24.11)
    BusyPulse::beat();

    // The book works with the packages the program has; without one of them it can only be
    // read, and nothing is written into its folder: no lock, no database, no backups
    const BookTypeRegistry& installed = installedBookTypes();
    const QStringList missing = project->missingPackages(installed);
    const bool readOnly = !missing.isEmpty();

    // OpenSpec #00041: Acquire project lock
    const QString projectDir = manifestInfo.absolutePath();
    if (!readOnly) {
        m_projectLock = std::make_unique<ProjectLock>(projectDir);
        if (!m_projectLock->tryAcquire()) {
            m_projectLock.reset();
            return fail(OpenFailure::OpenElsewhere,
                        QStringLiteral("%1: the book is open in another program that is running")
                            .arg(manifestInfo.fileName()));
        }
    }

    // OpenSpec #00041: Open project database; of a book open read-only, a copy of it
    QString databaseDir = projectDir;
    if (readOnly) {
        m_databaseCopy = std::make_unique<QTemporaryDir>();
        if (!m_databaseCopy->isValid() || !copyDatabase(projectDir, m_databaseCopy->path())) {
            m_databaseCopy.reset();
            return fail(OpenFailure::Database,
                        QStringLiteral("project.db: the database of the book cannot be read"));
        }
        databaseDir = m_databaseCopy->path();
    }
    m_database = std::make_unique<ProjectDatabase>();
    if (!m_database->open(databaseDir)) {
        const QString error = m_database->lastError();
        m_database.reset();
        m_databaseCopy.reset();
        if (m_projectLock) {
            m_projectLock->release();
            m_projectLock.reset();
        }
        return fail(OpenFailure::Database,
                    QStringLiteral("project.db: the database of the book cannot be opened%1")
                        .arg(error.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(error)));
    }
    if (!readOnly) {
        m_backupManager = std::make_unique<BackupManager>(projectDir);
    }
    BusyPulse::beat();

    m_project = std::make_unique<BookProject>(std::move(*project));
    m_currentBook.clear();
    m_manifestPath = std::filesystem::path(manifestInfo.absoluteFilePath().toStdWString());
    m_projectPath = m_manifestPath.parent_path();

    m_missingPackages = missing;
    if (readOnly) {
        logger.warn("The book is open read-only: the program does not have its packages {}, "
                    "or has them without kinds it uses",
                    m_missingPackages.join(QStringLiteral(", ")).toStdString());
    } else {
        // The cards of its packages, for a computer without them; a card that cannot be
        // written leaves the book as it was
        const PackageCardsUpdate cards = PackageCards::update(projectDir, *m_project, installed);
        for (const QString& problem : cards.problems) {
            logger.warn("openProject: {}", problem.toStdString());
        }
        BusyPulse::beat();

        // The .klh file names the newest version of the type the book was opened with
        if (std::optional<ProjectType>& named = m_project->type) {
            const BookTypePackage* type = installed.package(named->id);
            if (type && PackageCards::isNewer(type->version, named->version)) {
                const QString previous = named->version;
                named->version = type->version;
                if (!m_project->save(manifestPath)) {
                    named->version = previous;
                    logger.warn("openProject: The version of the type cannot be saved in {}",
                                manifestInfo.fileName().toStdString());
                }
            }
        }

        // The materials of a book saved before the kinds of materials get theirs
        convertOldMaterials();
    }
    m_packageCards = PackageCards::readAll(projectDir, *m_project);
    BusyPulse::beat();

    loadElementStates();

    // The dictionary of the book; one that cannot be read is not written over
    QString dictionaryProblem;
    m_bookDictionaryRead = m_bookDictionary.load(bookDictionaryPath(), &dictionaryProblem);
    if (!m_bookDictionaryRead) {
        logger.warn("openProject: The dictionary of the book cannot be read: {}",
                    dictionaryProblem.toStdString());
    }

    // Set state
    m_isDirty = false;
    setWorkMode(WorkMode::ProjectMode);

    logger.info("Project opened successfully: {}",
                book() ? book()->title.toStdString() : std::string());
    m_cardNames.reset();
    emit bookDictionaryChanged();
    emit projectOpened(toQString(m_projectPath));

    return true;
}

bool ProjectManager::convertOlderBook(const QString& manifestPath, QString* copyPath,
                                      QStringList* otherFiles, QStringList* problems) const {
    auto& logger = Logger::getInstance();
    const QFileInfo manifestInfo(manifestPath);
    const QString name = manifestInfo.fileName();

    QStringList found;
    const auto fail = [&logger, &found, problems](const QString& problem) {
        if (!problem.isEmpty()) {
            found.append(problem);
        }
        for (const QString& line : found) {
            logger.error("convertOlderBook: {}", line.toStdString());
        }
        if (problems) {
            problems->append(found);
        }
        return false;
    };

    QFile file(manifestPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("%1: cannot be read").arg(name));
    }
    const QByteArray data = file.readAll();
    file.close();
    const QJsonDocument document = QJsonDocument::fromJson(data);
    if (!document.isObject() || !BookProject::isOlderFormat(document.object())) {
        return fail(QStringLiteral("%1: not a book of an older version of Kalahari").arg(name));
    }
    const QString projectDir = manifestInfo.absolutePath();
    if (ProjectLock::isHeldByOther(projectDir)) {
        const QString lock = QDir::toNativeSeparators(ProjectLock::lockFilePath(projectDir));
        return fail(QStringLiteral("%1: the book is open in another program that is running (%2)")
                        .arg(name, lock));
    }

    OldBookConversion conversion =
        OldBookConversion::convert(document.object(), projectDir, installedBookTypes());
    found.append(conversion.problems);
    if (!conversion.project) {
        return fail(QString());
    }

    // The old file stays beside the new one as it was read; the new one replaces it in one step
    const QString copy = OldBookConversion::copyPathFor(manifestPath);
    const QString cannotCopy = QStringLiteral("%1: the copy of the old file cannot be made (%2)")
                                   .arg(name, QDir::toNativeSeparators(copy));
    if (!QFile::copy(manifestPath, copy)) {
        return fail(cannotCopy);
    }
    QFile copied(copy);
    const bool same = copied.open(QIODevice::ReadOnly) && copied.readAll() == data;
    copied.close();
    if (!same) {
        QFile::remove(copy);
        return fail(cannotCopy);
    }
    if (!conversion.project->save(manifestPath)) {
        QFile::remove(copy);
        return fail(QStringLiteral("%1: cannot be saved").arg(name));
    }

    logger.info("Converted the book {} to format {}; the old file is in {}",
                manifestPath.toStdString(), BookProject::FORMAT, copy.toStdString());
    if (!conversion.otherFiles.isEmpty()) {
        logger.info("Elements among the files of the book outside its text: {}",
                    conversion.otherFiles.join(QStringLiteral(", ")).toStdString());
    }
    if (copyPath) {
        *copyPath = copy;
    }
    if (otherFiles) {
        *otherFiles = conversion.otherFiles;
    }
    return true;
}

bool ProjectManager::closeProject(bool promptSave) {
    if (!isProjectOpen()) {
        return true; // Nothing to close
    }

    if (promptSave && m_isDirty) {
        Logger::getInstance().info("Auto-saving project before close");
        saveManifest();
    }

    Logger::getInstance().info("Closing project: {}", toQString(m_manifestPath).toStdString());
    emit projectAboutToClose();

    // OpenSpec #00041: Backup and close database
    if (m_backupManager && m_database && m_database->isOpen()) {
        // The copy of project.db alone has everything: what the database's log still holds
        // goes into the file first
        if (!m_database->checkpoint()) {
            Logger::getInstance().warn("closeProject: The database log cannot be written to "
                                       "project.db, so its backup can miss the last changes");
        }
        // Where the Folders page of the Settings says, and as many copies as it says
        const auto& settings = SettingsManager::getInstance();
        m_backupManager->setCommonFolder(
            QString::fromStdString(settings.get<std::string>(BackupManager::FOLDER_SETTING)),
            m_project ? m_project->id : QString());
        m_backupManager->createBackup();
        m_backupManager->rotateBackups(
            std::max(1, settings.get<int>(BackupManager::COUNT_SETTING)));
    }
    if (m_database) {
        m_database->close();
        m_database.reset();
    }
    m_databaseCopy.reset();
    m_backupManager.reset();

    // OpenSpec #00041: Release project lock
    if (m_projectLock) {
        m_projectLock->release();
        m_projectLock.reset();
    }

    // Clear state
    m_project.reset();
    m_currentBook.clear();
    m_missingPackages.clear();
    m_packageCards.clear();
    m_elementStates.clear();
    m_bookDictionary.clear();
    m_bookDictionaryRead = false;
    m_projectPath.clear();
    m_manifestPath.clear();
    m_isDirty = false;

    setWorkMode(WorkMode::NoDocument);
    m_cardNames.reset();
    emit bookDictionaryChanged();
    emit projectClosed();

    return true;
}

bool ProjectManager::saveManifest() {
    if (!m_project || m_manifestPath.empty()) {
        Logger::getInstance().error("saveManifest: No project open");
        return false;
    }
    if (refusesChange("saveManifest")) {
        return false;
    }

    Logger::getInstance().debug("Saving manifest to: {}", toQString(m_manifestPath).toStdString());

    const QDateTime previous = m_project->modified;
    m_project->modified = now();
    if (!m_project->save(getManifestPath())) {
        m_project->modified = previous;
        return false;
    }

    setDirty(false);
    Logger::getInstance().info("Manifest saved successfully");
    emit projectChanged();
    return true;
}

bool ProjectManager::isProjectOpen() const {
    return m_workMode == WorkMode::ProjectMode && m_project != nullptr;
}

bool ProjectManager::isReadOnly() const {
    return m_project != nullptr && !m_missingPackages.isEmpty();
}

bool ProjectManager::canChange() const {
    return isProjectOpen() && !isReadOnly();
}

const QStringList& ProjectManager::missingPackages() const {
    return m_missingPackages;
}

const PackageCard* ProjectManager::packageCard(const QString& packageId) const {
    const auto it = m_packageCards.constFind(packageId);
    return it != m_packageCards.constEnd() ? &it.value() : nullptr;
}

bool ProjectManager::refusesChange(const char* what) const {
    if (!isReadOnly()) {
        return false;
    }
    Logger::getInstance().warn("{}: The book is open read-only; it does not change", what);
    return true;
}

// =============================================================================
// Paths
// =============================================================================

QString ProjectManager::getProjectPath() const {
    if (m_projectPath.empty()) return QString();
    return toQString(m_projectPath);
}

QString ProjectManager::getManifestPath() const {
    if (m_manifestPath.empty()) return QString();
    return toQString(m_manifestPath);
}

QString ProjectManager::imagesBaseFolder() const {
    const QString root = getProjectPath();
    return root.isEmpty() ? QString() : QDir(root).filePath(folderOf(BookPlace::Main, book()));
}

QString ProjectManager::filePathOf(const ProjectElement& element) const {
    if (element.file.isEmpty() || m_projectPath.empty()) {
        return QString();
    }
    return QDir::cleanPath(QDir(getProjectPath()).filePath(element.file));
}

// =============================================================================
// State Accessors
// =============================================================================

WorkMode ProjectManager::getWorkMode() const {
    return m_workMode;
}

BookProject* ProjectManager::project() {
    return m_project.get();
}

const BookProject* ProjectManager::project() const {
    return m_project.get();
}

ProjectBook* ProjectManager::book() {
    const qsizetype current = currentBookIndex();
    return current >= 0 ? &m_project->books[current] : nullptr;
}

const ProjectBook* ProjectManager::book() const {
    const qsizetype current = currentBookIndex();
    return current >= 0 ? &m_project->books.at(current) : nullptr;
}

qsizetype ProjectManager::currentBookIndex() const {
    if (!m_project || m_project->books.isEmpty()) {
        return -1;
    }
    return std::max<qsizetype>(m_project->bookIndex(m_currentBook), 0);
}

bool ProjectManager::setCurrentBook(const QString& bookId) {
    if (!m_project || m_project->bookIndex(bookId) < 0) {
        return false;
    }
    if (book()->id != bookId) {
        m_currentBook = bookId;
        emit currentBookChanged();
    }
    return true;
}

bool ProjectManager::isSeries() const {
    return m_project && m_project->books.size() > 1;
}

const ProjectBook* ProjectManager::bookOf(const QString& elementId) const {
    const qsizetype index = m_project ? m_project->bookIndexOf(elementId) : -1;
    return index >= 0 ? &m_project->books.at(index) : nullptr;
}

bool ProjectManager::isDirty() const {
    return m_isDirty;
}

void ProjectManager::setDirty(bool dirty) {
    if (m_isDirty != dirty) {
        m_isDirty = dirty;
        emit dirtyStateChanged(dirty);
    }
}

// =============================================================================
// Book Types
// =============================================================================

const BookTypeRegistry& ProjectManager::bookTypes() const {
    return installedBookTypes();
}

namespace {

/// The packages of book types and kinds installed with the program, the same for every book
/// window
BookTypeRegistry& installedRegistry() {
    static BookTypeRegistry registry;
    return registry;
}

/// Whether installedRegistry() was loaded
bool& installedLoaded() {
    static bool loaded = false;
    return loaded;
}

}  // namespace

const BookTypeRegistry& ProjectManager::installedBookTypes() {
    BookTypeRegistry& registry = installedRegistry();
    if (!installedLoaded()) {
        installedLoaded() = true;
        const QString folder = ResourcePaths::getInstance().getBookTypesDir();
        if (folder.isEmpty()) {
            Logger::getInstance().warn("Book types: the resources folder was not found");
        }
        registry.load(folder.isEmpty() ? QStringList{} : QStringList{folder});
    }
    return registry;
}

void ProjectManager::loadBookTypes(const QStringList& folders) {
    installedRegistry().load(folders);
    installedLoaded() = true;
}

KindRef ProjectManager::kindOf(const ProjectElement& element) const {
    return BookProject::kindOf(bookTypes(), element);
}

ElementForm ProjectManager::formOf(const ProjectElement& element) const {
    return BookProject::formOf(bookTypes(), element);
}

QString ProjectManager::statusOf(const ProjectElement& element) {
    return element.status.isEmpty() ? QStringLiteral("draft") : element.status;
}

bool ProjectManager::isTextStatus(const QString& status) {
    return textStatuses().contains(status);
}

QList<KindRef> ProjectManager::kindsFor(BookPlace place, const QString& groupId) const {
    QList<KindRef> kinds;
    if (!m_project) {
        return kinds;
    }
    const BookTypeRegistry& registry = bookTypes();
    QList<KindRef> offered;
    if (groupId.isEmpty()) {
        offered = m_project->kindsIn(registry, place);
    } else if (const ProjectElement* group = m_project->findElement(groupId)) {
        offered = m_project->kindsInside(registry, group->kind.kindId);
    }
    for (const KindRef& kind : offered) {
        if (kind && !limitReached(registry, *m_project, kind)) {
            kinds.append(kind);
        }
    }
    return kinds;
}

QList<KindRef> ProjectManager::textKindsFor(BookPlace place, const QString& groupId) const {
    QList<KindRef> kinds = kindsFor(place, groupId);
    kinds.removeIf([](const KindRef& kind) { return kind.kind->form != ElementForm::Text; });
    return kinds;
}

KindRef ProjectManager::chapterKindFor(BookPlace place, const QString& groupId) const {
    const QList<KindRef> kinds = textKindsFor(place, groupId);
    if (kinds.isEmpty()) {
        return {};
    }
    const std::optional<ProjectType> projectType = m_project ? m_project->type : std::nullopt;
    if (projectType) {
        const BookTypeRegistry& registry = bookTypes();
        if (const BookTypePackage* type = registry.package(projectType->id)) {
            const KindRef primary = registry.findKind(type->id, type->primaryKind);
            for (const KindRef& kind : kinds) {
                if (kind.kind == primary.kind) {
                    return kind;
                }
            }
        }
    }
    return kinds.first();
}

KindRef ProjectManager::partKind() const {
    for (const KindRef& kind : kindsFor(BookPlace::Main)) {
        if (kind.kind->form == ElementForm::Group) {
            return kind;
        }
    }
    return {};
}

KindRef ProjectManager::mainTextKind() const {
    if (!m_project) {
        return {};
    }
    const BookTypeRegistry& registry = bookTypes();
    if (const std::optional<ProjectType>& projectType = m_project->type) {
        if (const BookTypePackage* type = registry.package(projectType->id)) {
            if (const KindRef primary = registry.findKind(type->id, type->primaryKind)) {
                return primary;
            }
        }
    }
    for (const KindRef& kind : m_project->kindsIn(registry, BookPlace::Main)) {
        if (kind.kind->form == ElementForm::Text) {
            return kind;
        }
    }
    return {};
}

QString ProjectManager::defaultTitle(const KindRef& kind) const {
    if (!m_project || !kind) {
        return QString();
    }
    const ProjectBook* first = book();
    const int number = static_cast<int>(countOf(bookTypes(), *m_project, kind)) + 1;
    return kind.kind->defaultTitle(first ? first->language : QString(), number);
}

// =============================================================================
// Elements
// =============================================================================

ProjectElement* ProjectManager::findElement(const QString& elementId) {
    return m_project ? m_project->findElement(elementId) : nullptr;
}

const ProjectElement* ProjectManager::findElement(const QString& elementId) const {
    return m_project ? m_project->findElement(elementId) : nullptr;
}

const ProjectElement* ProjectManager::elementWithFile(const QString& path) const {
    if (!m_project || path.isEmpty()) {
        return nullptr;
    }
    // QFileInfo compares the files themselves when they are on the disk
    const QFileInfo file(path);
    for (const ProjectElement* element : allElements(*m_project)) {
        if (!element->file.isEmpty() && QFileInfo(filePathOf(*element)) == file) {
            return element;
        }
    }
    return nullptr;
}

QString ProjectManager::addElement(const KindRef& kind, const QString& title, BookPlace place,
                                   const QString& groupId, qsizetype index,
                                   const QStringList& takeInside,
                                   const std::optional<QString>& text, const QString& status) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("addElement: No project is open");
        return QString();
    }
    if (refusesChange("addElement")) {
        return QString();
    }
    if (!status.isEmpty() && !isTextStatus(status)) {
        logger.error("addElement: {} is not a status of text elements", status.toStdString());
        return QString();
    }

    // The project as it was comes back when the change cannot be saved. It shares its lists
    // with the project until they change, so it is taken before any pointer into them.
    const BookProject previous = *m_project;

    // The place the writer chose, or the place of its kind
    const ElementPlace at =
        index < 0 ? newPlaceOf(kind, place, groupId) : ElementPlace{place, groupId, index};
    QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (!list) {
        return QString();
    }
    // A window kind of a module: the module writes its new file (IWindowEditorProvider)
    const std::shared_ptr<IWindowEditorProvider> windowEditor =
        kind.kind->form == ElementForm::Window ? windowEditorProvider(kind.kind->editor)
                                               : nullptr;
    // A spread is the program's own (spread.h): it needs no module
    const bool spread = kind.kind->form == ElementForm::Window &&
                        kind.kind->editor == QLatin1String(SpreadData::EDITOR);
    if (kind.kind->form == ElementForm::Window && !windowEditor && !spread) {
        logger.error("addElement: Elements of {} open in a window that the program does not "
                     "have yet",
                     kind.reference().toStdString());
        return QString();
    }
    // Nothing goes before the title page
    if (!BookProject::canBeAt(bookTypes(), *list, kind, at.index)) {
        logger.error("addElement: An element of {} cannot be at place {} of its list",
                     kind.reference().toStdString(), at.index);
        return QString();
    }

    // Only a group takes elements inside it: elements of the content of its part of the book,
    // which has no groups, each once, and only those that can be inside it
    const QList<ProjectElement>& partElements = m_project->elementsIn(place, currentBookIndex());
    const QList<const ProjectElement*> content =
        takeInside.isEmpty() ? QList<const ProjectElement*>()
                             : BookProject::contentOf(bookTypes(), partElements);
    for (const QString& insideId : takeInside) {
        const auto inside =
            std::find_if(content.cbegin(), content.cend(), [&insideId](const ProjectElement* e) {
                return e->id == insideId;
            });
        const KindRef insideKind = inside != content.cend() ? kindOf(**inside) : KindRef{};
        if (kind.kind->form != ElementForm::Group || !insideKind ||
            !insideKind.kind->allowsInside(kind.kind->id) || takeInside.count(insideId) > 1) {
            logger.error("addElement: {} cannot go inside a new element of {}",
                         insideId.toStdString(), kind.reference().toStdString());
            return QString();
        }
    }

    ProjectElement element;
    element.id = m_project->newElementId();
    element.kind = KindReference{kind.package->id, kind.kind->id};
    element.title = title;
    if (kind.kind->isCard()) {
        element.card.color = newCardColor();
    }
    if (kind.kind->form == ElementForm::Text) {
        element.file = newChapterFile(kind, place);
        element.status = status.isEmpty() ? QStringLiteral("draft") : status;
        // The text given, else the text of the kind's template
        QString kml = text.value_or(QString());
        if (!text && book()) {
            kml = startingText(kind, *book());
        }
        if (!writeChapterFile(element, kml)) {
            m_elementStates.remove(element.id);
            return QString();
        }
    } else if (spread) {
        // A spread has no file: its settings are in the .klh file, the new ones as the
        // Settings say
        element.spread = SpreadData::ofSettings();
        element.status = status.isEmpty() ? QStringLiteral("draft") : status;
    } else if (windowEditor) {
        element.file =
            newMaterialFile(kind.kind->id + QLatin1Char('.') + windowEditor->fileSuffix());
        const QString path = filePathOf(element);
        if (!QDir().mkpath(QFileInfo(path).absolutePath()) ||
            !writeWhole(path, windowEditor->newFile())) {
            logger.error("addElement: Cannot write {}", path.toStdString());
            QFile::remove(path);
            return QString();
        }
    }

    const auto restore = [this, &previous, &element]() {
        *m_project = previous;
        if (!element.file.isEmpty()) {
            QFile::remove(filePathOf(element));
        }
        m_elementStates.remove(element.id);
    };

    // The elements it takes go inside it in order; it still goes before the element that was
    // at its place, whose list can lose the elements it takes. The groups stay where they are,
    // but their lists can move in memory.
    qsizetype insertAt = at.index;
    if (!takeInside.isEmpty()) {
        QString beforeId;
        for (qsizetype i = at.index; i < list->size() && beforeId.isEmpty(); ++i) {
            if (!takeInside.contains(list->at(i).id)) {
                beforeId = list->at(i).id;
            }
        }
        for (const QString& insideId : takeInside) {
            element.elements.append(*m_project->takeElement(insideId));
        }
        list = at.groupId.isEmpty() ? &m_project->elementsIn(place, currentBookIndex())
                                    : &m_project->findElement(at.groupId)->elements;
        insertAt = list->size();
        for (qsizetype i = 0; i < list->size(); ++i) {
            if (list->at(i).id == beforeId) {
                insertAt = i;
            }
        }
    }

    list->insert(insertAt, element);
    if (!saveManifest()) {
        restore();
        return QString();
    }

    logger.info("addElement: Added '{}' ({}, id: {}) with {} elements inside it",
                title.toStdString(), kind.reference().toStdString(), element.id.toStdString(),
                takeInside.size());
    sayIfCard(kind, element.id);
    return element.id;
}

bool ProjectManager::canAdd(const KindRef& kind) {
    return kind && !kind.kind->retired &&
           (kind.kind->form != ElementForm::Window || kind.kind->isMaterial() ||
            kind.kind->editor == QLatin1String(SpreadData::EDITOR) ||
            windowEditorProvider(kind.kind->editor) != nullptr);
}

std::optional<ElementPlace> ProjectManager::newPlaceAfter(const QString& elementId,
                                                          const KindRef& kind) const {
    if (!m_project || !kind) {
        return std::nullopt;
    }
    const std::optional<ElementPlace> at = m_project->placeOf(elementId);
    if (!at) {
        return std::nullopt;
    }
    const QList<KindRef> kinds = kindsFor(at->place, at->groupId);
    if (std::none_of(kinds.cbegin(), kinds.cend(),
                     [&kind](const KindRef& offered) { return offered.kind == kind.kind; })) {
        return std::nullopt;
    }
    const ProjectElement* group = at->groupId.isEmpty() ? nullptr : findElement(at->groupId);
    const qsizetype bookIndex = std::max<qsizetype>(m_project->bookIndexOf(elementId), 0);
    const QList<ProjectElement>& list =
        group != nullptr ? group->elements : m_project->elementsIn(at->place, bookIndex);

    // A prologue or an epilogue goes where its kind goes
    ElementPlace after{at->place, at->groupId, at->index + 1};
    if (kind.kind->position != KindPosition::Any) {
        after.index = newIndexIn(list, kind);
        return after;
    }
    // Any other kind before the elements of the end that it would follow
    const BookTypeRegistry& registry = bookTypes();
    const auto closes = [&registry](const ProjectElement& element) {
        const KindRef elementKind = BookProject::kindOf(registry, element);
        return elementKind && elementKind.kind->position == KindPosition::End;
    };
    while (after.index > 0 && closes(list.at(after.index - 1))) {
        --after.index;
    }
    return after;
}

QString ProjectManager::newMaterialFile(const QString& sourcePath) const {
    if (!m_project) {
        return QString();
    }
    // "map.jpg", "map_2.jpg"...; a name without a base name or a suffix is numbered at its end
    const QFileInfo source(sourcePath);
    QString base = source.completeBaseName();
    QString suffix = source.suffix();
    if (base.isEmpty()) {
        base = source.fileName();
        suffix.clear();
    }
    const QString folder = folderOf(BookPlace::Workshop, book());
    const QSet<QString> used = fileKeysOf(*m_project, getProjectPath());
    const QDir dir(getProjectPath());
    for (int number = 1;; ++number) {
        QString name = number == 1 ? base : QStringLiteral("%1_%2").arg(base).arg(number);
        if (!suffix.isEmpty()) {
            name += QLatin1Char('.') + suffix;
        }
        const QString file = folder + QLatin1Char('/') + name;
        const QString path = dir.filePath(file);
        if (!used.contains(fileKey(path)) && !QFileInfo::exists(path)) {
            return file;
        }
    }
}

QString ProjectManager::addMaterial(const QString& sourcePath, const KindRef& kind,
                                    const QString& title) {
    NewMaterial material;
    material.title = title;
    material.filePath = sourcePath;
    return addMaterial(material, kind);
}

QString ProjectManager::addMaterial(const NewMaterial& material, const KindRef& kind) {
    auto& logger = Logger::getInstance();
    if (refusesChange("addMaterial")) {
        return QString();
    }
    QList<ProjectElement>* list = listForNew(kind, BookPlace::Workshop, QString());
    if (!list) {
        return QString();
    }
    if (!kind.kind->isMaterial()) {
        logger.error("addMaterial: {} is not a kind of materials", kind.reference().toStdString());
        return QString();
    }
    const bool copy = !material.filePath.isEmpty();
    if (copy) {
        const QFileInfo source(material.filePath);
        if (!source.isFile() || !source.isReadable()) {
            logger.error("addMaterial: {} is not a file that can be read",
                         material.filePath.toStdString());
            return QString();
        }
    }

    ProjectElement element;
    element.id = m_project->newElementId();
    element.kind = KindReference{kind.package->id, kind.kind->id};
    element.title = material.title;
    element.url = material.url;
    element.cover = material.cover;
    element.publishing = material.publishing;
    element.description = material.description;
    element.source = material.source;
    element.quote = material.quote;
    element.bookId = volumeOfNew(element);
    const QString role = LinkRoles::suggestedFor(kind.kind->id);
    for (const QString& link : material.links) {
        if (element.linkTo(link) == nullptr && m_project->hasLinkTarget(link)) {
            element.links << ElementLink{link, role, 0, {}, {}, {}};
        }
    }
    QString target;
    if (copy || !material.data.isEmpty()) {
        element.file = newMaterialFile(copy ? material.filePath : material.fileName);
        target = filePathOf(element);
        const bool written = QDir().mkpath(QFileInfo(target).absolutePath()) &&
                             (copy ? QFile::copy(material.filePath, target)
                                   : writeWhole(target, material.data));
        if (!written) {
            logger.error("addMaterial: Cannot write {}", target.toStdString());
            QFile::remove(target);
            return QString();
        }
    }

    const qsizetype at = newIndexIn(*list, kind);
    list->insert(at, element);
    if (!saveManifest()) {
        list->removeAt(at);
        if (!target.isEmpty()) {
            QFile::remove(target);
        }
        return QString();
    }

    logger.info("addMaterial: Added '{}' (file: {}, address: {}, id: {})",
                material.title.toStdString(), element.file.toStdString(),
                element.url.toStdString(), element.id.toStdString());
    if (!element.links.isEmpty()) {
        emit linksChanged();
    }
    if (!material.source.isEmpty() || !material.quote.isEmpty()) {
        emit sourcesChanged();
    }
    return element.id;
}

bool ProjectManager::setMaterialCopy(const QString& elementId, const QByteArray& data,
                                     const QString& fileName) {
    auto& logger = Logger::getInstance();
    if (refusesChange("setMaterialCopy")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (!element || !element->file.isEmpty()) {
        logger.warn("setMaterialCopy: {} is no element without a file", elementId.toStdString());
        return false;
    }
    element->file = newMaterialFile(fileName);
    const QString target = filePathOf(*element);
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !writeWhole(target, data) ||
        !saveManifest()) {
        logger.error("setMaterialCopy: Cannot write {}", target.toStdString());
        element->file.clear();
        QFile::remove(target);
        return false;
    }
    logger.info("setMaterialCopy: {} has its copy in {}", elementId.toStdString(),
                target.toStdString());
    return true;
}

bool ProjectManager::isBookFile(const QString& elementId) const {
    return m_project && m_project->isBookFile(elementId);
}

QString ProjectManager::addBookFile(const QString& title) {
    auto& logger = Logger::getInstance();
    ProjectBook* current = book();
    if (!current) {
        logger.error("addBookFile: No project is open");
        return QString();
    }
    if (refusesChange("addBookFile")) {
        return QString();
    }

    ProjectElement file;
    file.id = m_project->newElementId();
    file.title = title;
    file.file = newBookFile();
    if (!writeChapterFile(file, QString())) {
        m_elementStates.remove(file.id);
        return QString();
    }
    current->files.append(file);
    if (!saveManifest()) {
        current->files.removeLast();
        QFile::remove(filePathOf(file));
        m_elementStates.remove(file.id);
        return QString();
    }

    logger.info("addBookFile: Added '{}' (id: {}) as {}", title.toStdString(),
                file.id.toStdString(), file.file.toStdString());
    return file.id;
}

qsizetype ProjectManager::newIndexIn(const QList<ProjectElement>& elements,
                                     const KindRef& kind) const {
    return BookProject::newIndexIn(bookTypes(), elements, kind);
}

ElementPlace ProjectManager::newPlaceOf(const KindRef& kind, BookPlace place,
                                        const QString& groupId) const {
    ElementPlace at{place, groupId, 0};
    if (!m_project || !kind) {
        return at;
    }
    const ProjectElement* group = groupId.isEmpty() ? nullptr : findElement(groupId);
    if (!groupId.isEmpty() && !group) {
        return at;
    }
    const QList<ProjectElement>& list =
        group != nullptr ? group->elements : m_project->elementsIn(place, currentBookIndex());
    at.index = newIndexIn(list, kind);

    // In the body: before the elements that close it, also when they end a part
    if (place != BookPlace::Main || group || kind.kind->position != KindPosition::Any ||
        kind.kind->form == ElementForm::Group) {
        return at;
    }
    const QList<const ProjectElement*> closing = BookProject::closingElementsOf(bookTypes(), list);
    const std::optional<ElementPlace> first =
        closing.isEmpty() ? std::nullopt : m_project->placeOf(closing.first()->id);
    if (!first) {
        return at;
    }
    if (first->groupId.isEmpty()) {
        at.index = first->index;
        return at;
    }
    const QList<KindRef> kinds = kindsFor(place, first->groupId);
    const bool fits = std::any_of(kinds.cbegin(), kinds.cend(), [&kind](const KindRef& offered) {
        return offered.kind == kind.kind;
    });
    return fits ? *first : at;
}

QString ProjectManager::addFile(const QString& sourcePath, bool copy, const KindRef& kind,
                                const QString& title, BookPlace place, const QString& groupId,
                                qsizetype index) {
    auto& logger = Logger::getInstance();
    if (refusesChange("addFile")) {
        return QString();
    }

    // The place the writer chose, or the place of its kind
    const ElementPlace at =
        index < 0 ? newPlaceOf(kind, place, groupId) : ElementPlace{place, groupId, index};
    QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (!list) {
        return QString();
    }
    if (kind.kind->form != ElementForm::Text) {
        logger.error("addFile: {} is not a kind of text", kind.reference().toStdString());
        return QString();
    }
    if (at.index > list->size()) {
        logger.error("addFile: The list has no place {}", at.index);
        return QString();
    }
    const StandaloneFile::Type fileType = StandaloneFile::typeOf(sourcePath);
    if (fileType == StandaloneFile::Type::Unsupported) {
        logger.error("addFile: {} is neither a chapter nor a text file",
                     sourcePath.toStdString());
        return QString();
    }

    ProjectElement element;
    element.id = m_project->newElementId();
    element.kind = KindReference{kind.package->id, kind.kind->id};
    element.title = title;
    element.file = newChapterFile(kind, place);
    element.status = QStringLiteral("draft");
    const QString target = filePathOf(element);

    bool written = false;
    if (fileType == StandaloneFile::Type::PlainText) {
        // Its lines become the chapter's paragraphs (the line end of the last line is not a
        // line of the text, see readTextFile())
        if (std::optional<TextFileContent> content = readTextFile(sourcePath)) {
            written = writeChapterFile(element, editor::ClipboardHandler::textToKml(content->text));
        }
    } else if (QDir().mkpath(QFileInfo(target).absolutePath()) &&
               QFile::copy(sourcePath, target)) {
        // The chapter keeps its notes and its status
        if (std::optional<ChapterDocument> chapter = ChapterDocument::load(target)) {
            m_elementStates[element.id].notes = chapter->notes();
            if (textStatuses().contains(chapter->status())) {
                element.status = chapter->status();
            }
            written = writeChapterFile(element, std::nullopt);
        }
    }

    if (written) {
        list->insert(at.index, element);
        if (!saveManifest()) {
            list->removeAt(at.index);
            written = false;
        }
    }
    if (!written) {
        logger.error("addFile: Cannot add {} as {}", sourcePath.toStdString(),
                     target.toStdString());
        QFile::remove(target);
        m_elementStates.remove(element.id);
        return QString();
    }

    // Moving the file leaves only the chapter
    if (!copy && !QFile::remove(sourcePath)) {
        logger.warn("addFile: The chapter was added, but {} could not be removed",
                    sourcePath.toStdString());
    }

    logger.info("addFile: Added {} as '{}' ({}, id: {})", sourcePath.toStdString(),
                title.toStdString(), kind.reference().toStdString(), element.id.toStdString());
    return element.id;
}

bool ProjectManager::renameElement(const QString& elementId, const QString& title) {
    if (refusesChange("renameElement")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (!element) {
        Logger::getInstance().warn("renameElement: Element not found: {}",
                                   elementId.toStdString());
        return false;
    }
    const QString previous = element->title;
    element->title = title;
    if (!saveManifest()) {
        element->title = previous;
        return false;
    }
    // The chapter file has the title too
    if (stateOf(elementId) && !writeChapterFile(*element, std::nullopt)) {
        Logger::getInstance().warn("renameElement: The title of {} is not in its chapter file",
                                   elementId.toStdString());
    }
    emit elementRenamed(elementId);
    return true;
}

bool ProjectManager::setSections(const BookSections& sections) {
    ProjectBook* current = book();
    if (!current) {
        Logger::getInstance().warn("setSections: No project is open");
        return false;
    }
    if (refusesChange("setSections")) {
        return false;
    }
    const BookSections previous = current->sections();
    const QJsonObject previousExtra = current->sectionNamesExtra;
    current->setSections(sections);
    if (!saveManifest()) {
        current->setSections(previous);
        current->sectionNamesExtra = previousExtra;
        return false;
    }
    return true;
}

std::optional<BookCaptions> ProjectManager::bookCaptions() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->captions : std::nullopt;
}

bool ProjectManager::setBookCaptions(const BookCaptions& captions) {
    ProjectBook* current = book();
    if (!current) {
        Logger::getInstance().warn("setBookCaptions: No project is open");
        return false;
    }
    if (refusesChange("setBookCaptions")) {
        return false;
    }
    if (current->captions == captions) {
        return true;
    }
    const std::optional<BookCaptions> previous = current->captions;
    current->captions = captions;
    if (!saveManifest()) {
        current->captions = previous;
        return false;
    }
    emit bookCaptionsChanged();
    return true;
}

std::optional<BookFootnotes> ProjectManager::bookFootnotes() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->footnotes : std::nullopt;
}

bool ProjectManager::setBookFootnotes(const BookFootnotes& footnotes) {
    ProjectBook* current = book();
    if (!current) {
        Logger::getInstance().warn("setBookFootnotes: No project is open");
        return false;
    }
    if (refusesChange("setBookFootnotes")) {
        return false;
    }
    if (current->footnotes == footnotes) {
        return true;
    }
    const std::optional<BookFootnotes> previous = current->footnotes;
    current->footnotes = footnotes;
    if (!saveManifest()) {
        current->footnotes = previous;
        return false;
    }
    emit bookFootnotesChanged();
    return true;
}

bool ProjectManager::setBookName(const QString& name) {
    ProjectBook* current = book();
    if (!current) {
        Logger::getInstance().warn("setBookName: No project is open");
        return false;
    }
    if (refusesChange("setBookName")) {
        return false;
    }
    const QString previous = current->name;
    current->name = name.trimmed();
    if (!saveManifest()) {
        current->name = previous;
        return false;
    }
    return true;
}

bool ProjectManager::setWorkshopName(const QString& name) {
    if (!m_project) {
        Logger::getInstance().warn("setWorkshopName: No project is open");
        return false;
    }
    if (refusesChange("setWorkshopName")) {
        return false;
    }
    const QString previous = m_project->workshop.name;
    m_project->workshop.name = name.trimmed();
    if (!saveManifest()) {
        m_project->workshop.name = previous;
        return false;
    }
    return true;
}

bool ProjectManager::setWorkshopGrouped(bool grouped) {
    if (!m_project) {
        Logger::getInstance().warn("setWorkshopGrouped: No project is open");
        return false;
    }
    if (refusesChange("setWorkshopGrouped")) {
        return false;
    }
    const bool previous = m_project->workshop.grouped;
    m_project->workshop.grouped = grouped;
    if (!saveManifest()) {
        m_project->workshop.grouped = previous;
        return false;
    }
    return true;
}

std::optional<ProjectElement> ProjectManager::removeElement(const QString& elementId) {
    if (!m_project || refusesChange("removeElement")) {
        return std::nullopt;
    }
    qsizetype index = -1;
    QList<ProjectElement>* list = m_project->listOf(elementId, &index);
    if (!list) {
        Logger::getInstance().warn("removeElement: Element not found: {}",
                                   elementId.toStdString());
        return std::nullopt;
    }
    ProjectElement element = list->takeAt(index);
    QList<const ProjectElement*> removed{&element};
    appendAll(element.elements, removed);

    // The links to the element and to the elements inside it go with it, and so do the
    // portraits of cards that are their pictures
    QSet<QString> removedIds;
    for (const ProjectElement* gone : removed) {
        removedIds.insert(gone->id);
    }
    const Unlinked unlinked = unlinkRemoved(*m_project, removedIds);

    if (!saveManifest()) {
        relink(*m_project, unlinked);
        list->insert(index, element);
        return std::nullopt;
    }

    // The program forgets the element and the elements inside it; their files stay
    bool linksGone = !unlinked.links.isEmpty();
    for (const ProjectElement* gone : removed) {
        m_elementStates.remove(gone->id);
        linksGone = linksGone || !gone->links.isEmpty();
    }
    Logger::getInstance().info("removeElement: Removed '{}' (id: {})",
                               element.title.toStdString(), elementId.toStdString());
    releaseCardNames(removedIds);
    if (linksGone) {
        emit linksChanged();
    }
    for (const auto& card : unlinked.portraits) {
        emit cardChanged(card.first);
    }
    return element;
}

QStringList ProjectManager::filesOf(const ProjectElement& element) const {
    QList<const ProjectElement*> inside{&element};
    appendAll(element.elements, inside);
    QSet<QString> ids;
    for (const ProjectElement* each : inside) {
        ids.insert(each->id);
    }
    // Files that other elements have too stay
    const QSet<QString> elsewhere =
        m_project ? fileKeysOf(*m_project, getProjectPath(), ids) : QSet<QString>();

    QStringList files;
    QSet<QString> listed;
    for (const ProjectElement* each : inside) {
        const QString path = filePathOf(*each);
        if (path.isEmpty() || !QFileInfo(path).isFile()) {
            continue;
        }
        const QString key = fileKey(path);
        if (!elsewhere.contains(key) && !listed.contains(key)) {
            files.append(path);
            listed.insert(key);
        }
    }
    return files;
}

QStringList ProjectManager::unassignedFolders() const {
    QStringList folders;
    if (!m_project) {
        return folders;
    }
    // The folders of the books of a series, then the folder of the Workshop
    const QDir projectDir(getProjectPath());
    QStringList relative;
    for (const ProjectBook& each : m_project->books) {
        relative.append(folderOf(BookPlace::Main, &each));
    }
    relative.append(folderOf(BookPlace::Workshop, nullptr));
    for (const QString& name : relative) {
        const QString folder = QDir::cleanPath(projectDir.filePath(name));
        if (std::none_of(folders.cbegin(), folders.cend(), [&folder](const QString& listed) {
                return fileKey(listed) == fileKey(folder);
            })) {
            folders.append(folder);
        }
    }
    return folders;
}

QStringList ProjectManager::unassignedPaths() const {
    QStringList paths;
    if (!m_project) {
        return paths;
    }
    const QSet<QString> used = fileKeysOf(*m_project, getProjectPath());
    for (const QString& folder : unassignedFolders()) {
        paths.append(unassignedPathsIn(folder, used));
    }
    return paths;
}

QList<UnassignedFile> ProjectManager::unassignedFiles() const {
    QList<UnassignedFile> unassigned;
    const QDir projectDir(getProjectPath());
    for (const QString& path : unassignedPaths()) {
        UnassignedFile file;
        file.file = projectDir.relativeFilePath(path);
        if (const std::optional<ChapterDocument> chapter = ChapterDocument::load(path)) {
            file.title = chapter->title();
        }
        unassigned.append(file);
    }
    return unassigned;
}

bool ProjectManager::listsAsUnassigned(const QString& path) const {
    const QFileInfo info(path);
    // As unassignedPathsIn() finds them: hidden files are left out
    if (info.suffix().compare(QStringLiteral("kchapter"), Qt::CaseInsensitive) != 0 ||
        info.isHidden()) {
        return false;
    }
    const QString folder = fileKey(info.absolutePath());
    const QStringList folders = unassignedFolders();
    return std::any_of(folders.cbegin(), folders.cend(),
                       [&folder](const QString& each) { return fileKey(each) == folder; });
}

QString ProjectManager::addUnassignedFile(const QString& file, const KindRef& kind,
                                          const QString& title, BookPlace place,
                                          const QString& groupId, qsizetype index) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("addUnassignedFile: No project is open");
        return QString();
    }
    if (refusesChange("addUnassignedFile")) {
        return QString();
    }

    // One of unassignedFiles()
    const QString relative = QDir::cleanPath(file);
    const QString path = QDir::cleanPath(QDir(getProjectPath()).filePath(relative));
    const QStringList unassigned = unassignedPaths();
    if (relative.isEmpty() || QDir::isAbsolutePath(relative) ||
        std::none_of(unassigned.cbegin(), unassigned.cend(), [&path](const QString& free) {
            return fileKey(free) == fileKey(path);
        })) {
        logger.error("addUnassignedFile: {} is not a chapter file of the book or the Workshop "
                     "that no element has",
                     file.toStdString());
        return QString();
    }
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        logger.error("addUnassignedFile: {} cannot be read", path.toStdString());
        return QString();
    }

    // The place the writer chose, or the place of its kind
    const ElementPlace at =
        index < 0 ? newPlaceOf(kind, place, groupId) : ElementPlace{place, groupId, index};
    QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (!list) {
        return QString();
    }
    if (kind.kind->form != ElementForm::Text) {
        logger.error("addUnassignedFile: {} is not a kind of text",
                     kind.reference().toStdString());
        return QString();
    }
    // Nothing goes before the title page
    if (!BookProject::canBeAt(bookTypes(), *list, kind, at.index)) {
        logger.error("addUnassignedFile: An element of {} cannot be at place {} of its list",
                     kind.reference().toStdString(), at.index);
        return QString();
    }

    // The element keeps the status of the file
    ProjectElement element;
    element.id = m_project->newElementId();
    element.kind = KindReference{kind.package->id, kind.kind->id};
    element.title = title;
    element.file = relative;
    element.status = textStatuses().contains(chapter->status()) ? chapter->status()
                                                                 : QStringLiteral("draft");
    list->insert(at.index, element);
    if (!saveManifest()) {
        list->removeAt(at.index);
        return QString();
    }

    // ... and its notes; the file takes the title
    ElementState& state = m_elementStates[element.id];
    state.notes = chapter->notes();
    state.words = chapter->wordTally();
    state.scenes = scenesWith(chapter->kml(), state.words);
    if (!writeChapterFile(element, std::nullopt)) {
        logger.warn("addUnassignedFile: The title of {} is not in its chapter file",
                    element.id.toStdString());
    }

    logger.info("addUnassignedFile: Added {} as '{}' ({}, id: {})", file.toStdString(),
                title.toStdString(), kind.reference().toStdString(), element.id.toStdString());
    return element.id;
}

bool ProjectManager::moveElement(const QString& elementId, qsizetype index) {
    if (!m_project || refusesChange("moveElement")) {
        return false;
    }
    qsizetype from = -1;
    QList<ProjectElement>* list = m_project->listOf(elementId, &from);
    if (!list || index < 0 || index >= list->size()) {
        Logger::getInstance().warn("moveElement: Cannot move {} to place {}",
                                   elementId.toStdString(), index);
        return false;
    }
    if (from == index) {
        return true;
    }
    // Nothing goes before the title page; the list without the element has its new place
    QList<ProjectElement> without = *list;
    without.removeAt(from);
    if (!BookProject::canBeAt(bookTypes(), without, kindOf(list->at(from)), index)) {
        Logger::getInstance().warn("moveElement: {} cannot be at place {} of its list",
                                   elementId.toStdString(), index);
        return false;
    }
    list->move(from, index);
    if (!saveManifest()) {
        list->move(index, from);
        return false;
    }
    return true;
}

QList<ElementPlace> ProjectManager::movePlacesOf(const QString& elementId) const {
    return m_project ? m_project->movePlacesOf(bookTypes(), elementId) : QList<ElementPlace>{};
}

bool ProjectManager::canMoveTo(const QString& elementId, const ElementPlace& to,
                               const QString& bookId) const {
    return (bookId.isEmpty() ? movePlacesOf(elementId) : movePlacesIn(elementId, bookId))
        .contains(to);
}

bool ProjectManager::moveElementTo(const QString& elementId, const ElementPlace& to,
                                   const QString& bookId) {
    auto& logger = Logger::getInstance();
    if (refusesChange("moveElementTo")) {
        return false;
    }
    const std::optional<ElementPlace> from =
        m_project ? m_project->placeOf(elementId) : std::nullopt;
    if (!from) {
        logger.warn("moveElementTo: The project has no element {}", elementId.toStdString());
        return false;
    }
    const QString otherBook = otherBookThan(elementId, bookId);
    if (*from == to && otherBook.isEmpty()) {
        return true;  // It is there
    }
    const std::string where = to.groupId.isEmpty() ? bookPlaceName(to.place).toStdString()
                                                   : to.groupId.toStdString();

    // The project as it was comes back when the change cannot be saved
    const BookProject previous = *m_project;
    if (!m_project->moveElementTo(bookTypes(), elementId, to, otherBook)) {
        logger.warn("moveElementTo: {} cannot go to place {} of {}", elementId.toStdString(),
                    to.index, where);
        return false;
    }
    if (!saveManifest()) {
        *m_project = previous;
        return false;
    }
    logger.info("moveElementTo: Moved {} to place {} of {}", elementId.toStdString(), to.index,
                where);
    return true;
}

qsizetype ProjectManager::startIndexOf(const QString& elementId) const {
    qsizetype from = -1;
    const QList<ProjectElement>* list =
        m_project ? std::as_const(*m_project).listOf(elementId, &from) : nullptr;
    if (!list) {
        return -1;
    }
    const auto isOfStart = [this](const ProjectElement& element) {
        const KindRef kind = kindOf(element);
        return kind && kind.kind->position == KindPosition::Start;
    };
    const KindRef own = kindOf(list->at(from));
    if (own && own.kind->first) {
        return 0;
    }
    // After the title page, and after the other elements of the kinds of the start that open
    // the list
    QList<ProjectElement> without = *list;
    without.removeAt(from);
    qsizetype index = BookProject::afterOpeningOf(bookTypes(), without);
    if (isOfStart(list->at(from))) {
        return index;
    }
    while (index < without.size() && isOfStart(without.at(index))) {
        ++index;
    }
    return index;
}

qsizetype ProjectManager::endIndexOf(const QString& elementId) const {
    qsizetype from = -1;
    const QList<ProjectElement>* list =
        m_project ? std::as_const(*m_project).listOf(elementId, &from) : nullptr;
    if (!list) {
        return -1;
    }
    const auto isOfEnd = [this](const ProjectElement& element) {
        const KindRef kind = kindOf(element);
        return kind && kind.kind->position == KindPosition::End;
    };
    const qsizetype last = list->size() - 1;
    if (isOfEnd(list->at(from))) {
        return last;
    }
    // The title page stays first
    const KindRef own = kindOf(list->at(from));
    if (own && own.kind->first) {
        return from;
    }
    // Before the other elements of the kinds of the end that close the list
    qsizetype index = last;
    for (qsizetype i = last; i >= 0; --i) {
        if (i == from) {
            continue;
        }
        if (!isOfEnd(list->at(i))) {
            break;
        }
        --index;
    }
    return index;
}

bool ProjectManager::setStatus(const QString& elementId, const QString& status) {
    if (refusesChange("setStatus")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    // A spread has a status too, kept in the .klh file only
    const bool spread = element != nullptr && isSpread(*element);
    if ((element == nullptr) || ((stateOf(elementId) == nullptr) && !spread) || !textStatuses().contains(status) ||
        isBookFile(elementId)) {
        Logger::getInstance().warn("setStatus: Cannot set the status {} of {}",
                                   status.toStdString(), elementId.toStdString());
        return false;
    }
    const QString previous = element->status;
    element->status = status;
    if (!saveManifest()) {
        element->status = previous;
        return false;
    }
    // The .klh file has the status; the chapter file keeps a copy
    if (!spread && !writeChapterFile(*element, std::nullopt)) {
        Logger::getInstance().warn("setStatus: The status of {} is not in its chapter file",
                                   elementId.toStdString());
    }
    return true;
}

bool ProjectManager::isSpread(const ProjectElement& element) const {
    const KindRef kind = kindOf(element);
    return kind && kind.kind->form == ElementForm::Window &&
           kind.kind->editor == QLatin1String(SpreadData::EDITOR);
}

bool ProjectManager::setSpread(const QString& elementId, const SpreadData& spread) {
    if (refusesChange("setSpread")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (element == nullptr || !isSpread(*element)) {
        Logger::getInstance().warn("setSpread: Not a spread: {}", elementId.toStdString());
        return false;
    }
    SpreadData data = spread.normalized();
    if (element->spread) {
        data.extra = element->spread->extra;  // the fields of later versions stay
    }
    if (element->spread == data) {
        return true;
    }
    const std::optional<SpreadData> previous = element->spread;
    element->spread = data;
    if (!saveManifest()) {
        element->spread = previous;
        return false;
    }
    emit spreadChanged(elementId);
    return true;
}

SpreadData ProjectManager::spreadOf(const ProjectElement& element) {
    return element.spread.value_or(SpreadData{});
}

bool ProjectManager::setFirstPage(const QString& elementId, PageStart start) {
    if (refusesChange("setFirstPage")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (!element || !stateOf(elementId) || isBookFile(elementId)) {
        Logger::getInstance().warn("setFirstPage: Not a text element: {}",
                                   elementId.toStdString());
        return false;
    }
    if (element->firstPage == start) {
        return true;
    }
    const PageStart before = element->firstPage;
    element->firstPage = start;
    if (!saveManifest()) {
        element->firstPage = before;
        return false;
    }
    return true;
}

PageStart ProjectManager::pageStartOf(const ProjectElement& element) const {
    return resolvedPageStart(element.firstPage, kindPageStartOf(element), PageStart::Auto);
}

PageStart ProjectManager::kindPageStartOf(const ProjectElement& element) const {
    const KindRef kind = kindOf(element);
    const PageStart texts = textsStartFromName(
        QString::fromStdString(SettingsManager::getInstance().get<std::string>(TEXTS_START_KEY)));
    return resolvedPageStart(PageStart::Auto, kind ? kind.kind->firstPage : PageStart::Auto,
                             texts);
}

QString ProjectManager::notes(const QString& elementId) const {
    // An element without a chapter file keeps them in the .klh file
    const ProjectElement* element = findElement(elementId);
    if (element && (element->file.isEmpty() || formOf(*element) != ElementForm::Text)) {
        return element->description;
    }
    return m_elementStates.value(elementId).notes;
}

bool ProjectManager::setNotes(const QString& elementId, const QString& notes) {
    if (refusesChange("setNotes")) {
        return false;
    }
    const ProjectElement* element = findElement(elementId);
    if (!element) {
        Logger::getInstance().warn("setNotes: Element not found: {}", elementId.toStdString());
        return false;
    }
    // An element without a chapter file keeps them in the .klh file
    if (!stateOf(elementId)) {
        return setDescription(elementId, notes);
    }
    const QString previous = m_elementStates.value(elementId).notes;
    if (previous == notes) {
        return true;
    }
    m_elementStates[elementId].notes = notes;
    if (!writeChapterFile(*element, std::nullopt)) {
        m_elementStates[elementId].notes = previous;
        return false;
    }
    return true;
}

bool ProjectManager::isMaterial(const ProjectElement& element) const {
    const KindRef kind = kindOf(element);
    return kind && kind.kind->isMaterial();
}

bool ProjectManager::changeDetails(const char* what, const QString& elementId,
                                   const std::function<void(ProjectElement&)>& change) {
    if (refusesChange(what)) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (!element) {
        Logger::getInstance().warn("{}: Element not found: {}", what, elementId.toStdString());
        return false;
    }
    const ProjectElement previous = *element;
    change(*element);
    if (*element == previous) {
        return true;
    }
    if (!saveManifest()) {
        *element = previous;
        return false;
    }
    return true;
}

bool ProjectManager::setDescription(const QString& elementId, const QString& description) {
    const ProjectElement* element = findElement(elementId);
    // The short description of a card is shown with its data
    const bool card = element != nullptr && isCard(*element) && element->description != description;
    const bool saved =
        changeDetails("setDescription", elementId, [&description](ProjectElement& each) {
            each.description = description;
        });
    if (saved && card) {
        emit cardChanged(elementId);
    }
    return saved;
}

bool ProjectManager::setPlot(const QString& elementId, const QString& description,
                             const ElementPlot& plot) {
    // Only the texts of a book have a plot: chapters, a prologue, scenes...
    const ProjectElement* element = findElement(elementId);
    const std::optional<ElementPlace> place =
        element != nullptr ? m_project->placeOf(elementId) : std::nullopt;
    if (element != nullptr && (!place || place->place == BookPlace::Workshop ||
                               formOf(*element) != ElementForm::Text)) {
        Logger::getInstance().warn("setPlot: Not a text of a book: {}", elementId.toStdString());
        return false;
    }
    return changeDetails("setPlot", elementId, [&description, &plot](ProjectElement& each) {
        each.description = description;
        each.plot = plot;
    });
}

QList<KmlScene> ProjectManager::scenesOf(const QString& elementId,
                                         const std::optional<QString>& kml) const {
    const ProjectElement* element = findElement(elementId);
    const std::optional<ElementPlace> place =
        element != nullptr ? m_project->placeOf(elementId) : std::nullopt;
    if (!place || place->place == BookPlace::Workshop || formOf(*element) != ElementForm::Text) {
        return {};
    }
    QList<KmlScene> scenes = kml ? ChapterDocument::kmlScenes(*kml)
                                 : m_elementStates.value(elementId).scenes;
    if (scenes.isEmpty()) {
        scenes.append(KmlScene());  // no file yet: one empty scene
    }
    scenes.first().plot = element->plot.opening;
    return scenes;
}

const ProjectElement* ProjectManager::bookTextOf(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || formOf(*element) != ElementForm::Text) {
        return nullptr;
    }
    const std::optional<ElementPlace> place = m_project->placeOf(elementId);
    return place && place->place != BookPlace::Workshop ? element : nullptr;
}

bool ProjectManager::canWriteText(const char* what, const ProjectElement& element) const {
    if (refusesChange(what)) {
        return false;
    }
    if (m_elementStates.value(element.id).dirty) {
        Logger::getInstance().warn("{}: '{}' has changes its file does not have", what,
                                   element.title.toStdString());
        return false;
    }
    return true;
}

bool ProjectManager::writeText(const ProjectElement& element, const QString& kml) {
    if (!writeChapterFile(element, kml)) {
        return false;
    }
    if (ElementState* state = stateOf(element.id); state != nullptr && state->loaded) {
        state->content = kml;
    }
    return true;
}

bool ProjectManager::setScenePlot(const QString& elementId, int scene, const ScenePlot& plot) {
    const ProjectElement* element = bookTextOf(elementId);
    if (element == nullptr || scene < 0) {
        Logger::getInstance().warn("setScenePlot: No scene {} of a text of a book: {}", scene,
                                   elementId.toStdString());
        return false;
    }
    if (scene == 0) {
        ElementPlot changed = element->plot;
        changed.opening = plot;
        return changeDetails("setScenePlot", elementId,
                             [&changed](ProjectElement& each) { each.plot = changed; });
    }
    if (!canWriteText("setScenePlot", *element)) {
        return false;
    }
    const QString changed = ChapterDocument::withScenePlot(chapterText(elementId), scene, plot);
    if (changed.isEmpty()) {
        Logger::getInstance().warn("setScenePlot: '{}' has no scene {}",
                                   element->title.toStdString(), scene);
        return false;
    }
    return writeText(*element, changed);
}

bool ProjectManager::setSceneText(const QString& elementId, const SceneText& text) {
    const ProjectElement* element = bookTextOf(elementId);
    if (element == nullptr) {
        Logger::getInstance().warn("setSceneText: Not a text of a book: {}",
                                   elementId.toStdString());
        return false;
    }
    if (!canWriteText("setSceneText", *element)) {
        return false;
    }
    if (chapterText(elementId) != text.kml && !writeText(*element, text.kml)) {
        return false;
    }
    if (element->plot.opening == text.opening) {
        return true;
    }
    ElementPlot changed = element->plot;
    changed.opening = text.opening;
    return changeDetails("setSceneText", elementId,
                         [&changed](ProjectElement& each) { each.plot = changed; });
}

bool ProjectManager::setFields(const QString& elementId, const QList<ElementField>& fields) {
    const ProjectElement* element = findElement(elementId);
    // The own fields of a card are shown with its data
    const bool card = element != nullptr && isCard(*element) && element->fields != fields;
    const bool saved = changeDetails(
        "setFields", elementId, [&fields](ProjectElement& each) { each.fields = fields; });
    if (saved && card) {
        emit cardChanged(elementId);
    }
    return saved;
}

bool ProjectManager::setLinks(const QString& elementId, const QList<ElementLink>& links) {
    if (!m_project) {
        Logger::getInstance().warn("setLinks: No project is open");
        return false;
    }
    const QList<ElementLink> kept = linksToKeep(elementId, links);
    const ProjectElement* element = findElement(elementId);
    const bool changed = element != nullptr && element->links != kept;
    const bool saved = changeDetails("setLinks", elementId,
                                     [&kept](ProjectElement& each) { each.links = kept; });
    if (saved && changed) {
        emit linksChanged();
    }
    return saved;
}

QList<ElementLink> ProjectManager::linksToKeep(const QString& elementId,
                                               const QList<ElementLink>& links) const {
    // A card has several relations with another card, each once
    const ProjectElement* element = findElement(elementId);
    const bool card = element != nullptr && isCard(*element);
    QList<ElementLink> kept;
    for (const ElementLink& link : links) {
        const ProjectElement* target = findElement(link.to);
        const bool relation = card && target != nullptr && isCard(*target);
        const bool known =
            std::any_of(kept.cbegin(), kept.cend(), [&link, relation](const ElementLink& each) {
                return each.to == link.to && (!relation || each.role == link.role);
            });
        if (link.to != elementId && !known && m_project->hasLinkTarget(link.to)) {
            kept << link;
        }
    }
    return kept;
}

bool ProjectManager::linkParagraph(const QString& linkedId, const QString& elementId,
                                   int paragraph, const QString& paragraphText,
                                   const QString& role) {
    const ProjectElement* element = findElement(linkedId);
    if (element == nullptr || findElement(elementId) == nullptr || paragraph <= 0) {
        return false;
    }
    QList<ElementLink> links = element->links;
    auto had = std::find_if(links.begin(), links.end(),
                            [&elementId](const ElementLink& link) { return link.to == elementId; });
    if (had == links.end()) {
        links.append(newLink(linkedId, elementId));
        had = std::prev(links.end());
    }
    had->paragraph = paragraph;
    had->excerpt = LinkRoles::excerptOf(paragraphText);
    had->role = role;
    return setLinks(linkedId, links);
}

bool ProjectManager::unlinkParagraph(const QString& linkedId, const QString& elementId) {
    const ProjectElement* element = findElement(linkedId);
    const ElementLink* had = element != nullptr ? element->linkTo(elementId) : nullptr;
    if (had == nullptr) {
        return false;
    }
    QList<ElementLink> links = element->links;
    for (ElementLink& link : links) {
        if (link.to == elementId) {
            link.paragraph = 0;
            link.excerpt.clear();
        }
    }
    return setLinks(linkedId, links);
}

bool ProjectManager::setLinks(const QString& elementId, const QStringList& targets) {
    const ProjectElement* element = findElement(elementId);
    QList<ElementLink> links;
    for (const QString& target : targets) {
        const ElementLink* had = element != nullptr ? element->linkTo(target) : nullptr;
        links << (had != nullptr ? *had : newLink(elementId, target));
    }
    return setLinks(elementId, links);
}

ElementLink ProjectManager::newLink(const QString& linkedId, const QString& target) const {
    ElementLink link;
    link.to = target;
    const ProjectElement* element = findElement(linkedId);
    const KindRef kind = element != nullptr ? kindOf(*element) : KindRef();
    const ProjectElement* other = findElement(target);
    if (!kind) {
        return link;
    }
    if (kind.kind->isMaterial()) {
        link.role = LinkRoles::suggestedFor(kind.kind->id);
    } else if (kind.kind->isCard() && (other == nullptr || !isCard(*other))) {
        // A card in a chapter
        link.role = LinkRoles::suggestedForCard(*kind.kind);
    }
    return link;
}

QStringList ProjectManager::paragraphsOf(const QString& elementId) const {
    const std::optional<QString> kml = textKmlOf(elementId);
    const QString text = kml ? ChapterDocument::kmlToPlainText(*kml) : QString();
    return text.isEmpty() ? QStringList() : text.split(QLatin1Char('\n'));
}

std::optional<QString> ProjectManager::textKmlOf(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return std::nullopt;
    }
    const auto state = m_elementStates.constFind(elementId);
    if (state != m_elementStates.cend() && state->loaded) {
        return state->content;
    }
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(filePathOf(*element));
    if (!chapter) {
        return std::nullopt;
    }
    return chapter->kml();
}

bool ProjectManager::setRotation(const QString& elementId, int rotation) {
    if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270) {
        Logger::getInstance().warn("setRotation: {} is not 0, 90, 180 or 270", rotation);
        return false;
    }
    return changeDetails("setRotation", elementId,
                         [rotation](ProjectElement& element) { element.rotation = rotation; });
}

bool ProjectManager::setCover(const QString& elementId, const CoverData& cover) {
    return changeDetails("setCover", elementId,
                         [&cover](ProjectElement& element) { element.cover = cover; });
}

KindRef ProjectManager::clippingKind() const {
    return bookTypes().findKind(QString::fromLatin1(BASE_PACKAGE),
                                QString::fromLatin1(Clippings::KIND));
}

bool ProjectManager::isClipping(const ProjectElement& element) {
    return element.kind.packageId == QLatin1String(BASE_PACKAGE) &&
           element.kind.kindId == QLatin1String(Clippings::KIND);
}

QString ProjectManager::addClipping(const QString& title, const QString& kml,
                                    const ClippingData& data) {
    auto& logger = Logger::getInstance();
    if (!m_project || refusesChange("addClipping")) {
        return {};
    }
    const KindRef kind = clippingKind();
    if (!kind) {
        logger.error("addClipping: The base package has no clippings");
        return {};
    }

    // A book without the clippings among its kinds takes them, saved with the new clipping
    const BookProject before = *m_project;
    const QList<KindRef> offered = m_project->kindsIn(bookTypes(), BookPlace::Workshop);
    if (std::ranges::none_of(offered,
                             [&kind](const KindRef& each) { return each.kind == kind.kind; })) {
        m_project->kinds.append(
            KindReference{.packageId = kind.package->id, .kindId = kind.kind->id});
    }
    QString clippingId = addElement(kind, title, BookPlace::Workshop, QString(), -1, {}, kml);
    if (clippingId.isEmpty()) {
        *m_project = before;
        return {};
    }
    // Its text is saved: without its origin it is still a clipping, which the writer finds
    if (!isEmpty(data) && !setClipping(clippingId, data)) {
        logger.warn("addClipping: '{}' was added without where it comes from",
                    title.toStdString());
    }
    return clippingId;
}

bool ProjectManager::setClipping(const QString& elementId, const ClippingData& data) {
    return changeDetails("setClipping", elementId,
                         [&data](ProjectElement& element) { element.clipping = data; });
}

bool ProjectManager::isCard(const ProjectElement& element) const {
    const KindRef kind = kindOf(element);
    return kind && kind.kind->isCard();
}

bool ProjectManager::setCard(const QString& elementId, const CardData& card) {
    const ProjectElement* element = findElement(elementId);
    if (element != nullptr && !isCard(*element)) {
        Logger::getInstance().warn("setCard: {} is not a card", elementId.toStdString());
        return false;
    }
    const bool changed = element != nullptr && element->card != card;
    const bool saved = changeDetails("setCard", elementId,
                                     [&card](ProjectElement& each) { each.card = card; });
    if (saved && changed) {
        emit cardChanged(elementId);
    }
    return saved;
}

bool ProjectManager::setCardValue(const QString& elementId, const QString& fieldId,
                                  const QString& value) {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr) {
        Logger::getInstance().warn("setCardValue: Element not found: {}",
                                   elementId.toStdString());
        return false;
    }
    CardData card = element->card;
    if (value.isEmpty()) {
        card.values.remove(fieldId);
    } else {
        card.values.insert(fieldId, value);
    }
    return setCard(elementId, card);
}

QString ProjectManager::newCardColor() const {
    return CardColors::next(CardColors::palette(),
                            m_project ? cardColorsOf(*m_project) : QStringList());
}

namespace {

/// Whether @p kind is the kind of cards @p kindId of package @p packageId
bool isCardKind(const KindRef& kind, const QString& packageId, const QString& kindId) {
    return kind && kind.kind->isCard() && kind.kind->id == kindId && kind.package != nullptr &&
           kind.package->id == packageId;
}

}  // namespace

QStringList ProjectManager::cardTitles(const QString& packageId, const QString& kindId,
                                       const QString& exceptId) const {
    QStringList titles;
    if (!m_project) {
        return titles;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        const QString title = element->title.trimmed();
        if (element->id != exceptId && !title.isEmpty() && !titles.contains(title) &&
            isCardKind(kindOf(*element), packageId, kindId)) {
            titles << title;
        }
    }
    titles.sort(Qt::CaseInsensitive);
    return titles;
}

QList<const ProjectElement*> ProjectManager::pictureMaterials() const {
    QList<const ProjectElement*> pictures;
    if (!m_project) {
        return pictures;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        if (isMaterial(*element) && !element->file.isEmpty() &&
            MaterialKinds::isPictureName(element->file)) {
            pictures << element;
        }
    }
    return pictures;
}

bool ProjectManager::addRelation(const QString& cardId, const QString& otherId,
                                 const QString& relationId, const QString& note) {
    const std::optional<RelationInfo> relation =
        CardRelations(*this).offered(cardId, otherId, relationId);
    if (!relation) {
        Logger::getInstance().warn("addRelation: {} is no relation of {} with {}",
                                   relationId.toStdString(), cardId.toStdString(),
                                   otherId.toStdString());
        return false;
    }
    const bool saved = changeProject("addRelation", [&](BookProject& project) {
        card_links::addRelation(project, cardId, otherId, *relation, note);
    });
    if (saved) {
        relationsChanged({cardId, otherId});
    }
    return saved;
}

bool ProjectManager::removeRelation(const ShownRelation& relation) {
    const bool saved = changeProject("removeRelation", [&relation](BookProject& project) {
        card_links::removeRelation(project, relation);
    });
    if (saved) {
        relationsChanged({relation.ownerId, relation.linkTo});
    }
    return saved;
}

bool ProjectManager::replaceRelation(const QString& cardId, const ShownRelation& relation,
                                     const QString& otherId, const QString& relationId,
                                     const QString& note) {
    const std::optional<RelationInfo> info =
        CardRelations(*this).offered(cardId, otherId, relationId);
    if (!info) {
        Logger::getInstance().warn("replaceRelation: {} is no relation of {} with {}",
                                   relationId.toStdString(), cardId.toStdString(),
                                   otherId.toStdString());
        return false;
    }
    const bool saved = changeProject("replaceRelation", [&](BookProject& project) {
        card_links::removeRelation(project, relation);
        card_links::addRelation(project, cardId, otherId, *info, note);
    });
    if (saved) {
        relationsChanged({cardId, relation.otherId, otherId});
    }
    return saved;
}

QString ProjectManager::ownRelation(const QString& kind, const QString& otherKind,
                                    const QString& name, const QString& inverseName) {
    if (name.trimmed().isEmpty() || inverseName.trimmed().isEmpty()) {
        return {};
    }
    QString id;
    const bool saved = changeProject("ownRelation", [&](BookProject& project) {
        id = card_links::ownRelation(project.workshop.relations, kind, otherKind, name,
                                     inverseName);
    });
    return saved ? id : QString();
}

QString ProjectManager::cardFieldText(const QString& cardId, const QString& fieldId) const {
    const ProjectElement* card = findElement(cardId);
    if (card == nullptr) {
        return {};
    }
    const KindRef kind = kindOf(*card);
    const CardField* field = cardField(kind, fieldId);
    if (field != nullptr) {
        if (const ProjectElement* named = CardRelations(*this).fieldCard(*card, *field)) {
            return named->title;
        }
    }
    return card->card.value(fieldId);
}

bool ProjectManager::setCardFieldText(const QString& cardId, const QString& fieldId,
                                      const QString& text) {
    const ProjectElement* card = findElement(cardId);
    const std::optional<FieldChange> change =
        card != nullptr ? CardRelations(*this).fieldChange(*card, fieldId, text) : std::nullopt;
    if (!change) {
        return setCardValue(cardId, fieldId, text);
    }
    const bool saved = changeProject("setCardFieldText", [&](BookProject& project) {
        card_links::setFieldCard(project, cardId, change->relation, change->named);
        card_links::setValue(project, cardId, fieldId, change->value);
    });
    if (saved) {
        relationsChanged({cardId, change->before, change->named});
    }
    return saved;
}

bool ProjectManager::changeProject(const char* what,
                                   const std::function<void(BookProject&)>& change) {
    if (!m_project || refusesChange(what)) {
        return false;
    }
    // The project as it was, to put back when the file cannot be written
    const BookProject before = *m_project;
    change(*m_project);
    if (*m_project == before) {
        return true;
    }
    if (!saveManifest()) {
        *m_project = before;
        return false;
    }
    return true;
}

void ProjectManager::relationsChanged(const QStringList& cardIds) {
    QStringList told;
    for (const QString& cardId : cardIds) {
        if (!cardId.isEmpty() && !told.contains(cardId)) {
            told << cardId;
            emit cardChanged(cardId);
        }
    }
    emit linksChanged();
}

bool ProjectManager::setCoverState(const QString& elementId, const QString& state,
                                   QStringList* drafts) {
    if (drafts != nullptr) {
        drafts->clear();
    }
    if (refusesChange("setCoverState")) {
        return false;
    }
    const ProjectElement* found = findElement(elementId);
    if (found == nullptr) {
        Logger::getInstance().warn("setCoverState: Element not found: {}",
                                   elementId.toStdString());
        return false;
    }
    // Only a material of the cover has a state on it
    const KindRef kind = kindOf(*found);
    if (!kind || kind.package == nullptr || kind.package->id != QLatin1String(BASE_PACKAGE) ||
        kind.kind->id != QLatin1String(MaterialKinds::COVER)) {
        Logger::getInstance().warn("setCoverState: Not a material of the cover: {}",
                                   elementId.toStdString());
        return false;
    }
    // The project as it was, to put back when the file cannot be written. Its lists are shared
    // with the project until they change, so the element is found after the copy: finding it
    // gives the project lists of its own
    const BookProject before = *m_project;
    ProjectElement* element = findElement(elementId);
    element->cover.state = state;
    // Another one chosen for its part and place of the cover of its volume becomes a draft
    const QStringList others = state == QLatin1String(CoverMaterial::CHOSEN)
                                   ? VolumeMaterials::unchooseOthers(*m_project, *element)
                                   : QStringList();
    if (*m_project == before) {
        return true;
    }
    if (!saveManifest()) {
        *m_project = before;
        return false;
    }
    if (drafts != nullptr) {
        *drafts = others;
    }
    return true;
}

QList<BookParagraphStyle> ProjectManager::paragraphStyles() const {
    return m_project ? m_project->paragraphStyles : QList<BookParagraphStyle>();
}

bool ProjectManager::setParagraphStyles(const QList<BookParagraphStyle>& styles) {
    if (!m_project) {
        Logger::getInstance().warn("setParagraphStyles: No project is open");
        return false;
    }
    if (refusesChange("setParagraphStyles")) {
        return false;
    }
    if (m_project->paragraphStyles == styles) {
        return true;
    }
    const QList<BookParagraphStyle> previous = m_project->paragraphStyles;
    m_project->paragraphStyles = styles;
    if (!saveManifest()) {
        m_project->paragraphStyles = previous;
        return false;
    }
    emit paragraphStylesChanged();
    return true;
}

QList<BookListSet> ProjectManager::listSets() const {
    return m_project ? m_project->listSets : QList<BookListSet>{};
}

bool ProjectManager::setListSets(const QList<BookListSet>& sets) {
    if (!m_project) {
        Logger::getInstance().warn("setListSets: No project is open");
        return false;
    }
    if (m_project->listSets == sets) {
        return true;
    }
    if (refusesChange("setListSets")) {
        return false;
    }
    const QList<BookListSet> previous = m_project->listSets;
    m_project->listSets = sets;
    if (!saveManifest()) {
        m_project->listSets = previous;
        return false;
    }
    emit listSetsChanged();
    return true;
}

QList<BookCustomField> ProjectManager::bookCustomFields(const QString& bookId) const {
    if (!m_project) {
        return {};
    }
    if (bookId.isEmpty()) {
        const ProjectBook* current = book();
        return current != nullptr ? current->customFields : QList<BookCustomField>{};
    }
    const qsizetype index = m_project->bookIndex(bookId);
    return index >= 0 ? m_project->books.at(index).customFields : QList<BookCustomField>{};
}

QList<BookCustomField> ProjectManager::seriesCustomFields() const {
    return m_project ? m_project->seriesFields : QList<BookCustomField>{};
}

QMap<QString, QString> ProjectManager::seriesFieldValues(const QString& bookId) const {
    if (!m_project) {
        return {};
    }
    if (bookId.isEmpty()) {
        const ProjectBook* current = book();
        return current != nullptr ? current->seriesFieldValues : QMap<QString, QString>{};
    }
    const qsizetype index = m_project->bookIndex(bookId);
    return index >= 0 ? m_project->books.at(index).seriesFieldValues : QMap<QString, QString>{};
}

bool ProjectManager::setCustomFields(const QList<BookCustomField>& bookFields,
                                     const QList<BookCustomField>& seriesFields,
                                     const QMap<QString, QString>& seriesValues,
                                     const QString& bookId) {
    ProjectBook* target = book();
    if (target == nullptr) {
        Logger::getInstance().warn("setCustomFields: No project is open");
        return false;
    }
    if (!bookId.isEmpty()) {
        const qsizetype index = m_project->bookIndex(bookId);
        if (index < 0) {
            Logger::getInstance().warn("setCustomFields: No book {}", bookId.toStdString());
            return false;
        }
        target = &m_project->books[index];
    }
    if (target->customFields == bookFields && m_project->seriesFields == seriesFields &&
        target->seriesFieldValues == seriesValues) {
        return true;
    }
    if (refusesChange("setCustomFields")) {
        return false;
    }
    const QList<BookCustomField> previousBook = target->customFields;
    const QList<BookCustomField> previousSeries = m_project->seriesFields;
    const QMap<QString, QString> previousValues = target->seriesFieldValues;
    target->customFields = bookFields;
    m_project->seriesFields = seriesFields;
    target->seriesFieldValues = seriesValues;
    if (!saveManifest()) {
        target->customFields = previousBook;
        m_project->seriesFields = previousSeries;
        target->seriesFieldValues = previousValues;
        return false;
    }
    emit customFieldsChanged();
    return true;
}

bool ProjectManager::setSource(const QString& elementId, const SourceDescription& source) {
    const ProjectElement* element = findElement(elementId);
    const bool changed = element != nullptr && element->source != source;
    const bool saved = changeDetails("setSource", elementId,
                                     [&source](ProjectElement& each) { each.source = source; });
    if (saved && changed) {
        emit sourcesChanged();
    }
    return saved;
}

bool ProjectManager::setBookmarks(const QString& elementId,
                                  const QList<PageBookmark>& bookmarks) {
    return changeDetails("setBookmarks", elementId,
                         [&bookmarks](ProjectElement& each) { each.bookmarks = bookmarks; });
}

bool ProjectManager::setHighlights(const QString& elementId,
                                   const QList<PdfHighlight>& highlights) {
    return changeDetails("setHighlights", elementId,
                         [&highlights](ProjectElement& each) { each.highlights = highlights; });
}

bool ProjectManager::setLastPage(const QString& elementId, int page) {
    if (page < 0) {
        Logger::getInstance().warn("setLastPage: {} is below 0", page);
        return false;
    }
    return changeDetails("setLastPage", elementId,
                         [page](ProjectElement& each) { each.lastPage = page; });
}

bool ProjectManager::setQuoteSource(const QString& elementId, const QuoteSource& quote) {
    const ProjectElement* element = findElement(elementId);
    const bool changed = element != nullptr && element->quote != quote;
    const bool saved = changeDetails("setQuoteSource", elementId,
                                     [&quote](ProjectElement& each) { each.quote = quote; });
    if (saved && changed) {
        emit sourcesChanged();
    }
    return saved;
}

QList<const ProjectElement*> ProjectManager::sources() const {
    QList<const ProjectElement*> found;
    if (!m_project) {
        return found;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        if (!element->source.isEmpty() && isMaterial(*element)) {
            found << element;
        }
    }
    return found;
}

QList<const ProjectElement*> ProjectManager::quotesOf(const QString& elementId) const {
    QList<const ProjectElement*> found;
    if (!m_project || elementId.isEmpty()) {
        return found;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        if (element->quote.source == elementId && isMaterial(*element)) {
            found << element;
        }
    }
    return found;
}

int ProjectManager::placesInText(const QString& elementId) const {
    const ProjectElement* material = findElement(elementId);
    if (!m_project || material == nullptr) {
        return 0;
    }
    const auto inBook = [this](const ProjectElement& element) {
        int count = 0;
        for (const ElementLink& link : element.links) {
            const std::optional<ElementPlace> place = m_project->placeOf(link.to);
            if ((place && place->place != BookPlace::Workshop) ||
                m_project->linkedSection(link.to)) {
                ++count;
            }
        }
        return count;
    };
    int places = inBook(*material);
    for (const ProjectElement* quote : quotesOf(elementId)) {
        places += inBook(*quote);
    }
    return places;
}

QString ProjectManager::bibliographyStyle() const {
    return Bibliography::knownStyle(bookBibliographyStyle());
}

QString ProjectManager::bookBibliographyStyle() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->bibliographyStyle : QString();
}

bool ProjectManager::setBookBibliographyStyle(const QString& style) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookBibliographyStyle: No project is open");
        return false;
    }
    if (refusesChange("setBookBibliographyStyle")) {
        return false;
    }
    if (current->bibliographyStyle == style) {
        return true;
    }
    const QString previous = current->bibliographyStyle;
    current->bibliographyStyle = style;
    if (!saveManifest()) {
        current->bibliographyStyle = previous;
        return false;
    }
    emit sourcesChanged();
    return true;
}

QString ProjectManager::bookLanguage() const {
    const ProjectBook* current = book();
    return current != nullptr ? current->language : QString();
}

bool ProjectManager::setBookPublication(const QString& isbn, const QString& publisher,
                                        const QString& bookId) {
    ProjectBook* current = book();
    if (current == nullptr) {
        Logger::getInstance().warn("setBookPublication: No project is open");
        return false;
    }
    if (!bookId.isEmpty()) {
        const qsizetype index = m_project->bookIndex(bookId);
        if (index < 0) {
            Logger::getInstance().warn("setBookPublication: No book {}", bookId.toStdString());
            return false;
        }
        current = &m_project->books[index];
    }
    if (current->isbn == isbn && current->publisher == publisher) {
        return true;
    }
    if (refusesChange("setBookPublication")) {
        return false;
    }
    const QString previousIsbn = current->isbn;
    const QString previousPublisher = current->publisher;
    current->isbn = isbn;
    current->publisher = publisher;
    if (!saveManifest()) {
        current->isbn = previousIsbn;
        current->publisher = previousPublisher;
        return false;
    }
    return true;
}

const BookDictionary& ProjectManager::bookDictionary() const {
    return m_bookDictionary;
}

bool ProjectManager::changeBookDictionary(const std::function<void(BookDictionary&)>& change) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.warn("changeBookDictionary: No project is open");
        return false;
    }
    if (refusesChange("changeBookDictionary")) {
        return false;
    }
    if (!m_bookDictionaryRead) {
        logger.warn("changeBookDictionary: The file of the dictionary could not be read, so it "
                    "is not written over");
        return false;
    }
    BookDictionary changed = m_bookDictionary;
    change(changed);
    if (changed.toJson() == m_bookDictionary.toJson()) {
        return true;
    }
    QString problem;
    if (!changed.save(bookDictionaryPath(), &problem)) {
        logger.warn("changeBookDictionary: {}", problem.toStdString());
        return false;
    }
    m_bookDictionary = std::move(changed);
    m_cardNames.reset();
    emit bookDictionaryChanged();
    return true;
}

void ProjectManager::sayIfCard(const KindRef& kind, const QString& elementId) {
    if (kind && kind.kind->isCard()) {
        emit cardAdded(elementId);
    }
}

void ProjectManager::releaseCardNames(const QSet<QString>& removedIds) {
    // The names stay in the dictionary, without their cards (a book whose dictionary could not
    // be read keeps its file)
    const bool named = std::ranges::any_of(m_bookDictionary.names(),
                                           [&removedIds](const DictionaryName& name) {
                                               return removedIds.contains(name.card);
                                           });
    if (!named || !m_bookDictionaryRead) {
        return;
    }
    changeBookDictionary([&removedIds](BookDictionary& dictionary) {
        const QList<DictionaryName> names = dictionary.names();
        for (DictionaryName name : names) {
            if (removedIds.contains(name.card)) {
                name.card.clear();
                dictionary.putName(std::move(name));
            }
        }
    });
}

const CardNameIndex& ProjectManager::cardNames() const {
    if (!m_cardNames) {
        m_cardNames.emplace(m_bookDictionary);
    }
    return *m_cardNames;
}

QString ProjectManager::bookDictionaryPath() const {
    if (!m_project) {
        return {};
    }
    return QDir(toQString(m_projectPath)).filePath(BookDictionary::fileName());
}

QList<const ProjectElement*> ProjectManager::materialsLinkedTo(const QString& link) const {
    QList<const ProjectElement*> linked;
    if (!m_project || link.isEmpty()) {
        return linked;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        if (element->linkTo(link) != nullptr && isMaterial(*element)) {
            linked << element;
        }
    }
    return linked;
}

QList<const ProjectElement*> ProjectManager::cardsLinkedTo(const QString& link) const {
    QList<const ProjectElement*> linked;
    const ProjectElement* target = findElement(link);
    if (!m_project || target == nullptr || isCard(*target)) {
        return linked;
    }
    QList<const ProjectElement*> workshop;
    appendAll(m_project->workshop.elements, workshop);
    for (const ProjectElement* element : workshop) {
        if (element->linkTo(link) != nullptr && isCard(*element)) {
            linked << element;
        }
    }
    return linked;
}

QStringList ProjectManager::fieldNames() const {
    QStringList names;
    if (!m_project) {
        return names;
    }
    for (const ProjectElement* element : allElements(*m_project)) {
        for (const ElementField& field : element->fields) {
            const QString name = field.name.trimmed();
            if (!name.isEmpty() && !names.contains(name)) {
                names << name;
            }
        }
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

int ProjectManager::wordCount(const QString& elementId) const {
    return wordsUnder(elementId, wordCountRules());
}

int ProjectManager::wordsUnder(const QString& elementId, const WordCountRules& rules) const {
    const auto state = m_elementStates.constFind(elementId);
    if (state == m_elementStates.constEnd()) {
        return 0;
    }
    return state->editorWords.value_or(state->words).wordsUnder(rules);
}

void ProjectManager::setEditorWords(const QString& elementId, const WordTally& words) {
    if (ElementState* state = stateOf(elementId)) {
        state->editorWords = words;
    }
}

TextStatistics ProjectManager::statisticsOf(const QList<ProjectElement>& elements) const {
    QList<const ProjectElement*> all;
    appendAll(elements, all);

    const WordCountRules rules = wordCountRules();
    TextStatistics statistics;
    for (const ProjectElement* element : all) {
        if (formOf(*element) == ElementForm::Text) {
            ++statistics.elements;
            statistics.words += wordsUnder(element->id, rules);
            ++statistics.statuses[statusOf(*element)];
            const KindRef kind = kindOf(*element);
            ++statistics.kinds[kind ? kind.reference() : element->kind.toString()];
        }
    }
    return statistics;
}

// =============================================================================
// Text of Chapters
// =============================================================================

QString ProjectManager::loadChapterContent(const QString& elementId) {
    auto& logger = Logger::getInstance();
    const ProjectElement* element = findElement(elementId);
    if (!element || !stateOf(elementId)) {
        logger.warn("loadChapterContent: Not a text element with a file: {}",
                    elementId.toStdString());
        return QString();
    }

    const QString path = filePathOf(*element);
    std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        logger.error("loadChapterContent: Cannot read {}", path.toStdString());
        return QString();
    }

    ElementState& state = m_elementStates[elementId];
    state.content = chapter->kml();
    state.loaded = true;
    state.dirty = false;
    state.words = chapter->wordTally();
    state.scenes = scenesWith(state.content, state.words);
    state.editorWords.reset();
    state.editorText.reset();
    state.notes = chapter->notes();
    logger.debug("Loaded .kchapter for element: {} ({} chars)", elementId.toStdString(),
                 state.content.length());
    return state.content;
}

void ProjectManager::setChapterContent(const QString& elementId, const QString& kml) {
    if (refusesChange("setChapterContent")) {
        return;
    }
    if (ElementState* state = stateOf(elementId)) {
        state->content = kml;
        state->loaded = true;
        state->dirty = true;
    }
}

QStringList ProjectManager::textElementIds() const {
    QStringList ids;
    if (!m_project) {
        return ids;
    }
    for (const ProjectElement* element : allElements(*m_project)) {
        if (!element->file.isEmpty() && formOf(*element) == ElementForm::Text) {
            ids.append(element->id);
        }
    }
    return ids;
}

QString ProjectManager::chapterText(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (!element || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return QString();
    }
    if (const auto state = m_elementStates.constFind(elementId);
        state != m_elementStates.cend() && state->loaded) {
        return state->content;
    }
    return savedChapterText(elementId);
}

QString ProjectManager::savedChapterText(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if ((element == nullptr) || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return {};
    }
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(filePathOf(*element));
    return chapter ? chapter->kml() : QString();
}

bool ProjectManager::hasUnsavedText(const QString& elementId) const {
    const auto state = m_elementStates.constFind(elementId);
    return state != m_elementStates.cend() && state->loaded && state->dirty;
}

void ProjectManager::discardChapterContent(const QString& elementId) {
    if (ElementState* state = stateOf(elementId)) {
        state->content.clear();
        state->loaded = false;
        state->dirty = false;
        state->editorWords.reset();  // the file counts the words again
        state->waitingPoints.reset();  // the points ticked off are those of the file again
        if (state->editorText) {
            state->editorText.reset();  // the set has the text of the file again
            emit publishingTextChanged(elementId);
        }
    }
}

bool ProjectManager::saveChapterContent(const QString& elementId) {
    const ProjectElement* element = findElement(elementId);
    if (!element || !stateOf(elementId)) {
        Logger::getInstance().warn("saveChapterContent: Not a text element with a file: {}",
                                   elementId.toStdString());
        return false;
    }

    const ElementState state = m_elementStates.value(elementId);
    if (state.loaded && state.dirty) {
        if (!writeChapterFile(*element, state.content)) {
            return false;
        }
        m_elementStates[elementId].dirty = false;
        followLinkedParagraphs(elementId);

        Logger::getInstance().debug("Saved .kchapter for element: {} ({} words)",
                                    elementId.toStdString(), wordCount(elementId));
        keepVersionOnSave(elementId, state.content);
    }
    // The points of its template ticked off while the text was not saved go with it
    return saveWaitingPoints(elementId);
}

void ProjectManager::followLinkedParagraphs(const QString& elementId) {
    if (!m_project) {
        return;
    }
    // A link to a paragraph names it again: by its number while it begins with the excerpt,
    // else where the excerpt went; the excerpt follows a beginning the writer changed
    const QStringList paragraphs = paragraphsOf(elementId);
    const auto followed = [&paragraphs](ElementLink link) {
        const int now = LinkRoles::paragraphOf(paragraphs, link);
        if (link.paragraph > 0 && now > 0) {
            link.paragraph = now;
            link.excerpt = LinkRoles::excerptOf(paragraphs.at(now - 1));
        }
        return link;
    };
    // The elements whose links change, with the links they had
    QList<std::pair<QString, QList<ElementLink>>> moved;
    for (const ProjectElement* each : allElements(*m_project)) {
        const ElementLink* link = each->linkTo(elementId);
        if (link != nullptr && followed(*link) != *link) {
            moved.append({each->id, each->links});
        }
    }
    if (moved.isEmpty()) {
        return;
    }
    for (const auto& [linkedId, links] : moved) {
        for (ElementLink& link : m_project->findElement(linkedId)->links) {
            if (link.to == elementId) {
                link = followed(link);
            }
        }
    }
    if (!saveManifest()) {
        for (const auto& [linkedId, links] : moved) {
            m_project->findElement(linkedId)->links = links;
        }
        return;
    }
    emit linksChanged();
}

bool ProjectManager::saveChapterDetails(const QString& elementId) {
    const ProjectElement* element = findElement(elementId);
    if (!element || !stateOf(elementId)) {
        return true;  // Not a text element with a file
    }
    const QString path = filePathOf(*element);
    if (!QFileInfo::exists(path)) {
        return true;  // A missing file is not made here
    }
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (chapter && chapter->title() == element->title &&
        chapter->status() == statusOf(*element) &&
        chapter->notes() == m_elementStates.value(elementId).notes) {
        return true;
    }
    if (!writeChapterFile(*element, std::nullopt)) {
        return false;
    }
    Logger::getInstance().info("saveChapterDetails: The file of '{}' has its title, status and "
                               "notes",
                               element->title.toStdString());
    return true;
}

// =============================================================================
// Versions of the Texts
// =============================================================================

std::optional<ChapterVersions> ProjectManager::versionsOf(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (!element || element->file.isEmpty() || formOf(*element) != ElementForm::Text ||
        m_projectPath.empty()) {
        return std::nullopt;
    }
    ChapterVersions versions(getProjectPath(), element->file);
    if (!versions.isValid()) {
        return std::nullopt;
    }
    return versions;
}

ProjectManager::VersionKept ProjectManager::keepVersion(const QString& elementId,
                                                        const QString& kml,
                                                        const ChapterVersion& about,
                                                        ChapterVersion* version) {
    auto& logger = Logger::getInstance();
    if (refusesChange("keepVersion")) {
        return VersionKept::Failed;
    }
    std::optional<ChapterVersions> versions = versionsOf(elementId);
    if (!versions) {
        logger.warn("keepVersion: {} is not a text element with a file in the folder of the "
                    "book",
                    elementId.toStdString());
        return VersionKept::Failed;
    }

    const bool automatic = about.isAutomatic();
    if (automatic) {
        if (ChapterDocument::kmlToPlainText(kml).trimmed().isEmpty()) {
            return VersionKept::NoText;
        }
        const std::optional<ChapterVersion> newest = versions->newest();
        if (newest && versions->text(newest->file) == kml) {
            if (version) {
                *version = *newest;
            }
            return VersionKept::Same;
        }
    }

    const std::optional<ChapterVersion> added = versions->add(kml, about);
    if (!added) {
        return VersionKept::Failed;
    }
    if (version) {
        *version = *added;
    }
    if (automatic) {
        const int keep = SettingsManager::getInstance().get<int>(
            ChapterVersions::KEEP_AUTOMATIC_SETTING);
        if (versions->removeOldAutomatic(keep) < 0) {
            logger.warn("keepVersion: The old versions of {} stay",
                        versions->file().toStdString());
        }
    }
    emit versionsChanged(elementId);
    return VersionKept::Added;
}

bool ProjectManager::renameVersion(const QString& elementId, const QString& versionFile,
                                   const QString& name) {
    if (refusesChange("renameVersion")) {
        return false;
    }
    std::optional<ChapterVersions> versions = versionsOf(elementId);
    if (!versions || !versions->rename(versionFile, name)) {
        return false;
    }
    emit versionsChanged(elementId);
    return true;
}

bool ProjectManager::removeVersion(const QString& elementId, const QString& versionFile) {
    if (refusesChange("removeVersion")) {
        return false;
    }
    std::optional<ChapterVersions> versions = versionsOf(elementId);
    if (!versions || !versions->remove(versionFile)) {
        return false;
    }
    Logger::getInstance().info("removeVersion: Version {} of {} deleted",
                               versionFile.toStdString(), versions->file().toStdString());
    emit versionsChanged(elementId);
    return true;
}

int ProjectManager::versionCount() const {
    return m_projectPath.empty() ? 0 : ChapterVersions::countAll(getProjectPath());
}

void ProjectManager::keepVersionOnSave(const QString& elementId, const QString& kml) {
    const auto& settings = SettingsManager::getInstance();
    if (!settings.get<bool>(ChapterVersions::ENABLED_SETTING) ||
        !settings.get<bool>(ChapterVersions::ON_SAVE_SETTING)) {
        return;
    }
    const std::optional<ChapterVersions> versions = versionsOf(elementId);
    if (!versions) {
        return;
    }
    const std::optional<QDateTime> last = versions->lastCreated(VersionOrigin::Save);
    const qint64 minutes =
        std::max(settings.get<int>(ChapterVersions::ON_SAVE_MINUTES_SETTING), 0);
    // A version kept "later" than now (the clock was turned back) does not stop the next one
    const qint64 since = last ? last->secsTo(QDateTime::currentDateTimeUtc()) : -1;
    if (since >= 0 && since < minutes * 60) {
        return;
    }
    if (keepVersion(elementId, kml, {.origin = VersionOrigin::Save}) == VersionKept::Failed) {
        Logger::getInstance().warn("saveChapterContent: The text of {} is saved, but not kept "
                                   "as a version",
                                   elementId.toStdString());
    }
}

QStringList ProjectManager::deleteVersionsOf(const QStringList& files, bool trash) {
    QStringList stay;
    if (m_projectPath.empty()) {
        return stay;
    }
    const QString projectDir = getProjectPath();
    const QDir dir(projectDir);
    for (const QString& file : files) {
        ChapterVersions versions(projectDir,
                                 dir.relativeFilePath(QFileInfo(file).absoluteFilePath()));
        if (versions.isValid() && !versions.removeFolder(trash) &&
            !stay.contains(versions.folder())) {
            stay.append(versions.folder());
        }
    }
    return stay;
}

QStringList ProjectManager::versionFoldersOf(const QStringList& files) const {
    QStringList folders;
    if (m_projectPath.empty()) {
        return folders;
    }
    const QString projectDir = getProjectPath();
    const QDir dir(projectDir);
    for (const QString& file : files) {
        const QString relative = dir.relativeFilePath(QFileInfo(file).absoluteFilePath());
        const QString folder = ChapterVersions::folderOf(projectDir, relative);
        if (!folder.isEmpty() && QFileInfo(folder).isDir() && !folders.contains(folder)) {
            folders.append(folder);
        }
    }
    return folders;
}

std::vector<QString> ProjectManager::getDirtyElements() const {
    std::vector<QString> dirtyIds;
    if (!m_project) {
        return dirtyIds;
    }
    for (const ProjectElement* element : allElements(*m_project)) {
        const auto state = m_elementStates.constFind(element->id);
        if (state != m_elementStates.cend() && (state->dirty || state->waitingPoints)) {
            dirtyIds.push_back(element->id);
        }
    }
    return dirtyIds;
}

bool ProjectManager::saveAllDirty() {
    std::vector<QString> dirtyIds = getDirtyElements();

    if (dirtyIds.empty()) {
        Logger::getInstance().debug("saveAllDirty: No dirty elements to save");
        return true;
    }

    Logger::getInstance().info("Saving {} dirty elements", dirtyIds.size());

    bool allSaved = true;
    for (const QString& id : dirtyIds) {
        if (!saveChapterContent(id)) {
            Logger::getInstance().error("Failed to save element: {}", id.toStdString());
            allSaved = false;
        }
    }

    return allSaved;
}

std::vector<std::pair<QString, QString>> ProjectManager::getIncompleteElements() const {
    std::vector<std::pair<QString, QString>> result;
    if (!m_project) {
        return result;
    }
    for (const ProjectElement* element : m_project->readingOrder(currentBookIndex())) {
        const QString status = statusOf(*element);
        if (formOf(*element) == ElementForm::Text && status != QLatin1String("final")) {
            result.emplace_back(element->id, status);
        }
    }
    return result;
}

std::map<QString, int> ProjectManager::getStatusStatistics() const {
    std::map<QString, int> statistics;
    if (!m_project) {
        return statistics;
    }
    for (const ProjectElement* element : m_project->readingOrder(currentBookIndex())) {
        if (formOf(*element) == ElementForm::Text) {
            ++statistics[statusOf(*element)];
        }
    }
    return statistics;
}

// =============================================================================
// Private Helpers
// =============================================================================

void ProjectManager::setWorkMode(WorkMode mode) {
    if (m_workMode != mode) {
        m_workMode = mode;
        Logger::getInstance().debug("Work mode changed to: {}",
                                    mode == WorkMode::NoDocument ? "NoDocument" :
                                    mode == WorkMode::ProjectMode ? "ProjectMode" : "StandaloneMode");
        emit workModeChanged(mode);
    }
}

void ProjectManager::convertOldMaterials() {
    auto& logger = Logger::getInstance();
    const QString base = QString::fromLatin1(BASE_PACKAGE);
    const KindReference old{base, QString::fromLatin1(MaterialKinds::OLD_MATERIAL)};
    const KindRef workNote =
        bookTypes().findKind(base, QString::fromLatin1(MaterialKinds::WORK_NOTE));

    // The book as it was, for a book that cannot be saved; then the files of the new notes
    const BookProject before = *m_project;
    QStringList noteFiles;
    int kinds = 0;
    QList<ProjectElement>& elements = m_project->workshop.elements;
    for (qsizetype i = 0; i < elements.size(); ++i) {
        ProjectElement& element = elements[i];
        if (element.kind != old) {
            continue;
        }
        // The kind of its source: a picture, a web page, a document...
        const QString kindId = MaterialKinds::ofSource(
            QUrl(element.url), element.file.isEmpty() ? QString() : filePathOf(element));
        if (!kindId.isEmpty()) {
            element.kind.kindId = kindId;
            ++kinds;
            continue;
        }
        // Neither a file nor an address: a working note, whose text is the description
        if (!workNote) {
            continue;
        }
        element.kind.kindId = workNote.kind->id;
        element.file = newChapterFile(workNote, BookPlace::Workshop);
        element.status = QStringLiteral("draft");
        if (!writeChapterFile(element, editor::ClipboardHandler::textToKml(element.description))) {
            logger.warn("convertOldMaterials: '{}' stays a material: its note cannot be written",
                        element.title.toStdString());
            element = before.workshop.elements.at(i);
            continue;
        }
        noteFiles << filePathOf(element);
        element.description.clear();
    }

    // The kinds a book of its own type takes: those of the materials, and the working notes,
    // in place of the old one
    bool listChanged = false;
    for (qsizetype i = 0; i < m_project->kinds.size(); ++i) {
        if (m_project->kinds.at(i) != old) {
            continue;
        }
        m_project->kinds.removeAt(i);
        qsizetype at = i;
        for (const QString& kindId :
             QStringList{QString::fromLatin1(MaterialKinds::WORK_NOTE)} + MaterialKinds::all()) {
            const KindReference reference{base, kindId};
            if (!m_project->kinds.contains(reference)) {
                m_project->kinds.insert(at++, reference);
            }
        }
        listChanged = true;
        --i;
    }

    if (kinds == 0 && noteFiles.isEmpty() && !listChanged) {
        return;
    }
    if (!saveManifest()) {
        // The book stays as it was, and is converted the next time it opens
        logger.warn("convertOldMaterials: The book cannot be saved, so its materials keep "
                    "their kind");
        *m_project = before;
        for (const QString& path : std::as_const(noteFiles)) {
            QFile::remove(path);
        }
        return;
    }
    logger.info("convertOldMaterials: {} materials got the kinds of their sources, {} became "
                "working notes",
                kinds, noteFiles.size());
}

void ProjectManager::loadElementStates() {
    m_elementStates.clear();
    loadNewElementStates();
    Logger::getInstance().debug("Read the word counts and notes of {} chapter files",
                                m_elementStates.size());
}

void ProjectManager::loadNewElementStates() {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        return;
    }
    for (const ProjectElement* element : allElements(*m_project)) {
        if (element->file.isEmpty() || formOf(*element) != ElementForm::Text ||
            m_elementStates.contains(element->id)) {
            continue;
        }
        ElementState state;
        const QString path = filePathOf(*element);
        if (!QFileInfo::exists(path)) {
            logger.warn("The chapter file of '{}' is missing: {}", element->title.toStdString(),
                        path.toStdString());
        } else if (std::optional<ChapterDocument> chapter = ChapterDocument::load(path)) {
            state.words = chapter->wordTally();
            state.scenes = scenesWith(chapter->kml(), state.words);
            state.notes = chapter->notes();
        }
        m_elementStates.insert(element->id, state);
        // Each text read: a spinner that waits for the book turns (test of 24.11)
        BusyPulse::beat();
    }
}

ProjectManager::ElementState* ProjectManager::stateOf(const QString& elementId) {
    const ProjectElement* element = findElement(elementId);
    if (!element || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return nullptr;
    }
    return &m_elementStates[elementId];
}

bool ProjectManager::writeChapterFile(const ProjectElement& element,
                                      const std::optional<QString>& kml) {
    auto& logger = Logger::getInstance();
    if (refusesChange("writeChapterFile")) {
        return false;
    }
    const QString path = filePathOf(element);
    if (path.isEmpty()) {
        logger.error("writeChapterFile: '{}' has no file", element.title.toStdString());
        return false;
    }

    // The file keeps what the program does not change here: comments, highlights, color...
    ChapterDocument chapter;
    if (QFileInfo::exists(path)) {
        if (std::optional<ChapterDocument> existing = ChapterDocument::load(path)) {
            chapter = std::move(*existing);
        } else if (!kml) {
            logger.error("writeChapterFile: {} cannot be read, so it is not changed",
                         path.toStdString());
            return false;
        }
    } else if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        logger.error("writeChapterFile: Cannot make the folder of {}", path.toStdString());
        return false;
    }

    if (kml) {
        chapter.setKml(*kml);
    }
    chapter.setTitle(element.title);
    chapter.setStatus(statusOf(element));
    chapter.setNotes(m_elementStates.value(element.id).notes);
    if (!chapter.save(path)) {
        logger.error("writeChapterFile: Cannot write {}", path.toStdString());
        return false;
    }
    // The words of the text the file has now: the text just set (its plain text is that of
    // its KML), or the text it had
    ElementState& state = m_elementStates[element.id];
    state.words = kml ? ChapterDocument::kmlWordTally(*kml) : chapter.wordTally();
    state.scenes = scenesWith(kml ? *kml : chapter.kml(), state.words);
    if (kml) {
        state.editorWords.reset();  // the file has the text of the editor now
        state.editorText.reset();
    }
    return true;
}

QString ProjectManager::newChapterFile(const KindRef& kind, BookPlace place) const {
    return freeChapterFile(*m_project, getProjectPath(), folderOf(place, book()),
                           kind ? kind.kind->id : QString());
}

QString ProjectManager::newChapterFileIn(const QString& folder, const QString& kindId) const {
    return freeChapterFile(*m_project, getProjectPath(), folder, kindId);
}

QString ProjectManager::newBookFile() const {
    return m_project ? freeChapterFile(*m_project, getProjectPath(),
                                       folderOf(BookPlace::Main, book()), QString(BOOK_FILE_NAME))
                     : QString();
}

QString ProjectManager::startingText(const KindRef& kind, const ProjectBook& book) {
    if (!kind || kind.kind->templateFile.isEmpty()) {
        return QString();
    }
    const QString path = QDir(kind.package->directory).filePath(kind.kind->templateFile);
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        Logger::getInstance().warn("The template {} cannot be read, so the element starts "
                                   "empty",
                                   path.toStdString());
        return QString();
    }
    QString kml = chapter->kml();
    kml.replace(QStringLiteral("{title}"), book.title.toHtmlEscaped());
    kml.replace(QStringLiteral("{author}"), book.author.toHtmlEscaped());
    return kml;
}

QList<ProjectElement>* ProjectManager::listForNew(const KindRef& kind, BookPlace place,
                                                  const QString& groupId) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("No project is open");
        return nullptr;
    }
    if (!kind) {
        logger.error("A new element needs a kind");
        return nullptr;
    }

    QList<ProjectElement>* list = nullptr;
    if (groupId.isEmpty()) {
        list = &m_project->elementsIn(place, currentBookIndex());
    } else {
        ProjectElement* group = m_project->findElement(groupId);
        if (!group || formOf(*group) != ElementForm::Group) {
            logger.error("The project has no group {}", groupId.toStdString());
            return nullptr;
        }
        list = &group->elements;
    }

    // Kinds the project offers there, below their limits
    const QList<KindRef> kinds = kindsFor(place, groupId);
    if (std::none_of(kinds.cbegin(), kinds.cend(),
                     [&kind](const KindRef& offered) { return offered.kind == kind.kind; })) {
        logger.error("An element of {} cannot be added there", kind.reference().toStdString());
        return nullptr;
    }
    return list;
}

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
    std::stable_sort(backups.begin(), backups.end(), [](const QString& a, const QString& b) {
        return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
    });
    return backups;
}

bool ProjectManager::exportArchive(const QString& outputPath,
                                   const std::function<void(int)>& progressCallback,
                                   ArchiveProblem* problem, bool withBackups,
                                   bool withVersions) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problem](ArchiveProblem::Kind kind, const QString& line) {
        logger.error("exportArchive: {}", line.toStdString());
        if (problem) {
            problem->kind = kind;
            problem->lines.append(line);
        }
        return false;
    };

    if (!isProjectOpen()) {
        return fail(ArchiveProblem::Kind::Other, QStringLiteral("no project is open"));
    }
    logger.info("Exporting project to: {}", outputPath.toStdString());

    // The database file alone has everything, so its log files stay out of the archive; a log
    // that cannot be written to it goes with it
    const QString projectDir = getProjectPath();
    QStringList files = archivedFiles(projectDir, outputPath);
    if (!withVersions) {
        const QString versions = QString::fromLatin1(ChapterVersions::FOLDER) + QLatin1Char('/');
        files.removeIf([&versions](const QString& file) { return file.startsWith(versions); });
    }
    if (m_database && m_database->isOpen() && !m_database->checkpoint()) {
        logger.warn("exportArchive: The database log cannot be written to project.db, so the "
                    "archive has the log");
        if (QFileInfo::exists(QDir(projectDir).filePath(DATABASE_LOG))) {
            files.append(DATABASE_LOG);
        }
    }
    if (files.isEmpty()) {
        return fail(ArchiveProblem::Kind::Other, QStringLiteral("the project folder has no files"));
    }

    ZipFailure failure;
    zip_t* archive = openZip(outputPath, ZIP_CREATE | ZIP_TRUNCATE, &failure);
    if (!archive) {
        return fail(writingKind(failure, false),
                    QStringLiteral("%1: %2").arg(QFileInfo(outputPath).fileName(), failure.text));
    }

    // The files of the folder, and the backups of the database from wherever they are kept
    const QDir dir(projectDir);
    QList<std::pair<QString, QString>> entries;  // the name in the archive and the file
    for (const QString& name : std::as_const(files)) {
        entries.append({name, dir.filePath(name)});
    }
    if (withBackups) {
        for (const QString& backup : databaseBackups()) {
            entries.append(
                {QString(BACKUPS_FOLDER) + QLatin1Char('/') + QFileInfo(backup).fileName(),
                 backup});
        }
    }

    for (const auto& [name, path] : std::as_const(entries)) {
        // Entries are named with "/" in UTF-8, so the archive opens on every system
        zip_error_t sourceError;
        zip_error_init(&sourceError);
        zip_source_t* source = fileSource(path, &sourceError);
        if (!source || zip_file_add(archive, name.toUtf8().constData(), source,
                                    ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE) < 0) {
            // A file of the book that cannot be read, or an entry libzip does not take
            const ArchiveProblem::Kind kind =
                source ? ArchiveProblem::Kind::Other : ArchiveProblem::Kind::UnreadableFile;
            const QString reason =
                (source ? failureOf(zip_get_error(archive)) : failureOf(&sourceError)).text;
            zip_error_fini(&sourceError);
            if (source) {
                zip_source_free(source);
            }
            zip_discard(archive);
            QFile::remove(outputPath);
            return fail(kind, QStringLiteral("%1: %2").arg(name, reason));
        }
        zip_error_fini(&sourceError);
    }

    // The files are read and packed here, so the progress is that of closing the archive
    std::function<void(int)> progress = progressCallback;
    if (progress) {
        zip_register_progress_callback_with_state(
            archive, 0.01,
            [](zip_t*, double done, void* callback) {
                (*static_cast<std::function<void(int)>*>(callback))(static_cast<int>(done * 100));
            },
            nullptr, &progress);
    }
    if (zip_close(archive) < 0) {
        failure = failureOf(zip_get_error(archive));
        zip_discard(archive);
        QFile::remove(outputPath);
        return fail(writingKind(failure, true),
                    QStringLiteral("%1: %2").arg(QFileInfo(outputPath).fileName(), failure.text));
    }
    if (progress) {
        progress(100);
    }

    logger.info("exportArchive: Exported {} files", entries.size());
    return true;
}

std::optional<BookProject> ProjectManager::readArchive(const QString& archivePath,
                                                       ArchiveProblem* problem, int* backups) {
    if (backups) {
        *backups = 0;
    }
    QStringList found;
    const auto fail = [&found, problem](ArchiveProblem::Kind kind,
                                        const QString& line) -> std::optional<BookProject> {
        if (!line.isEmpty()) {
            found.append(line);
        }
        for (const QString& each : std::as_const(found)) {
            Logger::getInstance().warn("readArchive: {}", each.toStdString());
        }
        if (problem) {
            problem->kind = kind;
            problem->lines.append(found);
        }
        return std::nullopt;
    };

    const QString archiveName = QFileInfo(archivePath).fileName();
    ZipFailure failure;
    zip_t* archive = openZip(archivePath, ZIP_RDONLY, &failure);
    if (!archive) {
        return fail(readingKind(failure), QStringLiteral("%1: %2").arg(archiveName, failure.text));
    }

    // The .klh file at the top of the project that unpackArchive() finds: the first by name
    QString manifest;
    zip_uint64_t manifestIndex = 0;
    int backupCount = 0;
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count; ++i) {
        const char* rawName = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
        const QString name = rawName ? QString::fromUtf8(rawName) : QString();
        const QString path = entryPath(name);
        if (!name.endsWith(QLatin1Char('/')) && isArchivedBackup(path)) {
            ++backupCount;
            continue;
        }
        if (path.isEmpty() || path.contains(QLatin1Char('/')) ||
            name.endsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('\\')) ||
            !path.endsWith(QLatin1String(BookProject::FILE_EXTENSION), Qt::CaseInsensitive)) {
            continue;
        }
        if (manifest.isEmpty() || path.compare(manifest, Qt::CaseInsensitive) < 0) {
            manifest = path;
            manifestIndex = static_cast<zip_uint64_t>(i);
        }
    }
    if (manifest.isEmpty()) {
        zip_close(archive);
        return fail(ArchiveProblem::Kind::NoBook,
                    QStringLiteral("%1: the archive has no .klh file").arg(archiveName));
    }

    QByteArray data;
    QString reason;
    ArchiveProblem::Kind kind = ArchiveProblem::Kind::None;
    zip_file_t* entry = zip_fopen_index(archive, manifestIndex, 0);
    if (!entry) {
        failure = failureOf(zip_get_error(archive));
        reason = failure.text;
        kind = readingKind(failure);
    } else {
        char buffer[8192];
        zip_int64_t read = 0;
        while ((read = zip_fread(entry, buffer, sizeof(buffer))) > 0) {
            data.append(buffer, static_cast<qsizetype>(read));
            if (data.size() > MAX_ARCHIVED_MANIFEST) {
                reason = QStringLiteral("too large for the file of a book");
                kind = ArchiveProblem::Kind::DamagedBook;
                break;
            }
        }
        if (read < 0) {
            failure = failureOf(zip_file_get_error(entry));
            reason = failure.text;
            kind = readingKind(failure);
        }
        zip_fclose(entry);
    }
    zip_close(archive);
    if (kind != ArchiveProblem::Kind::None) {
        return fail(kind, QStringLiteral("%1: %2").arg(manifest, reason));
    }

    std::optional<BookProject> project = BookProject::read(data, manifest, found);
    if (!project) {
        // A book of a newer version is not damaged: the writer needs a newer program
        return fail(BookProject::isNewerFormat(data) ? ArchiveProblem::Kind::NewerBook
                                                     : ArchiveProblem::Kind::DamagedBook,
                    QString());
    }
    if (backups) {
        *backups = backupCount;
    }
    return project;
}

bool ProjectManager::unpackArchiveCards(const QString& archivePath, const QString& targetDir) {
    ZipFailure failure;
    zip_t* archive = openZip(archivePath, ZIP_RDONLY, &failure);
    if (!archive) {
        Logger::getInstance().warn("unpackArchiveCards: {}: {}", archivePath.toStdString(),
                                   failure.text.toStdString());
        return false;
    }

    // The files of the folder types/ at the top of the project, as unpackArchive() writes them
    const QString prefix = QString::fromLatin1(BookProject::TYPES_FOLDER) + QLatin1Char('/');
    const QDir dir(targetDir);
    bool written = true;
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count && written; ++i) {
        const char* rawName = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
        const QString name = rawName ? QString::fromUtf8(rawName) : QString();
        const QString path = entryPath(name);
        if (!path.startsWith(prefix) || name.endsWith(QLatin1Char('/')) ||
            name.endsWith(QLatin1Char('\\'))) {
            continue;
        }
        const QString filePath = dir.filePath(path);
        zip_file_t* entry = zip_fopen_index(archive, static_cast<zip_uint64_t>(i), 0);
        QSaveFile file(filePath);
        written = entry && QDir().mkpath(QFileInfo(filePath).absolutePath()) &&
                  file.open(QIODevice::WriteOnly);
        if (written) {
            char buffer[8192];
            zip_int64_t read = 0;
            qsizetype size = 0;
            while ((read = zip_fread(entry, buffer, sizeof(buffer))) > 0) {
                size += static_cast<qsizetype>(read);
                if (size > MAX_ARCHIVED_CARD_FILE || file.write(buffer, read) != read) {
                    break;
                }
            }
            written = read == 0 && file.commit();
        }
        if (entry) {
            zip_fclose(entry);
        }
        if (!written) {
            Logger::getInstance().warn("unpackArchiveCards: {}: cannot be unpacked to {}",
                                       path.toStdString(), filePath.toStdString());
        }
    }
    zip_close(archive);
    return written;
}

QString ProjectManager::unpackArchive(const QString& archivePath,
                                      const QString& targetDir,
                                      const std::function<void(int)>& progressCallback,
                                      ArchiveProblem* problem) {
    auto& logger = Logger::getInstance();
    const auto fail = [&logger, problem](ArchiveProblem::Kind kind, const QStringList& lines) {
        for (const QString& line : lines) {
            logger.error("unpackArchive: {}", line.toStdString());
        }
        if (problem) {
            problem->kind = kind;
            problem->lines.append(lines);
        }
        return QString();
    };

    logger.info("Unpacking archive: {} to {}", archivePath.toStdString(), targetDir.toStdString());

    // The project goes to a new folder named after the archive
    const QString extractDir = QDir(targetDir).filePath(archiveProjectName(archivePath));
    if (QFileInfo::exists(extractDir)) {
        return fail(ArchiveProblem::Kind::FolderExists,
                    {QStringLiteral("%1: the folder already exists")
                         .arg(QDir::toNativeSeparators(extractDir))});
    }

    ZipFailure failure;
    zip_t* archive = openZip(archivePath, ZIP_RDONLY, &failure);
    if (!archive) {
        return fail(readingKind(failure),
                    {QStringLiteral("%1: %2").arg(QFileInfo(archivePath).fileName(),
                                                  failure.text)});
    }
    if (!QDir().mkpath(extractDir)) {
        zip_close(archive);
        return fail(ArchiveProblem::Kind::CannotWrite,
                    {QStringLiteral("%1: the folder cannot be made")
                         .arg(QDir::toNativeSeparators(extractDir))});
    }

    // Nothing of a failed import stays behind
    const auto undo = [&extractDir]() { QDir(extractDir).removeRecursively(); };

    const QDir dir(extractDir);
    const zip_int64_t count = zip_get_num_entries(archive, 0);
    for (zip_int64_t i = 0; i < count; ++i) {
        const char* rawName = zip_get_name(archive, static_cast<zip_uint64_t>(i), 0);
        const QString name = rawName ? QString::fromUtf8(rawName) : QString();
        const QString path = entryPath(name);
        if (path.isEmpty()) {
            if (!name.isEmpty() && !name.endsWith(QLatin1Char('/'))) {
                logger.warn("unpackArchive: Skipped {}, which is outside the project",
                            name.toStdString());
            }
            continue;
        }
        if (name.endsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('\\'))) {
            dir.mkpath(path);
            continue;
        }
        if (isArchivedLocalFile(path)) {
            logger.debug("unpackArchive: Skipped {}, which served the project where it was "
                         "archived",
                         path.toStdString());
            continue;
        }

        const QString filePath = dir.filePath(path);
        QString reason;
        ArchiveProblem::Kind kind = ArchiveProblem::Kind::None;
        zip_file_t* entry = zip_fopen_index(archive, static_cast<zip_uint64_t>(i), 0);
        if (!entry) {
            failure = failureOf(zip_get_error(archive));
            reason = failure.text;
            kind = readingKind(failure);
        } else {
            QSaveFile file(filePath);
            if (!QDir().mkpath(QFileInfo(filePath).absolutePath()) ||
                !file.open(QIODevice::WriteOnly)) {
                reason = file.errorString();
                kind = writingKind(file);
            } else {
                char buffer[8192];
                zip_int64_t read = 0;
                while ((read = zip_fread(entry, buffer, sizeof(buffer))) > 0) {
                    if (file.write(buffer, read) != read) {
                        break;
                    }
                }
                if (read < 0) {
                    failure = failureOf(zip_file_get_error(entry));
                    reason = failure.text;
                    kind = readingKind(failure);
                } else if (read > 0 || !file.commit()) {
                    reason = file.errorString();
                    kind = writingKind(file);
                }
            }
            zip_fclose(entry);
        }
        if (kind != ArchiveProblem::Kind::None) {
            zip_close(archive);
            undo();
            return fail(kind, {QStringLiteral("%1: %2").arg(path, reason)});
        }

        // A backup keeps its time, by which the backups of a book are sorted
        if (isArchivedBackup(path)) {
            zip_stat_t entryInfo;
            zip_stat_init(&entryInfo);
            if (zip_stat_index(archive, static_cast<zip_uint64_t>(i), 0, &entryInfo) == 0 &&
                (entryInfo.valid & ZIP_STAT_MTIME) != 0) {
                setModificationTime(filePath, QDateTime::fromSecsSinceEpoch(
                                                  static_cast<qint64>(entryInfo.mtime)));
            }
        }

        if (progressCallback) {
            progressCallback(static_cast<int>((i + 1) * 100 / count));
        }
    }
    zip_close(archive);

    // The manifest is at the top of the project
    const QStringList manifests = dir.entryList({QStringLiteral("*.klh")}, QDir::Files);
    if (manifests.isEmpty()) {
        undo();
        return fail(ArchiveProblem::Kind::NoBook,
                    {QStringLiteral("%1: the archive has no .klh file")
                         .arg(QFileInfo(archivePath).fileName())});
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
        return fail(kind, found);
    }

    // The backups of the database go where the Folders page keeps the backups of books
    const QString common = QString::fromStdString(
        SettingsManager::getInstance().get<std::string>(BackupManager::FOLDER_SETTING));
    if (!common.trimmed().isEmpty()) {
        BackupManager backups(extractDir);
        backups.setCommonFolder(common, project->id);
        if (!backups.takeBackupsFrom(dir.filePath(BACKUPS_FOLDER))) {
            logger.warn("unpackArchive: Some backups of the database stay in {}",
                        dir.filePath(BACKUPS_FOLDER).toStdString());
        }
    }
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
        if (problem) {
            problem->kind = ArchiveProblem::Kind::NotOpened;
            problem->lines.append(found);
        }
        return false;
    }
    return true;
}

QString ProjectManager::archiveFileName(const QString& title) {
    const QString name = safeFileName(title);
    return (name.isEmpty() ? QStringLiteral("project") : name) + QLatin1String(ARCHIVE_EXTENSION);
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

} // namespace kalahari::core
