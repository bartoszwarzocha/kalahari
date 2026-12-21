// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file detached_window.cpp
/// @brief A window of its own of tabs of the book window

#include "kalahari/gui/detached_window.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/view_modes.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/utils/tab_focus.h"
#include "kalahari/gui/widgets/status_bar_page.h"
#include "kalahari/gui/widgets/status_bar_statistics.h"

#include <QAction>
#include <QCloseEvent>
#include <QLatin1Char>
#include <QLatin1String>
#include <QMenuBar>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetAction>

#include <algorithm>
#include <string>
#include <utility>

namespace kalahari::gui {

DetachedWindow::DetachedWindow(DocumentWindows& owner, QMainWindow& bookWindow)
    : QMainWindow(&bookWindow, Qt::Window),
      m_owner(owner),
      m_bookWindow(bookWindow),
      m_tabs(new QTabWidget(this)),
      // The page, the zoom and the counts of the text in front, as in the book window
      m_pageStatus(new StatusBarPage(statusBar(), this)),
      m_statistics(new StatusBarStatistics(statusBar(), this)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);  // the program ends with the book window
    setObjectName(QStringLiteral("detachedWindow"));

    // Tabs as those of the book window
    m_tabs->setObjectName(QStringLiteral("detachedTabs"));
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);
    utils::focusPageOnTabClick(*m_tabs);
    addSettingsButton();

    // Its tabs close as those of the book window: the book window asks about the changes
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int index) {
        if (QWidget* page = m_tabs->widget(index)) {
            emit m_owner.closeRequested(page);
        }
    });
    // The last tab gone: the window closes
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) {
        if (index < 0 && !m_closing && !m_closingTexts) {
            close();
            return;
        }
        followFront();
    });

    addCommandsOfBookWindow();
    connect(&m_bookWindow, &QWidget::windowTitleChanged, this, &DetachedWindow::followFront);
    applyLook();
    m_settingsListener = core::SettingsManager::getInstance().subscribe(
        [this](const std::string& key) {
            // Unsubscribed by the destructor; the settings may change on another thread
            if (key == DocumentWindows::LOOK_KEY) {
                QMetaObject::invokeMethod(this, "applyLook", Qt::QueuedConnection);
            }
        });
}

DetachedWindow::~DetachedWindow() {
    m_closing = true;  // no longer one of the windows of the book, nor its tabs in front
    // Its tabs and its editors are destroyed after it is no longer a DetachedWindow
    m_tabs->disconnect(this);
    for (const QMetaObject::Connection& connection : std::as_const(m_followConnections)) {
        disconnect(connection);
    }
    if (m_settingsListener >= 0) {
        core::SettingsManager::getInstance().unsubscribe(m_settingsListener);
    }
}

void DetachedWindow::addSettingsButton() {
    auto* gear = new QToolButton(m_tabs);
    gear->setObjectName(QStringLiteral("windowSettingsButton"));
    gear->setAutoRaise(true);
    //: The gear at the end of the tabs of a window of its own: Settings > General, the
    //: options of the windows. In Polish: Ustawienia okien
    gear->setToolTip(tr("Window Settings"));
    gear->setAccessibleName(gear->toolTip());
    gear->setIcon(core::ArtProvider::getInstance().getIcon(QStringLiteral("dock.settings")));
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, gear,
            [gear]() {
                gear->setIcon(
                    core::ArtProvider::getInstance().getIcon(QStringLiteral("dock.settings")));
            });
    connect(gear, &QToolButton::clicked, &m_owner, &DocumentWindows::settingsRequested);
    m_tabs->setCornerWidget(gear, Qt::TopRightCorner);
}

void DetachedWindow::addCommandsOfBookWindow() {
    CommandRegistry* registry = m_owner.commands();
    if (registry == nullptr) {
        return;
    }
    for (const Command& command : registry->getAllCommands()) {
        QAction* action = command.canExecute() ? registry->getAction(command.id) : nullptr;
        if (action != nullptr) {
            addAction(action);
        }
    }
}

QMenu* DetachedWindow::createPopupMenu() {
    return nullptr;  // its toolbars are those of the book window, shown there
}

void DetachedWindow::applyLook() {
    const bool full = DocumentWindows::look() == DocumentWindows::Look::Full;
    showMenus(full);
    mirrorToolbars(full);
}

void DetachedWindow::showMenus(bool full) {
    QMenuBar* bar = menuBar();
    bar->clear();
    if (full) {
        bar->addActions(m_bookWindow.menuBar()->actions());
    }
    bar->setVisible(full);
}

void DetachedWindow::mirrorToolbars(bool full) {
    for (QToolBar* toolbar : std::as_const(m_toolbars)) {
        removeToolBar(toolbar);
        toolbar->deleteLater();
    }
    m_toolbars.clear();

    QList<QToolBar*> sources =
        m_bookWindow.findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly);
    sources.removeIf([full](const QToolBar* source) {
        return full ? source->isHidden() : source->objectName() != QLatin1String("format");
    });
    std::ranges::sort(sources, [](const QToolBar* a, const QToolBar* b) {
        return a->y() != b->y() ? a->y() < b->y() : a->x() < b->x();
    });
    const QToolBar* previous = nullptr;
    for (const QToolBar* source : std::as_const(sources)) {
        if (previous != nullptr && previous->y() != source->y()) {
            addToolBarBreak();
        }
        addMirror(*source);
        previous = source;
    }
}

void DetachedWindow::addMirror(const QToolBar& source) {
    auto* copy = addToolBar(source.windowTitle());
    copy->setObjectName(source.objectName());
    copy->setMovable(false);
    copy->setIconSize(source.iconSize());
    copy->setToolButtonStyle(source.toolButtonStyle());
    for (QAction* action : source.actions()) {
        if (action->isSeparator()) {
            copy->addSeparator();
        } else if (qobject_cast<QWidgetAction*>(action) == nullptr) {
            copy->addAction(action);
        }
    }
    copy->show();  // at once, also in a window shown already
    m_toolbars.append(copy);
}

void DetachedWindow::followFront() {
    QWidget* page = m_tabs->currentWidget();

    // "Chapter 3 - Rain - Kalahari": the text in front and the book window
    QString text = DocumentWindows::tabText(page);
    if (text.startsWith(QLatin1Char('*'))) {
        text.remove(0, 1);
    }
    QStringList parts{text, m_bookWindow.windowTitle()};
    parts.removeAll(QString());
    setWindowTitle(parts.join(QStringLiteral(" - ")));

    // The status bar follows its editor
    if (m_followed != page) {
        // Its connections go, also when the editor followed is gone
        for (const QMetaObject::Connection& connection : std::as_const(m_followConnections)) {
            disconnect(connection);
        }
        m_followConnections.clear();
        m_followed = page;
        auto* editor = qobject_cast<EditorPanel*>(page);
        editor::BookEditor* bookEditor = editor != nullptr ? editor->getBookEditor() : nullptr;
        if (bookEditor != nullptr) {
            m_followConnections = {
                connect(bookEditor, &editor::BookEditor::currentPageChanged, this,
                        [this](int) { updatePageStatus(); }),
                connect(bookEditor, &editor::BookEditor::totalPagesChanged, this,
                        [this](int) { updatePageStatus(); }),
                connect(bookEditor, &editor::BookEditor::zoomChanged, this,
                        [this](double) { updatePageStatus(); }),
                connect(bookEditor, &editor::BookEditor::viewModeChanged, this,
                        [this](editor::ViewMode) { updatePageStatus(); })};
        }
        m_statistics->setEditor(bookEditor);
    }
    updatePageStatus();
}

void DetachedWindow::updatePageStatus() {
    m_pageStatus->showEditor(qobject_cast<const EditorPanel*>(m_tabs->currentWidget()));
}

void DetachedWindow::closeEvent(QCloseEvent* event) {
    if (m_tabs->count() > 0 && DocumentWindows::closing() == DocumentWindows::Closing::Close) {
        // Each text closes as its tab would; a question about its changes can keep it, and
        // the window with it
        m_closingTexts = true;
        for (int i = m_tabs->count() - 1; i >= 0; --i) {
            if (QWidget* page = m_tabs->widget(i)) {
                emit m_owner.closeRequested(page);
            }
        }
        m_closingTexts = false;
        if (m_tabs->count() > 0) {
            event->ignore();
            return;
        }
    }

    m_closing = true;
    // The texts go back to the book window, the one in front last
    QWidget* front = m_tabs->currentWidget();
    while (m_tabs->count() > 0) {
        m_owner.moveTo(m_tabs->widget(0), m_owner.bookTabs());
    }
    if (front != nullptr) {
        m_owner.showPage(front);
    }
    event->accept();
}

} // namespace kalahari::gui
