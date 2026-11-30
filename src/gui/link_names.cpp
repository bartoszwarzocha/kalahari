// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file link_names.cpp
/// @brief What the links of a material name in the open book

#include "kalahari/gui/link_names.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QCoreApplication>

#include <optional>

namespace kalahari::gui {

namespace {

/// The icons of the sections, as the Navigator has them
QString sectionIconId(core::BookPlace place) {
    switch (place) {
        case core::BookPlace::Front:
            return QStringLiteral("structure.frontmatter");
        case core::BookPlace::Back:
            return QStringLiteral("structure.backmatter");
        default:
            return QStringLiteral("structure.body");
    }
}

} // namespace

QString cardRoleName(const QString& role) {
    using core::LinkRoles;
    if (role == QLatin1String(LinkRoles::POINT_OF_VIEW)) {
        //: A role of a card in a chapter: the chapter is told by the character. In Polish:
        //: punkt widzenia
        return QCoreApplication::translate("LinkRoles", "point of view");
    }
    if (role == QLatin1String(LinkRoles::APPEARS)) {
        //: A role of a card in a chapter: the character or the item is in the chapter. In
        //: Polish: występuje
        return QCoreApplication::translate("LinkRoles", "appears");
    }
    if (role == QLatin1String(LinkRoles::MENTIONED)) {
        //: A role of a card in a chapter: the card is only spoken of. In Polish: wzmianka
        return QCoreApplication::translate("LinkRoles", "mentioned");
    }
    if (role == QLatin1String(LinkRoles::SETTING)) {
        //: A role of a card in a chapter: where the chapter takes place. In Polish: miejsce
        //: akcji
        return QCoreApplication::translate("LinkRoles", "setting");
    }
    return {};
}

QString linkTitle(const core::ProjectManager& book, const QString& link) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    if (const core::ProjectElement* element = project->findElement(link)) {
        return element->title;
    }
    for (qsizetype index = 0; index < project->books.size(); ++index) {
        if (const std::optional<core::BookPlace> place = project->linkedSection(link, index)) {
            return project->books.at(index).sectionName(*place);
        }
    }
    return {};
}

QIcon linkIcon(const core::ProjectManager& book, const QString& link, core::IconContext context) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    if (const core::ProjectElement* element = project->findElement(link)) {
        return NavigatorPanel::iconOf(book, *element, context);
    }
    for (qsizetype index = 0; index < project->books.size(); ++index) {
        if (const std::optional<core::BookPlace> place = project->linkedSection(link, index)) {
            return core::ArtProvider::getInstance().getIcon(sectionIconId(*place), context);
        }
    }
    return {};
}

QString linkPlace(const core::ProjectManager& book, const QString& link) {
    const core::BookProject* project = book.project();
    if (project == nullptr) {
        return {};
    }
    for (qsizetype index = 0; index < project->books.size(); ++index) {
        if (project->linkedSection(link, index)) {
            return NavigatorPanel::bookName(project->books.at(index));
        }
    }
    const core::ProjectElement* element = project->findElement(link);
    const std::optional<core::ElementPlace> at = project->placeOf(link);
    if (element == nullptr || !at) {
        return {};
    }
    if (at->place == core::BookPlace::Workshop) {
        return core::fillWords(QStringLiteral("{Kind:plural}"),
                               {{QStringLiteral("kind"), wordsOf(book, *element)}});
    }
    if (!at->groupId.isEmpty()) {
        if (const core::ProjectElement* group = project->findElement(at->groupId)) {
            return group->title;
        }
    }
    // The section of the element's own book, a volume of a series
    const qsizetype index = project->bookIndexOf(link);
    return index < 0 ? QString() : project->books.at(index).sectionName(at->place);
}

QString linkRoleName(const QString& role) {
    using core::LinkRoles;
    if (const QString card = cardRoleName(role); !card.isEmpty()) {
        return card;
    }
    if (role == QLatin1String(LinkRoles::QUOTED)) {
        //: A role of a link: a material quoted in the text of a chapter. In Polish: cytowany w
        //: tekście
        return QCoreApplication::translate("LinkRoles", "quoted in the text");
    }
    if (role == QLatin1String(LinkRoles::SOURCE)) {
        //: A role of a link: a material the text draws facts from. In Polish: źródło
        //: informacji
        return QCoreApplication::translate("LinkRoles", "source of information");
    }
    if (role == QLatin1String(LinkRoles::INSPIRATION)) {
        //: A role of a link. In Polish: inspiracja
        return QCoreApplication::translate("LinkRoles", "inspiration");
    }
    if (role == QLatin1String(LinkRoles::ILLUSTRATION)) {
        //: A role of a link: a picture of what the text tells. In Polish: ilustracja
        return QCoreApplication::translate("LinkRoles", "illustration");
    }
    if (role == QLatin1String(LinkRoles::TO_CHECK)) {
        //: A role of a link: something the writer still has to check. In Polish: do
        //: sprawdzenia
        return QCoreApplication::translate("LinkRoles", "to check");
    }
    return role;
}

QString linkDetails(const core::ElementLink& link) {
    QStringList parts;
    if (!link.role.isEmpty()) {
        parts << linkRoleName(link.role);
    }
    if (link.paragraph > 0 && core::LinkRoles::paragraphsShown()) {
        //: The paragraph of a chapter a link names, after its role. In Polish: akapit %1
        parts << QCoreApplication::translate("LinkRoles", "paragraph %1").arg(link.paragraph);
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace kalahari::gui
