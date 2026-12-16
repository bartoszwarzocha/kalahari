// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_windows.cpp
/// @brief The book windows of the program: the list of them, the one in front, a new one, and
///        closing one or all of them

#include "kalahari/gui/main_window.h"

#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/document_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/footnote_coordinator.h"
#include "kalahari/gui/notifications.h"
#include "kalahari/gui/settings_coordinator.h"
#include "kalahari/gui/writing_stats_coordinator.h"

#include <QApplication>
#include <QCloseEvent>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <optional>
#include <utility>

namespace kalahari::gui {

namespace {

/// The book windows of the program, in the order they were made
QList<MainWindow*>& bookWindowList() {
    static QList<MainWindow*> windows;
    return windows;
}

/// The book window in front last (a window of its own of its tabs counts as it)
QPointer<MainWindow>& lastFrontWindow() {
    static QPointer<MainWindow> window;
    return window;
}

/// File > Exit is closing every window: they asked about their changes together
bool& closingAllWindows() {
    static bool closing = false;
    return closing;
}

} // namespace

void MainWindow::joinBookWindows() {
    // The other book windows: a book open in one of them is not opened again, and another
    // book can go to a new window
    m_documentCoordinator->setOtherWindows(
        {.showBook =
             [this](const QString& manifest) {
                 MainWindow* other = windowOfBook(manifest);
                 if (other == nullptr || other == this) {
                     return false;
                 }
                 DocumentWindows::showWindow(other);
                 other->m_documentCoordinator->showBookOpenHere();
                 return true;
             },
         .openInNewWindow = [this](const QString& manifest) { openBookInNewWindow(manifest); }});

    // One of the book windows of the program; the one in front is the one whose window, or
    // a window of its own of its tabs, has the keys
    bookWindowList().append(this);
    if (lastFrontWindow().isNull()) {
        lastFrontWindow() = this;
    }
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget* /*old*/, QWidget* now) {
        if (now != nullptr && windowOf(now) == this) {
            lastFrontWindow() = this;
        }
    });

    // The gear of a dialog opens the settings at the page of its settings, over the dialog,
    // with the Settings of the book window the dialog is over
    dialogs::KalahariDialog::setSettingsOpener([](QWidget* dialog, const QString& page) {
        MainWindow* window = windowOf(dialog);
        if (window == nullptr) {
            window = frontWindow();
        }
        if (window != nullptr && window->m_settingsCoordinator != nullptr) {
            window->m_settingsCoordinator->openSettingsPage(page, dialog);
        }
    });
    // The notifications of the whole program go to the window in front
    NotificationCoordinator::setFrontFinder([]() -> NotificationCoordinator* {
        MainWindow* front = frontWindow();
        return front != nullptr ? front->m_notificationCoordinator : nullptr;
    });
}

void MainWindow::leaveBookWindows() {
    bookWindowList().removeAll(this);
    // The dialogs' gears open the settings of a book window: without one, none
    if (bookWindowList().isEmpty()) {
        dialogs::KalahariDialog::setSettingsOpener(nullptr);
    }
}

QList<MainWindow*> MainWindow::windows() {
    return bookWindowList();
}

MainWindow* MainWindow::windowOf(const QWidget* widget) {
    const QList<MainWindow*>& windows = bookWindowList();
    for (const QWidget* each = widget; each != nullptr; each = each->parentWidget()) {
        for (MainWindow* window : windows) {
            if (window == each) {
                return window;
            }
        }
    }
    return nullptr;
}

MainWindow* MainWindow::windowOfBook(const QString& manifest) {
    const QFileInfo wanted(manifest);
    for (MainWindow* window : std::as_const(bookWindowList())) {
        const core::ProjectManager& book = window->book();
        if (book.isProjectOpen() && QFileInfo(book.getManifestPath()) == wanted) {
            return window;
        }
    }
    return nullptr;
}

MainWindow* MainWindow::frontWindow() {
    if (MainWindow* active = windowOf(QApplication::activeWindow())) {
        return active;
    }
    if (MainWindow* last = lastFrontWindow().data(); bookWindowList().contains(last)) {
        return last;
    }
    return bookWindowList().isEmpty() ? nullptr : bookWindowList().last();
}

MainWindow* MainWindow::openNewWindow() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: New Window");

    auto* window = new MainWindow;
    window->setAttribute(Qt::WA_DeleteOnClose);
    // The modes of this window
    if (isDiagnosticMode()) {
        window->enableDiagnosticMode();
    }
    if (isDevMode()) {
        window->enableDevMode();
    }
    // The panels and the bars of this window, as they are outside Distraction-Free and full
    // screen; in them, the saved ones
    if (!isDistractionFree() && !isFullScreen()) {
        window->m_layoutFrom = Layout{.geometry = saveGeometry(), .state = saveState()};
    }
    window->show();
    window->raise();
    window->activateWindow();
    lastFrontWindow() = window;
    return window;
}

MainWindow* MainWindow::openBookInNewWindow(const QString& manifest) {
    MainWindow* window = openNewWindow();
    // Once it is shown, as from the recent books
    QTimer::singleShot(0, window, [window, manifest]() { window->openRecentBook(manifest); });
    return window;
}

bool MainWindow::closeAllWindows(MainWindow* asking) {
    auto& logger = core::Logger::getInstance();
    const QList<MainWindow*> windows = bookWindowList();

    // One question names what has unsaved changes in every window
    if (!saveOrDiscardChanges(windows, asking)) {
        return false;
    }

    // The books open now are the books of the next start, the one in front last
    QList<MainWindow*> order = windows;
    if (order.removeOne(asking)) {
        order.append(asking);
    }
    QStringList books;
    for (MainWindow* window : std::as_const(order)) {
        if (window->book().isProjectOpen()) {
            books << window->book().getManifestPath();
        }
    }
    core::RecentBooksManager::getInstance().setOpenBooks(books);
    logger.info("Closing every window of the program: {} books open", books.size());

    // The window that asked closes last, so its layout is the one kept
    closingAllWindows() = true;
    bool closed = true;
    for (MainWindow* window : std::as_const(order)) {
        closed = window->close() && closed;
    }
    closingAllWindows() = false;
    return closed;
}

void MainWindow::finishWriting() {
    if (m_annotationsCoordinator != nullptr) {
        m_annotationsCoordinator->finishWriting();
    }
    if (m_footnoteCoordinator != nullptr) {
        m_footnoteCoordinator->finishWriting();
    }
}

bool MainWindow::saveOrDiscardChanges(const QList<MainWindow*>& windows, QWidget* asking) {
    QStringList names;
    for (MainWindow* window : windows) {
        window->finishWriting();
        if (window->hasUnsavedChanges()) {
            names << window->m_documentCoordinator->unsavedDocumentNames();
        }
    }
    names.removeDuplicates();
    if (names.isEmpty()) {
        return true;
    }
    const auto reply = dialogs::MessageDialog::ask(
        asking, tr("Unsaved Changes"),
        tr("Do you want to save changes to %1?").arg(names.join(QStringLiteral(", "))),
        tr("&Save"), tr("Do&n't Save"));
    if (reply != dialogs::MessageDialog::Answer::Accept) {
        return reply == dialogs::MessageDialog::Answer::Alternative;
    }
    // Whatever could not be saved (failed or cancelled) keeps every window open, the window
    // with it in front
    const auto unsaved = std::ranges::find_if(windows, [](const MainWindow* window) {
        return window->hasUnsavedChanges() && !window->m_documentCoordinator->saveAllChanges();
    });
    if (unsaved != windows.end()) {
        DocumentWindows::showWindow(*unsaved);
        return false;
    }
    return true;
}

bool MainWindow::hasUnsavedChanges() const {
    // The book (the texts of its open elements and its data) and the files outside it whose
    // texts differ from their saved texts; the files are checked with or without a book
    return m_documentCoordinator != nullptr &&
           !m_documentCoordinator->unsavedDocumentNames().isEmpty();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    auto& logger = core::Logger::getInstance();
    logger.debug("MainWindow::closeEvent triggered");

    // File > Exit asked about the changes of every window together; the annotation or the
    // note being written was kept then
    auto& pm = book();
    if (!closingAllWindows() && !saveOrDiscardChanges({this}, this)) {
        event->ignore();
        return;
    }

    // The summary of the session of writing, when the settings say so
    if (m_writingStatsCoordinator != nullptr) {
        m_writingStatsCoordinator->showSessionSummary();
    }

    // The last window ends the work: its book is the book of the last work, opened at the
    // next start (File > Exit keeps the books of every window)
    if (!closingAllWindows() && bookWindowList() == QList<MainWindow*>{this}) {
        core::RecentBooksManager::getInstance().setOpenBooks(
            pm.isProjectOpen() ? QStringList{pm.getManifestPath()} : QStringList());
    }

    // The open chapters open next time where their cursors are now, and the Navigator as it is
    if (pm.isProjectOpen()) {
        rememberChapterCursors();
        if (m_documentCoordinator != nullptr) {
            m_documentCoordinator->saveNavigatorState();
        }
    }
    saveLayout();
    event->accept();
}

void MainWindow::onExit() {
    auto& logger = core::Logger::getInstance();
    logger.info("Action triggered: Exit");
    // Every window closes, asking once about the changes of all of them
    if (closeAllWindows(this)) {
        QApplication::quit();
    }
}

} // namespace kalahari::gui
