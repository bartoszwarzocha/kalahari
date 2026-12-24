// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_command_registry.cpp
/// @brief Unit tests for CommandRegistry (Task #00025)
///
/// Tests cover:
/// - Singleton pattern (getInstance returns same instance)
/// - Command registration (registerCommand)
/// - Command retrieval (getCommand)
/// - Command unregistration (unregisterCommand)
/// - Command existence check (isCommandRegistered)
/// - Category filtering (getCommandsByCategory)
/// - All commands retrieval (getAllCommands)
/// - Category listing (getCategories)
/// - Action availability (unimplemented commands are disabled, and say they are in
///   preparation)
/// - The text of a keyboard shortcut (KeyboardShortcut::toString())

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/kalahari_style.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QCoreApplication>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QStatusBar>
#include <QString>

#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

// =============================================================================
// Helper Functions
// =============================================================================

/// @brief Create sample command for testing
Command createTestCommand(const std::string& id, const std::string& category = "Test") {
    Command cmd;
    cmd.id = id;
    cmd.label = "Test Command " + id;
    cmd.tooltip = "Tooltip for " + id;
    cmd.category = category;
    cmd.execute = []() { /* no-op */ };
    return cmd;
}

}  // namespace

// =============================================================================
// Singleton Pattern Tests
// =============================================================================

TEST_CASE("CommandRegistry singleton pattern", "[gui][command][registry][singleton]") {
    SECTION("getInstance returns same instance") {
        CommandRegistry& instance1 = kalahari::test::commands();
        CommandRegistry& instance2 = kalahari::test::commands();

        REQUIRE(&instance1 == &instance2);
    }
}

// =============================================================================
// Registration Tests
// =============================================================================

TEST_CASE("CommandRegistry registration", "[gui][command][registry][registration]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear(); // Start with clean state

    SECTION("registerCommand adds command to registry") {
        const Command cmd = createTestCommand("test.command1");
        registry.registerCommand(cmd);

        REQUIRE(registry.isCommandRegistered("test.command1"));
        REQUIRE(registry.getCommandCount() == 1);
    }

    SECTION("registerCommand with duplicate ID replaces existing") {
        Command cmd1 = createTestCommand("test.command1");
        cmd1.label = "First Label";
        registry.registerCommand(cmd1);

        Command cmd2 = createTestCommand("test.command1");
        cmd2.label = "Second Label";
        registry.registerCommand(cmd2);

        REQUIRE(registry.getCommandCount() == 1);

        const Command* retrieved = registry.getCommand("test.command1");
        REQUIRE(retrieved != nullptr);
        REQUIRE(retrieved->label == "Second Label");
    }

    SECTION("registerCommand with multiple commands") {
        registry.registerCommand(createTestCommand("cmd1", "File"));
        registry.registerCommand(createTestCommand("cmd2", "Edit"));
        registry.registerCommand(createTestCommand("cmd3", "View"));

        REQUIRE(registry.getCommandCount() == 3);
        REQUIRE(registry.isCommandRegistered("cmd1"));
        REQUIRE(registry.isCommandRegistered("cmd2"));
        REQUIRE(registry.isCommandRegistered("cmd3"));
    }

    registry.clear();
}

// =============================================================================
// Unregistration Tests
// =============================================================================

TEST_CASE("CommandRegistry unregistration", "[gui][command][registry][unregistration]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("unregisterCommand removes command from registry") {
        const Command cmd = createTestCommand("test.command1");
        registry.registerCommand(cmd);

        REQUIRE(registry.isCommandRegistered("test.command1"));

        registry.unregisterCommand("test.command1");

        REQUIRE_FALSE(registry.isCommandRegistered("test.command1"));
        REQUIRE(registry.getCommandCount() == 0);
    }

    SECTION("unregisterCommand with non-existent ID is safe") {
        registry.unregisterCommand("non.existent.command");
        // Should not crash or throw
        REQUIRE(registry.getCommandCount() == 0);
    }

    registry.clear();
}

// =============================================================================
// Query Tests
// =============================================================================

TEST_CASE("CommandRegistry command retrieval", "[gui][command][registry][query]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("getCommand returns valid pointer for existing command") {
        Command cmd = createTestCommand("test.command1");
        cmd.label = "Test Label";
        registry.registerCommand(cmd);

        const Command* retrieved = registry.getCommand("test.command1");
        REQUIRE(retrieved != nullptr);
        REQUIRE(retrieved->id == "test.command1");
        REQUIRE(retrieved->label == "Test Label");
    }

    SECTION("getCommand returns nullptr for non-existent command") {
        const Command* retrieved = registry.getCommand("non.existent");
        REQUIRE(retrieved == nullptr);
    }

    SECTION("getCommand non-const allows modification") {
        Command cmd = createTestCommand("test.command1");
        cmd.label = "Original Label";
        registry.registerCommand(cmd);

        Command* retrieved = registry.getCommand("test.command1");
        REQUIRE(retrieved != nullptr);

        retrieved->label = "Modified Label";

        const Command* check = registry.getCommand("test.command1");
        REQUIRE(check->label == "Modified Label");
    }

    registry.clear();
}

TEST_CASE("CommandRegistry category filtering", "[gui][command][registry][category]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("getCommandsByCategory returns commands in category") {
        registry.registerCommand(createTestCommand("file.new", "File"));
        registry.registerCommand(createTestCommand("file.open", "File"));
        registry.registerCommand(createTestCommand("edit.cut", "Edit"));
        registry.registerCommand(createTestCommand("edit.copy", "Edit"));
        registry.registerCommand(createTestCommand("view.zoom", "View"));

        const std::vector<Command> fileCommands = registry.getCommandsByCategory("File");
        REQUIRE(fileCommands.size() == 2);

        const std::vector<Command> editCommands = registry.getCommandsByCategory("Edit");
        REQUIRE(editCommands.size() == 2);

        const std::vector<Command> viewCommands = registry.getCommandsByCategory("View");
        REQUIRE(viewCommands.size() == 1);
    }

    SECTION("getCommandsByCategory returns empty for non-existent category") {
        registry.registerCommand(createTestCommand("test.cmd", "File"));

        const std::vector<Command> result = registry.getCommandsByCategory("NonExistent");
        REQUIRE(result.empty());
    }

    registry.clear();
}

TEST_CASE("CommandRegistry all commands retrieval", "[gui][command][registry][all]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("getAllCommands returns all registered commands") {
        registry.registerCommand(createTestCommand("cmd1", "File"));
        registry.registerCommand(createTestCommand("cmd2", "Edit"));
        registry.registerCommand(createTestCommand("cmd3", "View"));

        const std::vector<Command> allCommands = registry.getAllCommands();
        REQUIRE(allCommands.size() == 3);
    }

    SECTION("getAllCommands returns empty when no commands registered") {
        const std::vector<Command> allCommands = registry.getAllCommands();
        REQUIRE(allCommands.empty());
    }

    registry.clear();
}

TEST_CASE("CommandRegistry category listing", "[gui][command][registry][categories]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("getCategories returns unique sorted categories") {
        registry.registerCommand(createTestCommand("cmd1", "File"));
        registry.registerCommand(createTestCommand("cmd2", "Edit"));
        registry.registerCommand(createTestCommand("cmd3", "View"));
        registry.registerCommand(createTestCommand("cmd4", "File")); // duplicate category
        registry.registerCommand(createTestCommand("cmd5", "Edit")); // duplicate category

        std::vector<std::string> categories = registry.getCategories();

        REQUIRE(categories.size() == 3); // Unique: Edit, File, View

        // Check sorted order
        REQUIRE(categories[0] == "Edit");
        REQUIRE(categories[1] == "File");
        REQUIRE(categories[2] == "View");
    }

    SECTION("getCategories returns empty when no commands registered") {
        const std::vector<std::string> categories = registry.getCategories();
        REQUIRE(categories.empty());
    }

    registry.clear();
}

// =============================================================================
// Utility Tests
// =============================================================================

TEST_CASE("CommandRegistry utility methods", "[gui][command][registry][utility]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("getCommandCount returns correct count") {
        REQUIRE(registry.getCommandCount() == 0);

        registry.registerCommand(createTestCommand("cmd1"));
        REQUIRE(registry.getCommandCount() == 1);

        registry.registerCommand(createTestCommand("cmd2"));
        REQUIRE(registry.getCommandCount() == 2);

        registry.unregisterCommand("cmd1");
        REQUIRE(registry.getCommandCount() == 1);
    }

    SECTION("clear removes all commands") {
        registry.registerCommand(createTestCommand("cmd1"));
        registry.registerCommand(createTestCommand("cmd2"));
        registry.registerCommand(createTestCommand("cmd3"));

        REQUIRE(registry.getCommandCount() == 3);

        registry.clear();

        REQUIRE(registry.getCommandCount() == 0);
        REQUIRE_FALSE(registry.isCommandRegistered("cmd1"));
        REQUIRE_FALSE(registry.isCommandRegistered("cmd2"));
        REQUIRE_FALSE(registry.isCommandRegistered("cmd3"));
    }

    registry.clear();
}

// =============================================================================
// The text of a shortcut
// =============================================================================

TEST_CASE("Keyboard shortcut: its text names the keys as menus show them",
          "[gui][command][shortcuts]") {
    struct Named {
        int key;
        const char* text;
    };
    const std::vector<Named> keys{{.key = Qt::Key_F1, .text = "F1"},
                                  {.key = Qt::Key_F12, .text = "F12"},
                                  {.key = Qt::Key_Return, .text = "Enter"},
                                  {.key = Qt::Key_Enter, .text = "Enter"},
                                  {.key = Qt::Key_Escape, .text = "Esc"},
                                  {.key = Qt::Key_Tab, .text = "Tab"},
                                  {.key = Qt::Key_Backspace, .text = "Backspace"},
                                  {.key = Qt::Key_Delete, .text = "Delete"},
                                  {.key = Qt::Key_Insert, .text = "Insert"},
                                  {.key = Qt::Key_Home, .text = "Home"},
                                  {.key = Qt::Key_End, .text = "End"},
                                  {.key = Qt::Key_PageUp, .text = "PageUp"},
                                  {.key = Qt::Key_PageDown, .text = "PageDown"},
                                  {.key = Qt::Key_Up, .text = "Up"},
                                  {.key = Qt::Key_Down, .text = "Down"},
                                  {.key = Qt::Key_Left, .text = "Left"},
                                  {.key = Qt::Key_Right, .text = "Right"},
                                  {.key = Qt::Key_Space, .text = " "},
                                  {.key = Qt::Key_A, .text = "A"},
                                  {.key = 'a', .text = "A"},
                                  {.key = Qt::Key_AsciiTilde, .text = "~"}};
    for (const Named& named : keys) {
        INFO("key " << named.key);
        CHECK(KeyboardShortcut(named.key).toString() == QString::fromLatin1(named.text));
    }

    // A key without a name of its own: its number
    CHECK(KeyboardShortcut(Qt::Key_Menu).toString() ==
          QStringLiteral("Key%1").arg(static_cast<int>(Qt::Key_Menu)));
    // The modifiers before the key, always in the same order; none without a key
    CHECK(KeyboardShortcut(Qt::Key_S, Qt::MetaModifier | Qt::ShiftModifier | Qt::AltModifier |
                                          Qt::ControlModifier)
              .toString() == QStringLiteral("Ctrl+Alt+Shift+Meta+S"));
    CHECK(KeyboardShortcut().toString().isEmpty());
}

// =============================================================================
// Action Availability Tests
// =============================================================================

TEST_CASE("CommandRegistry disables actions of unimplemented commands", "[gui][command][registry][action]") {
    auto& registry = kalahari::test::commands();
    registry.clear();

    SECTION("command with execute callback has enabled action") {
        registry.registerCommand(createTestCommand("test.implemented"));

        QAction* action = registry.getAction(std::string("test.implemented"));
        REQUIRE(action != nullptr);
        REQUIRE(action->isEnabled());
        REQUIRE(action->toolTip() == QString("Tooltip for test.implemented"));
    }

    SECTION("command without execute callback has disabled action") {
        Command cmd = createTestCommand("test.unimplemented");
        cmd.execute = nullptr;
        registry.registerCommand(cmd);

        QAction* action = registry.getAction(std::string("test.unimplemented"));
        REQUIRE(action != nullptr);
        REQUIRE_FALSE(action->isEnabled());
        // The tooltip and the status bar say it is in preparation, so it does not look broken
        CHECK(action->toolTip() == QString("Tooltip for test.unimplemented (in preparation)"));
        CHECK(action->statusTip() == action->toolTip());
    }

    SECTION("action becomes enabled once execute callback is bound") {
        Command cmd = createTestCommand("test.lateBound");
        cmd.execute = nullptr;
        registry.registerCommand(cmd);

        QAction* action = registry.getAction(std::string("test.lateBound"));
        REQUIRE(action != nullptr);
        REQUIRE_FALSE(action->isEnabled());

        registry.getCommand("test.lateBound")->execute = []() {};
        registry.updateActionState("test.lateBound");

        REQUIRE(action->isEnabled());
        REQUIRE(action->toolTip() == QString("Tooltip for test.lateBound"));
        CHECK(action->statusTip().isEmpty());
    }

    SECTION("tooltip equal to the label is not set explicitly") {
        Command cmd = createTestCommand("test.labelTooltip");
        cmd.tooltip = cmd.label;
        registry.registerCommand(cmd);

        QAction* action = registry.getAction(std::string("test.labelTooltip"));
        REQUIRE(action != nullptr);
        REQUIRE(action->isEnabled());
        // QAction falls back to its text, which toolbars show; menus show nothing extra
        REQUIRE(action->toolTip() == QString("Test Command test.labelTooltip"));
    }

    SECTION("literal ampersand in the label is not a mnemonic") {
        Command cmd = createTestCommand("test.ampersand");
        cmd.label = "Date & Time";
        cmd.tooltip = cmd.label;
        registry.registerCommand(cmd);

        QAction* action = registry.getAction(std::string("test.ampersand"));
        REQUIRE(action != nullptr);
        REQUIRE(action->text() == QString("Date && Time"));
        REQUIRE(action->iconText() == QString("Date & Time"));
        REQUIRE(action->toolTip() == QString("Date & Time"));
    }

    SECTION("isEnabled callback still disables an implemented command") {
        Command cmd = createTestCommand("test.disabled");
        cmd.isEnabled = []() { return false; };
        registry.registerCommand(cmd);

        QAction* action = registry.getAction(std::string("test.disabled"));
        REQUIRE(action != nullptr);
        REQUIRE_FALSE(action->isEnabled());
        REQUIRE(action->toolTip() == QString("Tooltip for test.disabled"));
    }

    registry.clear();
}

TEST_CASE("A grey menu item of a command in preparation describes it on the status bar",
          "[gui][command][registry][action]") {
    auto& registry = kalahari::test::commands();
    registry.clear();
    Command cmd = createTestCommand("test.inPreparation");
    cmd.execute = nullptr;
    registry.registerCommand(cmd);
    QAction* action = registry.getAction(std::string("test.inPreparation"));
    REQUIRE(action != nullptr);
    REQUIRE_FALSE(action->isEnabled());

    // Fusion does not let the mouse rest on a grey item; the program's style does, as Windows
    KalahariStyle style;
    {
        QMainWindow window;
        window.statusBar();
        QMenu* menu = window.menuBar()->addMenu(QStringLiteral("Book"));
        menu->setStyle(&style);
        menu->addAction(action);
        window.show();
        window.menuBar()->setActiveAction(menu->menuAction());
        REQUIRE(menu->isVisible());

        // A menu takes the mouse only after it moves a few times
        const QPoint center = menu->actionGeometry(action).center();
        for (int i = 0; i < 8; ++i) {
            QMouseEvent move(QEvent::MouseMove, QPointF(center),
                             QPointF(menu->mapToGlobal(center)), Qt::NoButton, Qt::NoButton,
                             Qt::NoModifier);
            QCoreApplication::sendEvent(menu, &move);
        }

        CHECK(menu->activeAction() == action);
        CHECK(window.statusBar()->currentMessage() ==
              QString("Tooltip for test.inPreparation (in preparation)"));
        menu->hide();
    }

    registry.clear();
}

TEST_CASE("Menu paths: the menu, the submenus and the command", "[gui][command][menus]") {
    using Parts = std::vector<std::string>;
    CHECK(MenuBuilder::menuPathParts("FILE/Import/DOCX Document...") ==
          Parts{"FILE", "Import", "DOCX Document..."});
    // Empty parts are no submenus
    CHECK(MenuBuilder::menuPathParts("TOOLS//Plugins/") == Parts{"TOOLS", "Plugins"});
    CHECK(MenuBuilder::menuPathParts("").empty());

    CHECK(MenuBuilder::submenusOf("FILE/Import/Recent/DOCX Document...") ==
          Parts{"Import", "Recent"});
    CHECK(MenuBuilder::submenusOf("FILE/Save").empty());
    CHECK(MenuBuilder::submenusOf("FILE").empty());
}

}  // namespace kalahari::gui
