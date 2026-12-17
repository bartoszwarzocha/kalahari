// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_elements.cpp
/// @brief ProjectManager: the elements of the book – finding, adding, renaming and
///        removing them, and the files they have

#include <kalahari/core/project_manager.h>

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/detail/project_manager_internal.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/link_roles.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/spread.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace kalahari::core {

using projects::fileKey;
using projects::fileKeysOf;
using projects::startingText;
using projects::writeWhole;

namespace {

/// What the elements of a project lost with elements removed from it, with what they had
struct Unlinked {
    QList<std::pair<QString, QList<ElementLink>>> links;       ///< Elements and their links
    QList<std::pair<QString, QList<CardPortrait>>> portraits;  ///< Cards and their portraits
};

/// The elements of @p project lose their links to the elements @p removedIds, and the cards
/// the portraits that are their pictures
Unlinked unlinkRemoved(BookProject& project, const QSet<QString>& removedIds) {
    const auto removedLink = [&removedIds](const ElementLink& link) {
        return removedIds.contains(link.to);
    };
    const auto removedPortrait = [&removedIds](const CardPortrait& portrait) {
        return removedIds.contains(portrait.image);
    };
    Unlinked unlinked;
    for (const ProjectElement* each : allElementsOf(project)) {
        if (std::ranges::any_of(each->links, removedLink)) {
            unlinked.links.append({each->id, each->links});
        }
        const QList<CardPortrait>& portraits = each->card.portraits;
        if (std::ranges::any_of(portraits, removedPortrait)) {
            unlinked.portraits.append({each->id, portraits});
        }
    }
    for (const auto& [linkedId, links] : unlinked.links) {
        project.findElement(linkedId)->links.removeIf(removedLink);
    }
    for (const auto& [cardId, portraits] : unlinked.portraits) {
        project.findElement(cardId)->card.portraits.removeIf(removedPortrait);
    }
    return unlinked;
}

/// The elements of @p project get back what unlinkRemoved() took
void relink(BookProject& project, const Unlinked& unlinked) {
    for (const auto& [linkedId, links] : unlinked.links) {
        project.findElement(linkedId)->links = links;
    }
    for (const auto& [cardId, portraits] : unlinked.portraits) {
        project.findElement(cardId)->card.portraits = portraits;
    }
}

/// Whether @p kind is the kind of spreads: the program's own window (spread.h), which needs no
/// module
bool isSpreadKind(const KindRef& kind) {
    return kind.kind->form == ElementForm::Window &&
           kind.kind->editor == QLatin1String(SpreadData::EDITOR);
}

/// Whether a new element of @p kind can be at @p index of @p list; the log says why not. A kind
/// that opens in a window needs the module of its window (IWindowEditorProvider), unless it is
/// a spread, and nothing goes before the title page.
bool canAddAt(const BookTypeRegistry& registry, const KindRef& kind,
              const QList<ProjectElement>& list, qsizetype index) {
    auto& logger = Logger::getInstance();
    if (kind.kind->form == ElementForm::Window && !isSpreadKind(kind) &&
        windowEditorProvider(kind.kind->editor) == nullptr) {
        logger.error("addElement: Elements of {} open in a window that the program does not "
                     "have yet",
                     kind.reference().toStdString());
        return false;
    }
    if (!BookProject::canBeAt(registry, list, kind, index)) {
        logger.error("addElement: An element of {} cannot be at place {} of its list",
                     kind.reference().toStdString(), index);
        return false;
    }
    return true;
}

/// The first of @p takeInside that cannot go inside a new element of @p kind; empty when all
/// can. Only a group takes elements inside it: elements of the content of its part of the book
/// (@p partElements), which has no groups, each once, and only those that can be inside it.
QString cannotGoInside(const BookTypeRegistry& registry, const KindRef& kind,
                       const QList<ProjectElement>& partElements, const QStringList& takeInside) {
    if (takeInside.isEmpty()) {
        return {};
    }
    const QList<const ProjectElement*> content = BookProject::contentOf(registry, partElements);
    const auto canGo = [&registry, &kind, &content, &takeInside](const QString& insideId) {
        const auto inside = std::ranges::find_if(
            content, [&insideId](const ProjectElement* each) { return each->id == insideId; });
        const KindRef insideKind =
            inside != content.cend() ? BookProject::kindOf(registry, **inside) : KindRef{};
        return kind.kind->form == ElementForm::Group && insideKind &&
               insideKind.kind->allowsInside(kind.kind->id) && takeInside.count(insideId) == 1;
    };
    const auto cannot = std::ranges::find_if_not(takeInside, canGo);
    return cannot == takeInside.cend() ? QString() : *cannot;
}

/// Write the new file of a window element, @p path, as the module of its window makes it
/// (@p editor); a file that cannot be written whole is not left
bool writeWindowFile(const IWindowEditorProvider& editor, const QString& path) {
    if (QDir().mkpath(QFileInfo(path).absolutePath()) && writeWhole(path, editor.newFile())) {
        return true;
    }
    Logger::getInstance().error("addElement: Cannot write {}", path.toStdString());
    QFile::remove(path);
    return false;
}

}  // namespace

ProjectElement* ProjectManager::findElement(const QString& elementId) {
    return m_project ? m_project->findElement(elementId) : nullptr;
}

const ProjectElement* ProjectManager::findElement(const QString& elementId) const {
    return m_project ? m_project->findElement(elementId) : nullptr;
}

QStringList ProjectManager::titlesOf(const QStringList& elementIds) const {
    QStringList titles;
    for (const QString& id : elementIds) {
        if (const ProjectElement* element = findElement(id)) {
            titles << element->title;
        }
    }
    return titles;
}

const ProjectElement* ProjectManager::elementWithFile(const QString& path) const {
    if (!m_project || path.isEmpty()) {
        return nullptr;
    }
    // QFileInfo compares the files themselves when they are on the disk
    const QFileInfo file(path);
    for (const ProjectElement* element : allElementsOf(*m_project)) {
        if (!element->file.isEmpty() && QFileInfo(filePathOf(*element)) == file) {
            return element;
        }
    }
    return nullptr;
}

QString ProjectManager::addElement(const KindRef& kind, const QString& title, BookPlace place,
                                   const QString& groupId, qsizetype index,
                                   const NewElementContent& content) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("addElement: No project is open");
        return {};
    }
    if (refusesChange("addElement")) {
        return {};
    }
    if (!content.status.isEmpty() && !isTextStatus(content.status)) {
        logger.error("addElement: {} is not a status of text elements",
                     content.status.toStdString());
        return {};
    }

    // The project as it was comes back when the change cannot be saved. It shares its lists
    // with the project until they change, so it is taken before any pointer into them.
    const BookProject previous = *m_project;

    const ElementPlace at = placeOfNew(kind, place, groupId, index);
    const QList<ProjectElement>* list = listForNew(kind, place, at.groupId);
    if (list == nullptr || !canAddAt(installedBookTypes(), kind, *list, at.index)) {
        return {};
    }
    const QString outside = cannotGoInside(
        installedBookTypes(), kind, m_project->elementsIn(place, currentBookIndex()),
        content.takeInside);
    if (!outside.isEmpty()) {
        logger.error("addElement: {} cannot go inside a new element of {}",
                     outside.toStdString(), kind.reference().toStdString());
        return {};
    }

    const std::optional<ProjectElement> element =
        newElementOf(kind, title, place, content.text, content.status);
    if (!element) {
        return {};
    }
    insertTaking(*element, place, at, content.takeInside);
    if (!saveManifest()) {
        *m_project = previous;
        if (!element->file.isEmpty()) {
            QFile::remove(filePathOf(*element));
        }
        m_elementStates.remove(element->id);
        return {};
    }

    logger.info("addElement: Added '{}' ({}, id: {}) with {} elements inside it",
                title.toStdString(), kind.reference().toStdString(), element->id.toStdString(),
                content.takeInside.size());
    sayIfCard(kind, element->id);
    return element->id;
}

QString ProjectManager::addToWorkshop(const KindRef& kind, const QString& title,
                                      const std::optional<QString>& text) {
    const BookProject before = *m_project;
    const QList<KindRef> offered = m_project->kindsIn(installedBookTypes(), BookPlace::Workshop);
    if (!offered.contains(kind)) {
        m_project->kinds.append(kind.kindReference());
    }
    QString elementId = addElement(kind, title, BookPlace::Workshop, QString(), -1, {.text = text});
    if (elementId.isEmpty()) {
        *m_project = before;
    }
    return elementId;
}

std::optional<ProjectElement> ProjectManager::newElementOf(const KindRef& kind,
                                                           const QString& title, BookPlace place,
                                                           const std::optional<QString>& text,
                                                           const QString& status) {
    ProjectElement element = m_project->newElement(kind, title);
    if (kind.kind->isCard()) {
        element.card.color = newCardColor();
    }
    const QString textStatus = status.isEmpty() ? QStringLiteral("draft") : status;
    if (kind.kind->form == ElementForm::Text) {
        element.file = newChapterFile(kind, place);
        element.status = textStatus;
        // The text given, else the text of the kind's template
        const ProjectBook* current = book();
        const QString kml = text.has_value() || current == nullptr
                                ? text.value_or(QString())
                                : startingText(kind, *current);
        if (!writeChapterFile(element, kml)) {
            m_elementStates.remove(element.id);
            return std::nullopt;
        }
    } else if (isSpreadKind(kind)) {
        // A spread has no file: its settings are in the .klh file, the new ones as the
        // Settings say
        element.spread = SpreadData::ofSettings();
        element.status = textStatus;
    } else if (kind.kind->form == ElementForm::Window) {
        // A window kind of a module: the module writes its new file (canAddAt() found it)
        const std::shared_ptr<IWindowEditorProvider> editor =
            windowEditorProvider(kind.kind->editor);
        element.file = newMaterialFile(kind.kind->id + QLatin1Char('.') + editor->fileSuffix());
        if (!writeWindowFile(*editor, filePathOf(element))) {
            return std::nullopt;
        }
    }
    return element;
}

void ProjectManager::insertTaking(const ProjectElement& element, BookPlace place,
                                  const ElementPlace& at, const QStringList& takeInside) {
    const auto listAt = [this, place, &at]() {
        return at.groupId.isEmpty() ? &m_project->elementsIn(place, currentBookIndex())
                                    : &m_project->findElement(at.groupId)->elements;
    };
    QList<ProjectElement>* list = listAt();
    if (takeInside.isEmpty()) {
        list->insert(at.index, element);
        return;
    }
    // It still goes before the element that was at its place and that it does not take
    QString beforeId;
    for (qsizetype i = at.index; i < list->size() && beforeId.isEmpty(); ++i) {
        if (!takeInside.contains(list->at(i).id)) {
            beforeId = list->at(i).id;
        }
    }
    ProjectElement group = element;
    for (const QString& insideId : takeInside) {
        if (std::optional<ProjectElement> inside = m_project->takeElement(insideId)) {
            group.elements.append(*inside);
        }
    }
    // The groups stay where they are, but their lists can move in memory
    list = listAt();
    const auto before = std::ranges::find_if(
        *list, [&beforeId](const ProjectElement& each) { return each.id == beforeId; });
    list->insert(before, group);
}

bool ProjectManager::canAdd(const KindRef& kind) {
    return kind && !kind.kind->retired &&
           (kind.kind->form != ElementForm::Window || kind.kind->isMaterial() ||
            kind.kind->editor == QLatin1String(SpreadData::EDITOR) ||
            windowEditorProvider(kind.kind->editor) != nullptr);
}

bool ProjectManager::renameElement(const QString& elementId, const QString& title) {
    if (refusesChange("renameElement")) {
        return false;
    }
    ProjectElement* element = findElement(elementId);
    if (element == nullptr) {
        Logger::getInstance().warn("renameElement: Element not found: {}",
                                   elementId.toStdString());
        return false;
    }
    const QString previous = element->title;
    element->title = title;
    if (!saveManifest()) {
        element->title = previous;
        return false;
    }
    // The chapter file has the title too
    if (stateOf(elementId) != nullptr && !writeChapterFile(*element, std::nullopt)) {
        Logger::getInstance().warn("renameElement: The title of {} is not in its chapter file",
                                   elementId.toStdString());
    }
    emit elementRenamed(elementId);
    return true;
}

std::optional<ProjectElement> ProjectManager::removeElement(const QString& elementId) {
    if (!m_project || refusesChange("removeElement")) {
        return std::nullopt;
    }
    qsizetype index = -1;
    QList<ProjectElement>* list = m_project->listOf(elementId, &index);
    if (list == nullptr) {
        Logger::getInstance().warn("removeElement: Element not found: {}",
                                   elementId.toStdString());
        return std::nullopt;
    }
    ProjectElement element = list->takeAt(index);
    QList<const ProjectElement*> removed{&element};
    removed << allElementsIn(std::as_const(element.elements));

    // The links to the element and to the elements inside it go with it, and so do the
    // portraits of cards that are their pictures
    QSet<QString> removedIds;
    for (const ProjectElement* gone : removed) {
        removedIds.insert(gone->id);
    }
    const Unlinked unlinked = unlinkRemoved(*m_project, removedIds);

    if (!saveManifest()) {
        relink(*m_project, unlinked);
        list->insert(index, element);
        return std::nullopt;
    }

    // The program forgets the element and the elements inside it; their files stay
    bool linksGone = !unlinked.links.isEmpty();
    for (const ProjectElement* gone : removed) {
        m_elementStates.remove(gone->id);
        linksGone = linksGone || !gone->links.isEmpty();
    }
    Logger::getInstance().info("removeElement: Removed '{}' (id: {})",
                               element.title.toStdString(), elementId.toStdString());
    releaseCardNames(removedIds);
    if (linksGone) {
        emit linksChanged();
    }
    for (const auto& card : unlinked.portraits) {
        emit cardChanged(card.first);
    }
    return element;
}

QStringList ProjectManager::filesOf(const ProjectElement& element) const {
    QList<const ProjectElement*> inside{&element};
    inside << allElementsIn(element.elements);
    QSet<QString> ids;
    for (const ProjectElement* each : inside) {
        ids.insert(each->id);
    }
    // Files that other elements have too stay
    const QSet<QString> elsewhere =
        m_project ? fileKeysOf(*m_project, getProjectPath(), ids) : QSet<QString>();

    QStringList files;
    QSet<QString> listed;
    for (const ProjectElement* each : inside) {
        const QString path = filePathOf(*each);
        if (path.isEmpty() || !QFileInfo(path).isFile()) {
            continue;
        }
        const QString key = fileKey(path);
        if (!elsewhere.contains(key) && !listed.contains(key)) {
            files.append(path);
            listed.insert(key);
        }
    }
    return files;
}

QList<ProjectElement>* ProjectManager::listForNew(const KindRef& kind, BookPlace place,
                                                  const QString& groupId) {
    auto& logger = Logger::getInstance();
    if (!m_project) {
        logger.error("No project is open");
        return nullptr;
    }
    if (!kind) {
        logger.error("A new element needs a kind");
        return nullptr;
    }

    QList<ProjectElement>* list = nullptr;
    if (groupId.isEmpty()) {
        list = &m_project->elementsIn(place, currentBookIndex());
    } else {
        ProjectElement* group = m_project->findElement(groupId);
        if (group == nullptr || formOf(*group) != ElementForm::Group) {
            logger.error("The project has no group {}", groupId.toStdString());
            return nullptr;
        }
        list = &group->elements;
    }

    // Kinds the project offers there, below their limits
    const QList<KindRef> kinds = kindsFor(place, groupId);
    if (!kinds.contains(kind)) {
        logger.error("An element of {} cannot be added there", kind.reference().toStdString());
        return nullptr;
    }
    return list;
}

}  // namespace kalahari::core
