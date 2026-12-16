// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_scenes.cpp
/// @brief ProjectManager: the scenes of a text – their plot and their text, written to its
///        chapter file

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <functional>
#include <memory>
#include <optional>

namespace kalahari::core {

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

}  // namespace kalahari::core
