// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file spelling_panel_coordinator.h
/// @brief The Spelling and Grammar panel: the issues of the text in front, what the writer
///        does with them, and when the panel shows

#ifndef KALAHARI_GUI_SPELLING_PANEL_COORDINATOR_H
#define KALAHARI_GUI_SPELLING_PANEL_COORDINATOR_H

#include <kalahari/gui/panels/spelling_issue_list.h>

#include <QObject>
#include <QString>

#include <array>
#include <atomic>
#include <optional>
#include <vector>

class QDockWidget;
class QTabWidget;
class QTimer;

namespace kalahari::core {
class ProjectManager;
struct KindWords;
}  // namespace kalahari::core
namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari::editor {
class BookEditor;
struct CursorPosition;
}  // namespace kalahari::editor

namespace kalahari::gui {

class GrammarCoordinator;
class SpellingCoordinator;
class SpellingPanel;

/// @brief Coordinates the Spelling and Grammar panel with the text in front
///
/// Lists in the panel the misspelled words and grammar issues of the text in front, and says
/// how far it is checked, or why it is not (SpellingCoordinator::problem(),
/// GrammarCoordinator::problem()). The issue selected in the panel is selected in the text, and
/// a click on an issue in the text selects its card. What the writer chooses in the panel goes
/// to the text and to the checking: a suggestion takes the issue's place (a step of the undo
/// history), and Ignore Word, Add to Book Dictionary, Add to Your Words and Ignore Rule do what
/// they do in the menu of the wave; then the issue after it is selected. Add Name... and Edit
/// Rule... ask for the windows of the book's dictionary (addNameAsked(), editRuleAsked()).
/// While the panel shows, the grammar of the whole text is checked (the setting
/// spellingPanel.grammarScope "whole").
///
/// Next Spelling or Grammar Issue (F7) shows the issue it finds in the panel (the setting
/// spellingPanel.nextIssue "panel"), and gives the panel the keys: a closed panel opens, and
/// one whose tab was under another one comes on top. The panel stays open until the writer
/// closes it; Esc in the panel gives the keys back to the text.
class SpellingPanelCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief The parts of its window that it works with
    struct WindowParts {
        SpellingPanel* panel = nullptr;     ///< The panel
        QDockWidget* dock = nullptr;        ///< The panel's dock
        QTabWidget* centralTabs = nullptr;  ///< The tabs of the documents
    };

    /// @brief Constructor: the coordinator shows the next issue for the spelling coordinator
    ///        (SpellingCoordinator::setNextIssueHandler())
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param parts The parts of its window
    /// @param spelling The spelling as you type
    /// @param grammar The grammar as you type (may be null)
    /// @param parent Parent object
    SpellingPanelCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                             const WindowParts& parts, SpellingCoordinator* spelling,
                             GrammarCoordinator* grammar, QObject* parent = nullptr);

    /// @brief Destructor: the spelling coordinator shows the next issue in its menu again
    ~SpellingPanelCoordinator() override;

    SpellingPanelCoordinator(const SpellingPanelCoordinator&) = delete;
    SpellingPanelCoordinator& operator=(const SpellingPanelCoordinator&) = delete;
    SpellingPanelCoordinator(SpellingPanelCoordinator&&) = delete;
    SpellingPanelCoordinator& operator=(SpellingPanelCoordinator&&) = delete;

    /// @brief Show an issue Next Spelling or Grammar Issue found in the panel, and give the
    ///        panel the keys (the handler of SpellingCoordinator)
    /// @param editor The document in front, whose issue it selected
    /// @param found Whether it found one
    void showNextIssue(editor::BookEditor* editor, bool found);

    /// @brief List the issues of the text in front again now
    void refresh();

    /// @brief The setting of where the button of a misspelled word's card adds it in a
    ///        chapter of the book: "book" (the book's dictionary; the writer's words on the
    ///        menu of the arrow beside it) or "user" (the other way)
    static constexpr const char* ADD_TO_KEY = "bookDictionary.panelAddsTo";

signals:
    /// @brief Add Name... of a misspelled word was chosen in the panel
    void addNameAsked(const QString& word);

    /// @brief Edit Rule... of a place breaking a spelling rule of the book was clicked in the
    ///        panel
    void editRuleAsked(const QString& ruleId);

private slots:
    /// @brief The settings of the panel or of the checking changed (called by name, queued)
    void onSettingsChanged();

private:
    // The text in front
    [[nodiscard]] editor::BookEditor* currentEditor() const;
    void onCurrentTabChanged();
    void onCursorMoved(const editor::CursorPosition& position);
    void scheduleRefresh();

    /// @brief The writer's words changed (a word ignored or added to the dictionary): the text
    ///        is checked again, and the suggestions may be others
    void onWordsChanged();

    struct Checking;

    /// @brief The names of what the panel lists: the kind of the text in front, a file, the
    ///        main texts of the book
    /// @return The kind of the text in front; none without one
    [[nodiscard]] std::optional<core::KindWords> showKindNames() const;

    /// @brief Which kinds the panel lists in @p checking, and where a misspelled word is added
    void showKindsChecked(const editor::BookEditor& editor, Checking& checking) const;

    /// @brief The issues of @p editor in the panel, and how far it is checked in @p checking
    void showIssues(editor::BookEditor& editor, Checking& checking);

    /// @brief The row under the counts: what is in the way, else how far the text of @p kind is
    ///        checked
    void showStatus(const Checking& checking, const core::KindWords& kind) const;

    /// @brief How far the text of @p kind is checked, in words
    static QString progressText(const Checking& checking, const core::KindWords& kind);

    /// @brief The issues of an editor as the panel lists them
    /// @param spelling Whether the misspelled words are listed
    /// @param grammar Whether the grammar issues are listed
    std::vector<SpellingPanelIssue> issuesOf(editor::BookEditor& editor, bool spelling,
                                             bool grammar) const;

    /// @brief Whether a kind is checked through, kept while at most a paragraph or two is
    ///        checked again (as when typing), so the row under the counts does not flicker
    bool isDone(editor::TextIssueKind kind, int checked, int paragraphs);

    /// @brief The place of the editor's cursor in its whole text
    [[nodiscard]] static int cursorPlace(const editor::BookEditor& editor);

    // What the writer does in the panel
    void selectInEditor(const SpellingPanelIssue& issue);
    void selectFrom(int position, int noteStart = -1);  // SpellingPanel::issueFrom()
    void onSuggestionChosen(const SpellingPanelIssue& issue, const QString& suggestion);
    void onIgnoreWord(const SpellingPanelIssue& issue, bool addToDictionary);
    void onAddToBookDictionary(const SpellingPanelIssue& issue);
    void onIgnoreRule(const SpellingPanelIssue& issue);
    void onMenuRequested(const SpellingPanelIssue& issue, const QPoint& globalPos);
    void onEditorFocusRequested();
    void turnOnChecking();

    // When the panel shows
    void showPanel();
    void onDockVisibilityChanged(bool visible);
    void updateWholeTextGrammar();
    void updateNextIssueKeys();
    void applySettings();

    SpellingPanel* m_panel;
    QDockWidget* m_dock;
    QTabWidget* m_centralTabs;
    SpellingCoordinator* m_spelling;
    GrammarCoordinator* m_grammar;
    // Plain pointers, cleared when their objects go: clang-tidy's analyzer reports a QPointer
    // assigned as a use of freed memory
    editor::BookEditor* m_editor{nullptr};  ///< The editor in front, whose issues are listed
    QTimer* m_refreshTimer{nullptr};
    bool m_shown = false;           ///< The panel can be seen (not closed, nor under a tab)
    bool m_stale = true;            ///< The list is old: refresh when the panel shows
    bool m_selecting = false;       ///< The panel's issue is being selected in the text
    bool m_wordsChanged = false;    ///< The writer's words changed: the text is checked again
    std::array<bool, 2> m_done{};   ///< The spelling, the grammar checked through (isDone())
    int m_settingsListener{0};
    std::atomic<bool> m_settingsPending{false};  ///< onSettingsChanged() is queued
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_SPELLING_PANEL_COORDINATOR_H
