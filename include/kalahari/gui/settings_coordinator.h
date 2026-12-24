// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_coordinator.h
/// @brief Settings dialog coordination for MainWindow
///
/// OpenSpec #00038 - Phase 5: Extract Settings Management from MainWindow
/// This class manages settings dialog integration and settings application.

#ifndef KALAHARI_GUI_SETTINGS_COORDINATOR_H
#define KALAHARI_GUI_SETTINGS_COORDINATOR_H

#include <QObject>
#include <QStringList>

#include <functional>

class QMainWindow;
class QStatusBar;
class QWidget;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari {
namespace editor {
class SpellCheckService;
} // namespace editor
namespace gui {

class DashboardPanel;
class LogPanel;
class DockCoordinator;
class GrammarCoordinator;

/// @brief Coordinates settings dialog and application
///
/// Manages:
/// - Opening settings dialog
/// - Refreshing the panels the changed settings affect
/// - Emitting signals for diagnostic mode, log buffer, dashboard refresh
///
/// Example usage:
/// @code
/// auto coordinator = new SettingsCoordinator(this, dockCoordinator, statusBar(), this);
/// coordinator->openSettingsDialog();
/// @endcode
class SettingsCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param mainWindow Parent QMainWindow
    /// @param dockCoordinator Dock coordinator for panel access
    /// @param statusBar Status bar for feedback messages
    /// @param parent Parent QObject
    explicit SettingsCoordinator(const core::ProjectManager& book, CommandRegistry& commands,
                                 QMainWindow* mainWindow, DockCoordinator* dockCoordinator,
                                 QStatusBar* statusBar, QObject* parent = nullptr);

    /// @brief Destructor
    ~SettingsCoordinator() override;

    SettingsCoordinator(const SettingsCoordinator&) = delete;
    SettingsCoordinator& operator=(const SettingsCoordinator&) = delete;
    SettingsCoordinator(SettingsCoordinator&&) = delete;
    SettingsCoordinator& operator=(SettingsCoordinator&&) = delete;

    /// @brief Open the settings dialog
    /// @note Creates modal SettingsDialog, connects signals, handles OK/Cancel
    void openSettingsDialog();

    /// @brief Open the settings dialog at Keyboard Shortcuts (Help > Keyboard Shortcuts)
    void openKeyboardShortcuts();

    /// @brief Open the settings dialog at a page (SettingsDialog::openPage()): the gear on the
    ///        title bar of a panel, or of a dialog
    /// @param parent The window it opens over (the dialog of the gear); nullptr: the main
    ///        window
    void openSettingsPage(const QString& page, QWidget* parent = nullptr);

    /// @brief Set callback for checking diagnostic mode
    /// @param callback Function returning current diagnostic mode state
    void setDiagnosticModeGetter(std::function<bool()> callback);

    /// @brief The dictionary of the editors, whose own words the dialog edits
    void setSpellCheckService(editor::SpellCheckService* service);

    /// @brief The grammar of the editors, which the dialog prepares and whose server it checks
    void setGrammarCoordinator(GrammarCoordinator* grammar);

    /// @brief How the program closes before it restarts for another language: every window,
    /// asking once about the unsaved changes; false: it stays open. Without it, the window
    /// closes.
    void setProgramCloser(std::function<bool()> close) { m_closeProgram = std::move(close); }

    /// @brief The settings coordinators of every book window, in the order they were made
    static QList<SettingsCoordinator*> coordinators();

public slots:
    /// @brief React to settings applied by the dialog, refreshing only what changed, in every
    ///        book window (applyInWindow())
    /// @param changedKeys Keys of the settings written
    void onApplySettings(const QStringList& changedKeys);

    /// @brief Refresh in this window what the settings @p changedKeys affect: the panels and
    ///        the tabs (the editors follow the settings by themselves)
    void applyInWindow(const QStringList& changedKeys);

signals:
    /// @brief Emitted when diagnostic mode should be enabled
    void enableDiagnosticModeRequested();

    /// @brief Emitted when diagnostic mode should be disabled
    void disableDiagnosticModeRequested();

    /// @brief The settings were closed with Open Book Dictionary (Editor > Spelling): the
    ///        book's dictionary shows on its tab
    void bookDictionaryRequested();

private:
    /// @brief Refresh in this window the places of the panels and the tabs that the settings
    ///        @p changedKeys affect: the place of the Paragraph and Styles panel, the tabs of the
    ///        panels and those in the middle of the window
    void applyToLayout(const QStringList& changedKeys);

    QMainWindow* m_mainWindow;
    DockCoordinator* m_dockCoordinator;
    QStatusBar* m_statusBar;
    std::function<bool()> m_diagnosticModeGetter;
    std::function<bool()> m_closeProgram;  ///< setProgramCloser(); none: the window closes
    editor::SpellCheckService* m_spellCheckService = nullptr;  ///< Not owned
    GrammarCoordinator* m_grammarCoordinator = nullptr;        ///< Not owned
    bool m_languageChanged = false;  ///< UI language changed while the dialog was open

    /// @brief Offer to restart Kalahari so a new UI language takes effect
    void offerRestartForLanguage();

    /// @brief Show the settings dialog until it is closed
    /// @param page The page it opens at (SettingsDialog::openPage()); empty: the first one
    /// @param parent The window it opens over; nullptr: the main window
    void runSettingsDialog(const QString& page, QWidget* parent = nullptr);
    CommandRegistry& m_commands;  ///< The commands of its window
    const core::ProjectManager& m_book;  ///< The book of its window
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_SETTINGS_COORDINATOR_H
