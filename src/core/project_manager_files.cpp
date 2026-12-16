// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_files.cpp
/// @brief ProjectManager: files of the disk in the book – materials and texts added from
///        files, copies of materials, and the files of the folders no element has

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/standalone_file.h>
#include <kalahari/core/text_file.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/editor/clipboard_handler.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <cerrno>
#include <memory>
#include <optional>

namespace kalahari::core {

using projects::fileKey;
using projects::fileKeysOf;
using projects::folderOf;
using projects::scenesWith;
using projects::textStatuses;
using projects::writeWhole;

namespace {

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

/// Whether @p path is a file that can be read
bool isReadableFile(const QString& path) {
    const QFileInfo file(path);
    return file.isFile() && file.isReadable();
}

/// New material @p material as an element of @p kind for @p project, linked with the elements
/// it names that the project has
ProjectElement materialElement(const BookProject& project, const KindRef& kind,
                               const NewMaterial& material) {
    ProjectElement element = project.newElement(kind, material.title);
    element.url = material.url;
    element.cover = material.cover;
    element.publishing = material.publishing;
    element.description = material.description;
    element.source = material.source;
    element.quote = material.quote;
    const QString role = LinkRoles::suggestedFor(kind.kind->id);
    for (const QString& link : material.links) {
        if (element.linkTo(link) == nullptr && project.hasLinkTarget(link)) {
            element.links << ElementLink{.to = link,
                                         .role = role,
                                         .paragraph = 0,
                                         .excerpt = {},
                                         .note = {},
                                         .extra = {}};
        }
    }
    return element;
}

/// Write the file of new material @p material to @p target: a copy of its file, else its data
bool writeMaterial(const NewMaterial& material, const QString& target) {
    return QDir().mkpath(QFileInfo(target).absolutePath()) &&
           (material.filePath.isEmpty() ? writeWhole(target, material.data)
                                        : QFile::copy(material.filePath, target));
}

}  // namespace

namespace projects {

QString folderOf(BookPlace place, const ProjectBook* book) {
    if (place == BookPlace::Workshop) {
        return QString::fromLatin1(BookProject::WORKSHOP_FOLDER);
    }
    return book != nullptr && !book->folder.isEmpty() ? book->folder
                                           : QString::fromLatin1(BookProject::BOOK_FOLDER);
}

QString fileKey(const QString& path) {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return QDir::cleanPath(path).toCaseFolded();
#else
    return QDir::cleanPath(path);
#endif
}

QSet<QString> fileKeysOf(const BookProject& project, const QString& projectDir,
                         const QSet<QString>& skipped) {
    QSet<QString> keys;
    const QDir dir(projectDir);
    for (const ProjectElement* element : allElementsOf(project)) {
        if (!element->file.isEmpty() && !skipped.contains(element->id)) {
            keys.insert(fileKey(dir.filePath(element->file)));
        }
    }
    return keys;
}

bool writeWhole(const QString& path, const QByteArray& data) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

}  // namespace projects

QString ProjectManager::newMaterialFile(const QString& sourcePath) const {
    if (!m_project) {
        return {};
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
        return {};
    }
    QList<ProjectElement>* list = listForNew(kind, BookPlace::Workshop, QString());
    if (list == nullptr) {
        return {};
    }
    if (!kind.kind->isMaterial()) {
        logger.error("addMaterial: {} is not a kind of materials", kind.reference().toStdString());
        return {};
    }
    const bool copy = !material.filePath.isEmpty();
    if (copy && !isReadableFile(material.filePath)) {
        logger.error("addMaterial: {} is not a file that can be read",
                     material.filePath.toStdString());
        return {};
    }

    ProjectElement element = materialElement(*m_project, kind, material);
    element.bookId = volumeOfNew(element);
    // A copy of the file, or the data given
    QString target;
    if (copy || !material.data.isEmpty()) {
        const QString& name = copy ? material.filePath : material.fileName;
        element.file = newMaterialFile(name);
        target = filePathOf(element);
        if (!writeMaterial(material, target)) {
            logger.error("addMaterial: Cannot write {}", target.toStdString());
            QFile::remove(target);
            return {};
        }
    }

    const qsizetype at = newIndexIn(*list, kind);
    list->insert(at, element);
    if (!saveManifest()) {
        list->removeAt(at);
        QFile::remove(target);  // nothing without a file
        return {};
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
    if (element == nullptr || !element->file.isEmpty()) {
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
    if (current == nullptr) {
        logger.error("addBookFile: No project is open");
        return {};
    }
    if (refusesChange("addBookFile")) {
        return {};
    }

    ProjectElement file;
    file.id = m_project->newElementId();
    file.title = title;
    file.file = newBookFile();
    if (!writeChapterFile(file, QString())) {
        m_elementStates.remove(file.id);
        return {};
    }
    current->files.append(file);
    if (!saveManifest()) {
        current->files.removeLast();
        QFile::remove(filePathOf(file));
        m_elementStates.remove(file.id);
        return {};
    }

    logger.info("addBookFile: Added '{}' (id: {}) as {}", title.toStdString(),
                file.id.toStdString(), file.file.toStdString());
    return file.id;
}

QString ProjectManager::addFile(const QString& sourcePath, bool copy, const KindRef& kind,
                                const QString& title, BookPlace place, const QString& groupId,
                                qsizetype index) {
    auto& logger = Logger::getInstance();
    if (refusesChange("addFile")) {
        return {};
    }

    const ElementPlace at = placeOfNew(kind, place, groupId, index);
    QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (list == nullptr) {
        return {};
    }
    if (kind.kind->form != ElementForm::Text) {
        logger.error("addFile: {} is not a kind of text", kind.reference().toStdString());
        return {};
    }
    if (at.index > list->size()) {
        logger.error("addFile: The list has no place {}", at.index);
        return {};
    }
    const StandaloneFile::Type fileType = StandaloneFile::typeOf(sourcePath);
    if (fileType == StandaloneFile::Type::Unsupported) {
        logger.error("addFile: {} is neither a chapter nor a text file",
                     sourcePath.toStdString());
        return {};
    }

    ProjectElement element = m_project->newElement(kind, title);
    element.file = newChapterFile(kind, place);
    element.status = QStringLiteral("draft");
    const QString target = filePathOf(element);
    bool written = writeAddedFile(element, sourcePath, fileType);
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
        return {};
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

bool ProjectManager::writeAddedFile(ProjectElement& element, const QString& sourcePath,
                                    StandaloneFile::Type type) {
    if (type == StandaloneFile::Type::PlainText) {
        // Its lines become the chapter's paragraphs (the line end of the last line is not a
        // line of the text, see readTextFile())
        const std::optional<TextFileContent> content = readTextFile(sourcePath);
        return content.has_value() &&
               writeChapterFile(element, editor::ClipboardHandler::textToKml(content->text));
    }
    const QString target = filePathOf(element);
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !QFile::copy(sourcePath, target)) {
        return false;
    }
    // The chapter keeps its notes and its status
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(target);
    if (!chapter) {
        return false;
    }
    m_elementStates[element.id].notes = chapter->notes();
    if (textStatuses().contains(chapter->status())) {
        element.status = chapter->status();
    }
    return writeChapterFile(element, std::nullopt);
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
        if (std::ranges::none_of(folders, [&folder](const QString& listed) {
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
    return std::ranges::any_of(
        folders, [&folder](const QString& each) { return fileKey(each) == folder; });
}

QString ProjectManager::addUnassignedFile(const QString& file, const KindRef& kind,
                                          const QString& title, BookPlace place,
                                          const QString& groupId, qsizetype index) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("addUnassignedFile: No project is open");
        return {};
    }
    if (refusesChange("addUnassignedFile")) {
        return {};
    }

    // One of unassignedFiles()
    const QString relative = QDir::cleanPath(file);
    const QString path = QDir::cleanPath(QDir(getProjectPath()).filePath(relative));
    const QStringList unassigned = unassignedPaths();
    if (relative.isEmpty() || QDir::isAbsolutePath(relative) ||
        std::ranges::none_of(unassigned, [&path](const QString& free) {
            return fileKey(free) == fileKey(path);
        })) {
        logger.error("addUnassignedFile: {} is not a chapter file of the book or the Workshop "
                     "that no element has",
                     file.toStdString());
        return {};
    }
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        logger.error("addUnassignedFile: {} cannot be read", path.toStdString());
        return {};
    }

    const ElementPlace at = placeOfNew(kind, place, groupId, index);
    QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (list == nullptr) {
        return {};
    }
    if (kind.kind->form != ElementForm::Text) {
        logger.error("addUnassignedFile: {} is not a kind of text",
                     kind.reference().toStdString());
        return {};
    }
    // Nothing goes before the title page
    if (!BookProject::canBeAt(installedBookTypes(), *list, kind, at.index)) {
        logger.error("addUnassignedFile: An element of {} cannot be at place {} of its list",
                     kind.reference().toStdString(), at.index);
        return {};
    }

    // The element keeps the status of the file
    ProjectElement element = m_project->newElement(kind, title);
    element.file = relative;
    element.status = textStatuses().contains(chapter->status()) ? chapter->status()
                                                                 : QStringLiteral("draft");
    list->insert(at.index, element);
    if (!saveManifest()) {
        list->removeAt(at.index);
        return {};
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

}  // namespace kalahari::core
