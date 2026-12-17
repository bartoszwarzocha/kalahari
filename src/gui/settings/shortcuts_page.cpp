// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page.cpp
/// @brief Settings page: Keyboard Shortcuts – the page, the keys of its commands and the
///        changes of them
///
/// The page keeps the user's keys (m_custom) apart from the program's (m_defaults) and
/// shows what CommandRegistry::resolveShortcuts() makes of them, so the list shows the
/// keys the commands will have after Apply. Every key given here passes ShortcutRules.
/// The list is in shortcuts_page_list.cpp, the search in shortcuts_page_search.cpp, the
/// selected command and the messages under it in shortcuts_page_detail.cpp, Import and
/// Export in shortcuts_page_files.cpp.

#include "kalahari/gui/settings/shortcuts_page.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/settings/detail/shortcuts_page_internal.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/shortcut_settings.h"
#include "kalahari/gui/utils/key_modifiers.h"
#include "kalahari/gui/widgets/flow_layout.h"
#include "kalahari/gui/widgets/shortcut_recorder.h"

#include <nlohmann/json_fwd.hpp>

#include <QCheckBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <string>
#include <utility>

namespace kalahari::gui {

using shortcuts_page::ItemKind;
using shortcuts_page::keysIn;
using shortcuts_page::kindOf;
using shortcuts_page::pathOf;

// ============================================================================
// Construction
// ============================================================================

ShortcutsPage::ShortcutsPage(CommandRegistry& commands, QWidget* parent)
    : SettingsPage(parent)
    , m_commands(commands)
    , m_fixedGroups(m_rules.fixedGroups())
    , m_defaults(m_commands.defaultShortcuts()) {
    createSearch();
    createList();
    createDetail();
    createButtons();
    buildList();
    // Opened by Help > Keyboard Shortcuts, the page takes the keys in its search, as the
    // shortcuts editors of Visual Studio Code and Visual Studio do
    setFocusProxy(m_search);

    // The keys go through the page as they are seen: the search, the list, the selected
    // command and its message, the buttons under it
    setTabOrder(m_search, m_byKeysButton);
    setTabOrder(m_byKeysButton, m_onlyChanged);
    setTabOrder(m_onlyChanged, m_list);
    setTabOrder(m_list, m_changeButton);
    setTabOrder(m_changeButton, m_removeButton);
    setTabOrder(m_removeButton, m_restoreButton);
    setTabOrder(m_restoreButton, m_messageAcceptButton);
    setTabOrder(m_messageAcceptButton, m_messageCancelButton);
    setTabOrder(m_messageCancelButton, m_restoreAllButton);
    setTabOrder(m_restoreAllButton, m_importButton);
    setTabOrder(m_importButton, m_exportButton);

    // Apply and OK write only the keys the user changed
    auto& settings = core::SettingsManager::getInstance();
    Binding binding;
    binding.key = []() { return std::string(SHORTCUTS_SETTING); };
    binding.stored = [&settings]() { return settings.get<nlohmann::json>(SHORTCUTS_SETTING); };
    binding.shown = [this]() { return shortcutsToJson(m_custom); };
    binding.show = [this](const nlohmann::json& value) {
        // As the program reads them at startup: without the keys no command can have
        m_custom = withoutDefaults(validShortcuts(shortcutsFromJson(value), m_rules));
        hideMessage();
        refresh();
    };
    binding.store = [&settings](const nlohmann::json& value) {
        settings.set<nlohmann::json>(SHORTCUTS_SETTING, value);
    };
    bindCustom(std::move(binding));

    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &ShortcutsPage::updateIcons);
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged, this, [this]() {
        updateColors();
        refresh();
    });
    updateIcons();
    updateColors();
    refresh();
}

void ShortcutsPage::createButtons() {
    m_restoreAllButton = new QPushButton(tr("Restore &All Defaults"));
    m_restoreAllButton->setToolTip(tr("Give every command its default shortcut"));
    m_importButton = new QPushButton(tr("&Import..."));
    m_importButton->setToolTip(tr("Read shortcuts from a file in place of your changes"));
    m_exportButton = new QPushButton(tr("&Export..."));
    m_exportButton->setToolTip(
        tr("Save your changed shortcuts to a file, e.g. for another computer"));
    // Restore All on the left and the files on the right, or under it on a narrow page
    auto* restore = new QHBoxLayout();
    restore->addWidget(m_restoreAllButton);
    restore->addStretch();
    auto* files = new QHBoxLayout();
    files->addWidget(m_importButton);
    files->addWidget(m_exportButton);
    auto* row = new FlowLayout();
    row->addLayout(restore);
    row->addLayout(files);
    pageLayout()->addLayout(row);

    connect(m_restoreAllButton, &QPushButton::clicked, this, &ShortcutsPage::restoreAllDefaults);
    connect(m_importButton, &QPushButton::clicked, this, &ShortcutsPage::chooseImportFile);
    connect(m_exportButton, &QPushButton::clicked, this, &ShortcutsPage::chooseExportFile);
}

// ============================================================================
// The commands and their keys
// ============================================================================

bool ShortcutsPage::selectCommand(const std::string& commandId) {
    const Entry* entry = entryById(commandId);
    if (entry == nullptr) {
        return false;
    }
    if (shortcuts_page::isHiddenInList(entry->item)) {
        setKeySearch(false);
        m_search->clear();
        m_onlyChanged->setChecked(false);
    }
    entry->item->parent()->setExpanded(true);
    m_list->setCurrentItem(entry->item);
    m_list->scrollTo(m_list->indexFromItem(entry->item));
    return true;
}

KeyboardShortcut ShortcutsPage::shortcutOf(const std::string& commandId) const {
    return keysIn(resolved(), commandId);
}

const ShortcutsPage::Entry* ShortcutsPage::entryOf(const QTreeWidgetItem* item) const {
    if (item == nullptr || kindOf(item) != ItemKind::Command) {
        return nullptr;
    }
    const int index = item->data(0, shortcuts_page::INDEX_ROLE).toInt();
    return index >= 0 && std::cmp_less(index, m_entries.size()) ? &m_entries[index] : nullptr;
}

const ShortcutsPage::Entry* ShortcutsPage::currentEntry() const {
    return entryOf(m_list->currentItem());
}

const ShortcutsPage::Entry* ShortcutsPage::entryById(const std::string& id) const {
    const auto found = std::ranges::find(m_entries, id, &Entry::id);
    return found != m_entries.end() ? &*found : nullptr;
}

const FixedKeys* ShortcutsPage::fixedKeysOf(const QTreeWidgetItem* item,
                                            const FixedKeyGroup** group) const {
    if (group != nullptr) {
        *group = nullptr;
    }
    if (item == nullptr) {
        return nullptr;
    }
    const ItemKind kind = kindOf(item);
    if (kind != ItemKind::FixedGroup && kind != ItemKind::FixedRow) {
        return nullptr;
    }
    const int groupIndex = item->data(0, shortcuts_page::INDEX_ROLE).toInt();
    if (groupIndex < 0 || std::cmp_greater_equal(groupIndex, m_fixedGroups.size())) {
        return nullptr;
    }
    const FixedKeyGroup& fixedGroup = m_fixedGroups[groupIndex];
    if (group != nullptr) {
        *group = &fixedGroup;
    }
    if (kind == ItemKind::FixedGroup) {
        return nullptr;
    }
    const int rowIndex = item->data(0, shortcuts_page::ROW_ROLE).toInt();
    return rowIndex >= 0 && std::cmp_less(rowIndex, fixedGroup.rows.size())
               ? &fixedGroup.rows[rowIndex]
               : nullptr;
}

QString ShortcutsPage::titleOf(const std::string& commandId) const {
    if (const Entry* entry = entryById(commandId)) {
        return pathOf({entry->menu, entry->label});
    }
    if (const Command* command = m_commands.getCommand(commandId)) {
        return QString::fromStdString(command->label);
    }
    return QString::fromStdString(commandId);
}

QString ShortcutsPage::labelOf(const std::string& commandId) const {
    if (const Entry* entry = entryById(commandId)) {
        return entry->label;
    }
    return titleOf(commandId);
}

KeyboardShortcut ShortcutsPage::defaultOf(const std::string& commandId) const {
    return keysIn(m_defaults, commandId);
}

CommandRegistry::ShortcutMap ShortcutsPage::resolved() const {
    return CommandRegistry::resolveShortcuts(m_defaults, m_custom);
}

std::string ShortcutsPage::ownerOf(const KeyboardShortcut& keys,
                                   const std::string& exceptId) const {
    return ownerOfKeys(resolved(), keys, exceptId);
}

CommandRegistry::ShortcutMap ShortcutsPage::withoutDefaults(
    const CommandRegistry::ShortcutMap& custom) const {
    CommandRegistry::ShortcutMap changed;
    for (const auto& [id, keys] : custom) {
        const auto programKeys = m_defaults.find(id);
        if (programKeys == m_defaults.end() || programKeys->second != keys) {
            changed[id] = keys;
        }
    }
    return changed;
}

void ShortcutsPage::setKeys(const std::string& commandId, const KeyboardShortcut& keys) {
    const auto programKeys = m_defaults.find(commandId);
    if (programKeys != m_defaults.end() && programKeys->second == keys) {
        m_custom.erase(commandId);
    } else {
        m_custom[commandId] = keys;
    }
}

// ============================================================================
// Changes
// ============================================================================

void ShortcutsPage::assignKeys(QKeyCombination pressed) {
    const Entry* entry = currentEntry();
    if (entry == nullptr) {
        return;
    }
    const std::string id = entry->id;
    const KeyboardShortcut keys = KeyboardShortcut::fromKeyCombination(pressed);
    hideMessage();

    if (shortcutOf(id) == keys) {
        refresh();
        returnFocus();
        return;
    }

    KeyCheck check = m_rules.check(pressed, id);
    if (check.result == KeyCheck::Result::Refused) {
        refresh();
        showMessage(MessageKind::Error, check.reason.toHtmlEscaped());
        returnFocus();
        return;
    }
    // The program's own keys of the command come back as Restore Default brings them
    if (keys == defaultOf(id)) {
        check = {};
    }

    const std::string owner = ownerOf(keys, id);
    if (owner.empty() && check.result == KeyCheck::Result::Allowed) {
        setKeys(id, keys);
        refresh();
        returnFocus();
        return;
    }

    // Keys another command has, or keys some desktops take: the user decides
    QStringList lines;
    if (!owner.empty()) {
        lines.append(tr("%1 already belongs to <b>%2</b>: if you assign it here, that command "
                        "will be left without a shortcut.")
                         .arg(ShortcutRules::shortcutText(keys).toHtmlEscaped(),
                              titleOf(owner).toHtmlEscaped()));
    }
    if (check.result == KeyCheck::Result::Warning) {
        lines.append(check.reason.toHtmlEscaped());
    }
    refresh();
    showMessage(MessageKind::Warning, lines.join(QStringLiteral("<br>")), tr("Assi&gn Anyway"),
                [this, id, keys, owner]() {
                    if (!owner.empty()) {
                        setKeys(owner, KeyboardShortcut());
                    }
                    setKeys(id, keys);
                    refresh();
                    if (!owner.empty()) {
                        showMessage(
                            MessageKind::Information,
                            tr("%1 now has no shortcut.").arg(titleOf(owner).toHtmlEscaped()));
                    } else {
                        hideMessage();
                    }
                    returnFocus();
                });
}

void ShortcutsPage::startChange(QWidget* returnTo) {
    if (currentEntry() == nullptr) {
        return;
    }
    m_returnFocus = returnTo != nullptr ? returnTo : m_list;
    hideMessage();
    m_keysField->startRecording(changePrompt());
    showDetail();
}

void ShortcutsPage::removeKeys(QWidget* returnTo) {
    const Entry* entry = currentEntry();
    if (entry == nullptr) {
        return;
    }
    hideMessage();
    setKeys(entry->id, KeyboardShortcut());
    refresh();
    m_returnFocus = returnTo;
    returnFocus();
}

void ShortcutsPage::restoreDefault() {
    const Entry* entry = currentEntry();
    if (entry == nullptr) {
        return;
    }
    const std::string id = entry->id;
    const KeyboardShortcut programKeys = defaultOf(id);
    hideMessage();

    const std::string owner = ownerOf(programKeys, id);
    if (owner.empty()) {
        setKeys(id, programKeys);
        refresh();
        // The button is off now: the keys go to the change
        m_returnFocus = m_changeButton;
        returnFocus();
        return;
    }
    // Cancel gives the keys back to the button
    m_returnFocus = m_restoreButton;
    showMessage(MessageKind::Warning,
                tr("The default shortcut %1 now belongs to <b>%2</b>: if you restore it, that "
                   "command will be left without a shortcut.")
                    .arg(ShortcutRules::shortcutText(programKeys).toHtmlEscaped(),
                         titleOf(owner).toHtmlEscaped()),
                tr("Restore A&nyway"), [this, id, programKeys, owner]() {
                    setKeys(owner, KeyboardShortcut());
                    setKeys(id, programKeys);
                    refresh();
                    showMessage(MessageKind::Information,
                                tr("%1 now has no shortcut.").arg(titleOf(owner).toHtmlEscaped()));
                    m_returnFocus = m_changeButton;
                    returnFocus();
                });
}

void ShortcutsPage::restoreAllDefaults() {
    hideMessage();
    if (m_custom.empty()) {
        showMessage(MessageKind::Information,
                    tr("All the commands already have their default shortcuts."));
        return;
    }
    m_custom.clear();
    refresh();
    showMessage(MessageKind::Information,
                tr("All the commands have their default shortcuts again. Apply or OK will save "
                   "this change, Cancel will discard it."));
}

// ============================================================================
// The keys on the page
// ============================================================================

void ShortcutsPage::focusList() {
    const QTreeWidgetItem* item = m_list->currentItem();
    if (item == nullptr || shortcuts_page::isHiddenInList(item)) {
        if (QTreeWidgetItem* first = firstShownItem()) {
            m_list->setCurrentItem(first);
        }
    }
    m_list->setFocus(Qt::OtherFocusReason);
}

void ShortcutsPage::returnFocus() {
    QWidget* target = m_returnFocus;
    if (target == nullptr || !target->isEnabled() || target->isHidden()) {
        target = m_list;
    }
    target->setFocus(Qt::OtherFocusReason);
}

void ShortcutsPage::activateItem(QTreeWidgetItem* item) {
    if (entryOf(item) != nullptr) {
        startChange(m_list);
    } else if (item != nullptr && item->childCount() > 0) {
        item->setExpanded(!item->isExpanded());
    }
}

bool ShortcutsPage::eventFilter(QObject* watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::KeyPress:
        if (keyPressed(watched, *static_cast<QKeyEvent*>(event))) {
            return true;
        }
        break;
    case QEvent::FocusIn:
        // Back in the field while searching by keys: press the next keys
        if (watched == m_search && m_keySearch && !m_search->isRecording()) {
            recordSearchKeys();
        }
        break;
    case QEvent::MouseButtonRelease:
        if (watched == m_keysField && currentEntry() != nullptr && !m_keysField->isRecording()) {
            startChange(m_list);
        }
        break;
    case QEvent::Resize:
        if (watched == m_detail) {
            arrangeKeysRow();
        } else if (watched == m_list->viewport()) {
            fitKeysColumn();
        }
        break;
    default:
        break;
    }
    return SettingsPage::eventFilter(watched, event);
}

bool ShortcutsPage::keyPressed(const QObject* watched, const QKeyEvent& key) {
    if (utils::modifiersWithoutKeypad(key) != Qt::NoModifier) {
        return false;
    }
    if (watched == m_list) {
        return listKeyPressed(key);
    }
    const bool enter = key.key() == Qt::Key_Return || key.key() == Qt::Key_Enter;
    if (watched == m_search && !m_search->isRecording() && (enter || key.key() == Qt::Key_Down)) {
        focusList();
        return true;
    }
    if ((watched == m_messageAcceptButton || watched == m_messageCancelButton) &&
        key.key() == Qt::Key_Escape) {
        hideMessage();
        returnFocus();
        return true;
    }
    return false;
}

bool ShortcutsPage::listKeyPressed(const QKeyEvent& key) {
    switch (key.key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
        activateItem(m_list->currentItem());
        return true;
    case Qt::Key_F2:
        if (currentEntry() != nullptr) {
            startChange(m_list);
        }
        return true;
    case Qt::Key_Delete:
        if (currentEntry() == nullptr || !m_removeButton->isEnabled()) {
            return false;
        }
        removeKeys(m_list);
        return true;
    default:
        return false;
    }
}

// ============================================================================
// The width of the page
// ============================================================================

int ShortcutsPage::scrollBarRoom() const {
    // The page of the dialog is in a scroll area: the room its scroll bar takes when the
    // page gets taller than the window (a message), as QAbstractScrollArea gives it
    for (const QWidget* parent = parentWidget(); parent != nullptr;
         parent = parent->parentWidget()) {
        const auto* scrollArea = qobject_cast<const QScrollArea*>(parent);
        if (scrollArea == nullptr) {
            continue;
        }
        const QScrollBar* bar = scrollArea->verticalScrollBar();
        const QStyle* style = scrollArea->style();
        if (bar->isVisibleTo(scrollArea) ||
            scrollArea->verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOff ||
            style->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, bar) != 0) {
            // Shown already (the page is narrower), never shown, or over the page
            return 0;
        }
        int room = bar->sizeHint().width();
        if (style->styleHint(QStyle::SH_ScrollView_FrameOnlyAroundContents, nullptr, scrollArea) !=
            0) {
            room += style->pixelMetric(QStyle::PM_ScrollView_ScrollBarSpacing, nullptr, scrollArea);
        }
        return room;
    }
    return 0;
}

void ShortcutsPage::resizeEvent(QResizeEvent* event) {
    SettingsPage::resizeEvent(event);
    arrangeSearchRow();
    // The page settles after the message came (a scroll bar, a line more of the message):
    // the message stays in sight
    if (!m_message->isHidden()) {
        revealMessage();
    }
}

}  // namespace kalahari::gui
