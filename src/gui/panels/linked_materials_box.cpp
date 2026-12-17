// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file linked_materials_box.cpp
/// @brief The materials linked with an element of the book or a section, in its page of the
/// Properties panel

#include "kalahari/gui/panels/linked_materials_box.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/link_roles.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/dialogs/link_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_file.h"
#include "kalahari/gui/panels/card_parts.h"

#include <QAction>
#include <QDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <string>

namespace kalahari::gui {

namespace {

/// The material of a row
constexpr int MATERIAL_ROLE = Qt::UserRole;

/// Size of the pictures of the materials
constexpr int MATERIAL_ICON = 40;

/// Space around the picture or the two lines of a row
constexpr int ROW_PADDING = 6;

/// The text of the row of @p material, linked by @p link: its title, and under it the role
/// and the paragraph of the link, else its first field: "Scale: 1 : 50 000"
QString rowTextOf(const core::ProjectElement& material, const core::ElementLink* link) {
    const QString how = link != nullptr ? linkDetails(*link) : QString();
    if (!how.isEmpty()) {
        return material.title + u'\n' + how;
    }
    if (material.fields.isEmpty()) {
        return material.title;
    }
    const core::ElementField& field = material.fields.first();
    //: The first own field of a material under its title: %1 the name, %2 the
    //: value. In Polish: %1: %2
    return material.title + u'\n' + LinkedMaterialsBox::tr("%1: %2").arg(field.name, field.value);
}

/// The tooltip of the row of @p material, linked by @p link: its description, else its title,
/// with the note of the link
QString rowTipOf(const core::ProjectElement& material, const core::ElementLink* link) {
    QString tip = material.description.isEmpty() ? material.title : material.description;
    if (link == nullptr || link->note.isEmpty()) {
        return tip;
    }
    //: The tooltip of a material with a note of its link: %1 its description, %2 the
    //: note. In Polish: %1\nNotatka: %2
    return LinkedMaterialsBox::tr("%1\nNote: %2").arg(tip, link->note);
}

using card::buttonRow;
using card::cutOffChildren;
using card::groupLayout;
using card::hintLabel;
using card::listButton;
using card::listHeight;

}  // namespace

LinkedMaterialsBox::LinkedMaterialsBox(core::ProjectManager& book, QWidget* parent)
    : QGroupBox(parent), m_menu(new QMenu(this)), m_book(book) {
    setObjectName(QStringLiteral("linkedMaterials"));
    //: The materials linked with a chapter, in its page of the Properties panel. In Polish:
    //: Materiały
    setTitle(tr("Materials"));
    QVBoxLayout* layout = groupLayout(this);
    //: In Polish: Powiąż materiał... (Insert)
    m_addButton = listButton(this, "common.add", tr("Link Material... (Insert)"),
                             "linkedMaterialsAdd");
    //: In Polish: Usuń powiązanie (Delete)
    m_removeButton = listButton(this, "common.remove", tr("Remove Link (Delete)"),
                                "linkedMaterialsRemove");
    layout->addLayout(buttonRow(m_addButton, m_removeButton));
    createList();
    layout->addWidget(m_list);
    m_emptyLabel = hintLabel(this, QString(), "linkedMaterialsEmpty");
    m_menu->setObjectName(QStringLiteral("linkedMaterialsMenu"));
    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint& at) {
        fillMenu();
        m_menu->popup(m_list->viewport()->mapToGlobal(at));
    });
    layout->addWidget(m_emptyLabel);
    connect(m_addButton, &QToolButton::clicked, this, &LinkedMaterialsBox::editMaterials);
    connect(m_removeButton, &QToolButton::clicked, this, &LinkedMaterialsBox::removeMaterial);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        emit requestOpenMaterial(item->data(MATERIAL_ROLE).toString());
    });
    connect(m_list, &QListWidget::currentItemChanged, this, &LinkedMaterialsBox::updateButtons);
    // The icons of the materials that are no pictures
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &LinkedMaterialsBox::refresh);
    // The links changed elsewhere, or their paragraphs moved when a chapter was saved
    connect(&m_book, &core::ProjectManager::linksChanged, this,
            [this]() {
                if (!m_link.isEmpty()) {
                    refresh();
                }
            });
    // The paragraphs of the links shown or not (LinkRoles::PARAGRAPHS_SETTING): the setting
    // may change on another thread, the list changes on this one
    m_settingsListener = core::SettingsManager::getInstance().subscribe(
        [box = QPointer<LinkedMaterialsBox>(this)](const std::string& key) {
            if (key != core::LinkRoles::PARAGRAPHS_SETTING || box == nullptr) {
                return;
            }
            QMetaObject::invokeMethod(
                box,
                [box]() {
                    if (box != nullptr && !box->m_link.isEmpty()) {
                        box->refresh();
                    }
                },
                Qt::QueuedConnection);
        });
}

void LinkedMaterialsBox::createList() {
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("linkedMaterialsList"));
    //: In Polish: Powiązane materiały
    m_list->setAccessibleName(tr("Linked materials"));
    m_list->setIconSize(QSize(MATERIAL_ICON, MATERIAL_ICON));
    m_list->setUniformItemSizes(true);
    m_list->setWordWrap(false);
    //: In Polish: Dwuklik otwiera materiał
    m_list->setToolTip(tr("A double-click opens the material"));
    m_list->installEventFilter(this);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
}

LinkedMaterialsBox::~LinkedMaterialsBox() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
    cutOffChildren(this);
}

void LinkedMaterialsBox::showLinked(const QString& link, const QString& emptyText) {
    m_link = link;
    m_emptyText = emptyText;
    refresh();
}

void LinkedMaterialsBox::refresh() {
    const QString current = m_list->currentItem() != nullptr
                                ? m_list->currentItem()->data(MATERIAL_ROLE).toString()
                                : QString();
    m_list->clear();
    for (const core::ProjectElement* material : m_book.materialsLinkedTo(m_link)) {
        const QImage picture = readPicture(m_book.filePathOf(*material), material->rotation,
                                           QSize(MATERIAL_ICON, MATERIAL_ICON));
        const QIcon icon = picture.isNull()
                               ? linkIcon(m_book, material->id, core::IconContext::Dialog)
                               : QIcon(QPixmap::fromImage(picture));
        const core::ElementLink* link = material->linkTo(m_link);
        auto* item = new QListWidgetItem(icon, rowTextOf(*material, link), m_list);
        item->setData(MATERIAL_ROLE, material->id);
        item->setToolTip(rowTipOf(*material, link));
        if (material->id == current) {
            m_list->setCurrentItem(item);
        }
    }
    const int count = m_list->count();
    const int rowHeight =
        std::max(MATERIAL_ICON, 2 * m_list->fontMetrics().height()) + ROW_PADDING;
    m_list->setFixedHeight(listHeight(m_list, count, rowHeight, 0));
    m_list->setVisible(count > 0);
    m_emptyLabel->setText(m_emptyText);
    m_emptyLabel->setVisible(count == 0);
    updateButtons();
}

void LinkedMaterialsBox::updateButtons() {
    const bool readOnly = m_book.isReadOnly();
    m_addButton->setEnabled(!readOnly && !m_link.isEmpty());
    m_removeButton->setEnabled(!readOnly && m_list->currentItem() != nullptr);
}

void LinkedMaterialsBox::fillMenu() {
    m_menu->clear();
    const QListWidgetItem* item = m_list->currentItem();
    const QString material = item != nullptr ? item->data(MATERIAL_ROLE).toString() : QString();
    const bool writable = !m_book.isReadOnly() && !m_link.isEmpty();
    //: The menu of a material linked with a chapter or a card. In Polish: Otwórz materiał
    QAction* open = m_menu->addAction(tr("Open the Material"));
    open->setEnabled(!material.isEmpty());
    connect(open, &QAction::triggered, this,
            [this, material]() { emit requestOpenMaterial(material); });
    QAction* remove = m_menu->addAction(tr("Remove Link (Delete)"));
    remove->setEnabled(writable && !material.isEmpty());
    connect(remove, &QAction::triggered, this, &LinkedMaterialsBox::removeMaterial);
    m_menu->addSeparator();
    QAction* add = m_menu->addAction(tr("Link Material... (Insert)"));
    add->setEnabled(writable);
    connect(add, &QAction::triggered, this, &LinkedMaterialsBox::editMaterials);
    emit menuOpening(m_menu, material);
}

void LinkedMaterialsBox::editMaterials() {
    if (m_link.isEmpty() || m_book.isReadOnly()) {
        return;
    }
    dialogs::LinkDialog dialog(m_book, dialogs::LinkDialog::Mode::Materials, m_link, window());
    if (const QListWidgetItem* item = m_list->currentItem()) {
        dialog.setCurrentLink(item->data(MATERIAL_ROLE).toString());
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    // Each material that changes gets the link as it is set in the window, or loses it; the
    // link is saved with it
    const QStringList checked = dialog.checkedLinks();
    bool saved = true;
    for (const QString& material : checked) {
        saved = linkMaterial(material, dialog.linkOf(material)) && saved;
    }
    for (const QString& material : dialog.initialLinks()) {
        if (!checked.contains(material)) {
            saved = unlinkMaterial(material) && saved;
        }
    }
    if (!saved) {
        dialogs::MessageDialog::warning(this, tr("Links Not Saved"),
                                        tr("Failed to save changes."));
    }
    refresh();
}

bool LinkedMaterialsBox::linkMaterial(const QString& material, const core::ElementLink& link) {
    const core::ProjectElement* element = m_book.findElement(material);
    if (element == nullptr) {
        return false;
    }
    QList<core::ElementLink> links = element->links;
    const auto had = std::ranges::find_if(
        links, [this](const core::ElementLink& each) { return each.to == m_link; });
    if (had == links.end()) {
        links << link;
    } else if (*had != link) {
        *had = link;
    } else {
        return true;
    }
    return m_book.setLinks(material, links);
}

bool LinkedMaterialsBox::unlinkMaterial(const QString& material) {
    const core::ProjectElement* element = m_book.findElement(material);
    if (element == nullptr) {
        return true;
    }
    QList<core::ElementLink> links = element->links;
    links.removeIf([this](const core::ElementLink& each) { return each.to == m_link; });
    return m_book.setLinks(material, links);
}

void LinkedMaterialsBox::removeMaterial() {
    const QListWidgetItem* item = m_list->currentItem();
    if (item == nullptr || m_book.isReadOnly()) {
        return;
    }
    const int row = m_list->row(item);
    if (!unlinkMaterial(item->data(MATERIAL_ROLE).toString())) {
        dialogs::MessageDialog::warning(this, tr("Links Not Saved"),
                                        tr("Failed to save changes."));
    }
    refresh();
    if (m_list->count() > 0) {
        m_list->setCurrentRow(std::min(row, m_list->count() - 1));
        m_list->setFocus(Qt::OtherFocusReason);
    }
}

bool LinkedMaterialsBox::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_list && handleListKey(event)) {
        return true;
    }
    return QGroupBox::eventFilter(watched, event);
}

bool LinkedMaterialsBox::handleListKey(QEvent* event) {
    switch (card::listKeyActionOf(event)) {
    case card::ListKeyAction::None:
        return false;
    case card::ListKeyAction::Taken:
        break;
    case card::ListKeyAction::Open:
        if (const QListWidgetItem* item = m_list->currentItem()) {
            emit requestOpenMaterial(item->data(MATERIAL_ROLE).toString());
        }
        break;
    case card::ListKeyAction::Add:
        editMaterials();
        break;
    case card::ListKeyAction::Remove:
        removeMaterial();
        break;
    }
    return true;
}

}  // namespace kalahari::gui
