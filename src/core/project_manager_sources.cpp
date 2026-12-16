// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_sources.cpp
/// @brief ProjectManager: sources, bookmarks and quotes – the bibliographic descriptions
///        of materials, what the reader of a file noted, and the style of the bibliography

#include <kalahari/core/project_manager.h>

#include <kalahari/core/bibliography.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/source_description.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <functional>
#include <memory>
#include <optional>

namespace kalahari::core {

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
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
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
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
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

}  // namespace kalahari::core
