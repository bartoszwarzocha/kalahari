// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_coordinator.cpp
/// @brief Settings dialog coordination implementation
///
/// OpenSpec #00038 - Phase 5: Extract Settings Management from MainWindow

#include "kalahari/gui/settings_coordinator.h"

#include "kalahari/core/card_data.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/panel_tabs.h"
#include "kalahari/gui/panels/dashboard_panel.h"
#include "kalahari/gui/panels/log_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/shortcut_settings.h"
#include "kalahari/gui/widgets/central_tabs.h"

#include <QApplication>
#include <QMainWindow>
#include <QStatusBar>
#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long the status bar tells that the settings were applied or discarded (ms)
constexpr int SETTINGS_MESSAGE_MS = 2000;

/// The settings coordinators of every book window, in the order they were made
QList<SettingsCoordinator*>& liveCoordinators() {
    static QList<SettingsCoordinator*> coordinators;
    return coordinators;
}

/// Whether one of @p changedKeys starts with @p prefix
bool anyStartsWith(const QStringList& changedKeys, const QString& prefix) {
    return std::ranges::any_of(changedKeys,
                               [&prefix](const QString& key) { return key.startsWith(prefix); });
}

}  // namespace

SettingsCoordinator::SettingsCoordinator(const core::ProjectManager& book,
                                         CommandRegistry& commands, QMainWindow* mainWindow,
                                         DockCoordinator* dockCoordinator, QStatusBar* statusBar,
                                         QObject* parent)
    : QObject(parent),
      m_mainWindow(mainWindow),
      m_dockCoordinator(dockCoordinator),
      m_statusBar(statusBar),
      m_diagnosticModeGetter([]() { return false; }),
      m_commands(commands),
      m_book(book) {
    auto& logger = core::Logger::getInstance();
    logger.debug("SettingsCoordinator: Created");
    liveCoordinators().append(this);
}

SettingsCoordinator::~SettingsCoordinator() {
    liveCoordinators().removeAll(this);
}

QList<SettingsCoordinator*> SettingsCoordinator::coordinators() {
    return liveCoordinators();
}

void SettingsCoordinator::setDiagnosticModeGetter(std::function<bool()> callback) {
    m_diagnosticModeGetter = std::move(callback);
}

void SettingsCoordinator::setSpellCheckService(editor::SpellCheckService* service) {
    m_spellCheckService = service;
}

void SettingsCoordinator::setGrammarCoordinator(GrammarCoordinator* grammar) {
    m_grammarCoordinator = grammar;
}

void SettingsCoordinator::openSettingsDialog() {
    core::Logger::getInstance().info("Action triggered: Settings");
    runSettingsDialog(QString());
}

void SettingsCoordinator::openKeyboardShortcuts() {
    core::Logger::getInstance().info("Action triggered: Keyboard Shortcuts");
    runSettingsDialog(QString::fromLatin1(SettingsDialog::SHORTCUTS_PAGE));
}

void SettingsCoordinator::openSettingsPage(const QString& page, QWidget* parent) {
    core::Logger::getInstance().info("Action triggered: Settings at the page {}",
                                     page.toStdString());
    runSettingsDialog(page, parent);
}

void SettingsCoordinator::runSettingsDialog(const QString& page, QWidget* parent) {
    auto& logger = core::Logger::getInstance();

    SettingsDialog dialog(m_book, m_commands, parent != nullptr ? parent : m_mainWindow,
                          m_diagnosticModeGetter(),
                          m_spellCheckService, m_grammarCoordinator);
    if (!page.isEmpty()) {
        dialog.openPage(page);
    }
    connect(&dialog, &SettingsDialog::settingsApplied,
            this, &SettingsCoordinator::onApplySettings);
    connect(&dialog, &SettingsDialog::diagnosticModeChanged, this, [this](bool enabled) {
        if (enabled) {
            emit enableDiagnosticModeRequested();
        } else {
            emit disableDiagnosticModeRequested();
        }
    });

    m_languageChanged = false;
    const int result = dialog.exec();

    if (result == QDialog::Accepted) {
        logger.info("Settings dialog: OK clicked");
        if (m_statusBar != nullptr) {
            m_statusBar->showMessage(QObject::tr("Settings applied"), SETTINGS_MESSAGE_MS);
        }
    } else {
        logger.info("Settings dialog: Cancel clicked (changes discarded)");
        if (m_statusBar != nullptr) {
            m_statusBar->showMessage(QObject::tr("Settings changes discarded"),
                                     SETTINGS_MESSAGE_MS);
        }
    }

    // Apply may have changed the language even if the dialog was then cancelled
    if (m_languageChanged) {
        offerRestartForLanguage();
    }
    if (dialog.isBookDictionaryAsked()) {
        emit bookDictionaryRequested();
    }
}

void SettingsCoordinator::offerRestartForLanguage() {
    const bool restart = dialogs::MessageDialog::confirm(
        m_mainWindow,
        QObject::tr("Language Changed"),
        QObject::tr("The new language will be used after restarting Kalahari.\n\nRestart now?"),
        QObject::tr("&Restart Now"));
    if (!restart) {
        return;
    }

    // main() starts a new instance once the event loop ends. Closing the windows asks
    // about unsaved changes as usual; if the user cancels there, nothing restarts.
    qApp->setProperty("kalahari.restartRequested", true);
    const bool closed = m_closeProgram ? m_closeProgram() : m_mainWindow->close();
    if (!closed) {
        qApp->setProperty("kalahari.restartRequested", false);
    }
}

void SettingsCoordinator::onApplySettings(const QStringList& changedKeys) {
    auto& logger = core::Logger::getInstance();
    logger.info("SettingsCoordinator: Reacting to {} applied settings", changedKeys.size());

    const auto changed = [&changedKeys](const QString& prefix) {
        return anyStartsWith(changedKeys, prefix);
    };

    if (changed(QStringLiteral("ui.language"))) {
        m_languageChanged = true;
    }

    // The keys of the commands, those of every window: the menus, the toolbars and the texts
    // that show them follow CommandRegistry::shortcutsChanged()
    if (changed(QString::fromLatin1(SHORTCUTS_SETTING))) {
        applyCustomShortcuts();
        logger.info("SettingsCoordinator: Keyboard shortcuts updated");
    }

    // The settings are those of every window: each one shows them at once
    for (SettingsCoordinator* coordinator : coordinators()) {
        coordinator->applyInWindow(changedKeys);
    }
}

void SettingsCoordinator::applyInWindow(const QStringList& changedKeys) {
    auto& logger = core::Logger::getInstance();
    const auto changed = [&changedKeys](const QString& prefix) {
        return anyStartsWith(changedKeys, prefix);
    };

    // Log panel: buffer size and colors (theme switch or per-theme log colors, not the editor
    // colors kept for each theme as well)
    LogPanel* logPanel = m_dockCoordinator->logPanel();
    if (logPanel != nullptr && changed(QStringLiteral("log.bufferSize"))) {
        const int bufferSize = core::SettingsManager::getInstance().get<int>("log.bufferSize");
        logPanel->setMaxBufferSize(static_cast<size_t>(bufferSize));
        logger.info("SettingsCoordinator: Log buffer size updated to {}", bufferSize);
    }
    const bool logColorChanged =
        std::any_of(changedKeys.cbegin(), changedKeys.cend(), [](const QString& key) {
            return key.startsWith(QStringLiteral("themes.")) &&
                   key.contains(QStringLiteral(".log."));
        });
    if (logPanel != nullptr && (changed(QStringLiteral("appearance.theme")) || logColorChanged)) {
        logPanel->applyThemeColors();
    }

    // Dashboard: only its own options (it follows theme changes by itself)
    DashboardPanel* dashboardPanel = m_dockCoordinator->dashboardPanel();
    if (dashboardPanel != nullptr && changed(QStringLiteral("dashboard."))) {
        dashboardPanel->onSettingsChanged();
    }

    // Navigator: the "+" button on the project's node follows the Add Element window, and the
    // cards show their colors or not
    NavigatorPanel* navigatorPanel = m_dockCoordinator->navigatorPanel();
    if (navigatorPanel != nullptr &&
        (changed(QString::fromLatin1(NavigatorPanel::ADD_WINDOW_SETTING)) ||
         changed(QString::fromLatin1(core::CardColors::NAVIGATOR_DOT_SETTING)))) {
        navigatorPanel->onSettingsChanged();
    }
    applyToLayout(changedKeys);

    // The editors follow the editor settings by themselves (EditorPanel)
}

void SettingsCoordinator::applyToLayout(const QStringList& changedKeys) {
    // The Paragraph and Styles panel moved to its other place: open there, in front, when it
    // was open
    if (anyStartsWith(changedKeys, QString::fromLatin1(DockCoordinator::PARAGRAPH_PLACE_KEY))) {
        m_dockCoordinator->placeParagraphPanel(true);
    }

    // The tabs of the panels: what they show, their rows, their side
    if (anyStartsWith(changedKeys, QStringLiteral("panels.tab")) &&
        m_dockCoordinator->panelTabs() != nullptr) {
        m_dockCoordinator->panelTabs()->applySettings();
    }

    // The tabs in the middle of the window: one row or more
    auto* centralTabs = qobject_cast<CentralTabs*>(m_dockCoordinator->centralTabs());
    if (anyStartsWith(changedKeys, QString::fromLatin1(CentralTabs::ROWS_KEY)) &&
        centralTabs != nullptr) {
        centralTabs->applySettings();
    }
}

} // namespace kalahari::gui
