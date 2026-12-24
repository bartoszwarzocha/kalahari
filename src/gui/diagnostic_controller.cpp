// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file diagnostic_controller.cpp
/// @brief Controller for diagnostic and dev mode functionality
///
/// Extracted from MainWindow as part of OpenSpec #00038 refactoring.

#include "kalahari/gui/diagnostic_controller.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/settings_schema.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_benchmark.h"
#include "kalahari/gui/diagnostic_menus.h"
#include "kalahari/gui/dialogs/icon_downloader_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/progress_dialog.h"
#include "kalahari/gui/main_window.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/log_panel.h"

#include <nlohmann/json_fwd.hpp>
#include <spdlog/common.h>

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QDockWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QStatusBar>
#include <QSysInfo>

#include <cstdlib>

#ifdef _DEBUG
#include <cstddef>
#endif


namespace kalahari::gui {

namespace {

/// @brief How long the status bar shows a message, in milliseconds: most of them; that
/// something was written to the log (shorter); that the benchmark is done (longer, to find
/// the log)
constexpr int MESSAGE_MS = 3000;
constexpr int LOGGED_MESSAGE_MS = 2000;
constexpr int BENCHMARK_MESSAGE_MS = 5000;

/// @brief The runs of the benchmark of the editor (fewer than its default, to be done soon),
/// and those before them that are not measured
constexpr int BENCHMARK_ITERATIONS = 500;
constexpr int BENCHMARK_WARMUP_ITERATIONS = 50;

}  // namespace

DiagnosticController::DiagnosticController(QMainWindow* mainWindow,
                                           LogPanel* logPanel,
                                           QDockWidget* logDock,
                                           QStatusBar* statusBar,
                                           QObject* parent)
    : QObject(parent)
    , m_mainWindow(mainWindow)
    , m_logPanel(logPanel)
    , m_logDock(logDock)
    , m_statusBar(statusBar)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("DiagnosticController created");
}

// =============================================================================
// Diagnostic Mode
// =============================================================================

void DiagnosticController::enableDiagnosticMode() {
    auto& logger = core::Logger::getInstance();
    logger.info("Enabling diagnostic mode");

    m_diagnosticMode = true;
    createDiagnosticMenu();

    // Set Logger level to TRACE to enable ALL log messages (OpenSpec #00024)
    // This must be done BEFORE setDiagnosticMode on LogPanel, otherwise
    // debug/trace messages won't reach the sink
    logger.setLevel(spdlog::level::trace);

    // Show log panel and enable all log levels (OpenSpec #00024)
    if (m_logPanel != nullptr) {
        m_logPanel->setDiagnosticMode(true);
    }
    if (m_logDock != nullptr) {
        m_logDock->show();
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Diagnostic mode enabled"), MESSAGE_MS);
    }

    emit diagnosticModeChanged(true);
}

void DiagnosticController::disableDiagnosticMode() {
    auto& logger = core::Logger::getInstance();
    logger.info("Disabling diagnostic mode");

    removeDiagnosticMenu();
    m_diagnosticMode = false;

    // Only restore log level and hide panel if dev mode is also disabled
    if (!m_devMode) {
        // Restore Logger level based on build type (OpenSpec #00024)
#ifdef NDEBUG
        logger.setLevel(spdlog::level::info);   // Release: info and above
#else
        logger.setLevel(spdlog::level::debug);  // Debug: debug and above
#endif

        // Hide log panel and filter to INFO+ only (OpenSpec #00024)
        if (m_logPanel != nullptr) {
            m_logPanel->setDiagnosticMode(false);
        }
        if (m_logDock != nullptr) {
            m_logDock->hide();
        }
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Diagnostic mode disabled"), MESSAGE_MS);
    }

    emit diagnosticModeChanged(false);
}

void DiagnosticController::onDiagModeChanged(bool enabled) {
    if (enabled) {
        enableDiagnosticMode();
    } else {
        disableDiagnosticMode();
    }
}

void DiagnosticController::createDiagnosticMenu() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating Diagnostics menu");

    // Don't create if already exists
    if (m_diagnosticMenu != nullptr) {
        logger.warn("Diagnostics menu already exists");
        return;
    }

    if (m_mainWindow == nullptr) {
        logger.error("Cannot create Diagnostics menu: mainWindow is null");
        return;
    }

    // Create menu (inserted between Help and existing menus)
    m_diagnosticMenu = m_mainWindow->menuBar()->addMenu(diagnosticsMenuTitle());
#ifdef _DEBUG
    constexpr bool debugTools = true;
#else
    constexpr bool debugTools = false;
#endif
    fillDiagnosticsMenu(m_diagnosticMenu, debugTools, this,
                        [this](DiagnosticTool tool) { runTool(tool); });

    logger.debug("Diagnostics menu created successfully with 18 tools");
}

void DiagnosticController::removeDiagnosticMenu() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Removing Diagnostics menu");

    if (m_diagnosticMenu == nullptr) {
        logger.debug("Diagnostics menu doesn't exist, nothing to remove");
        return;
    }

    if (m_mainWindow == nullptr) {
        logger.error("Cannot remove Diagnostics menu: mainWindow is null");
        return;
    }

    // Remove from menu bar
    m_mainWindow->menuBar()->removeAction(m_diagnosticMenu->menuAction());

    // Delete menu
    delete m_diagnosticMenu;
    m_diagnosticMenu = nullptr;

    logger.debug("Diagnostics menu removed successfully");
}

// =============================================================================
// Diagnostic Tool Implementations
// =============================================================================

void DiagnosticController::onDiagSystemInfo() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: System Information ===");
    logger.info("OS: {}", QSysInfo::prettyProductName().toStdString());
    logger.info("Kernel: {}", QSysInfo::kernelType().toStdString() + " " + QSysInfo::kernelVersion().toStdString());
    logger.info("CPU Architecture: {}", QSysInfo::currentCpuArchitecture().toStdString());
    logger.info("Build ABI: {}", QSysInfo::buildAbi().toStdString());
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("System information logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagQtEnvironment() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Qt Environment ===");
    logger.info("Qt Version: {}", qVersion());
    logger.info("Qt Build Mode: {}",
#ifdef QT_DEBUG
        "Debug"
#else
        "Release"
#endif
    );
    logger.info("Application: {} {}",
        QCoreApplication::applicationName().toStdString(),
        QCoreApplication::applicationVersion().toStdString());
    logger.info("Organization: {}", QCoreApplication::organizationName().toStdString());
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Qt environment logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagFileSystemCheck() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: File System Check ===");
    logger.info("Working Directory: {}", QDir::currentPath().toStdString());
    logger.info("Application Path: {}", QCoreApplication::applicationDirPath().toStdString());
    logger.info("Temp Path: {}", QDir::tempPath().toStdString());
    logger.info("Home Path: {}", QDir::homePath().toStdString());
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("File system check logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagSettingsDump() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Settings Dump ===");
    auto& settings = core::SettingsManager::getInstance();
    logger.info("Theme: {}", settings.getTheme());
    logger.info("Language: {}", settings.getLanguage());
    // Every editor setting: stored, or the default of the settings schema
    for (const auto& [key, defaultValue] : core::settings_schema::defaults()) {
        if (key.starts_with("editor.")) {
            logger.info("{}: {}", key, settings.get<nlohmann::json>(key, defaultValue).dump());
        }
    }
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Settings dumped to log"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagMemoryStats() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Memory Statistics ===");
    logger.info("NOTE: Detailed memory stats require platform-specific code");
    logger.info("Memory statistics logged (basic info only)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Memory statistics logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagOpenDocsStats() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Open Documents Statistics ===");
    logger.info("NOTE: Document statistics require MainWindow access");
    logger.info("Open documents statistics logged (basic info only)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Document statistics logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagLoggerTest() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Logger Test ===");
    logger.debug("DEBUG level message");
    logger.info("INFO level message");
    logger.warn("WARN level message");
    logger.error("ERROR level message");
    logger.critical("CRITICAL level message");
    logger.info("Logger test complete - check Log Panel for all levels");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Logger test complete"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagEventBusTest() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Event Bus Test ===");
    logger.info("NOTE: Event Bus implementation pending (Phase 1)");
    logger.info("Event Bus test will be implemented when Event Bus is ready");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Event Bus test logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagPluginCheck() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Plugin Manager Check ===");
    logger.info("NOTE: Plugin Manager implementation pending (Phase 2)");
    logger.info("Plugin check will be implemented when Plugin Manager is ready");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Plugin check logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagCommandRegistryDump() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Command Registry Dump ===");
    logger.info("NOTE: CommandRegistry::dump() not yet implemented");
    logger.info("Command Registry diagnostic will be enhanced in future");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Command Registry dump logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagPythonEnvironment() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Python Environment ===");
    logger.info("NOTE: Python environment check requires pybind11 integration");
    logger.info("This diagnostic will be implemented in Phase 2 (Plugin System)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Python environment check logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagPythonImportTest() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Python Import Test ===");
    logger.info("NOTE: Python import test requires embedded interpreter");
    logger.info("This diagnostic will be implemented in Phase 2 (Plugin System)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Python import test logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagPythonMemoryTest() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Python Memory Test ===");
    logger.info("NOTE: Python memory test requires embedded interpreter");
    logger.info("This diagnostic will be implemented in Phase 2 (Plugin System)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Python memory test logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagEmbeddedInterpreterStatus() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Embedded Interpreter Status ===");
    logger.info("NOTE: Embedded interpreter check requires pybind11 integration");
    logger.info("This diagnostic will be implemented in Phase 2 (Plugin System)");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Interpreter status logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagPerformanceBenchmark() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Performance Benchmark ===");

    // Get current editor through MainWindow
    auto* mainWindow = qobject_cast<MainWindow*>(m_mainWindow);
    if (mainWindow == nullptr) {
        logger.error("Cannot run benchmark: MainWindow not available");
        if (m_statusBar != nullptr) {
            m_statusBar->showMessage(tr("Benchmark failed: No main window"), MESSAGE_MS);
        }
        return;
    }

    EditorPanel* editorPanel = mainWindow->getCurrentEditor();
    if (editorPanel == nullptr) {
        logger.error("Cannot run benchmark: No editor open");
        dialogs::MessageDialog::warning(m_mainWindow, tr("Benchmark"),
            tr("Please open a document before running the benchmark."));
        return;
    }

    editor::BookEditor* bookEditor = editorPanel->getBookEditor();
    if (bookEditor == nullptr) {
        logger.error("Cannot run benchmark: BookEditor not available");
        dialogs::MessageDialog::warning(m_mainWindow, tr("Benchmark"),
            tr("BookEditor not available."));
        return;
    }

    // Confirm benchmark will modify document temporarily
    const bool run = dialogs::MessageDialog::confirm(m_mainWindow, tr("Editor Benchmark"),
        tr("This benchmark will temporarily modify the editor content.\n"
           "The original content will NOT be preserved."),
        tr("&Run Benchmark"), dialogs::MessageDialog::Kind::Warning,
        dialogs::MessageDialog::DefaultButton::Cancel);

    if (!run) {
        logger.info("Benchmark cancelled by user");
        return;
    }

    // Create and run benchmark
    editor::EditorBenchmark benchmark(bookEditor, this);
    benchmark.setIterations(BENCHMARK_ITERATIONS);
    benchmark.setWarmupIterations(BENCHMARK_WARMUP_ITERATIONS);

    // Show progress dialog
    // The benchmark cannot stop halfway: its dialog has no Cancel
    dialogs::ProgressDialog progress(tr("Editor Benchmark"), tr("Running Editor Benchmark..."),
                                     m_mainWindow);
    progress.setCancelVisible(false);
    progress.show();

    // Connect progress signal
    connect(&benchmark, &editor::EditorBenchmark::progressUpdated,
            [&progress](int current, int total) {
                progress.setRange(0, total);
                progress.setValue(current);
            });

    // Run all benchmarks
    logger.info("Starting editor performance benchmarks...");
    progress.setValue(0);

    auto results = benchmark.runAll();

    progress.close();

    // Show summary in message box
    QString summary = tr("Editor Benchmark Results\n\n");
    for (const auto& result : results) {
        const double refOps = editor::EditorBenchmark::referenceOpsPerSecond(result.name);
        QString status;
        if (refOps > 0) {
            const double ratio = result.opsPerSecond / refOps;
            if (ratio >= 1.0) {
                status = QString(" [OK: %1x]").arg(ratio, 0, 'f', 1);
            } else {
                status = QString(" [SLOW: %1x]").arg(ratio, 0, 'f', 2);
            }
        }
        summary += QString("%1: %2 ops/sec%3\n")
            .arg(result.name)
            .arg(result.opsPerSecond, 0, 'f', 0)
            .arg(status);
    }
    summary += tr("\nDetails logged to Log Panel.");

    dialogs::MessageDialog::information(m_mainWindow, tr("Benchmark Complete"), summary);

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Performance benchmark complete - see log"),
                                 BENCHMARK_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagRenderStats() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Render Statistics ===");
    logger.info("NOTE: Render statistics require Qt rendering metrics");
    logger.info("This diagnostic will show FPS, paint events, update regions, etc.");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Render statistics logged"), LOGGED_MESSAGE_MS);
    }
}

void DiagnosticController::onDiagClearLog() {
    auto& logger = core::Logger::getInstance();
    logger.info("=== DIAGNOSTIC: Clear Log ===");

    // Clear log panel
    if (m_logPanel != nullptr) {
        m_logPanel->clear();
        logger.info("Log Panel cleared");
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Log cleared"), LOGGED_MESSAGE_MS);
    }
}

#ifdef _DEBUG
void DiagnosticController::onDiagForceCrash() {
    auto& logger = core::Logger::getInstance();
    logger.critical("=== DIAGNOSTIC: Force Crash (Debug Only) ===");
    logger.critical("User requested application crash - SIMULATING CRITICAL ERROR");

    // Show confirmation
    const bool crash = dialogs::MessageDialog::confirm(m_mainWindow,
        tr("Force Crash"),
        tr("This will IMMEDIATELY crash the application!\n\n"
           "All unsaved work will be LOST."),
        tr("&Crash Now"), dialogs::MessageDialog::Kind::Error,
        dialogs::MessageDialog::DefaultButton::Cancel);

    if (crash) {
        logger.critical("Crashing application NOW!");
        std::abort();  // Immediate crash
    } else {
        logger.info("Crash cancelled by user");
        if (m_statusBar != nullptr) {
            m_statusBar->showMessage(tr("Crash cancelled"), LOGGED_MESSAGE_MS);
        }
    }
}

// The leak is what the test makes (docs/QUALITY_GATE.md)
// NOLINTBEGIN(clang-analyzer-cplusplus.NewDeleteLeaks)
void DiagnosticController::onDiagMemoryLeakTest() {
    auto& logger = core::Logger::getInstance();
    logger.warn("=== DIAGNOSTIC: Memory Leak Test (Debug Only) ===");

    // Intentionally leak memory for testing
    const size_t leakSize = 1024 * 1024;  // 1 MB
    char* leak = new char[leakSize];
    (void)leak;  // Suppress unused variable warning

    logger.warn("Leaked {} bytes of memory (intentional)", leakSize);
    logger.info("Use Valgrind/AddressSanitizer to detect this leak");
    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Memory leak created (1 MB)"), MESSAGE_MS);
    }
}
// NOLINTEND(clang-analyzer-cplusplus.NewDeleteLeaks)
#endif

// =============================================================================
// Dev Tools Mode
// =============================================================================

void DiagnosticController::enableDevMode() {
    auto& logger = core::Logger::getInstance();
    logger.info("Enabling dev mode");

    m_devMode = true;
    createDevToolsMenu();

    // Dev mode also enables full logging like diagnostic mode (OpenSpec #00024)
    logger.setLevel(spdlog::level::trace);

    // Show log panel and enable all log levels
    if (m_logPanel != nullptr) {
        m_logPanel->setDiagnosticMode(true);
    }
    if (m_logDock != nullptr) {
        m_logDock->show();
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Dev mode enabled"), MESSAGE_MS);
    }

    emit devModeChanged(true);
}

void DiagnosticController::disableDevMode() {
    auto& logger = core::Logger::getInstance();
    logger.info("Disabling dev mode");

    m_devMode = false;
    removeDevToolsMenu();

    // Only restore log level and hide panel if diagnostic mode is also disabled
    if (!m_diagnosticMode) {
        // Restore Logger level based on build type (OpenSpec #00024)
#ifdef NDEBUG
        logger.setLevel(spdlog::level::info);   // Release: info and above
#else
        logger.setLevel(spdlog::level::debug);  // Debug: debug and above
#endif

        // Hide log panel and filter to INFO+ only
        if (m_logPanel != nullptr) {
            m_logPanel->setDiagnosticMode(false);
        }
        if (m_logDock != nullptr) {
            m_logDock->hide();
        }
    }

    if (m_statusBar != nullptr) {
        m_statusBar->showMessage(tr("Dev mode disabled"), MESSAGE_MS);
    }

    emit devModeChanged(false);
}

void DiagnosticController::createDevToolsMenu() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating Dev Tools menu");

    // Don't create if already exists
    if (m_devToolsMenu != nullptr) {
        logger.warn("Dev Tools menu already exists");
        return;
    }

    if (m_mainWindow == nullptr) {
        logger.error("Cannot create Dev Tools menu: mainWindow is null");
        return;
    }

    // Create menu (inserted before Help menu)
    m_devToolsMenu = m_mainWindow->menuBar()->addMenu(devToolsMenuTitle());
    fillDevToolsMenu(m_devToolsMenu, this, [this](DiagnosticTool tool) { runTool(tool); });

    logger.info("Dev Tools menu created");
}

void DiagnosticController::removeDevToolsMenu() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Removing Dev Tools menu");

    if (m_devToolsMenu == nullptr) {
        logger.debug("Dev Tools menu doesn't exist, nothing to remove");
        return;
    }

    if (m_mainWindow == nullptr) {
        logger.error("Cannot remove Dev Tools menu: mainWindow is null");
        return;
    }

    // Remove from menu bar
    m_mainWindow->menuBar()->removeAction(m_devToolsMenu->menuAction());

    // Delete menu
    delete m_devToolsMenu;
    m_devToolsMenu = nullptr;

    logger.info("Dev Tools menu removed");
}

void DiagnosticController::runTool(DiagnosticTool tool) {
    switch (tool) {
    case DiagnosticTool::SystemInfo: onDiagSystemInfo(); break;
    case DiagnosticTool::QtEnvironment: onDiagQtEnvironment(); break;
    case DiagnosticTool::FileSystemCheck: onDiagFileSystemCheck(); break;
    case DiagnosticTool::SettingsDump: onDiagSettingsDump(); break;
    case DiagnosticTool::MemoryStats: onDiagMemoryStats(); break;
    case DiagnosticTool::OpenDocsStats: onDiagOpenDocsStats(); break;
    case DiagnosticTool::LoggerTest: onDiagLoggerTest(); break;
    case DiagnosticTool::EventBusTest: onDiagEventBusTest(); break;
    case DiagnosticTool::PluginCheck: onDiagPluginCheck(); break;
    case DiagnosticTool::CommandRegistryDump: onDiagCommandRegistryDump(); break;
    case DiagnosticTool::PythonEnvironment: onDiagPythonEnvironment(); break;
    case DiagnosticTool::PythonImportTest: onDiagPythonImportTest(); break;
    case DiagnosticTool::PythonMemoryTest: onDiagPythonMemoryTest(); break;
    case DiagnosticTool::EmbeddedInterpreterStatus: onDiagEmbeddedInterpreterStatus(); break;
    case DiagnosticTool::PerformanceBenchmark: onDiagPerformanceBenchmark(); break;
    case DiagnosticTool::RenderStats: onDiagRenderStats(); break;
    case DiagnosticTool::ClearLog: onDiagClearLog(); break;
#ifdef _DEBUG
    case DiagnosticTool::ForceCrash: onDiagForceCrash(); break;
    case DiagnosticTool::MemoryLeakTest: onDiagMemoryLeakTest(); break;
#else
    case DiagnosticTool::ForceCrash:
    case DiagnosticTool::MemoryLeakTest:
        break;  // tools of a debug build, not in the menu of this one
#endif
    case DiagnosticTool::IconDownloader: onDevToolsIconDownloader(); break;
    }
}

// =============================================================================
// Dev Tools Implementations
// =============================================================================

void DiagnosticController::onDevToolsIconDownloader() {
    auto& logger = core::Logger::getInstance();
    logger.info("Opening Icon Downloader dialog");

    IconDownloaderDialog dialog(m_mainWindow);
    dialog.exec();

    logger.info("Icon Downloader dialog closed");
}

} // namespace kalahari::gui
