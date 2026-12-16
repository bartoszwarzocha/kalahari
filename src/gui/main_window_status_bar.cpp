// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_status_bar.cpp
/// @brief The status bar of the book window: the book open read-only, the page and the zoom of
///        the document in front, its counts

#include "kalahari/gui/main_window.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/preview_panel.h"
#include "kalahari/gui/read_only_book.h"
#include "kalahari/gui/utils/setting_toggle.h"
#include "kalahari/gui/widgets/status_bar_statistics.h"

#include <QStatusBar>
#include <QToolButton>

#include <functional>
#include <string>

namespace kalahari::gui {

namespace {

/// How long the status bar keeps why the open book is read-only, or why a change was refused
constexpr int READ_ONLY_MESSAGE_MS = 5000;

/// View > Show Status Bar: whether the book windows show their status bars
constexpr const char* STATUS_BAR_SETTING = "window.showStatusBar";

/// How long the status bar says that the window is ready, as it opens
constexpr int READY_MESSAGE_MS = 3000;

/// The width of the page of the cursor and of the zoom, in pixels
constexpr int PAGE_LABEL_WIDTH = 110;
constexpr int ZOOM_LABEL_WIDTH = 60;

} // namespace

void MainWindow::bindStatusBarCommand() const {
    CommandRegistry& registry = commands();
    // View > Show Status Bar: in every book window at once, kept for the next start
    if (Command* statusCmd = registry.getCommand("view.showStatusBar")) {
        statusCmd->execute = []() {
            auto& settings = core::SettingsManager::getInstance();
            settings.set<bool>(STATUS_BAR_SETTING, !settings.get<bool>(STATUS_BAR_SETTING, true));
        };
    }
}

void MainWindow::createStatusBar() {
    auto& logger = core::Logger::getInstance();
    logger.debug("Creating status bar");

    statusBar()->showMessage(tr("Ready"), READY_MESSAGE_MS);

    // View > Show Status Bar: the bar of each book window follows the setting
    auto& settings = core::SettingsManager::getInstance();
    QStatusBar* bar = statusBar();
    bar->setVisible(settings.get<bool>(STATUS_BAR_SETTING, true));
    const int listener = settings.subscribe([bar](const std::string& changed) {
        if (changed == STATUS_BAR_SETTING) {
            const bool on = core::SettingsManager::getInstance().get<bool>(STATUS_BAR_SETTING, true);
            QMetaObject::invokeMethod(bar, "setVisible", Q_ARG(bool, on));
        }
    });
    connect(bar, &QObject::destroyed, [listener]() {
        core::SettingsManager::getInstance().unsubscribe(listener);
    });
    utils::followSetting(commands().getAction(std::string("view.showStatusBar")),
                         STATUS_BAR_SETTING);

    // A book open read-only: a lock left of the page, and why in its tooltip and, after a
    // click, in the status bar (updateReadOnlyStatus())
    m_readOnlyStatus = new QToolButton(this);
    m_readOnlyStatus->setObjectName(QStringLiteral("readOnlyStatus"));
    m_readOnlyStatus->setAutoRaise(true);
    m_readOnlyStatus->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    //: In the status bar while the open book is read-only. In Polish: Tylko do odczytu
    m_readOnlyStatus->setDefaultAction(core::ArtProvider::getInstance().createAction(
        QStringLiteral("common.lock"), tr("Read-only"), m_readOnlyStatus,
        core::IconContext::StatusBar));
    connect(m_readOnlyStatus->defaultAction(), &QAction::triggered, this,
            [this]() { showReadOnlyMessage(readOnlyBookMessage(book())); });
    m_readOnlyStatus->hide();
    statusBar()->addPermanentWidget(m_readOnlyStatus);

    // Page of the cursor (Page Layout view) and zoom of the editor in front
    m_pageLabel = new QLabel(this);
    m_pageLabel->setFrameStyle(QFrame::NoFrame);
    m_pageLabel->setMinimumWidth(PAGE_LABEL_WIDTH);
    m_pageLabel->hide();

    m_zoomLabel = new QLabel(this);
    m_zoomLabel->setFrameStyle(QFrame::NoFrame);
    m_zoomLabel->setMinimumWidth(ZOOM_LABEL_WIDTH);
    m_zoomLabel->hide();

    // Add widgets to status bar (permanent = right side)
    statusBar()->addPermanentWidget(m_pageLabel);
    statusBar()->addPermanentWidget(m_zoomLabel);

    // Words, characters and reading time of the document in front, right of the zoom
    m_statusBarStatistics = new StatusBarStatistics(statusBar(), this);

    logger.debug("Status bar created successfully with statistics labels");
}

void MainWindow::showReadOnlyMessage(const QString& why) {
    statusBar()->showMessage(why, READ_ONLY_MESSAGE_MS);
}

void MainWindow::updateReadOnlyStatus() {
    if (m_readOnlyStatus == nullptr) {
        return;
    }
    const QString message = readOnlyBookMessage(book());
    m_readOnlyStatus->defaultAction()->setToolTip(message);
    m_readOnlyStatus->setVisible(!message.isEmpty());
}

void MainWindow::updatePageStatus() {
    if (m_pageLabel == nullptr || m_zoomLabel == nullptr) {
        return;
    }

    // The page (of a PDF file) and the zoom of the preview of a material
    if (const PreviewPanel* preview = currentPreview()) {
        const QString page = preview->pageStatus();
        m_pageLabel->setText(page);
        m_pageLabel->setVisible(!page.isEmpty());
        m_zoomLabel->setText(tr("%1%").arg(qRound(preview->zoom() * 100.0)));
        m_zoomLabel->show();
        return;
    }

    // "Page X of Y" in the Page Layout view; the zoom of any editor
    EditorPanel* editor = getCurrentEditor();
    const editor::BookEditor* bookEditor = editor != nullptr ? editor->getBookEditor() : nullptr;
    if (bookEditor == nullptr) {
        m_pageLabel->hide();
        m_zoomLabel->hide();
        return;
    }
    const QString page = editor->pageStatus();
    m_pageLabel->setVisible(!page.isEmpty());
    if (!page.isEmpty()) {
        m_pageLabel->setText(page);
    }
    m_zoomLabel->setText(tr("%1%").arg(qRound(bookEditor->zoomFactor() * 100.0)));
    m_zoomLabel->show();
}

} // namespace kalahari::gui
