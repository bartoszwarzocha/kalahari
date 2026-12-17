// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_page_links.cpp
/// @brief The card of a material: its links, the elements and sections it is about

#include "kalahari/gui/panels/material_page.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/dialogs/link_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/panels/card_parts.h"
#include "kalahari/gui/panels/navigator_panel.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHeaderView>
#include <QLabel>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <optional>

namespace kalahari::gui {

namespace {

/// The link of a row
constexpr int LINK_ROLE = Qt::UserRole;

/// Space over and under the lines of a row
constexpr int ROW_PADDING = 6;

/// Height of a row at least
constexpr int MINIMUM_ROW_HEIGHT = 22;

using card::buttonRow;
using card::groupLayout;
using card::hintLabel;
using card::listButton;
using card::listHeight;

/// The links of a material: a node of the Navigator dropped on it is linked
class LinkList : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

    /// Called with the links of the nodes dropped
    std::function<void(const QStringList&)> onDrop;

    /// Whether drops are taken: not in a book open read-only
    std::function<bool()> takesDrops;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        accept(event, droppedLinks(event).isEmpty());
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        accept(event, droppedLinks(event).isEmpty());
    }

    void dropEvent(QDropEvent* event) override {
        const QStringList links = droppedLinks(event);
        if (links.isEmpty()) {
            event->ignore();
            return;
        }
        accept(event, false);
        if (onDrop) {
            onDrop(links);
        }
    }

private:
    /// Copied where the drag lets it be, else moved: the Navigator moves only its own nodes,
    /// so that it keeps them either way
    static void accept(QDropEvent* event, bool none) {
        if (none) {
            event->ignore();
            return;
        }
        event->setDropAction(event->possibleActions().testFlag(Qt::CopyAction) ? Qt::CopyAction
                                                                               : Qt::MoveAction);
        event->accept();
    }

    /// The links of the nodes of the Navigator dragged over the list
    QStringList droppedLinks(const QDropEvent* event) const {
        if (takesDrops && !takesDrops()) {
            return {};
        }
        return NavigatorPanel::linksOf(event->mimeData());
    }
};

}  // namespace

QGroupBox* MaterialPage::createLinksGroup() {
    // The links: what the material is about
    //: The elements and sections a material is about. In Polish: Powiązania
    auto* linksGroup = new QGroupBox(tr("Links"), this);
    QVBoxLayout* linksLayout = groupLayout(linksGroup);
    //: In Polish: Powiąż... (Insert)
    m_addLinkButton = listButton(linksGroup, "common.add", tr("Link... (Insert)"),
                                 "materialAddLink");
    //: In Polish: Usuń powiązanie (Delete)
    m_removeLinkButton = listButton(linksGroup, "common.remove", tr("Remove Link (Delete)"),
                                    "materialRemoveLink");
    linksLayout->addLayout(buttonRow(m_addLinkButton, m_removeLinkButton));
    auto* links = new LinkList(linksGroup);
    links->onDrop = [this](const QStringList& dropped) { addLinks(dropped); };
    links->takesDrops = [this]() { return !m_book.isReadOnly(); };
    m_linksList = links;
    m_linksList->setObjectName(QStringLiteral("materialLinksList"));
    //: In Polish: Powiązania materiału
    m_linksList->setAccessibleName(tr("Links of the material"));
    m_linksList->setColumnCount(2);
    m_linksList->setHeaderHidden(true);
    m_linksList->setRootIsDecorated(false);
    m_linksList->setUniformRowHeights(true);
    m_linksList->header()->setStretchLastSection(false);
    m_linksList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_linksList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_linksList->setAcceptDrops(true);
    m_linksList->setDragDropMode(QAbstractItemView::DropOnly);
    m_linksList->setDropIndicatorShown(false);
    m_linksList->installEventFilter(this);
    linksLayout->addWidget(m_linksList);
    //: In Polish: Brak powiązań. Przeciągnij tu węzeł z Nawigatora albo kliknij „+”.
    m_noLinksLabel = hintLabel(linksGroup,
                               tr("No links. Drag a node of the Navigator here or click "
                                  "\"+\"."),
                               "materialNoLinks");
    linksLayout->addWidget(m_noLinksLabel);
    connect(m_addLinkButton, &QToolButton::clicked, this, &MaterialPage::editLinks);
    connect(m_removeLinkButton, &QToolButton::clicked, this, &MaterialPage::removeLink);
    connect(m_linksList, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
        emit requestOpenLink(item->data(0, LINK_ROLE).toString());
    });
    connect(m_linksList, &QTreeWidget::currentItemChanged, this, &MaterialPage::updateButtons);
    return linksGroup;
}

void MaterialPage::fillLinks(const core::ProjectElement& element) {
    const QString current = m_linksList->currentItem() != nullptr
                                ? m_linksList->currentItem()->data(0, LINK_ROLE).toString()
                                : QString();
    m_linksList->clear();
    const QColor grey = palette().color(QPalette::PlaceholderText);
    const core::BookProject* project = m_book.project();
    bool details = false;  // Whether a row has the role or the paragraph under its title
    for (const core::ElementLink& link : element.links) {
        // A link that names nothing of the book any more is not shown
        if (project == nullptr || !project->hasLinkTarget(link.to)) {
            continue;
        }
        auto* item = new QTreeWidgetItem(m_linksList);
        const QString title = linkTitle(m_book, link.to);
        const QString how = linkDetails(link);
        item->setText(0, how.isEmpty() ? title : title + u'\n' + how);
        item->setIcon(0, linkIcon(m_book, link.to, core::IconContext::TreeView));
        item->setText(1, linkPlace(m_book, link.to));
        item->setForeground(1, grey);
        item->setData(0, LINK_ROLE, link.to);
        //: The tooltip of a link with a note: %1 the title and the role, %2 the note. In
        //: Polish: %1\nNotatka: %2
        item->setToolTip(0, link.note.isEmpty() ? item->text(0)
                                                : tr("%1\nNote: %2").arg(item->text(0), link.note));
        details = details || !how.isEmpty();
        if (link.to == current) {
            m_linksList->setCurrentItem(item);
        }
    }
    const int count = m_linksList->topLevelItemCount();
    const int lines = details ? 2 : 1;
    const int rowHeight = std::max((lines * m_linksList->fontMetrics().height()) + ROW_PADDING,
                                   m_linksList->iconSize().height() + 4);
    m_linksList->setUniformRowHeights(!details);
    m_linksList->setFixedHeight(
        listHeight(m_linksList, count, std::max(rowHeight, MINIMUM_ROW_HEIGHT), 0));
    m_linksList->setVisible(count > 0);
    m_noLinksLabel->setVisible(count == 0);
}

bool MaterialPage::handleLinksKey(QEvent* event) {
    switch (card::listKeyActionOf(event)) {
    case card::ListKeyAction::None:
        return false;
    case card::ListKeyAction::Taken:
        break;
    case card::ListKeyAction::Open:
        if (const QTreeWidgetItem* item = m_linksList->currentItem()) {
            emit requestOpenLink(item->data(0, LINK_ROLE).toString());
        }
        break;
    case card::ListKeyAction::Add:
        editLinks();
        break;
    case card::ListKeyAction::Remove:
        removeLink();
        break;
    }
    return true;
}

void MaterialPage::editLinks() {
    if (m_elementId.isEmpty() || m_book.isReadOnly()) {
        return;
    }
    const QTreeWidgetItem* item = m_linksList->currentItem();
    if (const std::optional<QList<core::ElementLink>> links = dialogs::chooseLinks(
            m_book, m_elementId, item != nullptr ? item->data(0, LINK_ROLE).toString() : QString(),
            window())) {
        saveLinks(*links);
    }
}

void MaterialPage::addLinks(const QStringList& links) {
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (element == nullptr) {
        return;
    }
    QList<core::ElementLink> all = element->links;
    for (const QString& link : links) {
        all << m_book.newLink(m_elementId, link);
    }
    saveLinks(all);
}

void MaterialPage::removeLink() {
    QTreeWidgetItem* item = m_linksList->currentItem();
    const core::ProjectElement* element = m_book.findElement(m_elementId);
    if (item == nullptr || element == nullptr) {
        return;
    }
    const int index = m_linksList->indexOfTopLevelItem(item);
    const QString target = item->data(0, LINK_ROLE).toString();
    QList<core::ElementLink> links = element->links;
    links.removeIf([&target](const core::ElementLink& link) { return link.to == target; });
    saveLinks(links);
    // The next link is the current one
    if (m_linksList->topLevelItemCount() > 0) {
        m_linksList->setCurrentItem(
            m_linksList->topLevelItem(std::min(index, m_linksList->topLevelItemCount() - 1)));
        m_linksList->setFocus(Qt::OtherFocusReason);
    }
}

void MaterialPage::saveLinks(const QList<core::ElementLink>& links) {
    if (m_elementId.isEmpty() || m_book.isReadOnly()) {
        return;
    }
    if (!m_book.setLinks(m_elementId, links)) {
        //: In Polish: Nie zapisano powiązań
        dialogs::MessageDialog::warning(this, tr("Links Not Saved"),
                                        tr("Failed to save changes."));
    }
    refresh();
    emit changed(m_elementId);
}

}  // namespace kalahari::gui
