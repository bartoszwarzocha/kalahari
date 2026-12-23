// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_texts.cpp
/// @brief ProjectManager: the texts of the elements – reading them, keeping the unsaved
///        ones, saving them to their chapter files, and new chapter files

#include <kalahari/core/project_manager.h>

#include <kalahari/core/ascii_characters.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::core {

using projects::folderOf;
using projects::freeChapterFile;
using projects::scenesWith;

namespace {

/// Name of the chapter files of the files of a book outside its text: file_001.kchapter
constexpr QLatin1String BOOK_FILE_NAME("file");

/// Makes the links of @p links to element @p elementId, whose paragraphs are @p paragraphs, name
/// their paragraphs again: by number while it begins with the excerpt, else where the excerpt
/// went; the excerpt follows a beginning the writer changed
/// @return Whether a link changed
bool followParagraphs(QList<ElementLink>& links, const QString& elementId,
                      const QStringList& paragraphs) {
    bool changed = false;
    for (ElementLink& link : links) {
        const int number = link.to == elementId && link.paragraph > 0
                               ? LinkRoles::paragraphOf(paragraphs, link)
                               : 0;
        if (number <= 0) {
            continue;
        }
        ElementLink followed = link;
        followed.paragraph = number;
        followed.excerpt = LinkRoles::excerptOf(paragraphs.at(number - 1));
        if (followed != link) {
            link = followed;
            changed = true;
        }
    }
    return changed;
}

}  // namespace

namespace projects {

QList<KmlScene> scenesWith(const QString& kml, const WordTally& words) {
    if (!kml.contains(QLatin1String("<scene-break"))) {
        return {KmlScene{.plot = ScenePlot(), .words = words}};
    }
    return ChapterDocument::kmlScenes(kml);
}

QString freeChapterFile(const BookProject& project, const QString& projectDir,
                        const QString& folder, const QString& kindId) {
    static const QRegularExpression notPlain(QStringLiteral("[^A-Za-z0-9_]"));
    QString name = kindId.isEmpty() ? QStringLiteral("chapter") : kindId;
    name.replace(notPlain, QStringLiteral("_"));

    const QDir dir(projectDir);
    for (int number = 1;; ++number) {
        const QString file = QStringLiteral("%1/%2_%3.kchapter")
                                 .arg(folder, name)
                                 .arg(number, 3, DECIMAL_BASE, QLatin1Char('0'));
        if (!project.hasFile(file) && !QFileInfo::exists(dir.filePath(file)) &&
            !QFileInfo::exists(ChapterVersions::folderOf(projectDir, file))) {
            return file;
        }
    }
}

QString startingText(const KindRef& kind, const ProjectBook& book) {
    if (!kind || kind.kind->templateFile.isEmpty()) {
        return {};
    }
    const QString path = QDir(kind.package->directory).filePath(kind.kind->templateFile);
    const std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        Logger::getInstance().warn("The template {} cannot be read, so the element starts "
                                   "empty",
                                   path.toStdString());
        return {};
    }
    QString kml = chapter->kml();
    kml.replace(QStringLiteral("{title}"), book.title.toHtmlEscaped());
    kml.replace(QStringLiteral("{author}"), book.author.toHtmlEscaped());
    return kml;
}

}  // namespace projects

QString ProjectManager::loadChapterContent(const QString& elementId) {
    auto& logger = Logger::getInstance();
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || stateOf(elementId) == nullptr) {
        logger.warn("loadChapterContent: Not a text element with a file: {}",
                    elementId.toStdString());
        return {};
    }

    const QString path = filePathOf(*element);
    std::optional<ChapterDocument> chapter = ChapterDocument::load(path);
    if (!chapter) {
        logger.error("loadChapterContent: Cannot read {}", path.toStdString());
        return {};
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
    for (const ProjectElement* element : allElementsOf(*m_project)) {
        if (!element->file.isEmpty() && formOf(*element) == ElementForm::Text) {
            ids.append(element->id);
        }
    }
    return ids;
}

QString ProjectManager::chapterText(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
        return {};
    }
    if (const auto state = m_elementStates.constFind(elementId);
        state != m_elementStates.cend() && state->loaded) {
        return state->content;
    }
    return savedChapterText(elementId);
}

QString ProjectManager::savedChapterText(const QString& elementId) const {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || element->file.isEmpty() || formOf(*element) != ElementForm::Text) {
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
    if (element == nullptr || stateOf(elementId) == nullptr) {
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
    // The elements whose links change, with the links they had
    const QStringList paragraphs = paragraphsOf(elementId);
    QList<std::pair<ProjectElement*, QList<ElementLink>>> moved;
    for (ProjectElement* each : allElementsOf(*m_project)) {
        const QList<ElementLink> links = each->links;
        if (followParagraphs(each->links, elementId, paragraphs)) {
            moved.append({each, links});
        }
    }
    if (moved.isEmpty()) {
        return;
    }
    if (!saveManifest()) {
        for (const auto& [element, links] : moved) {
            element->links = links;
        }
        return;
    }
    emit linksChanged();
}

bool ProjectManager::saveChapterDetails(const QString& elementId) {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr || stateOf(elementId) == nullptr) {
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

std::vector<QString> ProjectManager::getDirtyElements() const {
    std::vector<QString> dirtyIds;
    if (!m_project) {
        return dirtyIds;
    }
    for (const ProjectElement* element : allElementsOf(*m_project)) {
        const auto state = m_elementStates.constFind(element->id);
        if (state != m_elementStates.cend() && (state->dirty || state->waitingPoints)) {
            dirtyIds.push_back(element->id);
        }
    }
    return dirtyIds;
}

bool ProjectManager::saveAllDirty() {
    std::vector<QString> const dirtyIds = getDirtyElements();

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

}  // namespace kalahari::core
