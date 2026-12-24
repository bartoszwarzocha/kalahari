// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_command_registry_execution.cpp
/// @brief Unit tests for CommandRegistry execution API (Task #00026)
///
/// Tests cover:
/// - executeCommand() with various scenarios
/// - canExecute() precondition checking
/// - isChecked() toggle state checking
/// - Error handler integration
/// - Exception handling during execution

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <stdexcept>
#include <string>

namespace kalahari::gui {

namespace {

// =============================================================================
// Helper Functions and State Tracking
// =============================================================================

/// @brief Command that does nothing
void doNothing() {}

/// @brief Command that throws std::exception
void throwStdException() {
    throw std::runtime_error("Test exception");
}

/// @brief Command that throws unknown exception
void throwUnknownException() {
    // What the registry does with a command that throws something other than std::exception
    // NOLINTNEXTLINE(hicpp-exception-baseclass)
    throw 42;
}

/// @brief The errors the registry reports to its error handler while this lives: it is the
///        handler, and the registry has none after it
class ReportedErrors {
public:
    explicit ReportedErrors(CommandRegistry& registry) : m_registry(&registry) {
        registry.setErrorHandler(
            [reported = m_reported](const std::string& cmdId, const std::string& msg) {
                reported->lastCommandId = cmdId;
                reported->lastErrorMessage = msg;
                ++reported->count;
            });
    }
    ~ReportedErrors() { m_registry->setErrorHandler(nullptr); }
    ReportedErrors(const ReportedErrors&) = delete;
    ReportedErrors& operator=(const ReportedErrors&) = delete;
    ReportedErrors(ReportedErrors&&) = delete;
    ReportedErrors& operator=(ReportedErrors&&) = delete;

    /// @brief How many errors were reported
    [[nodiscard]] int count() const { return m_reported->count; }
    /// @brief The command of the last error
    [[nodiscard]] const std::string& lastCommandId() const { return m_reported->lastCommandId; }
    /// @brief The message of the last error
    [[nodiscard]] const std::string& lastErrorMessage() const {
        return m_reported->lastErrorMessage;
    }

private:
    /// @brief What the handler was told, shared with it
    struct Reported {
        std::string lastCommandId;     ///< The command of the last error
        std::string lastErrorMessage;  ///< The message of the last error
        int count = 0;                 ///< How many errors were reported
    };

    CommandRegistry* m_registry;  ///< The registry whose errors these are
    std::shared_ptr<Reported> m_reported = std::make_shared<Reported>();  ///< The errors so far
};

}  // namespace

// =============================================================================
// Test: Successful Execution
// =============================================================================

TEST_CASE("CommandRegistry executeCommand - success", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    int executions = 0;

    Command cmd;
    cmd.id = "test.increment";
    cmd.execute = [&executions]() { ++executions; };
    registry.registerCommand(cmd);

    SECTION("executeCommand returns Success for valid command") {
        CommandExecutionResult result = registry.executeCommand("test.increment");

        REQUIRE(result == CommandExecutionResult::Success);
        REQUIRE(executions == 1);
    }

    SECTION("executeCommand can be called multiple times") {
        registry.executeCommand("test.increment");
        registry.executeCommand("test.increment");
        registry.executeCommand("test.increment");

        REQUIRE(executions == 3);
    }

    registry.clear();
}

// =============================================================================
// Test: Command Not Found
// =============================================================================

TEST_CASE("CommandRegistry executeCommand - not found", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("executeCommand returns CommandNotFound for non-existent command") {
        CommandExecutionResult result = registry.executeCommand("non.existent");

        REQUIRE(result == CommandExecutionResult::CommandNotFound);
    }

    SECTION("executeCommand returns CommandNotFound with empty registry") {
        CommandExecutionResult result = registry.executeCommand("any.command");

        REQUIRE(result == CommandExecutionResult::CommandNotFound);
    }

    registry.clear();
}

// =============================================================================
// Test: Command Disabled
// =============================================================================

TEST_CASE("CommandRegistry executeCommand - disabled", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    int executions = 0;
    const auto countExecution = [&executions]() { ++executions; };

    Command cmd;
    cmd.id = "test.disabled";
    cmd.execute = countExecution;
    cmd.isEnabled = []() { return false; }; // Always disabled
    registry.registerCommand(cmd);

    SECTION("executeCommand returns CommandDisabled when isEnabled returns false") {
        CommandExecutionResult result = registry.executeCommand("test.disabled");

        REQUIRE(result == CommandExecutionResult::CommandDisabled);
        REQUIRE(executions == 0); // Not executed
    }

    SECTION("executeCommand respects dynamic enable state") {
        bool enabled = false;
        Command dynCmd;
        dynCmd.id = "test.dynamic";
        dynCmd.execute = countExecution;
        dynCmd.isEnabled = [&enabled]() { return enabled; };
        registry.registerCommand(dynCmd);

        // Try when disabled
        CommandExecutionResult result1 = registry.executeCommand("test.dynamic");
        REQUIRE(result1 == CommandExecutionResult::CommandDisabled);
        REQUIRE(executions == 0);

        // Enable and try again
        enabled = true;
        CommandExecutionResult result2 = registry.executeCommand("test.dynamic");
        REQUIRE(result2 == CommandExecutionResult::Success);
        REQUIRE(executions == 1);
    }

    registry.clear();
}

// =============================================================================
// Test: No Execute Callback
// =============================================================================

TEST_CASE("CommandRegistry executeCommand - no callback", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    Command cmd;
    cmd.id = "test.nocallback";
    // No execute callback set
    registry.registerCommand(cmd);

    SECTION("executeCommand returns NoExecuteCallback when execute is nullptr") {
        CommandExecutionResult result = registry.executeCommand("test.nocallback");

        REQUIRE(result == CommandExecutionResult::NoExecuteCallback);
    }

    registry.clear();
}

// =============================================================================
// Test: Exception Handling
// =============================================================================

TEST_CASE("CommandRegistry executeCommand - exceptions", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("executeCommand catches std::exception") {
        Command cmd;
        cmd.id = "test.throws.std";
        cmd.execute = throwStdException;
        registry.registerCommand(cmd);

        CommandExecutionResult result = registry.executeCommand("test.throws.std");

        REQUIRE(result == CommandExecutionResult::ExecutionFailed);
    }

    SECTION("executeCommand catches unknown exceptions") {
        Command cmd;
        cmd.id = "test.throws.unknown";
        cmd.execute = throwUnknownException;
        registry.registerCommand(cmd);

        CommandExecutionResult result = registry.executeCommand("test.throws.unknown");

        REQUIRE(result == CommandExecutionResult::ExecutionFailed);
    }

    registry.clear();
}

// =============================================================================
// Test: canExecute()
// =============================================================================

TEST_CASE("CommandRegistry canExecute", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("canExecute returns true for executable command") {
        Command cmd;
        cmd.id = "test.executable";
        cmd.execute = doNothing;
        registry.registerCommand(cmd);

        REQUIRE(registry.canExecute("test.executable"));
    }

    SECTION("canExecute returns false for non-existent command") {
        REQUIRE_FALSE(registry.canExecute("non.existent"));
    }

    SECTION("canExecute returns false when no execute callback") {
        Command cmd;
        cmd.id = "test.nocallback";
        registry.registerCommand(cmd);

        REQUIRE_FALSE(registry.canExecute("test.nocallback"));
    }

    SECTION("canExecute returns false when disabled") {
        Command cmd;
        cmd.id = "test.disabled";
        cmd.execute = doNothing;
        cmd.isEnabled = []() { return false; };
        registry.registerCommand(cmd);

        REQUIRE_FALSE(registry.canExecute("test.disabled"));
    }

    SECTION("canExecute respects all preconditions") {
        Command cmd;
        cmd.id = "test.full";
        cmd.execute = doNothing;
        cmd.isEnabled = []() { return true; };
        registry.registerCommand(cmd);

        REQUIRE(registry.canExecute("test.full"));
    }

    registry.clear();
}

// =============================================================================
// Test: isChecked()
// =============================================================================

TEST_CASE("CommandRegistry isChecked", "[gui][command][registry][execution]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("isChecked returns true when isChecked callback returns true") {
        Command cmd;
        cmd.id = "test.checked";
        cmd.isChecked = []() { return true; };
        registry.registerCommand(cmd);

        REQUIRE(registry.isChecked("test.checked"));
    }

    SECTION("isChecked returns false when isChecked callback returns false") {
        Command cmd;
        cmd.id = "test.unchecked";
        cmd.isChecked = []() { return false; };
        registry.registerCommand(cmd);

        REQUIRE_FALSE(registry.isChecked("test.unchecked"));
    }

    SECTION("isChecked returns false for non-existent command") {
        REQUIRE_FALSE(registry.isChecked("non.existent"));
    }

    SECTION("isChecked returns false when no isChecked callback") {
        Command cmd;
        cmd.id = "test.nocallback";
        registry.registerCommand(cmd);

        REQUIRE_FALSE(registry.isChecked("test.nocallback"));
    }

    SECTION("isChecked respects dynamic state") {
        bool checked = false;
        Command cmd;
        cmd.id = "test.toggle";
        cmd.isChecked = [&checked]() { return checked; };
        registry.registerCommand(cmd);

        REQUIRE_FALSE(registry.isChecked("test.toggle"));

        checked = true;
        REQUIRE(registry.isChecked("test.toggle"));
    }

    registry.clear();
}

// =============================================================================
// Test: Error Handler Integration
// =============================================================================

TEST_CASE("CommandRegistry error handler", "[gui][command][registry][execution][error]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();

    SECTION("setErrorHandler and getErrorHandler") {
        auto handler = [](const std::string&, const std::string&) {};
        registry.setErrorHandler(handler);

        auto retrieved = registry.getErrorHandler();
        REQUIRE(retrieved != nullptr);

        // Clear
        registry.setErrorHandler(nullptr);
        REQUIRE(registry.getErrorHandler() == nullptr);
    }

    SECTION("error handler called on CommandNotFound") {
        const ReportedErrors errors(registry);

        registry.executeCommand("non.existent");

        REQUIRE(errors.count() == 1);
        REQUIRE(errors.lastCommandId() == "non.existent");
        REQUIRE(errors.lastErrorMessage() == "Command not found");
    }

    SECTION("error handler called on CommandDisabled") {
        Command cmd;
        cmd.id = "test.disabled";
        cmd.execute = doNothing;
        cmd.isEnabled = []() { return false; };
        registry.registerCommand(cmd);

        const ReportedErrors errors(registry);

        registry.executeCommand("test.disabled");

        REQUIRE(errors.count() == 1);
        REQUIRE(errors.lastCommandId() == "test.disabled");
        REQUIRE(errors.lastErrorMessage() == "Command is disabled");
    }

    SECTION("error handler called on NoExecuteCallback") {
        Command cmd;
        cmd.id = "test.nocallback";
        registry.registerCommand(cmd);

        const ReportedErrors errors(registry);

        registry.executeCommand("test.nocallback");

        REQUIRE(errors.count() == 1);
        REQUIRE(errors.lastCommandId() == "test.nocallback");
        REQUIRE(errors.lastErrorMessage() == "Command has no execute callback");
    }

    SECTION("error handler called on ExecutionFailed (std::exception)") {
        Command cmd;
        cmd.id = "test.throws";
        cmd.execute = throwStdException;
        registry.registerCommand(cmd);

        const ReportedErrors errors(registry);

        registry.executeCommand("test.throws");

        REQUIRE(errors.count() == 1);
        REQUIRE(errors.lastCommandId() == "test.throws");
        REQUIRE(errors.lastErrorMessage().find("Execution failed") != std::string::npos);
        REQUIRE(errors.lastErrorMessage().find("Test exception") != std::string::npos);
    }

    SECTION("error handler NOT called on success") {
        Command cmd;
        cmd.id = "test.success";
        cmd.execute = doNothing;
        registry.registerCommand(cmd);

        const ReportedErrors errors(registry);

        registry.executeCommand("test.success");

        REQUIRE(errors.count() == 0);
    }

    registry.clear();
    registry.setErrorHandler(nullptr);
}

}  // namespace kalahari::gui
