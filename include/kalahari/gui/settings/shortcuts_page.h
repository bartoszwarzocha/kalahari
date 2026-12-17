// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page.h
/// @brief Settings > Keyboard Shortcuts: the keys of the commands, changed and checked
///
/// The list shows the commands the program runs, in the groups and the order of the menus,
/// and at its end the fixed keys and the keys of the system, which no command can have.
/// A command gets new keys from the field under the list: every key is checked
/// (ShortcutRules), and keys another command has are taken from it only when the user
/// says so. Apply and OK save the keys the user changed (keyboard.shortcuts); Import and
/// Export move them between computers.

#ifndef KALAHARI_GUI_SETTINGS_SHORTCUTS_PAGE_H
#define KALAHARI_GUI_SETTINGS_SHORTCUTS_PAGE_H

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/shortcut_rules.h"

#include <QColor>
#include <QKeyCombination>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>
#include <string>
#include <vector>

class QCheckBox;
class QFrame;
class QGridLayout;
class QKeyEvent;
class QLabel;
class QPushButton;
class QResizeEvent;
class QTreeWidget;
class QTreeWidgetItem;

namespace kalahari::gui {

class ShortcutRecorder;

/// @brief Settings > Keyboard Shortcuts
class ShortcutsPage : public SettingsPage {
    Q_OBJECT

public:
    /// @brief Constructor: the commands registered now
    /// @param commands The commands of its window
    /// @param parent Parent widget
    explicit ShortcutsPage(CommandRegistry& commands, QWidget* parent = nullptr);

    /// @brief Select a command in the list (the search shows it if it hid it)
    /// @return Whether the list has the command
    bool selectCommand(const std::string& commandId);

    /// @brief Give the selected command keys, as when they are pressed in the field
    ///
    /// Refused keys and keys another command has bring a message, as in the field.
    void assignKeys(QKeyCombination pressed);

    /// @brief The keys a command has on the page now (with the changes not applied yet)
    [[nodiscard]] KeyboardShortcut shortcutOf(const std::string& commandId) const;

    /// @brief Write the keys the user changed to a file (Export)
    /// @return Whether the file was written
    bool exportShortcuts(const QString& path);

    /// @brief Read the keys of a file in place of the changes on the page (Import)
    /// @return Whether it was a file of shortcuts
    bool importShortcuts(const QString& path);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    CommandRegistry& m_commands;  ///< The commands of its window
    /// @brief A command of the list
    struct Entry {
        std::string id;
        QString menu;          ///< The menu it is in ("File")
        QString label;         ///< Its name with the submenus ("Open › Open File...")
        bool available = true; ///< The program runs it already
        QTreeWidgetItem* item = nullptr;
    };

    /// @brief What a message under the field is about
    enum class MessageKind { Information, Warning, Error };

    void createSearch();
    void createList();
    void createDetail();
    void createButtons();

    /// @brief Fill the list: the commands in the order of the menus, then the fixed keys
    void buildList();

    /// @brief The groups of the menus: the commands the menus show and the program runs (or
    ///        keeps keys for, as F1 for the help to come)
    void addMenuGroups(const std::vector<Command>& commands);

    /// @brief The group of a menu: its commands in the menu's order, those of a submenu where
    ///        the submenu is
    void addMenuGroup(const std::string& menu, std::vector<const Command*> commands);

    /// @brief The group of the characters given keys in Insert > Special Character...
    void addCharacterGroup(const std::vector<Command>& commands);

    /// @brief The groups of the keys no command can have
    void addFixedGroups();

    /// @brief Put a command in a group of the list
    /// @param label Its name with the submenus ("Open › Open File...")
    void addEntry(QTreeWidgetItem* group, const Command& command, const QString& label);

    /// @brief Show the keys a command has in the list
    /// @return The width of the keys as the list shows them, in pixels
    int showKeys(const Entry& entry, const KeyboardShortcut& keys);

    /// @brief The command of an item, or nullptr for a group or the fixed keys
    [[nodiscard]] const Entry* entryOf(const QTreeWidgetItem* item) const;
    [[nodiscard]] const Entry* currentEntry() const;
    [[nodiscard]] const Entry* entryById(const std::string& id) const;

    /// @brief The keys of the list and the field: where the theme makes them readable
    void updateColors();

    /// @brief The fixed keys of an item, or nullptr
    /// @param group The group of the keys, also for the item of the group itself
    [[nodiscard]] const FixedKeys* fixedKeysOf(const QTreeWidgetItem* item,
                                               const FixedKeyGroup** group = nullptr) const;

    /// @brief "File › Save", for the messages
    [[nodiscard]] QString titleOf(const std::string& commandId) const;

    /// @brief "Save" (with its submenus, without the menu), for the summary of an import
    [[nodiscard]] QString labelOf(const std::string& commandId) const;

    /// @brief The program's keys of a command
    [[nodiscard]] KeyboardShortcut defaultOf(const std::string& commandId) const;

    /// @brief The keys the commands have with the changes on the page
    [[nodiscard]] CommandRegistry::ShortcutMap resolved() const;

    /// @brief The command that has the keys, other than one; empty if none
    [[nodiscard]] std::string ownerOf(const KeyboardShortcut& keys,
                                      const std::string& exceptId) const;

    /// @brief The user's keys without those that are a command's own default keys
    [[nodiscard]] CommandRegistry::ShortcutMap withoutDefaults(
        const CommandRegistry::ShortcutMap& custom) const;

    /// @brief Give a command keys (its own default ones are no change)
    void setKeys(const std::string& commandId, const KeyboardShortcut& keys);

    /// @brief Show the keys of every command and filter the list again
    void refresh();

    /// @brief Hide what the search and "Only Changed" leave out
    void applyFilter();

    /// @brief Hide the items of a group the search leaves out, and the group if it leaves
    ///        them all out
    /// @param filtering Whether a search or "Only Changed" is on: a group closed before
    ///        opens to show what it found
    /// @return Whether the group stays in the list
    bool filterGroup(QTreeWidgetItem* group, const CommandRegistry::ShortcutMap& keysNow,
                     const QString& query, bool filtering);

    /// @brief Whether the keys of some item have the search up to the end of a key name
    [[nodiscard]] bool anyKeysHave(const CommandRegistry::ShortcutMap& keysNow,
                                   const QString& query) const;

    /// @brief Keep the selection on what the list shows, in sight
    void keepSelection();

    /// @brief Whether the search and "Only Changed" leave an item of a command or of fixed
    ///        keys in the list
    /// @param query The text searched for, as searchForm() makes it (empty: none); a name
    ///        with the beginnings of its words (m_searchStems) has it too
    [[nodiscard]] bool isShown(const QTreeWidgetItem* item,
                               const CommandRegistry::ShortcutMap& keysNow,
                               const QString& query) const;

    /// @brief Whether the search and "Only Changed" leave an item of fixed keys in the list
    ///        (see isShown())
    [[nodiscard]] bool isFixedShown(const QTreeWidgetItem* item,
                                    const CommandRegistry::ShortcutMap& keysNow,
                                    const QString& query) const;

    /// @brief Whether the keys of an item of a command or of fixed keys have the search
    /// @param toNameEnd Up to the end of a key name, for a search that ends with a whole one
    [[nodiscard]] bool keysOfItemHave(const QTreeWidgetItem* item,
                                      const CommandRegistry::ShortcutMap& keysNow,
                                      const QString& query, bool toNameEnd) const;

    /// @brief What the list says when nothing is left in it
    [[nodiscard]] QString noMatchText() const;

    /// @brief The first command or fixed keys the list shows, or nullptr
    [[nodiscard]] QTreeWidgetItem* firstShownItem() const;

    /// @brief The keys' column as wide as the keys of the commands, and at least a share of
    ///        the list
    void fitKeysColumn();

    /// @brief Show the selected command or fixed keys under the list
    void showDetail();

    /// @brief Show a command under the list: its keys, the buttons that change them, notes
    void showCommand(const Entry& entry);

    /// @brief What the system does with the key that closes the window, for Exit; empty
    ///        where it does nothing
    [[nodiscard]] QString closeKeyNote() const;

    /// @brief Put the buttons of the keys beside the field, or under it where they would
    ///        leave it too little room for the longest keys of the list
    void arrangeKeysRow();

    /// @brief Put the search options beside the search field, or under it where they would
    ///        leave it too little room for its prompts
    void arrangeSearchRow();

    /// @brief The width a scroll bar of the dialog would take from the page when it comes:
    ///        the rows are arranged for the page with it, so it does not move them
    [[nodiscard]] int scrollBarRoom() const;

    /// @brief Why a command cannot have fixed keys (row: nullptr for the whole group)
    [[nodiscard]] static QString explanationOf(const FixedKeyGroup& group, const FixedKeys* row);

    /// @brief Show a message under the field
    /// @param html The message (rich text: escape what is not)
    /// @param acceptText The text of a button that goes on (empty: no buttons)
    /// @param accept What the button does
    void showMessage(MessageKind kind, const QString& html, const QString& acceptText = {},
                     std::function<void()> accept = {});
    void hideMessage();

    /// @brief Scroll the page, if it scrolls, so the message is in sight
    void revealMessage();

    /// @brief Colors of the message, of the current theme
    void styleMessage();

    /// @brief Icons of the current theme
    void updateIcons();

    /// @brief Record keys for the selected command (Change...)
    /// @param returnTo What gets the keys back when the change is over (nullptr: the list)
    void startChange(QWidget* returnTo);

    /// @brief Leave the selected command without keys
    /// @param returnTo What gets the keys after it
    void removeKeys(QWidget* returnTo);

    void restoreDefault();
    void restoreAllDefaults();
    void chooseExportFile();
    void chooseImportFile();

    /// @brief The keys of a file the commands can have, as if they were pressed here but
    ///        without questions
    /// @param skipped Gets what cannot be, each with why in a few words
    [[nodiscard]] CommandRegistry::ShortcutMap importable(
        const CommandRegistry::ShortcutMap& fromFile, QStringList& skipped) const;

    /// @brief Turn search by keys on or off
    void setKeySearch(bool on);

    /// @brief Record keys in the search field (search by keys)
    void recordSearchKeys();

    /// @brief What the search field asks for, by text and by keys
    [[nodiscard]] QString textSearchPrompt() const;
    [[nodiscard]] static QString keySearchPrompt();

    /// @brief What the field of the keys asks for while it records them
    [[nodiscard]] static QString changePrompt();

    /// @brief Give the list the keys, with a command selected
    void focusList();

    /// @brief Give the keys back to what started a change (the list, or a button)
    void returnFocus();

    /// @brief Enter or a double click on an item: a command's keys change, a group opens or
    ///        closes
    void activateItem(QTreeWidgetItem* item);

    /// @brief Keys pressed on a part of the page
    /// @return Whether the page used them
    bool keyPressed(const QObject* watched, const QKeyEvent& key);

    /// @brief Keys pressed on the list (Enter changes the keys, it does not press OK)
    /// @return Whether the page used them
    bool listKeyPressed(const QKeyEvent& key);

    ShortcutRules m_rules;
    std::vector<FixedKeyGroup> m_fixedGroups;
    std::vector<Entry> m_entries;
    CommandRegistry::ShortcutMap m_defaults;  ///< The program's keys of all registered commands
    CommandRegistry::ShortcutMap m_custom;    ///< The user's keys, with the changes on the page

    int m_widestKeys = 0;            ///< The longest text the field of the keys shows, in pixels
    int m_keysColumnWidth = 0;       ///< The longest keys of the commands, with their room
    bool m_keyButtonsUnder = false;  ///< The buttons of the keys are under the field
    bool m_searchOptionsUnder = false;            ///< The search options are under the field
    bool m_keySearch = false;                     ///< Search by keys is on
    std::optional<QKeyCombination> m_searchKeys;  ///< The keys searched for
    bool m_wholeKeyName = false;  ///< The search ends with the whole name of keys the list has
    QStringList m_searchStems;    ///< The beginnings of the words searched for
    MessageKind m_messageKind = MessageKind::Information;
    std::function<void()> m_messageAccept;
    QWidget* m_returnFocus = nullptr;  ///< What gets the keys back after a change (of the page)
    QColor m_mutedColor;               ///< The fixed keys and the notes
    QColor m_changedColor;             ///< The keys the user changed

    QGridLayout* m_searchRow = nullptr;
    QLabel* m_searchLabel = nullptr;
    ShortcutRecorder* m_search = nullptr;
    QWidget* m_searchOptions = nullptr;
    QPushButton* m_byKeysButton = nullptr;
    QCheckBox* m_onlyChanged = nullptr;
    QTreeWidget* m_list = nullptr;
    QTreeWidgetItem* m_noMatchItem = nullptr;
    QWidget* m_detail = nullptr;
    QLabel* m_detailTitle = nullptr;
    QGridLayout* m_keysRow = nullptr;
    QLabel* m_keysLabel = nullptr;
    ShortcutRecorder* m_keysField = nullptr;
    QWidget* m_keyButtons = nullptr;
    QPushButton* m_changeButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QPushButton* m_restoreButton = nullptr;
    QLabel* m_detailInfo = nullptr;
    QFrame* m_message = nullptr;
    QLabel* m_messageText = nullptr;
    QPushButton* m_messageAcceptButton = nullptr;
    QPushButton* m_messageCancelButton = nullptr;
    QPushButton* m_restoreAllButton = nullptr;
    QPushButton* m_importButton = nullptr;
    QPushButton* m_exportButton = nullptr;
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_SETTINGS_SHORTCUTS_PAGE_H
