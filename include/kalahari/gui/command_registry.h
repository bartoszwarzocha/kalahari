// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file command_registry.h
/// @brief Central command registration and management system
///
/// CommandRegistry is the heart of Kalahari's command system. It provides:
/// - Centralized command registration (core + plugins)
/// - Command lookup by ID or category
/// - Unified execution path (menu, toolbar, keyboard shortcuts)
/// - One registry per book window (MainWindow::commands()), whose menus, toolbars and keys run
///   that window's commands
///
/// Example usage:
/// @code
/// // Register command
/// Command cmd;
/// cmd.id = "file.save";
/// cmd.label = "Save";
/// cmd.execute = []() { /* save logic */ };
/// CommandRegistry registry;
/// registry.registerCommand(cmd);
///
/// // Execute command
/// if (auto* cmd = registry.getCommand("file.save")) {
///     if (cmd->canExecute() && cmd->checkEnabled()) {
///         cmd->execute();
///     }
/// }
/// @endcode

#ifndef KALAHARI_GUI_COMMAND_REGISTRY_H
#define KALAHARI_GUI_COMMAND_REGISTRY_H

#include "kalahari/gui/command.h"

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>

#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class QAction;

namespace kalahari::gui {

// ============================================================================
// Command Execution Types
// ============================================================================

/// @brief Command execution result enumeration
enum class CommandExecutionResult {
    Success,           ///< Command executed successfully
    CommandNotFound,   ///< Command ID not registered
    CommandDisabled,   ///< Command exists but is disabled (isEnabled returned false)
    NoExecuteCallback, ///< Command has no execute callback
    ExecutionFailed    ///< Execution threw exception
};

/// @brief Error handler callback type
/// @param commandId Command ID that failed
/// @param errorMessage Error description
using CommandErrorHandler = std::function<void(const std::string& commandId, const std::string& errorMessage)>;

/// @brief Why a command that runs is greyed out, for one whose own disabledReason says nothing:
/// empty when there is nothing to say
using FallbackReason = std::function<QString(const Command& command)>;

// ============================================================================
// CommandRegistry - Central Command Management (one per book window)
// ============================================================================

/// @brief Central command registry for unified command execution
///
/// Command registrations, lookups, and queries of one book window: each window has its own
/// (MainWindow::commands()), so the actions of its menus and toolbars run its commands, with
/// the state of its texts. The keys the user gives (setCustomShortcuts()) are given to the
/// registry of each window.
///
/// Architecture:
/// - Storage: std::unordered_map<std::string, Command>
/// - Registration: Core commands at startup, plugins during initialization
/// - Execution: Menu/toolbar/keyboard all route through getCommand() + execute()
///
/// Thread-safety:
/// - All methods are protected by mutex for thread-safe access
/// - Command execution can happen from any thread (callbacks handle threading)
///
/// QAction Management (Phase 1 - OpenSpec #00040):
/// - CommandRegistry owns QAction instances (created on-demand via getAction())
/// - Actions are auto-configured with icon, shortcut, tooltip from Command
/// - Actions auto-refresh on theme change via ArtProvider::createAction()
/// - Menu/Toolbar/Dialog = renderers that GET actions, not create them
///
/// Keyboard shortcuts: a command is registered with the program's keys; the user's keys
/// (Settings > Keyboard Shortcuts, setCustomShortcuts()) take their place. Command::shortcut
/// and the command's action always have the keys the command has now.
class CommandRegistry : public QObject {
    Q_OBJECT

public:
    /// @brief The keys of the commands, by command id
    using ShortcutMap = std::map<std::string, KeyboardShortcut>;

    /// @brief No commands at first
    explicit CommandRegistry(QObject* parent = nullptr);

    /// @brief Deletes the actions of its commands
    ~CommandRegistry() override;

    // Each book window has its own: neither copied nor moved
    CommandRegistry(const CommandRegistry&) = delete;
    CommandRegistry& operator=(const CommandRegistry&) = delete;
    CommandRegistry(CommandRegistry&&) = delete;
    CommandRegistry& operator=(CommandRegistry&&) = delete;

    /// @brief The registries there are now, one for each book window, in the order they were
    ///        made; the user's keys of the commands are given to all of them
    [[nodiscard]] static QList<CommandRegistry*> registries();

    // ========================================================================
    // Registration (called at startup or plugin load)
    // ========================================================================

    /// @brief Register command in registry (copy version)
    /// @param command Command to register
    /// @note If command with same ID exists, it will be replaced (override)
    /// @note Thread-safety: Should be called from main thread only
    void registerCommand(const Command& command);

    /// @brief Register command in registry (move version)
    /// @param command Command to register (will be moved)
    /// @note If command with same ID exists, it will be replaced (override)
    /// @note Thread-safety: Should be called from main thread only
    /// @note Use this overload to avoid unnecessary copies
    void registerCommand(Command&& command);

    /// @brief Unregister command from registry, with its action (it leaves the menus and
    ///        toolbars)
    /// @param commandId Command ID to unregister
    /// @note If command doesn't exist, this is a no-op (safe to call)
    void unregisterCommand(const std::string& commandId);

    /// @brief Check if command is registered
    /// @param commandId Command ID to check
    /// @return true if command exists in registry
    bool isCommandRegistered(const std::string& commandId) const;

    // ========================================================================
    // Query (called by menu/toolbar builders, execution paths)
    // ========================================================================

    /// @brief Get command by ID (const version)
    /// @param commandId Command ID to retrieve
    /// @return Pointer to Command or nullptr if not found
    /// @note Returned pointer is valid until command is unregistered
    const Command* getCommand(const std::string& commandId) const;

    /// @brief Get command by ID (non-const version)
    /// @param commandId Command ID to retrieve
    /// @return Pointer to Command or nullptr if not found
    /// @note Use for modifying command state (e.g., updating callbacks)
    Command* getCommand(const std::string& commandId);

    /// @brief Get all commands in specific category
    /// @param category Category name ("File", "Edit", "View", etc.)
    /// @return Vector of commands matching category (may be empty)
    /// @note Returns copies (not references) for safety
    std::vector<Command> getCommandsByCategory(const std::string& category) const;

    /// @brief Get all registered commands
    /// @return Vector of all commands (may be empty)
    /// @note Returns copies (not references) for safety
    std::vector<Command> getAllCommands() const;

    /// @brief Get all unique category names
    /// @return Vector of category names (sorted alphabetically)
    /// @note Useful for building category-based menus
    std::vector<std::string> getCategories() const;

    // ========================================================================
    // Execution (called by menu/toolbar/keyboard handlers)
    // ========================================================================

    /// @brief Execute command by ID
    /// @param commandId Command ID to execute
    /// @return Execution result
    /// @note Checks: command exists, has execute callback, is enabled
    /// @note Catches exceptions and returns ExecutionFailed on error
    /// @note Calls error handler if set when execution fails
    CommandExecutionResult executeCommand(const std::string& commandId);

    /// @brief Check if command can be executed
    /// @param commandId Command ID to check
    /// @return true if command exists, has execute callback, and is enabled
    /// @note Does not execute, only checks preconditions
    bool canExecute(const std::string& commandId) const;

    /// @brief Check if command is checked (for toggle menu items)
    /// @param commandId Command ID to check
    /// @return true if command has isChecked callback that returns true
    /// @note Returns false if command not found or has no isChecked callback
    bool isChecked(const std::string& commandId) const;

    // ========================================================================
    // Error Handling
    // ========================================================================

    /// @brief Set custom error handler
    /// @param handler Error callback (nullptr to clear)
    /// @note Error handler is called on execution failures
    void setErrorHandler(CommandErrorHandler handler);

    /// @brief Get current error handler
    /// @return Current error handler or nullptr if not set
    CommandErrorHandler getErrorHandler() const;

    /// @brief Who says why a greyed out command that runs is greyed out when the command does
    /// not say it itself (Command::disabledReason): the menus and toolbars show it in the
    /// tooltip and the status bar (EditCoordinator: "No text is in front."); nullptr: none
    void setFallbackReason(FallbackReason reason);

    // ========================================================================
    // Utility
    // ========================================================================

    /// @brief Get number of registered commands
    /// @return Command count
    size_t getCommandCount() const;

    /// @brief Clear all registered commands
    /// @note Primarily for testing, not for production use
    void clear();

    // ========================================================================
    // QAction Management (OpenSpec #00040 - Phase 1)
    // ========================================================================

    /// @brief Get QAction for command ID (creates on first call)
    /// @param commandId Command ID (e.g., "file.save")
    /// @return QAction pointer or nullptr if command not registered
    /// @note Action is owned by CommandRegistry (do NOT delete)
    /// @note Action is configured with icon (via ArtProvider), shortcut, tooltip
    /// @note Action's triggered() signal is connected to executeCommand()
    /// @note Action auto-refreshes icon on theme change
    QAction* getAction(const QString& commandId);

    /// @brief Get QAction for command ID (std::string overload)
    /// @param commandId Command ID
    /// @return QAction pointer or nullptr if command not registered
    QAction* getAction(const std::string& commandId);

    /// @brief Get all created QAction instances
    /// @return List of all QAction pointers (owned by CommandRegistry)
    /// @note Only returns actions that have been created via getAction()
    QList<QAction*> getAllActions() const;

    /// @brief Get QActions for commands in specific category
    /// @param category Category name ("File", "Edit", "View", etc.)
    /// @return List of QAction pointers for that category
    /// @note Creates actions on-demand if not already created
    QList<QAction*> getActionsByCategory(const std::string& category);

    /// @brief Refresh action state (enabled/checked) from command callbacks
    /// @param commandId Command ID to refresh
    /// @note Call when application state changes that might affect command state
    /// @note Updates QAction::setEnabled() and QAction::setChecked()
    void updateActionState(const std::string& commandId);

    /// @brief Refresh all action states
    /// @note Convenience method to update all actions after major state change
    void updateAllActionStates();

    // ========================================================================
    // Keyboard shortcuts (Settings > Keyboard Shortcuts)
    // ========================================================================

    /// @brief Give the commands the user's keys; the others keep the program's
    ///
    /// Command::shortcut and the actions get the keys at once, and commands registered
    /// later get theirs when they are registered. Emits shortcutsChanged().
    /// @param custom The user's keys by command id (empty keys: none), also of commands
    ///               not registered now (a plugin's)
    void setCustomShortcuts(const ShortcutMap& custom);

    /// @brief The user's keys, as setCustomShortcuts() gave them
    [[nodiscard]] ShortcutMap customShortcuts() const;

    /// @brief The program's keys of a command (Command::shortcut has the keys it has now)
    /// @return The keys, empty for a command without keys or not registered
    [[nodiscard]] KeyboardShortcut defaultShortcut(const std::string& commandId) const;

    /// @brief The program's keys of all registered commands
    [[nodiscard]] ShortcutMap defaultShortcuts() const;

    /// @brief The keys the commands have: the user's where given, else the program's
    ///
    /// The program's keys of a command are no command's when the user gave them to
    /// another command (e.g. keys a new version gives a command, which the user gave to
    /// another one before). Of commands the user gave the same keys, the first by id
    /// keeps them. Only the user's keys of registered commands count.
    /// @param defaults The program's keys of the registered commands
    /// @param custom The user's keys
    /// @return The keys of the registered commands
    [[nodiscard]] static ShortcutMap resolveShortcuts(const ShortcutMap& defaults,
                                                      const ShortcutMap& custom);

signals:
    /// @brief The keys of the commands changed (the user's keys were given, or a command
    ///        registered later took or freed keys of other commands)
    void shortcutsChanged();

private:
    /// @brief Create QAction for command (internal helper)
    /// @param commandId Command ID
    /// @param cmd Command reference
    /// @return Created QAction
    QAction* createActionForCommand(const QString& commandId, const Command& cmd);

    /// @brief An action whose keys changed, and its new keys
    using ShortcutChange = std::pair<QAction*, QList<QKeySequence>>;

    /// @brief Give the commands the keys resolveShortcuts() finds (with m_mutex held)
    /// @param skipId A command whose change is not reported (the one being registered)
    /// @param othersChanged Set when another command's keys changed
    /// @return The actions to give their new keys once m_mutex is released
    std::vector<ShortcutChange> applyShortcuts(const std::string& skipId, bool* othersChanged);

    /// @brief Give actions their new keys and report the change (without m_mutex held)
    void finishShortcutChanges(const std::vector<ShortcutChange>& changes, bool notify);

    /// @brief Apply enabled state and tooltip to an action
    /// @param action Action to update
    /// @param cmd Command the action belongs to
    /// @note A command without execute callback is not implemented yet:
    ///       its action is disabled and its tooltip says so.
    void applyActionAvailability(QAction* action, const Command& cmd) const;

    /// @brief Command storage (key = command ID)
    std::unordered_map<std::string, Command> m_commands;

    /// @brief QAction cache (key = command ID, value = owned QAction)
    /// Actions are created on-demand via getAction() and owned by CommandRegistry
    QHash<QString, QAction*> m_actions;

    /// @brief The program's keys of the registered commands
    ShortcutMap m_defaultShortcuts;

    /// @brief The user's keys (setCustomShortcuts())
    ShortcutMap m_customShortcuts;

    /// @brief Custom error handler (nullptr if not set)
    CommandErrorHandler m_errorHandler = nullptr;

    /// @brief setFallbackReason()
    FallbackReason m_fallbackReason = nullptr;

    /// @brief Mutex for thread-safe access to m_commands, m_actions, and m_errorHandler
    mutable std::mutex m_mutex;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_COMMAND_REGISTRY_H
