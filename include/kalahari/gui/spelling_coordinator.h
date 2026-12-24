// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_coordinator.h
/// @brief Spelling as you type: the dictionaries of the editors, their languages and the
///        commands

#ifndef KALAHARI_GUI_SPELLING_COORDINATOR_H
#define KALAHARI_GUI_SPELLING_COORDINATOR_H

#include <QObject>
#include <QString>

#include <functional>

class QStatusBar;
class QTabWidget;
class QTimer;

namespace kalahari::core {
class BookDictionary;
class ProjectManager;
}  // namespace kalahari::core
namespace kalahari::gui {
class CommandRegistry;
class EditorPanel;
}  // namespace kalahari::gui

namespace kalahari::editor {
class BookEditor;
class SpellCheckService;
} // namespace kalahari::editor

namespace kalahari::gui {

/// @brief Checks the spelling of the documents as they are written
///
/// Owns the dictionaries the editors check their text with and gives them to the editors of
/// the documents. The chapters of the book are checked in the language of the setting
/// editor.spellCheck.language; when the setting is empty, in the language of the book, and
/// without a book in the language of the program. A document outside the book, such as a
/// file opened from the disk, is checked in the language of the setting, else of the
/// program, as a new document is in Word and LibreOffice: with a dictionary of its own when
/// the book's language has another one, loaded when the first such document is open. A
/// language without a dictionary is not checked, and the status bar says so. The writer's
/// own words, the same in every language, are kept in the file user_dictionary.txt next to
/// the settings.
///
/// The chapters of the book are checked with the book's dictionary too
/// (core::ProjectManager::bookDictionary(), BookEditor::setBookDictionary()): its names and
/// words are right in them, and the places written otherwise than its spelling rules want
/// are marked, unless the setting MARK_RULES_KEY says not to. They are checked again when it
/// changes. Add to Book Dictionary and Remove Rule on the menu of a wave change it, in a book
/// that is not open read-only; Add Name... and Edit Rule... there ask for the windows of the
/// dictionary (addNameAsked(), editRuleAsked()).
///
/// Tools > Check Spelling as You Type (Shift+F7) turns the checking on and off: the
/// setting editor.spellCheck.enabled, also in the Settings dialog. Tools > Next Spelling or
/// Grammar Issue (F7) selects the next misspelled word or grammar issue of the document in
/// front and opens its context menu, so it is put right from the keyboard; with a handler of
/// the next issue (setNextIssueHandler()) and the setting spellingPanel.nextIssue "panel",
/// the handler shows it instead (the Spelling and Grammar panel).
class SpellingCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief Shows the next issue instead of its context menu
    /// @param editor The document in front, whose issue it is
    /// @param found Whether an issue was found (selected in @p editor); false also when the
    ///        spelling and the grammar are not checked
    using NextIssueHandler = std::function<void(editor::BookEditor* editor, bool found)>;

    /// @brief Constructor: the dictionary starts loading in the background
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param centralTabs The tabs of the documents, whose editors check with the dictionary
    /// @param statusBar Where short messages about the spelling are shown (may be null)
    /// @param parent Parent object
    SpellingCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                        QTabWidget* centralTabs, QStatusBar* statusBar, QObject* parent = nullptr);

    /// @brief Destructor: the commands have no callbacks any more
    ~SpellingCoordinator() override;

    SpellingCoordinator(const SpellingCoordinator&) = delete;
    SpellingCoordinator& operator=(const SpellingCoordinator&) = delete;
    SpellingCoordinator(SpellingCoordinator&&) = delete;
    SpellingCoordinator& operator=(SpellingCoordinator&&) = delete;

    /// @brief Give the commands Check Spelling as You Type (with its check mark) and Next
    ///        Spelling or Grammar Issue their callbacks
    /// @note Call after the commands are registered
    void connectCommands();

    /// @brief Select the next misspelled word or grammar issue of the document in front and
    ///        open its context menu (the command Next Spelling or Grammar Issue); the status
    ///        bar says when there is none
    ///
    /// When the grammar of the paragraphs further on is not known yet, the status bar says
    /// it is being checked and the issue is gone to once it is found.
    /// @return false when there is none (true also while the grammar is being checked)
    bool goToNextIssue();

    /// @brief Show the next issue with a handler instead of its context menu, while the
    ///        setting spellingPanel.nextIssue is "panel" (none: always the menu)
    void setNextIssueHandler(NextIssueHandler handler);

    /// @brief Why the spelling of an editor's document is not checked although it is on, as
    ///        the status bar says it: its language has no dictionary; empty otherwise
    QString problem(const editor::BookEditor* editor) const;

    /// @brief The dictionary of the chapters of the book, and of every document when their
    ///        languages have the same dictionary; it keeps the writer's own words
    [[nodiscard]] editor::SpellCheckService* service() const { return m_service; }

    /// @brief The language the chapters of the book open in @p book are checked in: the
    ///        setting, else the book's language, else the program's
    static QString wantedLanguage(const core::ProjectManager& book);

    /// @brief The language a document outside the book is checked in: the setting, else the
    ///        program's
    static QString defaultLanguage();

    /// @brief The file the writer's own words are kept in, next to the settings
    static QString userDictionaryFile();

    /// @brief The setting of whether the places written otherwise than the spelling rules of
    ///        the book's dictionary want are marked (true by default)
    static constexpr const char* MARK_RULES_KEY = "bookDictionary.markRules";

public slots:
    /// @brief Check with the dictionaries of the languages wanted now, or turn the checking
    ///        off as the setting says (after the settings or the book's language change)
    void updateDictionary();

    /// @brief Add a word to the book's dictionary: right in the chapters of the book
    /// @return false when it cannot be changed (the status bar says so)
    bool addToBookDictionary(const QString& word);

    /// @brief Remove a spelling rule from the book's dictionary
    /// @return false when it cannot be changed (the status bar says so)
    bool removeBookRule(const QString& ruleId);

signals:
    /// @brief What problem() says may have changed: a dictionary was loaded, or not found
    void problemChanged();

    /// @brief Add Name... was chosen on the context menu of a misspelled word of a chapter
    void addNameAsked(const QString& word);

    /// @brief Edit Rule... was chosen on the context menu of a place of a chapter breaking a
    ///        spelling rule of the book
    void editRuleAsked(const QString& ruleId);

private slots:
    /// @brief Give the editors of the documents their dictionaries, and load the one of the
    ///        documents outside the book when the first of them needs it (a slot: the
    ///        listener of the settings queues it by its name)
    void updateEditors();

private:
    /// @brief The book's dictionary changed: its chapters are checked again
    void onBookDictionaryChanged();

    /// @brief Give the editor of @p panel its dictionaries and the marks of the book's rules
    ///        (@p rulesMarked): whether it shows a chapter of the book
    bool updateEditor(EditorPanel& panel, bool rulesMarked);

    /// @brief Do what the context menu of an editor asks of the book's dictionary
    void connectEditor(editor::BookEditor* bookEditor) const;

    /// @brief The handler of the next issue (the Spelling and Grammar panel) shows it in
    ///        @p bookEditor (@p found: one was found), as the setting says: whether it did
    bool showInHandler(editor::BookEditor* bookEditor, bool found) const;

    /// @brief How the search for the next issue in @p bookEditor ended (@p found: an issue is
    ///        selected), for @p spelling and @p grammar checked: the handler shows it, else its
    ///        context menu; the status bar says when none was found
    void showSearchResult(editor::BookEditor* bookEditor, bool found, bool spelling,
                          bool grammar);

    /// @brief The message of no issue found, for @p spelling and @p grammar checked
    [[nodiscard]] static QString noIssuesText(bool spelling, bool grammar);

    /// @brief Change the book's dictionary; the status bar says when it cannot be changed
    bool changeBookDictionary(const std::function<void(core::BookDictionary&)>& change);

    /// @brief Check with a dictionary, or without one when its language has none: then the
    ///        status bar says so, once for the language
    /// @param service The dictionary of the editors
    /// @param language The language wanted
    /// @param dictionary Its dictionary (empty: none)
    /// @param missingLanguage The language without a dictionary the writer was told of
    void useDictionary(editor::SpellCheckService& service, const QString& language,
                       const QString& dictionary, QString& missingLanguage);

    /// @brief The editor of the document in front, or nullptr
    [[nodiscard]] editor::BookEditor* currentEditor() const;

    /// @brief Turn the checking on or off (the command)
    void toggle();

    /// @brief Show a short message in the status bar
    void showMessage(const QString& message, int timeout);

    QTabWidget* m_centralTabs;
    QStatusBar* m_statusBar;
    editor::SpellCheckService* m_service;       ///< The dictionary of the chapters
    editor::SpellCheckService* m_otherService;  ///< The one of the documents outside the book
    QTimer* m_editorsTimer;  ///< Gives the editors their dictionaries after a tab is added
    int m_settingsListener{0};

    /// The language of the documents outside the book when its dictionary is not the
    /// book's (empty: the book's dictionary checks them), and its dictionary (empty: none)
    QString m_otherLanguage;
    QString m_otherDictionary;

    /// The language of the chapters without a dictionary the writer was told of, and the
    /// same for the documents outside the book
    QString m_missingLanguage;
    QString m_otherMissingLanguage;

    NextIssueHandler m_nextIssueHandler;  ///< Shows the next issue instead of its menu
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_SPELLING_COORDINATOR_H
