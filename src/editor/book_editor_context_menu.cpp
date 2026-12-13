// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_editor_context_menu.cpp
/// @brief BookEditor: the context menu of the text - its parts (a word's, a link's, an
///        annotation's, a list item's, a cell's, the editing commands) and their access keys

#include <kalahari/core/book_dictionary.h>
#include <kalahari/editor/annotation_cards.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/grammar_error.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_issue.h>
#include <kalahari/editor/text_link.h>
#include <kalahari/editor/text_lists.h>

#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QMenu>
#include <QScopedValueRollback>
#include <QSet>
#include <QTimer>

#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

namespace kalahari::editor {

namespace {

/// The longest text Create Card on the context menu takes for the name of a new card
constexpr qsizetype MAX_CARD_NAME = 80;

/// @brief Watches a context menu for the keys of a command: they close the menu, and the
///        command is to run once the menu is gone (pressed())
class MenuCommandKeys : public QObject {
public:
    explicit MenuCommandKeys(const QAction* command) : m_command(command) {}

    [[nodiscard]] bool pressed() const { return m_pressed; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        const QEvent::Type type = event->type();
        if ((type == QEvent::ShortcutOverride || type == QEvent::KeyPress) &&
            isCommandKey(*static_cast<QKeyEvent*>(event))) {
            if (type == QEvent::KeyPress) {
                m_pressed = true;
                if (auto* menu = qobject_cast<QWidget*>(watched)) {
                    menu->close();
                }
            }
            event->accept();  // the menu takes the keys before any shortcut
            return true;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    [[nodiscard]] bool isCommandKey(const QKeyEvent& event) const {
        if (m_command == nullptr || !m_command->isEnabled()) {
            return false;
        }
        const QList<QKeySequence> shortcuts = m_command->shortcuts();
        return shortcuts.contains(QKeySequence(event.keyCombination()));
    }

    const QAction* m_command;
    bool m_pressed = false;
};

/// @brief The access key of a menu text in upper case: the character after a single '&'
///        ("&&" is an ampersand); a null QChar for a text without one
QChar accessKeyOf(const QString& text) {
    for (qsizetype i = 0; i + 1 < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('&')) {
            if (text.at(i + 1) != QLatin1Char('&')) {
                return text.at(i + 1).toUpper();
            }
            ++i;
        }
    }
    return {};
}

/// @brief A menu text that shows @p shown (its ampersands doubled), with the access key on
///        its character at @p place
QString withAccessKeyAt(const QString& shown, qsizetype place) {
    QString text;
    for (qsizetype i = 0; i < shown.size(); ++i) {
        if (i == place) {
            text += QLatin1Char('&');
        }
        text += shown.at(i);
        if (shown.at(i) == QLatin1Char('&')) {
            text += QLatin1Char('&');
        }
    }
    return text;
}

/// @brief The characters below this one are those of ASCII: keys every keyboard layout has
constexpr char16_t ASCII_END = 0x80;

/// @brief Whether character @p i of a text starts a word
bool startsWord(const QString& text, qsizetype i) {
    return i == 0 || !text.at(i - 1).isLetterOrNumber();
}

/// @brief The letters and digits of a menu text an item can have as its access key, in upper
///        case: ASCII ones, the first letters of the words first, each once
QList<QChar> keyLettersOf(const QString& shown) {
    QList<QChar> letters;
    for (const bool wordStarts : {true, false}) {
        for (qsizetype i = 0; i < shown.size(); ++i) {
            const QChar ch = shown.at(i);
            if (startsWord(shown, i) == wordStarts && ch.unicode() < ASCII_END &&
                ch.isLetterOrNumber() && !letters.contains(ch.toUpper())) {
                letters.append(ch.toUpper());
            }
        }
    }
    return letters;
}

/// @brief Where access key @p key goes in a menu text: on its letter, the first of a word
///        first (-1: nowhere)
qsizetype keyPlaceOf(const QString& shown, QChar key) {
    for (const bool wordStarts : {true, false}) {
        for (qsizetype at = 0; at < shown.size(); ++at) {
            if (startsWord(shown, at) == wordStarts && shown.at(at).toUpper() == key) {
                return at;
            }
        }
    }
    return -1;
}

/// @brief An item of a context menu that can get another access key
struct MenuKeyItem {
    QAction* action = nullptr;
    QString shown;       ///< Its text as the menu shows it, without the keys after a tab
    QString keys;        ///< The keys after a tab, with the tab
    QList<QChar> keyed;  ///< The letters and digits of the text it can have as its key
    QChar key;           ///< Its key, in upper case
};

/// @brief The item of a menu command with access key @p key: the text it shows, the keys
///        after a tab, the letters it can have as its key
MenuKeyItem keyItemOf(QAction* action, QChar key) {
    MenuKeyItem item;
    item.action = action;
    item.key = key;
    const QString text = action->text();
    const qsizetype tab = text.indexOf(QLatin1Char('\t'));
    const QString label = tab < 0 ? text : text.left(tab);
    item.keys = tab < 0 ? QString() : text.mid(tab);
    for (qsizetype i = 0; i < label.size(); ++i) {
        if (label.at(i) == QLatin1Char('&') && i + 1 < label.size()) {
            ++i;  // "&x" is the mark of x, "&&" an ampersand
        }
        item.shown += label.at(i);
    }
    item.keyed = keyLettersOf(item.shown);
    return item;
}

/// @brief The keys of the items of a context menu: each its own when it can
class MenuKeys {
public:
    /// @param fixed The keys that stay, of the commands of the window
    /// @param items The items of the menu's own, with their keys
    MenuKeys(QSet<QChar> fixed, QList<MenuKeyItem> items)
        : m_fixed(std::move(fixed)), m_items(std::move(items)) {}

    /// @brief The items, with their keys
    [[nodiscard]] const QList<MenuKeyItem>& items() const { return m_items; }

    /// @brief Each item keeps its key unless a command or an item above has it; then it takes
    ///        another letter of its text (the first of a word first), and when none is free, an
    ///        item that has one takes another of its own. An item without any keeps its key
    void assign() {
        QList<int> moving;
        for (int i = 0; i < m_items.size(); ++i) {
            const QChar key = m_items.at(i).key;
            if (m_fixed.contains(key) || m_holders.contains(key)) {
                moving.append(i);
            } else {
                m_holders.insert(key, i);
            }
        }
        for (const int i : std::as_const(moving)) {
            place(i);
        }
    }

private:
    /// @brief An item on the way of a search for a free key (place()): the next of its
    ///        letters to ask for, and the one it waits to have
    struct Step {
        int index = 0;      ///< The item
        qsizetype next = 0;  ///< Its letter to ask for next
        QChar letter;       ///< The letter whose holder is to move
    };

    /// @brief Give item @p index a key no other item has, moving the items that have the
    ///        letters it can have to others of theirs, each letter asked for once
    ///
    /// Each item on the way takes a free letter of its own when it has one; else the holder
    /// of one of its letters goes on the way, to move to another letter. When one moves,
    /// each item before it takes the letter the next one left.
    void place(int index) {
        QSet<QChar> tried;
        std::vector<Step> way{{.index = index, .next = 0, .letter = QChar()}};
        while (!way.empty()) {
            if (way.back().next == 0) {
                if (const QChar free = freeLetterOf(way.back().index); !free.isNull()) {
                    take(way.back().index, free);
                    way.pop_back();
                    for (const Step& step : std::views::reverse(way)) {
                        take(step.index, step.letter);
                    }
                    return;
                }
            }
            if (const int holder = nextHolder(way.back(), tried); holder >= 0) {
                way.push_back({.index = holder, .next = 0, .letter = QChar()});
            } else {
                way.pop_back();  // it cannot move: the item before it asks for its next letter
            }
        }
    }

    /// @brief A letter of item @p index no command and no item has (null: none)
    [[nodiscard]] QChar freeLetterOf(int index) const {
        for (const QChar letter : m_items.at(index).keyed) {
            if (!m_fixed.contains(letter) && !m_holders.contains(letter)) {
                return letter;
            }
        }
        return {};
    }

    /// @brief The holder of the next letter of an item on the way not asked for yet
    ///        (@p tried), which the item waits to have (-1: none left)
    [[nodiscard]] int nextHolder(Step& step, QSet<QChar>& tried) const {
        const QList<QChar>& letters = m_items.at(step.index).keyed;
        while (step.next < letters.size()) {
            const QChar letter = letters.at(step.next++);
            if (m_fixed.contains(letter) || tried.contains(letter)) {
                continue;
            }
            tried.insert(letter);
            const int holder = m_holders.value(letter, -1);
            if (holder != step.index && holder >= 0) {
                step.letter = letter;
                return holder;
            }
        }
        return -1;
    }

    /// @brief Item @p index has @p letter as its key from now on
    void take(int index, QChar letter) {
        MenuKeyItem& item = m_items[index];
        if (m_holders.value(item.key, -1) == index) {
            m_holders.remove(item.key);
        }
        item.key = letter;
        m_holders.insert(letter, index);
    }

    QSet<QChar> m_fixed;
    QList<MenuKeyItem> m_items;
    QHash<QChar, int> m_holders;  ///< The item with each key
};

/// @brief Give each item of a context menu put together from its parts (those of a word, of
///        a link, of an annotation, of a list item, the editing commands, the linked
///        materials) an access key no other item has, in English and in any translation
///
/// The commands of the window keep their keys: they are shared with its menus. The items of
/// the menu's own keep theirs where they can (MenuKeys::assign()). Each part has its own keys
/// unique; only parts shown together can share one.
void giveUniqueAccessKeys(QMenu& menu) {
    QSet<QChar> fixed;
    QList<MenuKeyItem> items;
    for (QAction* action : menu.actions()) {
        if (action->isSeparator()) {
            continue;
        }
        const QChar key = accessKeyOf(action->text());
        if (key.isNull()) {
            continue;  // a line that only tells something, or a word the menu gives a key
        }
        const QMenu* submenu = action->menu();
        const QObject* owner = submenu != nullptr ? submenu->parent() : action->parent();
        if (owner != &menu) {
            fixed.insert(key);
            continue;
        }
        items.append(keyItemOf(action, key));
    }

    QList<QChar> before;
    before.reserve(items.size());
    for (const MenuKeyItem& item : std::as_const(items)) {
        before.append(item.key);
    }
    MenuKeys keys(std::move(fixed), std::move(items));
    keys.assign();

    // The items with another key: on its letter, the first of a word first
    for (qsizetype i = 0; i < keys.items().size(); ++i) {
        const MenuKeyItem& item = keys.items().at(i);
        if (item.key != before.at(i)) {
            item.action->setText(withAccessKeyAt(item.shown, keyPlaceOf(item.shown, item.key)) +
                                 item.keys);
        }
    }
}

/// @brief Grey out an item of a context menu where it can do nothing, saying why in its
///        tooltip (test of 22.11: no explanation)
void allowIf(QAction* action, bool can, const QString& whyNot) {
    if (action->isEnabled() && !can) {
        action->setEnabled(false);
        action->setToolTip(whyNot);
        action->setStatusTip(whyNot);
    }
}

/// @brief Add a submenu of @p actions, but those null, to a context menu; none without any
void addSubmenuOf(QMenu& menu, const QString& title, const QList<QAction*>& actions) {
    if (actions.isEmpty()) {
        return;
    }
    QMenu* submenu = menu.addMenu(title);
    submenu->setToolTipsVisible(true);
    for (QAction* action : actions) {
        if (action != nullptr) {
            submenu->addAction(action);
        }
    }
}

/// @brief Add a command of the application to the context menu of the text under a name of
///        its own, which fits the menu: its icon, its keys only shown, its state and why it is
///        greyed out
void addCommandItem(QMenu& menu, QAction* command, const QString& text) {
    if (command == nullptr) {
        return;
    }
    QString shown = text;
    if (const QKeySequence keys = command->shortcut(); !keys.isEmpty()) {
        shown += QLatin1Char('\t') + keys.toString(QKeySequence::NativeText);
    }
    QAction* item = menu.addAction(command->icon(), shown, command, &QAction::trigger);
    item->setEnabled(command->isEnabled());
    item->setToolTip(command->toolTip());
    item->setStatusTip(command->statusTip());
}

}  // namespace

void BookEditor::setContextMenuActions(const QList<QAction*>& actions)
{
    m_contextMenuActions = actions;
}

void BookEditor::setCardKinds(const QList<CardKindChoice>& kinds)
{
    m_cardKinds = kinds;
}

bool BookEditor::addCreateCardMenu(QMenu& menu, const QString& text)
{
    const QString name = text.simplified();
    if (m_cardKinds.isEmpty() || isReadOnly() || name.isEmpty() || name.size() > MAX_CARD_NAME) {
        return false;
    }
    //: The submenu of the context menu of a word or a selection with the kinds of cards: a new
    //: card named after them. In Polish: &Utwórz kartę
    QMenu* cards = menu.addMenu(tr("C&reate Card"));
    cards->setToolTipsVisible(true);
    for (const CardKindChoice& kind : std::as_const(m_cardKinds)) {
        QAction* action = cards->addAction(kind.icon, kind.text);
        connect(action, &QAction::triggered, this,
                [this, name, id = kind.kind]() { emit createCardAsked(name, id); });
    }
    return true;
}

void BookEditor::setContextMenuCardActions(const ContextMenuCardActions& actions)
{
    m_contextMenuCardActions = actions;
}

void BookEditor::addCardMenus(QMenu& menu, const QString& word)
{
    // A misspelled word has Create Card with its words (addSpellingActions()), a selection in
    // one paragraph has it here; the commands of the cards of the paragraph follow it
    if (word.isEmpty()) {
        addCreateCardMenu(menu, searchTextFromSelection());
    }
    const ContextMenuCardActions& commands = m_contextMenuCardActions;
    if (commands.link != nullptr) {
        menu.addAction(commands.link);
    }
    if (commands.open != nullptr && commands.open->isEnabled()) {
        menu.addAction(commands.open);
    }
    if (!menu.isEmpty() && !menu.actions().constLast()->isSeparator()) {
        menu.addSeparator();
    }
}

void BookEditor::setContextMenuEditActions(const ContextMenuEditActions& actions)
{
    m_contextMenuEditActions = actions;
}

void BookEditor::setContextMenuTableActions(const ContextMenuTableActions& actions)
{
    m_contextMenuTableActions = actions;
}

void BookEditor::setContextMenuImageActions(const ContextMenuImageActions& actions)
{
    m_contextMenuImageActions = actions;
}

void BookEditor::setNextIssueAction(QAction* action)
{
    m_nextIssueAction = action;
}

bool BookEditor::showObjectMenuAt(const QPoint& pos, const QPoint& globalPos)
{
    // On an annotation's card: the menu of its annotation
    if (const std::optional<AnnotationCardHit> card = annotationCardAt(pos)) {
        showAnnotationCardMenu(card->id, globalPos);
        return true;
    }

    // On an image: it is selected first, the menu is its own
    if (const std::optional<int> image = imagePositionAt(QPointF(pos))) {
        const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);
        selectImage(*image);
        showContextMenu(m_cursorPosition, globalPos, false);
        return true;
    }

    // On a note's number or its text: the cursor goes after the number, the menu is the note's;
    // on a misspelled word or a grammar issue of its text, with what is offered for it
    const std::optional<NotePlace> note = noteAt(QPointF(pos));
    if (!note.has_value()) {
        return false;
    }
    std::optional<NoteRange> place = notePlaceAt(QPointF(pos));
    if (place && place->id != note->note.id) {
        place.reset();
    }
    const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);
    const CursorPosition after = calculateCursorPosition(note->position + 1);
    clearSelection();
    m_selectionAnchor = after;
    setCursorPosition(after);
    showContextMenu(m_cursorPosition, globalPos, false, std::nullopt, place);
    return true;
}

void BookEditor::contextMenuEvent(QContextMenuEvent* event)
{
    if (!m_textBuffer) {
        QWidget::contextMenuEvent(event);
        return;
    }

    // From the keyboard (the menu key, Shift+F10) the menu is for the cursor's place
    if (event->reason() == QContextMenuEvent::Keyboard) {
        showContextMenuAtCursor();
        return;
    }

    // An annotation's card, an image or a note under the mouse: its own menu
    if (event->reason() == QContextMenuEvent::Mouse &&
        showObjectMenuAt(event->pos(), event->globalPos())) {
        return;
    }

    const CursorPosition pos = positionFromPoint(event->pos());
    if (pos.paragraph < 0) {
        QWidget::contextMenuEvent(event);
        return;
    }
    showContextMenu(pos, event->globalPos(), event->reason() == QContextMenuEvent::Mouse);
}

void BookEditor::showContextMenuAtCursor()
{
    if (!m_textBuffer || m_cursorPosition.paragraph < 0) {
        return;
    }
    checkSpellingAtCursor();  // also the word just typed, without its wave yet

    // Under the cursor, so the word the menu is for stays in sight
    QPoint menuPos = mapToGlobal(rect().center());
    if (m_renderPipeline) {
        const QRectF caret = m_renderPipeline->cursorRect();
        if (!caret.isEmpty()) {
            menuPos = mapToGlobal(caret.bottomLeft().toPoint());
        }
    }
    // A note's number selected for a range of its text (an issue gone to): the menu is for
    // that range too
    showContextMenu(m_cursorPosition, menuPos, false, std::nullopt, m_noteSelection);
}

bool BookEditor::showIssueMenu(const TextIssue& issue, const QPoint& globalPos)
{
    if (!isIssueAt(issue)) {
        return false;
    }
    // Inside the issue: a word that ends where it starts is not taken for it
    if (issue.inNote()) {
        const std::optional<NotePlace> note = noteOf(issue.noteId);
        if (!note) {
            return false;
        }
        showContextMenu(calculateCursorPosition(note->position + 1), globalPos, false, issue.kind,
                        NoteRange{.id = issue.noteId,
                                  .start = issue.start + (issue.length / 2),
                                  .length = 0});
        return true;
    }
    showContextMenu({.paragraph = issue.paragraph, .offset = issue.start + (issue.length / 2)},
                    globalPos, false, issue.kind);
    return true;
}

QString BookEditor::addIssueItems(QMenu& menu, const CursorPosition& pos,
                                  std::optional<TextIssueKind> kind,
                                  const std::optional<NoteRange>& inNote)
{
    const std::optional<NoteRange> notePlace =
        inNote ? std::optional<NoteRange>(NoteRange{.id = inNote->id,
                                                    .start = inNote->start + (inNote->length / 2),
                                                    .length = 0})
               : std::nullopt;
    HighlightKind wave = HighlightKind::Spelling;
    QString word;
    int start = 0;
    int end = 0;
    if (kind != TextIssueKind::Grammar) {
        std::tie(word, start, end) = notePlace
                                         ? getMisspelledNoteWordAt(*notePlace, &wave)
                                         : getMisspelledWordAt(pos.paragraph, pos.offset, &wave);
    }
    // A place breaking a spelling rule of the book: the rule's form
    if (!word.isEmpty() && wave == HighlightKind::BookRule) {
        if (const std::optional<core::RuleDeviation> deviation = bookRuleDeviation(word)) {
            addBookRuleActions(menu, *deviation, menuReplacer(pos.paragraph, notePlace, start, end));
            return word;
        }
    }
    if (!word.isEmpty()) {
        addSpellingActions(menu, word, menuReplacer(pos.paragraph, notePlace, start, end));
        return word;
    }
    if (kind == TextIssueKind::Spelling || kind == TextIssueKind::BookRule) {
        return word;
    }
    const std::optional<GrammarError> grammarError =
        notePlace ? getNoteGrammarErrorAt(*notePlace)
                  : getGrammarErrorAt(pos.paragraph, pos.offset);
    if (grammarError.has_value()) {
        addGrammarActions(menu, *grammarError,
                          menuReplacer(pos.paragraph, notePlace, grammarError->startPos,
                                       grammarError->startPos + grammarError->length));
    }
    return word;
}

std::function<void(const QString&)> BookEditor::menuReplacer(
    int paragraph, const std::optional<NoteRange>& inNote, int start, int end)
{
    if (inNote.has_value()) {
        return [this, id = inNote->id, start, end](const QString& text) {
            replaceInNote({.id = id, .start = start, .length = end - start}, text);
        };
    }
    return [this, paragraph, start, end](const QString& text) {
        replaceWord(paragraph, start, end, text);
    };
}

void BookEditor::addObjectItems(QMenu& menu)
{
    // The note whose number is at the cursor: edit its text, make it the other kind, delete it
    // (as in the mockup approved on 12.10.2026)
    if (const std::optional<NotePlace> note = noteAtCursor()) {
        if (!menu.isEmpty()) {
            menu.addSeparator();
        }
        addNoteActions(menu, *note);
        menu.addSeparator();
    }

    // The field at the cursor: its window, or the text it shows in its place
    if (const std::optional<int> field = fieldAtCursor()) {
        if (!menu.isEmpty()) {
            menu.addSeparator();
        }
        addFieldActions(menu, *field);
        menu.addSeparator();
    }

    // The selected image: its properties, caption, file and size, as in Word
    if (const std::optional<int> image = selectedImage()) {
        if (!menu.isEmpty()) {
            menu.addSeparator();
        }
        addImageActions(menu, *image);
        menu.addSeparator();
    }
}

void BookEditor::addLinkItems(QMenu& menu)
{
    // A link: edit it (the window of Insert > Link, with its keys), open it, copy its address
    // or take it off the text, as in Word
    const LinkTarget link = linkTarget();
    if (!link.existing) {
        return;
    }
    if (!menu.isEmpty()) {
        menu.addSeparator();
    }
    const QString keys =
        m_contextMenuEditActions.link != nullptr
            ? m_contextMenuEditActions.link->shortcut().toString(QKeySequence::NativeText)
            : QString();
    // The keys only shown (after a tab), so they stay those of the command
    QString editText = tr("Edit &Hyperlink...");
    if (!keys.isEmpty()) {
        editText += QLatin1Char('\t') + keys;
    }
    disableWhileReadOnly(menu.addAction(editText, this, &BookEditor::linkDialogAsked));
    menu.addAction(tr("&Open Hyperlink"), this,
                   [this, address = link.address]() { emit linkOpenAsked(address); });
    menu.addAction(tr("Cop&y Hyperlink"), this, [address = link.address]() {
        if (QClipboard* clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(address);
        }
    });
    disableWhileReadOnly(menu.addAction(tr("Remove Hyperl&ink"), this,
                                        [this, link]() { removeLink(link); }));
    menu.addSeparator();
}

void BookEditor::addListItemItems(QMenu& menu)
{
    // A list item: its numbering and its level, as in Word
    const std::optional<ListItem> item = currentListItem();
    if (!item.has_value()) {
        return;
    }
    // (after the annotation's items, which end with a line)
    if (!menu.isEmpty() && !menu.actions().constLast()->isSeparator()) {
        menu.addSeparator();
    }
    // Greyed out where it can do nothing, saying why (test of 22.11: no explanation)
    if (!item->levelFormat().isBullet()) {
        const ListLevel& level = item->levelFormat();
        const QString first = listNumberText(level.start, level.format);
        //: %1 is the first number of the level of the list item: 1, a, i
        QAction* restart = menu.addAction(tr("&Restart at %1").arg(first), this,
                                          &BookEditor::restartNumbering);
        disableWhileReadOnly(restart);
        //: Why Restart at 1 of the context menu of a list item is greyed out: %1 the first
        //: number (1, a, i). In Polish: Ten element listy ma już numer %1
        allowIf(restart, !item->numbered || currentListNumber() != level.start,
                tr("The item already has the number %1").arg(first));
        QAction* goOn =
            menu.addAction(tr("Contin&ue Numbering"), this, &BookEditor::continueNumbering);
        disableWhileReadOnly(goOn);
        //: Why Continue Numbering of the context menu of a list item is greyed out. In
        //: Polish: Numerowanie listy powyżej kontynuuje tylko pierwszy element listy
        allowIf(goOn, canContinueNumbering(),
                tr("Only the first item of a list continues the numbering of a list above "
                   "it"));
        disableWhileReadOnly(menu.addAction(tr("Set Numbering &Value..."), this,
                                            &BookEditor::numberingValueAsked));
        menu.addSeparator();
    }
    QAction* deeper = menu.addAction(tr("Incr&ease Indent"), this, &BookEditor::increaseIndent);
    disableWhileReadOnly(deeper);
    //: Why Increase Indent of the context menu of a list item is greyed out. In Polish:
    //: Element jest już na najgłębszym poziomie listy
    allowIf(deeper, item->level < LIST_LEVELS - 1,
            tr("The item is at the deepest level of the list"));
    QAction* higher = menu.addAction(tr("Decrea&se Indent"), this, &BookEditor::decreaseIndent);
    disableWhileReadOnly(higher);
    //: Why Decrease Indent of the context menu of a list item is greyed out. In Polish:
    //: Element jest już na pierwszym poziomie listy
    allowIf(higher, item->level > 0, tr("The item is at the first level of the list"));
    disableWhileReadOnly(menu.addAction(tr("Bullets and Numberin&g..."), this,
                                        &BookEditor::bulletsAndNumberingAsked));
    menu.addSeparator();
}

void BookEditor::addTableItems(QMenu& menu)
{
    // A cell of a table: the commands of the Table menu, Insert, Delete and Select in
    // submenus of the menu's own (their keys those of the Table menu's submenus)
    const ContextMenuTableActions& table = m_contextMenuTableActions;
    if (!isInTable() || (table.insert.isEmpty() && table.commands.isEmpty())) {
        return;
    }
    if (!menu.isEmpty()) {
        menu.addSeparator();
    }
    //: The context menu of a cell, as the Table menu's submenus. In Polish: W&staw
    addSubmenuOf(menu, tr("Inse&rt"), table.insert);
    //: In Polish: &Usuń
    addSubmenuOf(menu, tr("D&elete"), table.remove);
    //: In Polish: Z&aznacz
    addSubmenuOf(menu, tr("&Select"), table.select);
    menu.addSeparator();
    for (QAction* action : table.commands) {
        if (action != nullptr) {
            menu.addAction(action);
        } else {
            menu.addSeparator();
        }
    }
    menu.addSeparator();
}

void BookEditor::addEditItems(QMenu& menu)
{
    // The editing items: the Edit menu's commands with their icons and keys, where the
    // application gives them; else the editor's own, those that change the text greyed out in
    // a read-only text
    const auto addEditItem = [this, &menu](QAction* command, const QString& text, auto edit,
                                           bool changes) {
        if (command != nullptr) {
            menu.addAction(command);
        } else if (changes) {
            disableWhileReadOnly(menu.addAction(text, this, edit));
        } else {
            menu.addAction(text, this, edit);
        }
    };
    const ContextMenuEditActions& commands = m_contextMenuEditActions;
    if (hasSelection()) {
        addEditItem(commands.cut, tr("Cu&t"), &BookEditor::cut, true);
    }
    // Also without a selection: the paragraph with the cursor (the settings)
    //: The item of the text's context menu under Cut. In Polish: Wytni&j do wycinków
    addCommandItem(menu, commands.cutToClippings, tr("Cut to C&lippings"));
    if (hasSelection()) {
        addEditItem(commands.copy, tr("&Copy"), &BookEditor::copy, false);
    }
    addEditItem(commands.paste, tr("&Paste"), &BookEditor::paste, true);
    // The forms of Edit > Paste Special..., those the clipboard has not greyed out (test of
    // 22.11)
    if (commands.pasteSpecial) {
        //: The submenu of the text's context menu under Paste. In Polish: Wklej &specjalnie
        QMenu* special = menu.addMenu(tr("Paste &Special"));
        commands.pasteSpecial(*special, *this);
        disableWhileReadOnly(special->menuAction());
    }
    //: The item of the text's context menu under Paste: Insert > Clipping from the Workshop.
    //: In Polish: Wstaw w&ycinek...
    addCommandItem(menu, commands.insertClipping, tr("&Insert Clipping..."));

    // Also without a selection, as in the program's text fields
    menu.addSeparator();
    addEditItem(commands.selectAll, tr("Select &All"), &BookEditor::selectAll, false);
}

void BookEditor::showContextMenu(const CursorPosition& pos, const QPoint& globalPos,
                                 bool fromMouse, std::optional<TextIssueKind> kind,
                                 const std::optional<NoteRange>& inNote)
{
    // Default context menu. Each item with its access key, unique in the menu with the
    // commands below and the items of spelling (test_menu_access_keys). A greyed-out item says
    // why in its tooltip (a read-only text), as in the program's menus
    QMenu menu(this);
    menu.setToolTipsVisible(true);

    // A misspelled word or a grammar issue: what to put in its place, on top of the usual
    // menu (the spelling first, where both are); in a note's text, put in the note. Found
    // where they are before the cursor moves.
    const QString word = addIssueItems(menu, pos, kind, inNote);

    // A right click outside the selection puts the cursor there, as a click does, so what
    // the menu does (pasting, adding an annotation) happens where the writer clicked
    if (fromMouse && !isInSelection(pos)) {
        const QScopedValueRollback<bool> pointerMove(m_pointerMovesCursor, true);
        clearSelection();
        m_selectionAnchor = pos;
        setCursorPosition(pos);
    }

    addCardMenus(menu, word);
    addObjectItems(menu);
    addLinkItems(menu);

    // The annotation whose fragment or place is there: what can be done with it
    if (const QString annotation = annotationAt(pos); !annotation.isEmpty()) {
        addAnnotationActions(menu, annotation, false);
        menu.addSeparator();
    }

    addListItemItems(menu);
    addTableItems(menu);
    addEditItems(menu);

    // The application's commands for the text (adding annotations)
    bool separated = false;
    for (QAction* action : std::as_const(m_contextMenuActions)) {
        if (action == nullptr) {
            continue;
        }
        if (!separated) {
            menu.addSeparator();
            separated = true;
        }
        menu.addAction(action);
    }

    // The materials and the cards linked with the paragraph and the clippings cut from it,
    // whose marks are beside it: from the keyboard too
    addParagraphMarkMenus(menu, pos.paragraph);

    // Color mode toggle
    menu.addSeparator();
    const QString colorModeText = (m_appearance.colorMode == EditorColorMode::Light)
        ? tr("Switch to Dar&k Mode")
        : tr("Switch to &Light Mode");
    menu.addAction(colorModeText, this, &BookEditor::toggleEditorColorMode);

    // The parts shown together (a word's, an annotation's, the linked materials) can have
    // the same keys: the items below take others
    giveUniqueAccessKeys(menu);

    // The keys going to the next issue (F7) close the menu and go on to it, without Esc
    // first: from the event loop, so the next issue's menu does not open inside this one
    MenuCommandKeys nextIssueKeys(m_nextIssueAction);
    menu.installEventFilter(&nextIssueKeys);
    menu.exec(globalPos);
    if (nextIssueKeys.pressed()) {
        QTimer::singleShot(0, m_nextIssueAction, &QAction::trigger);
    }
}

}  // namespace kalahari::editor
