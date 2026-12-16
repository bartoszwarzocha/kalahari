// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_links.cpp
/// @brief ProjectManager: the links of the elements – with other elements and with
///        paragraphs of texts, and the elements linked with an element

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_document.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <algorithm>
#include <cerrno>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>

namespace kalahari::core {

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
            std::ranges::any_of(kept, [&link, relation](const ElementLink& each) {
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
    auto had = std::ranges::find_if(
        links, [&elementId](const ElementLink& link) { return link.to == elementId; });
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

QList<const ProjectElement*> ProjectManager::materialsLinkedTo(const QString& link) const {
    QList<const ProjectElement*> linked;
    if (!m_project || link.isEmpty()) {
        return linked;
    }
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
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
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
        if (element->linkTo(link) != nullptr && isCard(*element)) {
            linked << element;
        }
    }
    return linked;
}

}  // namespace kalahari::core
