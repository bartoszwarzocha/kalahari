// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_view.cpp
/// @brief The View menu of the book window: the view modes and the settings of every editor
///        it turns on and off, the zoom, the tabs it opens, Distraction-Free and the full
///        screen

#include "kalahari/gui/main_window.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/dashboard_panel.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/preview_panel.h"
#include "kalahari/gui/plot_board.h"
#include "kalahari/gui/plot_board_coordinator.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/distraction_free_layout.h"
#include "kalahari/gui/utils/setting_toggle.h"

#include <QActionGroup>
#include <QStatusBar>
#include <QTabBar>

#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// How long the status bar says what a command of the View menu did
constexpr int VIEW_MESSAGE_MS = 2000;

} // namespace

void MainWindow::setViewCallbacks(CommandCallbacks& callbacks) {
    // The view modes of the document in front
    callbacks.onViewModeContinuous = [this]() {
        setViewMode(editor::ViewMode::Continuous, tr("View mode: Continuous"));
    };
    callbacks.onViewModePage = [this]() {
        setViewMode(editor::ViewMode::Page, tr("View mode: Page Layout"));
    };
    callbacks.onDistractionFreeToggle = [this]() { onDistractionFreeToggle(); };

    // Settings of every editor, kept between sessions: every editor follows them, as it
    // follows its context menu and the Settings dialog; the view mode stays
    callbacks.onTypewriterToggle = [this]() {
        toggleEditorSetting("editor.typewriter.enabled", tr("Typewriter scrolling: on"),
                            tr("Typewriter scrolling: off"));
    };
    callbacks.onFocusToggle = [this]() {
        toggleEditorSetting("editor.focus.enabled", tr("Focus: on"), tr("Focus: off"));
    };
    callbacks.onDarkPaperToggle = [this]() {
        toggleEditorSetting("editor.darkMode", tr("Dark paper: on"), tr("Dark paper: off"));
    };
    callbacks.onTextFrameBorderToggle = [this]() {
        toggleEditorSetting("editor.textFrameBorder.show", tr("Text frame border: on"),
                            tr("Text frame border: off"));
    };
    callbacks.onAnnotationCardsToggle = [this]() {
        toggleEditorSetting("editor.annotationCards.show",
                            tr("Annotation cards under paragraphs: shown"),
                            tr("Annotation cards under paragraphs: hidden"));
    };
    callbacks.onFormattingMarksToggle = [this]() {
        toggleEditorSetting("editor.showFormattingMarks", tr("Formatting marks: shown"),
                            tr("Formatting marks: hidden"));
    };
    callbacks.onMarginNumbering = [this](const QString& mode) { onMarginNumbering(mode); };
    callbacks.onMarginNumberingSettings = settingsPageOpener(SettingsDialog::MARGIN_NUMBERING_PAGE);

    // Zoom commands act on the editor in front, or on the preview of a material: a picture
    // fits the window for the width of the page and the whole page, a PDF file as it says
    const auto onEditor = [this](void (editor::BookEditor::*action)(),
                                 void (PreviewPanel::*previewAction)()) {
        return [this, action, previewAction]() {
            if (PreviewPanel* preview = currentPreview()) {
                (preview->*previewAction)();
                return;
            }
            if (editor::BookEditor* text = textInFront()) {
                (text->*action)();
            }
        };
    };
    callbacks.onZoomIn = onEditor(&editor::BookEditor::zoomIn, &PreviewPanel::zoomIn);
    callbacks.onZoomOut = onEditor(&editor::BookEditor::zoomOut, &PreviewPanel::zoomOut);
    callbacks.onZoomReset = onEditor(&editor::BookEditor::zoomReset, &PreviewPanel::zoomReset);
    callbacks.onZoomPageWidth =
        onEditor(&editor::BookEditor::zoomToPageWidth, &PreviewPanel::zoomToPageWidth);
    callbacks.onZoomWholePage =
        onEditor(&editor::BookEditor::zoomToWholePage, &PreviewPanel::zoomToWholePage);

    // The plot board of the book with its cards, or with the outline, the keys in it
    callbacks.onPlotBoard = [this]() {
        if (m_plotBoardCoordinator != nullptr) {
            m_plotBoardCoordinator->openBoard(QString::fromLatin1(PlotBoard::VIEW_BOARD), true);
        }
    };
    callbacks.onOutline = [this]() {
        if (m_plotBoardCoordinator != nullptr) {
            m_plotBoardCoordinator->openBoard(QString::fromLatin1(PlotBoard::VIEW_OUTLINE), true);
        }
    };
    // The card For Publishers, the keys in it
    callbacks.onPublishing = [this]() {
        if (m_navigatorCoordinator != nullptr) {
            m_navigatorCoordinator->openPublishingCard(QString(), true);
        }
    };
    callbacks.onDashboard = [this]() { showDashboard(); };
    callbacks.onResetLayout = [this]() { resetLayout(); };
}

void MainWindow::bindViewCommands() {
    CommandRegistry& registry = commands();
    // OpenSpec #00040: Setup fullscreen command callbacks (post-registration modification)
    if (auto* fsCmd = registry.getCommand("view.fullScreen")) {
        fsCmd->execute = [this]() { toggleFullScreen(); };
        fsCmd->isChecked = [this]() { return isFullScreen(); };
    }

    // Distraction-Free is for writing in the document in front: without one (the Dashboard,
    // no tab) it cannot be turned on, and it goes off (see createDocks())
    if (auto* dfCmd = registry.getCommand("view.mode.distraction-free")) {
        dfCmd->isChecked = [this]() { return isDistractionFree(); };
        dfCmd->isEnabled = [this]() {
            // A text in a window of its own is written there, not in the book window
            const EditorPanel* front = getCurrentEditor();
            const bool detached =
                m_documentWindows != nullptr && m_documentWindows->isDetached(front);
            return isDistractionFree() || (front != nullptr && !detached);
        };
    }

    // The view modes not in the description of a card: a text field, without pages
    for (const char* id : {"view.mode.continuous", "view.mode.page"}) {
        if (Command* command = registry.getCommand(id)) {
            command->isEnabled = [this, enabled = command->isEnabled]() {
                const EditorPanel* editor = getCurrentEditor();
                return (!enabled || enabled()) && (editor == nullptr || !editor->hasFieldLook());
            };
        }
    }

    // The zoom works on the preview of a material too
    for (const char* id : {"view.zoomIn", "view.zoomOut", "view.resetZoom", "view.zoomPageWidth",
                           "view.zoomWholePage"}) {
        if (Command* command = registry.getCommand(id)) {
            command->isEnabled = [this]() {
                return hasDocumentInFront() || currentPreview() != nullptr;
            };
        }
    }

    bindEditorSettingCommands();
}

void MainWindow::bindEditorSettingCommands() {
    CommandRegistry& registry = commands();
    // The paper, the text frame border, Typewriter Scrolling and Focus are settings of every
    // editor: their toggles show them also before an editor opens, and follow the editor's
    // context menu and the Settings dialog
    utils::followSetting(registry.getAction(std::string("view.darkPaper")), "editor.darkMode");
    utils::followSetting(registry.getAction(std::string("view.textFrameBorder")),
                         "editor.textFrameBorder.show");
    utils::followSetting(registry.getAction(std::string("view.annotationCards")),
                         "editor.annotationCards.show");
    utils::followSetting(registry.getAction(std::string("view.typewriter")),
                         "editor.typewriter.enabled");
    utils::followSetting(registry.getAction(std::string("view.focus")), "editor.focus.enabled");
    utils::followSetting(registry.getAction(std::string("view.showFormattingMarks")),
                         "editor.showFormattingMarks");

    // So are the numbers on the margin: one choice of three, as in the Settings dialog
    auto* numbering = new QActionGroup(this);
    numbering->setExclusive(true);
    for (const auto& [id, mode] :
         {std::pair{"view.marginNumbers.none", editor::MARGIN_NUMBERING_NONE},
          std::pair{"view.marginNumbers.lines", editor::MARGIN_NUMBERING_LINES},
          std::pair{"view.marginNumbers.paragraphs", editor::MARGIN_NUMBERING_PARAGRAPHS}}) {
        QAction* action = registry.getAction(std::string(id));
        utils::followChoice(action, "editor.marginNumbers.mode", mode);
        if (action != nullptr) {
            numbering->addAction(action);
        }
    }
}

void MainWindow::setViewMode(editor::ViewMode mode, const QString& done) {
    // The description of a card is a text field, without pages
    EditorPanel* editor = getCurrentEditor();
    if (editor != nullptr && editor->getBookEditor() != nullptr && !editor->hasFieldLook()) {
        editor->getBookEditor()->setViewMode(mode);
        statusBar()->showMessage(done, VIEW_MESSAGE_MS);
    }
    // Choosing the mode in use unchecks its action, but the mode stays: check again
    updateEditorActionStates();
}

void MainWindow::toggleEditorSetting(const char* key, const QString& on, const QString& off) {
    auto& settings = core::SettingsManager::getInstance();
    const bool enabled = !settings.get<bool>(key);
    settings.set<bool>(key, enabled);
    core::Logger::getInstance().info("Action triggered: {} {}", key, enabled ? "on" : "off");
    statusBar()->showMessage(enabled ? on : off, VIEW_MESSAGE_MS);
}

void MainWindow::onMarginNumbering(const QString& mode) {
    // A setting of all editors, kept between sessions, as in the Settings dialog: every
    // editor follows it. The numbering on chosen again (its toolbar button) turns it off.
    const std::string chosen = utils::chooseSetting("editor.marginNumbers.mode",
                                                    mode.toStdString(),
                                                    editor::MARGIN_NUMBERING_NONE);
    core::Logger::getInstance().info("Action triggered: Margin Numbering {}", chosen);

    QString message = tr("Margin numbering: off");
    switch (editor::marginNumberingFromName(QString::fromStdString(chosen))) {
        case editor::MarginNumbering::Lines:
            message = tr("Margin numbering: lines");
            break;
        case editor::MarginNumbering::Paragraphs:
            message = tr("Margin numbering: paragraphs");
            break;
        case editor::MarginNumbering::None:
            break;
    }
    statusBar()->showMessage(message, VIEW_MESSAGE_MS);
}

bool MainWindow::isDistractionFree() const {
    return m_distractionFreeLayout != nullptr && m_distractionFreeLayout->isActive();
}

void MainWindow::onDistractionFreeToggle() {
    auto& logger = core::Logger::getInstance();
    const bool enabled = !isDistractionFree();
    logger.info("Action triggered: Distraction-Free {}", enabled ? "on" : "off");

    // The chapter tabs, and the button by them, hide with the window's bars and panels
    const QTabWidget* centralTabs = m_dockCoordinator->centralTabs();
    QList<QWidget*> alsoHidden;
    if (centralTabs != nullptr) {
        alsoHidden.append(centralTabs->tabBar());
        if (QWidget* corner = centralTabs->cornerWidget(Qt::TopRightCorner)) {
            alsoHidden.append(corner);
        }
    }
    m_distractionFreeLayout->setActive(enabled, alsoHidden);
}

void MainWindow::onDistractionFreeChanged(bool enabled) {
    // The info bar of a file outside the project comes back with the other bars
    m_documentCoordinator->setInfoBarAllowed(!enabled);

    // Every editor darkens the sides of its view and shows the word count; an editor
    // opened meanwhile gets it when it comes to the front
    for (QWidget* page : DocumentWindows::of(*m_dockCoordinator->centralTabs()).pages()) {
        auto* editor = qobject_cast<EditorPanel*>(page);
        if (editor != nullptr && editor->getBookEditor() != nullptr) {
            editor->getBookEditor()->setDistractionFree(enabled);
        }
    }
    if (editor::BookEditor* text = textInFront()) {
        text->setFocus();
    }

    auto& registry = commands();
    registry.updateActionState("view.mode.distraction-free");
    registry.updateActionState("view.fullScreen");
}

void MainWindow::toggleFullScreen() {
    auto& logger = core::Logger::getInstance();

    // Distraction-Free fills the screen, so leaving the full screen leaves it too
    const bool leave = isFullScreen() || isDistractionFree();
    if (isDistractionFree()) {
        m_distractionFreeLayout->setActive(false);
    }

    if (leave) {
        // Exit fullscreen (still on if it was on before Distraction-Free)
        if (isFullScreen()) {
            logger.debug("MainWindow: Exiting fullscreen mode");
            showNormal();
            if (!m_savedGeometryBeforeFullscreen.isEmpty()) {
                restoreGeometry(m_savedGeometryBeforeFullscreen);
            }
        }
    } else {
        // Enter fullscreen
        logger.debug("MainWindow: Entering fullscreen mode");
        m_savedGeometryBeforeFullscreen = saveGeometry();
        showFullScreen();
    }

    // OpenSpec #00040: Update action checked state after fullscreen toggle
    // This synchronizes the QAction's checked state with actual window state
    commands().updateActionState("view.fullScreen");
}

void MainWindow::createDistractionFree() {
    // Distraction-Free writing hides the window's bars, panels and tabs and brings them
    // back (also with Esc); the editors and the commands follow it
    m_distractionFreeLayout = new utils::DistractionFreeLayout(this);
    connect(m_distractionFreeLayout, &utils::DistractionFreeLayout::activeChanged,
            this, &MainWindow::onDistractionFreeChanged);
    connect(&commands(), &CommandRegistry::shortcutsChanged,
            m_distractionFreeLayout, &utils::DistractionFreeLayout::updateShortcuts);
}

void MainWindow::showDashboard() {
    // Check if Dashboard tab already exists
    QTabWidget* centralTabs = m_dockCoordinator->centralTabs();
    for (int i = 0; i < centralTabs->count(); ++i) {
        if (qobject_cast<DashboardPanel*>(centralTabs->widget(i)) != nullptr) {
            // Dashboard exists - activate it, its window in front
            centralTabs->setCurrentIndex(i);
            if (m_documentWindows != nullptr) {
                m_documentWindows->showPage(centralTabs->widget(i));
            }
            core::Logger::getInstance().debug("Dashboard tab activated at index {}", i);
            return;
        }
    }

    // Dashboard doesn't exist - create new one
    auto* dashboardPanel = new DashboardPanel(*m_commands, this);
    m_dockCoordinator->setDashboardPanel(dashboardPanel);
    auto& artProvider = core::ArtProvider::getInstance();
    const QIcon dashboardIcon = artProvider.getIcon("view.dashboard");
    const int dashboardIndex = centralTabs->addTab(dashboardPanel, dashboardIcon, tr("Dashboard"));
    dashboardPanel->setProperty("tabIconId", "view.dashboard");
    centralTabs->setCurrentIndex(dashboardIndex);

    // Reconnect Dashboard signals to DocumentCoordinator
    connect(dashboardPanel, &DashboardPanel::openRecentBookRequested,
            m_documentCoordinator, &DocumentCoordinator::onOpenRecentFile);

    core::Logger::getInstance().info("Dashboard tab created at index {}", dashboardIndex);
}

} // namespace kalahari::gui
