// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_statistics.cpp
/// @brief ProjectManager: the words and statuses of the texts of the book

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/text_statistics.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace kalahari::core {

int TextStatistics::mainTexts(const KindRef& mainKind) const {
    if (!mainKind) {
        return elements;
    }
    const auto it = kinds.find(mainKind.reference());
    return it == kinds.end() ? 0 : it->second;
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
    const WordCountRules rules = wordCountRules();
    TextStatistics statistics;
    for (const ProjectElement* element : allElementsIn(elements)) {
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

}  // namespace kalahari::core
