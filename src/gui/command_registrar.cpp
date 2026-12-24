// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file command_registrar.cpp
/// @brief Application command registration with CommandRegistry
///
/// This module is extracted from MainWindow to reduce its size (OpenSpec #00038).
/// Contains all command registrations for the application.

#include "kalahari/gui/command_registrar.h"

#include "kalahari/core/logger.h"
#include "kalahari/editor/character_format.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QCoreApplication>

#include <array>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace kalahari::gui {

namespace {

// A text of the commands translated in their context, "CommandRegistrar": the tables of the
// menus mark their menu texts with QT_TRANSLATE_NOOP("CommandRegistrar", ...) for lupdate. A menu
// text has its access key: unique in its menu, in each language (test_menu_access_keys).
QString tr(const char* sourceText) {
    return QCoreApplication::translate("CommandRegistrar", sourceText);
}

// A command's texts from its translated menu text, with its access key ("Save &As..."): the
// label and the tooltip are without it
void setTexts(Command& cmd, const char* menuText) {
    const QString text = tr(menuText);
    cmd.menuText = text.toStdString();
    cmd.label = withoutAccessKey(text).toStdString();
    cmd.tooltip = cmd.label;
}

// =========================================================================
// THE TABLES OF THE MENUS
// =========================================================================

/// A command in the table of its menu, each field by its name; the fields left out keep their
/// defaults. Its label and tooltip are its menu text without the access key, its category the
/// first part of its menu path
struct MenuCommand {
    const char* id = "";  ///< The id of the command ("file.save")
    /// The text in the menu, with its access key ("Save &As..."), marked for lupdate with
    /// QT_TRANSLATE_NOOP("CommandRegistrar", ...): it is translated when the command is registered
    const char* menuText = "";
    const char* menuPath = "";        ///< The menu and the item ("FILE/Import/DOCX Document...")
    int menuOrder = 0;                ///< The place in its menu (10, 20, 30... leave room)
    bool addSeparatorAfter = false;   ///< A separator after the item
    int phase = 0;                    ///< The phase of the plan that makes it; 0: made
    KeyboardShortcut shortcut{};      ///< The keys the program gives it
    std::function<void()> execute{};  ///< None: the feature is not made yet, the item is greyed out
    bool showInMenu = true;           ///< false: only the toolbars and the list of the shortcuts
    bool showInToolbar = false;       ///< Offered for the toolbars
    /// Checkable, the window checks it from what it works on (MainWindow); unchecked until then
    bool checkable = false;
    std::string unavailableNote{};  ///< What the list of the shortcuts says while it does not run
};

/// The command of the registry that an entry of a menu table describes
Command commandOf(const MenuCommand& entry) {
    Command command;
    command.id = entry.id;
    setTexts(command, entry.menuText);
    const std::string_view menuPath = entry.menuPath;
    command.category = std::string(menuPath.substr(0, menuPath.find('/')));
    command.menuPath = entry.menuPath;
    command.menuOrder = entry.menuOrder;
    command.addSeparatorAfter = entry.addSeparatorAfter;
    command.phase = entry.phase;
    command.shortcut = entry.shortcut;
    command.execute = entry.execute;
    command.showInMenu = entry.showInMenu;
    command.showInToolbar = entry.showInToolbar;
    if (entry.checkable) {
        command.isChecked = []() { return false; };
    }
    command.unavailableNote = entry.unavailableNote;
    return command;
}

/// Registers the commands of a menu table in its order; the number of the commands
int registerCommands(CommandRegistry& registry, std::span<const MenuCommand> commands) {
    for (const MenuCommand& entry : commands) {
        registry.registerCommand(commandOf(entry));
    }
    return static_cast<int>(commands.size());
}

// =========================================================================
// SHORTCUTS
// =========================================================================

/// The keys that are not the same on every system
///
/// One set of shortcuts, the same on Windows and Linux, each written out: Qt's standard
/// keys (QKeySequence::StandardKey) differ between the systems and the Linux desktops
/// (Close is Ctrl+F4 on Windows and Ctrl+W on Linux; Find & Replace is Ctrl+H, Ctrl+R or
/// none). No shortcut uses Ctrl+Alt on Windows and Linux: Windows takes it for AltGr,
/// which types letters (ą, ć, ę...).
/// macOS shows Ctrl as Cmd (Qt::MetaModifier is its Control key), and some commands
/// have the keys of macOS there: programs quit with Cmd+Q (Alt+F4 does nothing), Cmd+H
/// hides the program, F11 shows the desktop, Option+Up and Option+Down move the cursor by
/// paragraphs in the text (editor/text_keys.h), and Option with a digit types a character,
/// so the paragraph styles have Option+Cmd with it (and the pastes Option+Shift+Cmd with a
/// letter). Option with the hyphen types the dashes itself, so their commands have no keys.
struct SystemKeys {
#ifdef Q_OS_MACOS
    KeyboardShortcut exitShortcut{Qt::Key_Q, Qt::ControlModifier};
    KeyboardShortcut replaceShortcut{Qt::Key_F, Qt::ControlModifier | Qt::AltModifier};
    KeyboardShortcut fullScreenShortcut{Qt::Key_F, Qt::ControlModifier | Qt::MetaModifier};
    KeyboardShortcut nextTodoShortcut{Qt::Key_Down, Qt::ControlModifier | Qt::AltModifier};
    KeyboardShortcut previousTodoShortcut{Qt::Key_Up, Qt::ControlModifier | Qt::AltModifier};
    Qt::KeyboardModifiers styleModifiers = Qt::ControlModifier | Qt::AltModifier;
    Qt::KeyboardModifiers pasteModifiers =
        Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier;
    KeyboardShortcut clearFormattingShortcut{Qt::Key_Backslash, Qt::ControlModifier};
    KeyboardShortcut enDashShortcut{};
    KeyboardShortcut emDashShortcut{};
    // Option+Return is a new paragraph in the text: Option+Cmd+I, the inspector of macOS
    KeyboardShortcut imagePropertiesShortcut{Qt::Key_I, Qt::ControlModifier | Qt::AltModifier};
#else
    KeyboardShortcut exitShortcut{Qt::Key_F4, Qt::AltModifier};
    KeyboardShortcut replaceShortcut{Qt::Key_H, Qt::ControlModifier};
    KeyboardShortcut fullScreenShortcut{Qt::Key_F11, Qt::NoModifier};
    KeyboardShortcut nextTodoShortcut{Qt::Key_Down, Qt::AltModifier};
    KeyboardShortcut previousTodoShortcut{Qt::Key_Up, Qt::AltModifier};
    Qt::KeyboardModifiers styleModifiers = Qt::AltModifier;
    Qt::KeyboardModifiers pasteModifiers = Qt::AltModifier | Qt::ShiftModifier;
    KeyboardShortcut clearFormattingShortcut{Qt::Key_Space, Qt::ControlModifier};
    // Word has Ctrl with the minus of the keypad, here Zoom Out
    KeyboardShortcut enDashShortcut{Qt::Key_Minus, Qt::AltModifier};
    KeyboardShortcut emDashShortcut{Qt::Key_Underscore, Qt::AltModifier};
    // Alt+Enter: Properties in the system's file managers
    KeyboardShortcut imagePropertiesShortcut{Qt::Key_Return, Qt::AltModifier};
#endif
};

// =========================================================================
// FILE MENU
// =========================================================================

/// The commands of the File menu; the number of the commands
int registerFileMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                     const SystemKeys& keys) {
    // The files first, then the books: New File, Open File, New Book, Open Book, in this order
    // also on the File and Quick Actions toolbars and on the Dashboard

    const auto fileMenu = std::to_array<MenuCommand>({
        // A new file of the open book, of the kind and at the place the writer chooses; without a
        // book, a new file outside one
        {.id = "file.new",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&New File..."),
         .menuPath = "FILE/New File...",
         .menuOrder = 10,
         .shortcut = KeyboardShortcut(Qt::Key_N, Qt::ControlModifier),
         .execute = callbacks.onNewDocument,
         .showInToolbar = true},

        // A file outside the book (Ctrl+Shift+O)
        {.id = "file.open.file",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Open &File..."),
         .menuPath = "FILE/Open File...",
         .menuOrder = 15,
         .shortcut = KeyboardShortcut(Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onOpenStandaloneFile,
         .showInToolbar = true},

        // OpenSpec #00033: New Book command (Ctrl+Shift+N)
        {.id = "file.new.project",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Book..."),
         .menuPath = "FILE/New Book...",
         .menuOrder = 20,
         .shortcut = KeyboardShortcut(Qt::Key_N, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onNewProject,
         .showInToolbar = true},

        {.id = "file.open",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Open Book..."),
         .menuPath = "FILE/Open Book...",
         .menuOrder = 25,
         .shortcut = KeyboardShortcut(Qt::Key_O, Qt::ControlModifier),
         .execute = callbacks.onOpenDocument,
         .showInToolbar = true},

        // Recent Books - dynamic submenu (registered separately)

        // Ctrl+F4, as Windows programs close a document. Not Ctrl+W: next to Ctrl+S and Ctrl+E,
        // it would close the book by mistake while writing.
        {.id = "file.close",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Close Book"),
         .menuPath = "FILE/Close Book",
         .menuOrder = 40,
         .addSeparatorAfter = true,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_F4, Qt::ControlModifier),
         .execute = callbacks.onCloseDocument,
         .showInToolbar = true},

        {.id = "file.save",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Save"),
         .menuPath = "FILE/Save",
         .menuOrder = 50,
         .shortcut = KeyboardShortcut(Qt::Key_S, Qt::ControlModifier),
         .execute = callbacks.onSaveDocument,
         .showInToolbar = true},

        {.id = "file.saveAs",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Save &As..."),
         .menuPath = "FILE/Save As...",
         .menuOrder = 60,
         .shortcut = KeyboardShortcut(Qt::Key_S, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onSaveAsDocument,
         .showInToolbar = true},

        // The book and every open file outside it; no shortcut of its own
        {.id = "file.saveAll",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Save A&ll"),
         .menuPath = "FILE/Save All",
         .menuOrder = 70,
         .execute = callbacks.onSaveAll,
         .showInToolbar = true},

        // The versions of the text in front (VersionsCoordinator): Alt+Shift with the letter, as
        // the pastes (Cmd+Option+Shift on macOS, where Option with a letter types a character)
        {.id = "file.saveVersion",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Save &Version..."),
         .menuPath = "FILE/Save Version...",
         .menuOrder = 72,
         .shortcut = KeyboardShortcut(Qt::Key_S, keys.pasteModifiers),
         .showInToolbar = true},
        {.id = "file.versionHistory",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Version &History..."),
         .menuPath = "FILE/Version History...",
         .menuOrder = 74,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_H, keys.pasteModifiers),
         .showInToolbar = true},

        // Import submenu: DOCX, Markdown, Plain Text, Scrivener Project and Other Formats open the
        // window of the import (BookImportCoordinator)
        {.id = "file.import.docx",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&DOCX Document..."),
         .menuPath = "FILE/Import/DOCX Document...",
         .menuOrder = 80},
        {.id = "file.import.markdown",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Markdown..."),
         .menuPath = "FILE/Import/Markdown...",
         .menuOrder = 84},
        {.id = "file.import.text",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Plain &Text..."),
         .menuPath = "FILE/Import/Plain Text...",
         .menuOrder = 86},
        {.id = "file.import.scrivener",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Scrivener Project..."),
         .menuPath = "FILE/Import/Scrivener Project...",
         .menuOrder = 87},
        // The formats of the plugins (core::IImporter); greyed out while no plugin has one
        {.id = "file.import.plugin",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Other Formats..."),
         .menuPath = "FILE/Import/Other Formats...",
         .menuOrder = 88,
         .addSeparatorAfter = true},
        {.id = "file.import.pdf",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&PDF Reference..."),
         .menuPath = "FILE/Import/PDF Reference...",
         .menuOrder = 90,
         .phase = 2},

        // The archive of a whole book, after the formats (as at the end of Export)
        {.id = "file.import.archive",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Project &Archive..."),
         .menuPath = "FILE/Import/Project Archive...",
         .menuOrder = 89,
         .addSeparatorAfter = true,
         .execute = callbacks.onImportArchive,
         .showInToolbar = true},

        // Export submenu: PDF, DOCX, EPUB and Markdown, all of the program, open the window of the
        // export (BookExportCoordinator); the separator only before the formats not made yet
        {.id = "file.export.pdf",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&PDF..."),
         .menuPath = "FILE/Export/PDF",
         .menuOrder = 120},
        {.id = "file.export.docx",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&DOCX..."),
         .menuPath = "FILE/Export/DOCX",
         .menuOrder = 130},
        {.id = "file.export.epub",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&EPUB..."),
         .menuPath = "FILE/Export/EPUB",
         .menuOrder = 140},
        {.id = "file.export.markdown",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Markdown..."),
         .menuPath = "FILE/Export/Markdown",
         .menuOrder = 150,
         .addSeparatorAfter = true},
        {.id = "file.export.icml",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&InDesign ICML"),
         .menuPath = "FILE/Export/InDesign ICML",
         .menuOrder = 170,
         .phase = 3},
        {.id = "file.export.latex",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&LaTeX"),
         .menuPath = "FILE/Export/LaTeX",
         .menuOrder = 180,
         .phase = 3},
        {.id = "file.export.settings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Export &Settings..."),
         .menuPath = "FILE/Export/Export Settings...",
         .menuOrder = 190,
         .addSeparatorAfter = true,
         .phase = 2},

        // Export Archive (priority 195 = end of Export submenu)
        {.id = "file.export.archive",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Project &Archive..."),
         .menuPath = "FILE/Export/Project Archive...",
         .menuOrder = 195,
         .execute = callbacks.onExportArchive,
         .showInToolbar = true},

        // The window of the print (BookExportCoordinator); Ctrl+P, as in the word processors
        {.id = "file.print",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Print..."),
         .menuPath = "FILE/Print...",
         .menuOrder = 197,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_P, Qt::ControlModifier),
         .showInToolbar = true},

        // Alt+F4 (Cmd+Q on macOS, see SHORTCUTS): it closes the window on Windows and on Linux
        // desktops anyway; the menu shows it, and it works also where the window manager leaves
        // it to the program
        {.id = "file.exit",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "E&xit"),
         .menuPath = "FILE/Exit",
         .menuOrder = 200,
         .shortcut = keys.exitShortcut,
         .execute = callbacks.onExit,
         .showInToolbar = true},
    });
    return registerCommands(registry, fileMenu);
}

// =========================================================================
// EDIT MENU
// =========================================================================

/// The commands of the Edit menu; the number of the commands
int registerEditMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                     const SystemKeys& keys) {
    const auto editMenu = std::to_array<MenuCommand>({
        {.id = "edit.undo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Undo"),
         .menuPath = "EDIT/Undo",
         .menuOrder = 10,
         .shortcut = KeyboardShortcut(Qt::Key_Z, Qt::ControlModifier),
         .execute = callbacks.onUndo,
         .showInToolbar = true},

        // Ctrl+Y; the editor takes Ctrl+Shift+Z for it too
        {.id = "edit.redo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Redo"),
         .menuPath = "EDIT/Redo",
         .menuOrder = 20,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_Y, Qt::ControlModifier),
         .execute = callbacks.onRedo,
         .showInToolbar = true},

        {.id = "edit.cut",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Cu&t"),
         .menuPath = "EDIT/Cut",
         .menuOrder = 30,
         .shortcut = KeyboardShortcut(Qt::Key_X, Qt::ControlModifier),
         .execute = callbacks.onCut,
         .showInToolbar = true},

        // The selection, or the paragraph with the cursor, to a new clipping of the Workshop
        // (ClippingsCoordinator gives it its callback). Ctrl+Shift+X: Cut with Shift
        {.id = "edit.cutToClippings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Cut to Clippi&ngs"),
         .menuPath = "EDIT/Cut to Clippings",
         .menuOrder = 35,
         .shortcut = KeyboardShortcut(Qt::Key_X, Qt::ControlModifier | Qt::ShiftModifier)},

        {.id = "edit.copy",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Copy"),
         .menuPath = "EDIT/Copy",
         .menuOrder = 40,
         .shortcut = KeyboardShortcut(Qt::Key_C, Qt::ControlModifier),
         .execute = callbacks.onCopy,
         .showInToolbar = true},

        {.id = "edit.paste",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Paste"),
         .menuPath = "EDIT/Paste",
         .menuOrder = 50,
         .shortcut = KeyboardShortcut(Qt::Key_V, Qt::ControlModifier),
         .execute = callbacks.onPaste,
         .showInToolbar = true},

        // Text of other programs in each of the paste modes, whatever Paste does (Settings >
        // Editor > General): without formatting with Ctrl+Shift+V, as in LibreOffice and the
        // browsers, the others with Alt+Shift (Option+Shift+Cmd on macOS); Ctrl+Alt is AltGr
        {.id = "edit.pasteSourceFormatting",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Paste with Source Formatt&ing"),
         .menuPath = "EDIT/Paste with Source Formatting",
         .menuOrder = 52,
         .shortcut = KeyboardShortcut(Qt::Key_V, keys.pasteModifiers),
         .execute = callbacks.onPasteSourceFormatting},
        {.id = "edit.pasteMergeFormatting",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Paste and &Merge Formatting"),
         .menuPath = "EDIT/Paste and Merge Formatting",
         .menuOrder = 54,
         .shortcut = KeyboardShortcut(Qt::Key_M, keys.pasteModifiers),
         .execute = callbacks.onPasteMergeFormatting},
        {.id = "edit.pasteTextOnly",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Paste Text Onl&y"),
         .menuPath = "EDIT/Paste Text Only",
         .menuOrder = 51,
         .shortcut = KeyboardShortcut(Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onPasteTextOnly},

        // The window of the forms of the clipboard's content (no keys: Ctrl+Shift+V pastes the text
        // only, Ctrl+Alt+V of Word is AltGr+V)
        {.id = "edit.pasteSpecial",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Paste &Special..."),
         .menuPath = "EDIT/Paste Special...",
         .menuOrder = 60,
         .execute = callbacks.onPasteSpecial},
        // Delete: in the text and the fields the key deletes the selection itself (and the
        // character after the cursor without one); the command takes it elsewhere, greyed out
        {.id = "edit.delete",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Delete"),
         .menuPath = "EDIT/Delete",
         .menuOrder = 70,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_Delete, Qt::NoModifier),
         .execute = callbacks.onDelete},

        {.id = "edit.selectAll",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Select &All"),
         .menuPath = "EDIT/Select All",
         .menuOrder = 80,
         .shortcut = KeyboardShortcut(Qt::Key_A, Qt::ControlModifier),
         .execute = callbacks.onSelectAll,
         .showInToolbar = true},

        {.id = "edit.selectWord",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Select &Word"),
         .menuPath = "EDIT/Select Word",
         .menuOrder = 90,
         .execute = callbacks.onSelectWord},
        {.id = "edit.selectParagraph",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Select Paragrap&h"),
         .menuPath = "EDIT/Select Paragraph",
         .menuOrder = 100,
         .addSeparatorAfter = true,
         .execute = callbacks.onSelectParagraph},

        // OpenSpec #00030: Added keyboard shortcuts for Find operations
        {.id = "edit.find",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Find..."),
         .menuPath = "EDIT/Find...",
         .menuOrder = 110,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_F, Qt::ControlModifier),
         .execute = callbacks.onFind},
        {.id = "edit.findNext",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Find Ne&xt"),
         .menuPath = "EDIT/Find Next",
         .menuOrder = 120,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_F3, Qt::NoModifier),
         .execute = callbacks.onFindNext},
        {.id = "edit.findPrevious",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Find Pre&vious"),
         .menuPath = "EDIT/Find Previous",
         .menuOrder = 130,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_F3, Qt::ShiftModifier),
         .execute = callbacks.onFindPrevious},
        {.id = "edit.findReplace",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Find && Rep&lace..."),
         .menuPath = "EDIT/Find & Replace...",
         .menuOrder = 112,
         .phase = 1,
         .shortcut = keys.replaceShortcut,
         .execute = callbacks.onFindReplace},
        // Find in Book: the Search panel, in all the texts of the book (BookSearchCoordinator gives
        // it its callback), with the key other editors give their search in all the files
        {.id = "edit.findInBook",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Find in &Book..."),
         .menuPath = "EDIT/Find in Book...",
         .menuOrder = 114,
         .shortcut = KeyboardShortcut(Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier)},
        // A page, a heading, a note, an image, a table or an annotation of the text, with Word's
        // Ctrl+G (GoToCoordinator gives it its callback)
        {.id = "edit.goTo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Go To..."),
         .menuPath = "EDIT/Go To...",
         .menuOrder = 151,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_G, Qt::ControlModifier)},

        // The to-dos not done yet; AnnotationsCoordinator gives them their callbacks. In a submenu:
        // the Edit menu has no letter left for one more access key of its own
        {.id = "edit.nextTodo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ne&xt To Do"),
         .menuPath = "EDIT/To Dos/Next To Do",
         .menuOrder = 152,
         .shortcut = keys.nextTodoShortcut},
        {.id = "edit.previousTodo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Previ&ous To Do"),
         .menuPath = "EDIT/To Dos/Previous To Do",
         .menuOrder = 154,
         .addSeparatorAfter = true,
         .shortcut = keys.previousTodoShortcut},

        // Preferences... opens the window the Edit menu has as Settings..., the name the texts that
        // point to it give it: the menu has it once, and the command stays for the keys and the
        // toolbars the writer gave it
        {.id = "edit.preferences",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Pr&eferences..."),
         .menuPath = "EDIT/Preferences...",
         .menuOrder = 160,
         .execute = callbacks.onSettings,
         .showInMenu = false},

        // OpenSpec #00037: edit.settings command (alias for Settings dialog, used in Quick Actions
        // toolbar)
        {.id = "edit.settings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "S&ettings..."),
         .menuPath = "EDIT/Settings...",
         .menuOrder = 165,
         .execute = callbacks.onSettings,
         .showInToolbar = true},
    });
    return registerCommands(registry, editMenu);
}

// =========================================================================
// BOOK MENU
// =========================================================================

/// The commands of the Book menu; the number of the commands
int registerBookMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                     const SystemKeys& keys) {
    // What a New command of a kind of the Workshop runs: Add Element with that kind
    const auto newInWorkshop = [&callbacks](const char* kindId) -> std::function<void()> {
        if (!callbacks.onNewWorkshopElement) {
            return {};
        }
        return [add = callbacks.onNewWorkshopElement, kindId]() {
            add(QString::fromLatin1(kindId));
        };
    };

    const auto bookMenu = std::to_array<MenuCommand>({
        // Add... for what is in front: right after the element in the editor, else in the whole
        // book (MainWindow)
        {.id = "book.addElement",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Add..."),
         .menuPath = "BOOK/Add...",
         .menuOrder = 5,
         .addSeparatorAfter = true,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_Return, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onAddElement},

        // The open book names it after its main texts, "New Story..." (MainWindow)
        {.id = "book.newChapter",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&New Chapter..."),
         .menuPath = "BOOK/New Chapter...",
         .menuOrder = 10,
         .phase = 1,
         .execute = callbacks.onNewChapter,
         .showInToolbar = true},

        // A new book of the series, with the same Workshop; the book becomes its first volume
        // (MainWindow)
        {.id = "book.newVolume",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Volume..."),
         .menuPath = "BOOK/New Volume...",
         .menuOrder = 72,
         .phase = 1,
         .execute = callbacks.onNewVolume,
         .showInToolbar = true},

        // A book of the program copied into the series as a new volume, its Workshop joined to the
        // series' (MainWindow)
        {.id = "book.joinVolume",
         //: In Polish: Dołącz książkę &jako tom...
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Join Book as Volume..."),
         .menuPath = "BOOK/Join Book as Volume...",
         .menuOrder = 73,
         .addSeparatorAfter = true,
         .phase = 1,
         .execute = callbacks.onJoinVolume,
         .showInToolbar = true},

        {.id = "book.newScene",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Scene..."),
         .menuPath = "BOOK/New Scene...",
         .menuOrder = 20,
         .phase = 1},

        // One picture over a left and a right page, right after the element in front or chosen
        // in the Navigator (MainWindow)
        {.id = "book.newSpread",
         //: A spread: one picture over two pages of the book. In Polish (the letters of the
         //: other items of the menu Książka are all taken, so B of the word obraz): Nowa
         //: rozkładówka z o&brazem...
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New Sp&read..."),
         .menuPath = "BOOK/New Spread...",
         .menuOrder = 25,
         .phase = 1,
         .execute = callbacks.onNewSpread},

        // The kinds of the Workshop: Add Element with the kind chosen, when the program has its
        // editor (MainWindow greys them out until then, saying why)

        {.id = "book.newCharacter",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Character..."),
         .menuPath = "BOOK/New Character...",
         .menuOrder = 30,
         .phase = 1,
         .execute = newInWorkshop("character"),
         .showInToolbar = true},

        {.id = "book.newLocation",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Location..."),
         .menuPath = "BOOK/New Location...",
         .menuOrder = 40,
         .phase = 1,
         .execute = newInWorkshop("location"),
         .showInToolbar = true},

        {.id = "book.newItem",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Item..."),
         .menuPath = "BOOK/New Item...",
         .menuOrder = 50,
         .phase = 1,
         .execute = newInWorkshop("item")},

        {.id = "book.newMindMap",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Mind Map..."),
         .menuPath = "BOOK/New Mind Map...",
         .menuOrder = 60,
         .phase = 1,
         .execute = newInWorkshop("mindmap")},
        {.id = "book.newTimeline",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "New &Timeline..."),
         .menuPath = "BOOK/New Timeline...",
         .menuOrder = 70,
         .addSeparatorAfter = true,
         .phase = 1,
         .execute = newInWorkshop("timeline")},

        // The cards in the text (CardsInTextCoordinator gives them their callbacks): the paragraph
        // at the cursor linked with a card, and the card whose name the cursor is in, else the
        // first card of its paragraph, opened. Alt+Shift with a letter, as the other commands of
        // the text (Option+Shift+Cmd on macOS): free in the program and in the systems
        {.id = "book.linkParagraphCard",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Link Paragraph &with Card..."),
         .menuPath = "BOOK/Link Paragraph with Card...",
         .menuOrder = 75,
         .shortcut = KeyboardShortcut(Qt::Key_K, keys.pasteModifiers)},
        {.id = "book.openCardAtCursor",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Open Card at Cursor"),
         .menuPath = "BOOK/Open Card at Cursor",
         .menuOrder = 76,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_O, keys.pasteModifiers)},

        // The text from the cursor to a new text right after the text in front, named after the
        // texts of the book, as New Chapter... (MainWindow); ChapterBreakCoordinator gives it its
        // callback
        {.id = "book.chapterBreak",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Chapter Brea&k"),
         .menuPath = "BOOK/Chapter Break",
         .menuOrder = 80},

        // The same as Insert > Scene Break
        {.id = "book.sceneBreak",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Sc&ene Break"),
         .menuPath = "BOOK/Scene Break",
         .menuOrder = 90,
         .addSeparatorAfter = true,
         .execute = callbacks.onInsertSceneBreak},

        // The plan of the book: its texts as cards (the board), in a table (the outline) or in the
        // order of the story (the chronology), on one tab; in the Book menu, since every letter of
        // the names has a command of the View menu
        {.id = "view.plotBoard",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Book Plan"),
         .menuPath = "BOOK/Book Plan",
         .menuOrder = 92,
         .shortcut = KeyboardShortcut(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onPlotBoard},
        {.id = "view.outline",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "O&utline"),
         .menuPath = "BOOK/Outline",
         .menuOrder = 94,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onOutline},
        // The card For Publishers on its tab: the set, the versions of its texts and their
        // templates, as Workshop > For Publishers in the Navigator
        {.id = "book.publishing",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&For Publishers"),
         .menuPath = "BOOK/For Publishers",
         .menuOrder = 95,
         .execute = callbacks.onPublishing},
        // The book's dictionary on its tab: its names, spelling rules and words (no keys);
        // BookDictionaryCoordinator gives it its callback
        {.id = "book.dictionary",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Book &Dictionary..."),
         .menuPath = "BOOK/Book Dictionary...",
         .menuOrder = 96},

        {.id = "book.properties",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Book &Properties..."),
         .menuPath = "BOOK/Book Properties...",
         .menuOrder = 100,
         .phase = 1,
         .execute = callbacks.onBookProperties,
         .showInToolbar = true},
    });
    return registerCommands(registry, bookMenu);
}

// =========================================================================
// INSERT MENU
// =========================================================================

/// The commands of the Insert menu; the number of the commands
int registerInsertMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                       const SystemKeys& keys) {
    // What a command that types characters runs
    const auto insertCharacters = [&callbacks](const QString& characters) -> std::function<void()> {
        if (!callbacks.onInsertCharacters) {
            return {};
        }
        return [onInsert = callbacks.onInsertCharacters, characters]() { onInsert(characters); };
    };

    const auto insertMenu = std::to_array<MenuCommand>({
        // An image: the system window choosing a picture, copied into the book's folder of
        // images (no keys, as in Word)
        {.id = "insert.image",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Image..."),
         .menuPath = "INSERT/Image...",
         .menuOrder = 10,
         .phase = 1,
         .execute = callbacks.onInsertImage},
        // A table: the window of its columns and rows (no keys: Ctrl+F12 of LibreOffice switches
        // the workspaces of Xfce)
        {.id = "insert.table",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ta&ble..."),
         .menuPath = "INSERT/Table...",
         .menuOrder = 20,
         .phase = 1,
         .execute = callbacks.onInsertTable},
        // The numbered captions: the caption of the image at the cursor (Ctrl+Shift+G, free in the
        // program and in the systems; also with the cursor just after the image), a cross-reference
        // to a caption and the list of figures. CaptionCoordinator gives them their callbacks.
        {.id = "insert.caption",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Caption..."),
         .menuPath = "INSERT/Caption...",
         .menuOrder = 22,
         .shortcut = KeyboardShortcut(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier)},
        {.id = "insert.crossReference",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Cross-&Reference..."),
         .menuPath = "INSERT/Cross-Reference...",
         .menuOrder = 24},
        {.id = "insert.figureList",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "List of Fi&gures"),
         .menuPath = "INSERT/List of Figures",
         .menuOrder = 26},
        // A link: the window of its text and address, on a link of the text its editing (Ctrl+K,
        // as in Word and LibreOffice)
        {.id = "insert.link",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Link..."),
         .menuPath = "INSERT/Link...",
         .menuOrder = 30,
         .addSeparatorAfter = true,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_K, Qt::ControlModifier),
         .execute = callbacks.onInsertLink},

        // A note: its number at the cursor and the frame of its text (Alt+Shift+F and Alt+Shift+E,
        // on macOS Shift+Option+Cmd; Word's Ctrl+Alt+F and Ctrl+Alt+D are AltGr on Polish
        // keyboards). FootnoteCoordinator gives them their callbacks.
        {.id = "insert.footnote",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "F&ootnote"),
         .menuPath = "INSERT/Footnote",
         .menuOrder = 40,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_F, keys.pasteModifiers)},
        {.id = "insert.endnote",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Endnote"),
         .menuPath = "INSERT/Endnote",
         .menuOrder = 50,
         .phase = 1,
         .shortcut = KeyboardShortcut(Qt::Key_E, keys.pasteModifiers)},

        // Annotations on the text; AnnotationsCoordinator gives them their callbacks. Add
        // Annotation opens a small menu of the kinds at the cursor. Not Ctrl+M (it minimizes
        // the window on macOS), nor Ctrl+Alt+letter (AltGr on Polish keyboards). Add Comment,
        // Add To Do and Add Note are also in the text's context menu: their access keys are
        // unique there too, beside Cut, Copy and Paste.
        {.id = "insert.annotation",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Add &Annotation..."),
         .menuPath = "INSERT/Add Annotation...",
         .menuOrder = 70,
         .shortcut = KeyboardShortcut(Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier)},
        {.id = "insert.comment",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Add Co&mment"),
         .menuPath = "INSERT/Add Comment",
         .menuOrder = 71},
        {.id = "insert.todo",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Add To &Do"),
         .menuPath = "INSERT/Add To Do",
         .menuOrder = 72},
        {.id = "insert.note",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Add &Note"),
         .menuPath = "INSERT/Add Note",
         .menuOrder = 73,
         .addSeparatorAfter = true},

        {.id = "insert.specialChar",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Special Character..."),
         .menuPath = "INSERT/Special Character...",
         .menuOrder = 80,
         .execute = callbacks.onSpecialCharacter},
        // The favorites, the characters used last and a search at the cursor. Ctrl+Shift+I: I as
        // insert, beside Ctrl+I (italic); neither the program nor the systems have it (Ctrl+Shift+E
        // and Ctrl+. pick an emoji on some Linux desktops, Ctrl+Shift+U types a code there)
        {.id = "insert.quickCharacter",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Quick Character"),
         .menuPath = "INSERT/Quick Character",
         .menuOrder = 81,
         .shortcut = KeyboardShortcut(Qt::Key_I, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onQuickCharacter},

        // Formatting Character: the characters of the typesetting a keyboard does not have, as in
        // Word and LibreOffice, with Word's keys. Ctrl+_ is Ctrl+Shift+- (the keys are written
        // as the list of shortcuts records them)
        {.id = "insert.noBreakSpace",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Non-breaking Space"),
         .menuPath = "INSERT/Formatting Character/Non-breaking Space",
         .menuOrder = 82,
         .shortcut = KeyboardShortcut(Qt::Key_Space, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = insertCharacters(QString(QChar(0x00A0)))},
        {.id = "insert.nonBreakingHyphen",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Non-breaking &Hyphen"),
         .menuPath = "INSERT/Formatting Character/Non-breaking Hyphen",
         .menuOrder = 83,
         .shortcut = KeyboardShortcut(Qt::Key_Underscore, Qt::ControlModifier),
         .execute = insertCharacters(QString(QChar(0x2011)))},
        {.id = "insert.optionalHyphen",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Optional Hyphen"),
         .menuPath = "INSERT/Formatting Character/Optional Hyphen",
         .menuOrder = 84,
         .addSeparatorAfter = true,
         .execute = insertCharacters(QString(QChar(0x00AD)))},
        {.id = "insert.enDash",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&En Dash"),
         .menuPath = "INSERT/Formatting Character/En Dash",
         .menuOrder = 85,
         .shortcut = keys.enDashShortcut,
         .execute = insertCharacters(QString(QChar(0x2013)))},
        {.id = "insert.emDash",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "E&m Dash"),
         .menuPath = "INSERT/Formatting Character/Em Dash",
         .menuOrder = 86,
         .shortcut = keys.emDashShortcut,
         .execute = insertCharacters(QString(QChar(0x2014)))},
        // The list of quick insert at the cursor with all its items, as @ and # typed at the start
        // of a word open it. Ctrl+Shift+W: the program has no other command on it
        {.id = "insert.quickInsert",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Q&uick Insert..."),
         .menuPath = "INSERT/Quick Insert...",
         .menuOrder = 87,
         .shortcut = KeyboardShortcut(Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onQuickInsert},
        // A clipping of the Workshop at the cursor, or where it was cut from (ClippingsCoordinator
        // gives it its callback); Alt+Shift with X, as the pastes have Alt+Shift with a letter
        {.id = "insert.clipping",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Clipping from the &Workshop..."),
         .menuPath = "INSERT/Clipping from the Workshop...",
         .menuOrder = 88,
         .shortcut = KeyboardShortcut(Qt::Key_X, keys.pasteModifiers)},
        // Today's date or time as text or as a field (FieldCoordinator gives the callbacks)
        {.id = "insert.dateTime",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Date && &Time..."),
         .menuPath = "INSERT/Date & Time...",
         .menuOrder = 90},
        {.id = "insert.field",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Field..."),
         .menuPath = "INSERT/Field...",
         .menuOrder = 100,
         .addSeparatorAfter = true},
        // The date (in the format chosen last) and the time at once, as text, as Word's
        // Alt+Shift+D and Alt+Shift+T: no menu has them, Settings > Keyboard Shortcuts lists them
        // under Insert
        {.id = "insert.date",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Today's Date as Text"),
         .menuPath = "INSERT/Today's Date as Text",
         .menuOrder = 91,
         .shortcut = KeyboardShortcut(Qt::Key_D, keys.pasteModifiers),
         .showInMenu = false},
        {.id = "insert.time",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Current Time as Text"),
         .menuPath = "INSERT/Current Time as Text",
         .menuOrder = 92,
         .shortcut = KeyboardShortcut(Qt::Key_T, keys.pasteModifiers),
         .showInMenu = false},

        // The objects of the text (editor/paragraph_styles.h): each a block of its own. Ctrl+Enter
        // as in Word and LibreOffice; the annotation frame keeps it for its text
        {.id = "insert.horizontalLine",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Hori&zontal Line"),
         .menuPath = "INSERT/Horizontal Line",
         .menuOrder = 110,
         .execute = callbacks.onInsertHorizontalLine},
        {.id = "insert.sceneBreak",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Scene Brea&k"),
         .menuPath = "INSERT/Scene Break",
         .menuOrder = 120,
         .execute = callbacks.onInsertSceneBreak},
        {.id = "insert.pageBreak",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Page Break"),
         .menuPath = "INSERT/Page Break",
         .menuOrder = 130,
         .shortcut = KeyboardShortcut(Qt::Key_Return, Qt::ControlModifier),
         .execute = callbacks.onInsertPageBreak},
    });
    return registerCommands(registry, insertMenu);
}

// =========================================================================
// FORMAT MENU
// =========================================================================

/// The windows of the Format menu and its Text Style submenu; the number of the commands
int registerFormatMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                       const SystemKeys& keys) {
    // What a command of Text Style runs: the paragraph style of its id
    const auto toStyle = [&callbacks](const char* styleId) -> std::function<void()> {
        if (!callbacks.onParagraphStyle) {
            return {};
        }
        return [onStyle = callbacks.onParagraphStyle, id = QString::fromLatin1(styleId)]() {
            onStyle(id);
        };
    };

    const auto formatMenu = std::to_array<MenuCommand>({
        // The windows of the selected text and paragraphs (gui/dialogs/font_dialog.h,
        // paragraph_dialog.h). Ctrl+D as in Word
        {.id = "format.font",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Font..."),
         .menuPath = "FORMAT/Font...",
         .menuOrder = 10,
         .shortcut = KeyboardShortcut(Qt::Key_D, Qt::ControlModifier),
         .execute = callbacks.onFont},
        {.id = "format.paragraph",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Paragraph..."),
         .menuPath = "FORMAT/Paragraph...",
         .menuOrder = 20,
         .execute = callbacks.onParagraph},
        // The formats of the levels of the list in the selected paragraphs
        // (gui/dialogs/list_dialogs.h)
        {.id = "format.bulletsNumbering",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Bullets and Numberin&g..."),
         .menuPath = "FORMAT/Bullets and Numbering...",
         .menuOrder = 25,
         .execute = callbacks.onBulletsNumbering},
        // The format of the pages and their margins: Settings > Editor > Pages and Margins, where
        // a writer looks for them in an editor (Polish: Strona i mar&ginesy...)
        {.id = "format.page",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Page Si&ze and Margins..."),
         .menuPath = "FORMAT/Page Size and Margins...",
         .menuOrder = 26,
         .execute = callbacks.onPageSettings},
        // How the book numbers its notes and where its endnotes are; in the Format menu, as the
        // Insert menu has a key for each letter of its names (Polish: U&stawienia przypisów...)
        {.id = "insert.footnoteSettings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Foo&tnote Layout..."),
         .menuPath = "FORMAT/Footnote Layout...",
         .menuOrder = 27,
         .addSeparatorAfter = true,
         .phase = 1},

        // Text Style submenu: the paragraph styles every book has (the package "Base"), by the ids
        // of editor/paragraph_styles.h; the menu adds the other styles of the book after Code.
        // Alt with a digit (Option+Cmd on macOS): Alt with a letter opens the menus
        {.id = "format.style.heading1",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Heading &1"),
         .menuPath = "FORMAT/Text Style/Heading 1",
         .menuOrder = 30,
         .shortcut = KeyboardShortcut(Qt::Key_1, keys.styleModifiers),
         .execute = toStyle("heading_1")},
        {.id = "format.style.heading2",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Heading &2"),
         .menuPath = "FORMAT/Text Style/Heading 2",
         .menuOrder = 40,
         .shortcut = KeyboardShortcut(Qt::Key_2, keys.styleModifiers),
         .execute = toStyle("heading_2")},
        {.id = "format.style.heading3",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Heading &3"),
         .menuPath = "FORMAT/Text Style/Heading 3",
         .menuOrder = 50,
         .shortcut = KeyboardShortcut(Qt::Key_3, keys.styleModifiers),
         .execute = toStyle("heading_3")},
        {.id = "format.style.body",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Normal"),
         .menuPath = "FORMAT/Text Style/Normal",
         .menuOrder = 60,
         .shortcut = KeyboardShortcut(Qt::Key_0, keys.styleModifiers),
         .execute = toStyle("normal")},
        {.id = "format.style.quote",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Quote"),
         .menuPath = "FORMAT/Text Style/Quote",
         .menuOrder = 70,
         .execute = toStyle("quote")},
        {.id = "format.style.dialogue",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Dialogue"),
         .menuPath = "FORMAT/Text Style/Dialogue",
         .menuOrder = 75,
         .execute = toStyle("dialogue")},
        {.id = "format.style.code",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Code"),
         .menuPath = "FORMAT/Text Style/Code",
         .menuOrder = 80,
         .addSeparatorAfter = true,
         .execute = toStyle("code")},
        // The styles of the book: a new one from the paragraph at the cursor, the one at the cursor
        // changed or deleted, all of them in one window (gui/style_coordinator.h)
        {.id = "format.style.new",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ne&w Style..."),
         .menuPath = "FORMAT/Text Style/New Style...",
         .menuOrder = 82,
         .phase = 1},
        {.id = "format.style.modify",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Modi&fy Style..."),
         .menuPath = "FORMAT/Text Style/Modify Style...",
         .menuOrder = 84,
         .phase = 1},
        {.id = "format.style.delete",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Dele&te Style"),
         .menuPath = "FORMAT/Text Style/Delete Style",
         .menuOrder = 86,
         .phase = 1},
        {.id = "format.style.manage",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Manage Styles..."),
         .menuPath = "FORMAT/Text Style/Manage Styles...",
         .menuOrder = 90,
         .addSeparatorAfter = true,
         .phase = 1},
    });
    return registerCommands(registry, formatMenu);
}

/// The formats of the characters in the Format menu: Bold, Italic, Underline, Text Effects and
/// Change Case; the number of the commands
int registerCharacterFormats(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    // What a command of Change Case runs
    const auto toCase = [&callbacks](editor::CaseChange change) -> std::function<void()> {
        if (!callbacks.onChangeCase) {
            return {};
        }
        return [onCase = callbacks.onChangeCase, change]() { onCase(change); };
    };

    const auto characterFormats = std::to_array<MenuCommand>({
        // OpenSpec #00030: Added standard formatting shortcuts (Ctrl+B/I/U)
        // OpenSpec #00042 Phase 7.2: Connected to toolbar and editor
        {.id = "format.bold",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Bold"),
         .menuPath = "FORMAT/Bold",
         .menuOrder = 100,
         .shortcut = KeyboardShortcut(Qt::Key_B, Qt::ControlModifier),
         .execute = callbacks.onFormatBold,
         .showInToolbar = true},
        {.id = "format.italic",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Italic"),
         .menuPath = "FORMAT/Italic",
         .menuOrder = 110,
         .shortcut = KeyboardShortcut(Qt::Key_I, Qt::ControlModifier),
         .execute = callbacks.onFormatItalic,
         .showInToolbar = true},
        {.id = "format.underline",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Underline"),
         .menuPath = "FORMAT/Underline",
         .menuOrder = 120,
         .shortcut = KeyboardShortcut(Qt::Key_U, Qt::ControlModifier),
         .execute = callbacks.onFormatUnderline,
         .showInToolbar = true},

        // Text Effects submenu: in the Format menu each item needs an access key of its own,
        // and the menu has more items than its texts have letters. The keys of the indexes as in
        // LibreOffice, those of the capitals as in Word
        {.id = "format.strikethrough",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Stri&kethrough"),
         .menuPath = "FORMAT/Text Effects/Strikethrough",
         .menuOrder = 122,
         .execute = callbacks.onFormatStrikethrough,
         .showInToolbar = true},
        {.id = "format.superscript",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Su&perscript"),
         .menuPath = "FORMAT/Text Effects/Superscript",
         .menuOrder = 124,
         .shortcut = KeyboardShortcut(Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onSuperscript,
         .showInToolbar = true},
        {.id = "format.subscript",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Su&bscript"),
         .menuPath = "FORMAT/Text Effects/Subscript",
         .menuOrder = 126,
         .shortcut = KeyboardShortcut(Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onSubscript,
         .showInToolbar = true},
        {.id = "format.smallCaps",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "S&mall Caps"),
         .menuPath = "FORMAT/Text Effects/Small Caps",
         .menuOrder = 127,
         .shortcut = KeyboardShortcut(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onSmallCaps,
         .showInToolbar = true},
        {.id = "format.allCaps",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&All Caps"),
         .menuPath = "FORMAT/Text Effects/All Caps",
         .menuOrder = 128,
         .shortcut = KeyboardShortcut(Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onAllCaps,
         .showInToolbar = true},

        // Change Case submenu, as in Word: each text shows its case
        {.id = "format.case.sentence",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Sentence case"),
         .menuPath = "FORMAT/Change Case/Sentence case",
         .menuOrder = 131,
         .execute = toCase(editor::CaseChange::Sentence)},
        {.id = "format.case.lower",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&lowercase"),
         .menuPath = "FORMAT/Change Case/lowercase",
         .menuOrder = 132,
         .execute = toCase(editor::CaseChange::Lower)},
        {.id = "format.case.upper",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&UPPERCASE"),
         .menuPath = "FORMAT/Change Case/UPPERCASE",
         .menuOrder = 133,
         .execute = toCase(editor::CaseChange::Upper)},
        {.id = "format.case.capitalize",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Capitalize Each Word"),
         .menuPath = "FORMAT/Change Case/Capitalize Each Word",
         .menuOrder = 134,
         .execute = toCase(editor::CaseChange::Capitalize)},
        {.id = "format.case.toggle",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&tOGGLE cASE"),
         .menuPath = "FORMAT/Change Case/tOGGLE cASE",
         .menuOrder = 135,
         .addSeparatorAfter = true,
         .execute = toCase(editor::CaseChange::Toggle)},
    });
    return registerCommands(registry, characterFormats);
}

/// The formats of the paragraphs in the Format menu: Align Text with the tab guides, the indents
/// and the lists; the number of the commands
int registerParagraphFormats(CommandRegistry& registry, const CommandCallbacks& callbacks,
                             const SystemKeys& keys) {
    // What a command of the tab guides runs
    const auto tabGuide = [&callbacks](TabGuideCommand command) -> std::function<void()> {
        if (!callbacks.onTabGuide) {
            return {};
        }
        return [onTabGuide = callbacks.onTabGuide, command]() { onTabGuide(command); };
    };

    const auto paragraphFormats = std::to_array<MenuCommand>({
        // Align Text submenu, for the access keys as Text Effects
        {.id = "format.alignLeft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Align &Left"),
         .menuPath = "FORMAT/Align Text/Align Left",
         .menuOrder = 140,
         .shortcut = KeyboardShortcut(Qt::Key_L, Qt::ControlModifier),
         .execute = callbacks.onAlignLeft,
         .showInToolbar = true},
        {.id = "format.alignCenter",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Align &Center"),
         .menuPath = "FORMAT/Align Text/Align Center",
         .menuOrder = 150,
         .shortcut = KeyboardShortcut(Qt::Key_E, Qt::ControlModifier),
         .execute = callbacks.onAlignCenter,
         .showInToolbar = true},
        {.id = "format.alignRight",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Align &Right"),
         .menuPath = "FORMAT/Align Text/Align Right",
         .menuOrder = 160,
         .shortcut = KeyboardShortcut(Qt::Key_R, Qt::ControlModifier),
         .execute = callbacks.onAlignRight,
         .showInToolbar = true},
        {.id = "format.justify",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Justify"),
         .menuPath = "FORMAT/Align Text/Justify",
         .menuOrder = 170,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_J, Qt::ControlModifier),
         .execute = callbacks.onAlignJustify,
         .showInToolbar = true},

        // The tab guides of the text: dashed lines down its pages that a Tab aligns it to, set at
        // the cursor and moved a millimetre at a time from the keys (editor/tab_guides.h).
        // Alt+Shift with G and the arrows on Windows and Linux; on macOS Option+Shift with an arrow
        // selects words, so they have Option+Shift+Cmd, as the pastes
        {.id = "format.tabGuide.toggle",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Set or Remove Tab &Guide"),
         .menuPath = "FORMAT/Align Text/Set or Remove Tab Guide",
         .menuOrder = 172,
         .shortcut = KeyboardShortcut(Qt::Key_G, keys.pasteModifiers),
         .execute = tabGuide(TabGuideCommand::Toggle)},
        {.id = "format.tabGuide.moveLeft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Move Tab Guide Le&ft"),
         .menuPath = "FORMAT/Align Text/Move Tab Guide Left",
         .menuOrder = 174,
         .shortcut = KeyboardShortcut(Qt::Key_Left, keys.pasteModifiers),
         .execute = tabGuide(TabGuideCommand::MoveLeft)},
        {.id = "format.tabGuide.moveRight",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Move Tab Guide Righ&t"),
         .menuPath = "FORMAT/Align Text/Move Tab Guide Right",
         .menuOrder = 176,
         .shortcut = KeyboardShortcut(Qt::Key_Right, keys.pasteModifiers),
         .execute = tabGuide(TabGuideCommand::MoveRight)},
        {.id = "format.tabGuide.removeAll",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Remove All Tab Guide&s"),
         .menuPath = "FORMAT/Align Text/Remove All Tab Guides",
         .menuOrder = 178,
         .execute = tabGuide(TabGuideCommand::RemoveAll)},

        // A list item goes a level down or up (Tab and Shift+Tab at its start), another paragraph
        // a step of the indent (editor/text_lists.h, editor/paragraph_format.h)
        {.id = "format.increaseIndent",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Incre&ase Indent"),
         .menuPath = "FORMAT/Increase Indent",
         .menuOrder = 180,
         .execute = callbacks.onIncreaseIndent,
         .showInToolbar = true},
        {.id = "format.decreaseIndent",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Decrease Indent"),
         .menuPath = "FORMAT/Decrease Indent",
         .menuOrder = 190,
         .addSeparatorAfter = true,
         .execute = callbacks.onDecreaseIndent,
         .showInToolbar = true},

        // As in LibreOffice: F12 and Shift+F12
        {.id = "format.bullets",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Bull&ets"),
         .menuPath = "FORMAT/Bullets",
         .menuOrder = 200,
         .shortcut = KeyboardShortcut(Qt::Key_F12, Qt::ShiftModifier),
         .execute = callbacks.onBullets,
         .showInToolbar = true},
        {.id = "format.numbering",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Numbering"),
         .menuPath = "FORMAT/Numbering",
         .menuOrder = 210,
         .shortcut = KeyboardShortcut(Qt::Key_F12),
         .execute = callbacks.onNumbering,
         .showInToolbar = true},
        // The window gives it its submenu of the sets of list formats (gui/list_sets_menu.h); the
        // command itself, given keys, opens the submenu at the cursor. In Polish: Zesta&wy list
        {.id = "format.listSets",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Pic&k List Set"),
         .menuPath = "FORMAT/Pick List Set",
         .menuOrder = 215,
         .addSeparatorAfter = true,
         .execute = callbacks.onListSets},
    });
    return registerCommands(registry, paragraphFormats);
}

/// The colors of the text and Copy, Paste and Clear Formatting in the Format menu; the number
/// of the commands
int registerFormattingTools(CommandRegistry& registry, const CommandCallbacks& callbacks,
                            const SystemKeys& keys) {
    const auto formattingTools = std::to_array<MenuCommand>({
        // The window gives each its submenu of colors (gui/widgets/color_menu.h); the command
        // itself, a toolbar button, gives the color chosen last
        {.id = "format.fontColor",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "F&ont Color"),
         .menuPath = "FORMAT/Font Color",
         .menuOrder = 220,
         .execute = callbacks.onFontColor,
         .showInToolbar = true},
        {.id = "format.highlightColor",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Highlight Color"),
         .menuPath = "FORMAT/Highlight Color",
         .menuOrder = 225,
         .addSeparatorAfter = true,
         .execute = callbacks.onHighlightColor,
         .showInToolbar = true},

        // Without keys: Ctrl+Shift+C and Ctrl+Shift+V are the clipboard's here (Paste Text Only)
        {.id = "format.copyFormatting",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Cop&y Formatting"),
         .menuPath = "FORMAT/Copy Formatting",
         .menuOrder = 230,
         .execute = callbacks.onCopyFormatting,
         .showInToolbar = true},
        {.id = "format.pasteFormatting",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Paste Fo&rmatting"),
         .menuPath = "FORMAT/Paste Formatting",
         .menuOrder = 235,
         .execute = callbacks.onPasteFormatting,
         .showInToolbar = true},

        // As in Word: Ctrl+Space, and Cmd+\ on macOS, where Cmd+Space opens Spotlight
        {.id = "format.clearFormatting",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Clear For&matting"),
         .menuPath = "FORMAT/Clear Formatting",
         .menuOrder = 240,
         .shortcut = keys.clearFormattingShortcut,
         .execute = callbacks.onClearFormatting},
    });
    return registerCommands(registry, formattingTools);
}

// =========================================================================
// TABLE MENU
// =========================================================================

/// The commands of the Table menu; the number of the commands
int registerTableMenu(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    // The table of the cursor: its rows, columns and cells, its header, the order of its
    // rows, text into a table and back, and its properties (gui/dialogs/table_dialogs.h).
    // Without keys of their own: Alt+Shift+Up and Alt+Shift+Down of the text move its rows
    // (editor/text_keys.h). The access keys are those of the cell's context menu too.
    const auto table = [&callbacks](TableCommand command) {
        return [onTable = callbacks.onTable, command]() {
            if (onTable) {
                onTable(command);
            }
        };
    };

    const auto tableMenu = std::to_array<MenuCommand>({
        {.id = "table.insert",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Insert &Table..."),
         .menuPath = "TABLE/Insert Table...",
         .menuOrder = 10,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::InsertTable)},
        {.id = "table.insertRowsAbove",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Rows &Above"),
         .menuPath = "TABLE/Insert/Rows Above",
         .menuOrder = 20,
         .execute = table(TableCommand::InsertRowsAbove)},
        {.id = "table.insertRowsBelow",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Rows &Below"),
         .menuPath = "TABLE/Insert/Rows Below",
         .menuOrder = 21,
         .execute = table(TableCommand::InsertRowsBelow)},
        {.id = "table.insertColumnsLeft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Columns to the &Left"),
         .menuPath = "TABLE/Insert/Columns to the Left",
         .menuOrder = 22,
         .execute = table(TableCommand::InsertColumnsLeft)},
        {.id = "table.insertColumnsRight",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Columns to the &Right"),
         .menuPath = "TABLE/Insert/Columns to the Right",
         .menuOrder = 23,
         .execute = table(TableCommand::InsertColumnsRight)},
        {.id = "table.deleteRows",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Rows"),
         .menuPath = "TABLE/Delete/Rows",
         .menuOrder = 30,
         .execute = table(TableCommand::DeleteRows)},
        {.id = "table.deleteColumns",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Columns"),
         .menuPath = "TABLE/Delete/Columns",
         .menuOrder = 31,
         .execute = table(TableCommand::DeleteColumns)},
        {.id = "table.deleteTable",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Table"),
         .menuPath = "TABLE/Delete/Table",
         .menuOrder = 32,
         .execute = table(TableCommand::DeleteTable)},
        {.id = "table.selectCell",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "C&ell"),
         .menuPath = "TABLE/Select/Cell",
         .menuOrder = 40,
         .execute = table(TableCommand::SelectCell)},
        {.id = "table.selectRow",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Row"),
         .menuPath = "TABLE/Select/Row",
         .menuOrder = 41,
         .execute = table(TableCommand::SelectRow)},
        {.id = "table.selectColumn",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Column"),
         .menuPath = "TABLE/Select/Column",
         .menuOrder = 42,
         .execute = table(TableCommand::SelectColumn)},
        {.id = "table.selectTable",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Table"),
         .menuPath = "TABLE/Select/Table",
         .menuOrder = 43,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::SelectTable)},
        {.id = "table.mergeCells",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Mer&ge Cells"),
         .menuPath = "TABLE/Merge Cells",
         .menuOrder = 50,
         .execute = table(TableCommand::MergeCells)},
        {.id = "table.splitCells",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Spl&it Cells..."),
         .menuPath = "TABLE/Split Cells...",
         .menuOrder = 60,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::SplitCells)},
        {.id = "table.distributeRows",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Distribute Ro&ws Evenly"),
         .menuPath = "TABLE/Distribute Rows Evenly",
         .menuOrder = 70,
         .execute = table(TableCommand::DistributeRows)},
        {.id = "table.distributeColumns",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Distribute Col&umns Evenly"),
         .menuPath = "TABLE/Distribute Columns Evenly",
         .menuOrder = 80,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::DistributeColumns)},
        {.id = "table.headerRows",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Repeat &Header Rows"),
         .menuPath = "TABLE/Repeat Header Rows",
         .menuOrder = 90,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::HeaderRows),
         .checkable = true},
        {.id = "table.sort",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "S&ort..."),
         .menuPath = "TABLE/Sort...",
         .menuOrder = 100,
         .execute = table(TableCommand::Sort)},
        {.id = "table.textToTable",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Text to Table..."),
         .menuPath = "TABLE/Convert/Text to Table...",
         .menuOrder = 110,
         .execute = table(TableCommand::TextToTable)},
        {.id = "table.tableToText",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Table to Te&xt..."),
         .menuPath = "TABLE/Convert/Table to Text...",
         .menuOrder = 111,
         .addSeparatorAfter = true,
         .execute = table(TableCommand::TableToText)},
        //: Table > Insert Caption...: the numbered caption of the table ("Table 2. ..."). In
        //: Polish: Wstaw po&dpis...
        {.id = "table.caption",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Insert Captio&n..."),
         .menuPath = "TABLE/Insert Caption...",
         .menuOrder = 115,
         .execute = table(TableCommand::Caption)},
        {.id = "table.properties",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ta&ble Properties..."),
         .menuPath = "TABLE/Table Properties...",
         .menuOrder = 120,
         .execute = table(TableCommand::Properties)},
    });
    return registerCommands(registry, tableMenu);
}

// =========================================================================
// IMAGE MENU
// =========================================================================

/// The commands of the Image menu; the number of the commands
int registerImageMenu(CommandRegistry& registry, const CommandCallbacks& callbacks,
                      const SystemKeys& keys) {
    // The selected image of the text: its window, its caption and description, its turn,
    // mirror and filter, its crop and size, its file. Ctrl+] and Ctrl+[ make it larger and
    // smaller and Esc goes back to the text (fixed keys of the selected image,
    // editor/book_editor.h). The access keys are those of its context menu too, unique there
    // with the items of the text (Copy, Paste, Add To Do).
    const auto image = [&callbacks](ImageCommand command) {
        return [onImage = callbacks.onImage, command]() {
            if (onImage) {
                onImage(command);
            }
        };
    };

    const auto imageMenu = std::to_array<MenuCommand>({
        {.id = "image.properties",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Image Prop&erties..."),
         .menuPath = "IMAGE/Image Properties...",
         .menuOrder = 10,
         .shortcut = keys.imagePropertiesShortcut,
         .execute = image(ImageCommand::Properties)},
        {.id = "image.addCaption",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Insert Capt&ion..."),
         .menuPath = "IMAGE/Insert Caption...",
         .menuOrder = 20,
         .execute = image(ImageCommand::AddCaption)},
        {.id = "image.altText",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "A&lternative Text..."),
         .menuPath = "IMAGE/Alternative Text...",
         .menuOrder = 30,
         .addSeparatorAfter = true,
         .execute = image(ImageCommand::AltText)},
        // How the text flows around an image alone in its paragraph (the one checked: MainWindow)
        {.id = "image.wrapInline",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&In the Text"),
         .menuPath = "IMAGE/Wrap Text/In the Text",
         .menuOrder = 35,
         .addSeparatorAfter = true,
         .execute = image(ImageCommand::WrapInline),
         .checkable = true},
        {.id = "image.wrapSquareLeft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Image on the &Left, Text Beside It"),
         .menuPath = "IMAGE/Wrap Text/Image on the Left, Text Beside It",
         .menuOrder = 36,
         .execute = image(ImageCommand::WrapSquareLeft),
         .checkable = true},
        {.id = "image.wrapSquareRight",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Image on the &Right, Text Beside It"),
         .menuPath = "IMAGE/Wrap Text/Image on the Right, Text Beside It",
         .menuOrder = 37,
         .execute = image(ImageCommand::WrapSquareRight),
         .checkable = true},
        {.id = "image.wrapTopBottom",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Text &Above and Below the Image"),
         .menuPath = "IMAGE/Wrap Text/Text Above and Below the Image",
         .menuOrder = 38,
         .execute = image(ImageCommand::WrapTopBottom),
         .checkable = true},
        {.id = "image.rotateRight",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Rotate &Right 90°"),
         .menuPath = "IMAGE/Rotate/Rotate Right 90°",
         .menuOrder = 40,
         .execute = image(ImageCommand::RotateRight)},
        {.id = "image.rotateLeft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Rotate &Left 90°"),
         .menuPath = "IMAGE/Rotate/Rotate Left 90°",
         .menuOrder = 41,
         .execute = image(ImageCommand::RotateLeft)},
        {.id = "image.flipHorizontal",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Flip &Horizontally"),
         .menuPath = "IMAGE/Rotate/Flip Horizontally",
         .menuOrder = 42,
         .execute = image(ImageCommand::FlipHorizontal)},
        {.id = "image.flipVertical",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Flip &Vertically"),
         .menuPath = "IMAGE/Rotate/Flip Vertically",
         .menuOrder = 43,
         .addSeparatorAfter = true,
         .execute = image(ImageCommand::FlipVertical)},
        {.id = "image.rotateOptions",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&More Rotation Options..."),
         .menuPath = "IMAGE/Rotate/More Rotation Options...",
         .menuOrder = 44,
         .execute = image(ImageCommand::RotateOptions)},
        {.id = "image.filterNone",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Original"),
         .menuPath = "IMAGE/Filter/Original",
         .menuOrder = 50,
         .execute = image(ImageCommand::FilterNone),
         .checkable = true},
        {.id = "image.filterGrayscale",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Grayscale"),
         .menuPath = "IMAGE/Filter/Grayscale",
         .menuOrder = 51,
         .execute = image(ImageCommand::FilterGrayscale),
         .checkable = true},
        {.id = "image.filterSepia",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Sepia"),
         .menuPath = "IMAGE/Filter/Sepia",
         .menuOrder = 52,
         .execute = image(ImageCommand::FilterSepia),
         .checkable = true},
        {.id = "image.filterBlackWhite",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Black and White"),
         .menuPath = "IMAGE/Filter/Black and White",
         .menuOrder = 53,
         .execute = image(ImageCommand::FilterBlackWhite),
         .checkable = true},
        {.id = "image.filterWash",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Washout"),
         .menuPath = "IMAGE/Filter/Washout",
         .menuOrder = 54,
         .addSeparatorAfter = true,
         .execute = image(ImageCommand::FilterWash),
         .checkable = true},
        // The filter of the selected image for every image of the book (open texts and closed)
        {.id = "image.filterAll",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Same Filter for &All Images..."),
         .menuPath = "IMAGE/Filter/Same Filter for All Images...",
         .menuOrder = 55,
         .execute = image(ImageCommand::FilterAll)},
        {.id = "image.colorOptions",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Colors and Brightness..."),
         .menuPath = "IMAGE/Filter/Colors and Brightness...",
         .menuOrder = 56,
         .execute = image(ImageCommand::ColorOptions)},
        {.id = "image.crop",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "C&rop"),
         .menuPath = "IMAGE/Crop",
         .menuOrder = 60,
         .execute = image(ImageCommand::Crop)},
        {.id = "image.originalSize",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Original Si&ze"),
         .menuPath = "IMAGE/Original Size",
         .menuOrder = 70,
         .addSeparatorAfter = true,
         .execute = image(ImageCommand::OriginalSize)},
        {.id = "image.change",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "C&hange Image..."),
         .menuPath = "IMAGE/Change Image...",
         .menuOrder = 80,
         .execute = image(ImageCommand::Change)},
        {.id = "image.saveAs",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Sa&ve as Image..."),
         .menuPath = "IMAGE/Save as Image...",
         .menuOrder = 90,
         .execute = image(ImageCommand::SaveAs)},
    });
    return registerCommands(registry, imageMenu);
}

// =========================================================================
// TOOLS MENU
// =========================================================================

/// The commands of the Tools menu; the number of the commands
int registerToolsMenu(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    const auto toolsMenu = std::to_array<MenuCommand>({
        // Statistics submenu (analysis tools only, panels in VIEW)
        {.id = "tools.stats.full",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Full Statistics..."),
         .menuPath = "TOOLS/Statistics/Full Statistics...",
         .menuOrder = 70,
         .phase = 2},

        {.id = "tools.stats.wordCount",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Word Count"),
         .menuPath = "TOOLS/Statistics/Word Count",
         .menuOrder = 71,
         .showInToolbar = true},

        // Turns the spelling as you type on and off (SpellingCoordinator gives it its callback)
        {.id = "tools.spellcheck",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Check S&pelling as You Type"),
         .menuPath = "TOOLS/Check Spelling as You Type",
         .menuOrder = 40,
         .shortcut = KeyboardShortcut(Qt::Key_F7, Qt::ShiftModifier),
         .showInToolbar = true},

        // Selects the next misspelled word or grammar issue and offers what to put in its place
        // (SpellingCoordinator)
        {.id = "tools.nextMisspelling",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Next Spelling or Grammar Issue"),
         .menuPath = "TOOLS/Next Spelling or Grammar Issue",
         .menuOrder = 43,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_F7, Qt::NoModifier)},

        // Turns the grammar as you type on and off (GrammarCoordinator gives it its callbacks); on
        // the Tools toolbar right after the spelling
        {.id = "tools.grammar",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Check &Grammar as You Type"),
         .menuPath = "TOOLS/Check Grammar as You Type",
         .menuOrder = 41,
         .showInToolbar = true},

        // Turns auto-correct on and off as a whole (AutoCorrectCoordinator gives it its callback);
        // on the Tools toolbar after the checking of the text
        {.id = "tools.autocorrect",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "A&uto-correct as You Type"),
         .menuPath = "TOOLS/Auto-correct as You Type",
         .menuOrder = 42,
         .showInToolbar = true},

        // The panel Repetitions with the keyboard in it, and the next repetition of a word in the
        // text (RepetitionsCoordinator gives them their callbacks); Ctrl+Shift+F7 beside F7, the
        // next spelling or grammar issue
        {.id = "tools.repetitions",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "W&ord Repetitions"),
         .menuPath = "TOOLS/Word Repetitions",
         .menuOrder = 57},
        {.id = "tools.nextRepetition",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ne&xt Repetition"),
         .menuPath = "TOOLS/Next Repetition",
         .menuOrder = 58,
         .shortcut = KeyboardShortcut(Qt::Key_F7, Qt::ControlModifier | Qt::ShiftModifier)},

        {.id = "tools.readability",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Readability Score"),
         .menuPath = "TOOLS/Readability Score",
         .menuOrder = 60,
         .addSeparatorAfter = true,
         .phase = 2},

        // The selection of the version on the card For Publishers linked to a point of its
        // template, or the link taken away: a menu of the points under the cursor (DockCoordinator
        // gives it its callback). No menu has it: the card has its buttons, and Settings > Keyboard
        // Shortcuts lists it under Tools
        //: In Polish: Powiąż z punktem szablonu
        {.id = "tools.publishing.linkPoint",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Link to a Template Point"),
         .menuPath = "TOOLS/Link to a Template Point",
         .menuOrder = 80,
         .shortcut = KeyboardShortcut(Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier),
         .showInMenu = false},

        {.id = "tools.backupNow",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Backup Now"),
         .menuPath = "TOOLS/Backup Now",
         .menuOrder = 100,
         .phase = 2},
        {.id = "tools.autoSaveSettings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Auto-Save Settings..."),
         .menuPath = "TOOLS/Auto-Save Settings...",
         .menuOrder = 110,
         .addSeparatorAfter = true,
         .phase = 1},

        // Plugins submenu
        {.id = "tools.plugins.manager",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Plugin &Manager..."),
         .menuPath = "TOOLS/Plugins/Plugin Manager...",
         .menuOrder = 130,
         .phase = 2},
        {.id = "tools.plugins.updates",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Check for &Updates..."),
         .menuPath = "TOOLS/Plugins/Check for Updates...",
         .menuOrder = 150,
         .addSeparatorAfter = true,
         .phase = 2},
        {.id = "tools.plugins.reload",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Reload Plugins"),
         .menuPath = "TOOLS/Plugins/Reload Plugins",
         .menuOrder = 160,
         .phase = 2},

        {.id = "tools.challenges",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Challenges && Badges..."),
         .menuPath = "TOOLS/Challenges & Badges...",
         .menuOrder = 68,
         .phase = 2},
        {.id = "tools.addChallenge",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "A&dd Challenge..."),
         .menuPath = "TOOLS/Add Challenge...",
         .menuOrder = 69,
         .phase = 1},
        {.id = "tools.writingGoals",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Writing Goals && Deadlines..."),
         .menuPath = "TOOLS/Writing Goals & Deadlines...",
         .menuOrder = 66,
         .phase = 2},
        // The tab of the schedule of the book (WritingStatsCoordinator); on the Statistics toolbar
        //: In Polish: &Harmonogram pracy...
        {.id = "tools.writingSchedule",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Writing Sc&hedule..."),
         .menuPath = "TOOLS/Writing Schedule...",
         .menuOrder = 67,
         .phase = 2},
        // Settings > Statistics and Goals (WritingStatsCoordinator); on the Statistics toolbar
        {.id = "tools.statsSettings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Statistics S&ettings..."),
         .menuPath = "TOOLS/Statistics Settings...",
         .menuOrder = 72,
         .addSeparatorAfter = true,
         .phase = 1},

        // OpenSpec #00037: Toolbar Manager command (used in Quick Actions toolbar). The menus have
        // the window once, as View > Toolbars > Toolbar Manager...: the command stays for the keys
        // and the toolbars
        {.id = "tools.toolbarManager",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Customize &Toolbars..."),
         .menuPath = "TOOLS/Customize Toolbars...",
         .menuOrder = 210,
         .execute = callbacks.onToolbarManager,
         .showInMenu = false,
         .showInToolbar = true},
    });
    return registerCommands(registry, toolsMenu);
}

// =========================================================================
// ASSISTANT MENU
// =========================================================================

/// The commands of the Assistant menu; the number of the commands
int registerAssistantMenu(CommandRegistry& registry) {
    const auto assistantMenu = std::to_array<MenuCommand>({
        {.id = "assistant.ask",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Ask Assistant..."),
         .menuPath = "ASSISTANT/Ask Assistant...",
         .menuOrder = 10,
         .addSeparatorAfter = true,
         .phase = 2},

        {.id = "assistant.switch",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Switch Assistant..."),
         .menuPath = "ASSISTANT/Switch Assistant...",
         .menuOrder = 20,
         .addSeparatorAfter = true,
         .phase = 2},

        // Assistant Actions submenu
        {.id = "assistant.action.grammar",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Check &Grammar"),
         .menuPath = "ASSISTANT/Assistant Actions/Check Grammar",
         .menuOrder = 30,
         .phase = 2},
        {.id = "assistant.action.style",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Improve Style"),
         .menuPath = "ASSISTANT/Assistant Actions/Improve Style",
         .menuOrder = 40,
         .phase = 2},
        {.id = "assistant.action.plot",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Analyze Plot"),
         .menuPath = "ASSISTANT/Assistant Actions/Analyze Plot",
         .menuOrder = 50,
         .phase = 2},
        {.id = "assistant.action.research",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Research Topic..."),
         .menuPath = "ASSISTANT/Assistant Actions/Research Topic...",
         .menuOrder = 60,
         .phase = 2},
        {.id = "assistant.action.speedDraft",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Speed Draft Mode"),
         .menuPath = "ASSISTANT/Assistant Actions/Speed Draft Mode",
         .menuOrder = 70,
         .phase = 2},

        {.id = "assistant.settings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Assistant Se&ttings..."),
         .menuPath = "ASSISTANT/Assistant Settings...",
         .menuOrder = 80,
         .phase = 2},
    });
    return registerCommands(registry, assistantMenu);
}

// =========================================================================
// VIEW MENU
// =========================================================================

/// The Dashboard and the panels in the View menu; the number of the commands
int registerViewMenu(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    const auto viewMenu = std::to_array<MenuCommand>({
        // Dashboard command - shows/activates Dashboard tab (OpenSpec #00036 Phase D)
        {.id = "view.dashboard",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Dashboard"),
         .menuPath = "VIEW/Dashboard",
         .menuOrder = 80,
         .execute = callbacks.onDashboard},

        // Panel toggle commands - registered here for CommandRegistry/Toolbar system
        // Execute callbacks are set later in createDocks() after dock widgets exist
        {.id = "view.navigator",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Navigator"),
         .menuPath = "VIEW/Panels/Navigator",
         .menuOrder = 50,
         .shortcut = KeyboardShortcut(Qt::Key_F2, Qt::NoModifier)},

        // F8, not F3: F3 is Find Next (edit.findNext)
        {.id = "view.properties",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Properties"),
         .menuPath = "VIEW/Panels/Properties",
         .menuOrder = 51,
         .shortcut = KeyboardShortcut(Qt::Key_F8, Qt::NoModifier)},

        // A panel of its own, or the lower part of Properties (Settings > Appearance > General)
        {.id = "view.paragraph",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Pa&ragraph and Styles"),
         .menuPath = "VIEW/Panels/Paragraph and Styles",
         .menuOrder = 52},

        {.id = "view.log",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Log"),
         .menuPath = "VIEW/Panels/Log",
         .menuOrder = 62,
         .shortcut = KeyboardShortcut(Qt::Key_F4, Qt::NoModifier)},

        {.id = "view.search",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Search"),
         .menuPath = "VIEW/Panels/Search",
         .menuOrder = 56,
         .shortcut = KeyboardShortcut(Qt::Key_F5, Qt::NoModifier)},

        {.id = "view.assistant",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Assistant"),
         .menuPath = "VIEW/Panels/Assistant",
         .menuOrder = 61,
         .shortcut = KeyboardShortcut(Qt::Key_F6, Qt::NoModifier)},

        // F9: F7 stays for spelling
        {.id = "view.annotations",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Ann&otations"),
         .menuPath = "VIEW/Panels/Annotations",
         .menuOrder = 53,
         .shortcut = KeyboardShortcut(Qt::Key_F9, Qt::NoModifier)},

        // No key of its own: Next Spelling or Grammar Issue (F7) opens it at the issue it finds
        // The footnotes and endnotes of the text in front or of the book; no key of its own (it
        // can be given one in Keyboard Shortcuts). In Polish: Pr&zypisy
        {.id = "view.footnotes",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Footnotes"),
         .menuPath = "VIEW/Panels/Footnotes",
         .menuOrder = 54},
        // The images and tables of the text in front or of the book, with their captions; no key
        // of its own. In Polish: &Obrazy i tabele
        {.id = "view.figures",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "I&mages and Tables"),
         .menuPath = "VIEW/Panels/Images and Tables",
         .menuOrder = 55},
        {.id = "view.spelling",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Spelling and &Grammar"),
         .menuPath = "VIEW/Panels/Spelling and Grammar",
         .menuOrder = 57},
        // No key of its own: Tools > Word Repetitions opens it with the keyboard in it
        {.id = "view.repetitionsPanel",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "R&epetitions"),
         .menuPath = "VIEW/Panels/Repetitions",
         .menuOrder = 58},

        // The views of the writing: today, the week, 30 days, the book, the times of writing
        {.id = "view.statistics",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Statis&tics"),
         .menuPath = "VIEW/Panels/Statistics",
         .menuOrder = 59},
        // The notifications of the session; no key of its own: the notifications open it when it
        // is their place (Settings > Notifications)
        {.id = "view.notifications",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Not&ifications"),
         .menuPath = "VIEW/Panels/Notifications",
         .menuOrder = 60},
    });
    return registerCommands(registry, viewMenu);
}

/// The views of the editors in the View menu: the view modes, Distraction-Free, the typewriter
/// and Focus, the paper, the frame of the text, the margin numbers and the cards of the
/// annotations; the number of the commands
int registerEditorViews(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    // What a command of the margin numbers runs: the numbering of its mode
    const auto toNumbering = [&callbacks](const char* mode) -> std::function<void()> {
        if (!callbacks.onMarginNumbering) {
            return {};
        }
        return [onNumbering = callbacks.onMarginNumbering, mode = QString::fromLatin1(mode)]() {
            onNumbering(mode);
        };
    };

    const auto editorViews = std::to_array<MenuCommand>({
        // View Mode submenu (OpenSpec #00042 Phase 7.3)
        // View modes for BookEditor - radio group (only one can be active)
        {.id = "view.mode.continuous",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Continuous"),
         .menuPath = "VIEW/View Mode/Continuous",
         .menuOrder = 10,
         .shortcut = KeyboardShortcut(Qt::Key_1, Qt::ControlModifier),
         .execute = callbacks.onViewModeContinuous,
         .showInToolbar = true},
        {.id = "view.mode.page",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Page Layout"),
         .menuPath = "VIEW/View Mode/Page Layout",
         .menuOrder = 11,
         .shortcut = KeyboardShortcut(Qt::Key_2, Qt::ControlModifier),
         .execute = callbacks.onViewModePage,
         .showInToolbar = true},

        // Distraction-Free, typewriter scrolling and Focus: toggles on top of the view mode
        // (the window fills the screen and hides its bars and panels; the cursor line stays at
        // a fixed height of the view; every paragraph but the cursor's is dimmed). The id of
        // Distraction-Free stays from the time it was a view mode: toolbars and shortcuts the
        // user set keep it.
        {.id = "view.mode.distraction-free",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "D&istraction-Free"),
         .menuPath = "VIEW/Distraction-Free",
         .menuOrder = 12,
         .shortcut = KeyboardShortcut(Qt::Key_F11, Qt::ShiftModifier),
         .execute = callbacks.onDistractionFreeToggle,
         .showInToolbar = true},
        {.id = "view.typewriter",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Type&writer Scrolling"),
         .menuPath = "VIEW/Typewriter Scrolling",
         .menuOrder = 14,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_3, Qt::ControlModifier),
         .execute = callbacks.onTypewriterToggle},
        {.id = "view.focus",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Focus"),
         .menuPath = "VIEW/Focus",
         .menuOrder = 13,
         .shortcut = KeyboardShortcut(Qt::Key_4, Qt::ControlModifier),
         .execute = callbacks.onFocusToggle,
         .showInToolbar = true},

        // The light or dark paper of every editor, as in the editor's context menu, and the
        // border around the text of every editor, as in the Settings dialog
        {.id = "view.darkPaper",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Dar&k Paper"),
         .menuPath = "VIEW/Dark Paper",
         .menuOrder = 35,
         .execute = callbacks.onDarkPaperToggle},
        {.id = "view.textFrameBorder",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Te&xt Frame Border"),
         .menuPath = "VIEW/Text Frame Border",
         .menuOrder = 36,
         .execute = callbacks.onTextFrameBorderToggle},

        // The working numbers on the margin of every editor, also as in the Settings dialog: one
        // choice of three (the numbering on chosen again turns it off, as its toolbar button)
        {.id = "view.marginNumbers.none",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&No Numbering"),
         .menuPath = "VIEW/Margin Numbering/No Numbering",
         .menuOrder = 37,
         .execute = toNumbering(editor::MARGIN_NUMBERING_NONE)},
        {.id = "view.marginNumbers.lines",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Line Numbers"),
         .menuPath = "VIEW/Margin Numbering/Line Numbers",
         .menuOrder = 38,
         .execute = toNumbering(editor::MARGIN_NUMBERING_LINES)},
        {.id = "view.marginNumbers.paragraphs",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Paragraph Numbers"),
         .menuPath = "VIEW/Margin Numbering/Paragraph Numbers",
         .menuOrder = 39,
         .addSeparatorAfter = true,
         .execute = toNumbering(editor::MARGIN_NUMBERING_PARAGRAPHS)},
        {.id = "view.marginNumbers.settings",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Numbering &Settings..."),
         .menuPath = "VIEW/Margin Numbering/Numbering Settings...",
         .menuOrder = 40,
         .addSeparatorAfter = true,
         .execute = callbacks.onMarginNumberingSettings},

        // The cards of the annotations under their paragraphs, a setting of every editor as in
        // the Settings dialog; collapsing and expanding all of them in the editor in front
        // (AnnotationsCoordinator)
        {.id = "view.annotationCards",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Annotation &Cards Under Paragraphs"),
         .menuPath = "VIEW/Annotation Cards Under Paragraphs",
         .menuOrder = 32,
         .execute = callbacks.onAnnotationCardsToggle},
        {.id = "view.collapseAllAnnotations",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Collapse &All Annotations"),
         .menuPath = "VIEW/Collapse All Annotations",
         .menuOrder = 33},
        {.id = "view.expandAllAnnotations",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Expand All Annotations"),
         .menuPath = "VIEW/Expand All Annotations",
         .menuOrder = 34,
         .addSeparatorAfter = true},
    });
    return registerCommands(registry, editorViews);
}

/// The perspectives, the bars, the marks in the text, the zoom, the full screen and the layout
/// of the window in the View menu; the number of the commands
int registerWindowViews(CommandRegistry& registry, const CommandCallbacks& callbacks,
                        const SystemKeys& keys) {
    const auto windowViews = std::to_array<MenuCommand>({
        // Perspectives submenu
        {.id = "view.perspectives.writer",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Writer"),
         .menuPath = "VIEW/Perspectives/Writer",
         .menuOrder = 81,
         .phase = 1},
        {.id = "view.perspectives.editor",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Editor"),
         .menuPath = "VIEW/Perspectives/Editor",
         .menuOrder = 82,
         .phase = 1},
        {.id = "view.perspectives.researcher",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Researcher"),
         .menuPath = "VIEW/Perspectives/Researcher",
         .menuOrder = 83,
         .phase = 1},
        {.id = "view.perspectives.planner",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Planner"),
         .menuPath = "VIEW/Perspectives/Planner",
         .menuOrder = 84,
         .addSeparatorAfter = true,
         .phase = 1},
        {.id = "view.perspectives.save",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Save Current Perspective..."),
         .menuPath = "VIEW/Perspectives/Save Current Perspective...",
         .menuOrder = 85,
         .phase = 1},
        {.id = "view.perspectives.manage",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Manage Perspectives..."),
         .menuPath = "VIEW/Perspectives/Manage Perspectives...",
         .menuOrder = 86,
         .phase = 1},

        // OpenSpec #00030: VIEW/Toolbars submenu is created DYNAMICALLY, right after Panels,
        // by ToolbarManager::createViewMenuActions() - no static commands here.
        // Toolbar toggle actions + "Toolbar Manager..." are all dynamic.

        {.id = "view.showStatusBar",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Show &Status Bar"),
         .menuPath = "VIEW/Show Status Bar",
         .menuOrder = 70},
        {.id = "view.showStatsBar",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Show Statistics &Bar"),
         .menuPath = "VIEW/Show Statistics Bar",
         .menuOrder = 71,
         .phase = 1},
        // The repetitions of words marked in the text while the panel Repetitions is open: the
        // setting editor.repetitions.highlight (RepetitionsCoordinator gives it its callback)
        {.id = "view.repetitionMarks",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Repetiti&ons in Text"),
         .menuPath = "VIEW/Repetitions in Text",
         .menuOrder = 31,
         .showInToolbar = true},
        // Ctrl+Shift+8 (Shift+Cmd+8 on macOS), as in Word: written with the key, not with the "*"
        // it types on some keyboards, on every system; Qt matches the key on every keyboard
        {.id = "view.showFormattingMarks",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Show Formattin&g Marks"),
         .menuPath = "VIEW/Show Formatting Marks",
         .menuOrder = 30,
         .shortcut = KeyboardShortcut(Qt::Key_8, Qt::ControlModifier | Qt::ShiftModifier),
         .execute = callbacks.onFormattingMarksToggle},

        {.id = "view.zoomIn",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Zoom &In"),
         .menuPath = "VIEW/Zoom/Zoom In",
         .menuOrder = 20,
         .shortcut = KeyboardShortcut(Qt::Key_Plus, Qt::ControlModifier),
         .execute = callbacks.onZoomIn},
        {.id = "view.zoomOut",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Zoom &Out"),
         .menuPath = "VIEW/Zoom/Zoom Out",
         .menuOrder = 21,
         .shortcut = KeyboardShortcut(Qt::Key_Minus, Qt::ControlModifier),
         .execute = callbacks.onZoomOut},
        {.id = "view.resetZoom",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Zoom &100%"),
         .menuPath = "VIEW/Zoom/Zoom 100%",
         .menuOrder = 22,
         .addSeparatorAfter = true,
         .shortcut = KeyboardShortcut(Qt::Key_0, Qt::ControlModifier),
         .execute = callbacks.onZoomReset},
        {.id = "view.zoomPageWidth",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Page Width"),
         .menuPath = "VIEW/Zoom/Page Width",
         .menuOrder = 23,
         .execute = callbacks.onZoomPageWidth},
        {.id = "view.zoomWholePage",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Whole Page"),
         .menuPath = "VIEW/Zoom/Whole Page",
         .menuOrder = 24,
         .addSeparatorAfter = true,
         .execute = callbacks.onZoomWholePage},

        // F11 (Control+Cmd+F on macOS, see SHORTCUTS)
        {.id = "view.fullScreen",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "F&ull Screen"),
         .menuPath = "VIEW/Full Screen",
         .menuOrder = 72,
         .addSeparatorAfter = true,
         .shortcut = keys.fullScreenShortcut},

        {.id = "view.resetLayout",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Reset &Layout"),
         .menuPath = "VIEW/Reset Layout",
         .menuOrder = 90,
         .execute = callbacks.onResetLayout},
    });
    return registerCommands(registry, windowViews);
}

// =========================================================================
// HELP MENU
// =========================================================================

/// The commands of the Help menu; the number of the commands
int registerHelpMenu(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    const auto helpMenu = std::to_array<MenuCommand>({
        // OpenSpec #00030: F1 for Help (standard)
        {.id = "help.manual",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Kalahari &Help"),
         .menuPath = "HELP/Kalahari Help",
         .menuOrder = 10,
         .phase = 2,
         .shortcut = KeyboardShortcut(Qt::Key_F1, Qt::NoModifier),
         .unavailableNote = QCoreApplication::translate("CommandRegistrar", "not available yet",
                                                        "Kalahari Help")
                                .toStdString()},
        {.id = "help.tutorial",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Getting Started Tutorial"),
         .menuPath = "HELP/Getting Started Tutorial",
         .menuOrder = 20,
         .addSeparatorAfter = true,
         .phase = 2},

        // Opens Settings > Keyboard Shortcuts: the list of the shortcuts, where they are changed
        {.id = "help.shortcuts",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Keyboard Shortcuts"),
         .menuPath = "HELP/Keyboard Shortcuts",
         .menuOrder = 30,
         .execute = callbacks.onKeyboardShortcuts},
        {.id = "help.tipsTricks",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Tips && Tricks"),
         .menuPath = "HELP/Tips & Tricks",
         .menuOrder = 40,
         .phase = 2},
        {.id = "help.whatsNew",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&What's New"),
         .menuPath = "HELP/What's New",
         .menuOrder = 50,
         .addSeparatorAfter = true,
         .phase = 1},

        {.id = "help.reportBug",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Report a Bug..."),
         .menuPath = "HELP/Report a Bug...",
         .menuOrder = 60,
         .phase = 1},
        {.id = "help.suggestFeature",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Suggest a Feature..."),
         .menuPath = "HELP/Suggest a Feature...",
         .menuOrder = 70,
         .phase = 1},
        {.id = "help.communityForum",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&Community Forum"),
         .menuPath = "HELP/Community Forum",
         .menuOrder = 80,
         .addSeparatorAfter = true,
         .phase = 2},

        {.id = "help.checkUpdates",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "Check for &Updates..."),
         .menuPath = "HELP/Check for Updates...",
         .menuOrder = 90,
         .addSeparatorAfter = true,
         .phase = 2},

        {.id = "help.about",
         .menuText = QT_TRANSLATE_NOOP("CommandRegistrar", "&About Kalahari"),
         .menuPath = "HELP/About Kalahari",
         .menuOrder = 100,
         .execute = callbacks.onAbout},
    });
    return registerCommands(registry, helpMenu);
}

}  // namespace

int registerAllCommands(CommandRegistry& registry, const CommandCallbacks& callbacks) {
    auto& logger = core::Logger::getInstance();
    logger.debug("Registering commands with CommandRegistry");

    const SystemKeys keys{};
    int count = registerFileMenu(registry, callbacks, keys);
    count += registerEditMenu(registry, callbacks, keys);
    count += registerBookMenu(registry, callbacks, keys);
    count += registerInsertMenu(registry, callbacks, keys);
    count += registerFormatMenu(registry, callbacks, keys);
    count += registerCharacterFormats(registry, callbacks);
    count += registerParagraphFormats(registry, callbacks, keys);
    count += registerFormattingTools(registry, callbacks, keys);
    count += registerTableMenu(registry, callbacks);
    count += registerImageMenu(registry, callbacks, keys);
    count += registerToolsMenu(registry, callbacks);
    count += registerAssistantMenu(registry);
    count += registerViewMenu(registry, callbacks);
    count += registerEditorViews(registry, callbacks);
    count += registerWindowViews(registry, callbacks, keys);
    count += registerHelpMenu(registry, callbacks);

    logger.debug("Commands registered successfully ({} commands)", count);
    return count;
}

} // namespace kalahari::gui
