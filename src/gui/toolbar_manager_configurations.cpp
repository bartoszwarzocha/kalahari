// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file toolbar_manager_configurations.cpp
/// @brief ToolbarManager: the customized toolbars saved and loaded, with the commands added to
///        the built-in toolbars, or moved on them, since the writer customized them

#include "kalahari/gui/toolbar_manager.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include <algorithm>
#include <array>
#include <span>
#include <string>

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
    {.toolbar = "file", .command = "file.open.file", .version = 1},
    {.toolbar = "file", .command = "file.saveAll", .version = 1},
    {.toolbar = "quickActions", .command = "file.open.file", .version = 1},
    {.toolbar = "quickActions", .command = "file.saveAs", .version = 1},
    {.toolbar = "quickActions", .command = "file.close", .version = 1},
    {.toolbar = "views", .command = "view.showFormattingMarks", .version = 3},
    {.toolbar = "view", .command = "view.paragraph", .version = 4},
    {.toolbar = "quickActions", .command = "file.saveVersion", .version = 5},
    {.toolbar = "quickActions", .command = "file.versionHistory", .version = 5},
    {.toolbar = "views", .command = "view.marginNumbers.lines", .version = 6},
    {.toolbar = "views", .command = "view.marginNumbers.paragraphs", .version = 6},
    {.toolbar = "view", .command = "view.statistics", .version = 7},
    {.toolbar = "views", .command = "view.repetitionMarks", .version = 8},
    {.toolbar = "insert", .command = "insert.specialChar", .version = 9},
    {.toolbar = "view", .command = "view.footnotes", .version = 10},
    {.toolbar = "insert", .command = "insert.caption", .version = 10},
    {.toolbar = "insert", .command = "insert.crossReference", .version = 10},
    {.toolbar = "insert", .command = "insert.figureList", .version = 10},
    {.toolbar = "insert", .command = "insert.endnote", .version = 10},
    {.toolbar = "insert", .command = "insert.annotation", .version = 10},
    {.toolbar = "insert", .command = "insert.comment", .version = 10},
    {.toolbar = "insert", .command = "insert.todo", .version = 10},
    {.toolbar = "insert", .command = "insert.note", .version = 10},
    {.toolbar = "insert", .command = "insert.quickCharacter", .version = 10},
    {.toolbar = "insert", .command = "insert.noBreakSpace", .version = 10},
    {.toolbar = "insert", .command = "insert.nonBreakingHyphen", .version = 10},
    {.toolbar = "insert", .command = "insert.optionalHyphen", .version = 10},
    {.toolbar = "insert", .command = "insert.enDash", .version = 10},
    {.toolbar = "insert", .command = "insert.emDash", .version = 10},
    {.toolbar = "insert", .command = "insert.quickInsert", .version = 10},
    {.toolbar = "insert", .command = "insert.clipping", .version = 10},
    {.toolbar = "insert", .command = "insert.dateTime", .version = 10},
    {.toolbar = "insert", .command = "insert.field", .version = 10},
    {.toolbar = "insert", .command = "insert.horizontalLine", .version = 10},
    {.toolbar = "insert", .command = "insert.sceneBreak", .version = 10},
    {.toolbar = "insert", .command = "insert.pageBreak", .version = 10},
    {.toolbar = "book", .command = "view.plotBoard", .version = 11},
    {.toolbar = "view", .command = "view.figures", .version = 12},
    {.toolbar = "stats", .command = "tools.writingSchedule", .version = 13},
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
    {.toolbar = "file",
     .commands = {"file.new", "file.open.file", "file.new.project", "file.open"},
     .version = 2},
    {.toolbar = "quickActions",
     .commands = {"file.new", "file.open.file", "file.new.project", "file.open"},
     .version = 2},
}};

/// The version of the changes of ADDED_COMMANDS and MOVED_COMMANDS: of the last one
constexpr int CHANGED_COMMANDS_VERSION = 13;

/// The setting with the version of the changes that the saved toolbars have
constexpr const char* CHANGED_COMMANDS_SETTING = "toolbars.addedCommands";

/// The setting with the toolbars that the writer customized and made
constexpr const char* CONFIGURATIONS_SETTING = "toolbars.configurations";

/// The texts of the JSON array @p value: the commands of a toolbar
QStringList commandsIn(const QJsonValue& value) {
    QStringList commands;
    for (const auto& command : value.toArray()) {
        commands << command.toString();
    }
    return commands;
}

/// Those of @p order that @p commands has, in the order of @p order
QStringList presentIn(const QStringList& commands, std::span<const char* const> order) {
    QStringList present;
    for (const char* command : order) {
        if (commands.contains(QLatin1String(command))) {
            present.append(QString::fromLatin1(command));
        }
    }
    return present;
}

/// Puts @p ordered, commands of @p commands, in their order in the places that they have in
/// @p commands; true when that changed anything
bool putInOrder(QStringList& commands, const QStringList& ordered) {
    QList<qsizetype> places;
    for (const QString& command : ordered) {
        places.append(commands.indexOf(command));
    }
    std::ranges::sort(places);
    bool changed = false;
    for (qsizetype i = 0; i < places.size(); ++i) {
        if (commands.at(places.at(i)) != ordered.at(i)) {
            commands[places.at(i)] = ordered.at(i);
            changed = true;
        }
    }
    return changed;
}

}  // namespace

void ToolbarManager::loadConfigurations() {
    auto& settings = core::SettingsManager::getInstance();
    const QJsonObject root =
        QJsonDocument::fromJson(
            QByteArray::fromStdString(settings.get<std::string>(CONFIGURATIONS_SETTING)))
            .object();

    // The built-in toolbars that the writer customized
    const QJsonObject builtIn = root.value(QLatin1String("builtIn")).toObject();
    for (auto it = builtIn.begin(); it != builtIn.end(); ++it) {
        if (it.value().isArray()) {
            m_toolbarCommands[it.key()] = commandsIn(it.value());
        }
    }

    // The writer's own toolbars
    const QJsonObject userToolbars = root.value(QLatin1String("userToolbars")).toObject();
    for (auto it = userToolbars.begin(); it != userToolbars.end(); ++it) {
        if (it.value().isObject()) {
            const QJsonObject toolbar = it.value().toObject();
            m_userToolbarNames[it.key()] = toolbar.value(QLatin1String("name")).toString();
            m_toolbarCommands[it.key()] = commandsIn(toolbar.value(QLatin1String("commands")));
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

    core::Logger::getInstance().debug("ToolbarManager: Loaded {} toolbar configurations",
                                      m_toolbarCommands.size());
}

void ToolbarManager::saveConfigurations() {
    QJsonObject root;

    // The built-in toolbars that differ from their defaults
    QJsonObject builtIn;
    for (auto it = m_defaultConfigs.constBegin(); it != m_defaultConfigs.constEnd(); ++it) {
        const QString& id = it.key();
        if (m_toolbarCommands.contains(id) && m_toolbarCommands.value(id) != it.value()) {
            builtIn[id] = QJsonArray::fromStringList(m_toolbarCommands.value(id));
        }
    }
    if (!builtIn.isEmpty()) {
        root[QLatin1String("builtIn")] = builtIn;
    }

    // The writer's own toolbars
    QJsonObject userToolbars;
    for (auto it = m_userToolbarNames.constBegin(); it != m_userToolbarNames.constEnd(); ++it) {
        QJsonObject toolbar;
        toolbar[QLatin1String("name")] = it.value();
        toolbar[QLatin1String("commands")] =
            QJsonArray::fromStringList(m_toolbarCommands.value(it.key()));
        userToolbars[it.key()] = toolbar;
    }
    if (!userToolbars.isEmpty()) {
        root[QLatin1String("userToolbars")] = userToolbars;
    }

    auto& settings = core::SettingsManager::getInstance();
    settings.set<std::string>(CONFIGURATIONS_SETTING,
                              QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString());
    // The saved toolbars have the commands added and moved so far, or the writer changed them
    settings.set<int>(CHANGED_COMMANDS_SETTING, CHANGED_COMMANDS_VERSION);
    settings.save();

    core::Logger::getInstance().debug("ToolbarManager: Saved toolbar configurations");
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
        const QStringList ordered = presentIn(*commands, entry.commands);
        if (putInOrder(*commands, ordered)) {
            moved = true;
            core::Logger::getInstance().info(
                "ToolbarManager: New order of '{}' on the toolbar '{}'",
                ordered.join(QStringLiteral(", ")).toStdString(), entry.toolbar);
        }
    }
    return moved;
}

} // namespace kalahari::gui
