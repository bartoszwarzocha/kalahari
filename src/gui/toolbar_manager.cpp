// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager.cpp
/// @brief Implementation of ToolbarManager
///
/// OpenSpec #00026: Refactored to use ArtProvider::createAction() for
/// self-updating icons. Removed refreshIcons() method entirely.
///
/// OpenSpec #00040 Phase 3: Migrated addToolbarItem() to use CommandRegistry::getAction()
/// instead of creating new QAction instances. CommandRegistry now owns all command actions.

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/toolbar_manager_dialog.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QApplication>
#include <QFontComboBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenuBar>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <vector>

namespace kalahari::gui {

namespace {

/// A command added to a built-in toolbar after a version that the writer could customize
struct AddedCommand {
    const char* toolbar;  ///< Id of the toolbar
    const char* command;  ///< Id of the command
    int version;          ///< Version of ADDED_COMMANDS that adds it
};

/// The commands added to the built-in toolbars. A toolbar that the writer customized before
/// gets each of them once, where the default toolbar has it; a writer who removes one keeps it
/// removed. Version history of the changes (with MOVED_COMMANDS):
///   1: Open File and Save All on the File toolbar; Open File, Save As and Close Book on
///      Quick Actions
///   2: New File, Open File, New Book and Open Book in a new order, on both toolbars
///   3: Show Formatting Marks on the Views toolbar
///   4: Paragraph and Styles on the Panels toolbar
///   5: Save Version and Version History on Quick Actions (shown there when the buttons of the
///      versions are not on Versions and Backups)
///   6: Line Numbers and Paragraph Numbers on the Views toolbar
///   7: Statistics on the Panels toolbar
///   8: Repetitions in Text on the Views toolbar
///   9: Special Character on the Insert toolbar
///  10: Footnotes on the Panels toolbar; every command of the Insert menu on the Insert toolbar
///  11: Plot Board on the Book toolbar
///  12: Images and Tables on the Panels toolbar, after Footnotes
///  13: Writing Schedule on the Writing Statistics toolbar
constexpr std::array<AddedCommand, 39> ADDED_COMMANDS{{
    {"file", "file.open.file", 1},
    {"file", "file.saveAll", 1},
    {"quickActions", "file.open.file", 1},
    {"quickActions", "file.saveAs", 1},
    {"quickActions", "file.close", 1},
    {"views", "view.showFormattingMarks", 3},
    {"view", "view.paragraph", 4},
    {"quickActions", "file.saveVersion", 5},
    {"quickActions", "file.versionHistory", 5},
    {"views", "view.marginNumbers.lines", 6},
    {"views", "view.marginNumbers.paragraphs", 6},
    {"view", "view.statistics", 7},
    {"views", "view.repetitionMarks", 8},
    {"insert", "insert.specialChar", 9},
    {.toolbar="view", .command="view.footnotes", .version=10},
    {.toolbar="insert", .command="insert.caption", .version=10},
    {.toolbar="insert", .command="insert.crossReference", .version=10},
    {.toolbar="insert", .command="insert.figureList", .version=10},
    {.toolbar="insert", .command="insert.endnote", .version=10},
    {.toolbar="insert", .command="insert.annotation", .version=10},
    {.toolbar="insert", .command="insert.comment", .version=10},
    {.toolbar="insert", .command="insert.todo", .version=10},
    {.toolbar="insert", .command="insert.note", .version=10},
    {.toolbar="insert", .command="insert.quickCharacter", .version=10},
    {.toolbar="insert", .command="insert.noBreakSpace", .version=10},
    {.toolbar="insert", .command="insert.nonBreakingHyphen", .version=10},
    {.toolbar="insert", .command="insert.optionalHyphen", .version=10},
    {.toolbar="insert", .command="insert.enDash", .version=10},
    {.toolbar="insert", .command="insert.emDash", .version=10},
    {.toolbar="insert", .command="insert.quickInsert", .version=10},
    {.toolbar="insert", .command="insert.clipping", .version=10},
    {.toolbar="insert", .command="insert.dateTime", .version=10},
    {.toolbar="insert", .command="insert.field", .version=10},
    {.toolbar="insert", .command="insert.horizontalLine", .version=10},
    {.toolbar="insert", .command="insert.sceneBreak", .version=10},
    {.toolbar="insert", .command="insert.pageBreak", .version=10},
    {.toolbar="book", .command="view.plotBoard", .version=11},
    {.toolbar="view", .command="view.figures", .version=12},
    {.toolbar="stats", .command="tools.writingSchedule", .version=13},
}};

/// Commands of a built-in toolbar in a new order
struct MovedCommands {
    const char* toolbar;                  ///< Id of the toolbar
    std::array<const char*, 4> commands;  ///< The commands, in their new order
    int version;                          ///< Version of the changes that orders them so
};

/// The commands moved on the built-in toolbars. A toolbar that the writer customized before
/// gets those of them that it has in their new order, once, in the places they have on it; a
/// writer who orders them again keeps that order.
constexpr std::array<MovedCommands, 2> MOVED_COMMANDS{{
    // The files first, then the books, as in the File menu
    {"file", {"file.new", "file.open.file", "file.new.project", "file.open"}, 2},
    {"quickActions", {"file.new", "file.open.file", "file.new.project", "file.open"}, 2},
}};

/// The version of the changes of ADDED_COMMANDS and MOVED_COMMANDS: of the last one
constexpr int CHANGED_COMMANDS_VERSION = 13;

/// The setting with the version of the changes that the saved toolbars have
constexpr const char* CHANGED_COMMANDS_SETTING = "toolbars.addedCommands";

/// The buttons of the toolbar Versions and Backups, which Quick Actions has too and shows only
/// while that toolbar does not (ToolbarManager::VERSION_BUTTONS_KEY)
constexpr std::array<const char*, 3> VERSIONS_TOOLBAR_COMMANDS{
    "file.saveVersion", "file.versionHistory", "tools.backupNow"};

/// The prefix of the setting with whether a toolbar was shown when the window closed
constexpr const char* VISIBLE_SETTING_PREFIX = "toolbars.visible.";

/// The toolbar of the statistics of writing
constexpr const char* STATS_TOOLBAR_ID = "stats";

/// The setting with whether the saved layout has the Panels toolbar put by the right edge
/// (ToolbarManager::placePanelsToolbar())
constexpr const char* PANELS_PLACED_SETTING = "toolbars.panelsByRightEdge";

}  // namespace

// OpenSpec #00037: Toolbar config version for reset detection
// Increment this when changing default toolbar visibility or layout
// Version history:
//   1: Initial version (all toolbars visible by default)
//   2: OpenSpec #00037 - File, Edit, Quick Actions, Help visible; others hidden
//   3: Fix toolbar visibility reset - force re-apply of default visibility
//   4: Final toolbar fix - quickActions/edit/format/help visible, no addToolBarBreak
//   5: Final layout - Row 1: Quick Actions, Edit, Format, Insert; Row 2: Book, Styles, Tools, Help; Hidden: File, View
// A toolbar added later (Views, Versions and Backups) needs no new version:
// QMainWindow::restoreState() leaves a toolbar the saved state does not know in its area, at
// the end of the last row (placeVersionsToolbar() moves one where it belongs), whereas a new
// version would also discard the saved places of the panels.
static constexpr int TOOLBAR_CONFIG_VERSION = 5;

namespace {

/// A built-in toolbar's name in the menus, with its access key ("&Edit Toolbar")
QString menuTextOf(const ToolbarManager::ToolbarConfig& config) {
    return QObject::tr(config.label.c_str());
}

}  // namespace

ToolbarManager::ToolbarManager(CommandRegistry& commands, QMainWindow* mainWindow)
    : m_mainWindow(mainWindow)
    , m_commands(commands)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Constructor called");

    initializeConfigs();

    // OpenSpec #00031: Initialize default configs for reset functionality
    for (const auto& [id, config] : m_configs) {
        QStringList toolbarCommands;
        for (const auto& cmdId : config.commandIds) {
            toolbarCommands << QString::fromStdString(cmdId);
        }
        m_defaultConfigs[QString::fromStdString(id)] = toolbarCommands;
        m_toolbarCommands[QString::fromStdString(id)] = toolbarCommands;
    }

    // Load user configurations (may override defaults)
    loadConfigurations();

    // The Log button comes and goes with its setting (Settings > Advanced > Log), the buttons
    // of the versions with theirs (Settings > Editor > Versions); the listener runs on the
    // thread that changes the setting, the toolbars change on the window's
    m_settingsListener =
        core::SettingsManager::getInstance().subscribe([this](const std::string& key) {
            if (key == LOG_BUTTON_KEY) {
                QTimer::singleShot(0, &m_connectionContext, [this]() {
                    if (m_toolbars.count("view") != 0) {
                        rebuildToolbar(QStringLiteral("view"));
                    }
                });
            } else if (key == VERSION_BUTTONS_KEY) {
                QTimer::singleShot(0, &m_connectionContext,
                                   [this]() { applyVersionButtons(true); });
            }
        });

    logger.debug("ToolbarManager: Initialized with {} toolbar configs", m_configs.size());
}

ToolbarManager::~ToolbarManager() {
    core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
}

bool ToolbarManager::showsCommand(const QString& toolbarId, const QString& cmdId) {
    if (toolbarId == QLatin1String("view") && cmdId == QLatin1String("view.log")) {
        return core::SettingsManager::getInstance().get<bool>(LOG_BUTTON_KEY, false);
    }
    if (toolbarId == QLatin1String("quickActions") &&
        std::any_of(VERSIONS_TOOLBAR_COMMANDS.begin(), VERSIONS_TOOLBAR_COMMANDS.end(),
                    [&cmdId](const char* command) { return cmdId == QLatin1String(command); })) {
        return !versionsToolbarInUse();
    }
    return true;
}

QStringList ToolbarManager::shownItems(const QString& toolbarId, const QStringList& commands) {
    QStringList shown;
    for (const QString& cmdId : commands) {
        if (!showsCommand(toolbarId, cmdId)) {
            continue;
        }
        // A separator divides two groups: none at the start or after another one
        if (cmdId == QLatin1String(SEPARATOR_ID) &&
            (shown.isEmpty() || shown.constLast() == QLatin1String(SEPARATOR_ID))) {
            continue;
        }
        shown.append(cmdId);
    }
    if (!shown.isEmpty() && shown.constLast() == QLatin1String(SEPARATOR_ID)) {
        shown.removeLast();
    }
    return shown;
}

bool ToolbarManager::versionsToolbarInUse() {
    return core::SettingsManager::getInstance().get<std::string>(
               VERSION_BUTTONS_KEY, VERSION_BUTTONS_OWN_TOOLBAR) !=
           VERSION_BUTTONS_QUICK_ACTIONS;
}

void ToolbarManager::initializeConfigs() {
    // File Toolbar
    m_configs["file"] = {
        "file",
        QT_TRANSLATE_NOOP("QObject", "&File Toolbar"),
        Qt::TopToolBarArea,
        false,  // hidden by default (accessible via Quick Actions)
        {"file.new", "file.open.file", "file.new.project", "file.open", "file.save",
         "file.saveAs", "file.saveAll", "file.close"}
    };

    // Edit Toolbar
    m_configs["edit"] = {
        "edit",
        QT_TRANSLATE_NOOP("QObject", "&Edit Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 1)
        {"edit.undo", "edit.redo", SEPARATOR_ID,
         "edit.cut", "edit.copy", "edit.paste", "edit.selectAll"}
    };

    // Book Toolbar
    m_configs["book"] = {
        "book",
        QT_TRANSLATE_NOOP("QObject", "&Book Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"book.newChapter", "book.newCharacter", "book.newLocation", "view.plotBoard",
         "book.properties"}
    };

    // Panels Toolbar (panel toggles): standing by the right edge of the window, next to the
    // panels on the right
    m_configs["view"] = {
        "view",
        QT_TRANSLATE_NOOP("QObject", "&Panels Toolbar"),
        Qt::RightToolBarArea,
        true,  // visible by default
        {"view.dashboard", SEPARATOR_ID, "view.navigator", "view.properties", "view.paragraph",
         "view.search", "view.assistant", "view.annotations", "view.footnotes", "view.figures",
         "view.statistics", "view.log"}
    };

    // Tools Toolbar: the switches of the text as you type together, as in the Tools menu
    m_configs["tools"] = {
        "tools",
        QT_TRANSLATE_NOOP("QObject", "&Tools Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"tools.spellcheck", "tools.grammar", "tools.autocorrect", "tools.stats.wordCount"}
    };

    // Views Toolbar: the view modes, the switches on top of them (and the paper, the text
    // frame border, the formatting marks, the pilcrow button of other editors, and the
    // numbers on the margin) and the zoom, as in the View menu
    m_configs["views"] = {
        "views",
        QT_TRANSLATE_NOOP("QObject", "&Views Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"view.mode.continuous", "view.mode.page", SEPARATOR_ID,
         "view.mode.distraction-free", "view.focus", "view.typewriter", "view.darkPaper",
         "view.textFrameBorder", "view.showFormattingMarks", "view.repetitionMarks",
         "view.marginNumbers.lines", "view.marginNumbers.paragraphs", SEPARATOR_ID,
         "view.zoomOut", "view.zoomIn", "view.resetZoom", "view.zoomPageWidth", "view.zoomWholePage"}
    };

    // Writing Statistics Toolbar: the statistics of writing in one place - the statistics bar, the
    // Statistics panel (also on the Panels toolbar, with the other panels), the tabs of the
    // goals, of the schedule and of the challenges and badges, a new challenge, and the settings
    // of the statistics
    m_configs[STATS_TOOLBAR_ID] = {
        STATS_TOOLBAR_ID,
        QT_TRANSLATE_NOOP("QObject", "&Writing Statistics Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"view.showStatsBar", "view.statistics", SEPARATOR_ID, "tools.writingGoals",
         "tools.writingSchedule", "tools.challenges", "tools.addChallenge", SEPARATOR_ID,
         "tools.statsSettings"}
    };

    // Format Toolbar (text formatting - essential for writer's IDE)
    // Special widget IDs: WIDGET_FONT_COMBO_ID, WIDGET_FONT_SIZE_ID
    m_configs["format"] = {
        "format",
        QT_TRANSLATE_NOOP("QObject", "F&ormat Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 1)
        {WIDGET_FONT_COMBO_ID, WIDGET_FONT_SIZE_ID, SEPARATOR_ID,
         "format.bold", "format.italic", "format.underline", "format.strikethrough", SEPARATOR_ID,
         "format.alignLeft", "format.alignCenter", "format.alignRight", "format.justify", SEPARATOR_ID,
         "format.bullets", "format.numbering", SEPARATOR_ID,
         "format.clearFormatting"}
    };

    // Insert Toolbar: every command of the Insert menu, in groups as the menu has them - the
    // elements, the captions and the cross-references, the notes, the annotations, the
    // characters and quick insert, the date and the fields, the breaks (the buttons that do not
    // fit are under the arrow at its end)
    m_configs["insert"] = {
        "insert",
        QT_TRANSLATE_NOOP("QObject", "&Insert Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 1)
        {"insert.image", "insert.table", "insert.link", SEPARATOR_ID,
         "insert.caption", "insert.crossReference", "insert.figureList", SEPARATOR_ID,
         "insert.footnote", "insert.endnote", SEPARATOR_ID,
         "insert.annotation", "insert.comment", "insert.todo", "insert.note", SEPARATOR_ID,
         "insert.specialChar", "insert.quickCharacter", "insert.noBreakSpace",
         "insert.nonBreakingHyphen", "insert.optionalHyphen", "insert.enDash", "insert.emDash",
         "insert.quickInsert", "insert.clipping", SEPARATOR_ID,
         "insert.dateTime", "insert.field", SEPARATOR_ID,
         "insert.horizontalLine", "insert.sceneBreak", "insert.pageBreak"}
    };

    // Styles Toolbar (quick paragraph styles)
    m_configs["styles"] = {
        "styles",
        QT_TRANSLATE_NOOP("QObject", "&Styles Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"format.style.heading1", "format.style.heading2", "format.style.heading3",
         "format.style.body", "format.style.quote", "format.style.code"}
    };

    // Quick Actions Toolbar (OpenSpec #00037 - Phase C)
    // Consolidated toolbar with most frequently used actions for rapid access: every command
    // of the File toolbar, in its order, as text editors have them. Backup Now, Save Version
    // and Version History show here only while Versions and Backups does not have them
    // (VERSION_BUTTONS_KEY)
    // Note: Undo/Redo are in Edit toolbar, not duplicated here
    m_configs["quickActions"] = {
        "quickActions",
        QT_TRANSLATE_NOOP("QObject", "&Quick Actions"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 1)
        {"file.new", "file.open.file", "file.new.project", "file.open", "file.save",
         "file.saveAs", "file.saveAll", "file.close",
         SEPARATOR_ID,
         "edit.find", SEPARATOR_ID,
         "tools.backupNow", "file.saveVersion", "file.versionHistory", SEPARATOR_ID,
         "edit.settings", "tools.toolbarManager"}
    };

    // Versions and Backups Toolbar: the versions of the texts, and the backups of the book,
    // right after Quick Actions; the writer can move it or hide it, or have its buttons on
    // Quick Actions instead (VERSION_BUTTONS_KEY)
    m_configs[VERSIONS_TOOLBAR_ID] = {
        VERSIONS_TOOLBAR_ID,
        QT_TRANSLATE_NOOP("QObject", "Versions &and Backups Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 1)
        {VERSIONS_TOOLBAR_COMMANDS[0], VERSIONS_TOOLBAR_COMMANDS[1], SEPARATOR_ID,
         VERSIONS_TOOLBAR_COMMANDS[2]}
    };

    // Help Toolbar (OpenSpec #00037 - Phase D)
    // Quick access to help resources, keyboard shortcuts, updates, and about info
    m_configs["help"] = {
        "help",
        QT_TRANSLATE_NOOP("QObject", "&Help Toolbar"),
        Qt::TopToolBarArea,
        true,  // visible by default (Row 2)
        {"help.manual", "help.shortcuts", "help.checkUpdates", "help.about"}
    };
}

void ToolbarManager::createToolbars(CommandRegistry& registry) {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Creating toolbars from configurations");

    // OpenSpec #00037 Phase E: Multi-row toolbar layout
    // Row 1: Quick Actions, Versions and Backups, Edit, Format, Insert (visible by default)
    // Row 2: Book, Styles, Views, Tools, Statistics, Help (visible by default)
    // Hidden: File, Panels

    // Row 1 toolbars: Quick Actions, Versions and Backups, Edit, Format, Insert
    std::vector<std::string> row1 = {"quickActions", VERSIONS_TOOLBAR_ID, "edit", "format",
                                     "insert"};
    for (const std::string& id : row1) {
        auto it = m_configs.find(id);
        if (it != m_configs.end()) {
            QToolBar* toolbar = createToolbar(it->second, registry);
            m_toolbars[id] = toolbar;
            logger.debug("ToolbarManager: Created toolbar '{}' (Row 1)", id);
        }
    }

    // Add toolbar break between rows
    m_mainWindow->addToolBarBreak(Qt::TopToolBarArea);

    // Row 2 toolbars: Book, Styles, Views, Tools, Statistics, Help
    std::vector<std::string> row2 = {"book", "styles", "views", "tools", "stats", "help"};
    for (const std::string& id : row2) {
        auto it = m_configs.find(id);
        if (it != m_configs.end()) {
            QToolBar* toolbar = createToolbar(it->second, registry);
            m_toolbars[id] = toolbar;
            logger.debug("ToolbarManager: Created toolbar '{}' (Row 2)", id);
        }
    }

    // File (hidden) and Panels (by the right edge)
    std::vector<std::string> apart = {"file", "view"};
    for (const std::string& id : apart) {
        auto it = m_configs.find(id);
        if (it != m_configs.end()) {
            QToolBar* toolbar = createToolbar(it->second, registry);
            m_toolbars[id] = toolbar;
            logger.debug("ToolbarManager: Created toolbar '{}' (apart)", id);
        }
    }

    // OpenSpec #00039: Create user toolbars from loaded configurations
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        const QString& toolbarId = it.key();
        const QString& displayName = it.value();

        QToolBar* toolbar = new QToolBar(displayName, m_mainWindow);
        toolbar->setObjectName(toolbarId);
        setUpToolbar(toolbar);

        m_mainWindow->addToolBar(Qt::TopToolBarArea, toolbar);
        m_toolbars[toolbarId.toStdString()] = toolbar;

        // Populate with commands
        rebuildToolbar(toolbarId);

        logger.debug("ToolbarManager: Created user toolbar '{}' ({})",
                     toolbarId.toStdString(), displayName.toStdString());
    }

    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    logger.info("ToolbarManager: Created {} toolbars", m_toolbars.size());
}

QToolBar* ToolbarManager::createToolbar(const ToolbarConfig& config, CommandRegistry& registry) {
    auto& logger = core::Logger::getInstance();

    // Create toolbar
    QToolBar* toolbar = new QToolBar(withoutAccessKey(menuTextOf(config)), m_mainWindow);
    toolbar->setObjectName(QString::fromStdString(config.id));  // For QMainWindow::saveState()

    // OpenSpec #00031 FIX: Use m_toolbarCommands (loaded from settings) instead of
    // config.commandIds (defaults). This ensures user customizations persist across restarts.
    QString toolbarId = QString::fromStdString(config.id);
    const QStringList& commands = m_toolbarCommands.value(toolbarId);

    logger.debug("ToolbarManager: Creating toolbar '{}' with {} commands from m_toolbarCommands",
                 config.id, commands.size());

    // Add actions and widgets using shared helper method
    for (const QString& cmdId : shownItems(toolbarId, commands)) {
        addToolbarItem(toolbar, cmdId, registry);
    }

    setUpToolbar(toolbar);

    // Add to main window
    m_mainWindow->addToolBar(config.defaultArea, toolbar);
    toolbar->setVisible(config.defaultVisible);

    return toolbar;
}

void ToolbarManager::setUpToolbar(QToolBar* toolbar) {
    // OpenSpec #00031 - Phase E: Apply lock state when creating toolbar
    toolbar->setMovable(!m_toolbarsLocked);
    toolbar->setFloatable(true);
    // OpenSpec #00026: Icon size now managed by ArtProvider/IconSizeConfig
    const int toolbarIconSize =
        core::ArtProvider::getInstance().getIconSize(core::IconContext::Toolbar);
    toolbar->setIconSize(QSize(toolbarIconSize, toolbarIconSize));
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);  // Icons only, no text

    // OpenSpec #00031 - Phase E: Set up context menu for right-click
    toolbar->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(toolbar, &QWidget::customContextMenuRequested, &m_connectionContext,
        [this, toolbar](const QPoint& pos) {
            showContextMenu(toolbar->mapToGlobal(pos));
        });
}

QToolBar* ToolbarManager::getToolbar(const std::string& id) {
    auto it = m_toolbars.find(id);
    return (it != m_toolbars.end()) ? it->second : nullptr;
}

void ToolbarManager::showToolbar(const std::string& id, bool visible) {
    auto& logger = core::Logger::getInstance();

    QToolBar* toolbar = getToolbar(id);
    if (!toolbar) {
        logger.warn("ToolbarManager: Toolbar '{}' not found", id);
        return;
    }

    toolbar->setVisible(visible);
    logger.debug("ToolbarManager: Toolbar '{}' visibility set to {}", id, visible);

    // Update corresponding View menu action if it exists
    auto actionIt = m_viewActions.find(id);
    if (actionIt != m_viewActions.end()) {
        QAction* action = actionIt->second;
        action->blockSignals(true);  // Prevent recursive triggering
        action->setChecked(visible);
        action->blockSignals(false);
    }
}

bool ToolbarManager::isToolbarVisible(const std::string& id) {
    QToolBar* toolbar = getToolbar(id);
    return toolbar ? toolbar->isVisible() : false;
}

void ToolbarManager::saveState() {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Saving toolbar state");

    auto& settings = core::SettingsManager::getInstance();

    // Save visibility for each toolbar
    for (const auto& [id, toolbar] : m_toolbars) {
        settings.set(VISIBLE_SETTING_PREFIX + id, toolbar->isVisible());
    }

    logger.debug("ToolbarManager: Toolbar state saved");

    // Note: Toolbar positions are automatically saved by Qt via
    // QMainWindow::saveState() in MainWindow::closeEvent()
}

void ToolbarManager::restoreState() {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Restoring toolbar state");

    auto& settings = core::SettingsManager::getInstance();

    // OpenSpec #00037: Check if we have any saved toolbar visibility settings
    // If not (first run or after clearSavedWindowState), use defaults and apply layout
    bool hasSavedSettings = false;
    for (const auto& [id, config] : m_configs) {
        if (settings.hasKey(VISIBLE_SETTING_PREFIX + id)) {
            hasSavedSettings = true;
            break;
        }
    }
    // A layout saved before Versions and Backups existed leaves it at the end of the last row
    if (hasSavedSettings &&
        !settings.hasKey(std::string(VISIBLE_SETTING_PREFIX) + VERSIONS_TOOLBAR_ID)) {
        placeVersionsToolbar();
    }
    // A layout saved before Writing Statistics existed leaves it at the end of the last row
    if (hasSavedSettings &&
        !settings.hasKey(std::string(VISIBLE_SETTING_PREFIX) + STATS_TOOLBAR_ID)) {
        placeStatsToolbar();
    }

    // Restore visibility for each toolbar
    for (const auto& [id, toolbar] : m_toolbars) {
        // Get default visibility from config
        bool defaultVisible = true;
        auto configIt = m_configs.find(id);
        if (configIt != m_configs.end()) {
            defaultVisible = configIt->second.defaultVisible;
        }

        // If no saved settings, use defaults directly
        bool visible = hasSavedSettings
                           ? settings.get<bool>(VISIBLE_SETTING_PREFIX + id, defaultVisible)
                           : defaultVisible;
        toolbar->setVisible(visible);

        // Update View menu action if exists
        auto actionIt = m_viewActions.find(id);
        if (actionIt != m_viewActions.end()) {
            actionIt->second->setChecked(visible);
        }

        logger.debug("ToolbarManager: Toolbar '{}' visibility set to {} (default: {}, hasSaved: {})",
                     id, visible, defaultVisible, hasSavedSettings);
    }

    // A layout saved while the Panels toolbar was hidden at the top by default keeps it there:
    // once, it stands by the right edge, shown, as in the default layout
    if (hasSavedSettings && !settings.get<bool>(PANELS_PLACED_SETTING, false)) {
        placePanelsToolbar();
    }
    settings.set<bool>(PANELS_PLACED_SETTING, true);

    // OpenSpec #00037: Apply default layout if no saved settings
    // This ensures proper 2-row layout on first run or after config reset
    if (!hasSavedSettings) {
        logger.info("ToolbarManager: No saved toolbar settings, applying default 2-row layout");
        applyDefaultLayout();
    }

    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    // Note: Toolbar positions are automatically restored by Qt via
    // QMainWindow::restoreState() in MainWindow::showEvent()
}

void ToolbarManager::createViewMenuActions(QMenu* viewMenu) {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Creating View menu actions");

    if (!viewMenu) {
        logger.error("ToolbarManager: View menu is null");
        return;
    }

    // OpenSpec #00030: Create Toolbars submenu instead of adding directly to VIEW menu
    // Structure: Standard Toolbars → separator → User-defined (future) → separator → Toolbar Manager...
    // Right after View > Panels: the parts of the window together (the end of the menu without
    // the Panels submenu)
    auto* toolbarsMenu = new QMenu(MenuBuilder::menuText("Toolbars"), viewMenu);
    const QList<QAction*> viewItems = viewMenu->actions();
    const auto panels = std::ranges::find_if(viewItems, [](const QAction* item) {
        return item->menu() != nullptr && item->text() == MenuBuilder::menuText("Panels");
    });
    QAction* before = panels != viewItems.cend() && std::next(panels) != viewItems.cend()
                          ? *std::next(panels)
                          : nullptr;
    viewMenu->insertMenu(before, toolbarsMenu);
    MenuBuilder::showSubmenuIcon(toolbarsMenu, MenuBuilder::submenuIconId("Toolbars"));
    // The menu and its items are forgotten when it goes; an earlier menu going later does not
    // touch this one's
    QObject::disconnect(m_toolbarsMenuGone);
    m_toolbarsMenu = toolbarsMenu;
    m_toolbarsMenuGone = QObject::connect(toolbarsMenu, &QObject::destroyed,
                                          &m_connectionContext, [this]() {
                                              m_toolbarsMenu = nullptr;
                                              m_managerAction = nullptr;
                                              m_viewActions.clear();
                                          });

    // The access keys of the menu's own items, which a user toolbar's name does not get
    const QString managerText = QObject::tr("Toolbar &Manager...");
    QSet<QChar> usedKeys = {accessKeyOf(managerText)};

    // Create checkable action for each toolbar
    // OpenSpec #00037: Order matches layout - Row 1, Row 2, then File (hidden) and Panels (on the
    // right)
    std::vector<std::string> order = {"quickActions", VERSIONS_TOOLBAR_ID, "edit", "format",
                                      "insert", "book", "styles", "views", "tools", "stats",
                                      "help", "file", "view"};

    for (const std::string& id : order) {
        auto it = m_configs.find(id);
        if (it == m_configs.end()) {
            continue;
        }

        const ToolbarConfig& config = it->second;
        QToolBar* toolbar = getToolbar(id);
        if (!toolbar) {
            continue;
        }

        // Create checkable action
        QString actionText = menuTextOf(config);
        usedKeys.insert(accessKeyOf(actionText));
        QAction* action = new QAction(actionText, toolbarsMenu);
        action->setCheckable(true);
        action->setChecked(toolbar->isVisible());

        // Store toolbar ID in action data
        action->setData(QString::fromStdString(id));

        // Connect to toggle slot
        QObject::connect(action, &QAction::toggled, &m_connectionContext, [this, id](bool checked) {
            showToolbar(id, checked);
        });

        // Also connect toolbar visibility changes back to action
        QObject::connect(toolbar, &QToolBar::visibilityChanged, action, [action](bool visible) {
            action->blockSignals(true);
            action->setChecked(visible);
            action->blockSignals(false);
        });

        toolbarsMenu->addAction(action);
        m_viewActions[id] = action;
        // Versions and Backups only with the buttons of the versions
        if (id == VERSIONS_TOOLBAR_ID) {
            action->setVisible(versionsToolbarInUse());
        }

        logger.debug("ToolbarManager: Created View menu action for toolbar '{}'", id);
    }

    // OpenSpec #00039: Add user toolbars section
    if (!m_userToolbarNames.isEmpty()) {
        toolbarsMenu->addSeparator();

        // Their names with keys the other items do not have, as many of them as can have one
        QStringList toolbarIds;
        QList<QToolBar*> toolbars;
        QStringList names;
        for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
            QToolBar* toolbar = getToolbar(it.key().toStdString());
            if (!toolbar) continue;

            toolbarIds.append(it.key());
            toolbars.append(toolbar);
            names.append(it.value());
        }
        const QStringList texts = withFreeAccessKeys(names, usedKeys);

        for (qsizetype index = 0; index < toolbarIds.size(); ++index) {
            const QString& toolbarId = toolbarIds.at(index);
            std::string id = toolbarId.toStdString();
            QToolBar* toolbar = toolbars.at(index);

            QAction* action = new QAction(texts.at(index), toolbarsMenu);
            action->setCheckable(true);
            action->setChecked(toolbar->isVisible());
            action->setData(toolbarId);

            QObject::connect(action, &QAction::toggled, &m_connectionContext, [this, id](bool checked) {
                showToolbar(id, checked);
            });

            QObject::connect(toolbar, &QToolBar::visibilityChanged, action, [action](bool visible) {
                action->blockSignals(true);
                action->setChecked(visible);
                action->blockSignals(false);
            });

            toolbarsMenu->addAction(action);
            m_viewActions[id] = action;

            logger.debug("ToolbarManager: Created View menu action for user toolbar '{}'", id);
        }
    }

    // Add separator and Toolbar Manager... action
    toolbarsMenu->addSeparator();
    QAction* managerAction = new QAction(managerText, toolbarsMenu);
    toolbarsMenu->addAction(managerAction);
    m_managerAction = managerAction;

    // OpenSpec #00031: Connect Toolbar Manager dialog
    QObject::connect(managerAction, &QAction::triggered, &m_connectionContext, [this]() {
        dialogs::ToolbarManagerDialog dialog(this, m_mainWindow);
        if (dialog.exec() == QDialog::Accepted) {
            // Configurations already applied via dialog
            if (m_mainWindow->statusBar()) {
                m_mainWindow->statusBar()->showMessage(QObject::tr("Toolbar configuration saved"), 3000);
            }
        }
    });

    logger.info("ToolbarManager: Created {} View menu actions in Toolbars submenu", m_viewActions.size());
}

// OpenSpec #00026: refreshIcons() method REMOVED
// Icon refresh is now automatic via ArtProvider::createAction() which
// connects each action to ArtProvider::resourcesChanged() signal.
// When theme/colors/sizes change, ArtProvider emits resourcesChanged()
// and all managed actions update their icons automatically.

void ToolbarManager::updateIconSizes() {
    auto& logger = core::Logger::getInstance();
    auto& artProvider = core::ArtProvider::getInstance();

    int newSize = artProvider.getIconSize(core::IconContext::Toolbar);
    QSize iconSize(newSize, newSize);

    logger.debug("ToolbarManager: Updating icon sizes to {}x{}", newSize, newSize);

    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar) {
            toolbar->setIconSize(iconSize);
        }
    }

    logger.info("ToolbarManager: Updated {} toolbars to icon size {}x{}",
        m_toolbars.size(), newSize, newSize);
}

// ============================================================================
// Customization API (OpenSpec #00031)
// ============================================================================

QStringList ToolbarManager::getToolbarCommands(const QString& toolbarId) const {
    return m_toolbarCommands.value(toolbarId, QStringList());
}

void ToolbarManager::setToolbarCommands(const QString& toolbarId, const QStringList& commands) {
    auto& logger = core::Logger::getInstance();

    if (!m_toolbarCommands.contains(toolbarId) && !toolbarId.startsWith("user_")) {
        logger.warn("ToolbarManager: Cannot set commands for unknown toolbar '{}'",
                    toolbarId.toStdString());
        return;
    }

    m_toolbarCommands[toolbarId] = commands;
    rebuildToolbar(toolbarId);
    saveConfigurations();

    logger.debug("ToolbarManager: Updated commands for toolbar '{}'", toolbarId.toStdString());
}

QStringList ToolbarManager::getToolbarIds() const {
    return m_toolbarCommands.keys();
}

QString ToolbarManager::getToolbarName(const QString& toolbarId) const {
    // Check user toolbar names first
    if (m_userToolbarNames.contains(toolbarId)) {
        return m_userToolbarNames[toolbarId];
    }

    // Check built-in toolbars
    std::string id = toolbarId.toStdString();
    auto it = m_configs.find(id);
    if (it != m_configs.end()) {
        return withoutAccessKey(menuTextOf(it->second));
    }

    return toolbarId;
}

bool ToolbarManager::isUserToolbar(const QString& toolbarId) const {
    return toolbarId.startsWith("user_");
}

QString ToolbarManager::createUserToolbar(const QString& name, const QStringList& commands) {
    auto& logger = core::Logger::getInstance();

    // Generate unique ID
    QString baseId = "user_" + name.toLower().replace(QRegularExpression("[^a-z0-9]"), "_");
    QString toolbarId = baseId;
    int counter = 1;
    while (m_toolbarCommands.contains(toolbarId)) {
        toolbarId = baseId + "_" + QString::number(counter++);
    }

    // Store configuration
    m_userToolbarNames[toolbarId] = name;
    m_toolbarCommands[toolbarId] = commands;

    // Create the actual QToolBar
    QToolBar* toolbar = new QToolBar(name, m_mainWindow);
    toolbar->setObjectName(toolbarId);
    // Locked with the others, and with their context menu, as after the next start
    setUpToolbar(toolbar);

    m_mainWindow->addToolBar(Qt::TopToolBarArea, toolbar);
    m_toolbars[toolbarId.toStdString()] = toolbar;

    // Build toolbar content
    rebuildToolbar(toolbarId);

    // OpenSpec #00039: Add to View menu
    addViewMenuAction(toolbarId, name);

    saveConfigurations();

    logger.info("ToolbarManager: Created user toolbar '{}' with ID '{}'",
                name.toStdString(), toolbarId.toStdString());

    return toolbarId;
}

bool ToolbarManager::deleteUserToolbar(const QString& toolbarId) {
    auto& logger = core::Logger::getInstance();

    if (!isUserToolbar(toolbarId)) {
        logger.warn("ToolbarManager: Cannot delete non-user toolbar '{}'", toolbarId.toStdString());
        return false;
    }

    if (!m_toolbarCommands.contains(toolbarId)) {
        logger.warn("ToolbarManager: User toolbar '{}' not found", toolbarId.toStdString());
        return false;
    }

    // OpenSpec #00039: Remove from View menu
    removeViewMenuAction(toolbarId);

    // Remove from configurations
    m_toolbarCommands.remove(toolbarId);
    m_userToolbarNames.remove(toolbarId);

    // Remove QToolBar from MainWindow
    std::string id = toolbarId.toStdString();
    auto it = m_toolbars.find(id);
    if (it != m_toolbars.end()) {
        QToolBar* toolbar = it->second;
        m_mainWindow->removeToolBar(toolbar);
        toolbar->deleteLater();
        m_toolbars.erase(it);
    }

    saveConfigurations();

    logger.info("ToolbarManager: Deleted user toolbar '{}'", toolbarId.toStdString());
    return true;
}

bool ToolbarManager::renameUserToolbar(const QString& toolbarId, const QString& newName) {
    auto& logger = core::Logger::getInstance();

    if (!isUserToolbar(toolbarId)) {
        logger.warn("ToolbarManager: Cannot rename non-user toolbar '{}'", toolbarId.toStdString());
        return false;
    }

    if (!m_userToolbarNames.contains(toolbarId)) {
        logger.warn("ToolbarManager: User toolbar '{}' not found", toolbarId.toStdString());
        return false;
    }

    m_userToolbarNames[toolbarId] = newName;

    // Update QToolBar title
    std::string id = toolbarId.toStdString();
    auto it = m_toolbars.find(id);
    if (it != m_toolbars.end()) {
        it->second->setWindowTitle(newName);
    }

    // And its item in View > Toolbars, with a key the other items do not have
    auto actionIt = m_viewActions.find(id);
    if (actionIt != m_viewActions.end() && actionIt->second != nullptr &&
        m_toolbarsMenu != nullptr) {
        QSet<QChar> usedKeys = accessKeysIn(m_toolbarsMenu, actionIt->second);
        actionIt->second->setText(withFreeAccessKey(newName, usedKeys));
    }

    saveConfigurations();

    logger.debug("ToolbarManager: Renamed toolbar '{}' to '{}'",
                 toolbarId.toStdString(), newName.toStdString());
    return true;
}

void ToolbarManager::rebuildToolbar(const QString& toolbarId) {
    auto& logger = core::Logger::getInstance();
    std::string id = toolbarId.toStdString();

    auto toolbarIt = m_toolbars.find(id);
    if (toolbarIt == m_toolbars.end()) {
        logger.warn("ToolbarManager: Cannot rebuild unknown toolbar '{}'", id);
        return;
    }

    QToolBar* toolbar = toolbarIt->second;
    toolbar->clear();

    const QStringList& commands = m_toolbarCommands[toolbarId];
    auto& registry = m_commands;

    // Add actions and widgets using shared helper method
    for (const QString& cmdId : shownItems(toolbarId, commands)) {
        addToolbarItem(toolbar, cmdId, registry);
    }

    logger.debug("ToolbarManager: Rebuilt toolbar '{}' with {} commands", id, commands.size());
}

void ToolbarManager::addToolbarItem(QToolBar* toolbar, const QString& cmdId, CommandRegistry& registry) {
    auto& logger = core::Logger::getInstance();

    if (cmdId == SEPARATOR_ID) {
        toolbar->addSeparator();
    } else if (cmdId == WIDGET_FONT_COMBO_ID) {
        // Font family dropdown
        QFontComboBox* fontCombo = new QFontComboBox(toolbar);
        fontCombo->setObjectName("formatFontCombo");
        fontCombo->setToolTip(QObject::tr("Font Family"));
        fontCombo->setMaximumWidth(150);
        fontCombo->setMinimumWidth(100);
        // TODO: Connect to editor when available
        toolbar->addWidget(fontCombo);
        m_fontComboBox = fontCombo;
    } else if (cmdId == WIDGET_FONT_SIZE_ID) {
        // Font size spinner
        QSpinBox* sizeSpinner = new QSpinBox(toolbar);
        sizeSpinner->setObjectName("formatFontSize");
        sizeSpinner->setToolTip(QObject::tr("Font Size"));
        sizeSpinner->setRange(6, 72);
        sizeSpinner->setValue(12);
        sizeSpinner->setSuffix(" pt");
        sizeSpinner->setMinimumWidth(60);
        sizeSpinner->setMaximumWidth(80);
        // The size typed goes on the text at Enter, not at each digit (7 of 72)
        sizeSpinner->setKeyboardTracking(false);
        // TODO: Connect to editor when available
        toolbar->addWidget(sizeSpinner);
        m_fontSizeSpinner = sizeSpinner;
    } else {
        // OpenSpec #00040 Phase 3: Use CommandRegistry::getAction() for centralized action management
        // CommandRegistry owns QAction instances - they are configured with icon, shortcut, tooltip
        // and connected to executeCommand(). No need to duplicate configuration here.
        QAction* action = registry.getAction(cmdId);
        if (action) {
            toolbar->addAction(action);
            applyButtonMenu(toolbar, action, cmdId);
        } else {
            logger.warn("ToolbarManager: Command '{}' not found or not executable", cmdId.toStdString());
        }
    }
}

void ToolbarManager::setButtonMenu(const QString& cmdId, QMenu* menu) {
    if (menu != nullptr) {
        m_buttonMenus[cmdId] = menu;
    } else {
        m_buttonMenus.remove(cmdId);
    }
    QAction* action = m_commands.getAction(cmdId);
    if (action == nullptr) {
        return;
    }
    for (const auto& [id, toolbar] : m_toolbars) {
        if (toolbar != nullptr && toolbar->actions().contains(action)) {
            applyButtonMenu(toolbar, action, cmdId);
        }
    }
}

QMenu* ToolbarManager::buttonMenu(const QString& cmdId) const {
    return m_buttonMenus.value(cmdId);
}

void ToolbarManager::applyButtonMenu(QToolBar* toolbar, QAction* action,
                                     const QString& cmdId) const {
    auto* button = qobject_cast<QToolButton*>(toolbar->widgetForAction(action));
    if (button == nullptr) {
        return;
    }
    QMenu* menu = m_buttonMenus.value(cmdId);
    button->setMenu(menu);
    button->setPopupMode(menu != nullptr ? QToolButton::MenuButtonPopup
                                         : QToolButton::DelayedPopup);
}

void ToolbarManager::resetToDefaults() {
    auto& logger = core::Logger::getInstance();
    logger.info("ToolbarManager: Resetting all toolbars to defaults");

    // Delete all user toolbars
    QStringList userToolbars;
    for (const QString& id : m_toolbarCommands.keys()) {
        if (isUserToolbar(id)) {
            userToolbars << id;
        }
    }
    for (const QString& id : userToolbars) {
        deleteUserToolbar(id);
    }

    // Reset built-in toolbars to defaults
    for (auto it = m_defaultConfigs.constBegin(); it != m_defaultConfigs.constEnd(); ++it) {
        m_toolbarCommands[it.key()] = it.value();
        rebuildToolbar(it.key());
    }

    saveConfigurations();

    // OpenSpec #00037: Apply default 2-row layout after reset
    applyDefaultLayout();

    logger.info("ToolbarManager: Reset complete");
}

void ToolbarManager::applyDefaultLayout() {
    auto& logger = core::Logger::getInstance();
    logger.debug("ToolbarManager: Applying default 2-row layout");

    // OpenSpec #00037: Rearrange toolbars into 2 rows
    // Row 1: Quick Actions, Edit, Format, Insert (visible by default)
    // Row 2: Book, Styles, Views, Tools, Help (visible by default)
    // Hidden by default: File
    // By the right edge of the window, standing: Panels
    // The user toolbars come last in row 2, shown, as when they are made

    // First, remove all toolbars from main window (but don't delete them): a toolbar out of
    // its place (floating, or by another edge of the window) and the breaks between the rows
    // go with them, as a row goes with its last toolbar
    // NOTE: removeToolBar() also HIDES the toolbar, so we must restore visibility after adding
    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar) {
            m_mainWindow->removeToolBar(toolbar);
        }
    }

    // Adding a toolbar docks a floating one again (QMainWindowLayout::addToolBar)
    const auto addRow = [this](const std::vector<std::string>& ids) {
        for (const std::string& id : ids) {
            auto it = m_toolbars.find(id);
            if (it != m_toolbars.end() && it->second) {
                m_mainWindow->addToolBar(Qt::TopToolBarArea, it->second);
            }
        }
    };

    // Row 1 toolbars: Quick Actions, Versions and Backups, Edit, Format, Insert
    addRow({"quickActions", VERSIONS_TOOLBAR_ID, "edit", "format", "insert"});

    // Add toolbar break between Row 1 and Row 2
    m_mainWindow->addToolBarBreak(Qt::TopToolBarArea);

    // Row 2 toolbars: Book, Styles, Views, Tools, Statistics, Help, then the hidden File
    addRow({"book", "styles", "views", "tools", "stats", "help", "file"});

    // The user toolbars, in the order they are made at the start
    std::vector<std::string> userToolbars;
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        userToolbars.push_back(it.key().toStdString());
    }
    addRow(userToolbars);

    // The Panels toolbar by the right edge of the window, standing next to the panels there
    if (auto panels = m_toolbars.find("view"); panels != m_toolbars.end() && panels->second) {
        m_mainWindow->addToolBar(Qt::RightToolBarArea, panels->second);
    }

    // CRITICAL: Restore visibility after addToolBar() because removeToolBar() hides toolbars
    // Use defaultVisible from m_configs to determine which toolbars should be visible
    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar) {
            bool defaultVisible = isUserToolbar(QString::fromStdString(id));
            auto configIt = m_configs.find(id);
            if (configIt != m_configs.end()) {
                defaultVisible = configIt->second.defaultVisible;
            }
            toolbar->setVisible(defaultVisible);
            logger.debug("ToolbarManager: Toolbar '{}' visibility set to {} (default)", id, defaultVisible);
        }
    }
    // Versions and Backups only with the buttons of the versions
    applyVersionButtons(false);

    logger.info("ToolbarManager: Applied default 2-row toolbar layout");
}

void ToolbarManager::applyVersionButtons(bool changed) {
    const bool own = versionsToolbarInUse();
    if (QToolBar* versions = getToolbar(VERSIONS_TOOLBAR_ID)) {
        // A toolbar the writer hid stays hidden, until the buttons come back to it
        if (!own || changed) {
            versions->setVisible(own);
        }
        // Not in the menu of the window either (MainWindow::createPopupMenu())
        versions->toggleViewAction()->setVisible(own);
    }
    if (auto action = m_viewActions.find(VERSIONS_TOOLBAR_ID); action != m_viewActions.end()) {
        action->second->setVisible(own);
    }
    if (changed && m_toolbars.count("quickActions") != 0) {
        rebuildToolbar(QStringLiteral("quickActions"));
    }
}

void ToolbarManager::placeVersionsToolbar() {
    QToolBar* versions = getToolbar(VERSIONS_TOOLBAR_ID);
    QToolBar* quickActions = getToolbar("quickActions");
    if (versions == nullptr || quickActions == nullptr || quickActions->isFloating() ||
        m_mainWindow->toolBarArea(quickActions) != m_mainWindow->toolBarArea(versions)) {
        return;
    }
    // QMainWindow can put a toolbar only before another one: Versions and Backups before
    // Quick Actions, then Quick Actions before it, each keeping whether it is shown
    const bool versionsShown = !versions->isHidden();
    const bool quickActionsShown = !quickActions->isHidden();
    m_mainWindow->insertToolBar(quickActions, versions);
    m_mainWindow->insertToolBar(versions, quickActions);
    versions->setVisible(versionsShown);
    quickActions->setVisible(quickActionsShown);
    core::Logger::getInstance().info(
        "ToolbarManager: Versions and Backups placed after Quick Actions in a saved layout");
}

void ToolbarManager::placeStatsToolbar() {
    QToolBar* stats = getToolbar(STATS_TOOLBAR_ID);
    QToolBar* help = getToolbar("help");
    if (stats == nullptr || help == nullptr || help->isFloating() ||
        m_mainWindow->toolBarArea(help) != m_mainWindow->toolBarArea(stats)) {
        return;
    }
    const bool shown = !stats->isHidden();
    m_mainWindow->insertToolBar(help, stats);
    stats->setVisible(shown);
    core::Logger::getInstance().info(
        "ToolbarManager: Writing Statistics placed before Help in a saved layout");
}

void ToolbarManager::placePanelsToolbar() {
    QToolBar* panels = getToolbar("view");
    if (panels == nullptr) {
        return;
    }
    m_mainWindow->addToolBar(Qt::RightToolBarArea, panels);
    panels->setVisible(true);
    if (auto action = m_viewActions.find("view"); action != m_viewActions.end()) {
        action->second->setChecked(true);
    }
    core::Logger::getInstance().info(
        "ToolbarManager: Panels placed by the right edge and shown in a saved layout");
}

void ToolbarManager::loadConfigurations() {
    auto& logger = core::Logger::getInstance();
    auto& settings = core::SettingsManager::getInstance();

    logger.debug("ToolbarManager: Loading configurations from settings");

    // Load built-in toolbar customizations
    std::string toolbarConfigJson = settings.get<std::string>("toolbars.configurations");
    QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(toolbarConfigJson));

    if (doc.isObject()) {
        QJsonObject root = doc.object();

        // Load built-in toolbar customizations
        if (root.contains("builtIn") && root["builtIn"].isObject()) {
            QJsonObject builtIn = root["builtIn"].toObject();
            for (auto it = builtIn.begin(); it != builtIn.end(); ++it) {
                if (it.value().isArray()) {
                    QStringList commands;
                    for (const QJsonValue& v : it.value().toArray()) {
                        commands << v.toString();
                    }
                    m_toolbarCommands[it.key()] = commands;
                }
            }
        }

        // Load user toolbars
        if (root.contains("userToolbars") && root["userToolbars"].isObject()) {
            QJsonObject userToolbars = root["userToolbars"].toObject();
            for (auto it = userToolbars.begin(); it != userToolbars.end(); ++it) {
                if (it.value().isObject()) {
                    QJsonObject toolbarObj = it.value().toObject();
                    QString name = toolbarObj["name"].toString();
                    QStringList commands;
                    for (const QJsonValue& v : toolbarObj["commands"].toArray()) {
                        commands << v.toString();
                    }
                    m_userToolbarNames[it.key()] = name;
                    m_toolbarCommands[it.key()] = commands;
                }
            }
        }
    }

    // The commands that the built-in toolbars got, and their new order, since the writer
    // customized them
    const int saved = settings.get<int>(CHANGED_COMMANDS_SETTING, 0);
    const bool added = addNewCommands(saved);
    const bool moved = moveCommands(saved);
    if (added || moved) {
        saveConfigurations();
    }

    // OpenSpec #00031 - Phase E: Load toolbar lock state
    m_toolbarsLocked = settings.get<bool>("toolbars.locked");
    logger.debug("ToolbarManager: Toolbars locked state: {}", m_toolbarsLocked);

    logger.debug("ToolbarManager: Loaded {} toolbar configurations", m_toolbarCommands.size());
}

void ToolbarManager::saveConfigurations() {
    auto& logger = core::Logger::getInstance();
    auto& settings = core::SettingsManager::getInstance();

    logger.debug("ToolbarManager: Saving configurations to settings");

    QJsonObject root;

    // Save built-in toolbar customizations (only if different from defaults)
    QJsonObject builtIn;
    for (auto it = m_defaultConfigs.constBegin(); it != m_defaultConfigs.constEnd(); ++it) {
        const QString& id = it.key();
        if (m_toolbarCommands.contains(id) && m_toolbarCommands[id] != it.value()) {
            QJsonArray commands;
            for (const QString& cmd : m_toolbarCommands[id]) {
                commands.append(cmd);
            }
            builtIn[id] = commands;
        }
    }
    if (!builtIn.isEmpty()) {
        root["builtIn"] = builtIn;
    }

    // Save user toolbars
    QJsonObject userToolbars;
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        QJsonObject toolbarObj;
        toolbarObj["name"] = it.value();
        QJsonArray commands;
        for (const QString& cmd : m_toolbarCommands[it.key()]) {
            commands.append(cmd);
        }
        toolbarObj["commands"] = commands;
        userToolbars[it.key()] = toolbarObj;
    }
    if (!userToolbars.isEmpty()) {
        root["userToolbars"] = userToolbars;
    }

    QJsonDocument doc(root);
    std::string jsonStr = doc.toJson(QJsonDocument::Compact).toStdString();
    settings.set<std::string>("toolbars.configurations", jsonStr);
    // The saved toolbars have the commands added and moved so far, or the writer changed them
    settings.set<int>(CHANGED_COMMANDS_SETTING, CHANGED_COMMANDS_VERSION);
    settings.save();

    logger.debug("ToolbarManager: Saved toolbar configurations");
}

bool ToolbarManager::addNewCommands(int saved) {
    bool added = false;
    for (const AddedCommand& entry : ADDED_COMMANDS) {
        const QString toolbarId = QString::fromLatin1(entry.toolbar);
        const QString commandId = QString::fromLatin1(entry.command);
        auto commands = m_toolbarCommands.find(toolbarId);
        // A toolbar with the defaults has the command, and so has one customized since
        if (entry.version <= saved || commands == m_toolbarCommands.end()
            || commands->contains(commandId)) {
            continue;
        }

        // After the command it follows in the default toolbar, or the nearest one before that
        // the toolbar has; at the start when it has none of them
        const QStringList defaults = m_defaultConfigs.value(toolbarId);
        qsizetype at = 0;
        for (qsizetype i = defaults.indexOf(commandId) - 1; i >= 0; --i) {
            const QString& before = defaults.at(i);
            const qsizetype index =
                before == QLatin1String(SEPARATOR_ID) ? -1 : commands->indexOf(before);
            if (index >= 0) {
                at = index + 1;
                break;
            }
        }
        commands->insert(at, commandId);
        added = true;
        core::Logger::getInstance().info("ToolbarManager: Added '{}' to the toolbar '{}'",
                                         entry.command, entry.toolbar);
    }
    return added;
}

bool ToolbarManager::moveCommands(int saved) {
    bool moved = false;
    for (const MovedCommands& entry : MOVED_COMMANDS) {
        auto commands = m_toolbarCommands.find(QString::fromLatin1(entry.toolbar));
        if (entry.version <= saved || commands == m_toolbarCommands.end()) {
            continue;
        }

        // The places of those of the commands that the toolbar has, and those commands in
        // their new order
        QList<qsizetype> places;
        QStringList ordered;
        for (const char* command : entry.commands) {
            const qsizetype place = commands->indexOf(QString::fromLatin1(command));
            if (place >= 0) {
                places.append(place);
                ordered.append(QString::fromLatin1(command));
            }
        }
        std::sort(places.begin(), places.end());
        bool changed = false;
        for (qsizetype i = 0; i < places.size(); ++i) {
            if (commands->at(places.at(i)) != ordered.at(i)) {
                (*commands)[places.at(i)] = ordered.at(i);
                changed = true;
            }
        }
        if (changed) {
            moved = true;
            core::Logger::getInstance().info(
                "ToolbarManager: New order of '{}' on the toolbar '{}'",
                ordered.join(QStringLiteral(", ")).toStdString(), entry.toolbar);
        }
    }
    return moved;
}

// ============================================================================
// Context Menu & Locking API (OpenSpec #00031 - Phase E)
// ============================================================================

void ToolbarManager::showContextMenu(const QPoint& globalPos) {
    QMenu menu;
    fillContextMenu(&menu);
    menu.exec(globalPos);
}

void ToolbarManager::fillContextMenu(QMenu* menu) {
    // The access keys of the built-in items first: the names of the user's toolbars get
    // others, as many of them as can have one
    const QString lockText = QObject::tr("&Lock Toolbar Positions");
    const QString customizeText = QObject::tr("&Customize...");
    const QString resetText = QObject::tr("&Reset to Default");
    QSet<QChar> usedKeys = {accessKeyOf(lockText), accessKeyOf(customizeText),
                            accessKeyOf(resetText)};
    QList<QToolBar*> toolbars;
    QStringList texts;
    QList<qsizetype> userItems;  // the places of the user's toolbars among them
    QStringList userNames;
    for (const QString& id : getToolbarIds()) {
        std::string idStd = id.toStdString();
        auto it = m_toolbars.find(idStd);
        if (it == m_toolbars.end()) continue;
        QToolBar* toolbar = it->second;
        if (!toolbar) continue;
        // Versions and Backups only with the buttons of the versions
        if (idStd == VERSIONS_TOOLBAR_ID && !versionsToolbarInUse()) continue;

        toolbars.append(toolbar);
        auto config = m_configs.find(idStd);
        if (config != m_configs.end() && !isUserToolbar(id)) {
            texts.append(menuTextOf(config->second));
            usedKeys.insert(accessKeyOf(texts.constLast()));
        } else {
            userItems.append(texts.size());
            userNames.append(getToolbarName(id));
            texts.append(QString());
        }
    }
    const QStringList userTexts = withFreeAccessKeys(userNames, usedKeys);
    for (qsizetype index = 0; index < userItems.size(); ++index) {
        texts[userItems.at(index)] = userTexts.at(index);
    }

    // Add toolbar visibility toggles
    for (qsizetype index = 0; index < toolbars.size(); ++index) {
        QToolBar* toolbar = toolbars.at(index);
        QAction* action = menu->addAction(texts.at(index));
        action->setCheckable(true);
        action->setChecked(toolbar->isVisible());
        QObject::connect(action, &QAction::toggled, toolbar, [toolbar](bool checked) {
            toolbar->setVisible(checked);
        });
    }

    menu->addSeparator();

    // Lock toggle
    QAction* lockAction = menu->addAction(lockText);
    lockAction->setCheckable(true);
    lockAction->setChecked(m_toolbarsLocked);
    QObject::connect(lockAction, &QAction::toggled, &m_connectionContext, [this](bool checked) {
        setToolbarsLocked(checked);
    });

    menu->addSeparator();

    // Customize
    QAction* customizeAction = menu->addAction(customizeText);
    QObject::connect(customizeAction, &QAction::triggered, &m_connectionContext, [this]() {
        dialogs::ToolbarManagerDialog dialog(this, m_mainWindow);
        dialog.exec();
    });

    // Reset
    QAction* resetAction = menu->addAction(resetText);
    QObject::connect(resetAction, &QAction::triggered, &m_connectionContext, [this]() {
        // Confirm before reset
        if (dialogs::MessageDialog::confirm(
                m_mainWindow, QObject::tr("Reset Toolbars"),
                QObject::tr("Reset all toolbars to default configuration?"),
                QObject::tr("&Reset"))) {
            resetToDefaults();
        }
    });
}

void ToolbarManager::setToolbarsLocked(bool locked) {
    auto& logger = core::Logger::getInstance();
    auto& settings = core::SettingsManager::getInstance();

    m_toolbarsLocked = locked;

    for (auto& [id, toolbar] : m_toolbars) {
        if (toolbar) {
            toolbar->setMovable(!locked);
        }
    }

    // Persist setting
    settings.set<bool>("toolbars.locked", locked);
    settings.save();

    logger.info("ToolbarManager: Toolbars locked state set to {}", locked);
}

bool ToolbarManager::isToolbarsLocked() const {
    return m_toolbarsLocked;
}

void ToolbarManager::openToolbarManagerDialog() {
    dialogs::ToolbarManagerDialog dialog(this, m_mainWindow);
    if (dialog.exec() == QDialog::Accepted) {
        // Configurations already applied via dialog
        if (m_mainWindow->statusBar()) {
            m_mainWindow->statusBar()->showMessage(QObject::tr("Toolbar configuration saved"), 3000);
        }
    }
}

bool ToolbarManager::needsConfigReset() {
    int savedVersion = core::SettingsManager::getInstance().get<int>("toolbars.configVersion");

    return savedVersion < TOOLBAR_CONFIG_VERSION;
}

void ToolbarManager::clearSavedWindowState() {
    auto& logger = core::Logger::getInstance();
    logger.info("ToolbarManager: Clearing saved window state for toolbar reset");

    auto& settings = core::SettingsManager::getInstance();

    // Clear the window state, which contains toolbar positions/visibility
    // This forces QMainWindow to use default toolbar layout
    settings.removeKey("window.state");

    // Also clear individual toolbar visibility settings
    settings.removeKey("toolbars.visible");
    settings.set("toolbars.configVersion", TOOLBAR_CONFIG_VERSION);

    logger.info("ToolbarManager: Window state cleared, will use default toolbar layout");
}

// ============================================================================
// OpenSpec #00039: View Menu Action Management for User Toolbars
// ============================================================================

void ToolbarManager::addViewMenuAction(const QString& toolbarId, const QString& name) {
    auto& logger = core::Logger::getInstance();
    std::string id = toolbarId.toStdString();
    QToolBar* toolbar = getToolbar(id);
    if (!toolbar || !m_mainWindow) return;

    // View > Toolbars, as createViewMenuActions() made it (its texts are translated)
    QMenu* toolbarsMenu = m_toolbarsMenu;
    if (!toolbarsMenu) {
        logger.warn("ToolbarManager: Could not find Toolbars submenu for adding '{}'", id);
        return;
    }

    // Find position before "Toolbar Manager..." action
    QList<QAction*> actions = toolbarsMenu->actions();
    QAction* insertBefore = nullptr;
    const qsizetype managerIndex = actions.indexOf(m_managerAction);
    if (managerIndex > 0 && actions[managerIndex - 1]->isSeparator()) {
        insertBefore = actions[managerIndex - 1];
    } else if (managerIndex >= 0) {
        insertBefore = actions[managerIndex];
    }

    // Create action for the toolbar, with a key the other items do not have
    QSet<QChar> usedKeys = accessKeysIn(toolbarsMenu);
    QAction* action = new QAction(withFreeAccessKey(name, usedKeys), toolbarsMenu);
    action->setCheckable(true);
    action->setChecked(toolbar->isVisible());
    action->setData(toolbarId);

    QObject::connect(action, &QAction::toggled, &m_connectionContext, [this, id](bool checked) {
        showToolbar(id, checked);
    });

    QObject::connect(toolbar, &QToolBar::visibilityChanged, action, [action](bool visible) {
        action->blockSignals(true);
        action->setChecked(visible);
        action->blockSignals(false);
    });

    if (insertBefore) {
        toolbarsMenu->insertAction(insertBefore, action);
    } else {
        toolbarsMenu->addAction(action);
    }

    m_viewActions[id] = action;

    logger.debug("ToolbarManager: Added View menu action for '{}'", id);
}

void ToolbarManager::removeViewMenuAction(const QString& toolbarId) {
    auto& logger = core::Logger::getInstance();
    std::string id = toolbarId.toStdString();
    auto actionIt = m_viewActions.find(id);
    if (actionIt != m_viewActions.end()) {
        QAction* action = actionIt->second;
        if (action) {
            action->deleteLater();
        }
        m_viewActions.erase(actionIt);

        logger.debug("ToolbarManager: Removed View menu action for '{}'", id);
    }
}

// ============================================================================
// Font Toolbar Integration (OpenSpec #00042 Phase 7.2)
// ============================================================================

void ToolbarManager::connectFontWidgets(std::function<EditorPanel*()> getEditor) {
    auto& logger = core::Logger::getInstance();

    m_getEditorCallback = getEditor;

    // Connect font family combo: a family chosen in the list, with the arrows, or typed and
    // taken with Enter. Not at each letter typed, which put "F", "Fr"... on the text
    if (m_fontComboBox) {
        QObject::connect(m_fontComboBox, &QComboBox::activated, &m_connectionContext,
                         [this](int index) {
            if (m_fontWidgetsSyncing || !m_getEditorCallback) {
                return;
            }

            EditorPanel* editor = m_getEditorCallback();
            if (!editor || !editor->getBookEditor()) {
                return;
            }

            const QString family = m_fontComboBox->itemText(index);
            auto& logger = core::Logger::getInstance();
            logger.debug("ToolbarManager: Font family changed to '{}'", family.toStdString());

            // Apply font family to selection or default font
            editor::BookEditor* bookEditor = editor->getBookEditor();
            bookEditor->setSelectionFontFamily(family);
        });

        logger.debug("ToolbarManager: Font combo connected");
    }

    // Connect font size spinner
    if (m_fontSizeSpinner) {
        QObject::connect(m_fontSizeSpinner, QOverload<int>::of(&QSpinBox::valueChanged),
                         &m_connectionContext, [this](int size) {
            if (m_fontWidgetsSyncing || !m_getEditorCallback) {
                return;
            }

            EditorPanel* editor = m_getEditorCallback();
            if (!editor || !editor->getBookEditor()) {
                return;
            }

            auto& logger = core::Logger::getInstance();
            logger.debug("ToolbarManager: Font size changed to {}", size);

            // Apply font size to selection or default font
            editor::BookEditor* bookEditor = editor->getBookEditor();
            bookEditor->setSelectionFontSize(size);
        });

        logger.debug("ToolbarManager: Font size spinner connected");
    }

    logger.info("ToolbarManager: Font widgets connected to editor callback");
}

void ToolbarManager::syncFontWidgetsToEditor(EditorPanel* editor) {
    auto& logger = core::Logger::getInstance();

    // Prevent recursive updates
    m_fontWidgetsSyncing = true;

    if (!editor || !editor->getBookEditor()) {
        // No editor - reset to defaults
        if (m_fontComboBox) {
            m_fontComboBox->setCurrentFont(QFont(editor::DEFAULT_TEXT_FONT_FAMILY, editor::DEFAULT_TEXT_FONT_SIZE));
            m_fontComboBox->setEnabled(false);
        }
        if (m_fontSizeSpinner) {
            m_fontSizeSpinner->setValue(editor::DEFAULT_TEXT_FONT_SIZE);
            m_fontSizeSpinner->setEnabled(false);
        }
        logger.debug("ToolbarManager: Font widgets disabled (no active editor)");
    } else {
        // Reflect the font UNDER THE CARET, not just the global editor default:
        // currentFontFamily()/currentFontSize() read the char format at the cursor
        // position, so moving into formatted text updates the controls.
        editor::BookEditor* bookEditor = editor->getBookEditor();
        const QString family = bookEditor->currentFontFamily();
        const int size = bookEditor->currentFontSize();
        // A chapter of a book open read-only shows its font, but takes no other
        const bool changes = !bookEditor->isReadOnly();

        if (m_fontComboBox) {
            m_fontComboBox->setCurrentFont(QFont(family, size));
            m_fontComboBox->setEnabled(changes);
        }
        if (m_fontSizeSpinner) {
            m_fontSizeSpinner->setValue(size);
            m_fontSizeSpinner->setEnabled(changes);
        }

        logger.debug("ToolbarManager: Font widgets synced to caret '{}' {}pt",
                     family.toStdString(), size);
    }

    m_fontWidgetsSyncing = false;
}

} // namespace kalahari::gui
