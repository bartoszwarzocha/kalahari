// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel_icons.cpp
/// @brief NavigatorPanel: the icons of the nodes

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/publishing_names.h"

#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QMimeDatabase>
#include <QSize>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <utility>

namespace kalahari::gui {

using navigator::CARD_ROLE;
using navigator::ICON_ROLE;
using navigator::ID_ROLE;
using navigator::typeOf;

namespace {

/// Icon of a file of the book outside its text, as New File shows an empty text file
constexpr QLatin1String BOOK_FILE_ICON("common.file");
/// Icon of the text elements, of the files of texts and of the nodes of an unknown type
constexpr QLatin1String TEXT_ICON("template.chapter");

/// @p icon as a disabled item shows it: grey, for the files that are not in the book and for
/// a book open read-only
QIcon greyIcon(const QIcon& icon, int size) {
    QIcon grey;
    grey.addPixmap(icon.pixmap(QSize(size, size), QIcon::Disabled));
    return grey;
}

/// Whether an item of @p type is of the open book: not one of the files open outside it
bool isBookType(const QString& type) {
    return type != QLatin1String("other_files") && type != QLatin1String("standalone_file");
}

/// Whether an item of @p type is "Unassigned Files" or one of its files, which are grey
bool isUnassignedType(const QString& type) {
    return type == QLatin1String("unassigned_files") || type == QLatin1String("unassigned_file");
}

/// ArtProvider id of the icon of the elements of @p form without an icon of their own
QString formIconId(core::ElementForm form) {
    switch (form) {
    case core::ElementForm::Group:
        return QStringLiteral("structure.part");
    case core::ElementForm::Window:
        return QStringLiteral("common.file");
    case core::ElementForm::Text:
        break;
    }
    return TEXT_ICON;
}

/// The icon of material @p element, which shows where it comes from: a picture or another
/// file, a web page, a picture on the web, neither; empty for a file that is no picture
QString materialIconId(const core::ProjectElement& element) {
    switch (materialSourceOf(element)) {
    case MaterialSource::Page:
        return QStringLiteral("material.page");
    case MaterialSource::WebPicture:
        return QStringLiteral("material.webPicture");
    case MaterialSource::None:
        return QStringLiteral("material.noFile");
    case MaterialSource::File:
        break;
    }
    const bool picture = QMimeDatabase()
                             .mimeTypeForFile(element.file, QMimeDatabase::MatchExtension)
                             .name()
                             .startsWith(QLatin1String("image/"));
    return picture ? QStringLiteral("common.image") : QString();
}

/// The icon of the kind of @p element that the program does not have, on the book's card of
/// its package (@p card); empty when the card has none
QString cardIconId(const core::PackageCard* card, const core::ProjectElement& element) {
    const core::ElementKind* onCard = card != nullptr ? card->kind(element.kind.kindId) : nullptr;
    return onCard != nullptr ? onCard->icon : QString();
}

}  // namespace

QString NavigatorPanel::iconIdOf(const core::BookTypeRegistry& registry,
                                 const core::ProjectElement& element,
                                 const core::PackageCard* card) {
    // A file of the book outside its text has no kind
    if (!element.hasKind()) {
        return BOOK_FILE_ICON;
    }
    const core::KindRef kind = core::BookProject::kindOf(registry, element);
    // A material of the cover shows what it is; a reference picture where it comes from
    if (CoverNames::isCoverKind(kind) &&
        element.cover.part != QLatin1String(core::CoverMaterial::REFERENCE)) {
        const QString part = CoverNames::partIconId(element.cover.part);
        return part.isEmpty() ? kind.kind->icon : part;
    }
    // A text for publishers shows what it is
    if (core::ProjectManager::isPublishingText(element)) {
        return PublishingNames::partIconId(element.publishing.part);
    }
    if (kind && kind.kind->isMaterial()) {
        if (const QString material = materialIconId(element); !material.isEmpty()) {
            return material;
        }
    }
    if (kind && !kind.kind->icon.isEmpty()) {
        return kind.kind->icon;
    }
    // A kind the program does not have: its icon on the book's card of its package
    if (const QString onCard = kind ? QString() : cardIconId(card, element); !onCard.isEmpty()) {
        return onCard;
    }
    return formIconId(core::BookProject::formOf(registry, element));
}

QIcon NavigatorPanel::iconOf(const core::ProjectManager& book, const core::ProjectElement& element,
                             core::IconContext context) {
    const core::BookTypeRegistry& registry = core::ProjectManager::installedBookTypes();
    const core::PackageCard* card =
        element.hasKind() && !core::BookProject::kindOf(registry, element)
            ? book.packageCard(element.kind.packageId)
            : nullptr;
    return core::ArtProvider::getInstance().getPackageIcon(iconIdOf(registry, element, card),
                                                           card, context);
}

QString NavigatorPanel::iconIdOf(const core::KindRef& kind) {
    if (!kind) {
        return formIconId(core::ElementForm::Text);
    }
    return kind.kind->icon.isEmpty() ? formIconId(kind.kind->form) : kind.kind->icon;
}

void NavigatorPanel::refreshIcons() {
    // The size of the icons may have changed in the settings
    auto& artProvider = core::ArtProvider::getInstance();
    if (const int size = artProvider.getIconSize(core::IconContext::TreeView);
        size != m_currentIconSize) {
        m_currentIconSize = size;
        m_treeWidget->setIconSize(QSize(m_currentIconSize, m_currentIconSize));
    }
    m_clearButton->setIcon(artProvider.getIcon("common.cancel", core::IconContext::Menu));
    m_addButton->setIcon(artProvider.getIcon("book.addElement", core::IconContext::Menu));
    m_expandAllButton->setIcon(artProvider.getIcon("common.expandMore", core::IconContext::Menu));
    m_collapseAllButton->setIcon(
        artProvider.getIcon("common.expandLess", core::IconContext::Menu));
    for (int i = 0; i < m_treeWidget->topLevelItemCount(); ++i) {
        refreshItemIcons(m_treeWidget->topLevelItem(i));
    }
}

void NavigatorPanel::refreshItemIcons(QTreeWidgetItem* item) {
    QList<QTreeWidgetItem*> nodes = navigator::nodesUnder(item);
    nodes.prepend(item);
    for (QTreeWidgetItem* node : std::as_const(nodes)) {
        // An element keeps the icon of its kind, a file outside the book that of its
        // extension; the other nodes have the icons of their types
        QString iconId = node->data(0, ICON_ROLE).toString();
        if (iconId.isEmpty()) {
            const QString type = typeOf(node);
            iconId = type == QLatin1String("standalone_file")
                         ? getIconIdForFile(node->data(0, ID_ROLE).toString())
                         : getIconIdForType(type);
        }
        node->setIcon(0, itemIcon(node, iconId));
    }
}

QIcon NavigatorPanel::itemIcon(const QTreeWidgetItem* item, const QString& iconId) const {
    // The icon of a kind the program does not have is on the book's card of its package
    const QString package = item->data(0, CARD_ROLE).toString();
    const core::PackageCard* card = package.isEmpty() ? nullptr : m_book.packageCard(package);
    QIcon icon =
        core::ArtProvider::getInstance().getPackageIcon(iconId, card, core::IconContext::TreeView);
    // Grey: the files that are not in the book, and the whole book while it is read-only
    const QString type = typeOf(item);
    if (isUnassignedType(type) || (m_readOnly && isBookType(type))) {
        return greyIcon(icon, m_currentIconSize);
    }
    return icon;
}

QString NavigatorPanel::getIconIdForType(const QString& elementType) {
    // The elements have the icons of their kinds and the files outside the book those of their
    // extensions (getIconIdForFile()); a text and an unknown type that of a chapter
    static const QHash<QString, QString> icons{
        {QStringLiteral("document"), QStringLiteral("project.book")},
        {QStringLiteral("book"), QStringLiteral("structure.book")},
        {QStringLiteral("workshop"), QStringLiteral("structure.workshop")},
        {QStringLiteral("section_frontmatter"), QStringLiteral("structure.frontmatter")},
        {QStringLiteral("section_body"), QStringLiteral("structure.body")},
        {QStringLiteral("section_backmatter"), QStringLiteral("structure.backmatter")},
        {QStringLiteral("group_element"), QStringLiteral("structure.part")},
        {QStringLiteral("other_files"), QStringLiteral("structure.otherfiles")},
        {QStringLiteral("book_file"), BOOK_FILE_ICON},
        {QStringLiteral("unassigned_files"), QStringLiteral("structure.unassigned")},
        {QStringLiteral("book_files"), QStringLiteral("common.folder")},
        {QStringLiteral("standalone_file"), QStringLiteral("common.file")},
        {QStringLiteral("window_element"), QStringLiteral("common.file")},
    };
    return icons.value(elementType, TEXT_ICON);
}

QString NavigatorPanel::getIconIdForFile(const QString& path) {
    static const QHash<QString, QString> icons{
        {QStringLiteral("kchapter"), TEXT_ICON},
        {QStringLiteral("rtf"), TEXT_ICON},
        {QStringLiteral("kmap"), QStringLiteral("book.newMindMap")},
        {QStringLiteral("ktl"), QStringLiteral("book.newTimeline")},
    };
    return icons.value(QFileInfo(path).suffix().toLower(), QStringLiteral("common.file"));
}

}  // namespace kalahari::gui
