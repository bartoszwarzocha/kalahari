// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_details.cpp
/// @brief ProjectManager: the details of an element – status, spread, first page, notes,
///        description and plot, own fields, rotation and cover

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/cover_material.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/page_start.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/spread.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace kalahari::core {

using projects::textStatuses;

bool ProjectManager::setStatus(const QString& elementId, const QString& status) {
    if (refusesChange("setStatus")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    // A spread has a status too, kept in the .klh file only
    const bool spread = element != nullptr && isSpread(*element);
    if (element == nullptr || (stateOf(elementId) == nullptr && !spread) ||
        !textStatuses().contains(status) || isBookFile(elementId)) {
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

bool ProjectManager::isSpread(const ProjectElement& element) {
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
    if (element == nullptr || stateOf(elementId) == nullptr || isBookFile(elementId)) {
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

PageStart ProjectManager::pageStartOf(const ProjectElement& element) {
    return resolvedPageStart(element.firstPage, kindPageStartOf(element), PageStart::Auto);
}

PageStart ProjectManager::kindPageStartOf(const ProjectElement& element) {
    const KindRef kind = kindOf(element);
    const PageStart texts = textsStartFromName(
        QString::fromStdString(SettingsManager::getInstance().get<std::string>(TEXTS_START_KEY)));
    return resolvedPageStart(PageStart::Auto, kind ? kind.kind->firstPage : PageStart::Auto,
                             texts);
}

QString ProjectManager::notes(const QString& elementId) const {
    // An element without a chapter file keeps them in the .klh file
    const ProjectElement* element = findElement(elementId);
    if (element != nullptr && (element->file.isEmpty() || formOf(*element) != ElementForm::Text)) {
        return element->description;
    }
    return m_elementStates.value(elementId).notes;
}

bool ProjectManager::setNotes(const QString& elementId, const QString& notes) {
    if (refusesChange("setNotes")) {
        return false;
    }
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr) {
        Logger::getInstance().warn("setNotes: Element not found: {}", elementId.toStdString());
        return false;
    }
    // An element without a chapter file keeps them in the .klh file
    if (stateOf(elementId) == nullptr) {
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

bool ProjectManager::isMaterial(const ProjectElement& element) {
    const KindRef kind = kindOf(element);
    return kind && kind.kind->isMaterial();
}

bool ProjectManager::changeDetails(const char* what, const QString& elementId,
                                   const std::function<void(ProjectElement&)>& change) {
    if (refusesChange(what)) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (element == nullptr) {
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

bool ProjectManager::setRotation(const QString& elementId, int rotation) {
    if (!ProjectElement::isRotation(rotation)) {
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

QStringList ProjectManager::fieldNames() const {
    QStringList names;
    if (!m_project) {
        return names;
    }
    for (const ProjectElement* element : allElementsOf(*m_project)) {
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

}  // namespace kalahari::core
