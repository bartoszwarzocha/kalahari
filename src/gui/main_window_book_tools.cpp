// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_book_tools.cpp
/// @brief The tools of the whole book in the book window: notifications, the statistics of
///        writing, export, plugins, import and Find in Book

#include "kalahari/gui/main_window.h"

#include "kalahari/gui/book_export_coordinator.h"
#include "kalahari/gui/book_import_coordinator.h"
#include "kalahari/gui/book_search_coordinator.h"
#include "kalahari/gui/caption_coordinator.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/footnote_coordinator.h"
#include "kalahari/gui/material_list_coordinator.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/notifications.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/plugin_coordinator.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/panel_toggle.h"
#include "kalahari/gui/writing_awards_tracker.h"
#include "kalahari/gui/writing_stats_coordinator.h"

#include <functional>
#include <memory>
#include <utility>

namespace kalahari::gui {

void MainWindow::createNotifications() {
    // The notifications: the bar at the bottom of the middle, under the tabs of the texts, the
    // program's window of them, the system's and the Notifications panel; those of the whole
    // program go to the window in front
    m_notificationCoordinator = new NotificationCoordinator(
        m_dockCoordinator,
        std::bind_front(&MainWindow::openSettingsPage, this), this);

    // The statistics bar above the tabs of the texts, and the record of writing of the book
    // that opens (after the documents, which make the collector of its editors)
    m_writingStatsCoordinator = new WritingStatsCoordinator(
        *m_book, *m_commands, m_dockCoordinator, m_documentCoordinator,
        std::bind_front(&MainWindow::openSettingsPage, this), this);
    m_writingStatsCoordinator->setNotifications(m_notificationCoordinator);
    m_navigatorCoordinator->setNotifications(m_notificationCoordinator);
    m_writingStatsCoordinator->connectCommands();
    // The time of writing and the days in a row after the reading time, and the summary of
    // the session over this window
    m_writingStatsCoordinator->attachStatusBar(statusBar());
    m_writingStatsCoordinator->setSummaryWindow(this);
    // The plugins hear of the daily goal reached, once a day whichever window sees it
    if (const WritingAwardsTracker* tracker = m_writingStatsCoordinator->tracker()) {
        connect(tracker, &WritingAwardsTracker::dailyGoalReached, this,
                []() { tellPluginsGoalReached(); });
    }
}

void MainWindow::createBookTools() {
    // File > Export > DOCX and Markdown: the book, some of its texts or the text in front, with
    // the numbers of the captions and notes of the book
    m_bookExportCoordinator = new BookExportCoordinator(
        book(), commands(), m_dockCoordinator->centralTabs(),
        [this]() { return getCurrentEditor(); },
        m_captionCoordinator, m_footnoteCoordinator, this, this);
    m_bookExportCoordinator->connectCommands();
    // The card of a spread: its print, its gear and the numbers of its caption
    connect(m_navigatorCoordinator, &NavigatorCoordinator::spreadCardCreated, this,
            [this](SpreadCard* card) {
                connect(card, &SpreadCard::printRequested, m_bookExportCoordinator,
                        &BookExportCoordinator::printBook);
                connect(card, &SpreadCard::settingsRequested, this,
                        settingsPageOpener(SettingsDialog::SPREADS_PAGE));
                SpreadCard::Captions captions;
                captions.context = [this](const QString& elementId) {
                    return m_captionCoordinator->contextFor(elementId);
                };
                captions.labels = [this]() { return m_captionCoordinator->captions().labels; };
                card->setCaptions(captions);
            });
    // The card For Publishers: its export, print, gear and the Cover
    connect(m_navigatorCoordinator, &NavigatorCoordinator::publishingCardCreated, this,
            [this](PublishingCardPanel* card) {
                connect(card, &PublishingCardPanel::requestExportSet, m_bookExportCoordinator,
                        &BookExportCoordinator::exportSet);
                connect(card, &PublishingCardPanel::requestPrintSet, m_bookExportCoordinator,
                        &BookExportCoordinator::printSet);
                connect(card, &PublishingCardPanel::requestShowInCover,
                        m_materialListCoordinator, &MaterialListCoordinator::showInCover);
                connect(card, &PublishingCardPanel::settingsRequested, this,
                        settingsPageOpener(SettingsDialog::PUBLISHING_PAGE));
            });

    // The commands of the plugins in the menus (Tools > Plugins by default) and their panels
    // in docks on the right, closed until opened; they follow the plugins turned on and off
    m_pluginCoordinator = new PluginCoordinator(book(), commands(), this, m_dockCoordinator, this);

    // File > Import > DOCX, Markdown and Plain Text: the texts at their places in the book, or
    // in a new book, which opens as one of File > Open Book when the window of the import closes
    BookImportCoordinator::Window importWindow;
    importWindow.refresh = [this]() { m_navigatorCoordinator->refreshNavigator(); };
    importWindow.showElement = [this](const QString& elementId) {
        utils::showPanel(m_dockCoordinator->navigatorDock(), false);
        m_dockCoordinator->navigatorPanel()->revealElement(elementId);
    };
    importWindow.openElement = std::bind_front(&MainWindow::openElement, this);
    importWindow.openBook = std::bind_front(&MainWindow::openRecentBook, this);
    m_bookImportCoordinator =
        new BookImportCoordinator(book(), commands(), std::move(importWindow), this);
    m_bookImportCoordinator->connectCommands();

    // Edit > Find in Book... and the Search panel: all the texts of the book; a match of a
    // text not open opens it, as from the Navigator, and the bar under the text says how many
    // matches Replace All in Book changed, with Undo and Save All
    m_bookSearchCoordinator = new BookSearchCoordinator(
        book(), commands(), m_dockCoordinator->centralTabs(), m_dockCoordinator->searchPanel(),
        [this]() { utils::showPanel(m_dockCoordinator->searchDock(), true); },
        [this]() { return textWithKeys(); },
        std::bind_front(&MainWindow::openElement, this),
        [this](const QString& elementId) { return m_footnoteCoordinator->contextFor(elementId); },
        [this](EditorPanel* editor, const QString& message,
               const BookSearchCoordinator::NoticeButton& first,
               const BookSearchCoordinator::NoticeButton& second) {
            m_documentCoordinator->showNotice(
                editor, message,
                DocumentCoordinator::NoticeAction{
                    .text = first.text, .toolTip = first.toolTip, .action = first.action},
                DocumentCoordinator::NoticeAction{
                    .text = second.text, .toolTip = second.toolTip, .action = second.action});
        },
        statusBar(), this, this);
    m_bookSearchCoordinator->connectCommands();
    // The texts not open that Replace All in Book changed are not saved: a "*" in the Navigator
    connect(m_bookSearchCoordinator, &BookSearchCoordinator::unsavedTextChanged,
            m_navigatorCoordinator, &NavigatorCoordinator::showUnsavedText);
    // Texts added, moved or removed: the matches in the book's order
    connect(m_navigatorCoordinator, &NavigatorCoordinator::refreshNavigatorRequested,
            m_bookSearchCoordinator, [this]() { m_bookSearchCoordinator->searchAgain(); });
}

} // namespace kalahari::gui
