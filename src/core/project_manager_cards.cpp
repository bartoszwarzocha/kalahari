// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file project_manager_cards.cpp
/// @brief ProjectManager: the cards of the Workshop – their values, colors, titles and
///        pictures, and the relations between them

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
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/volume_materials.h>
#include <kalahari/core/window_editor_provider.h>

#include <cerrno>
#include <functional>
#include <memory>
#include <optional>

namespace kalahari::core {

using projects::cardColorsOf;

namespace {

/// Whether @p kind is the kind of cards @p kindId of package @p packageId
bool isCardKind(const KindRef& kind, const QString& packageId, const QString& kindId) {
    return kind && kind.kind->isCard() && kind.kind->id == kindId && kind.package != nullptr &&
           kind.package->id == packageId;
}

}  // namespace

namespace projects {

QStringList cardColorsOf(const BookProject& project) {
    QStringList colors;
    for (const ProjectElement* each : allElementsOf(project)) {
        if (!each->card.color.isEmpty()) {
            colors << each->card.color;
        }
    }
    return colors;
}

}  // namespace projects

bool ProjectManager::isCard(const ProjectElement& element) {
    const KindRef kind = kindOf(element);
    return kind && kind.kind->isCard();
}

bool ProjectManager::setCard(const QString& elementId, const CardData& card) {
    const ProjectElement* element = findElement(elementId);
    if (element != nullptr && !isCard(*element)) {
        Logger::getInstance().warn("setCard: {} is not a card", elementId.toStdString());
        return false;
    }
    const bool changed = element != nullptr && element->card != card;
    const bool saved = changeDetails("setCard", elementId,
                                     [&card](ProjectElement& each) { each.card = card; });
    if (saved && changed) {
        emit cardChanged(elementId);
    }
    return saved;
}

bool ProjectManager::setCardValue(const QString& elementId, const QString& fieldId,
                                  const QString& value) {
    const ProjectElement* element = findElement(elementId);
    if (element == nullptr) {
        Logger::getInstance().warn("setCardValue: Element not found: {}",
                                   elementId.toStdString());
        return false;
    }
    CardData card = element->card;
    if (value.isEmpty()) {
        card.values.remove(fieldId);
    } else {
        card.values.insert(fieldId, value);
    }
    return setCard(elementId, card);
}

QString ProjectManager::newCardColor() const {
    return CardColors::next(CardColors::palette(),
                            m_project ? cardColorsOf(*m_project) : QStringList());
}

QStringList ProjectManager::cardTitles(const QString& packageId, const QString& kindId,
                                       const QString& exceptId) const {
    QStringList titles;
    if (!m_project) {
        return titles;
    }
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
        const QString title = element->title.trimmed();
        if (element->id != exceptId && !title.isEmpty() && !titles.contains(title) &&
            isCardKind(kindOf(*element), packageId, kindId)) {
            titles << title;
        }
    }
    titles.sort(Qt::CaseInsensitive);
    return titles;
}

QList<const ProjectElement*> ProjectManager::pictureMaterials() const {
    QList<const ProjectElement*> pictures;
    if (!m_project) {
        return pictures;
    }
    for (const ProjectElement* element : allElementsIn(m_project->workshop.elements)) {
        if (isMaterial(*element) && !element->file.isEmpty() &&
            MaterialKinds::isPictureName(element->file)) {
            pictures << element;
        }
    }
    return pictures;
}

bool ProjectManager::addRelation(const QString& cardId, const QString& otherId,
                                 const QString& relationId, const QString& note) {
    const std::optional<RelationInfo> relation =
        CardRelations(*this).offered(cardId, otherId, relationId);
    if (!relation) {
        Logger::getInstance().warn("addRelation: {} is no relation of {} with {}",
                                   relationId.toStdString(), cardId.toStdString(),
                                   otherId.toStdString());
        return false;
    }
    const bool saved = changeProject("addRelation", [&](BookProject& project) {
        card_links::addRelation(project, cardId, otherId, *relation, note);
    });
    if (saved) {
        relationsChanged({cardId, otherId});
    }
    return saved;
}

bool ProjectManager::removeRelation(const ShownRelation& relation) {
    const bool saved = changeProject("removeRelation", [&relation](BookProject& project) {
        card_links::removeRelation(project, relation);
    });
    if (saved) {
        relationsChanged({relation.ownerId, relation.linkTo});
    }
    return saved;
}

bool ProjectManager::replaceRelation(const QString& cardId, const ShownRelation& relation,
                                     const QString& otherId, const QString& relationId,
                                     const QString& note) {
    const std::optional<RelationInfo> info =
        CardRelations(*this).offered(cardId, otherId, relationId);
    if (!info) {
        Logger::getInstance().warn("replaceRelation: {} is no relation of {} with {}",
                                   relationId.toStdString(), cardId.toStdString(),
                                   otherId.toStdString());
        return false;
    }
    const bool saved = changeProject("replaceRelation", [&](BookProject& project) {
        card_links::removeRelation(project, relation);
        card_links::addRelation(project, cardId, otherId, *info, note);
    });
    if (saved) {
        relationsChanged({cardId, relation.otherId, otherId});
    }
    return saved;
}

QString ProjectManager::ownRelation(const QString& kind, const QString& otherKind,
                                    const QString& name, const QString& inverseName) {
    if (name.trimmed().isEmpty() || inverseName.trimmed().isEmpty()) {
        return {};
    }
    QString id;
    const bool saved = changeProject("ownRelation", [&](BookProject& project) {
        id = card_links::ownRelation(project.workshop.relations, kind, otherKind, name,
                                     inverseName);
    });
    return saved ? id : QString();
}

QString ProjectManager::cardFieldText(const QString& cardId, const QString& fieldId) const {
    const ProjectElement* card = findElement(cardId);
    if (card == nullptr) {
        return {};
    }
    const KindRef kind = kindOf(*card);
    const CardField* field = cardField(kind, fieldId);
    if (field != nullptr) {
        if (const ProjectElement* named = CardRelations(*this).fieldCard(*card, *field)) {
            return named->title;
        }
    }
    return card->card.value(fieldId);
}

bool ProjectManager::setCardFieldText(const QString& cardId, const QString& fieldId,
                                      const QString& text) {
    const ProjectElement* card = findElement(cardId);
    const std::optional<FieldChange> change =
        card != nullptr ? CardRelations(*this).fieldChange(*card, fieldId, text) : std::nullopt;
    if (!change) {
        return setCardValue(cardId, fieldId, text);
    }
    const bool saved = changeProject("setCardFieldText", [&](BookProject& project) {
        card_links::setFieldCard(project, cardId, change->relation, change->named);
        card_links::setValue(project, cardId, fieldId, change->value);
    });
    if (saved) {
        relationsChanged({cardId, change->before, change->named});
    }
    return saved;
}

bool ProjectManager::changeProject(const char* what,
                                   const std::function<void(BookProject&)>& change) {
    if (!m_project || refusesChange(what)) {
        return false;
    }
    // The project as it was, to put back when the file cannot be written
    const BookProject before = *m_project;
    change(*m_project);
    if (*m_project == before) {
        return true;
    }
    if (!saveManifest()) {
        *m_project = before;
        return false;
    }
    return true;
}

void ProjectManager::relationsChanged(const QStringList& cardIds) {
    QStringList told;
    for (const QString& cardId : cardIds) {
        if (!cardId.isEmpty() && !told.contains(cardId)) {
            told << cardId;
            emit cardChanged(cardId);
        }
    }
    emit linksChanged();
}

}  // namespace kalahari::core
