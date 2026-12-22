// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file material_list_panel_layout.cpp
/// @brief The widgets of a list of materials: the commands, the search and the filters, the
///        table, the tiles and the plan of the cover, the footer and the page of a kind hidden

#include "kalahari/gui/panels/material_list_panel.h"

#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/gui/card_list.h"
#include "kalahari/gui/cover_names.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/link_names.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/card_page.h"
#include "kalahari/gui/panels/detail/material_list_filter.h"  // IWYU pragma: keep (views' model)
#include "kalahari/gui/panels/detail/material_list_internal.h"
#include "kalahari/gui/panels/detail/material_list_views.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/source_names.h"
#include "kalahari/gui/widgets/card_cell_delegate.h"
#include "kalahari/gui/widgets/cover_plan.h"
#include "kalahari/gui/widgets/flow_layout.h"

#include <QAbstractItemDelegate>
#include <QAbstractItemModel>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QModelIndex>
#include <QPoint>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpacerItem>
#include <QStackedWidget>
#include <QString>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <optional>
#include <utility>

namespace kalahari::gui {

using material_list::TILE_SPACING;

namespace {

/// The gap after the kind at the start of the commands, and between the filters
constexpr int TOOLS_GAP = 6;
constexpr int FILTERS_SPACING = 8;
/// The margins of the rows of the commands and of the filters at their sides
constexpr int ROWS_MARGIN_X = 6;
/// The narrowest the search gets
constexpr int SEARCH_WIDTH = 180;
/// The margins of the footer at its sides, and of the page of a kind hidden
constexpr int FOOTER_MARGIN_X = 8;
constexpr int HIDDEN_PAGE_MARGIN = 24;

}  // namespace

void MaterialListPanel::createLayout() {
    // The list, or in its place the page of a kind hidden in the Navigator
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    m_pages = new QStackedWidget(this);
    outer->addWidget(m_pages);
    auto* content = new QWidget(m_pages);
    m_pages->addWidget(content);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(createTools(content));
    layout->addWidget(createFilters(content));
    layout->addWidget(createViews(content), 1);
    layout->addWidget(createFooter(content));
    m_pages->addWidget(createHiddenPage());
    connectViews();
    connectPlan();
    connectFilters();
    setFocusProxy(m_table);
}

QWidget* MaterialListPanel::createTools(QWidget* parent) {
    // The kind and the commands of the material chosen, the gear at the right; the commands
    // go on in the next line where the panel is narrow (1366x768 at 150%)
    auto* tools = new QWidget(parent);
    tools->setObjectName(QStringLiteral("materialListTools"));
    auto* toolsRow = new QHBoxLayout(tools);
    toolsRow->setContentsMargins(ROWS_MARGIN_X, 4, ROWS_MARGIN_X, 4);
    toolsRow->setSpacing(2);
    auto* commands = new QWidget(tools);
    auto* toolsLayout = new FlowLayout(commands, 2, 2);
    auto* icon = new QLabel(tools);
    icon->setObjectName(QStringLiteral("materialListIcon"));
    m_heading = new QLabel(tools);
    m_heading->setObjectName(QStringLiteral("materialListHeading"));
    m_heading->setTextFormat(Qt::RichText);
    toolsLayout->addWidget(icon);
    toolsLayout->addWidget(m_heading);
    const auto separator = [](QWidget* row) {
        auto* line = new QFrame(row);
        line->setFrameShape(QFrame::VLine);
        line->setFrameShadow(QFrame::Sunken);
        return line;
    };
    const auto button = [tools](const char* name, bool text) {
        auto* tool = new QToolButton(tools);
        tool->setObjectName(QString::fromLatin1(name));
        tool->setAutoRaise(true);
        tool->setToolButtonStyle(text ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
        return tool;
    };
    toolsLayout->addItem(new QSpacerItem(TOOLS_GAP, 0));
    toolsLayout->addWidget(separator(tools));
    m_addButton = button("materialListAdd", true);
    m_editButton = button("materialListEdit", true);
    m_linkButton = button("materialListLink", false);
    m_copyButton = button("materialListCopy", false);
    m_entriesButton = button("materialListEntries", true);
    m_deleteButton = button("materialListDelete", false);
    m_tableButton = button("materialListTable", false);
    m_tilesButton = button("materialListTiles", false);
    m_planButton = button("materialListPlan", false);
    m_columnsButton = button("materialListColumns", false);
    m_groupsButton = button("materialListGroups", true);
    m_settingsButton = button("materialListSettings", false);
    m_restoreButton = button("materialListRestore", true);
    m_tableButton->setCheckable(true);
    m_tilesButton->setCheckable(true);
    m_planButton->setCheckable(true);
    m_groupsButton->setCheckable(true);
    m_addMenu = new QMenu(m_addButton);
    for (QToolButton* tool : {m_addButton, m_editButton, m_restoreButton, m_linkButton,
                              m_copyButton, m_entriesButton, m_deleteButton}) {
        toolsLayout->addWidget(tool);
    }
    auto* viewSeparator = separator(tools);
    viewSeparator->setObjectName(QStringLiteral("materialListViewSeparator"));
    toolsLayout->addWidget(viewSeparator);
    toolsLayout->addWidget(m_tableButton);
    toolsLayout->addWidget(m_tilesButton);
    toolsLayout->addWidget(m_planButton);
    toolsLayout->addWidget(separator(tools));
    toolsLayout->addWidget(m_columnsButton);
    toolsLayout->addWidget(m_groupsButton);
    toolsRow->addWidget(commands, 1);
    toolsRow->addWidget(m_settingsButton, 0, Qt::AlignTop);
    return tools;
}

QWidget* MaterialListPanel::createFilters(QWidget* parent) {
    // The search and the filters, in as many lines as the width needs; a label stays with its
    // field
    auto* filters = new QWidget(parent);
    filters->setObjectName(QStringLiteral("materialListFilters"));
    auto* filtersLayout = new FlowLayout(filters, FILTERS_SPACING, 2);
    filtersLayout->setContentsMargins(ROWS_MARGIN_X, 2, ROWS_MARGIN_X, 4);
    m_search = new QLineEdit(filters);
    m_search->setObjectName(QStringLiteral("materialListSearch"));
    m_search->setClearButtonEnabled(true);
    //: The search of a list of materials; %1: its keys. In Polish: Szukaj (%1)
    m_search->setPlaceholderText(
        MaterialList::tr("Search (%1)")
            .arg(ShortcutRules::keysText(QKeyCombination(Qt::ControlModifier, Qt::Key_F))));
    m_search->setMinimumWidth(SEARCH_WIDTH);
    m_search->installEventFilter(this);
    //: The filter of the list of the cover by what its materials are. In Polish: Rodzaj:
    m_partLabel = new QLabel(MaterialList::tr("&Kind:"), filters);
    m_partBox = new QComboBox(filters);
    m_partBox->setObjectName(QStringLiteral("materialListPart"));
    m_partBox->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_partLabel->setBuddy(m_partBox);
    //: The filter of a list of materials by what they are linked with. In Polish: Powiązane z:
    auto* linkedLabel = new QLabel(MaterialList::tr("Linked with:"), filters);
    m_linkedWith = new QComboBox(filters);
    m_linkedWith->setObjectName(QStringLiteral("materialListLinkedWith"));
    m_linkedWith->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    linkedLabel->setBuddy(m_linkedWith);
    //: The filter of a list of materials: those not linked with anything. In Polish: Bez
    //: powiązań
    m_withoutLinks = new QCheckBox(MaterialList::tr("Without links"), filters);
    m_withoutLinks->setObjectName(QStringLiteral("materialListWithoutLinks"));
    m_columnFiltersButton = new QToolButton(filters);
    m_columnFiltersButton->setObjectName(QStringLiteral("materialListColumnFilters"));
    m_columnFiltersButton->setAutoRaise(true);
    m_columnFiltersButton->setCheckable(true);
    m_columnFiltersButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    //: Shows a field under the header of each column that filters it. In Polish: Filtry kolumn
    m_columnFiltersButton->setText(MaterialList::tr("Column Filters"));
    m_clearButton = new QToolButton(filters);
    m_clearButton->setObjectName(QStringLiteral("materialListClearFilters"));
    m_clearButton->setAutoRaise(true);
    //: In Polish: Wyczyść filtry
    m_clearButton->setText(MaterialList::tr("Clear Filters"));
    filtersLayout->addWidget(m_search);
    for (const auto& [label, field] : {std::pair<QLabel*, QWidget*>{m_partLabel, m_partBox},
                                       std::pair<QLabel*, QWidget*>{linkedLabel, m_linkedWith}}) {
        auto* pair = new QHBoxLayout();
        pair->setSpacing(FILTERS_SPACING);
        pair->addWidget(label);
        pair->addWidget(field);
        filtersLayout->addLayout(pair);
    }
    filtersLayout->addWidget(m_withoutLinks);
    filtersLayout->addWidget(m_columnFiltersButton);
    filtersLayout->addWidget(m_clearButton);
    return filters;
}

QStackedWidget* MaterialListPanel::createViews(QWidget* parent) {
    // The table and the tiles
    m_stack = new QStackedWidget(parent);
    auto* table = new material_list::ListTable(m_stack);
    m_table = table;
    m_table->setObjectName(QStringLiteral("materialListTable"));
    m_header = new FilterHeader(m_table);
    m_table->setHorizontalHeader(m_header);
    m_table->setModel(m_filter);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSortingEnabled(true);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->verticalHeader()->hide();
    m_table->setShowGrid(false);
    m_rowDelegate = new material_list::TableDelegate(m_table);
    m_cardDelegate = new CardCellDelegate(m_book, m_table);
    m_table->setItemDelegate(m_rowDelegate);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_header->setContextMenuPolicy(Qt::CustomContextMenu);
    auto* tiles = new material_list::ListTiles(m_stack);
    m_tiles = tiles;
    m_tiles->setObjectName(QStringLiteral("materialListTiles"));
    m_tiles->setModel(m_filter);
    m_tiles->setViewMode(QListView::IconMode);
    m_tiles->setResizeMode(QListView::Adjust);
    m_tiles->setMovement(QListView::Static);
    m_tiles->setWrapping(true);
    m_tiles->setUniformItemSizes(true);
    m_tiles->setSpacing(TILE_SPACING / 2);
    m_tiles->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tiles->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tiles->setItemDelegate(new material_list::TileDelegate(m_tiles));
    m_tiles->setContextMenuPolicy(Qt::CustomContextMenu);
    m_stack->addWidget(m_table);
    m_stack->addWidget(m_tiles);
    // The plan of the cover
    m_planArea = new QScrollArea(m_stack);
    m_planArea->setObjectName(QStringLiteral("materialListPlanArea"));
    m_planArea->setWidgetResizable(true);
    m_planArea->setFrameShape(QFrame::NoFrame);
    m_plan = new CoverPlan(m_planArea);
    m_planArea->setWidget(m_plan);
    m_stack->addWidget(m_planArea);
    return m_stack;
}

QWidget* MaterialListPanel::createFooter(QWidget* parent) {
    // How many are shown, and how they are sorted
    auto* footer = new QWidget(parent);
    footer->setObjectName(QStringLiteral("materialListFooter"));
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(FOOTER_MARGIN_X, 2, FOOTER_MARGIN_X, 2);
    m_footer = new QLabel(footer);
    m_footer->setObjectName(QStringLiteral("materialListCount"));
    // What the keys of the set do takes more than one line in a narrow window
    m_footer->setWordWrap(true);
    m_sorting = new QLabel(footer);
    m_sorting->setObjectName(QStringLiteral("materialListSorting"));
    footerLayout->addWidget(m_footer);
    footerLayout->addStretch();
    footerLayout->addWidget(m_sorting);
    return footer;
}

QWidget* MaterialListPanel::createHiddenPage() {
    // The page of a kind hidden in the Navigator
    m_hiddenPage = new QWidget(m_pages);
    m_hiddenPage->setObjectName(QStringLiteral("materialListHidden"));
    auto* hiddenLayout = new QVBoxLayout(m_hiddenPage);
    hiddenLayout->setContentsMargins(HIDDEN_PAGE_MARGIN, HIDDEN_PAGE_MARGIN, HIDDEN_PAGE_MARGIN,
                                     HIDDEN_PAGE_MARGIN);
    hiddenLayout->addStretch();
    m_hiddenIcon = new QLabel(m_hiddenPage);
    m_hiddenIcon->setAlignment(Qt::AlignHCenter);
    m_hiddenText = new QLabel(m_hiddenPage);
    m_hiddenText->setObjectName(QStringLiteral("materialListHiddenText"));
    m_hiddenText->setWordWrap(true);
    m_hiddenText->setAlignment(Qt::AlignHCenter);
    m_hiddenText->setTextFormat(Qt::RichText);
    m_showKindButton = new QPushButton(m_hiddenPage);
    m_showKindButton->setObjectName(QStringLiteral("materialListShowKind"));
    hiddenLayout->addWidget(m_hiddenIcon);
    hiddenLayout->addWidget(m_hiddenText);
    hiddenLayout->addWidget(m_showKindButton, 0, Qt::AlignHCenter);
    hiddenLayout->addStretch();
    connect(m_showKindButton, &QPushButton::clicked, this,
            [this]() { emit requestShowKind(m_list); });
    return m_hiddenPage;
}

void MaterialListPanel::connectViews() {
    for (QAbstractItemView* view : {static_cast<QAbstractItemView*>(m_table),
                                    static_cast<QAbstractItemView*>(m_tiles)}) {
        view->installEventFilter(this);
        connect(view, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex& index) {
            if (const QString id = idAt(index); !id.isEmpty()) {
                emit requestOpen(id);
            }
        });
        connect(view, &QWidget::customContextMenuRequested, this,
                [this, view](const QPoint& pos) { showMenuAt(view, pos); });
        connect(view->selectionModel(), &QItemSelectionModel::currentChanged, this,
                [this, view](const QModelIndex& current) { onCurrentChanged(view, current); });
    }
    connect(m_header, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { showColumnsMenu(m_header->mapToGlobal(pos)); });
    connect(m_header, &QHeaderView::sectionMoved, this, [this]() {
        if (!m_loading) {
            keepColumns();
        }
    });
    connect(m_header, &QHeaderView::sortIndicatorChanged, this, [this]() { updateFooter(); });
    connect(m_table->horizontalScrollBar(), &QScrollBar::valueChanged, this,
            [this]() { m_header->placeFields(); });
    connect(m_filter, &QAbstractItemModel::rowsInserted, this, [this]() { updateFooter(); });
    connect(m_filter, &QAbstractItemModel::rowsRemoved, this, [this]() { updateFooter(); });
    connect(m_filter, &QAbstractItemModel::modelReset, this, [this]() { updateFooter(); });
    connect(m_filter, &QAbstractItemModel::layoutChanged, this, [this]() { updateFooter(); });
    // The volumes of a series collapsed stay collapsed with other rows of the filter
    for (const auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
    {
        connect(m_filter, signal, this, [this]() { applyCollapsed(); });
    }
    connect(m_filter, &QAbstractItemModel::modelReset, this, [this]() { applyCollapsed(); });
    connect(m_filter, &QAbstractItemModel::layoutChanged, this, [this]() { applyCollapsed(); });
    // A click on the row of a volume collapses or expands it
    connect(m_table, &QAbstractItemView::clicked, this, [this](const QModelIndex& index) {
        if (const std::optional<int> volume = volumeHeadingAt(index)) {
            setVolumeCollapsed(*volume, !isVolumeCollapsed(*volume));
        }
    });
}

void MaterialListPanel::connectPlan() {
    // Another volume of a series: its cover
    connect(&m_book, &core::ProjectManager::currentBookChanged, this,
            &MaterialListPanel::updatePlan);
    // The parts of the cover are the book's: a part turned on or off moves the materials of
    // its places on the plan and in the column of the place
    connect(m_plan, &CoverPlan::partsChanged, this, [this](const core::CoverParts& parts) {
        if (!m_book.setCoverParts(parts)) {
            m_plan->setParts(m_book.coverParts());
            //: The status bar when the parts of the cover of a book open read-only or not
            //: written cannot be saved. In Polish: Nie zapisano części okładki
            emit message(MaterialList::tr("The parts of the cover were not saved."));
        }
    });
    connect(&m_book, &core::ProjectManager::coverPartsChanged, this, [this]() {
        if (!MaterialList::isCover(m_list)) {
            return;
        }
        // The places change only with the flaps and the jacket, not with the endpapers
        const core::CoverParts parts = m_book.coverParts();
        if (parts.flaps != m_coverFlaps || parts.jacket != m_coverJacket) {
            refresh();
        } else if (!(m_plan->parts() == parts)) {
            m_plan->setParts(parts);
        }
    });
    connect(m_plan, &CoverPlan::message, this, &MaterialListPanel::message);
    connect(m_plan, &CoverPlan::endpaperChosen, this, &MaterialListPanel::endpaperChosen);
    connect(m_plan, &CoverPlan::endpaperPictureRequested, this,
            &MaterialListPanel::requestEndpaperPicture);
    // The plan chooses in the list, opens and has the menu of a row
    connect(m_plan, &CoverPlan::currentChanged, this,
            [this](const QString& id) { selectMaterial(id); });
    connect(m_plan, &CoverPlan::activated, this, [this](const QString& id) {
        emit requestEdit(id, true);
    });
    connect(m_plan, &CoverPlan::menuRequested, this,
            [this](const QString& id, const QPoint& globalPos) {
                selectMaterial(id);
                QMenu menu(this);
                fillMenu(menu);
                menu.exec(globalPos);
            });
}

void MaterialListPanel::connectFilters() {
    connect(m_search, &QLineEdit::textChanged, this, [this]() { applyFilters(); });
    connect(m_partBox, &QComboBox::currentIndexChanged, this, [this]() {
        m_states[m_list].part = m_partBox->currentData().toString();
        applyFilters();
    });
    connect(m_linkedWith, &QComboBox::currentIndexChanged, this, [this]() { applyFilters(); });
    connect(m_withoutLinks, &QCheckBox::toggled, this, [this]() { applyFilters(); });
    connect(m_columnFiltersButton, &QToolButton::toggled, this,
            [this](bool shown) { showColumnFilters(shown); });
    connect(m_clearButton, &QToolButton::clicked, this, &MaterialListPanel::clearFilters);
}

}  // namespace kalahari::gui
