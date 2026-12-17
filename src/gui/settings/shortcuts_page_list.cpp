// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page_list.cpp
/// @brief Settings > Keyboard Shortcuts: the list – the commands in the order of the menus,
///        the characters, the fixed keys, and the keys the commands have

#include "kalahari/core/art_provider.h"
#include "kalahari/core/theme.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/character_commands.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/settings/detail/shortcuts_page_internal.h"
#include "kalahari/gui/settings/shortcuts_page.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/utils/text_flags.h"
#include "kalahari/gui/widgets/shortcut_recorder.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QBrush>
#include <QFont>
#include <QFontMetrics>
#include <QHeaderView>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

using shortcuts_page::INDEX_ROLE;
using shortcuts_page::ItemKind;
using shortcuts_page::KIND_ROLE;
using shortcuts_page::kindOf;
using shortcuts_page::ROW_ROLE;

namespace {

constexpr int NAME_ROLE = Qt::UserRole + 3;        ///< The name the list paints before a note
constexpr int NOTE_ROLE = Qt::UserRole + 4;        ///< A muted note after the name
constexpr int NOTE_COLOR_ROLE = Qt::UserRole + 5;  ///< The color of the note
constexpr int LOCK_ROLE = Qt::UserRole + 6;        ///< A lock after the name: fixed keys (QIcon)

constexpr int LIST_MIN_ROWS = 3;         ///< On a small screen the list shrinks to this many rows
constexpr int KEYS_COLUMN_PADDING = 24;  ///< Room around the keys in their column
constexpr double KEYS_COLUMN_SHARE = 0.38;  ///< The keys' column has at least this much of the list
constexpr int LOCK_GAP = 4;                 ///< Between a name and its lock
constexpr double LOCK_OPACITY = 0.7;        ///< The lock is quieter than the name

/// The mark of a changed shortcut, before its keys
constexpr QChar CHANGED_MARK = u'●';

/// The list of the commands. It asks only for its smallest height and takes the room the
/// page leaves it: a scroll area gives a page with wrapped labels its preferred height, so
/// on a small screen the list gives up its rows before the page has to scroll
class CommandList : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

    [[nodiscard]] QSize sizeHint() const override {
        return {QTreeWidget::sizeHint().width(), minimumHeight()};
    }

    /// Scrolled by pixels (the style of macOS), Qt leaves the last pixel of a row it brings
    /// up from below under the edge of the list: the row is shown whole. (scrollToItem()
    /// goes past this: the page scrolls with scrollTo().)
    void scrollTo(const QModelIndex& index, ScrollHint hint = EnsureVisible) override {
        QTreeWidget::scrollTo(index, hint);
        if (verticalScrollMode() != ScrollPerPixel ||
            (hint != EnsureVisible && hint != PositionAtBottom)) {
            return;
        }
        const QRect row = visualRect(index);
        const int hidden = row.bottom() - (viewport()->height() - 1);
        if (row.isValid() && hidden > 0 && row.top() - hidden >= 0) {
            verticalScrollBar()->setValue(verticalScrollBar()->value() + hidden);
        }
    }

protected:
    /// The rows get less room (what is under the list grows, a scroll bar comes, the header
    /// gets higher): the selected row stays in sight if it was
    void resizeEvent(QResizeEvent* event) override {
        // The size is the rows' room (the viewport's), and the base fits the scroll bar to it
        QTreeWidget::resizeEvent(event);
        const int before = event->oldSize().height();
        QTreeWidgetItem* current = currentItem();
        if (current == nullptr || before <= event->size().height()) {
            return;
        }
        // The rows have not moved: was the row in the room the list had?
        const QRect row = visualItemRect(current);
        if (row.isValid() && row.bottom() >= 0 && row.top() < before) {
            scrollTo(indexFromItem(current));
        }
    }
};

/// The colors of an item in its state
QPalette::ColorGroup colorGroupOf(QStyle::State state) {
    if (!state.testFlag(QStyle::State_Enabled)) {
        return QPalette::Disabled;
    }
    return state.testFlag(QStyle::State_Active) ? QPalette::Normal : QPalette::Inactive;
}

/// A line of text left in its room, in the middle of its height
int lineFlags() {
    return utils::textFlags(Qt::AlignLeft | Qt::AlignVCenter, {Qt::TextSingleLine});
}

/// Paints a command's name with a muted note after it ("not available yet"), and a group of
/// fixed keys with a lock after its name; every other item as usual
class NameDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        const QString note = index.data(NOTE_ROLE).toString();
        const auto lock = index.data(LOCK_ROLE).value<QIcon>();
        if (index.column() != 0 || (note.isEmpty() && lock.isNull())) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem item = option;
        initStyleOption(&item, index);
        item.text.clear();
        const QWidget* widget = item.widget;
        const QStyle* style = widget != nullptr ? widget->style() : QApplication::style();
        // The row, its selection and its focus, without the text
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, widget);

        // The text where the style puts it
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, widget) + 1;
        QRect room = style->subElementRect(QStyle::SE_ItemViewItemText, &item, widget)
                         .adjusted(margin, 0, -margin, 0);
        const bool selected = item.state.testFlag(QStyle::State_Selected);
        const QColor text = item.palette.color(
            colorGroupOf(item.state), selected ? QPalette::HighlightedText : QPalette::Text);
        const QFontMetrics metrics(item.font);
        const int lockSize = metrics.ascent();
        const int lockRoom = lock.isNull() ? 0 : LOCK_GAP + lockSize;

        painter->save();
        painter->setClipRect(room);
        painter->setFont(item.font);
        painter->setPen(text);
        const QString name = metrics.elidedText(index.data(NAME_ROLE).toString(), Qt::ElideRight,
                                                std::max(room.width() - lockRoom, 0));
        painter->drawText(room, lineFlags(), name);
        room.setLeft(room.left() + metrics.horizontalAdvance(name));

        if (!lock.isNull()) {
            const QRect lockRect(room.left() + LOCK_GAP, room.center().y() - (lockSize / 2) + 1,
                                 lockSize, lockSize);
            painter->setOpacity(LOCK_OPACITY);
            lock.paint(painter, lockRect, Qt::AlignCenter,
                       selected ? QIcon::Selected : QIcon::Normal);
            painter->setOpacity(1.0);
        }
        if (!note.isEmpty() && room.width() > 0) {
            const auto noteColor = index.data(NOTE_COLOR_ROLE).value<QColor>();
            paintNote(painter, item.font, room, note,
                      selected || !noteColor.isValid() ? text : noteColor);
        }
        painter->restore();
    }

private:
    /// The note in brackets after the name, in a font that is not bold
    static void paintNote(QPainter* painter, const QFont& font, const QRect& room,
                          const QString& note, const QColor& color) {
        QFont noteFont = font;
        noteFont.setBold(false);
        painter->setFont(noteFont);
        painter->setPen(color);
        const QString shown = QFontMetrics(noteFont).elidedText(QStringLiteral(" (%1)").arg(note),
                                                                Qt::ElideRight, room.width());
        painter->drawText(room, lineFlags(), shown);
    }
};

/// A part of a menu: a submenu with its items, or a command
struct MenuNode {
    std::string name;                  ///< A submenu's part of Command::menuPath
    const Command* command = nullptr;  ///< A command
    std::vector<MenuNode> children;    ///< A submenu's items, in the menu's order
};

/// Put a command in its submenu; a submenu stands where its first command is, as in the menu
void addToMenu(MenuNode& menu, const std::vector<std::string>& submenus, const Command* command) {
    MenuNode* node = &menu;
    for (const std::string& name : submenus) {
        const auto found = std::ranges::find_if(node->children, [&name](const MenuNode& child) {
            return child.command == nullptr && child.name == name;
        });
        node = found != node->children.end()
                   ? &*found
                   : &node->children.emplace_back(
                         MenuNode{.name = name, .command = nullptr, .children = {}});
    }
    node->children.push_back({.name = {}, .command = command, .children = {}});
}

/// A command of a menu with the titles of the submenus it is in
struct MenuItem {
    const Command* command = nullptr;
    QStringList submenus;
};

/// The commands of a menu depth first: the items of a submenu where the submenu is
std::vector<MenuItem> itemsOf(const MenuNode& menu) {
    std::vector<MenuItem> items;
    // The way down to the submenu gone through, each part with the next of its items, and
    // the titles of the submenus on it
    std::vector<std::pair<const MenuNode*, std::size_t>> way{{&menu, 0}};
    QStringList titles;
    while (!way.empty()) {
        auto& [node, next] = way.back();
        if (next == node->children.size()) {
            way.pop_back();
            if (!way.empty()) {
                titles.removeLast();
            }
            continue;
        }
        const MenuNode& child = node->children[next++];
        if (child.command != nullptr) {
            items.push_back({.command = child.command, .submenus = titles});
        } else {
            titles.append(MenuBuilder::menuTitle(child.name));
            way.emplace_back(&child, 0);
        }
    }
    return items;
}

/// A group of the list: its name bold over both columns
QTreeWidgetItem* newGroup(QTreeWidget* list, const QString& title, ItemKind kind) {
    auto* group = new QTreeWidgetItem(list);
    group->setText(0, title);
    group->setData(0, KIND_ROLE, static_cast<int>(kind));
    group->setFirstColumnSpanned(true);
    QFont font = list->font();
    font.setBold(true);
    group->setFont(0, font);
    return group;
}

}  // namespace

void ShortcutsPage::createList() {
    m_list = new CommandList();
    m_list->setObjectName(QStringLiteral("shortcutsList"));
    m_list->setColumnCount(2);
    m_list->setHeaderLabels({tr("Command"), tr("Shortcut")});
    m_list->setAccessibleName(tr("Commands and their shortcuts"));
    m_list->setItemDelegateForColumn(0, new NameDelegate(m_list));
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    // A double click changes a command's keys (a group's opens or closes it: itemDoubleClicked)
    m_list->setExpandsOnDoubleClick(false);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::Interactive);
    // On a small screen the list gives up its rows first (CommandList); the page scrolls
    // only below this
    const int rowHeight = m_list->fontMetrics().height() + 4;
    m_list->setMinimumHeight(m_list->header()->sizeHint().height() + (LIST_MIN_ROWS * rowHeight) +
                             (2 * m_list->frameWidth()));
    m_list->installEventFilter(this);
    // A new width gives the keys' column its share again (fitKeysColumn)
    m_list->viewport()->installEventFilter(this);
    pageLayout()->addWidget(m_list, 1);

    connect(m_list, &QTreeWidget::currentItemChanged, this, [this]() {
        hideMessage();
        showDetail();
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &ShortcutsPage::activateItem);
}

// ============================================================================
// The items
// ============================================================================

void ShortcutsPage::buildList() {
    const std::vector<Command> commands = m_commands.getAllCommands();
    addMenuGroups(commands);
    addCharacterGroup(commands);
    addFixedGroups();

    // What the list says when the search leaves nothing in it
    m_noMatchItem = new QTreeWidgetItem(m_list);
    m_noMatchItem->setData(0, KIND_ROLE, static_cast<int>(ItemKind::NoMatch));
    m_noMatchItem->setFlags(Qt::ItemIsEnabled);
    m_noMatchItem->setFirstColumnSpanned(true);
    m_noMatchItem->setHidden(true);

    m_list->expandAll();
}

void ShortcutsPage::addMenuGroups(const std::vector<Command>& commands) {
    // A command of keys alone (Alt+Shift+D, the date at once) under the menu its path names
    std::map<std::string, std::vector<const Command*>> byMenu;
    for (const Command& command : commands) {
        const std::vector<std::string> path = MenuBuilder::menuPathParts(command.menuPath);
        if (path.empty() || !command.isShortcutCustomizable) {
            continue;
        }
        if (command.canExecute() || !defaultOf(command.id).isEmpty()) {
            byMenu[path.front()].push_back(&command);
        }
    }
    for (const std::string& menu : MenuBuilder::topLevelMenus()) {
        if (const auto found = byMenu.find(menu); found != byMenu.end()) {
            addMenuGroup(menu, found->second);
        }
    }
}

void ShortcutsPage::addMenuGroup(const std::string& menu, std::vector<const Command*> commands) {
    std::ranges::stable_sort(commands, [](const Command* a, const Command* b) {
        return a->menuOrder != b->menuOrder ? a->menuOrder < b->menuOrder : a->id < b->id;
    });
    MenuNode root;
    for (const Command* command : commands) {
        addToMenu(root, MenuBuilder::submenusOf(command->menuPath), command);
    }
    QTreeWidgetItem* group = newGroup(m_list, MenuBuilder::menuTitle(menu), ItemKind::Menu);
    for (const auto& [command, submenus] : itemsOf(root)) {
        addEntry(group, *command,
                 shortcuts_page::pathOf(submenus +
                                        QStringList{QString::fromStdString(command->label)}));
    }
}

void ShortcutsPage::addCharacterGroup(const std::vector<Command>& commands) {
    // The characters the writer gave keys in Insert > Special Character..., by their codes
    std::vector<const Command*> characters;
    for (const Command& command : commands) {
        if (isCharacterCommand(command.id) && command.isShortcutCustomizable) {
            characters.push_back(&command);
        }
    }
    if (characters.empty()) {
        return;
    }
    std::ranges::sort(characters, {},
                      [](const Command* command) { return *characterOfCommand(command->id); });
    //: The group of Settings > Keyboard Shortcuts with the characters given keys in
    //: Insert > Special Character...
    QTreeWidgetItem* group = newGroup(m_list, tr("Characters"), ItemKind::Menu);
    for (const Command* command : characters) {
        addEntry(group, *command, QString::fromStdString(command->label));
    }
}

void ShortcutsPage::addFixedGroups() {
    // The keys no command can have, last and muted (updateColors), the groups with a lock
    // (updateIcons): so it is seen what is taken
    for (std::size_t groupIndex = 0; groupIndex < m_fixedGroups.size(); ++groupIndex) {
        const FixedKeyGroup& fixedGroup = m_fixedGroups[groupIndex];
        QTreeWidgetItem* group = newGroup(m_list, fixedGroup.title, ItemKind::FixedGroup);
        group->setData(0, NAME_ROLE, fixedGroup.title);
        group->setData(0, INDEX_ROLE, static_cast<int>(groupIndex));
        group->setToolTip(0, explanationOf(fixedGroup, nullptr));
        for (std::size_t rowIndex = 0; rowIndex < fixedGroup.rows.size(); ++rowIndex) {
            const FixedKeys& fixed = fixedGroup.rows[rowIndex];
            auto* item = new QTreeWidgetItem(group);
            item->setText(0, fixed.label);
            item->setText(1, fixed.keysText());
            item->setToolTip(1, fixed.keysText());
            item->setData(0, KIND_ROLE, static_cast<int>(ItemKind::FixedRow));
            item->setData(0, INDEX_ROLE, static_cast<int>(groupIndex));
            item->setData(0, ROW_ROLE, static_cast<int>(rowIndex));
        }
    }
}

void ShortcutsPage::addEntry(QTreeWidgetItem* group, const Command& command, const QString& label) {
    Entry entry;
    entry.id = command.id;
    entry.menu = group->text(0);
    entry.label = label;
    entry.available = command.canExecute();
    entry.item = new QTreeWidgetItem(group);
    entry.item->setText(0, label);
    if (!entry.available) {
        // Muted after the name (NameDelegate); a screen reader reads both
        const QString note = command.unavailableNote.empty()
                                 ? tr("in preparation")
                                 : QString::fromStdString(command.unavailableNote);
        entry.item->setText(0, QStringLiteral("%1 (%2)").arg(label, note));
        entry.item->setData(0, NAME_ROLE, label);
        entry.item->setData(0, NOTE_ROLE, note);
    }
    entry.item->setData(0, KIND_ROLE, static_cast<int>(ItemKind::Command));
    entry.item->setData(0, INDEX_ROLE, static_cast<int>(m_entries.size()));
    m_entries.push_back(std::move(entry));
}

// ============================================================================
// The keys, the colors and the icons
// ============================================================================

void ShortcutsPage::refresh() {
    const CommandRegistry::ShortcutMap keysNow = resolved();
    // As wide as the keys of the commands; the long lists of the fixed keys are cut short
    int widest = m_list->header()->fontMetrics().horizontalAdvance(m_list->headerItem()->text(1));
    for (const Entry& entry : m_entries) {
        widest = std::max(widest, showKeys(entry, shortcuts_page::keysIn(keysNow, entry.id)));
    }
    m_keysColumnWidth = widest + KEYS_COLUMN_PADDING;
    fitKeysColumn();

    // The field under the list shows the keys of any command whole, and what it asks for
    // while it records them
    const QFontMetrics fieldMetrics(m_keysField->font());
    m_widestKeys = std::max(fieldMetrics.horizontalAdvance(changePrompt()),
                            fieldMetrics.horizontalAdvance(tr("No shortcut")));
    for (const auto& [id, keys] : keysNow) {
        m_widestKeys = std::max(m_widestKeys,
                                fieldMetrics.horizontalAdvance(ShortcutRules::shortcutText(keys)));
    }
    arrangeKeysRow();

    applyFilter();
    showDetail();
}

int ShortcutsPage::showKeys(const Entry& entry, const KeyboardShortcut& keys) {
    const KeyboardShortcut programKeys = defaultOf(entry.id);
    const bool changed = keys != programKeys;
    QString text = ShortcutRules::shortcutText(keys);
    QString programText;
    QVariant spoken;
    if (changed) {
        // A changed shortcut stands out, the mark alone where it was removed
        text = keys.isEmpty() ? QString(CHANGED_MARK) : QString(CHANGED_MARK) + u' ' + text;
        programText = programKeys.isEmpty()
                          ? tr("Default: no shortcut")
                          : tr("Default: %1").arg(ShortcutRules::shortcutText(programKeys));
        // Screen readers say "changed" instead of reading the mark
        spoken =
            tr("%1, changed").arg(keys.isEmpty() ? tr("none") : ShortcutRules::shortcutText(keys));
    }
    QFont font = m_list->font();
    font.setBold(changed);
    entry.item->setText(1, text);
    entry.item->setFont(1, font);
    entry.item->setData(1, Qt::ForegroundRole,
                        changed ? QVariant(QBrush(m_changedColor)) : QVariant());
    entry.item->setToolTip(0, programText);
    entry.item->setToolTip(1, programText);
    entry.item->setData(1, Qt::AccessibleTextRole, spoken);
    return QFontMetrics(font).horizontalAdvance(text);
}

void ShortcutsPage::fitKeysColumn() {
    const auto share = static_cast<int>(m_list->viewport()->width() * KEYS_COLUMN_SHARE);
    const int width = std::max(m_keysColumnWidth, share);
    if (m_list->columnWidth(1) != width) {
        m_list->setColumnWidth(1, width);
    }
}

void ShortcutsPage::updateColors() {
    const core::Theme& theme = core::ThemeManager::getInstance().getCurrentTheme();
    // Readable on the list as the text of the annotations' cards is on theirs
    m_mutedColor = readableColor(theme.palette.placeholderText, theme.palette.base,
                                 MIN_TEXT_CONTRAST);
    m_changedColor = readableColor(theme.palette.link, theme.palette.base, MIN_TEXT_CONTRAST);

    for (int top = 0; top < m_list->topLevelItemCount(); ++top) {
        QTreeWidgetItem* group = m_list->topLevelItem(top);
        if (kindOf(group) != ItemKind::FixedGroup) {
            continue;
        }
        group->setForeground(0, m_mutedColor);
        for (int child = 0; child < group->childCount(); ++child) {
            group->child(child)->setForeground(0, m_mutedColor);
            group->child(child)->setForeground(1, m_mutedColor);
        }
    }
    for (const Entry& entry : m_entries) {
        if (!entry.available) {
            entry.item->setData(0, NOTE_COLOR_ROLE, m_mutedColor);
        }
    }
    m_noMatchItem->setForeground(0, m_mutedColor);
}

void ShortcutsPage::updateIcons() {
    const QIcon lock = core::ArtProvider::getInstance().getIcon(QStringLiteral("common.lock"),
                                                                core::IconContext::TreeView);
    // After the name (NameDelegate): the name comes first, as in the menus
    for (int top = 0; top < m_list->topLevelItemCount(); ++top) {
        QTreeWidgetItem* group = m_list->topLevelItem(top);
        if (kindOf(group) == ItemKind::FixedGroup) {
            group->setData(0, LOCK_ROLE, lock);
        }
    }
    if (!m_message->isHidden()) {
        styleMessage();
    }
}

}  // namespace kalahari::gui
