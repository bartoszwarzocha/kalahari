// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file navigator_panel.cpp
/// @brief Navigator panel: its bar and tree, the book it shows and the questions about a node
///
/// The other parts of NavigatorPanel are in navigator_panel_*.cpp, each of one subject; the
/// tree itself is in navigator_tree.cpp.

#include "kalahari/gui/panels/navigator_panel.h"

#include "kalahari/core/access_keys.h"
#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/material_source.h"
#include "kalahari/gui/panels/detail/navigator_panel_internal.h"
#include "kalahari/gui/panels/detail/navigator_tree.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/shortcut_rules.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMimeData>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <optional>
#include <utility>

namespace kalahari::gui {

namespace navigator {

QString typeOf(const QTreeWidgetItem* item) {
    return item->data(0, TYPE_ROLE).toString();
}

void setDragAndDrop(QTreeWidgetItem* item, bool dragged, bool takesDrops) {
    Qt::ItemFlags flags = item->flags();
    flags.setFlag(Qt::ItemIsDragEnabled, dragged);
    flags.setFlag(Qt::ItemIsDropEnabled, takesDrops);
    item->setFlags(flags);
}

QList<QTreeWidgetItem*> nodesUnder(const QTreeWidgetItem* item) {
    // Without recursion: the nodes still to visit, the next one last
    QList<QTreeWidgetItem*> nodes;
    QList<QTreeWidgetItem*> pending;
    const auto wait = [&pending](const QTreeWidgetItem* parent) {
        for (int i = parent->childCount() - 1; i >= 0; --i) {
            pending.append(parent->child(i));
        }
    };
    wait(item);
    while (!pending.isEmpty()) {
        QTreeWidgetItem* node = pending.takeLast();
        nodes.append(node);
        wait(node);
    }
    return nodes;
}

bool isElementType(const QString& type) {
    return type == QLatin1String("text_element") || type == QLatin1String("group_element") ||
           type == QLatin1String("window_element");
}

bool isWorkshopNode(const QString& type) {
    return type == QLatin1String("workshop") || type == QLatin1String("workshop_shelf") ||
           type == QLatin1String("workshop_group");
}

bool isCardAbove(const QTreeWidgetItem* item) {
    return item->childCount() > 0 && item->data(0, WORKSHOP_ROLE).toBool() &&
           typeOf(item) == QLatin1String("text_element");
}

std::optional<core::BookPlace> sectionPlaceOf(const QString& type) {
    if (type == QLatin1String("section_frontmatter")) {
        return core::BookPlace::Front;
    }
    if (type == QLatin1String("section_body")) {
        return core::BookPlace::Main;
    }
    if (type == QLatin1String("section_backmatter")) {
        return core::BookPlace::Back;
    }
    return std::nullopt;
}

QKeyCombination addKeys() {
    return QKeyCombination(Qt::ControlModifier | Qt::ShiftModifier, Qt::Key_Return);
}

QKeyCombination versionHistoryKeys() {
#ifdef Q_OS_MACOS
    return QKeyCombination(Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier, Qt::Key_H);
#else
    return QKeyCombination(Qt::AltModifier | Qt::ShiftModifier, Qt::Key_H);
#endif
}

}  // namespace navigator

using navigator::addKeys;
using navigator::COLOR_ROLE;
using navigator::ID_ROLE;
using navigator::isElementType;
using navigator::sectionPlaceOf;
using navigator::TYPE_ROLE;
using navigator::typeOf;
using navigator::WORKSHOP_ROLE;

namespace {

/// Milliseconds the filter waits after a key before it filters the tree
constexpr int FILTER_DELAY = 300;
/// The narrowest the type filter and the filter field get in a narrow dock, where the bar keeps
/// its buttons in view: narrower than their texts, and than the minimum the fonts of Windows
/// give a field
constexpr int TYPE_FILTER_MIN_WIDTH = 64;
constexpr int SEARCH_MIN_WIDTH = 36;

/// A tool button of the bar of the Navigator with icon @p iconId and tooltip @p tip, its name
/// for a screen reader too
QToolButton* barButton(QWidget* parent, const char* iconId, const QString& tip) {
    auto* button = new QToolButton(parent);
    button->setIcon(core::ArtProvider::getInstance().getIcon(iconId, core::IconContext::Menu));
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setAutoRaise(true);
    return button;
}

}  // namespace

NavigatorPanel::NavigatorPanel(core::ProjectManager& book, QWidget* parent)
    : QWidget(parent), m_book(book) {
    // A card shows its color wherever it was changed; the current volume of a series is bold
    connect(&m_book, &core::ProjectManager::cardChanged, this, &NavigatorPanel::refreshItem);
    connect(&m_book, &core::ProjectManager::currentBookChanged, this,
            &NavigatorPanel::showCurrentBook);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    layout->addLayout(createFilterBar());
    createTree();
    layout->addWidget(m_treeWidget);

    // The buttons of the bar that work on the tree
    connect(m_addButton, &QToolButton::clicked, this,
            [this]() { addOn(m_treeWidget->currentItem()); });
    connect(m_expandAllButton, &QToolButton::clicked, m_treeWidget, &QTreeWidget::expandAll);
    connect(m_collapseAllButton, &QToolButton::clicked, m_treeWidget, &QTreeWidget::collapseAll);

    // The icons follow the theme; a material that got or lost its bibliographic description
    // changes the number of Sources
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &NavigatorPanel::refreshIcons);
    connect(&m_book, &core::ProjectManager::sourcesChanged, this,
            &NavigatorPanel::refreshSourcesCount);
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged, this,
            &NavigatorPanel::updateHighlightColor);
    updateHighlightColor();

    core::Logger::getInstance().debug("NavigatorPanel initialized");
}

QHBoxLayout* NavigatorPanel::createFilterBar() {
    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(4, 4, 4, 0);
    bar->setSpacing(2);

    m_typeFilter = new QComboBox(this);
    m_typeFilter->addItem(tr("All"), static_cast<int>(FilterType::All));
    m_typeFilter->addItem(tr("Text"), static_cast<int>(FilterType::TextFiles));
    m_typeFilter->addItem(tr("Mind Maps"), static_cast<int>(FilterType::MindMaps));
    m_typeFilter->addItem(tr("Timelines"), static_cast<int>(FilterType::Timelines));
    m_typeFilter->addItem(tr("Other"), static_cast<int>(FilterType::OtherFiles));
    m_typeFilter->setToolTip(tr("Filter by document type"));
    m_typeFilter->setMinimumWidth(TYPE_FILTER_MIN_WIDTH);
    connect(m_typeFilter, &QComboBox::currentIndexChanged, this,
            &NavigatorPanel::onTypeFilterChanged);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Filter tree..."));
    m_searchEdit->setAccessibleName(m_searchEdit->placeholderText());
    m_searchEdit->setClearButtonEnabled(false);  // The bar has its own button
    m_searchEdit->setMinimumWidth(SEARCH_MIN_WIDTH);

    m_clearButton = barButton(this, "common.cancel", tr("Clear filter"));
    m_clearButton->setVisible(false);  // Until there is text to clear

    // Add... on the current node, as its menu and Ctrl+Shift+Enter
    //: The "+" button of the Navigator: Add... on the current node; %1: its keys. In Polish:
    //: Dodaj... (%1)
    m_addButton = barButton(this, "book.addElement",
                            tr("Add... (%1)").arg(ShortcutRules::keysText(addKeys())));
    m_addButton->setAccessibleName(core::withoutAccessKey(tr("&Add...")));  // its keys apart
    m_addButton->setEnabled(false);
    m_expandAllButton = barButton(this, "common.expandMore", tr("Expand All"));
    m_collapseAllButton = barButton(this, "common.expandLess", tr("Collapse All"));

    bar->addWidget(m_typeFilter);
    bar->addWidget(m_searchEdit);
    bar->addWidget(m_clearButton);
    bar->addWidget(m_addButton);
    bar->addWidget(m_expandAllButton);
    bar->addWidget(m_collapseAllButton);

    // The tree is filtered a moment after the last key
    m_filterDebounceTimer = new QTimer(this);
    m_filterDebounceTimer->setSingleShot(true);
    m_filterDebounceTimer->setInterval(FILTER_DELAY);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        m_clearButton->setVisible(!text.isEmpty());
        m_filterDebounceTimer->start();
    });
    connect(m_filterDebounceTimer, &QTimer::timeout, this,
            [this]() { filterTree(m_searchEdit->text()); });
    connect(m_clearButton, &QToolButton::clicked, this, &NavigatorPanel::clearFilter);
    return bar;
}

void NavigatorPanel::createTree() {
    navigator::NavigatorTree::Requests requests;
    requests.move = [this](const QString& elementId, const core::ElementPlace& place,
                           const QString& bookId) {
        core::Logger::getInstance().info("NavigatorPanel: Element {} dragged to place {} of {}",
                                         elementId.toStdString(), place.index,
                                         place.groupId.isEmpty()
                                             ? core::bookPlaceName(place.place).toStdString()
                                             : place.groupId.toStdString());
        emit elementMovedTo(elementId, place, bookId);
    };
    // A volume of a series dragged among the others: as Volume Earlier and Later
    requests.moveVolume = [this](const QString& bookId, qsizetype index) {
        const core::BookProject* project = m_book.project();
        const qsizetype from = project != nullptr ? project->bookIndex(bookId) : -1;
        if (from >= 0) {
            emit requestMoveVolume(bookId, static_cast<int>(index - from));
        }
    };
    // Files, web addresses and pictures from outside the program are new materials, linked
    // with the node of the book they were dropped or pasted on (QUICK_MATERIALS_SETTING)
    requests.takesMaterials = [this]() { return !m_readOnly && m_book.isProjectOpen(); };
    requests.linksMaterials = [this](const QTreeWidgetItem* item) {
        return quickMaterials() == QLatin1String("link") && !isWorkshopItem(item) &&
               !NavigatorPanel::linkOf(m_book, item).isEmpty();
    };
    requests.addMaterials = [this](const IncomingMaterials& incoming, const QString& link) {
        emit requestAddMaterials(incoming, link);
    };
    auto* tree = new navigator::NavigatorTree(m_book, std::move(requests), this);
    tree->setItemDelegate(new navigator::CountDelegate(tree));
    m_treeWidget = tree;
    //: The name of the tree of the Navigator for a screen reader, the title of its panel. In
    //: Polish: Nawigator
    m_treeWidget->setAccessibleName(tr("Navigator"));

    // The size of the icons before any icon is added, which would else be scaled
    m_currentIconSize =
        core::ArtProvider::getInstance().getIconSize(core::IconContext::TreeView);
    m_treeWidget->setIconSize(QSize(m_currentIconSize, m_currentIconSize));

    // No book is open yet: loadProject() fills the tree
    //: The header of the Navigator while no book is open. In Polish: Żadna książka nie jest
    //: otwarta
    m_treeWidget->setHeaderLabel(tr("No book is open"));

    // The elements are dragged to their new places; a collapsed group or section that the
    // dragged element rests on opens (NavigatorTree), so that it can go inside
    m_treeWidget->setDragEnabled(true);
    m_treeWidget->setAcceptDrops(true);
    m_treeWidget->setDropIndicatorShown(true);
    m_treeWidget->setDragDropMode(QAbstractItemView::InternalMove);
    m_treeWidget->setDefaultDropAction(Qt::MoveAction);

    m_treeWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_treeWidget, &QTreeWidget::customContextMenuRequested, this,
            &NavigatorPanel::showContextMenu);
    // The node chosen with the keys shows its properties; the keys of the tree: Add...,
    // Rename and Delete on the current node
    connect(m_treeWidget, &QTreeWidget::currentItemChanged, this,
            &NavigatorPanel::onCurrentItemChanged);
    m_treeWidget->installEventFilter(this);
    // Enter and a double click open the node (itemActivated comes with both: a double click
    // has no handler of its own, which would open the node twice); a click shows its page or
    // its properties
    connect(m_treeWidget, &QTreeWidget::itemActivated, this, &NavigatorPanel::onItemActivated);
    connect(m_treeWidget, &QTreeWidget::itemClicked, this, &NavigatorPanel::onItemClicked);
}

void NavigatorPanel::clearDocument() {
    m_treeWidget->clear();
    m_otherFilesItem = nullptr;
    m_highlightedItem = nullptr;
    m_unassignedItem = nullptr;
    m_unassignedCount = 0;
    m_unassignedExpanded = true;
    m_projectFolder.clear();
    m_standaloneFiles.clear();
    m_cardTrees.clear();
    //: The header of the Navigator while no book is open. In Polish: Żadna książka nie jest
    //: otwarta
    m_treeWidget->setHeaderLabel(tr("No book is open"));
    updateAddButton();
}

void NavigatorPanel::loadProject(const core::BookProject& project,
                                 const core::BookTypeRegistry& registry) {
    // The files open outside the book and the highlighted element come back after the tree
    // is made again, and whether "Unassigned Files" was open, which setUnassignedFiles() gives
    // back
    const QStringList standaloneFilePaths = m_standaloneFiles.keys();
    const QString highlightedId =
        m_highlightedItem != nullptr ? m_highlightedItem->data(0, ID_ROLE).toString() : QString();
    if (m_unassignedItem != nullptr) {
        m_unassignedExpanded = m_unassignedItem->isExpanded();
    }
    m_treeWidget->clear();
    m_otherFilesItem = nullptr;
    m_highlightedItem = nullptr;
    m_unassignedItem = nullptr;
    m_standaloneFiles.clear();

    // The project, named after the title of its book or after its series: the book or the
    // volumes, its Workshop and the files that no element has (setUnassignedFiles()); the
    // files open outside the book have a node of their own after it
    QTreeWidgetItem* rootItem = addProjectItem(project);
    if (project.books.isEmpty()) {
        addBookItem(rootItem, nullptr, -1, registry);
    }
    const bool series = project.books.size() > 1;
    for (qsizetype i = 0; i < project.books.size(); ++i) {
        addBookItem(rootItem, &project.books.at(i), series ? i : -1, registry);
    }
    showCurrentBook();
    addWorkshopItem(rootItem, project, registry);

    // A book open read-only is grey (itemIcon())
    if (m_readOnly) {
        refreshItemIcons(rootItem);
    }
    for (const QString& path : standaloneFilePaths) {
        addStandaloneFile(path);
    }
    // The element open in the editor stays highlighted
    if (QTreeWidgetItem* item = findItemByElementId(highlightedId)) {
        m_highlightedItem = item;
        item->setBackground(0, QBrush(m_highlightColor));
    }
    updateAddButton();
}

QTreeWidgetItem* NavigatorPanel::addProjectItem(const core::BookProject& project) {
    // A series has the volumes under its name
    const bool series = project.books.size() > 1;
    if (series) {
        //: The header of the Navigator with the open series of books. In Polish: Struktura
        //: serii
        m_treeWidget->setHeaderLabel(tr("Series Structure"));
    } else {
        //: The header of the Navigator with the open book. In Polish: Struktura książki
        m_treeWidget->setHeaderLabel(tr("Book Structure"));
    }
    auto* rootItem = new QTreeWidgetItem(m_treeWidget);
    const QString bookTitle = project.books.isEmpty() ? QString() : project.books.first().title;
    rootItem->setText(0, series ? seriesName(project) : bookTitle);
    rootItem->setData(0, ID_ROLE, QString());
    rootItem->setData(0, TYPE_ROLE, QStringLiteral("document"));
    rootItem->setIcon(0, core::ArtProvider::getInstance().getIcon(
                             getIconIdForType(QStringLiteral("document")),
                             core::IconContext::TreeView));
    rootItem->setExpanded(true);
    // Not dragged; the volumes of a series make it take their drops (addBookItem())
    navigator::setDragAndDrop(rootItem, false, false);
    return rootItem;
}

QString NavigatorPanel::currentElementId() const {
    const QTreeWidgetItem* item = m_treeWidget->currentItem();
    return item != nullptr && isElementType(typeOf(item)) ? item->data(0, ID_ROLE).toString()
                                                          : QString();
}

void NavigatorPanel::restoreCurrentElement(const QString& elementId) {
    QTreeWidgetItem* item = findItemByElementId(elementId);
    if (item == nullptr) {
        return;
    }
    {
        const QSignalBlocker blocker(m_treeWidget);
        m_treeWidget->setCurrentItem(item);
    }
    updateAddButton();
}

QString NavigatorPanel::bookName(const core::ProjectBook& book) {
    //: The node of the book in the Navigator, unless the writer names it. In Polish: Książka
    return book.name.isEmpty() ? tr("Book") : book.name;
}

QString NavigatorPanel::workshopName(const core::BookProject& project) {
    //: The node of the Workshop in the Navigator: the elements of the work on the book, which
    //: the finished book does not have, unless the writer names it. In Polish: Warsztat
    return project.workshop.name.isEmpty() ? tr("Workshop") : project.workshop.name;
}

bool NavigatorPanel::isWorkshopItem(const QTreeWidgetItem* item) {
    return item != nullptr && item->data(0, WORKSHOP_ROLE).toBool();
}

bool NavigatorPanel::isMaterialItem(const core::ProjectManager& book, const QTreeWidgetItem* item) {
    if (!isWorkshopItem(item) || typeOf(item) != QLatin1String("window_element")) {
        return false;
    }
    const core::ProjectElement* element = book.findElement(item->data(0, ID_ROLE).toString());
    return element != nullptr && core::ProjectManager::isMaterial(*element);
}

QColor NavigatorPanel::cardColorOf(const QTreeWidgetItem* item) {
    return item != nullptr ? item->data(0, COLOR_ROLE).value<QColor>() : QColor();
}

QString NavigatorPanel::linkOf(const core::ProjectManager& book, const QTreeWidgetItem* item) {
    if (item == nullptr) {
        return {};
    }
    const QString type = typeOf(item);
    if (isElementType(type)) {
        return item->data(0, ID_ROLE).toString();
    }
    const std::optional<core::BookPlace> section = sectionPlaceOf(type);
    const core::BookProject* project = book.project();
    return section && project != nullptr ? project->sectionLink(*section) : QString();
}

QStringList NavigatorPanel::linksOf(const QMimeData* data) {
    if (data == nullptr || !data->hasFormat(QLatin1String(LINKS_MIME_TYPE))) {
        return {};
    }
    return QString::fromUtf8(data->data(QLatin1String(LINKS_MIME_TYPE)))
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

void NavigatorPanel::setReadOnly(bool readOnly) {
    m_readOnly = readOnly;
    // Nothing is dragged in a book open read-only, and nothing is dropped on it
    m_treeWidget->setDragDropMode(readOnly ? QAbstractItemView::NoDragDrop
                                           : QAbstractItemView::InternalMove);
    for (int i = 0; i < m_treeWidget->topLevelItemCount(); ++i) {
        refreshItemIcons(m_treeWidget->topLevelItem(i));
    }
}

QString NavigatorPanel::changeRefusal() const {
    if (!m_book.isProjectOpen()) {
        return tr("No book is open");
    }
    return m_readOnly ? readOnlyReason() : QString();
}

void NavigatorPanel::onSettingsChanged() {
    updateAddButton();
    // The dots of the colors of the cards, shown or not
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        const QString elementId = (*it)->data(0, ID_ROLE).toString();
        if (const core::ProjectElement* element =
                isElementType(typeOf(*it)) ? m_book.findElement(elementId) : nullptr) {
            showCardColor(*it, *element);
        }
    }
}

void NavigatorPanel::updateAddButton() {
    if (m_addButton == nullptr) {
        return;
    }
    const QString refusal = changeRefusal();
    const bool canAdd = refusal.isEmpty() && addTargetOf(m_treeWidget->currentItem()).has_value();
    m_addButton->setEnabled(canAdd);
    // A book open read-only says why nothing can be added
    const QString tip = tr("Add... (%1)").arg(ShortcutRules::keysText(addKeys()));
    m_addButton->setToolTip(m_readOnly ? tip + QLatin1Char('\n') + refusal : tip);
}

QTreeWidgetItem* NavigatorPanel::findItemByElementId(const QString& elementId) const {
    if (elementId.isEmpty()) {
        return nullptr;
    }
    for (QTreeWidgetItemIterator it(m_treeWidget); *it != nullptr; ++it) {
        if ((*it)->data(0, ID_ROLE).toString() == elementId) {
            return *it;
        }
    }
    return nullptr;
}

}  // namespace kalahari::gui
