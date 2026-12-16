// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_older_books.cpp
/// @brief ProjectManager: books of older versions of Kalahari – a book of the first
///        .klh format converted, and the materials kept the old way made elements

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/old_book_conversion.h>
#include <kalahari/core/project_lock.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/editor/clipboard_handler.h>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <cerrno>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::core {

namespace {

/// Kind of the materials of earlier versions (MaterialKinds::OLD_MATERIAL)
KindReference oldMaterialKind() {
    return {.packageId = QString::fromLatin1(ProjectManager::BASE_PACKAGE),
            .kindId = QString::fromLatin1(MaterialKinds::OLD_MATERIAL)};
}

/// Reads .klh file @p manifestPath of a book of an older version to @p data, and its JSON to
/// @p json
/// @return Why the book cannot be converted: the file cannot be read, the book is not of an
///         older version or it is open in another program that is running; empty when it can
QString readOlderBook(const QString& manifestPath, QByteArray& data, QJsonObject& json) {
    const QFileInfo manifestInfo(manifestPath);
    const QString name = manifestInfo.fileName();
    QFile file(manifestPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return QStringLiteral("%1: cannot be read").arg(name);
    }
    data = file.readAll();
    const QJsonDocument document = QJsonDocument::fromJson(data);
    if (!document.isObject() || !BookProject::isOlderFormat(document.object())) {
        return QStringLiteral("%1: not a book of an older version of Kalahari").arg(name);
    }
    const QString projectDir = manifestInfo.absolutePath();
    if (ProjectLock::isHeldByOther(projectDir)) {
        const QString lock = QDir::toNativeSeparators(ProjectLock::lockFilePath(projectDir));
        return QStringLiteral("%1: the book is open in another program that is running (%2)")
            .arg(name, lock);
    }
    json = document.object();
    return {};
}

/// Copies .klh file @p manifestPath, read as @p data, to @p copy, where it stays as it was read
bool copyOldFile(const QString& manifestPath, const QByteArray& data, const QString& copy) {
    if (!QFile::copy(manifestPath, copy)) {
        return false;
    }
    QFile copied(copy);
    const bool same = copied.open(QIODevice::ReadOnly) && copied.readAll() == data;
    copied.close();
    if (!same) {
        QFile::remove(copy);
    }
    return same;
}

/// Puts the kinds of the materials and the working notes in place of the old kind of
/// materials in @p kinds, the kinds a book of its own type takes
/// @return Whether @p kinds had the old kind
bool replaceOldMaterialKind(QList<KindReference>& kinds) {
    const KindReference old = oldMaterialKind();
    const qsizetype at = kinds.indexOf(old);
    if (at < 0) {
        return false;
    }
    kinds.removeAll(old);
    qsizetype next = at;
    for (const QString& kindId :
         QStringList{QString::fromLatin1(MaterialKinds::WORK_NOTE)} + MaterialKinds::all()) {
        const KindReference reference{
            .packageId = QString::fromLatin1(ProjectManager::BASE_PACKAGE), .kindId = kindId};
        if (!kinds.contains(reference)) {
            kinds.insert(next++, reference);
        }
    }
    return true;
}

}  // namespace

bool ProjectManager::convertOlderBook(const QString& manifestPath, QString* copyPath,
                                      QStringList* otherFiles, QStringList* problems) {
    auto& logger = Logger::getInstance();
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

    QByteArray data;
    QJsonObject json;
    if (const QString problem = readOlderBook(manifestPath, data, json); !problem.isEmpty()) {
        return fail(problem);
    }
    OldBookConversion conversion = OldBookConversion::convert(
        json, QFileInfo(manifestPath).absolutePath(), installedBookTypes());
    found.append(conversion.problems);
    if (!conversion.project) {
        return fail(QString());
    }

    // The old file stays beside the new one as it was read; the new one replaces it in one step
    const QString name = QFileInfo(manifestPath).fileName();
    const QString copy = OldBookConversion::copyPathFor(manifestPath);
    if (!copyOldFile(manifestPath, data, copy)) {
        return fail(QStringLiteral("%1: the copy of the old file cannot be made (%2)")
                        .arg(name, QDir::toNativeSeparators(copy)));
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
    if (copyPath != nullptr) {
        *copyPath = copy;
    }
    if (otherFiles != nullptr) {
        *otherFiles = conversion.otherFiles;
    }
    return true;
}

void ProjectManager::convertOldMaterials() {
    auto& logger = Logger::getInstance();
    // The book as it was, for a book that cannot be saved; then the files of the new notes
    const BookProject before = *m_project;
    QStringList noteFiles;
    const int kinds = convertOldMaterialElements(noteFiles);
    const bool listChanged = replaceOldMaterialKind(m_project->kinds);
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

int ProjectManager::convertOldMaterialElements(QStringList& noteFiles) {
    const KindRef workNote = installedBookTypes().findKind(QString::fromLatin1(BASE_PACKAGE),
                                                  QString::fromLatin1(MaterialKinds::WORK_NOTE));
    const KindReference old = oldMaterialKind();
    int kinds = 0;
    for (ProjectElement& element : m_project->workshop.elements) {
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
        const ProjectElement material = element;
        element.kind.kindId = workNote.kind->id;
        element.file = newChapterFile(workNote, BookPlace::Workshop);
        element.status = QStringLiteral("draft");
        if (!writeChapterFile(element, editor::ClipboardHandler::textToKml(element.description))) {
            Logger::getInstance().warn("convertOldMaterials: '{}' stays a material: its note "
                                       "cannot be written",
                                       element.title.toStdString());
            element = material;
            continue;
        }
        noteFiles << filePathOf(element);
        element.description.clear();
    }
    return kinds;
}

}  // namespace kalahari::core
