// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file command.h
/// @brief Command Registry data structures
///
/// Defines core structures for unified command execution system:
/// - IconSet: Pre-rendered icons in 3 sizes (16/24/32px)
/// - KeyboardShortcut: Keyboard binding representation
/// - Command: Complete command descriptor with execution callbacks

#ifndef KALAHARI_GUI_COMMAND_H
#define KALAHARI_GUI_COMMAND_H

#include <QAction>
#include <QColor>
#include <QIcon>
#include <QKeyCombination>
#include <QKeySequence>
#include <QPixmap>
#include <QString>
#include <QStyle>

#include <functional>
#include <string>

namespace kalahari::gui {

// ============================================================================
// IconSet - Pre-rendered Icons for Menu/Toolbar
// ============================================================================

/// @brief Pre-rendered icon set for command in multiple sizes
///
/// Stores QPixmap instances for different UI contexts:
/// - 16x16: Menu items
/// - 24x24: Standard toolbar (default)
/// - 32x32: Large toolbar
///
/// Note: This is different from IconRegistry (which stores SVG).
/// IconSet stores final rendered bitmaps ready for immediate use.
struct IconSet {
    /// @brief The side of the pixmaps for menus, in pixels
    static constexpr int MENU_SIZE = 16;
    /// @brief The side of the pixmaps for toolbars
    static constexpr int TOOLBAR_SIZE = 24;
    /// @brief The side of the pixmaps for large toolbars
    static constexpr int LARGE_TOOLBAR_SIZE = 32;

    QPixmap icon16;  ///< 16x16 pixmap for menus
    QPixmap icon24;  ///< 24x24 pixmap for default toolbar
    QPixmap icon32;  ///< 32x32 pixmap for large toolbar

    /// @brief Default constructor (empty icons)
    IconSet() = default;

    /// @brief Load icon from file path and scale to 3 sizes
    /// @param path Path to image file (PNG, BMP, or SVG eventually)
    /// @note For now, loads pixmap and scales. SVG support in Phase 2+
    explicit IconSet(const QString& path);

    /// @brief Create IconSet from Qt standard icon (Task #00019)
    /// @param icon Qt Standard Pixmap enum value (e.g., QStyle::SP_FileIcon)
    /// @return IconSet with 3 sizes (16/24/32px)
    /// @note Uses QApplication::style()->standardIcon()
    static IconSet fromStandardIcon(QStyle::StandardPixmap icon);

    /// @brief Create placeholder icon with colored background and letter (Task #00019)
    /// @param letter Letter to display (e.g., "B" for Bold, "I" for Italic)
    /// @param color Background color
    /// @return IconSet with 3 sizes (16/24/32px)
    /// @note Letter is white, bold, centered, 60% of pixmap height
    static IconSet createPlaceholder(const QString& letter, const QColor& color);

    /// @brief Create IconSet from IconRegistry with runtime theming (Task #00021)
    /// @param actionId Action ID (e.g., "file.save", "edit.copy")
    /// @param theme Theme name override (empty = use ArtProvider current theme)
    /// @return IconSet with 3 sizes loaded from IconRegistry with current theme colors
    /// @note Uses IconRegistry to load SVG, apply colors, render to QPixmap
    /// @note Falls back to empty IconSet if icon not found in registry
    static IconSet fromRegistry(const QString& actionId, const QString& theme = QString());

    /// @brief Check if icon set is empty (all pixmaps invalid)
    [[nodiscard]] bool isEmpty() const noexcept {
        return icon16.isNull() && icon24.isNull() && icon32.isNull();
    }

    /// @brief Convert to QIcon for Qt integration
    /// @return QIcon with all three sizes (16/24/32px)
    [[nodiscard]] QIcon toQIcon() const;
};

// ============================================================================
// KeyboardShortcut - Keyboard Binding Representation
// ============================================================================

/// @brief Keyboard shortcut descriptor
///
/// Represents a keyboard combination for command execution.
/// Format: Modifier(s) + Key (e.g., Ctrl+S, Ctrl+Shift+N)
struct KeyboardShortcut {
    int keyCode = 0;           ///< Qt::Key (e.g., Qt::Key_S, Qt::Key_F1)
    Qt::KeyboardModifiers modifiers = Qt::NoModifier;  ///< Ctrl/Alt/Shift flags

    /// @brief Default constructor (no shortcut)
    KeyboardShortcut() = default;

    /// @brief Construct from key code and modifiers
    explicit KeyboardShortcut(Qt::Key key, Qt::KeyboardModifiers mods = Qt::NoModifier)
        : keyCode(key), modifiers(mods) {}

    /// @brief Construct from int key code and modifiers
    explicit KeyboardShortcut(int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
        : keyCode(key), modifiers(mods) {}

    /// @brief Convert shortcut to human-readable string
    /// @return String like "Ctrl+S", "Ctrl+Shift+N", "F1"
    [[nodiscard]] QString toString() const;

    /// @brief The keys as one combination, as a key press brings them
    ///
    /// The key code goes as a number: a key press can have a value Qt::Key does not name.
    [[nodiscard]] QKeyCombination toKeyCombination() const;

    /// @brief Convert to QKeySequence for Qt integration
    /// @return QKeySequence for use in QAction::setShortcut()
    [[nodiscard]] QKeySequence toQKeySequence() const;

    /// @brief The keys of the shortcut for QAction::setShortcuts(): toQKeySequence(), and with
    ///        Enter the Enter of the keypad too (both are written "Enter")
    [[nodiscard]] QList<QKeySequence> toQKeySequences() const;

    /// @brief The shortcut of the keys pressed (see toKeyCombination())
    static KeyboardShortcut fromKeyCombination(QKeyCombination keys);

    /// @brief Parse shortcut from QKeySequence
    /// @param seq QKeySequence to convert
    /// @return Parsed shortcut
    static KeyboardShortcut fromQKeySequence(const QKeySequence& seq);

    /// @brief Parse shortcut from string
    /// @param str String like "Ctrl+S", "ctrl+shift+a" (case-insensitive)
    /// @return Parsed shortcut or empty shortcut if parsing fails
    static KeyboardShortcut fromString(const QString& str);

    /// @brief Check if shortcut is empty (no key defined)
    [[nodiscard]] bool isEmpty() const noexcept { return keyCode == 0; }

    /// @brief Equality comparison
    bool operator==(const KeyboardShortcut& other) const noexcept {
        return keyCode == other.keyCode && modifiers == other.modifiers;
    }

    /// @brief Inequality comparison
    bool operator!=(const KeyboardShortcut& other) const noexcept {
        return !(*this == other);
    }

    /// @brief Less-than comparison (for std::map ordering)
    /// @note Needed for using KeyboardShortcut as map key
    bool operator<(const KeyboardShortcut& other) const noexcept {
        if (keyCode != other.keyCode) {
            return keyCode < other.keyCode;
        }
        return modifiers < other.modifiers;
    }
};

// ============================================================================
// Command - Complete Command Descriptor
// ============================================================================

/// @brief Complete command descriptor with execution logic
///
/// Central data structure for Command Registry system.
/// Represents a single executable action (menu item, toolbar button, keyboard shortcut).
///
/// Example usage:
/// @code
/// Command cmd;
/// cmd.id = "file.save";
/// cmd.label = "Save";
/// cmd.tooltip = "Save current document";
/// cmd.category = "File";
/// cmd.icons = IconSet("icons/save.png");
/// cmd.shortcut = KeyboardShortcut('S', true);  // Ctrl+S
/// cmd.execute = []() { /* save logic */ };
/// cmd.isEnabled = []() { return documentModified; };
/// @endcode
struct Command {
    // ========================================================================
    // Identification
    // ========================================================================
    std::string id;              ///< Unique command ID ("file.save", "edit.undo")
    std::string label;           ///< Display label ("Save", "Save As...")
    std::string menuText;        ///< The label in a menu, with its access key ("&Save",
                                 ///< "Save &As...", "&&" for an ampersand); empty: the label
                                 ///< with none (gui/utils/access_keys.h)
    std::string tooltip;         ///< Tooltip text ("Save current document")
    std::string category;        ///< Category for grouping ("File", "Edit", "View")

    // ========================================================================
    // Menu Hierarchy (Task #00016)
    // ========================================================================
    std::string menuPath;        ///< Hierarchical menu path ("FILE/Import/DOCX Document...")
    int menuOrder = 0;           ///< Order within menu (10, 20, 30... allows insertion)
    bool addSeparatorAfter = false; ///< Add separator after this item
    int phase = 0;               ///< Implementation phase (0=now, 1=Phase 1, etc.)

    // ========================================================================
    // Visual Representation
    // ========================================================================
    IconSet icons;               ///< Icon set (16/24/32px)
    bool showInMenu = true;      ///< Show in menu bar
    bool showInToolbar = false;  ///< Show in toolbar

    // ========================================================================
    // Keyboard Binding
    // ========================================================================
    KeyboardShortcut shortcut;   ///< Keyboard shortcut
    bool isShortcutCustomizable = true; ///< Allow user to change shortcut
    std::string unavailableNote; ///< What the list of the shortcuts says after the label while
                                 ///< the command does not run yet ("not available yet");
                                 ///< empty: "in preparation"

    // ========================================================================
    // Execution Logic
    // ========================================================================
    std::function<void()> execute;      ///< Command execution callback
    std::function<bool()> isEnabled;    ///< Enable/disable state callback
    std::function<QString()> disabledReason; ///< Why the command is greyed out while it runs
                                             ///< but isEnabled says no ("No book is open"):
                                             ///< its tooltip and the status bar say it; empty
                                             ///< or none: its usual tooltip
    std::function<bool()> isChecked;    ///< Check state for toggle commands

    // ========================================================================
    // Plugin Integration (Phase 2+)
    // ========================================================================
    bool isPluginCommand = false;       ///< True if registered by plugin
    std::string pluginId;               ///< Plugin ID that registered command
    int apiVersion = 1;                 ///< Command API version

    // ========================================================================
    // Helpers
    // ========================================================================

    /// @brief Check if command has valid execution callback
    [[nodiscard]] bool canExecute() const noexcept { return execute != nullptr; }

    /// @brief Check if command should be enabled
    /// @return true if enabled callback returns true or if no callback set
    [[nodiscard]] bool checkEnabled() const {
        return isEnabled ? isEnabled() : true;
    }

    /// @brief Check if command should be checked
    /// @return true if checked callback returns true, false otherwise
    [[nodiscard]] bool checkChecked() const {
        return isChecked ? isChecked() : false;
    }

    /// @brief The text of the command's action: its menu text, or its label with no access
    /// key
    [[nodiscard]] QString actionText() const;

    /// @brief Convert to QAction for Qt integration
    /// @param parent Parent QObject for memory management
    /// @return QAction with label, icon, shortcut, tooltip configured
    /// @note Execute callback NOT connected - connect externally via triggered signal
    QAction* toQAction(QObject* parent) const;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_COMMAND_H
