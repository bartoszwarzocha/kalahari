// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file detached_window.h
/// @brief A window of its own of tabs of the book window

#ifndef KALAHARI_GUI_DETACHED_WINDOW_H
#define KALAHARI_GUI_DETACHED_WINDOW_H

#include <QList>
#include <QMainWindow>
#include <QMetaObject>

class QCloseEvent;
class QMenu;
class QTabWidget;
class QToolBar;
class QWidget;

namespace kalahari::gui {

class DocumentWindows;
class StatusBarPage;
class StatusBarStatistics;

/// @brief A window of its own of tabs of the book window
///
/// Its title is that of the text in front and of the book window. With Look::Full it has the
/// menus of the book window and its toolbars that are shown, with Look::Writing the Format
/// toolbar; the commands are those of the book window, so their keys work here too. The
/// status bar shows the page, the zoom and the counts of the text in front. The gear at the
/// end of the bar of the tabs opens Settings > General at its options. It closes when its last
/// tab goes.
class DetachedWindow : public QMainWindow {
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DetachedWindow)

public:
    /// @brief A window of the book window @p bookWindow, whose texts @p owner keeps
    DetachedWindow(DocumentWindows& owner, QMainWindow& bookWindow);

    /// @brief No longer one of the windows of the book: its editors no longer followed
    ~DetachedWindow() override;

    /// @brief Its tabs
    [[nodiscard]] QTabWidget& tabs() const { return *m_tabs; }

    /// @brief The title, the status bar and the counts follow the text in front
    void followFront();

    /// @brief Whether it is open: not closing
    [[nodiscard]] bool isOpen() const { return !m_closing; }

    /// @brief None: its toolbars are those of the book window, whose menu shows them
    QMenu* createPopupMenu() override;

public slots:
    /// @brief Show the menus and the toolbars of the look in the settings
    void applyLook();

protected:
    /// @brief The texts go back to the book window, or close (DocumentWindows::closing())
    void closeEvent(QCloseEvent* event) override;

private:
    /// @brief The gear at the end of the bar of the tabs: Settings > General at its options
    void addSettingsButton();

    /// @brief The commands of the book window, so their keys work here too
    void addCommandsOfBookWindow();

    /// @brief The menus of the book window with Look::Full, none with Look::Writing
    void showMenus(bool full);

    /// @brief Mirrors of the toolbars of the book window that are shown (Look::Full) or of its
    ///        Format toolbar (Look::Writing), row after row
    void mirrorToolbars(bool full);

    /// @brief A mirror of @p source with the same commands (not the boxes of the font and its
    ///        size)
    void addMirror(const QToolBar& source);

    /// @brief The page and the zoom of the text in front in the status bar
    void updatePageStatus();

    DocumentWindows& m_owner;                 ///< The texts of the book window
    QMainWindow& m_bookWindow;                ///< Its menus, toolbars, commands and title
    QTabWidget* m_tabs;                       ///< Its tabs
    QList<QToolBar*> m_toolbars;              ///< Mirrors of the toolbars of the book window
    StatusBarPage* m_pageStatus;              ///< The page and the zoom of the text in front
    StatusBarStatistics* m_statistics;        ///< The counts of the text in front
    const QWidget* m_followed = nullptr;      ///< The page whose editor the status bar follows
    QList<QMetaObject::Connection> m_followConnections;  ///< To its editor
    int m_settingsListener = -1;              ///< Of the look of the windows (-1: none)
    bool m_closing = false;                   ///< It is closing: its texts went back or closed
    bool m_closingTexts = false;              ///< Its texts are being closed by its closing
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_DETACHED_WINDOW_H
