// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel.cpp
/// @brief The list of a kind of materials of the Workshop on a tab in the middle of the window:
///        the kind it shows, the material chosen, the table or the tiles

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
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
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLatin1String>
#include <QLineEdit>
#include <QListView>
#include <QLocale>
#include <QMetaObject>
#include <QModelIndex>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QString>
#include <QStringList>
#include <QTableView>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <string>
#include <utility>

namespace kalahari::gui {

using material_list::CARD_ICON;
using material_list::THUMBNAIL_HEIGHT;
using material_list::THUMBNAIL_WIDTH;
using material_list::TILE_HEIGHT;
using material_list::TILE_SPACING;
using material_list::TILE_WIDTH;

namespace {

/// The height of the rows of pictures in the table
constexpr int THUMBNAIL_ROW = 40;
/// The room a row of text has over and under its letters
constexpr int TEXT_ROW_PADDING = 8;
/// The side of the icons of the rows of text
constexpr int ROW_ICON = 16;

}  // namespace

MaterialListPanel::MaterialListPanel(core::ProjectManager& book, const QString& list,
                                     QWidget* parent)
    : QWidget(parent), m_list(list), m_book(book) {
    setObjectName(QStringLiteral("materialList"));
    m_model = new MaterialListModel(this);
    m_filter = new MaterialListFilter(this);
    m_filter->setSourceModel(m_model);
    m_model->setPortraits([this](const QString& cardId, int side) {
        const core::ProjectElement* card = m_book.findElement(cardId);
        return card != nullptr ? CardPage::portraitOf(m_book, *card, side, devicePixelRatioF())
                               : QPixmap();
    });
    createLayout();
    createCommands();
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &MaterialListPanel::refreshIcons);
    // The portraits of the cards drawn as Settings > Cards has them; the listener runs on the
    // thread that changes them, the list changes on its own
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (CardPage::isPortraitSetting(key)) {
                QMetaObject::invokeMethod(
                    this, [this]() { m_model->refreshIcons(); }, Qt::QueuedConnection);
            }
        });
    load();
    restoreState();
}

MaterialListPanel::~MaterialListPanel() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
    // What the views do while they are destroyed (the current row cleared) does not reach the
    // panel
    m_table->selectionModel()->disconnect(this);
    m_tiles->selectionModel()->disconnect(this);
}

void MaterialListPanel::setList(const QString& list) {
    if (list == m_list) {
        return;
    }
    keepState();
    m_list = list;
    load();
    restoreState();
}

void MaterialListPanel::refresh() {
    keepState();
    load();
    restoreState();
}

QString MaterialListPanel::currentMaterial() const {
    return idAt(view()->currentIndex());
}

bool MaterialListPanel::selectMaterial(const QString& elementId) {
    for (int row = 0; row < m_filter->rowCount(); ++row) {
        const QModelIndex index = m_filter->index(row, 0);
        if (index.data(ID_ROLE).toString() != elementId) {
            continue;
        }
        // Its volume collapsed opens
        const MaterialRow* material = m_model->materialAt(m_filter->mapToSource(index).row());
        if (material != nullptr && !material->volume.isEmpty() &&
            isVolumeCollapsed(material->volumeOrder)) {
            setVolumeCollapsed(material->volumeOrder, false);
        }
        QAbstractItemView* shown = view();
        const QModelIndex target = index.siblingAtColumn(
            shown == m_tiles ? m_tiles->modelColumn() : tableColumn());
        shown->selectionModel()->setCurrentIndex(
            target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        shown->scrollTo(target);
        m_plan->setCurrent(elementId);
        return true;
    }
    return false;
}

void MaterialListPanel::focusSearch() {
    m_search->setFocus(Qt::ShortcutFocusReason);
    m_search->selectAll();
}

void MaterialListPanel::focusList() {
    if (m_stack->currentWidget() == m_planArea) {
        m_plan->focusCurrent();
        return;
    }
    view()->setFocus(Qt::OtherFocusReason);
}

QAbstractItemView* MaterialListPanel::view() const {
    return m_stack->currentWidget() == m_tiles ? static_cast<QAbstractItemView*>(m_tiles)
                                               : static_cast<QAbstractItemView*>(m_table);
}

QSortFilterProxyModel* MaterialListPanel::rows() const {
    return m_filter;
}

void MaterialListPanel::showTiles(bool tiles) {
    tiles = tiles && MaterialList::hasTiles(m_list);
    const QString current = currentMaterial();
    const bool focused =
        view()->hasFocus() || m_planArea->isAncestorOf(QApplication::focusWidget());
    m_planButton->setChecked(false);
    m_stack->setCurrentWidget(tiles ? static_cast<QWidget*>(m_tiles)
                                    : static_cast<QWidget*>(m_table));
    setFocusProxy(view());
    m_tableButton->setChecked(!tiles);
    m_tilesButton->setChecked(tiles);
    m_columnsButton->setEnabled(!tiles);
    m_columnFiltersButton->setEnabled(!tiles);
    m_groupsButton->setEnabled(!tiles);
    if (MaterialList::hasTiles(m_list) && MaterialList::tilesShown(m_list) != tiles) {
        MaterialList::setTilesShown(m_list, tiles);
    }
    // The rows that name the groups are in the table only
    applyFilters();
    if (!current.isEmpty()) {
        const bool loading = m_loading;
        m_loading = true;
        selectMaterial(current);
        m_loading = loading;
    }
    if (focused) {
        focusList();
    }
    updateFooter();
}

void MaterialListPanel::load() {
    const bool loading = m_loading;
    m_loading = true;
    m_columns = MaterialList::columnsOf(m_book, m_list);
    const bool pictures = std::ranges::any_of(std::as_const(m_columns),
                                              [](const MaterialColumn& column) {
                                                  return column.id ==
                                                         QLatin1String(MaterialList::THUMBNAIL);
                                              });
    const bool cover = MaterialList::isCover(m_list);
    const bool groups = MaterialList::hasGroups(m_list);
    m_cards = CardList::isCardList(m_list);
    // The column of the place says which parts of the cover are off (coverPartsChanged)
    const core::CoverParts coverParts = m_book.coverParts();
    m_coverFlaps = coverParts.flaps;
    m_coverJacket = coverParts.jacket;
    m_model->setContents(m_columns, MaterialList::rowsOf(m_book, m_list), !pictures, groups);
    applyRowSizes(pictures);
    // The cells of the cards are edited in the table
    QStringList columnIds;
    for (const MaterialColumn& column : std::as_const(m_columns)) {
        columnIds << column.id;
    }
    m_cardDelegate->setColumns(columnIds);
    m_table->setItemDelegate(m_cards ? static_cast<QAbstractItemDelegate*>(m_cardDelegate)
                                     : m_rowDelegate);
    m_tiles->setModelColumn(std::max(0, m_model->titleColumn()));
    m_header->setColumns(m_columns, [this](const QString& id, const QString& text) {
        m_states[m_list].columnFilter.insert(id, text);
        applyFilters();
    });
    applyColumns();
    fillLinkedWith();
    applyListTexts();

    const bool tiles = MaterialList::hasTiles(m_list);
    m_tableButton->setVisible(tiles);
    m_tilesButton->setVisible(tiles);
    if (auto* line = findChild<QFrame*>(QStringLiteral("materialListViewSeparator"))) {
        line->setVisible(tiles);
    }
    // The list of the cover: its groups, the filter Kind, Add with the kinds and its plan
    m_planButton->setVisible(cover);
    m_groupsButton->setVisible(groups);
    m_partLabel->setVisible(groups);
    m_partBox->setVisible(groups);
    fillCoverChoices();
    {
        const QSignalBlocker blocker(m_groupsButton);
        m_groupsButton->setChecked(MaterialList::groupsShown(m_list));
    }
    showTiles(MaterialList::tilesShown(m_list));
    if (groups) {
        showGroups(m_groupsButton->isChecked());
    }
    if (cover && MaterialList::planShown(m_list)) {
        showPlan(true);
    }
    updateHidden();
    refreshIcons();
    updateHeading();
    updateCommands();
    m_loading = loading;
}

void MaterialListPanel::applyRowSizes(bool pictures) {
    int rowHeight = m_table->fontMetrics().height() + TEXT_ROW_PADDING;
    QSize iconSize(ROW_ICON, ROW_ICON);
    if (pictures) {
        rowHeight = THUMBNAIL_ROW;
        iconSize = QSize(THUMBNAIL_WIDTH, THUMBNAIL_HEIGHT);
    } else if (m_cards) {
        // The portraits beside the names
        rowHeight = std::max(rowHeight, CARD_ICON + 4);
        iconSize = QSize(CARD_ICON, CARD_ICON);
    }
    m_table->verticalHeader()->setDefaultSectionSize(rowHeight);
    m_table->setIconSize(iconSize);
    m_tiles->setGridSize(m_cards ? material_list::cardTileSize(m_tiles->font()) +
                                       QSize(TILE_SPACING, TILE_SPACING)
                                 : QSize(TILE_WIDTH + TILE_SPACING, TILE_HEIGHT + TILE_SPACING));
}

void MaterialListPanel::applyListTexts() {
    const QString enter = ShortcutRules::keysText(QKeyCombination(Qt::NoModifier, Qt::Key_Return));
    const QString insert = ShortcutRules::keysText(QKeyCombination(Qt::NoModifier, Qt::Key_Insert));
    const bool none = m_model->materialCount() == 0;
    // The empty list says why
    QString empty;
    if (m_cards) {
        //: The button Edit of a list of cards; %1: the keys. In Polish: Otwórz pełną kartę (%1)
        m_editButton->setToolTip(CardList::tr("Open the full card (%1)").arg(enter));
        //: Adds a relation of the card chosen with another card. In Polish: Relacja...
        setIconButtonTip(m_linkButton, CardList::tr("Relation..."));
        //: The gear of a list of cards: Settings > Cards. In Polish: Ustawienia kart
        setIconButtonTip(m_settingsButton, CardList::tr("Card Settings"));
        //: In Polish: Szukaj w kartach
        m_search->setAccessibleName(CardList::tr("Search in the cards"));
        //: In Polish: Lista kart
        m_table->setAccessibleName(CardList::tr("List of cards"));
        if (none) {
            //: A list of cards without any; %1: its name, "Characters"; %2: the keys of Add.
            //: In Polish: %1: na razie pusto. „Dodaj” (%2) dodaje nową kartę.
            empty = CardList::tr("%1: nothing yet. Add (%2) adds a card.")
                        .arg(MaterialList::nameOf(m_list), insert);
        } else {
            //: In Polish: Żadna karta nie pasuje do filtrów.
            empty = CardList::tr("No card matches the filters.");
        }
    } else {
        //: %1: the keys. In Polish: Edytuj materiał na jego karcie, a notatkę roboczą w edytorze
        //: (%1)
        m_editButton->setToolTip(
            MaterialList::tr("Edit the material on its card; a working note in the editor (%1)")
                .arg(enter));
        //: In Polish: Powiąż...
        setIconButtonTip(m_linkButton, MaterialList::tr("Link..."));
        //: The gear of a list of materials: Settings > Navigator. In Polish: Ustawienia
        //: materiałów
        setIconButtonTip(m_settingsButton, MaterialList::tr("Material Settings"));
        //: In Polish: Szukaj w materiałach
        m_search->setAccessibleName(MaterialList::tr("Search in the materials"));
        //: In Polish: Lista materiałów
        m_table->setAccessibleName(MaterialList::tr("List of materials"));
        if (none) {
            //: A list of materials without any; %1: its name, "Quotes"; %2: the keys of Add.
            //: In Polish: %1: na razie pusto. „Dodaj” (%2) dodaje nowy materiał.
            empty = MaterialList::tr("%1: nothing yet. Add (%2) adds one.")
                        .arg(MaterialList::nameOf(m_list), insert);
        } else {
            //: In Polish: Żaden materiał nie pasuje do filtrów.
            empty = MaterialList::tr("No material matches the filters.");
        }
    }
    m_tiles->setAccessibleName(m_table->accessibleName());
    static_cast<material_list::ListTable*>(m_table)->setEmptyText(empty);
    static_cast<material_list::ListTiles*>(m_tiles)->setEmptyText(empty);
}

void MaterialListPanel::keepState() {
    State& state = m_states[m_list];
    state.kept = true;
    state.column = m_model->columnId(m_table->currentIndex().column());
    state.search = m_search->text();
    state.linkedWith = m_linkedWith->currentData().toString();
    state.withoutLinks = m_withoutLinks->isChecked();
    state.columnFilters = m_header->fieldsShown();
    state.current = currentMaterial();
    state.sortColumn = m_model->columnId(m_header->sortIndicatorSection());
    state.sortOrder = m_header->sortIndicatorOrder();
}

void MaterialListPanel::restoreState() {
    const bool loading = m_loading;
    m_loading = true;
    const State& state = m_states[m_list];
    {
        const QSignalBlocker blockSearch(m_search);
        const QSignalBlocker blockLinked(m_linkedWith);
        const QSignalBlocker blockWithout(m_withoutLinks);
        m_search->setText(state.search);
        const int linked = m_linkedWith->findData(state.linkedWith);
        m_linkedWith->setCurrentIndex(std::max(0, linked));
        m_withoutLinks->setChecked(state.withoutLinks);
        const QSignalBlocker blockPart(m_partBox);
        m_partBox->setCurrentIndex(std::max(0, m_partBox->findData(state.part)));
        for (auto it = state.columnFilter.cbegin(); it != state.columnFilter.cend(); ++it) {
            if (QLineEdit* field = m_header->fieldOf(it.key())) {
                const QSignalBlocker blockField(field);
                field->setText(it.value());
            }
        }
    }
    {
        const QSignalBlocker blocker(m_columnFiltersButton);
        m_columnFiltersButton->setChecked(state.columnFilters);
    }
    m_header->setFieldsShown(state.columnFilters);
    const QString sortColumn =
        state.sortColumn.isEmpty() ? MaterialList::firstSortOf(m_list) : state.sortColumn;
    const int column = columnOf(sortColumn);
    m_table->sortByColumn(column >= 0 ? column : std::max(0, m_model->titleColumn()),
                          state.kept ? state.sortOrder : MaterialList::firstSortOrderOf(m_list));
    applyFilters();
    if (!state.current.isEmpty()) {
        selectMaterial(state.current);
    }
    m_loading = loading;
}

void MaterialListPanel::updateHeading() {
    //: The name of a list of materials and their number. In Polish: <b>%1</b>&nbsp;&nbsp;%2
    m_heading->setText(MaterialList::tr("<b>%1</b>&nbsp;&nbsp;%2")
                           .arg(MaterialList::nameOf(m_list).toHtmlEscaped(),
                                QLocale().toString(m_model->materialCount())));
}

void MaterialListPanel::updateFooter() {
    //: How many materials of a list are shown: %1 shown, %2 all. In Polish: Na liście: %1 z %2
    m_footer->setText(MaterialList::tr("Shown: %1 of %2")
                          .arg(QLocale().toString(shownMaterials()),
                               QLocale().toString(m_model->materialCount())));
    if (m_stack->currentWidget() == m_planArea) {
        m_sorting->setText(MaterialList::tr("Cover Plan"));
        return;
    }
    if (view() == m_tiles) {
        m_sorting->setText(MaterialList::tr("Tiles"));
        return;
    }
    const int section = m_header->sortIndicatorSection();
    const QString name = m_model->headerData(section, Qt::Horizontal, Qt::DisplayRole).toString();
    if (name.isEmpty()) {
        m_sorting->clear();
        return;
    }
    if (m_header->sortIndicatorOrder() == Qt::AscendingOrder) {
        //: How a list of materials is sorted; %1: the column. In Polish: Sortowanie: %1,
        //: rosnąco
        m_sorting->setText(MaterialList::tr("Sorted by %1, ascending").arg(name));
    } else {
        //: How a list of materials is sorted; %1: the column. In Polish: Sortowanie: %1,
        //: malejąco
        m_sorting->setText(MaterialList::tr("Sorted by %1, descending").arg(name));
    }
    if (groupsApply()) {
        //: How the list of the cover is sorted in its groups; %1: the sorting. In Polish: %1 ·
        //: w grupach rodzajów
        m_sorting->setText(MaterialList::tr("%1 · in groups of kinds").arg(m_sorting->text()));
    }
}

void MaterialListPanel::onCurrentChanged(QAbstractItemView* view, const QModelIndex& current) {
    // The other view has the same material
    QAbstractItemView* other = view == m_table ? static_cast<QAbstractItemView*>(m_tiles)
                                               : static_cast<QAbstractItemView*>(m_table);
    if (current.isValid() && other->currentIndex().row() != current.row()) {
        const QModelIndex target =
            current.siblingAtColumn(other == m_tiles ? m_tiles->modelColumn() : current.column());
        const QSignalBlocker blocker(other->selectionModel());
        other->selectionModel()->setCurrentIndex(
            target, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        other->viewport()->update();
    }
    updateCommands();
    m_plan->setCurrent(idAt(current));
    // The row of a volume of a series is no material
    if (!m_loading && current.isValid() && !idAt(current).isEmpty()) {
        m_states[m_list].current = idAt(current);
        emit materialChosen(idAt(current));
    }
}

int MaterialListPanel::tableColumn() const {
    const QModelIndex current = m_table->currentIndex();
    const int column = current.isValid() ? current.column()
                                         : columnOf(m_states.value(m_list).column);
    return column >= 0 && !m_header->isSectionHidden(column) ? column : 0;
}

QString MaterialListPanel::idAt(const QModelIndex& index) const {
    return index.isValid() ? index.data(ID_ROLE).toString() : QString();
}

int MaterialListPanel::columnOf(const QString& columnId) const {
    for (int column = 0; column < m_columns.size(); ++column) {
        if (m_columns.at(column).id == columnId) {
            return column;
        }
    }
    return -1;
}

int MaterialListPanel::shownMaterials() const {
    int shown = 0;
    for (int row = 0; row < m_filter->rowCount(); ++row) {
        if (m_filter->index(row, 0).data(HEADING_ROLE).toString().isEmpty()) {
            ++shown;
        }
    }
    return shown;
}

void MaterialListPanel::updateHidden() {
    const bool hidden = MaterialList::isHidden(m_list);
    m_pages->setCurrentWidget(hidden ? m_hiddenPage : m_pages->widget(0));
    QWidget* shown =
        planShowing() ? static_cast<QWidget*>(m_plan) : static_cast<QWidget*>(view());
    setFocusProxy(hidden ? static_cast<QWidget*>(m_showKindButton) : shown);
    if (!hidden) {
        return;
    }
    const QString name = MaterialList::nameOf(m_list);
    //: The page of a kind of materials hidden in the Navigator: %1 its name, %2 the number of
    //: its materials. In Polish: <b>Typ „%1” jest ukryty.</b> Jego materiały (%2) zostają w
    //: książce i są we „Wszystkich materiałach”. Typ wraca po zaznaczeniu go w Ustawieniach
    //: albo przyciskiem poniżej.
    m_hiddenText->setText(MaterialList::tr("<b>The kind \"%1\" is hidden.</b> Its materials "
                                           "(%2) stay in the book and in All Materials. The "
                                           "kind comes back when it is checked in the Settings "
                                           "or with the button below.")
                              .arg(name.toHtmlEscaped(),
                                   QLocale().toString(m_model->materialCount())));
    //: Shows a kind of materials hidden in the Navigator again: %1 its name. In Polish: Pokaż
    //: typ „%1”
    m_showKindButton->setText(MaterialList::tr("Show Kind \"%1\"").arg(name));
}

}  // namespace kalahari::gui
