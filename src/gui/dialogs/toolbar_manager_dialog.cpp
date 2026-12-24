// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_dialog.cpp
/// @brief Implementation of ToolbarManagerDialog
///
/// OpenSpec #00031: Toolbar System

#include "kalahari/gui/dialogs/toolbar_manager_dialog.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/toolbar_manager.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/layout_utils.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QLabel>
#include <QRegularExpression>
#include <QSize>
#include <QSplitter>
#include <QVBoxLayout>

#include <optional>

namespace kalahari::gui::dialogs {

namespace {

/// @brief The window: the least size, and the size it likes (higher by the heading)
constexpr QSize MIN_SIZE{640, 420};
constexpr QSize PREFERRED_SIZE{1000, 650};

/// @brief The widths of the three columns at first: the toolbars, the commands, and those of
/// the toolbar chosen
constexpr int TOOLBARS_WIDTH = 180;
constexpr int COMMANDS_WIDTH = 500;
constexpr int TOOLBAR_COMMANDS_WIDTH = 220;

/// @brief The square buttons beside the commands of the toolbar, and the room between their
/// groups
constexpr int SIDE_BUTTON_SIZE = 32;
constexpr int SIDE_BUTTONS_GAP = 10;

}  // namespace

// ============================================================================
// Constructor
// ============================================================================

ToolbarManagerDialog::ToolbarManagerDialog(ToolbarManager* manager, QWidget* parent)
    : KalahariDialog(parent)
    , m_toolbarManager(manager)
{
    setHeading(tr("Customize Toolbars"),
               //: The heading of the Customize Toolbars window. In Polish: Wybierz pasek
               //: narzędzi po lewej, a potem dodawaj, usuwaj i układaj jego polecenia.
               tr("Choose a toolbar on the left, then add, remove and order its commands."));
    setHeadingIcon(QStringLiteral("tools.toolbarManager"));
    // A low heading leaves the room to the lists
    setCompactHeading(true);
    setApplyButtonVisible(true);
    // Higher by the heading, and smaller where the screen is, e.g. 1366x768 at 150%: the
    // lists get shorter
    setMinimumSize(MIN_SIZE);
    kalahari::gui::utils::resizeWithinScreen(this, withHeading(PREFERRED_SIZE));

    // Initialize built-in toolbar IDs
    // OpenSpec #00037: Added quickActions, insert, styles, help toolbars
    m_builtInToolbarIds << "file" << "edit" << "book" << "quickActions"
                        << "format" << "insert" << "styles" << "views" << "view" << "tools" << "help";

    setupUI();
    createConnections();
    loadToolbarConfigs();
    populateToolbarList();
    populateAvailableCommands();

    // Select first toolbar if available
    if (m_toolbarList->count() > 0) {
        m_toolbarList->setCurrentRow(0);
    }

    updateButtonStates();
}

// ============================================================================
// UI Setup
// ============================================================================

void ToolbarManagerDialog::setupUI() {
    // Create 3-column splitter
    QSplitter* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    // Add three panels
    splitter->addWidget(createToolbarListPanel());
    splitter->addWidget(createAvailableCommandsPanel());
    splitter->addWidget(createCurrentToolbarPanel());

    // The commands get the most room, so their names can be read on a small screen too
    splitter->setSizes({TOOLBARS_WIDTH, COMMANDS_WIDTH, TOOLBAR_COMMANDS_WIDTH});
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);

    contentLayout()->addWidget(splitter, 1);

    // Reset to Defaults apart from OK, Cancel and Apply, which close the dialog or save
    m_resetBtn = addSideButton(tr("Reset to Defaults"));
}

QWidget* ToolbarManagerDialog::createToolbarListPanel() {
    QWidget* panel = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);

    // Group box
    QGroupBox* group = new QGroupBox(tr("Toolbars"), panel);
    QVBoxLayout* groupLayout = new QVBoxLayout(group);

    // Toolbar list
    m_toolbarList = new QListWidget(group);
    m_toolbarList->setAccessibleName(group->title());  // a list takes none from its group
    m_toolbarList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_toolbarList->setMinimumWidth(TOOLBARS_WIDTH);
    groupLayout->addWidget(m_toolbarList, 1);

    // Toolbar management buttons
    QHBoxLayout* toolbarBtnLayout = new QHBoxLayout();

    m_newToolbarBtn = new QPushButton(tr("New..."), group);
    m_newToolbarBtn->setToolTip(tr("Create a new user toolbar"));
    toolbarBtnLayout->addWidget(m_newToolbarBtn);

    m_renameToolbarBtn = new QPushButton(tr("Rename..."), group);
    m_renameToolbarBtn->setToolTip(tr("Rename the selected toolbar"));
    toolbarBtnLayout->addWidget(m_renameToolbarBtn);

    m_deleteToolbarBtn = new QPushButton(tr("Delete"), group);
    m_deleteToolbarBtn->setToolTip(tr("Delete the selected user toolbar"));
    toolbarBtnLayout->addWidget(m_deleteToolbarBtn);

    groupLayout->addLayout(toolbarBtnLayout);

    layout->addWidget(group);
    return panel;
}

QWidget* ToolbarManagerDialog::createAvailableCommandsPanel() {
    QWidget* panel = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);

    // Group box
    QGroupBox* group = new QGroupBox(tr("Available Commands"), panel);
    QVBoxLayout* groupLayout = new QVBoxLayout(group);

    // Category filter
    QHBoxLayout* filterLayout = new QHBoxLayout();
    QLabel* categoryLabel = new QLabel(tr("Category:"), group);
    filterLayout->addWidget(categoryLabel);

    m_categoryCombo = new QComboBox(group);
    m_categoryCombo->addItem(tr("All Categories"), QString());
    filterLayout->addWidget(m_categoryCombo, 1);
    groupLayout->addLayout(filterLayout);

    // Search filter
    QHBoxLayout* searchLayout = new QHBoxLayout();
    QLabel* searchLabel = new QLabel(tr("Search:"), group);
    searchLayout->addWidget(searchLabel);

    m_searchFilter = new QLineEdit(group);
    m_searchFilter->setPlaceholderText(tr("Filter commands..."));
    m_searchFilter->setClearButtonEnabled(true);
    searchLayout->addWidget(m_searchFilter, 1);
    groupLayout->addLayout(searchLayout);

    // Commands tree
    m_availableCommands = new QTreeWidget(group);
    m_availableCommands->setAccessibleName(group->title());  // a list takes none from its group
    m_availableCommands->setHeaderLabels({tr("Command"), tr("Shortcut")});
    m_availableCommands->setRootIsDecorated(true);
    m_availableCommands->setSelectionMode(QAbstractItemView::SingleSelection);
    // The names get the room; the shortcuts only as much as they need
    m_availableCommands->setIndentation(m_availableCommands->fontMetrics().height());
    m_availableCommands->header()->setStretchLastSection(false);
    m_availableCommands->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_availableCommands->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    groupLayout->addWidget(m_availableCommands, 1);

    // Add button
    m_addCommandBtn = new QPushButton(tr("Add to Toolbar >>"), group);
    m_addCommandBtn->setToolTip(tr("Add selected command to the current toolbar"));
    groupLayout->addWidget(m_addCommandBtn);

    layout->addWidget(group);
    return panel;
}

QWidget* ToolbarManagerDialog::createCurrentToolbarPanel() {
    QWidget* panel = new QWidget(this);
    QVBoxLayout* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);

    // Group box
    QGroupBox* group = new QGroupBox(tr("Current Toolbar"), panel);
    QVBoxLayout* groupLayout = new QVBoxLayout(group);

    // Horizontal layout for list and buttons
    QHBoxLayout* contentLayout = new QHBoxLayout();

    // Commands list
    m_currentToolbar = new QListWidget(group);
    m_currentToolbar->setAccessibleName(group->title());  // a list takes none from its group
    m_currentToolbar->setSelectionMode(QAbstractItemView::SingleSelection);
    m_currentToolbar->setDragDropMode(QAbstractItemView::InternalMove);
    m_currentToolbar->setDefaultDropAction(Qt::MoveAction);
    // QListWidget requires explicit icon size (default is too small/zero)
    m_currentToolbar->setIconSize(QSize(IconSet::MENU_SIZE, IconSet::MENU_SIZE));
    contentLayout->addWidget(m_currentToolbar, 1);

    // Control buttons (vertical)
    QVBoxLayout* btnLayout = new QVBoxLayout();
    btnLayout->setSpacing(4);

    auto& art = kalahari::core::ArtProvider::getInstance();

    m_moveUpBtn = new QPushButton(group);
    m_moveUpBtn->setIcon(art.getIcon("navigation.up", kalahari::core::IconContext::Button));
    m_moveUpBtn->setToolTip(tr("Move Up"));
    m_moveUpBtn->setFixedSize(SIDE_BUTTON_SIZE, SIDE_BUTTON_SIZE);
    btnLayout->addWidget(m_moveUpBtn);

    m_moveDownBtn = new QPushButton(group);
    m_moveDownBtn->setIcon(art.getIcon("navigation.down", kalahari::core::IconContext::Button));
    m_moveDownBtn->setToolTip(tr("Move Down"));
    m_moveDownBtn->setFixedSize(SIDE_BUTTON_SIZE, SIDE_BUTTON_SIZE);
    btnLayout->addWidget(m_moveDownBtn);

    btnLayout->addSpacing(SIDE_BUTTONS_GAP);

    m_removeBtn = new QPushButton(group);
    m_removeBtn->setIcon(art.getIcon("action.delete", kalahari::core::IconContext::Button));
    m_removeBtn->setToolTip(tr("Remove from Toolbar"));
    m_removeBtn->setFixedSize(SIDE_BUTTON_SIZE, SIDE_BUTTON_SIZE);
    btnLayout->addWidget(m_removeBtn);

    btnLayout->addSpacing(SIDE_BUTTONS_GAP);

    m_separatorBtn = new QPushButton(tr("---"), group);
    m_separatorBtn->setToolTip(tr("Add Separator"));
    m_separatorBtn->setFixedSize(SIDE_BUTTON_SIZE, SIDE_BUTTON_SIZE);
    btnLayout->addWidget(m_separatorBtn);

    btnLayout->addStretch();

    contentLayout->addLayout(btnLayout);
    groupLayout->addLayout(contentLayout, 1);

    layout->addWidget(group);
    return panel;
}

void ToolbarManagerDialog::createConnections() {
    // Toolbar list selection
    connect(m_toolbarList, &QListWidget::currentItemChanged,
            this, &ToolbarManagerDialog::onToolbarSelected);

    // Available commands
    connect(m_availableCommands, &QTreeWidget::itemDoubleClicked,
            this, &ToolbarManagerDialog::onCommandDoubleClicked);
    connect(m_availableCommands, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem*, QTreeWidgetItem*) { updateButtonStates(); });
    connect(m_addCommandBtn, &QPushButton::clicked,
            this, &ToolbarManagerDialog::onAddCommand);

    // Current toolbar
    connect(m_currentToolbar, &QListWidget::itemSelectionChanged,
            this, &ToolbarManagerDialog::onCurrentToolbarSelectionChanged);

    // Command buttons
    connect(m_moveUpBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onMoveUp);
    connect(m_moveDownBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onMoveDown);
    connect(m_removeBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onRemoveCommand);
    connect(m_separatorBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onAddSeparator);

    // Filtering
    connect(m_categoryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ToolbarManagerDialog::onCategoryChanged);
    connect(m_searchFilter, &QLineEdit::textChanged,
            this, &ToolbarManagerDialog::onSearchTextChanged);

    // Toolbar management
    connect(m_newToolbarBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onNewToolbar);
    connect(m_deleteToolbarBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onDeleteToolbar);
    connect(m_renameToolbarBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onRenameToolbar);

    // Dialog buttons
    connect(m_resetBtn, &QPushButton::clicked, this, &ToolbarManagerDialog::onReset);
    connect(this, &KalahariDialog::applyClicked, this, &ToolbarManagerDialog::onApply);

    // OpenSpec #00032: Auto-refresh button icons when theme changes
    connect(&kalahari::core::ArtProvider::getInstance(),
            &kalahari::core::ArtProvider::resourcesChanged,
            this, &ToolbarManagerDialog::refreshButtonIcons);
}

// ============================================================================
// Data Loading
// ============================================================================

void ToolbarManagerDialog::loadToolbarConfigs() {
    m_pendingChanges.clear();
    m_originalConfigs.clear();
    m_toolbarNames.clear();

    if (m_toolbarManager == nullptr) {
        return;
    }

    // Load all toolbars from ToolbarManager
    const QStringList toolbarIds = m_toolbarManager->getToolbarIds();

    for (const QString& id : toolbarIds) {
        const QStringList commands = m_toolbarManager->getToolbarCommands(id);
        const QString name = m_toolbarManager->getToolbarName(id);

        m_originalConfigs[id] = commands;
        m_pendingChanges[id] = commands;
        m_toolbarNames[id] = name;
    }
}

void ToolbarManagerDialog::saveToolbarConfigs() {
    if (m_toolbarManager == nullptr) {
        setModified(false);
        return;
    }

    // Apply all pending changes to ToolbarManager
    for (auto it = m_pendingChanges.constBegin(); it != m_pendingChanges.constEnd(); ++it) {
        const QString& toolbarId = it.key();
        const QStringList& commands = it.value();

        // Check if this toolbar still exists or was deleted
        if (!m_toolbarNames.contains(toolbarId)) {
            continue;
        }

        // Check if configuration changed from original
        if (m_originalConfigs.contains(toolbarId) && m_originalConfigs[toolbarId] == commands) {
            // No change for this toolbar
            continue;
        }

        // Apply changes via ToolbarManager API
        // setToolbarCommands will rebuild and save automatically
        m_toolbarManager->setToolbarCommands(toolbarId, commands);
    }

    // Handle user toolbar renames
    for (auto it = m_toolbarNames.constBegin(); it != m_toolbarNames.constEnd(); ++it) {
        if (ToolbarManager::isUserToolbar(it.key())) {
            const QString currentName = m_toolbarManager->getToolbarName(it.key());
            if (currentName != it.value()) {
                m_toolbarManager->renameUserToolbar(it.key(), it.value());
            }
        }
    }

    // Save configurations to settings
    m_toolbarManager->saveConfigurations();

    setModified(false);
}

void ToolbarManagerDialog::populateToolbarList() {
    m_toolbarList->clear();

    // Built-in toolbars section header
    QListWidgetItem* builtInHeader = new QListWidgetItem(tr("Built-in Toolbars"));
    builtInHeader->setFlags(Qt::NoItemFlags);
    QFont headerFont = builtInHeader->font();
    headerFont.setBold(true);
    builtInHeader->setFont(headerFont);
    builtInHeader->setBackground(palette().alternateBase());
    m_toolbarList->addItem(builtInHeader);

    // Add built-in toolbars
    for (const QString& id : m_builtInToolbarIds) {
        if (m_toolbarNames.contains(id)) {
            QListWidgetItem* item = new QListWidgetItem(m_toolbarNames[id]);
            item->setData(Qt::UserRole, id);
            m_toolbarList->addItem(item);
        }
    }

    // User toolbars section header
    QListWidgetItem* userHeader = new QListWidgetItem(tr("User Toolbars"));
    userHeader->setFlags(Qt::NoItemFlags);
    userHeader->setFont(headerFont);
    userHeader->setBackground(palette().alternateBase());
    m_toolbarList->addItem(userHeader);

    // Add user toolbars (those starting with user_ prefix)
    for (auto it = m_toolbarNames.constBegin(); it != m_toolbarNames.constEnd(); ++it) {
        if (ToolbarManager::isUserToolbar(it.key())) {
            QListWidgetItem* item = new QListWidgetItem(QString::fromUtf8("\u2605 ") + it.value());
            item->setData(Qt::UserRole, it.key());
            m_toolbarList->addItem(item);
        }
    }

    // Plugin toolbars section header
    QListWidgetItem* pluginHeader = new QListWidgetItem(tr("Plugin Toolbars"));
    pluginHeader->setFlags(Qt::NoItemFlags);
    pluginHeader->setFont(headerFont);
    pluginHeader->setBackground(palette().alternateBase());
    m_toolbarList->addItem(pluginHeader);

    // Add plugin toolbars (those starting with plugin_ prefix)
    for (auto it = m_toolbarNames.constBegin(); it != m_toolbarNames.constEnd(); ++it) {
        if (isPluginToolbar(it.key())) {
            QListWidgetItem* item = new QListWidgetItem(QString::fromUtf8("\U0001F50C ") + it.value());
            item->setData(Qt::UserRole, it.key());
            m_toolbarList->addItem(item);
        }
    }
}

void ToolbarManagerDialog::populateAvailableCommands() {
    m_availableCommands->clear();

    auto& registry = m_toolbarManager->commands();

    // Populate category combo if not done yet
    if (m_categoryCombo->count() <= 1) {
        auto categories = registry.getCategories();
        for (const auto& category : categories) {
            m_categoryCombo->addItem(QString::fromStdString(category),
                                      QString::fromStdString(category));
        }
    }

    // Get all commands for structure (category grouping)
    auto commands = registry.getAllCommands();

    // Group by category
    QMap<QString, QTreeWidgetItem*> categoryItems;

    for (const auto& cmd : commands) {
        const QString category = QString::fromStdString(cmd.category);
        const QString cmdId = QString::fromStdString(cmd.id);
        const QString label = QString::fromStdString(cmd.label);
        // As the menus write the keys
        const QString shortcut = cmd.shortcut.isEmpty()
            ? QString()
            : cmd.shortcut.toQKeySequence().toString(QKeySequence::NativeText);

        // Create category item if needed
        if (!categoryItems.contains(category)) {
            QTreeWidgetItem* catItem = new QTreeWidgetItem(m_availableCommands);
            catItem->setText(0, category);
            catItem->setFlags(catItem->flags() & ~Qt::ItemIsSelectable);
            QFont catFont = catItem->font(0);
            catFont.setBold(true);
            catItem->setFont(0, catFont);
            catItem->setExpanded(true);
            categoryItems[category] = catItem;
        }

        // Add command item
        QTreeWidgetItem* cmdItem = new QTreeWidgetItem(categoryItems[category]);
        cmdItem->setText(0, label);
        cmdItem->setToolTip(0, label);
        cmdItem->setText(1, shortcut);
        cmdItem->setData(0, Qt::UserRole, cmdId);

        // Get icon from shared QAction (OpenSpec #00040 - Phase 3)
        // QAction icons auto-refresh on theme change via ArtProvider
        QAction* action = registry.getAction(cmdId);
        if (action != nullptr && !action->icon().isNull()) {
            cmdItem->setIcon(0, action->icon());
        }
    }

    m_availableCommands->expandAll();
    filterAvailableCommands();
}

void ToolbarManagerDialog::populateCurrentToolbar(const QString& toolbarId) {
    m_currentToolbar->clear();

    if (toolbarId.isEmpty() || !m_pendingChanges.contains(toolbarId)) {
        return;
    }

    const QStringList& commands = m_pendingChanges[toolbarId];
    auto& art = kalahari::core::ArtProvider::getInstance();

    for (const QString& cmdId : commands) {
        QListWidgetItem* item = new QListWidgetItem();

        if (cmdId == QLatin1String(ToolbarManager::SEPARATOR_ID)) {
            item->setText(tr("--- Separator ---"));
            item->setData(Qt::UserRole, QString::fromLatin1(ToolbarManager::SEPARATOR_ID));
            item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        } else if (cmdId == QLatin1String(ToolbarManager::WIDGET_FONT_COMBO_ID)) {
            item->setText(tr("Font Family (dropdown)"));
            item->setData(Qt::UserRole, cmdId);
            // Special widgets - use ArtProvider directly (no Command exists)
            item->setIcon(art.getIcon("format.font", kalahari::core::IconContext::Menu));
        } else if (cmdId == QLatin1String(ToolbarManager::WIDGET_FONT_SIZE_ID)) {
            item->setText(tr("Font Size (spinner)"));
            item->setData(Qt::UserRole, cmdId);
            // Special widgets - use ArtProvider directly (no Command exists)
            item->setIcon(art.getIcon("format.font", kalahari::core::IconContext::Menu));
        } else {
            showCommand(item, cmdId);
        }

        m_currentToolbar->addItem(item);
    }
}

void ToolbarManagerDialog::showCommand(QListWidgetItem* item, const QString& cmdId) const {
    // Get shared QAction from CommandRegistry (OpenSpec #00040 - Phase 3)
    const QAction* action = m_toolbarManager->commands().getAction(cmdId);
    if (action != nullptr) {
        item->setText(kalahari::gui::withoutAccessKey(action->text()));
        item->setData(Qt::UserRole, cmdId);

        if (!action->icon().isNull()) {
            item->setIcon(action->icon());
        }
    } else {
        // Command not found - show ID
        item->setText(cmdId + tr(" (not found)"));
        item->setData(Qt::UserRole, cmdId);
        item->setForeground(palette().color(QPalette::Highlight));
    }
}

void ToolbarManagerDialog::filterAvailableCommands() {
    const QString categoryFilter = m_categoryCombo->currentData().toString();
    const QString searchText = m_searchFilter->text().toLower();

    // Iterate through all category items
    for (int i = 0; i < m_availableCommands->topLevelItemCount(); ++i) {
        QTreeWidgetItem* catItem = m_availableCommands->topLevelItem(i);
        const QString category = catItem->text(0);

        // Check category filter
        const bool categoryMatch = categoryFilter.isEmpty() || category == categoryFilter;

        int visibleChildren = 0;

        // Filter children
        for (int j = 0; j < catItem->childCount(); ++j) {
            QTreeWidgetItem* cmdItem = catItem->child(j);
            const QString label = cmdItem->text(0).toLower();
            const QString cmdId = cmdItem->data(0, Qt::UserRole).toString().toLower();

            const bool searchMatch = searchText.isEmpty() ||
                                     label.contains(searchText) ||
                                     cmdId.contains(searchText);

            const bool visible = categoryMatch && searchMatch;
            cmdItem->setHidden(!visible);

            if (visible) {
                visibleChildren++;
            }
        }

        // Hide category if no visible children
        catItem->setHidden(visibleChildren == 0);
    }
}

// ============================================================================
// Slots - Toolbar Selection
// ============================================================================

void ToolbarManagerDialog::onToolbarSelected(QListWidgetItem* current, QListWidgetItem* previous) {
    Q_UNUSED(previous)

    if (current == nullptr) {
        m_selectedToolbarId.clear();
        m_currentToolbar->clear();
        updateButtonStates();
        return;
    }

    const QString toolbarId = current->data(Qt::UserRole).toString();
    if (toolbarId.isEmpty()) {
        // Header item selected
        m_selectedToolbarId.clear();
        m_currentToolbar->clear();
        updateButtonStates();
        return;
    }

    m_selectedToolbarId = toolbarId;
    populateCurrentToolbar(toolbarId);
    updateButtonStates();
}

// ============================================================================
// Slots - Command Operations
// ============================================================================

void ToolbarManagerDialog::onCommandDoubleClicked(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column)

    if (item == nullptr || item->parent() == nullptr) {
        // Category item or no item - ignore
        return;
    }

    onAddCommand();
}

void ToolbarManagerDialog::onAddCommand() {
    if (m_selectedToolbarId.isEmpty()) {
        return;
    }

    QTreeWidgetItem* selectedItem = m_availableCommands->currentItem();
    if (selectedItem == nullptr || selectedItem->parent() == nullptr) {
        // No command selected or category selected
        return;
    }

    const QString cmdId = selectedItem->data(0, Qt::UserRole).toString();
    if (cmdId.isEmpty()) {
        return;
    }

    // Add to current toolbar
    m_pendingChanges[m_selectedToolbarId].append(cmdId);
    populateCurrentToolbar(m_selectedToolbarId);
    setModified(true);

    // Select the newly added item
    m_currentToolbar->setCurrentRow(m_currentToolbar->count() - 1);
}

void ToolbarManagerDialog::onRemoveCommand() {
    if (m_selectedToolbarId.isEmpty()) {
        return;
    }

    int currentRow = m_currentToolbar->currentRow();
    if (currentRow < 0) {
        return;
    }

    m_pendingChanges[m_selectedToolbarId].removeAt(currentRow);
    populateCurrentToolbar(m_selectedToolbarId);
    setModified(true);

    // Restore selection
    if (currentRow >= m_currentToolbar->count()) {
        currentRow = m_currentToolbar->count() - 1;
    }
    if (currentRow >= 0) {
        m_currentToolbar->setCurrentRow(currentRow);
    }
}

void ToolbarManagerDialog::onMoveUp() {
    if (m_selectedToolbarId.isEmpty()) {
        return;
    }

    const int currentRow = m_currentToolbar->currentRow();
    if (currentRow <= 0) {
        return;
    }

    QStringList& commands = m_pendingChanges[m_selectedToolbarId];
    commands.swapItemsAt(currentRow, currentRow - 1);
    populateCurrentToolbar(m_selectedToolbarId);
    setModified(true);

    m_currentToolbar->setCurrentRow(currentRow - 1);
}

void ToolbarManagerDialog::onMoveDown() {
    if (m_selectedToolbarId.isEmpty()) {
        return;
    }

    const int currentRow = m_currentToolbar->currentRow();
    if (currentRow < 0 || currentRow >= m_currentToolbar->count() - 1) {
        return;
    }

    QStringList& commands = m_pendingChanges[m_selectedToolbarId];
    commands.swapItemsAt(currentRow, currentRow + 1);
    populateCurrentToolbar(m_selectedToolbarId);
    setModified(true);

    m_currentToolbar->setCurrentRow(currentRow + 1);
}

void ToolbarManagerDialog::onAddSeparator() {
    if (m_selectedToolbarId.isEmpty()) {
        return;
    }

    int insertPos = m_currentToolbar->currentRow();
    if (insertPos < 0) {
        insertPos = m_pendingChanges[m_selectedToolbarId].count();
    } else {
        insertPos++; // Insert after current selection
    }

    m_pendingChanges[m_selectedToolbarId].insert(insertPos,
                                                QString::fromLatin1(ToolbarManager::SEPARATOR_ID));
    populateCurrentToolbar(m_selectedToolbarId);
    setModified(true);

    m_currentToolbar->setCurrentRow(insertPos);
}

// ============================================================================
// Slots - Filtering
// ============================================================================

void ToolbarManagerDialog::onCategoryChanged(int index) {
    Q_UNUSED(index)
    filterAvailableCommands();
}

void ToolbarManagerDialog::onSearchTextChanged(const QString& text) {
    Q_UNUSED(text)
    filterAvailableCommands();
}

// ============================================================================
// Slots - Toolbar Management
// ============================================================================

void ToolbarManagerDialog::onNewToolbar() {
    if (m_toolbarManager == nullptr) {
        return;
    }

    const std::optional<QString> name = TextInputDialog::getText(this,
        tr("New Toolbar"), tr("Toolbar name"), QString(), tr("&Create"));
    if (!name) {
        return;
    }

    // Create toolbar via ToolbarManager (it will generate unique ID)
    const QString toolbarId = m_toolbarManager->createUserToolbar(*name);

    // Update local state
    m_pendingChanges[toolbarId] = QStringList();
    m_toolbarNames[toolbarId] = *name;
    m_originalConfigs[toolbarId] = QStringList();

    populateToolbarList();
    setModified(true);

    // Select the new toolbar
    for (int i = 0; i < m_toolbarList->count(); ++i) {
        QListWidgetItem* item = m_toolbarList->item(i);
        if (item->data(Qt::UserRole).toString() == toolbarId) {
            m_toolbarList->setCurrentItem(item);
            break;
        }
    }
}

void ToolbarManagerDialog::onDeleteToolbar() {
    if (m_selectedToolbarId.isEmpty() || !ToolbarManager::isUserToolbar(m_selectedToolbarId)) {
        return;
    }

    if (m_toolbarManager == nullptr) {
        return;
    }

    const bool remove = MessageDialog::confirm(this,
        tr("Delete Toolbar"),
        tr("Do you want to delete the toolbar \"%1\"?")
            .arg(m_toolbarNames[m_selectedToolbarId]),
        tr("&Delete"), MessageDialog::Kind::Warning, MessageDialog::DefaultButton::Cancel);

    if (!remove) {
        return;
    }

    // Delete via ToolbarManager
    m_toolbarManager->deleteUserToolbar(m_selectedToolbarId);

    // Update local state
    m_pendingChanges.remove(m_selectedToolbarId);
    m_toolbarNames.remove(m_selectedToolbarId);
    m_originalConfigs.remove(m_selectedToolbarId);

    m_selectedToolbarId.clear();
    populateToolbarList();
    setModified(true);

    if (m_toolbarList->count() > 1) {
        m_toolbarList->setCurrentRow(1); // Select first actual toolbar
    }
}

void ToolbarManagerDialog::onRenameToolbar() {
    if (m_selectedToolbarId.isEmpty() || !ToolbarManager::isUserToolbar(m_selectedToolbarId)) {
        return;
    }

    const std::optional<QString> name = TextInputDialog::getText(this,
        tr("Rename Toolbar"), tr("New name"), m_toolbarNames[m_selectedToolbarId], tr("&Rename"));
    if (!name) {
        return;
    }

    // Rebuilding the list clears the selection and m_selectedToolbarId with it
    const QString toolbarId = m_selectedToolbarId;
    m_toolbarNames[toolbarId] = *name;
    populateToolbarList();
    setModified(true);

    // Re-select the renamed toolbar
    for (int i = 0; i < m_toolbarList->count(); ++i) {
        QListWidgetItem* item = m_toolbarList->item(i);
        if (item->data(Qt::UserRole).toString() == toolbarId) {
            m_toolbarList->setCurrentItem(item);
            break;
        }
    }
}

// ============================================================================
// Slots - Dialog Actions
// ============================================================================

void ToolbarManagerDialog::onApply() {
    saveToolbarConfigs();
}

void ToolbarManagerDialog::onReset() {
    if (m_toolbarManager == nullptr) {
        return;
    }

    const bool reset = MessageDialog::confirm(this,
        tr("Reset Toolbars"),
        tr("Do you want to reset all toolbars to their default configurations?\n\n"
           "This will remove all user-defined toolbars and restore built-in toolbars to defaults."),
        tr("&Reset"), MessageDialog::Kind::Warning, MessageDialog::DefaultButton::Cancel);

    if (!reset) {
        return;
    }

    // Reset via ToolbarManager
    m_toolbarManager->resetToDefaults();

    // Reload from ToolbarManager
    loadToolbarConfigs();
    populateToolbarList();

    if (m_toolbarList->count() > 1) {
        m_toolbarList->setCurrentRow(1);
    }

    setModified(false);
}

void ToolbarManagerDialog::accept() {
    if (m_modified) {
        saveToolbarConfigs();
    }
    KalahariDialog::accept();
}

void ToolbarManagerDialog::onCurrentToolbarSelectionChanged() {
    updateButtonStates();
}

// ============================================================================
// State Updates
// ============================================================================

void ToolbarManagerDialog::updateButtonStates() {
    const bool hasToolbar = !m_selectedToolbarId.isEmpty();
    const bool isUser = hasToolbar && ToolbarManager::isUserToolbar(m_selectedToolbarId);
    const bool hasSelection = m_currentToolbar->currentRow() >= 0;
    const int currentRow = m_currentToolbar->currentRow();
    const int itemCount = m_currentToolbar->count();

    // Toolbar management buttons
    m_deleteToolbarBtn->setEnabled(isUser);
    m_renameToolbarBtn->setEnabled(isUser);

    // Command buttons
    m_addCommandBtn->setEnabled(hasToolbar && m_availableCommands->currentItem() != nullptr &&
                                 m_availableCommands->currentItem()->parent() != nullptr);
    m_removeBtn->setEnabled(hasToolbar && hasSelection);
    m_moveUpBtn->setEnabled(hasToolbar && hasSelection && currentRow > 0);
    m_moveDownBtn->setEnabled(hasToolbar && hasSelection && currentRow < itemCount - 1);
    m_separatorBtn->setEnabled(hasToolbar);

    // Apply button
    applyButton()->setEnabled(m_modified);
}

// ============================================================================
// Helper Methods
// ============================================================================

QString ToolbarManagerDialog::sanitizeToolbarName(const QString& name) const {
    QString sanitized = name.toLower().trimmed();
    sanitized.replace(QRegularExpression("[^a-z0-9_]"), "_");
    sanitized.replace(QRegularExpression("_+"), "_");
    return sanitized;
}

bool ToolbarManagerDialog::isBuiltInToolbar(const QString& toolbarId) const {
    return m_builtInToolbarIds.contains(toolbarId);
}

bool ToolbarManagerDialog::isPluginToolbar(const QString& toolbarId) const {
    return toolbarId.startsWith(ToolbarConstants::PLUGIN_TOOLBAR_PREFIX);
}

void ToolbarManagerDialog::setModified(bool modified) {
    m_modified = modified;

    // Update window title to show modified state; the heading keeps the name
    QString title = tr("Customize Toolbars");
    if (m_modified) {
        title += " *";
    }
    setWindowTitle(title);

    updateButtonStates();
}

// ============================================================================
// Theme Refresh (OpenSpec #00032)
// ============================================================================

void ToolbarManagerDialog::refreshButtonIcons() {
    auto& art = kalahari::core::ArtProvider::getInstance();

    // Refresh control button icons
    m_moveUpBtn->setIcon(art.getIcon("navigation.up", kalahari::core::IconContext::Button));
    m_moveDownBtn->setIcon(art.getIcon("navigation.down", kalahari::core::IconContext::Button));
    m_removeBtn->setIcon(art.getIcon("action.delete", kalahari::core::IconContext::Button));
}

}  // namespace kalahari::gui::dialogs
