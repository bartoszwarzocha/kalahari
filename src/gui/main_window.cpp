// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window.cpp
/// @brief The book window: its parts, made in order, its commands, its start and its end
///
/// The parts of the window are made and work in main_window_*.cpp, one subject each.

#include "kalahari/gui/main_window.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/diagnostic_controller.h"
#include "kalahari/gui/dialogs/about_dialog.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/go_to_coordinator.h"
#include "kalahari/gui/grammar_coordinator.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/menu_builder.h"  // IWYU pragma: keep (complete for m_menuBuilder)
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/repetitions_coordinator.h"
#include "kalahari/gui/settings_coordinator.h"
#include "kalahari/gui/shortcut_settings.h"
#include "kalahari/gui/spelling_coordinator.h"
#include "kalahari/gui/spelling_panel_coordinator.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/utils/layout_utils.h"

#include <QApplication>
#include <QLayout>
#include <QTabBar>

#include <functional>
#include <memory>
#include <string>

namespace kalahari::gui {

namespace {

/// The size of a window that has no layout saved yet
constexpr QSize FIRST_WINDOW_SIZE(1280, 720);

/// How long after the first window is shown the books of the start open, in milliseconds
constexpr int START_DELAY_MS = 100;

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_book(std::make_unique<core::ProjectManager>())
    , m_commands(std::make_unique<CommandRegistry>())
{
    auto& logger = core::Logger::getInstance();
    logger.info("MainWindow constructor called");

    // Set window properties: no book is open yet, so the title is the name of the program
    // alone, as after a book is closed (updateWindowTitle())
    setWindowTitle(QStringLiteral("Kalahari"));
    utils::resizeWithinScreen(this, FIRST_WINDOW_SIZE);

    // The commands, the menus and the toolbars that give them, the status bar and the panels
    registerCommands();
    createMenus();
    createToolbars();
    createStatusBar();
    createDocks();

    // The parts of the window, each one after the parts it uses
    createSettings();
    createNavigator();
    createDocuments();
    createDistractionFree();
    createNotifications();
    createAnnotations();
    createWorkshop();
    createBookTextTools();
    connectCards();
    createEditing();
    addTableCommands();
    addImageCommands();
    createNotes();
    createBookTools();
    createTextCommands();
    createFormatMenus();
    createTypingAids();
    createChecking();

    // Connect ThemeManager to MainWindow (Task #00023)
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged,
            this, &MainWindow::onThemeChanged);
    logger.debug("MainWindow: Connected ThemeManager::themeChanged signal to MainWindow");

    // Note: the icon stack's theme handling is internal to ArtProvider.
    // ArtProvider::initialize() synchronizes colors from the current theme and connects
    // ThemeManager::themeChanged to ArtProvider::onThemeChanged, which drives IconRegistry
    // itself. Do not connect IconRegistry to themeChanged here -- see ArtProvider::onThemeChanged.

    followBook();
    joinBookWindows();

    // The items of the menus and toolbars were made before the parts gave the commands what
    // they do and when they can: each item as its command is now (test of 22.11: File > Import
    // stayed greyed out)
    commands().updateAllActionStates();

    logger.info("MainWindow initialized successfully");
}

MainWindow::~MainWindow() {
    auto& logger = core::Logger::getInstance();
    logger.debug("MainWindow destructor - disconnecting all signals");

    // No longer one of the book windows of the program
    leaveBookWindows();

    // The book still open closes as when the program ends, while everything that follows it is
    // there: the texts, the panels, the statistics in its database
    m_book->closeProject();

    // The windows of their own of the tabs go with the window, saying nothing meanwhile
    if (m_documentWindows != nullptr) {
        m_documentWindows->blockSignals(true);
    }

    // CRITICAL: Disconnect from SINGLETON objects first.
    // These are NOT children of MainWindow, so findChildren() won't find them.
    // If we don't disconnect, signals from singletons may be delivered to
    // partially-destroyed MainWindow, causing ASSERT failure.
    disconnect(&core::ThemeManager::getInstance(), nullptr, this, nullptr);
    disconnect(&core::ArtProvider::getInstance(), nullptr, this, nullptr);
    disconnect(&book(), nullptr, this, nullptr);

    stopCoordinators();

    // Block signals to prevent any delivery during child destruction
    blockSignals(true);

    // Disconnect all remaining children (BookEditors, panels, etc.)
    for (QObject* child : findChildren<QObject*>()) {
        disconnect(child, nullptr, this, nullptr);
    }

    deleteParts();

    logger.debug("MainWindow destructor complete");
}

void MainWindow::stopCoordinators() {
    // Disconnect from coordinators (they may have timers or async operations)
    if (m_documentCoordinator != nullptr) {
        disconnect(m_documentCoordinator, nullptr, this, nullptr);
    }
    if (m_settingsCoordinator != nullptr) {
        disconnect(m_settingsCoordinator, nullptr, this, nullptr);
    }
    if (m_dockCoordinator != nullptr) {
        disconnect(m_dockCoordinator, nullptr, this, nullptr);
    }
    if (m_navigatorCoordinator != nullptr) {
        disconnect(m_navigatorCoordinator, nullptr, this, nullptr);
    }
    if (m_annotationsCoordinator != nullptr) {
        disconnect(m_annotationsCoordinator, nullptr, this, nullptr);
    }
    // The edit commands and Go To stop following the keys before the widgets go: Go To asks
    // the edit commands for the text with the keys whenever the keys move, as they do when the
    // widget that has them goes
    delete m_goToCoordinator;
    m_goToCoordinator = nullptr;
    delete m_editCoordinator;
    m_editCoordinator = nullptr;
    // The Spelling and Grammar panel stops following the text and the checking before they go
    delete m_spellingPanelCoordinator;
    m_spellingPanelCoordinator = nullptr;
    // The Repetitions panel too: it follows the texts and marks them
    delete m_repetitionsCoordinator;
    m_repetitionsCoordinator = nullptr;
    if (m_spellingCoordinator != nullptr) {
        disconnect(m_spellingCoordinator, nullptr, this, nullptr);
    }
    if (m_grammarCoordinator != nullptr) {
        disconnect(m_grammarCoordinator, nullptr, this, nullptr);
    }
}

void MainWindow::deleteParts() {
    // The parts of the window go while the book and the commands they use are still there (the
    // members go after this body, the children of a widget only after it is no longer a
    // MainWindow). Its layout stays with it, and so do the tab bars of the docked panels: Qt
    // keeps them, and from Qt 6.8 its layout deletes the ones it no longer uses itself
    const auto nextPart = [this]() -> QObject* {
        for (QObject* child : children()) {
            if (qobject_cast<QLayout*>(child) == nullptr &&
                qobject_cast<QTabBar*>(child) == nullptr) {
                return child;
            }
        }
        return nullptr;
    };
    // Deleting a part takes it out of the children, and may delete others with it
    while (QObject* part = nextPart()) {
        delete part;
    }
}

void MainWindow::registerCommands() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Registering commands with CommandRegistry (via CommandRegistrar)");

    registerAllIcons();

    // What the commands of each menu do (main_window_*.cpp); the parts of the window made
    // later are reached through the window when a command is given
    CommandCallbacks callbacks;
    setFileCallbacks(callbacks);
    setEditCallbacks(callbacks);
    setInsertCallbacks(callbacks);
    setBookCallbacks(callbacks);
    setFormatCallbacks(callbacks);
    setViewCallbacks(callbacks);
    callbacks.onSettings = [this]() { onSettings(); };
    callbacks.onToolbarManager = [this]() { m_toolbarManager->openToolbarManagerDialog(); };
    callbacks.onKeyboardShortcuts = [this]() { m_settingsCoordinator->openKeyboardShortcuts(); };
    callbacks.onAbout = [this]() { onAbout(); };
    int count = registerAllCommands(commands(), callbacks);

    // The Window menu: the texts in windows of their own (DocumentWindows, made with the tabs)
    count += DocumentWindows::registerCommands(
        commands(), [this]() { return m_documentWindows; }, [this]() { openNewWindow(); });
    count += registerModuleCommands();

    // The keys the user changed in Settings > Keyboard Shortcuts take the place of the
    // program's, in the menus and the toolbars built next
    commands().setCustomShortcuts(loadCustomShortcuts());

    // When the commands can be given and what checks them, before the menus and the toolbars
    // make their items; the commands of the document in front before those of the Edit and
    // View menus, which change some of them
    bindStatusBarCommand();
    bindBookCommands();
    bindDocumentCommands();
    bindEditCommands();
    bindViewCommands();

    logger.debug("Commands registered successfully ({} commands)", count);
}

void MainWindow::createSettings() {
    auto& logger = core::Logger::getInstance();

    // Create DiagnosticController after docks (needs LogPanel and LogDock from DockCoordinator)
    // OpenSpec #00038 - Diagnostic/dev mode extracted from MainWindow
    m_diagnosticController = new DiagnosticController(
        this,
        m_dockCoordinator->logPanel(),
        m_dockCoordinator->logDock(),
        statusBar(),
        this
    );
    logger.debug("MainWindow: DiagnosticController created");

    // Create SettingsCoordinator after docks (needs DockCoordinator for panel access)
    // OpenSpec #00038 Phase 5 - Settings management extracted from MainWindow
    m_settingsCoordinator =
        new SettingsCoordinator(*m_book, *m_commands, this, m_dockCoordinator, statusBar(), this);
    // Set diagnostic mode getter so SettingsCoordinator can check current state
    m_settingsCoordinator->setDiagnosticModeGetter([this]() { return isDiagnosticMode(); });
    // Connect diagnostic mode signals
    connect(m_settingsCoordinator, &SettingsCoordinator::enableDiagnosticModeRequested,
            this, &MainWindow::enableDiagnosticMode);
    connect(m_settingsCoordinator, &SettingsCoordinator::disableDiagnosticModeRequested,
            this, &MainWindow::disableDiagnosticMode);
    // Restarting for another language closes every window, asking once
    m_settingsCoordinator->setProgramCloser([this]() { return closeAllWindows(this); });
    logger.debug("MainWindow: SettingsCoordinator created");
}

void MainWindow::openSettingsPage(const QString& page) {
    if (m_settingsCoordinator != nullptr) {
        m_settingsCoordinator->openSettingsPage(page);
    }
}

std::function<void()> MainWindow::settingsPageOpener(const char* page) {
    return [this, page]() { openSettingsPage(QString::fromLatin1(page)); };
}

void MainWindow::onSettings() {
    // OpenSpec #00038 Phase 5: Delegate to SettingsCoordinator
    m_settingsCoordinator->openSettingsDialog();
}

void MainWindow::onAbout() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: About Kalahari");

    dialogs::AboutDialog dialog(this);
    dialog.exec();

    logger.info("About dialog closed");
}

void MainWindow::setStartupFile(const QString& path) {
    m_startupFile = path;
}

void MainWindow::onLaterStart(const QString& path) {
    auto& logger = core::Logger::getInstance();
    logger.info("A later start of the program handed over: {}", path.toStdString());

    // The window comes to the front as it was, maximized or not
    if (isMinimized()) {
        setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    }
    show();
    raise();
    activateWindow();

    // A window that asks something stays in front, and is answered first
    if (QWidget* modal = QApplication::activeModalWidget()) {
        modal->raise();
        modal->activateWindow();
        if (!path.isEmpty()) {
            logger.info("Not opened while a window asks something: {}", path.toStdString());
        }
        return;
    }
    if (!path.isEmpty() && m_documentCoordinator != nullptr) {
        // As from the recent books: a question about the open book comes in its turn
        QTimer::singleShot(0, this, [this, path]() { openRecentBook(path); });
    }
}

QMenu* MainWindow::createPopupMenu() {
    // Qt's menu names the panels and the toolbars after their titles, without access keys:
    // a copy gives them keys, and the panels and the toolbars keep their titles
    const std::unique_ptr<QMenu> qtMenu(QMainWindow::createPopupMenu());
    return qtMenu != nullptr ? menuWithAccessKeys(*qtMenu, this) : nullptr;
}

void MainWindow::updateWindowTitle() {
    // The open book, as when it is opened: "Rain - Kalahari"; without a book, the name of
    // the program alone, as when a book is closed
    const auto& pm = book();
    if (pm.isProjectOpen() && pm.book() != nullptr && !pm.book()->title.isEmpty()) {
        QString title = pm.book()->title;
        if (pm.isSeries()) {
            //: The title bar of the window with a volume of a series: %1 the title of the
            //: volume, %2 its number, %3 the name of the series ("Dunes (volume 2) - Sands -
            //: Kalahari"), with the hyphens of the title bar. In Polish: %1 (tom %2) - %3
            title = tr("%1 (volume %2) - %3")
                        .arg(title, QLocale().toString(pm.currentBookIndex() + 1),
                             pm.seriesName());
        }
        if (pm.isReadOnly()) {
            //: After the title of a book open read-only, in the title bar of the window: "Rain
            //: [read-only] - Kalahari". In Polish: [tylko do odczytu]
            title += QLatin1Char(' ') + tr("[read-only]");
        }
        setWindowTitle(title + QStringLiteral(" - Kalahari"));
    } else {
        setWindowTitle(QStringLiteral("Kalahari"));
    }
}

void MainWindow::enableDiagnosticMode() {
    if (m_diagnosticController != nullptr) {
        m_diagnosticController->enableDiagnosticMode();
    }
}

void MainWindow::disableDiagnosticMode() {
    if (m_diagnosticController != nullptr) {
        m_diagnosticController->disableDiagnosticMode();
    }
}

bool MainWindow::isDiagnosticMode() const {
    return m_diagnosticController != nullptr ? m_diagnosticController->isDiagnosticMode() : false;
}

void MainWindow::enableDevMode() {
    if (m_diagnosticController != nullptr) {
        m_diagnosticController->enableDevMode();
    }
}

void MainWindow::disableDevMode() {
    if (m_diagnosticController != nullptr) {
        m_diagnosticController->disableDevMode();
    }
}

bool MainWindow::isDevMode() const {
    return m_diagnosticController != nullptr ? m_diagnosticController->isDevMode() : false;
}

void MainWindow::onThemeChanged(const core::Theme& theme) {
    auto& logger = core::Logger::getInstance();
    logger.info("MainWindow: Theme changed to '{}'", theme.name);

    // Note: IconRegistry::setThemeColors() is called automatically by ArtProvider
    // when ThemeManager::themeChanged is emitted - no need to call it here

    // OpenSpec #00026: Manual icon refresh REMOVED for menu/toolbar actions
    // Icons now auto-refresh via ArtProvider::resourcesChanged() signal
    // which is connected to all actions created by ArtProvider::createAction()

    // Task #00028: Refresh dock panel title bar icons
    // These are QLabel pixmaps, not QActions, so they need manual refresh
    m_dockCoordinator->refreshDockIcons();
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);

    if (m_firstShow) {
        restoreLayout();
        openAtStart();
        m_firstShow = false;
    }
}

void MainWindow::openAtStart() {
    if (!m_firstWindow) {
        return;
    }
    auto& logger = core::Logger::getInstance();

    // OpenSpec #00036: Auto-load last project if enabled
    // OpenSpec #00038 Phase 7: Use DocumentCoordinator for file operations
    auto& settingsManager = core::SettingsManager::getInstance();
    const bool autoLoad = settingsManager.get<bool>("startup.autoLoadLastProject", false);
    if (!m_startupFile.isEmpty()) {
        // The file of the command line takes the place of the last book
        logger.info("Opening the file of the command line: {}", m_startupFile.toStdString());
        QTimer::singleShot(START_DELAY_MS, this,
                           [this, file = m_startupFile]() { openRecentBook(file); });
    } else if (autoLoad) {
        // The books of the last work, or the book opened last (not one created or imported
        // without opening since): the first one here, each other one in a window of its own,
        // so that the one in front last comes to the front
        const QStringList books = core::RecentBooksManager::getInstance().booksToOpenAtStart();
        if (!books.isEmpty()) {
            logger.info("Auto-loading the books of the last work: {}", books.size());
            // Use QTimer::singleShot to defer opening after window is fully shown
            QTimer::singleShot(START_DELAY_MS, this, [this, books]() {
                openRecentBook(books.first());
                for (qsizetype i = 1; i < books.size(); ++i) {
                    openBookInNewWindow(books.at(i));
                }
            });
        }
    }
}

} // namespace kalahari::gui
