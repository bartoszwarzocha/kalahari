// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager.cpp
/// @brief ProjectManager: the book project open in the program – opening, closing and
///        saving it, its paths, its state and the states of its elements

#include <kalahari/core/project_manager.h>

#include <kalahari/core/backup_manager.h>
#include <kalahari/core/book_dictionary.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/busy_pulse.h>
#include <kalahari/core/card_name_index.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/package_card.h>
#include <kalahari/core/project_database.h>
#include <kalahari/core/project_lock.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::core {

using projects::folderOf;
using projects::now;
using projects::scenesWith;
using projects::toQString;

namespace {

/// Copy the database of the project in folder @p projectDir, with the log of the changes not
/// yet in it, to folder @p to, where the program can write it; a project without a database
/// copies nothing. A book open read-only reads its database there, and nothing is written into
/// its folder.
bool copyDatabase(const QString& projectDir, const QString& to) {
    // A file the project does not have counts as copied
    const auto copied = [&projectDir, &to](const QString& name) {
        const QString from = QDir(projectDir).filePath(name);
        const QString copy = QDir(to).filePath(name);
        return !QFileInfo::exists(from) ||
               (QFile::copy(from, copy) &&
                QFile::setPermissions(copy, QFileDevice::ReadOwner | QFileDevice::WriteOwner));
    };
    return std::ranges::all_of(std::array{QString(ProjectDatabase::FILE_NAME),
                                          QString(ProjectDatabase::LOG_FILE)},
                               copied);
}


/// What opening writes into a book that is not read-only, @p project of @p manifestPath: the
/// cards of its packages, for a computer without them (a card that cannot be written leaves
/// the book as it was), and the newest version of the type it was opened with in its .klh file
void updatePackages(const QString& manifestPath, BookProject& project,
                    const BookTypeRegistry& installed) {
    auto& logger = Logger::getInstance();
    const QFileInfo manifestInfo(manifestPath);
    const PackageCardsUpdate cards =
        PackageCards::update(manifestInfo.absolutePath(), project, installed);
    for (const QString& problem : cards.problems) {
        logger.warn("openProject: {}", problem.toStdString());
    }
    BusyPulse::beat();

    std::optional<ProjectType>& named = project.type;
    if (!named) {
        return;
    }
    const BookTypePackage* type = installed.package(named->id);
    if (type != nullptr && PackageCards::isNewer(type->version, named->version)) {
        const QString previous = named->version;
        named->version = type->version;
        if (!project.save(manifestPath)) {
            named->version = previous;
            logger.warn("openProject: The version of the type cannot be saved in {}",
                        manifestInfo.fileName().toStdString());
        }
    }
}

/// The name of the work mode @p mode, for the log
const char* workModeName(WorkMode mode) {
    switch (mode) {
        case WorkMode::NoDocument:
            return "NoDocument";
        case WorkMode::ProjectMode:
            return "ProjectMode";
        case WorkMode::StandaloneMode:
            break;
    }
    return "StandaloneMode";
}
}  // namespace

namespace projects {

QString toQString(const std::filesystem::path& path) {
    return QString::fromStdWString(path.wstring());
}

QDateTime now() {
    return QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch(), QTimeZone::utc());
}

}  // namespace projects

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
    if (problems != nullptr) {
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
        if (problems != nullptr) {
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
    m_lastOpenFailure = OpenFailure::None;

    // The file is read, and the lock of the book looked at, before the open project is
    // closed, so the open project stays open when the book cannot be opened
    if (const OpenFailure failure = openFailure(manifestPath, &found);
        failure != OpenFailure::None) {
        return openingFailed(failure, found, problems);
    }

    // Close any existing project first
    if (isProjectOpen() && !closeProject(true)) {
        found.append(QStringLiteral("the open project cannot be closed"));
        return openingFailed(OpenFailure::CloseFailed, found, problems);
    }

    // Read again: closing saved the open project, which can be this one
    logger.info("Opening project: {}", manifestPath.toStdString());
    std::optional<BookProject> project = BookProject::load(manifestPath, found);
    if (!project) {
        return openingFailed(OpenFailure::Unreadable, found, problems);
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
            found.append(QStringLiteral("%1: the book is open in another program that is running")
                             .arg(manifestInfo.fileName()));
            return openingFailed(OpenFailure::OpenElsewhere, found, problems);
        }
    }

    // OpenSpec #00041: Open project database
    if (QString problem; !openDatabase(projectDir, readOnly, problem)) {
        found.append(problem);
        return openingFailed(OpenFailure::Database, found, problems);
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
        updatePackages(manifestPath, *m_project, installed);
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
                book() != nullptr ? book()->title.toStdString() : std::string());
    m_cardNames.reset();
    emit bookDictionaryChanged();
    emit projectOpened(toQString(m_projectPath));

    return true;
}

bool ProjectManager::openingFailed(OpenFailure failure, const QStringList& found,
                                   QStringList* problems) {
    m_lastOpenFailure = failure;
    for (const QString& line : found) {
        Logger::getInstance().error("openProject: {}", line.toStdString());
    }
    if (problems != nullptr) {
        problems->append(found);
    }
    return false;
}

bool ProjectManager::openDatabase(const QString& projectDir, bool readOnly, QString& problem) {
    QString databaseDir = projectDir;
    if (readOnly) {
        m_databaseCopy = std::make_unique<QTemporaryDir>();
        if (!m_databaseCopy->isValid() || !copyDatabase(projectDir, m_databaseCopy->path())) {
            m_databaseCopy.reset();
            problem = QStringLiteral("project.db: the database of the book cannot be read");
            return false;
        }
        databaseDir = m_databaseCopy->path();
    }
    m_database = std::make_unique<ProjectDatabase>();
    if (m_database->open(databaseDir)) {
        return true;
    }
    const QString error = m_database->lastError();
    m_database.reset();
    m_databaseCopy.reset();
    if (m_projectLock) {
        m_projectLock->release();
        m_projectLock.reset();
    }
    problem = QStringLiteral("project.db: the database of the book cannot be opened%1")
                  .arg(error.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(error));
    return false;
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

QString ProjectManager::getProjectPath() const {
    if (m_projectPath.empty()) {
        return {};
    }
    return toQString(m_projectPath);
}

QString ProjectManager::getManifestPath() const {
    if (m_manifestPath.empty()) {
        return {};
    }
    return toQString(m_manifestPath);
}

QString ProjectManager::imagesBaseFolder() const {
    const QString root = getProjectPath();
    return root.isEmpty() ? QString() : QDir(root).filePath(folderOf(BookPlace::Main, book()));
}

QString ProjectManager::filePathOf(const ProjectElement& element) const {
    if (element.file.isEmpty() || m_projectPath.empty()) {
        return {};
    }
    return QDir::cleanPath(QDir(getProjectPath()).filePath(element.file));
}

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

void ProjectManager::setWorkMode(WorkMode mode) {
    if (m_workMode != mode) {
        m_workMode = mode;
        Logger::getInstance().debug("Work mode changed to: {}", workModeName(mode));
        emit workModeChanged(mode);
    }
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
    for (const ProjectElement* element : allElementsOf(*m_project)) {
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
    if (element == nullptr || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return nullptr;
    }
    return &m_elementStates[elementId];
}

}  // namespace kalahari::core
