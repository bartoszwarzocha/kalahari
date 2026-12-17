// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file shortcuts_page_search.cpp
/// @brief Settings > Keyboard Shortcuts: the search – by the names of the commands and by
///        their keys, written or pressed – and "Only Changed"

#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/settings/detail/shortcuts_page_internal.h"
#include "kalahari/gui/settings/shortcuts_page.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/widgets/flow_layout.h"
#include "kalahari/gui/widgets/shortcut_recorder.h"

#include <QCheckBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMargins>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringView>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <string>

namespace kalahari::gui {

using shortcuts_page::isHiddenInList;
using shortcuts_page::keysIn;

namespace {

/// A text as the search compares it: case folded, without spaces
QString searchForm(const QString& text) {
    QString form = text.toCaseFolded();
    form.remove(QLatin1Char(' '));
    return form;
}

/// How many letters of the end of a word of letters the search leaves out: one of a word of
/// five letters or more, two of a word of seven
qsizetype endingOf(const QString& word) {
    constexpr qsizetype LONG_WORD = 7;
    constexpr qsizetype WORD_WITH_ENDING = 5;
    if (word.size() >= LONG_WORD) {
        return 2;
    }
    return word.size() >= WORD_WITH_ENDING ? 1 : 0;
}

/// The beginnings of the words of a search, case folded: a word without its ending
/// (endingOf()), so that a name with another form of the word is found too: "książka" finds
/// "Zamknij książkę", "akapit" "w akapicie". A word with other characters stays whole:
/// "ctrl+h" is a key, not the "ctrl+" of "(Ctrl+Alt)"
QStringList searchStems(const QString& text) {
    QStringList stems;
    const QStringList words = text.toCaseFolded().simplified().split(QLatin1Char(' '),
                                                                     Qt::SkipEmptyParts);
    for (const QString& word : words) {
        const bool letters = std::ranges::all_of(word, [](QChar character) {
            return character.isLetter();
        });
        stems.append(word.left(word.size() - (letters ? endingOf(word) : 0)));
    }
    return stems;
}

/// Whether a name has the search: the whole text searched for, or the beginnings of all its
/// words, in any order
bool nameHas(const QString& name, const QString& query, const QStringList& stems) {
    const QString form = searchForm(name);
    return form.contains(query) ||
           (!stems.isEmpty() && std::ranges::all_of(stems, [&form](const QString& stem) {
               return form.contains(stem);
           }));
}

/// Whether a character of a text of keys stands between two key names: "+" between the
/// keys, "," between the keys of a list, the symbols of the modifiers on macOS
bool isKeyNameBoundary(QChar character) {
    return QStringView(u"+,\u2303\u2325\u21E7\u2318").contains(character);
}

/// Whether a name is the whole name of a key ("h", "f1", "home"), not its beginning ("ho")
bool isWholeKeyName(const QString& name) {
    if (name.isEmpty()) {
        return false;
    }
    constexpr std::array FORMATS{QKeySequence::PortableText, QKeySequence::NativeText};
    return std::ranges::any_of(FORMATS, [&name](QKeySequence::SequenceFormat format) {
        const QKeySequence keys = QKeySequence::fromString(name, format);
        return keys.count() == 1 && keys[0].key() != Qt::Key_unknown &&
               keys[0].keyboardModifiers() == Qt::NoModifier &&
               searchForm(keys.toString(format)) == name;
    });
}

/// The key name a search ends with: after its last "+" ("+" itself, the key, after "++"),
/// without the symbols of the modifiers on macOS
QString lastKeyName(const QString& query) {
    QString name = query.endsWith(QLatin1String("++")) || query == QLatin1String("+")
                       ? QStringLiteral("+")
                       : query.mid(query.lastIndexOf(QLatin1Char('+')) + 1);
    while (!name.isEmpty() && name.front() != QLatin1Char('+') && isKeyNameBoundary(name.front())) {
        name.remove(0, 1);
    }
    return name;
}

/// Whether a text of keys ("Ctrl+F4", "Ctrl+Home, Ctrl+End") has the search from the
/// beginning of a key name on; with toNameEnd also to the end of a key name, as for a search
/// that ends with a whole key name: "ctrl+h" then finds Ctrl+H and not Ctrl+Home, "f1"
/// Shift+F1 and not F12
bool keysTextHas(const QString& keysText, const QString& query, bool toNameEnd) {
    if (query.isEmpty()) {
        return true;
    }
    const QString text = searchForm(keysText);
    for (qsizetype at = text.indexOf(query); at >= 0; at = text.indexOf(query, at + 1)) {
        const qsizetype end = at + query.size();
        const bool begins = at == 0 || isKeyNameBoundary(text.at(at - 1)) ||
                            isKeyNameBoundary(query.front());
        const bool ends = !toNameEnd || end == text.size() || isKeyNameBoundary(text.at(end));
        if (begins && ends) {
            return true;
        }
    }
    return false;
}

/// Whether the keys, as the list writes them, as the system does or in the portable form,
/// have the search (see keysTextHas())
bool keysContain(QKeyCombination keys, const QString& query, bool toNameEnd) {
    const QKeySequence sequence(keys);
    return keysTextHas(ShortcutRules::keysText(keys), query, toNameEnd) ||
           keysTextHas(sequence.toString(QKeySequence::NativeText), query, toNameEnd) ||
           keysTextHas(sequence.toString(QKeySequence::PortableText), query, toNameEnd);
}

}  // namespace

void ShortcutsPage::createSearch() {
    // The options beside the field, or under it on a narrow page (arrangeSearchRow)
    m_searchRow = new QGridLayout();
    m_searchRow->setColumnStretch(1, 1);
    m_searchLabel = new QLabel(tr("&Search:"));
    m_search = new ShortcutRecorder();
    m_search->setObjectName(QStringLiteral("shortcutsSearch"));
    m_search->setPlaceholderText(textSearchPrompt());
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    m_searchLabel->setBuddy(m_search);

    m_byKeysButton = new QPushButton(tr("Search by &Keys"));
    m_byKeysButton->setObjectName(QStringLiteral("shortcutsByKeys"));
    m_byKeysButton->setCheckable(true);
    m_byKeysButton->setToolTip(tr("Press a shortcut to see what it does"));

    m_onlyChanged = new QCheckBox(tr("&Only Changed"));
    m_onlyChanged->setObjectName(QStringLiteral("shortcutsOnlyChanged"));
    m_onlyChanged->setToolTip(tr("Show only the shortcuts you changed"));

    // In a line of their own where the page is narrower still
    m_searchOptions = new QWidget();
    auto* options = new FlowLayout(m_searchOptions);
    options->addWidget(m_byKeysButton);
    options->addWidget(m_onlyChanged);
    m_searchRow->addWidget(m_searchLabel, 0, 0);
    m_searchRow->addWidget(m_search, 0, 1);
    m_searchRow->addWidget(m_searchOptions, 0, 2);
    pageLayout()->addLayout(m_searchRow);

    connect(m_search, &QLineEdit::textChanged, this, [this]() {
        if (!m_keySearch) {
            applyFilter();
        }
    });
    connect(m_search, &ShortcutRecorder::recorded, this, [this](QKeyCombination keys) {
        m_searchKeys = keys;
        applyFilter();
    });
    connect(m_search, &ShortcutRecorder::recordingStopped, this, [this](bool escape) {
        if (escape) {
            setKeySearch(false);
            return;
        }
        // The field was left: the keys pressed last stay searched for, and the field
        // records again when it gets the keys back
        m_search->setReadOnly(true);
        if (!m_searchKeys) {
            m_search->setPlaceholderText(keySearchPrompt());
        }
    });
    connect(m_byKeysButton, &QPushButton::toggled, this, &ShortcutsPage::setKeySearch);
    connect(m_onlyChanged, &QCheckBox::toggled, this, &ShortcutsPage::applyFilter);
}

void ShortcutsPage::arrangeSearchRow() {
    // The field as wide as the longer of its prompts. They show while the field is empty,
    // and then QLineEdit keeps no room for its clear button.
    const QFontMetrics metrics(m_search->font());
    const int prompts = std::max(metrics.horizontalAdvance(textSearchPrompt()),
                                 metrics.horizontalAdvance(keySearchPrompt()));
    const int fieldWidth = shortcuts_page::lineEditWidth(m_search, prompts);
    const int spacing = std::max(m_searchRow->horizontalSpacing(), 0);
    const int besideWidth = m_searchLabel->sizeHint().width() + spacing + fieldWidth + spacing +
                            m_searchOptions->sizeHint().width();
    const QMargins margins = pageLayout()->contentsMargins();
    const int room = contentsRect().width() - margins.left() - margins.right() - scrollBarRoom();
    const bool under = room < besideWidth;
    if (under == m_searchOptionsUnder) {
        return;
    }
    m_searchOptionsUnder = under;
    m_searchRow->removeWidget(m_searchOptions);
    if (under) {
        m_searchRow->addWidget(m_searchOptions, 1, 1, Qt::AlignLeft);
    } else {
        m_searchRow->addWidget(m_searchOptions, 0, 2);
    }
}

// ============================================================================
// What the list shows
// ============================================================================

void ShortcutsPage::applyFilter() {
    const CommandRegistry::ShortcutMap keysNow = resolved();
    // In the search by keys the field shows the keys, not a text to search for
    const QString query = m_keySearch ? QString() : searchForm(m_search->text());
    m_searchStems = m_keySearch ? QStringList() : searchStems(m_search->text());
    // A whole key name finds that key: "f1" is not F12. While no keys have it, it is a name
    // being written and finds the keys it begins: "shift+f1" finds Shift+F12 on the way
    m_wholeKeyName = !query.isEmpty() && isWholeKeyName(lastKeyName(query)) &&
                     anyKeysHave(keysNow, query);
    const bool filtering = m_onlyChanged->isChecked() || m_keySearch || !query.isEmpty();
    bool anyShown = false;
    for (int top = 0; top < m_list->topLevelItemCount(); ++top) {
        QTreeWidgetItem* group = m_list->topLevelItem(top);
        if (group != m_noMatchItem) {
            anyShown = filterGroup(group, keysNow, query, filtering) || anyShown;
        }
    }

    m_noMatchItem->setHidden(anyShown);
    if (!anyShown) {
        m_noMatchItem->setText(0, noMatchText());
        m_noMatchItem->setToolTip(0, m_noMatchItem->text(0));
    }
    keepSelection();
}

bool ShortcutsPage::filterGroup(QTreeWidgetItem* group, const CommandRegistry::ShortcutMap& keysNow,
                                const QString& query, bool filtering) {
    bool groupShown = false;
    for (int child = 0; child < group->childCount(); ++child) {
        QTreeWidgetItem* item = group->child(child);
        const bool shown = isShown(item, keysNow, query);
        item->setHidden(!shown);
        groupShown = groupShown || shown;
    }
    group->setHidden(!groupShown);
    // What the search found is seen, also in a group closed before
    if (groupShown && filtering) {
        group->setExpanded(true);
    }
    return groupShown;
}

bool ShortcutsPage::anyKeysHave(const CommandRegistry::ShortcutMap& keysNow,
                                const QString& query) const {
    for (int top = 0; top < m_list->topLevelItemCount(); ++top) {
        const QTreeWidgetItem* group = m_list->topLevelItem(top);
        for (int child = 0; child < group->childCount(); ++child) {
            if (keysOfItemHave(group->child(child), keysNow, query, true)) {
                return true;
            }
        }
    }
    return false;
}

void ShortcutsPage::keepSelection() {
    // In sight: the rows shown again over it move it down (a search cleared)
    QTreeWidgetItem* current = m_list->currentItem();
    if (current != nullptr && !isHiddenInList(current)) {
        m_list->scrollTo(m_list->indexFromItem(current));
        return;
    }
    QTreeWidgetItem* first = firstShownItem();
    if (first != current) {
        m_list->setCurrentItem(first);
    }
    if (first == nullptr) {
        showDetail();
    }
}

bool ShortcutsPage::isShown(const QTreeWidgetItem* item,
                            const CommandRegistry::ShortcutMap& keysNow,
                            const QString& query) const {
    const Entry* entry = entryOf(item);
    if (entry == nullptr) {
        return isFixedShown(item, keysNow, query);
    }
    const KeyboardShortcut keys = keysIn(keysNow, entry->id);
    if (m_onlyChanged->isChecked() && keys == defaultOf(entry->id)) {
        return false;
    }
    if (m_keySearch) {
        return !m_searchKeys ||
               (!keys.isEmpty() && keys == KeyboardShortcut::fromKeyCombination(*m_searchKeys));
    }
    return query.isEmpty() || nameHas(entry->menu + entry->label, query, m_searchStems) ||
           keysOfItemHave(item, keysNow, query, m_wholeKeyName);
}

bool ShortcutsPage::isFixedShown(const QTreeWidgetItem* item,
                                 const CommandRegistry::ShortcutMap& keysNow,
                                 const QString& query) const {
    const FixedKeyGroup* group = nullptr;
    const FixedKeys* fixed = fixedKeysOf(item, &group);
    if (fixed == nullptr || m_onlyChanged->isChecked()) {
        return false;
    }
    if (m_keySearch) {
        return !m_searchKeys || fixed->covers(*m_searchKeys);
    }
    return query.isEmpty() || nameHas(group->title + fixed->label, query, m_searchStems) ||
           keysOfItemHave(item, keysNow, query, m_wholeKeyName);
}

bool ShortcutsPage::keysOfItemHave(const QTreeWidgetItem* item,
                                   const CommandRegistry::ShortcutMap& keysNow,
                                   const QString& query, bool toNameEnd) const {
    if (const Entry* entry = entryOf(item)) {
        const KeyboardShortcut keys = keysIn(keysNow, entry->id);
        return !keys.isEmpty() && keysContain(keys.toKeyCombination(), query, toNameEnd);
    }
    const FixedKeys* fixed = fixedKeysOf(item, nullptr);
    if (fixed == nullptr) {
        return false;
    }
    return keysTextHas(fixed->anyKeyText, query, toNameEnd) ||
           keysTextHas(fixed->summary, query, toNameEnd) ||
           std::ranges::any_of(fixed->keys, [&](QKeyCombination keys) {
               return keysContain(keys, query, toNameEnd);
           });
}

QString ShortcutsPage::noMatchText() const {
    if (m_onlyChanged->isChecked()) {
        const bool searching = m_keySearch ? m_searchKeys.has_value()
                                           : !searchForm(m_search->text()).isEmpty();
        return searching ? tr("No changed shortcut matches the search.")
                         : tr("You have not changed any shortcut.");
    }
    if (m_keySearch && m_searchKeys) {
        const QString keys = ShortcutRules::keysText(*m_searchKeys);
        const KeyCheck check = m_rules.check(*m_searchKeys, std::string());
        switch (check.result) {
        case KeyCheck::Result::Refused:
            return check.reason;
        case KeyCheck::Result::Warning:
            return tr("No command has %1.").arg(keys) + QStringLiteral(" ") + check.reason;
        case KeyCheck::Result::Allowed:
            break;
        }
        return tr("No command has %1: the shortcut is free.").arg(keys);
    }
    return tr("Nothing matches the search.");
}

QTreeWidgetItem* ShortcutsPage::firstShownItem() const {
    for (int top = 0; top < m_list->topLevelItemCount(); ++top) {
        const QTreeWidgetItem* group = m_list->topLevelItem(top);
        if (group->isHidden()) {
            continue;
        }
        for (int child = 0; child < group->childCount(); ++child) {
            if (!group->child(child)->isHidden()) {
                return group->child(child);
            }
        }
    }
    return nullptr;
}

// ============================================================================
// Search by keys
// ============================================================================

void ShortcutsPage::setKeySearch(bool on) {
    if (on == m_keySearch) {
        if (on && !m_search->isRecording()) {
            recordSearchKeys();
        }
        return;
    }
    m_keySearch = on;
    m_searchKeys.reset();
    {
        const QSignalBlocker blocker(m_byKeysButton);
        m_byKeysButton->setChecked(on);
    }
    if (on) {
        recordSearchKeys();
    } else {
        // The search by text starts again from an empty field
        if (m_search->isRecording()) {
            m_search->stopRecording();
        }
        const QSignalBlocker blocker(m_search);
        m_search->setReadOnly(false);
        m_search->setPlaceholderText(textSearchPrompt());
        m_search->clear();
    }
    applyFilter();
}

void ShortcutsPage::recordSearchKeys() {
    // The field as it is for the text, empty, so recording leaves it so when it ends
    {
        const QSignalBlocker blocker(m_search);
        m_search->setReadOnly(false);
        m_search->setPlaceholderText(textSearchPrompt());
        m_search->clear();
    }
    m_searchKeys.reset();
    m_search->startRecording(keySearchPrompt(), true);
    applyFilter();
}

QString ShortcutsPage::textSearchPrompt() const {
    // Keys the list has, as an example: those of Find and Replace (⌥⌘F on macOS), or else
    // those of Find, the same on every system
    const KeyboardShortcut example = defaultOf("edit.findReplace");
    return tr("Command name or keys, e.g. %1")
        .arg(example.isEmpty()
                 ? ShortcutRules::keysText(QKeyCombination(Qt::ControlModifier, Qt::Key_F))
                 : ShortcutRules::shortcutText(example));
}

QString ShortcutsPage::keySearchPrompt() {
    return tr("Press a shortcut... (Esc – normal search)");
}

}  // namespace kalahari::gui
