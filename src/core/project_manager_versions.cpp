// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_versions.cpp
/// @brief ProjectManager: the versions of the texts – kept, renamed, removed, and deleted
///        with their files

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <optional>

namespace kalahari::core {

namespace {

/// Removes the oldest automatic versions of @p versions beyond the number the settings keep
void removeOldAutomatic(ChapterVersions& versions) {
    const int keep =
        SettingsManager::getInstance().get<int>(ChapterVersions::KEEP_AUTOMATIC_SETTING);
    if (versions.removeOldAutomatic(keep) < 0) {
        Logger::getInstance().warn("keepVersion: The old versions of {} stay",
                                   versions.file().toStdString());
    }
}

}  // namespace

std::optional<ChapterVersions> ProjectManager::versionsOf(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || element->file.isEmpty() || formOf(*element) != ElementForm::Text ||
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
            if (version != nullptr) {
                *version = *newest;
            }
            return VersionKept::Same;
        }
    }

    const std::optional<ChapterVersion> added = versions->add(kml, about);
    if (!added) {
        return VersionKept::Failed;
    }
    if (version != nullptr) {
        *version = *added;
    }
    if (automatic) {
        removeOldAutomatic(*versions);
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
    const std::chrono::minutes gap(
        std::max(settings.get<int>(ChapterVersions::ON_SAVE_MINUTES_SETTING), 0));
    // A version kept "later" than now (the clock was turned back) does not stop the next one
    const qint64 since = last ? last->secsTo(QDateTime::currentDateTimeUtc()) : -1;
    if (since >= 0 && std::chrono::seconds(since) < gap) {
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

}  // namespace kalahari::core
