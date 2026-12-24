// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file versions_coordinator.h
/// @brief The versions of the texts of the book: File > Save Version and File > Version
/// History, from the text in front, the Navigator and the Properties panel

#ifndef KALAHARI_GUI_VERSIONS_COORDINATOR_H
#define KALAHARI_GUI_VERSIONS_COORDINATOR_H

#include <kalahari/core/chapter_versions.h>

#include <QObject>
#include <QString>

#include <functional>

class QStatusBar;
class QTabWidget;
class QWidget;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core
namespace kalahari::gui {

class CommandRegistry;

class EditorPanel;

/// @brief Keeps the texts of the book as versions and brings them back
///
/// Save Version (Alt+Shift+S) keeps the text in front as it is in its editor, its changes not
/// saved yet too, as the writer's own version: after a small window with its description, or
/// at once when the setting editor.versions.askName says so; the status bar says it is kept.
/// Version History (Alt+Shift+H) shows the versions of the text in front
/// (dialogs::VersionHistoryDialog). Both work for the texts of the book with a file in its
/// folder; for any other document they are greyed out and say why (in their tooltips, and in
/// the status bar after their keys). In a book open read-only only the history works, to read
/// and compare.
///
/// What the history window chose is done in the text's editor, each as one step of its undo
/// history: a version restored takes the place of the text, after the text was kept as a
/// version (VersionOrigin::Restore), and the bar under the text says so, with Undo, until the
/// text changes; a fragment of a version is inserted at the cursor and selected, and the
/// status bar says so.
class VersionsCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief Opens a text of the book in a tab of its own, or brings its tab to the front
    using ChapterOpener = std::function<void(const QString& elementId)>;

    /// @brief Says something under the text of a tab, with a button
    /// (DocumentCoordinator::showNotice())
    using NoticeShower = std::function<void(EditorPanel* editor, const QString& message,
                                            const QString& actionText,
                                            const QString& actionToolTip,
                                            std::function<void()> action)>;

    /// @brief The parts of its window that it works with
    struct WindowParts {
        QTabWidget* centralTabs = nullptr;  ///< The tabs of the documents
        QStatusBar* statusBar = nullptr;    ///< Where short messages go (may be null)
        QWidget* window = nullptr;          ///< The window of the program, over which the
                                            ///< windows of the versions open
    };

    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param parts The parts of its window
    /// @param openChapter Opens a text of the book (none: only texts open in tabs)
    /// @param showNotice Says that a version was restored (none: nothing says it)
    /// @param parent Parent object
    VersionsCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                        const WindowParts& parts, ChapterOpener openChapter,
                        NoticeShower showNotice, QObject* parent = nullptr);

    /// @brief Destructor
    ~VersionsCoordinator() override;

    VersionsCoordinator(const VersionsCoordinator&) = delete;
    VersionsCoordinator& operator=(const VersionsCoordinator&) = delete;
    VersionsCoordinator(VersionsCoordinator&&) = delete;
    VersionsCoordinator& operator=(VersionsCoordinator&&) = delete;

    /// @brief Give Save Version and Version History their callbacks
    /// @note Call after the commands are registered
    void connectCommands();

    /// @brief Why Save Version cannot be used for the text in front; empty: it can
    [[nodiscard]] QString whyNotSave() const;

    /// @brief Why Version History cannot be used for the text in front; empty: it can
    [[nodiscard]] QString whyNotShowHistory() const;

    /// @brief Save Version: keep the text of element @p elementId as a version, as it is in
    /// its editor
    /// @param elementId The text; empty: the text in front. Its tab is brought to the front,
    ///        the text opened when it is not.
    /// @param parent Over which the window of its description opens (null: the window of the
    ///        program)
    /// @return Whether the version is kept
    bool saveVersion(const QString& elementId = QString(), QWidget* parent = nullptr);

    /// @brief Version History: the window of the versions of element @p elementId, and what
    /// the writer chose in it done
    /// @param elementId The text; empty: the text in front. Its tab is brought to the front,
    ///        the text opened when it is not: a version restored goes into its editor, where
    ///        Ctrl+Z undoes it.
    /// @return Whether the window was shown
    bool showHistory(const QString& elementId = QString());

    /// @brief Bring version @p version of the text of @p editor back: the text as it is now
    /// is kept as a version first, then the version takes its place, as one step of its undo
    /// history
    /// @param kml The text of the version
    /// @return false in a book open read-only, and when the text as it is now cannot be kept
    ///         (it says why)
    bool restoreVersion(EditorPanel* editor, const core::ChapterVersion& version,
                        const QString& kml);

    /// @brief Insert @p fragment (KML) of version @p version at the cursor of @p editor, in
    /// place of its selection, as one step of its undo history; the fragment is selected then
    /// @return false in a book open read-only
    bool insertFragment(EditorPanel* editor, const core::ChapterVersion& version,
                        const QString& fragment);

private:
    /// @brief The tab in front, when it has an editor
    [[nodiscard]] EditorPanel* currentPanel() const;

    /// @brief The tab of element @p elementId, if it is open (empty: the tab in front)
    [[nodiscard]] EditorPanel* openPanel(const QString& elementId) const;

    /// @brief The tab of element @p elementId in front, the text opened when it is not
    /// (empty: the tab in front)
    EditorPanel* panelFor(const QString& elementId);

    /// @brief The element of the text of @p panel; empty: a document outside the book
    static QString elementIdOf(const EditorPanel* panel);

    /// @brief Why the versions of the text of @p panel cannot be kept (@p saving: also while
    /// the program keeps no new versions) or shown; empty: they can
    QString whyNot(const EditorPanel* panel, bool saving) const;

    /// @brief Save Version for the text of @p panel, the window of its description over
    /// @p parent
    bool saveVersionOf(EditorPanel* panel, QWidget* parent);

    /// @brief Show @p message in the status bar for a while
    void say(const QString& message) const;

private slots:
    /// @brief Enable the commands for the tab in front
    void updateCommandStates() const;

private:
    QTabWidget* m_centralTabs;
    ChapterOpener m_openChapter;
    NoticeShower m_showNotice;
    QStatusBar* m_statusBar;
    QWidget* m_window;
    int m_settingsListener = 0;  ///< Greys Save Version out when versions are turned off
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_VERSIONS_COORDINATOR_H
