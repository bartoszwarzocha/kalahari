// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_search_coordinator.h
/// @brief Edit > Find in Book...: the search in all the texts of the book in the Search panel,
///        and Replace All in Book with Undo

#ifndef KALAHARI_GUI_BOOK_SEARCH_COORDINATOR_H
#define KALAHARI_GUI_BOOK_SEARCH_COORDINATOR_H

#include "kalahari/editor/search_engine.h"
#include "kalahari/editor/shared_history.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/panels/search_panel.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <optional>
#include <vector>

class QStatusBar;
class QTabWidget;
class QWidget;

namespace kalahari::core {
class ProjectManager;
} // namespace kalahari::core

namespace kalahari::editor {
class BookEditor;
} // namespace kalahari::editor

namespace kalahari::gui {

class CommandRegistry;
class EditorPanel;

/// @brief A match as the Search panel shows it: the line around it
/// @param line The paragraph, or the line of a note's text, the match is in
/// @param offset Where the match starts in @p line
/// @param length Its length
/// @param note The note it is in ("footnote 2"); empty: in the text
/// @return The context: the text before the match cut at a word with "…", the text after it
///         cut with "…", on one line
SearchPanelHit shownSearchHit(const QString& line, int offset, int length,
                              const QString& note = QString());

/// @brief Find in Book and Replace All in Book
///
/// Edit > Find in Book... (Ctrl+Shift+F) shows the Search panel with what is selected in the
/// text with the keys (else what its find bar searches for, with its options), and the panel
/// searches all the texts of the book in reading order: the open ones as their editors have
/// them, unsaved changes too, the others as the book keeps them, their files read again only
/// when they change. The texts are searched a few at a time, so that the program never stops
/// answering, and the matches of a text open in an editor follow its changes a moment later.
///
/// A match chosen in the panel shows in its text (opened if it is not). Replace All in Book
/// asks first, with the number of matches and of texts; the open texts change in their
/// editors, each as one step of its undo history, the texts not open in their files (unless
/// they have changes not saved yet: then the book keeps the new text with them). Before the
/// change the book keeps each text as a version, as before Replace All of the find bar, if the
/// settings say so. The notice under the text says how many matches changed, with Undo: the
/// open texts undo their step, the others get their text back. The writer's Undo in a text it
/// changed, or in an open text not changed since, does the same (editor::SharedHistory), and
/// Redo then does the replacement again. A later change of a text it changed, or another book,
/// makes it final.
class BookSearchCoordinator : public QObject, public editor::SharedHistory {
    Q_OBJECT

public:
    /// @brief The text that has the keys (none: the keys are elsewhere)
    using TextWithKeys = std::function<editor::BookEditor*()>;

    /// @brief Opens a text of the book in its tab, as the Navigator opens it
    using ChapterOpener = std::function<void(const QString& elementId)>;

    /// @brief What the numbers of the notes of a text depend on outside it
    ///        (FootnoteCoordinator::contextFor())
    using NoteContexts = std::function<editor::FootnoteContext(const QString& elementId)>;

    /// @brief Shows the Search panel in front
    using PanelShower = std::function<void()>;

    /// @brief Says something under the text of a tab, with two buttons; without a tab under
    ///        any tab (DocumentCoordinator::showNotice())
    using NoticeShower = std::function<void(EditorPanel* editor, const QString& message,
                                            const DocumentCoordinator::NoticeAction& first,
                                            const DocumentCoordinator::NoticeAction& second)>;

    /// @brief Answers whether to replace @p matches matches in @p texts texts (the window asks)
    using Confirmer = std::function<bool(int matches, int texts)>;

    /// @brief The most matches the panel lists; all of them are counted and replaced
    static constexpr int MAX_LISTED_MATCHES = 5000;

    /// @brief How long the search goes on before the program answers again, in milliseconds
    static constexpr int SLICE_MS = 15;

    /// @brief How long after a change of an open text its matches follow it, in milliseconds
    static constexpr int REFRESH_DELAY_MS = 500;

    /// @brief The matches of a text
    struct TextMatches {
        QString elementId;                         ///< The text
        QString title;                             ///< Its title
        std::vector<editor::SearchMatch> matches;  ///< All its matches, in text order
        QList<SearchPanelHit> hits;  ///< As the panel lists them: of the first matches
    };

    /// @brief The parts of its window that it works with
    struct WindowParts {
        QTabWidget* centralTabs = nullptr;  ///< The tabs of the book window (DocumentWindows
                                            ///< gives all the texts)
        SearchPanel* panel = nullptr;       ///< The Search panel
        QStatusBar* statusBar = nullptr;    ///< Where short messages go (may be null)
        QWidget* window = nullptr;          ///< Over which the window asking opens
    };

    /// @brief What the coordinator asks of the book window about the texts of the book
    struct BookTexts {
        TextWithKeys withKeys;      ///< The text that has the keys
        ChapterOpener open;         ///< Opens a text of the book
        NoteContexts noteContexts;  ///< The numbering of the notes of a text in the book
    };

    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param parts The parts of its window
    /// @param showPanel Shows the panel in front
    /// @param texts What it asks of the book window about the texts of the book
    /// @param showNotice Says under the text how many matches changed, with Undo (none: the
    ///        status bar says it, without Undo)
    /// @param parent Parent object
    BookSearchCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                          const WindowParts& parts, PanelShower showPanel, BookTexts texts,
                          NoticeShower showNotice, QObject* parent = nullptr);
    BookSearchCoordinator(const BookSearchCoordinator&) = delete;
    BookSearchCoordinator& operator=(const BookSearchCoordinator&) = delete;
    BookSearchCoordinator(BookSearchCoordinator&&) = delete;
    BookSearchCoordinator& operator=(BookSearchCoordinator&&) = delete;

    /// @brief Give Edit > Find in Book... its action and its state
    void connectCommands();

    /// @brief Edit > Find in Book...: the panel in front with what to find, the keys in its
    ///        field, the search
    void findInBook();

    /// @brief Find in Book of a name: the panel in front with @p text as whole words in any
    ///        letters, the keys in its field, the search
    void findInBook(const QString& text);

    /// @brief Find in Book of card @p cardId: findInBook() with its name; when the book's
    ///        dictionary has the name, with the option of all forms on, which finds every form
    ///        of it and of its other names (core::cardForms()) while the panel searches for it
    void findCardInBook(const QString& cardId);

    /// @brief Search the book for what the panel says, from the first text
    void search();

    /// @brief Search again for what was searched for last (the texts of the book changed:
    ///        added, moved, removed); nothing without a search
    void searchAgain();

    /// @brief Whether texts are still to be searched
    [[nodiscard]] bool isSearching() const { return m_next < m_queue.size(); }

    /// @brief Search the texts left at once
    void finishSearch();

    /// @brief The texts with matches, in the order of the book (as the panel lists them)
    [[nodiscard]] const std::vector<TextMatches>& found() const { return m_found; }

    /// @brief Show a match in its text, opened if it is not
    ///
    /// A text changed since it was searched is searched again first, and the match with the
    /// same index shown (its last one when it has fewer now).
    /// @param text Its text: an index of found()
    /// @param match Its index there
    /// @param keys The keys to the text; false: they stay in the Search panel when they are there
    /// @return False when found() has no such match, or its text is gone or has no matches any
    ///         more
    bool goToMatch(int text, int match, bool keys);

    /// @brief Replace All in Book: every match of the search with what the panel says, after
    ///        the window asks
    /// @return How many matches were replaced; 0 when none or the writer said no; -1 when the
    ///         book cannot change or the search finds all forms
    int replaceAllInBook();

    /// @brief Why Replace All in Book cannot be done now (empty: it can)
    [[nodiscard]] QString whyNotReplace() const;

    /// @brief Whether the last Replace All in Book can still be undone
    [[nodiscard]] bool canUndo() const;

    /// @brief Undo the last Replace All in Book
    bool undo();

    /// @brief Whether the last Replace All in Book, undone, can be done again
    [[nodiscard]] bool canRedo() const;

    /// @brief Do the last Replace All in Book again, after undo()
    bool redo();

    /// @brief The writer's Undo in @p text undoes the last Replace All in Book: the text is one
    ///        it changed, or an open text not changed since
    [[nodiscard]] bool undoesFor(const editor::BookEditor& text) const override;

    /// @brief The writer's Redo in @p text does it again, as undoesFor()
    [[nodiscard]] bool redoesFor(const editor::BookEditor& text) const override;

    /// @brief undo(), for the writer's Undo in a text
    void undoFor(editor::BookEditor& text) override;

    /// @brief redo(), for the writer's Redo in a text
    void redoFor(editor::BookEditor& text) override;

    /// @brief Destructor: the texts' Undo and Redo do not ask it any more
    ~BookSearchCoordinator() override;

    /// @brief Replace the window that asks first (for the tests)
    void setConfirmer(Confirmer confirm) { m_confirm = std::move(confirm); }

    /// @brief The forms a text has for the option of all forms (editor::formsToFind())
    using FormsOf = std::function<QStringList(const QString& text)>;

    /// @brief Find the forms of @p formsOf with the option of all forms ("Odm"); none: the
    ///        text itself
    void setFormsOf(FormsOf formsOf) { m_formsOf = std::move(formsOf); }

signals:
    /// @brief The search went through all the texts (the panel shows what it found)
    void searchFinished();

    /// @brief Replace All in Book, or its Undo or Redo, changed the text of @p elementId, not
    ///        open: the book keeps it without saving it (ProjectManager::hasUnsavedText()), or
    ///        it is its file again
    void unsavedTextChanged(const QString& elementId);

private:
    /// @brief What is searched for
    struct Query {
        QString text;
        editor::SearchOptions options;
    };

    /// @brief Find in Book of a card: the name the panel searches for, and the card
    struct CardQuery {
        QString text;
        QString cardId;
    };

    /// @brief The paragraphs of a text as they were last read
    struct ReadText {
        QString signature;     ///< Of its kept text or file (savedTextIfChanged()); empty: none
        bool current = false;  ///< Of an open text: read since its last change
        std::vector<editor::SearchableParagraph> paragraphs;
    };

    /// @brief A text to search
    struct QueuedText {
        QString elementId;
        QString title;
    };

    /// @brief A text not open it changed, kept so that it can be undone
    struct SavedText {
        QString elementId;
        QString kml;  ///< Its text before
    };

    /// @brief The last Replace All in Book, to undo or to do again
    struct Step {
        /// The open texts it changed; one of them changed again or closed: the step is
        /// forgotten (forgetUndo()), so these are never left behind
        QList<editor::BookEditor*> editors;
        QList<SavedText> savedTexts;  ///< The texts not open it changed (their text to put back)
    };

    /// @brief Whether a step can still be undone or done again: every open text it changed
    ///        is still open, and no text it changed in its file is open now
    [[nodiscard]] bool canTake(const std::optional<Step>& step) const;

    /// @brief Whether the writer's Undo or Redo in @p text takes @p step
    [[nodiscard]] bool takes(const std::optional<Step>& step, const editor::BookEditor& text) const;

    /// @brief Undo or Redo of a step: its open texts undo or redo their own step, the others
    ///        get their text back; the step back is kept
    /// @param step A copy: the steps kept are forgotten first (forgetUndo())
    /// @param forward Redo; false: undo
    void take(Step step, bool forward);

    /// @brief The text of @p elementId, not open, is @p kml: kept by the book without saving
    ///        it, or forgotten when it is the text of its file (unsavedTextChanged())
    void keepText(const QString& elementId, const QString& kml);

    /// @brief File > Save All, from the bar after Replace All in Book
    void saveAll();

    /// @brief Follow the texts of a step: a change of one it changed makes it final, an open
    ///        text changed is not one whose Undo takes it any more
    void watchStep(const Step& step);

    /// @brief The open texts ask this coordinator for their Undo and Redo
    void shareHistory(const QList<editor::BookEditor*>& editors);

    /// @brief The open texts of the book: their elements and editors
    [[nodiscard]] QHash<QString, editor::BookEditor*> openEditors() const;

    /// @brief The search, the matches chosen and the keys of the panel
    void connectPanel();

    /// @brief The tab of an editor
    [[nodiscard]] EditorPanel* panelOf(const editor::BookEditor* editor) const;

    /// @brief The editor of a text in front of its window, the text opened when it is not;
    ///        nullptr when it cannot be opened
    editor::BookEditor* editorInFront(const QString& elementId);

    /// @brief Show a match of found() in the editor of its text; false when it has no such
    ///        match, or the editor does not find it (the text changed)
    bool showMatch(editor::BookEditor* editor, int text, int match) const;

    /// @brief Show a match of a text changed since it was searched: the text searched again,
    ///        the match of the same index (its last one when it has fewer now); false when
    ///        it has none
    bool showChangedMatch(editor::BookEditor* editor, const QString& elementId, int match);

    /// @brief The paragraphs of a text as they are now: of its editor, else as the book keeps it
    const std::vector<editor::SearchableParagraph>& paragraphsOf(const QString& elementId,
                                                                 editor::BookEditor* editor);

    /// @brief The matches of a text as it is now
    [[nodiscard]] TextMatches searchText(const QString& elementId, const QString& title,
                                         editor::BookEditor* editor);

    /// @brief The numbers of the notes of a text, from the notes before it: of its editor,
    ///        else as the book has them
    [[nodiscard]] editor::FootnoteContext footnoteContextOf(const QString& elementId,
                                                            editor::BookEditor* editor) const;

    /// @brief The names of the notes of a text with their numbers ("footnote 2"), by their ids
    [[nodiscard]] static QHash<QString, QString>
    noteNamesOf(const std::vector<editor::SearchableParagraph>& paragraphs,
                const editor::FootnoteContext& context);

    /// @brief The panel in front with name @p text as whole words in any letters, all its
    ///        forms too when @p allForms, the keys in its field, the search
    void findName(const QString& text, bool allForms);

    /// @brief The forms the option of all forms finds for @p text: those of the card of Find
    ///        in Book of a card while the panel searches for its name, else those of
    ///        setFormsOf()
    [[nodiscard]] QStringList formsToFind(const QString& text) const;

    /// @brief Search the next texts, for SLICE_MS
    void searchSlice();

    /// @brief The matches of the texts changed since they were searched, as they are now
    void refreshChanged();

    /// @brief The panel shows the texts found and says what was found
    void publish();

    /// @brief Follow the changes of an open text
    void follow(editor::BookEditor* editor, const QString& elementId);

    /// @brief A text open in an editor changed
    void onTextChanged(const QString& elementId);

    /// @brief The color of the search's hits for the panel
    void updateMarkColor();

    /// @brief Forget the last Replace All in Book (it cannot be undone nor done again any
    ///        more)
    void forgetUndo();

    /// @brief How many matches Replace All in Book changes, in how many texts
    struct Replaceable {
        int matches = 0;  ///< The matches it changes
        int texts = 0;    ///< The texts they are in
    };

    /// @brief What Replace All in Book changes: the matches of the texts found that are not
    ///        read-only (@p open: the open texts)
    [[nodiscard]] Replaceable replaceable(const QHash<QString, editor::BookEditor*>& open) const;

    /// @brief Ask whether to replace
    [[nodiscard]] bool confirm(int matches, int texts) const;

    /// @brief Replace the matches of @p query in the texts found with @p replacement: of the
    ///        open texts (@p open) in their editors, of the others as the book keeps them
    /// @param step Gets the texts changed
    /// @return The matches replaced
    int replaceInTexts(const QHash<QString, editor::BookEditor*>& open, const Query& query,
                       const QString& replacement, Step& step);

    /// @brief Say that @p changed matches were replaced: a bar with Undo and Save All under
    ///        the text in front, else the status bar
    void showReplaced(int changed);

    /// @brief Short message in the status bar
    void say(const QString& message) const;

    /// @brief Forget what was found and read: another book, or none
    void reset();

    /// @brief Another volume of a series became current: its matches, unless the search goes
    ///        through the whole series
    void onCurrentBookChanged();

    /// @brief The option Whole Series of the panel in a series only; the matches again when it
    ///        goes with the series
    void showSeries();

    /// @brief The texts to search, in reading order: of the current volume of a series, or of
    ///        all its volumes with the option Whole Series, each title with its volume then
    void queueTexts();

    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;   ///< The commands of its window
    QTabWidget* m_centralTabs = nullptr;
    SearchPanel* m_panel = nullptr;
    PanelShower m_showPanel;
    TextWithKeys m_textWithKeys;
    ChapterOpener m_openChapter;
    NoteContexts m_noteContexts;
    NoticeShower m_showNotice;
    QStatusBar* m_statusBar = nullptr;
    QWidget* m_window = nullptr;
    Confirmer m_confirm;
    FormsOf m_formsOf;  ///< The forms of the option of all forms
    std::optional<CardQuery> m_card;  ///< Find in Book of a card: its forms for its name

    editor::SearchEngine m_engine;            ///< Matches the query (without a document)
    std::optional<Query> m_query;             ///< What was searched for last; none: nothing
    QList<QueuedText> m_queue;                ///< The texts of the search
    qsizetype m_next = 0;                     ///< The next of them to search
    std::vector<TextMatches> m_found;         ///< The texts searched with matches
    QHash<QString, ReadText> m_read;          ///< The texts read, by element
    QSet<QString> m_changed;                  ///< The open texts changed since searched
    QTimer m_sliceTimer;                      ///< The next slice of the search
    QTimer m_refreshTimer;                    ///< refreshChanged() after a change
    QElapsedTimer m_published;                ///< Since the panel showed the matches
    QHash<const editor::BookEditor*, QMetaObject::Connection> m_followed;  ///< Their documents

    std::optional<Step> m_undo;  ///< To undo
    std::optional<Step> m_redo;  ///< Undone: to do again
    /// The open texts it did not change, not changed since: their Undo and Redo take it too
    QList<const editor::BookEditor*> m_untouched;
    QList<QMetaObject::Connection> m_undoWatch;
    QList<QPointer<editor::BookEditor>> m_sharing;  ///< Their Undo and Redo ask it
    bool m_taking = false;  ///< Undoing or redoing a step: the texts undo their own
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_BOOK_SEARCH_COORDINATOR_H
