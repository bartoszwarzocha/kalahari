// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file diagnostic_menus.h
/// @brief The items of the Diagnostics and Dev Tools menus
///
/// The menus of the diagnostic and the dev mode (DiagnosticController) are filled here, so
/// that the tests check their access keys without the tools they run.

#ifndef KALAHARI_GUI_DIAGNOSTIC_MENUS_H
#define KALAHARI_GUI_DIAGNOSTIC_MENUS_H

#include <QString>

#include <functional>

class QMenu;
class QObject;

namespace kalahari::gui {

/// @brief What an item of a developer menu runs
enum class DiagnosticTool {
    SystemInfo,                 ///< Diagnostics > System Information
    QtEnvironment,              ///< Diagnostics > Qt Environment
    FileSystemCheck,            ///< Diagnostics > File System Check
    SettingsDump,               ///< Diagnostics > Settings Dump
    MemoryStats,                ///< Diagnostics > Memory Statistics
    OpenDocsStats,              ///< Diagnostics > Open Documents Statistics
    LoggerTest,                 ///< Diagnostics > Logger Test
    EventBusTest,               ///< Diagnostics > Event Bus Test
    PluginCheck,                ///< Diagnostics > Plugin Manager Check
    CommandRegistryDump,        ///< Diagnostics > Command Registry Dump
    PythonEnvironment,          ///< Diagnostics > Python Environment
    PythonImportTest,           ///< Diagnostics > Python Import Test
    PythonMemoryTest,           ///< Diagnostics > Python Memory Test
    EmbeddedInterpreterStatus,  ///< Diagnostics > Embedded Interpreter Status
    PerformanceBenchmark,       ///< Diagnostics > Performance Benchmark
    RenderStats,                ///< Diagnostics > Render Statistics
    ClearLog,                   ///< Diagnostics > Clear Log
    ForceCrash,                 ///< In a debug build only
    MemoryLeakTest,             ///< In a debug build only
    IconDownloader,             ///< Dev Tools > Icon Downloader
};

/// @brief Runs the tool of a chosen item
using DiagnosticToolRunner = std::function<void(DiagnosticTool)>;

/// @brief The title of the Diagnostics menu, with its access key
[[nodiscard]] QString diagnosticsMenuTitle();

/// @brief The title of the Dev Tools menu, with its access key
[[nodiscard]] QString devToolsMenuTitle();

/// @brief Fill the Diagnostics menu
/// @param menu The menu
/// @param debugTools Also the tools of a debug build (a crash, a memory leak)
/// @param receiver The object the items' signals are connected through (gone with it)
/// @param run Runs the tool of a chosen item
void fillDiagnosticsMenu(QMenu* menu, bool debugTools, QObject* receiver,
                         const DiagnosticToolRunner& run);

/// @brief Fill the Dev Tools menu
/// @param menu The menu
/// @param receiver The object the items' signals are connected through (gone with it)
/// @param run Runs the tool of a chosen item
void fillDevToolsMenu(QMenu* menu, QObject* receiver, const DiagnosticToolRunner& run);

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_DIAGNOSTIC_MENUS_H
