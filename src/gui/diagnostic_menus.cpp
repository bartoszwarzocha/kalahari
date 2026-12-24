// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file diagnostic_menus.cpp
/// @brief The items of the Diagnostics and Dev Tools menus

#include "kalahari/gui/diagnostic_menus.h"

#include <QAction>
#include <QCoreApplication>
#include <QMenu>

#include <vector>

namespace kalahari::gui {

namespace {

/// The texts are DiagnosticController's, as before they were moved here
constexpr const char* CONTEXT = "kalahari::gui::DiagnosticController";

struct Item {
    DiagnosticTool tool;
    const char* text;  ///< With its access key, unique in the menu (test_menu_access_keys)
};

/// Items in groups, a separator between two
using Groups = std::vector<std::vector<Item>>;

const Groups& diagnosticsGroups() {
    static const Groups groups = {
        {{.tool = DiagnosticTool::SystemInfo,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&System Information")},
         {.tool = DiagnosticTool::QtEnvironment,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&Qt Environment")},
         {.tool = DiagnosticTool::FileSystemCheck,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&File System Check")}},
        {{.tool = DiagnosticTool::SettingsDump,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "Settings &Dump")},
         {.tool = DiagnosticTool::MemoryStats,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&Memory Statistics")},
         {.tool = DiagnosticTool::OpenDocsStats,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "&Open Documents Statistics")}},
        {{.tool = DiagnosticTool::LoggerTest,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&Logger Test")},
         {.tool = DiagnosticTool::EventBusTest,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&Event Bus Test")},
         {.tool = DiagnosticTool::PluginCheck,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "&Plugin Manager Check")},
         {.tool = DiagnosticTool::CommandRegistryDump,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "Command &Registry Dump")}},
        {{.tool = DiagnosticTool::PythonEnvironment,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "P&ython Environment")},
         {.tool = DiagnosticTool::PythonImportTest,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "Python &Import Test")},
         {.tool = DiagnosticTool::PythonMemoryTest,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "Python Memory &Test")},
         {.tool = DiagnosticTool::EmbeddedInterpreterStatus,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "Em&bedded Interpreter Status")}},
        {{.tool = DiagnosticTool::PerformanceBenchmark,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "Performance Be&nchmark")},
         {.tool = DiagnosticTool::RenderStats,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "Render St&atistics")}},
        {{.tool = DiagnosticTool::ClearLog,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController", "&Clear Log")}},
    };
    return groups;
}

const Groups& debugGroups() {
    static const Groups groups = {
        {{.tool = DiagnosticTool::ForceCrash,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "Force Cras&h (Debug Only)")},
         {.tool = DiagnosticTool::MemoryLeakTest,
          .text = QT_TRANSLATE_NOOP("kalahari::gui::DiagnosticController",
                                    "Memory Lea&k Test (Debug Only)")}},
    };
    return groups;
}

void addGroups(QMenu* menu, const Groups& groups, QObject* receiver,
               const DiagnosticToolRunner& run) {
    for (const auto& group : groups) {
        if (!menu->isEmpty()) {
            menu->addSeparator();
        }
        for (const Item& item : group) {
            QAction* action = menu->addAction(QCoreApplication::translate(CONTEXT, item.text));
            QObject::connect(action, &QAction::triggered, receiver,
                             [run, tool = item.tool]() { run(tool); });
        }
    }
}

}  // namespace

QString diagnosticsMenuTitle() {
    return QCoreApplication::translate("kalahari::gui::DiagnosticController", "Dia&gnostics");
}

QString devToolsMenuTitle() {
    return QCoreApplication::translate("kalahari::gui::DiagnosticController", "&Dev Tools");
}

void fillDiagnosticsMenu(QMenu* menu, bool debugTools, QObject* receiver,
                         const DiagnosticToolRunner& run) {
    addGroups(menu, diagnosticsGroups(), receiver, run);
    if (debugTools) {
        addGroups(menu, debugGroups(), receiver, run);
    }
}

void fillDevToolsMenu(QMenu* menu, QObject* receiver, const DiagnosticToolRunner& run) {
    QAction* iconDownloader = menu->addAction(QCoreApplication::translate(
        "kalahari::gui::DiagnosticController", "&Icon Downloader"));
    iconDownloader->setToolTip(QCoreApplication::translate(
        "kalahari::gui::DiagnosticController", "Download Material Design icons for the project"));
    QObject::connect(iconDownloader, &QAction::triggered, receiver,
                     [run]() { run(DiagnosticTool::IconDownloader); });
}

} // namespace kalahari::gui
