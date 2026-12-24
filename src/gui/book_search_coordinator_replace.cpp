// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_search_coordinator_replace.cpp
/// @brief Replace All in Book: the matches replaced in all the texts of the book, open or not,
///        as one step that Undo takes back in all of them

#include "kalahari/gui/book_search_coordinator.h"

#include "kalahari/core/chapter_document.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/search_engine.h"
#include "kalahari/gui/book_texts.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/search_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/utils/access_keys.h"

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QLocale>
#include <QMetaObject>
#include <QString>

#include <algorithm>
#include <optional>
#include <utility>

namespace kalahari::gui {

QString BookSearchCoordinator::whyNotReplace() const {
    const auto& projects = m_book;
    if (!projects.isProjectOpen()) {
        //: Why Replace All in Book is greyed out. In Polish: Żadna książka nie jest otwarta
        return tr("No book is open");
    }
    if (projects.isReadOnly()) {
        return readOnlyReason();
    }
    if (!m_query || !m_engine.canSearch()) {
        //: In Polish: Najpierw wpisz, czego szukać
        return tr("Type what to find first");
    }
    if (m_query->options.allForms) {
        //: Why Replace All in Book is greyed out while the search finds all forms ("Odm")
        return tr("Replace All in Book is off while all forms are found: one replacement of "
                  "every form would break the declension");
    }
    if (!isSearching() && m_found.empty()) {
        //: In Polish: Nie ma czego zamienić
        return tr("Nothing was found to replace");
    }
    return {};
}

bool BookSearchCoordinator::confirm(int matches, int texts) const {
    if (m_confirm) {
        return m_confirm(matches, texts);
    }
    const QString replacement = m_panel != nullptr ? m_panel->replaceText() : QString();
    const QString found = m_query ? m_query->text : QString();
    //: In Polish: %n trafienie „%1” zmieni się na „%2”. / %n trafienia „%1” zmienią się na
    //: „%2”. / %n trafień „%1” zmieni się na „%2”.
    QString question = tr(R"(%n matches of "%1" will change to "%2".)", nullptr, matches)
                           .arg(found, replacement);
    if (replacement.isEmpty()) {
        //: With nothing to replace them with. In Polish: %n trafienie „%1” zostanie usunięte.
        //: / %n trafienia „%1” zostaną usunięte. / %n trafień „%1” zostanie usuniętych.
        question = tr(R"(%n matches of "%1" will be deleted.)", nullptr, matches).arg(found);
    }
    // The keys of Undo, as the program has them now; without keys its name
    QString undoKeys = QLocale().quoteString(withoutAccessKey(tr("&Undo")));
    if (const Command* undoCommand = m_commands.getCommand("edit.undo");
        undoCommand != nullptr && !undoCommand->shortcut.isEmpty()) {
        undoKeys = undoCommand->shortcut.toQKeySequence().toString(QKeySequence::NativeText);
    }
    //: %2: the keys of Undo. In Polish: Teksty z trafieniami: %1. %2 cofa zmianę we
    //: wszystkich naraz.
    question += QLatin1Char(' ') + tr("Texts with matches: %1. %2 undoes the change in all of "
                                      "them at once.")
                                       .arg(QString::number(texts), undoKeys);
    //: In Polish: Zamień wszystko w książce / &Zamień
    return dialogs::MessageDialog::confirm(m_window, tr("Replace All in Book"), question,
                                           tr("&Replace"), dialogs::MessageDialog::Kind::Question);
}

BookSearchCoordinator::Replaceable BookSearchCoordinator::replaceable(
    const QHash<QString, editor::BookEditor*>& open) const {
    Replaceable replaceable;
    for (const TextMatches& text : m_found) {
        if (const editor::BookEditor* editor = open.value(text.elementId, nullptr);
            editor != nullptr && editor->isReadOnly()) {
            continue;
        }
        replaceable.matches += static_cast<int>(text.matches.size());
        ++replaceable.texts;
    }
    return replaceable;
}

int BookSearchCoordinator::replaceAllInBook() {
    // Not every form at once (the option of all forms): that would break the declension
    if (!m_book.canChange() || !m_query || !m_engine.canSearch() || m_query->options.allForms) {
        say(whyNotReplace());
        return -1;
    }
    // Every text searched, as it is now
    finishSearch();
    m_refreshTimer.stop();
    refreshChanged();

    const Replaceable found = replaceable(openEditors());
    if (found.matches == 0) {
        say(tr("Nothing was found to replace"));
        return 0;
    }
    if (!confirm(found.matches, found.texts) || !m_query) {
        return 0;
    }
    // What the writer agreed to replace
    const Query query = *m_query;

    // The change, kept so that it can be undone; the texts as they are after the question
    forgetUndo();
    m_refreshTimer.stop();
    refreshChanged();
    const QHash<QString, editor::BookEditor*> open = openEditors();
    Step step;
    const int changed = replaceInTexts(
        open, query, m_panel != nullptr ? m_panel->replaceText() : QString(), step);
    m_undo = step;
    // The writer's Undo in a text it changed, or in an open text not changed since, undoes it
    // in all of them (user's test of 16.11)
    const QList<editor::BookEditor*> openTexts = open.values();
    for (const editor::BookEditor* editor : openTexts) {
        if (!editor->isReadOnly() && !step.editors.contains(editor)) {
            m_untouched.append(editor);
        }
    }
    shareHistory(openTexts);
    watchStep(step);
    showReplaced(changed);

    // The matches as they are now
    search();
    return changed;
}

int BookSearchCoordinator::replaceInTexts(const QHash<QString, editor::BookEditor*>& open,
                                          const Query& query, const QString& replacement,
                                          Step& step) {
    int changed = 0;
    for (const TextMatches& text : m_found) {
        if (editor::BookEditor* editor = open.value(text.elementId, nullptr)) {
            // An open text: one step of its undo history, saved with the rest of it (the book
            // keeps it as a version first, as before Replace All of the find bar)
            const int count = editor->replaceAllInText(query.text, replacement, query.options);
            if (count > 0) {
                step.editors.append(editor);
                changed += count;
            }
            continue;
        }
        // A text not open: the book keeps it changed, not saved, among the texts to save (the
        // writer saves them, test of 22.11); the book keeps the text before it as a version
        const QString kml = m_book.chapterText(text.elementId);
        int count = 0;
        const QString replaced =
            editor::replacedInKml(kml, query.text, replacement, query.options, &count);
        if (count == 0) {
            continue;
        }
        keepVersionBeforeReplaceAll(m_book, text.elementId, kml, query.text, replacement, count);
        keepText(text.elementId, replaced);
        step.savedTexts.append({.elementId = text.elementId, .kml = kml});
        changed += count;
    }
    return changed;
}

void BookSearchCoordinator::showReplaced(int changed) {
    // Nothing is saved: the changed texts have their "*" in the tabs and in the Navigator
    // until the writer saves them (test of 22.11)
    //: In Polish: Zamieniono %n trafienie w książce. / Zamieniono %n trafienia w książce. /
    //: Zamieniono %n trafień w książce.
    QString message = tr("%n matches replaced in the book.", nullptr, changed);
    //: After "%n matches replaced in the book." In Polish: Zmienione teksty nie są jeszcze
    //: zapisane – mają „*” w Nawigatorze.
    message += QLatin1Char(' ') +
               tr(R"(The changed texts are not saved yet – they have a "*" in the Navigator.)");
    if (!m_showNotice) {
        say(message);
        return;
    }
    // Under the text in front, else under any tab
    EditorPanel* front =
        m_centralTabs != nullptr
            ? qobject_cast<EditorPanel*>(DocumentWindows::of(*m_centralTabs).frontPage())
            : nullptr;
    //: In Polish: Cofn&ij / Cofnij zamianę w książce
    const DocumentCoordinator::NoticeAction undoButton{
        .text = tr("&Undo"),
        .toolTip = tr("Undo the replacement in the book"),
        .action = [this]() { undo(); }};
    //: The second button of the bar after Replace All in Book, as File > Save All. In
    //: Polish: &Zapisz wszystko / Zapisz wszystkie zmienione teksty i dane książki
    const DocumentCoordinator::NoticeAction saveAllButton{
        .text = tr("&Save All"),
        .toolTip = tr("Save all the changed texts and data of the book"),
        .action = [this]() { saveAll(); }};
    m_showNotice(front, message, undoButton, saveAllButton);
}

bool BookSearchCoordinator::canUndo() const {
    return canTake(m_undo);
}

bool BookSearchCoordinator::canRedo() const {
    return canTake(m_redo);
}

bool BookSearchCoordinator::canTake(const std::optional<Step>& step) const {
    if (!step || m_book.isReadOnly()) {
        return false;
    }
    // Every open text it changed is still open, and no text it changed in its file is open now
    const QHash<QString, editor::BookEditor*> open = openEditors();
    const QList<editor::BookEditor*> openNow = open.values();
    if (std::ranges::any_of(step->editors, [&openNow](editor::BookEditor* editor) {
            return !openNow.contains(editor);
        })) {
        return false;
    }
    return std::ranges::none_of(step->savedTexts, [&open](const SavedText& text) {
        return open.contains(text.elementId);
    });
}

bool BookSearchCoordinator::undo() {
    if (!m_undo || !canUndo()) {
        forgetUndo();
        //: In Polish: Tego nie da się już cofnąć: teksty zmieniły się od tamtej pory.
        say(tr("This can no longer be undone: the texts changed since."));
        return false;
    }
    take(*m_undo, false);
    //: In Polish: Teksty są takie jak przed zamianą.
    say(tr("The texts are as they were before the replacement."));
    if (m_query) {
        search();
    }
    return true;
}

bool BookSearchCoordinator::redo() {
    if (!m_redo || !canRedo()) {
        forgetUndo();
        //: In Polish: Tego nie da się już ponowić: teksty zmieniły się od tamtej pory.
        say(tr("This can no longer be redone: the texts changed since."));
        return false;
    }
    take(*m_redo, true);
    //: In Polish: Zamiana w książce została ponowiona.
    say(tr("The replacement in the book is done again."));
    if (m_query) {
        search();
    }
    return true;
}

void BookSearchCoordinator::take(Step step, bool forward) {
    const QList<const editor::BookEditor*> untouched = m_untouched;
    forgetUndo();

    // The open texts undo or redo their own step; the others get their text back, and the
    // text they have now is kept for the step back
    Step back;
    m_taking = true;
    for (editor::BookEditor* editor : step.editors) {
        if (forward) {
            editor->redo();
        } else {
            editor->undo();
        }
    }
    back.editors = std::move(step.editors);
    for (const SavedText& text : step.savedTexts) {
        back.savedTexts.append(
            {.elementId = text.elementId, .kml = m_book.chapterText(text.elementId)});
        keepText(text.elementId, text.kml);
    }
    m_taking = false;

    if (forward) {
        m_undo = back;
    } else {
        m_redo = back;
    }
    m_untouched = untouched;
    watchStep(back);
}

bool BookSearchCoordinator::takes(const std::optional<Step>& step,
                                  const editor::BookEditor& text) const {
    if (m_taking || !step) {
        return false;
    }
    const bool changed = std::ranges::any_of(
        step->editors, [&text](const editor::BookEditor* editor) { return editor == &text; });
    return (changed || m_untouched.contains(&text)) && canTake(step);
}

bool BookSearchCoordinator::undoesFor(const editor::BookEditor& text) const {
    return takes(m_undo, text);
}

bool BookSearchCoordinator::redoesFor(const editor::BookEditor& text) const {
    return takes(m_redo, text);
}

void BookSearchCoordinator::undoFor(editor::BookEditor& text) {
    Q_UNUSED(text)
    undo();
}

void BookSearchCoordinator::redoFor(editor::BookEditor& text) {
    Q_UNUSED(text)
    redo();
}

void BookSearchCoordinator::keepText(const QString& elementId, const QString& kml) {
    // The text of its file again: nothing to save; else kept, not saved, with its words
    if (kml == m_book.savedChapterText(elementId)) {
        m_book.saveWaitingPoints(elementId);  // the points ticked off of the saved text
        m_book.discardChapterContent(elementId);
    } else {
        m_book.setChapterContent(elementId, kml);
        m_book.setEditorWords(elementId, core::ChapterDocument::kmlWordTally(kml));
    }
    emit unsavedTextChanged(elementId);
}

void BookSearchCoordinator::saveAll() {
    if (const Command* command = m_commands.getCommand("file.saveAll");
        command != nullptr && command->canExecute()) {
        command->execute();
    }
}

void BookSearchCoordinator::watchStep(const Step& step) {
    // Changed again or closed, a text cannot go back to the text before
    for (editor::BookEditor* editor : step.editors) {
        m_undoWatch.append(connect(editor, &editor::BookEditor::contentChanged, this,
                                   &BookSearchCoordinator::forgetUndo));
        m_undoWatch.append(
            connect(editor, &QObject::destroyed, this, &BookSearchCoordinator::forgetUndo));
    }

    // An open text it did not change, changed since: its Undo is its own again
    for (const editor::BookEditor* editor : std::as_const(m_untouched)) {
        const auto leave = [this, editor]() { m_untouched.removeAll(editor); };
        m_undoWatch.append(connect(editor, &editor::BookEditor::contentChanged, this, leave));
        m_undoWatch.append(connect(editor, &QObject::destroyed, this, leave));
    }
}

void BookSearchCoordinator::shareHistory(const QList<editor::BookEditor*>& editors) {
    m_sharing.removeAll(nullptr);
    for (editor::BookEditor* editor : editors) {
        editor->setSharedHistory(this);
        if (!m_sharing.contains(editor)) {
            m_sharing.append(editor);
        }
    }
}

void BookSearchCoordinator::forgetUndo() {
    for (const QMetaObject::Connection& connection : std::as_const(m_undoWatch)) {
        disconnect(connection);
    }
    m_undoWatch.clear();
    m_undo.reset();
    m_redo.reset();
    m_untouched.clear();
}

}  // namespace kalahari::gui
