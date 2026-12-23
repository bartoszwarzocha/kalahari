// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_commands.cpp
/// @brief The commands of a list of materials over it: Add, Edit, Link..., Copy, Copy Entries
///        and Delete

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/bibliography.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/kind_words.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_filter.h"
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_model.h"
#include "kalahari/gui/panels/detail/material_list_views.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/card_cell_delegate.h"
#include "kalahari/gui/widgets/cover_plan.h"

#include <QAbstractItemView>
#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QLatin1Char>
#include <QLatin1String>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QStringList>
#include <QToolButton>

#include <algorithm>

namespace kalahari::gui {

namespace {

/// Whether a material can be added to list @p list of @p book: a kind Add offers can be added
bool canAddTo(const core::ProjectManager& book, const QString& list) {
    const QStringList kinds = MaterialList::addKindsOf(book, list);
    return std::ranges::any_of(kinds, [](const QString& kind) {
        return core::ProjectManager::canAdd(MaterialList::kindOf(kind));
    });
}

/// The name of Add of list @p list: "Add Quote..."; "Add..." for a list of several kinds
QString addTextOf(const QString& list) {
    const core::KindRef kind = MaterialList::kindOf(list);
    if (!kind) {
        //: Adds a material in the Add Element window. In Polish: Dodaj...
        return MaterialList::tr("Add...");
    }
    //: Adds a material of the kind of the list: "Add Quote...". In Polish: Dodaj
    //: {kind:accusative}...
    return core::fillWords(MaterialList::tr("Add {Kind}..."),
                           {{QStringLiteral("kind"), wordsOf(kind)}});
}

}  // namespace

void MaterialListPanel::setIconButtonTip(QToolButton* button, const QString& tip) {
    button->setToolTip(tip);
    button->setAccessibleName(tip);
}

void MaterialListPanel::createCommands() {
    //: Edits the material chosen: its card in the middle of the window, or the editor of a
    //: working note. In Polish: Edytuj
    m_editButton->setText(MaterialList::tr("Edit"));
    //: %1: the keys. In Polish: Kopiuj (%1)
    setIconButtonTip(m_copyButton, MaterialList::tr("Copy (%1)").arg(ShortcutRules::keysText(
                                       QKeyCombination(Qt::ControlModifier, Qt::Key_C))));
    //: %1: the keys. In Polish: Usuń (%1)
    setIconButtonTip(m_deleteButton, MaterialList::tr("Delete (%1)").arg(ShortcutRules::keysText(
                                         QKeyCombination(Qt::NoModifier, Qt::Key_Delete))));
    //: Shows the materials in a table. In Polish: Tabela
    setIconButtonTip(m_tableButton, MaterialList::tr("Table"));
    //: Shows the materials as tiles with their pictures. In Polish: Kafelki
    setIconButtonTip(m_tilesButton, MaterialList::tr("Tiles"));
    //: Chooses the columns of the table. In Polish: Kolumny...
    setIconButtonTip(m_columnsButton, MaterialList::tr("Columns..."));
    //: Shows the plan of the cover with its materials in their places. In Polish: Plan
    //: okładki
    setIconButtonTip(m_planButton, MaterialList::tr("Cover Plan"));
    //: Shows the materials of the cover in groups by what they are. In Polish: Grupuj według
    //: rodzaju
    m_groupsButton->setText(MaterialList::tr("Group by Kind"));
    m_searchIcon = m_search->addAction(QIcon(), QLineEdit::LeadingPosition);

    connect(m_addButton, &QToolButton::clicked, this, [this]() { emit requestAdd(m_list); });
    connect(m_editButton, &QToolButton::clicked, this, [this]() {
        if (const MaterialRow* row = m_model->materialAt(
                m_filter->mapToSource(view()->currentIndex()).row())) {
            emit requestEdit(row->id, material_list::editsText(*row));
        }
    });
    connect(m_linkButton, &QToolButton::clicked, this, [this]() {
        if (const QString id = currentMaterial(); !id.isEmpty()) {
            emit requestLink(id);
        }
    });
    connect(m_copyButton, &QToolButton::clicked, this, &MaterialListPanel::copyCurrent);
    connect(m_entriesButton, &QToolButton::clicked, this, &MaterialListPanel::copyEntries);
    connect(m_deleteButton, &QToolButton::clicked, this, [this]() {
        if (const QString id = currentMaterial(); !id.isEmpty()) {
            emit requestDelete(id);
        }
    });
    connect(m_tableButton, &QToolButton::clicked, this, [this]() {
        showPlan(false);
        showTiles(false);
    });
    connect(m_tilesButton, &QToolButton::clicked, this, [this]() {
        showPlan(false);
        showTiles(true);
    });
    connect(m_planButton, &QToolButton::clicked, this, [this]() { showPlan(true); });
    connect(m_groupsButton, &QToolButton::toggled, this, [this](bool groups) {
        if (!m_loading) {
            showGroups(groups);
        }
    });
    connect(m_settingsButton, &QToolButton::clicked, this, &MaterialListPanel::openSettings);
    createClippingCommands();
    connect(m_columnsButton, &QToolButton::clicked, this, [this]() {
        showColumnsMenu(m_columnsButton->mapToGlobal(QPoint(0, m_columnsButton->height())));
    });
}

void MaterialListPanel::refreshIcons() {
    auto& art = core::ArtProvider::getInstance();
    if (auto* icon = findChild<QLabel*>(QStringLiteral("materialListIcon"))) {
        const int size = art.getIconSize(core::IconContext::Panel);
        icon->setPixmap(art.getIcon(MaterialList::iconIdOf(m_list), core::IconContext::Panel)
                            .pixmap(size, size));
    }
    const auto iconOf = [&art](const char* id) {
        return art.getIcon(QString::fromLatin1(id), core::IconContext::Menu);
    };
    m_addButton->setIcon(iconOf("book.addElement"));
    m_editButton->setIcon(iconOf("edit.rename"));
    m_linkButton->setIcon(iconOf("common.link"));
    m_copyButton->setIcon(iconOf("edit.copy"));
    m_entriesButton->setIcon(iconOf("edit.copy"));
    m_deleteButton->setIcon(iconOf("edit.delete"));
    m_tableButton->setIcon(iconOf("materials.table"));
    m_tilesButton->setIcon(iconOf("materials.tiles"));
    m_columnsButton->setIcon(iconOf("materials.columns"));
    m_planButton->setIcon(iconOf("materials.coverPlan"));
    m_groupsButton->setIcon(iconOf("materials.groups"));
    m_settingsButton->setIcon(iconOf("dock.settings"));
    m_restoreButton->setIcon(iconOf("clipping.restore"));
    m_showKindButton->setIcon(iconOf("materials.showKind"));
    {
        const int size = art.getIconSize(core::IconContext::Dialog);
        m_hiddenIcon->setPixmap(art.getIcon(MaterialList::iconIdOf(m_list),
                                            core::IconContext::Dialog)
                                    .pixmap(size, size));
    }
    for (QAction* action : m_addMenu->actions()) {
        action->setIcon(iconOf(action->property("iconId").toString().toLatin1().constData()));
    }
    m_columnFiltersButton->setIcon(iconOf("common.filterList"));
    m_searchIcon->setIcon(iconOf("edit.find"));
    m_model->refreshIcons();
}

void MaterialListPanel::updateCommands() {
    const MaterialRow* row =
        m_model->materialAt(m_filter->mapToSource(view()->currentIndex()).row());
    const bool changing = m_book.canChange();
    m_addButton->setEnabled(changing && canAddTo(m_book, m_list));
    m_addButton->setText(addTextOf(m_list));
    m_addButton->setToolTip(QStringLiteral("%1 (%2)").arg(
        m_addButton->text(),
        ShortcutRules::keysText(QKeyCombination(Qt::NoModifier, Qt::Key_Insert))));
    for (QAction* action : m_addMenu->actions()) {
        action->setEnabled(m_addButton->isEnabled());
    }
    m_editButton->setEnabled(row != nullptr);
    m_copyButton->setEnabled(row != nullptr && !row->copy.isEmpty());
    // Copy Entries of the list Sources: in the style of the book
    const bool sources = m_list == QLatin1String(MaterialList::SOURCES);
    m_entriesButton->setVisible(sources);
    if (sources) {
        const QString style = core::Bibliography::styleName(m_book.bibliographyStyle());
        //: The list Sources: copies the entries of its sources; %1 the style of the book. In
        //: Polish: Kopiuj zapisy (%1)
        m_entriesButton->setText(MaterialList::tr("Copy Entries (%1)").arg(style));
        //: In Polish: Kopiuje zapisy w bibliografii wszystkich źródeł widocznych na liście,
        //: w jej kolejności
        m_entriesButton->setToolTip(MaterialList::tr(
            "Copies the entries in the bibliography of all the sources the list shows, in its "
            "order"));
        m_entriesButton->setEnabled(m_filter->rowCount() > 0);
    }
    m_linkButton->setEnabled(row != nullptr && !row->text && changing);
    m_deleteButton->setEnabled(row != nullptr && changing);
    updateClippingCommands(row);
}

void MaterialListPanel::copyCurrent() {
    const MaterialRow* row =
        m_model->materialAt(m_filter->mapToSource(view()->currentIndex()).row());
    if (row == nullptr || row->copy.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(row->copy);
    //: The status bar after Copy in a list of materials; %1: the title of the material. In
    //: Polish: Skopiowano: %1
    emit message(MaterialList::tr("Copied: %1")
                     .arg(row->texts.value(QString::fromLatin1(MaterialList::TITLE))));
}

void MaterialListPanel::copyEntries() {
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (m_list != QLatin1String(MaterialList::SOURCES) || clipboard == nullptr) {
        return;
    }
    const QString style = m_book.bibliographyStyle();
    const QString language = m_book.bookLanguage();
    QStringList texts;
    QStringList rich;
    for (int shown = 0; shown < m_filter->rowCount(); ++shown) {
        const MaterialRow* row = m_model->materialAt(
            m_filter->mapToSource(m_filter->index(shown, 0)).row());
        const core::ProjectElement* element =
            row != nullptr ? m_book.findElement(row->id) : nullptr;
        if (element == nullptr || element->source.isEmpty()) {
            continue;
        }
        texts << core::Bibliography::entry(element->source, element->title, style, language,
                                           false);
        rich << QStringLiteral("<p>%1</p>")
                    .arg(core::Bibliography::entry(element->source, element->title, style,
                                                   language, true));
    }
    if (texts.isEmpty()) {
        return;
    }
    auto* mime = new QMimeData();
    mime->setHtml(rich.join(QString()));
    mime->setText(texts.join(QLatin1Char('\n')));
    clipboard->setMimeData(mime);
    const auto count = static_cast<int>(texts.size());
    //: The status bar after Copy Entries of the list Sources; %1 the style. In Polish:
    //: Skopiowano zapisy: %n (%1)
    emit message(MaterialList::tr("Entries copied: %n (%1)", nullptr, count)
                     .arg(core::Bibliography::styleName(style)));
}

bool material_list::editsText(const MaterialRow& row) {
    return row.texts.contains(QString::fromLatin1(MaterialList::QUOTE)) || !row.body.isEmpty();
}

}  // namespace kalahari::gui
