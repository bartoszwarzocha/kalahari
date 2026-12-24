// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file find_replace_bar.h
/// @brief Inline find/replace bar widget (OpenSpec #00044 Task 9.6)
///
/// A compact horizontal bar for find/replace operations, similar to VS Code.
/// Features:
/// - Search input with match count display
/// - Toggle buttons for case, whole word, regex
/// - Navigation buttons (prev/next)
/// - Replace input with Replace/Replace All buttons
/// - Keyboard shortcuts for all operations

#ifndef KALAHARI_EDITOR_FIND_REPLACE_BAR_H
#define KALAHARI_EDITOR_FIND_REPLACE_BAR_H

#include <QKeyCombination>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>

class QAbstractButton;
class QHBoxLayout;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QShortcut;

namespace kalahari::editor {

class SearchEngine;
struct SearchMatch;

/// @brief Inline find/replace bar widget
///
/// A compact horizontal bar that provides find/replace functionality:
/// - Row 1: Search input, option toggles (Aa, W, .*), navigation (up/down), match count, close
/// - Row 2: Replace input, Replace/Replace All buttons (toggleable visibility)
///
/// Layout:
/// @code
/// +-----------------------------------------------------------------+
/// | [Find input...] [Aa] [W] [.*]  [^] [v]  3 of 42  [X]           |
/// | [Replace input...] [Replace] [Replace All]                      |
/// +-----------------------------------------------------------------+
/// @endcode
///
/// In a narrow text area (a small screen with the panels shown) the groups of buttons go on
/// in the next rows: the bar's height depends on its width (heightForWidth()), and the editor
/// gives it the rows it needs.
///
/// Keyboard shortcuts:
/// - Enter: Find Next
/// - Shift+Enter: Find Previous
/// - Escape: Close bar
/// - Alt+C: Toggle case sensitive
/// - Alt+W: Toggle whole word
/// - Alt+R: Toggle regex
/// - Alt+M: Toggle all forms ("Odm": every form of a name or a word; Replace All is off)
///
/// The options' keys work in the bar and in the text under it (optionKeys()).
class FindReplaceBar : public QWidget {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param parent Parent widget
    explicit FindReplaceBar(QWidget* parent = nullptr);

    /// @brief Destructor
    ~FindReplaceBar() override;

    FindReplaceBar(const FindReplaceBar&) = delete;
    FindReplaceBar& operator=(const FindReplaceBar&) = delete;
    FindReplaceBar(FindReplaceBar&&) = delete;
    FindReplaceBar& operator=(FindReplaceBar&&) = delete;

    /// @brief Set the search engine to use
    /// @param engine Pointer to SearchEngine (not owned)
    void setSearchEngine(editor::SearchEngine* engine);

    /// @brief The forms a text has for the option of all forms (formsToFind())
    using FormsOf = std::function<QStringList(const QString& text)>;

    /// @brief Find the forms of @p formsOf with the option of all forms; none: the text itself
    void setFormsOf(FormsOf formsOf);

    /// @brief Show find-only mode (hide replace section)
    void showFind();

    /// @brief Show find+replace mode (show replace section)
    void showFindReplace();

    /// @brief Set the search text
    /// @param text Text to search for
    void setSearchText(const QString& text);

    /// @brief Get the current search text
    /// @return Current search text
    [[nodiscard]] QString searchText() const;

    /// @brief Focus the search input field
    void focusSearchInput();

    /// @brief Check if replace mode is active
    /// @return true if replace section is visible
    [[nodiscard]] bool isReplaceMode() const;

    /// @brief The keys that turn the options on and off, in the bar and in the text under it:
    ///        Alt+C (match case), Alt+W (whole words), Alt+R (regular expression) and Alt+M
    ///        (all forms)
    ///
    /// On macOS Option+Cmd with the letter: there Option with a letter types a character
    /// (Option+C is "ć" on the Polish keyboard). While the bar shows, they come before the
    /// access keys of the menus with the same letters (Pomo&c and &Widok in Polish).
    [[nodiscard]] static QList<QKeyCombination> optionKeys();

signals:
    /// @brief Emitted when user navigates to a match
    /// @param match The match to navigate to
    void navigateToMatch(const editor::SearchMatch& match);

    /// @brief Emitted when the bar is closed
    void closed();

    /// @brief Emitted after Replace or Replace All changed the document
    ///
    /// Replacements edit the document directly; the owning editor reports them as
    /// content changes.
    /// @param count Number of occurrences replaced
    void textReplaced(int count);

    /// @brief Emitted when search text changes
    /// @param text The new search text
    void searchTextChanged(const QString& text);

    /// @brief Emitted when the keys go back to the text
    ///
    /// A button that turns off with the keys (Replace on the last match) would give them to
    /// the next element of the window, the font box of the toolbar.
    void textFocusRequested();

    /// @brief Emitted when the gear asks for the colors of the hits (Settings > Editor > Colors)
    void colorSettingsRequested();

protected:
    /// @brief Keep the keys typed in the bar away from the editor under it
    /// @param event Key event
    void keyPressEvent(QKeyEvent* event) override;

    /// @brief Enter in the fields: Find Next (Shift+Enter: Find Previous) or Replace; the
    ///        options' keys, while the bar shows (it filters the application's events then)
    bool eventFilter(QObject* watched, QEvent* event) override;

    /// @brief A line under the bar parts it from the text
    void paintEvent(QPaintEvent* event) override;
    /// @brief The options' keys start to work
    void showEvent(QShowEvent* event) override;

    /// @brief The options' keys stop working
    void hideEvent(QHideEvent* event) override;

private slots:
    /// @brief Handle search text changes
    /// @param text New search text
    void onSearchTextChanged(const QString& text);

    /// @brief Find next match
    void onFindNext();

    /// @brief Find previous match
    void onFindPrevious();

    /// @brief Replace current match
    void onReplaceCurrent();

    /// @brief Replace all matches
    void onReplaceAll();

    /// @brief Handle matches changed from search engine
    void onMatchesChanged();

    /// @brief Handle search options changes
    void onOptionsChanged();

    /// @brief Close the bar
    void onClose();

private:
    /// @brief Setup UI components
    void setupUi();

    /// @brief Create keyboard shortcuts
    void createShortcuts();

    /// @brief Create signal/slot connections
    void createConnections();

    /// @brief Update the match count label
    void updateMatchCountLabel();

    /// @brief Update button enabled states
    void updateButtonStates();

    /// @brief Apply search options from toggle buttons
    void applySearchOptions();

    /// @brief Search for the field's text again when the search engine has another one
    void searchAgain();

    /// @brief The option a key press turns on and off (optionKeys()), or none
    QToolButton* optionFor(const QKeyEvent* event) const;

    /// @brief Whether the options' keys work in a widget: the bar, a widget in it, or the
    ///        text under it (the editor the bar belongs to)
    bool takesOptionKeys(const QObject* watched) const;

    /// @brief The buttons Enter presses when they have the keys, as Space does: all but
    ///        the options, which are check boxes
    [[nodiscard]] QList<QAbstractButton*> enterButtons() const;

    /// @brief An option's key turns it on or off (its key press; the shortcut override
    ///        taken)
    /// @return Whether the key is an option's
    bool takeOptionKey(QKeyEvent* event);

    /// @brief Enter presses the button with the keys, as Space does
    /// @return Whether it did
    bool pressButtonWithEnter(QObject* watched, const QKeyEvent& event);

    /// @brief Enter in a field: the next match (Shift: the one before), in the field of the
    ///        replacement the match replaced
    /// @return Whether it was Enter in a field
    bool takeEnterInField(const QObject* watched, const QKeyEvent& event);

    // =========================================================================
    // UI Components - Row 1 (Find)
    // =========================================================================

    QLineEdit* m_searchInput = nullptr;       ///< Search text input
    QLabel* m_matchCountLabel = nullptr;      ///< Match count display ("3 of 42")

    QToolButton* m_caseSensitiveBtn = nullptr;  ///< Case sensitive toggle (Aa)
    QToolButton* m_wholeWordBtn = nullptr;      ///< Whole word toggle (W)
    QToolButton* m_regexBtn = nullptr;          ///< Regex toggle (.*)
    QToolButton* m_allFormsBtn = nullptr;       ///< All forms toggle (Odm)

    QToolButton* m_prevBtn = nullptr;         ///< Previous match button
    QToolButton* m_nextBtn = nullptr;         ///< Next match button
    QToolButton* m_settingsBtn = nullptr;     ///< The gear: the colors of the hits
    QToolButton* m_closeBtn = nullptr;        ///< Close bar button

    // =========================================================================
    // UI Components - Row 2 (Replace)
    // =========================================================================

    QWidget* m_replaceSection = nullptr;      ///< Container for replace widgets
    QLineEdit* m_replaceInput = nullptr;      ///< Replace text input
    QPushButton* m_replaceBtn = nullptr;      ///< Replace current button
    QPushButton* m_replaceAllBtn = nullptr;   ///< Replace all button

    // =========================================================================
    // External references (not owned)
    // =========================================================================

    editor::SearchEngine* m_searchEngine = nullptr;  ///< Search engine
    FormsOf m_formsOf;                               ///< The forms of all forms

    // =========================================================================
    // Keyboard shortcuts
    // =========================================================================

    QShortcut* m_escapeShortcut = nullptr;    ///< Escape to close
    QShortcut* m_findNextShortcut = nullptr;  ///< Enter to find next
    QShortcut* m_findPrevShortcut = nullptr;  ///< Shift+Enter to find previous
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_FIND_REPLACE_BAR_H
