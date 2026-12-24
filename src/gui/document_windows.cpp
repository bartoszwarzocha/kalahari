// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file document_windows.cpp
/// @brief The texts of the book window in its tabs and in the windows of their own the tabs are
/// moved to

#include "kalahari/gui/document_windows.h"

#include "kalahari/core/book_project.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/detached_window.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/utils/tab_focus.h"
#include "kalahari/gui/widgets/central_tabs.h"
#include "kalahari/gui/widgets/panel_tab_bar.h"

#include <QAction>
#include <QApplication>
#include <QChildEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDrag>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QScreen>
#include <QSize>
#include <QTabBar>
#include <QTabWidget>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// The data of a tab being dragged between the bars of tabs of the windows of a book
constexpr const char* TAB_MIME = "application/x-kalahari-tab";

/// A window of a tab taken out of the book's window: at least this large, and with the mouse
/// on its title bar, so many pixels under its top (and a quarter of its width from its left)
constexpr QSize MIN_TAB_WINDOW_SIZE{640, 480};
constexpr int TITLE_BAR_GRAB = 12;

/// The tabs in more rows over the bar of @p tabs (CentralTabs), which get the mouse there;
/// nullptr in one row
PanelTabBar* rowsOf(const QTabWidget& tabs) {
    const auto* central = qobject_cast<const CentralTabs*>(&tabs);
    return central != nullptr ? central->tabRows() : nullptr;
}

/// The tab of @p tabs at @p pos on their bar, in one row or in more rows; -1 for none
int tabAt(const QTabWidget& tabs, const QPoint& pos) {
    const QTabBar* bar = tabs.tabBar();
    if (const PanelTabBar* rows = rowsOf(tabs)) {
        return rows->tabAt(rows->mapFrom(bar, pos));
    }
    return bar->tabAt(pos);
}

/// Bring @p window to the front, with the keys in the page in front of @p tabs
void bringToFront(QWidget* window, QTabWidget& tabs) {
    if (window->isMinimized()) {
        window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    }
    window->show();
    window->raise();
    window->activateWindow();
    utils::focusPageInFront(tabs);
}

/// The texts of every book window of the program, in the order the windows were made
QList<DocumentWindows*>& everyBookWindow() {
    static QList<DocumentWindows*> owners;
    return owners;
}

}  // namespace

// ============================================================================
// DocumentWindows
// ============================================================================

DocumentWindows& DocumentWindows::of(QTabWidget& bookTabs) {
    if (auto* found = bookTabs.findChild<DocumentWindows*>(QString(), Qt::FindDirectChildrenOnly)) {
        return *found;
    }
    return *new DocumentWindows(bookTabs);
}

DocumentWindows::DocumentWindows(QTabWidget& bookTabs)
    : QObject(&bookTabs), m_bookTabs(&bookTabs), m_frontTabs(&bookTabs) {
    setObjectName(QStringLiteral("documentWindows"));
    everyBookWindow().append(this);
    watch(bookTabs);
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        connect(app, &QApplication::focusChanged, this,
                [this](QWidget* /*old*/, QWidget* now) { onFocusChanged(now); });
    }
}

DocumentWindows::~DocumentWindows() {
    everyBookWindow().removeAll(this);
}

QList<QWidget*> DocumentWindows::programWindows() {
    QList<QWidget*> list;
    for (const DocumentWindows* owner : std::as_const(everyBookWindow())) {
        if (owner->isWhole()) {
            list.append(owner->bookWindows());
        }
    }
    return list;
}

DocumentWindows* DocumentWindows::ownerOf(const QWidget* window) {
    for (DocumentWindows* owner : std::as_const(everyBookWindow())) {
        if (owner->isWhole() && owner->bookWindows().contains(window)) {
            return owner;
        }
    }
    return nullptr;
}

void DocumentWindows::showWindow(QWidget* window) {
    DocumentWindows* owner = ownerOf(window);
    if (owner == nullptr) {
        return;
    }
    auto* detached = qobject_cast<DetachedWindow*>(window);
    bringToFront(window, detached != nullptr ? detached->tabs() : *owner->m_bookTabs);
}

DocumentWindows::Look DocumentWindows::look() {
    const auto look = core::SettingsManager::getInstance().get<std::string>(LOOK_KEY, "full");
    return look == "writing" ? Look::Writing : Look::Full;
}

DocumentWindows::Closing DocumentWindows::closing() {
    const auto closing =
        core::SettingsManager::getInstance().get<std::string>(CLOSING_KEY, "return");
    return closing == "close" ? Closing::Close : Closing::Return;
}

bool DocumentWindows::isWhole() const {
    // Being destroyed, they are no longer a QTabWidget: their members must not be called
    return qobject_cast<const QTabWidget*>(m_bookTabs) != nullptr;
}

QList<QTabWidget*> DocumentWindows::allTabs() const {
    QList<QTabWidget*> tabs;
    if (isWhole()) {
        tabs.append(m_bookTabs);
    }
    for (DetachedWindow* window : windows()) {
        tabs.append(&window->tabs());
    }
    return tabs;
}

QList<DetachedWindow*> DocumentWindows::windows() const {
    QList<DetachedWindow*> open;
    const QList<DetachedWindow*> children =
        m_bookTabs->window()->findChildren<DetachedWindow*>(QString(), Qt::FindDirectChildrenOnly);
    for (DetachedWindow* window : children) {
        if (window->isOpen()) {
            open.append(window);
        }
    }
    return open;
}

QList<QWidget*> DocumentWindows::pages() const {
    QList<QWidget*> pages;
    for (QTabWidget* tabs : allTabs()) {
        for (int i = 0; i < tabs->count(); ++i) {
            pages.append(tabs->widget(i));
        }
    }
    return pages;
}

QTabWidget* DocumentWindows::frontTabs() const {
    // The tabs of a window of its own while it is open
    if (m_frontTabs == m_bookTabs || !allTabs().contains(m_frontTabs)) {
        return m_bookTabs;
    }
    return m_frontTabs;
}

QWidget* DocumentWindows::frontPage() const {
    return isWhole() ? frontTabs()->currentWidget() : nullptr;
}

bool DocumentWindows::isDetached(const QWidget* page) const {
    QTabWidget* tabs = tabsOf(page);
    return tabs != nullptr && tabs != m_bookTabs && allTabs().contains(tabs);
}

bool DocumentWindows::canDetach(const QWidget* page) {
    return qobject_cast<const EditorPanel*>(page) != nullptr;
}

QTabWidget* DocumentWindows::tabsOf(const QWidget* page) {
    // A page is in the stack of its tabs (QTabWidget > QStackedWidget > page)
    for (QWidget* parent = page != nullptr ? page->parentWidget() : nullptr; parent != nullptr;
         parent = parent->parentWidget()) {
        if (auto* tabs = qobject_cast<QTabWidget*>(parent)) {
            return tabs->indexOf(page) >= 0 ? tabs : nullptr;
        }
    }
    return nullptr;
}

QString DocumentWindows::tabText(const QWidget* page) {
    QTabWidget* tabs = tabsOf(page);
    return tabs != nullptr ? tabs->tabText(tabs->indexOf(page)) : QString();
}

QString DocumentWindows::tabName(const QWidget* page) {
    const QString text = tabText(page);
    return text.startsWith(u'*') ? text.mid(1) : text;
}

QString DocumentWindows::pageTitle(const core::ProjectManager& book, const QWidget* page) {
    const QString elementId = page != nullptr ? page->property("elementId").toString() : QString();
    if (const core::ProjectElement* element =
            elementId.isEmpty() ? nullptr : book.findElement(elementId)) {
        return element->title;
    }
    return tabName(page);
}

void DocumentWindows::setTabText(QWidget* page, const QString& text) {
    if (QTabWidget* tabs = tabsOf(page)) {
        tabs->setTabText(tabs->indexOf(page), text);
        if (auto* window = qobject_cast<DetachedWindow*>(tabs->window())) {
            window->followFront();  // its title names the text in front
        }
    }
}

void DocumentWindows::setTabIcon(QWidget* page, const QIcon& icon) {
    if (QTabWidget* tabs = tabsOf(page)) {
        tabs->setTabIcon(tabs->indexOf(page), icon);
    }
}

void DocumentWindows::removePage(QWidget* page) {
    if (QTabWidget* tabs = tabsOf(page)) {
        utils::removeTabKeepingFocus(*tabs, tabs->indexOf(page));
    }
}

void DocumentWindows::showPage(QWidget* page) {
    QTabWidget* tabs = tabsOf(page);
    if (tabs == nullptr) {
        return;
    }
    tabs->setCurrentWidget(page);
    setFrontTabs(tabs);
    QWidget* window = tabs->window();
    if (window->isMinimized()) {
        window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    }
    window->raise();
    window->activateWindow();
}

// ----------------------------------------------------------------------------
// The page in front
// ----------------------------------------------------------------------------

void DocumentWindows::watch(QTabWidget& tabs) {
    QTabBar* bar = tabs.tabBar();
    bar->installEventFilter(this);
    bar->setAcceptDrops(true);
    // The tabs in more rows over the bar get the mouse there: those shown now, and those the
    // setting makes later (QEvent::ChildPolished). A drop goes to the bar under them
    if (PanelTabBar* rows = rowsOf(tabs)) {
        rows->installEventFilter(this);
    }
    connect(&tabs, &QTabWidget::currentChanged, this,
            [this, tabs = &tabs](int /*index*/) { setFrontTabs(tabs); });
}

void DocumentWindows::setFrontTabs(QTabWidget* tabs) {
    m_frontTabs = tabs;
    updateFront();
}

void DocumentWindows::updateFront() {
    if (!isWhole()) {
        return;  // the book window is being destroyed
    }
    QWidget* page = frontPage();
    if (m_frontSaid && page == m_frontPage) {
        return;
    }
    m_frontPage = page;
    m_frontSaid = true;
    updateWindowCommands();
    emit frontChanged(page);
}

void DocumentWindows::onFocusChanged(QWidget* now) {
    if (now == nullptr || !isWhole()) {
        return;
    }
    for (QTabWidget* tabs : allTabs()) {
        QWidget* page = tabs->currentWidget();
        if (page != nullptr && (page == now || page->isAncestorOf(now))) {
            setFrontTabs(tabs);
            return;
        }
    }
}

// ----------------------------------------------------------------------------
// Moving the tabs
// ----------------------------------------------------------------------------

DetachedWindow* DocumentWindows::detach(QWidget* page, std::optional<QPoint> at) {
    QTabWidget* from = tabsOf(page);
    auto* bookWindow = qobject_cast<QMainWindow*>(m_bookTabs->window());
    if (!canDetach(page) || from == nullptr || bookWindow == nullptr) {
        return nullptr;
    }
    // Alone in a window of its own already: it stays there
    if (from != m_bookTabs && from->count() == 1) {
        return qobject_cast<DetachedWindow*>(from->window());
    }

    auto* window = new DetachedWindow(*this, *bookWindow);
    watch(window->tabs());
    connect(window, &QObject::destroyed, this, [this]() {
        updateFront();
        emit windowsChanged();
    });

    // Two thirds of the window it comes from, on the screen of the place it goes to, whole
    QWidget* fromWindow = from->window();
    const QPoint place = at ? *at : fromWindow->frameGeometry().topLeft() + QPoint(48, 48);
    QScreen* screen = QGuiApplication::screenAt(place);
    if (screen == nullptr) {
        screen = fromWindow->screen();
    }
    const QRect available = screen->availableGeometry();
    const QSize size(
        std::min(std::max(fromWindow->width() * 2 / 3, MIN_TAB_WINDOW_SIZE.width()),
                 available.width()),
        std::min(std::max(fromWindow->height() * 3 / 4, MIN_TAB_WINDOW_SIZE.height()),
                 available.height()));
    window->resize(size);
    // The title bar under the mouse, a little left of it, as where a tab was dropped
    QPoint topLeft = at ? place - QPoint(size.width() / 4, TITLE_BAR_GRAB) : place;
    topLeft.setX(std::clamp(topLeft.x(), available.left(), available.right() - size.width()));
    topLeft.setY(std::clamp(topLeft.y(), available.top(), available.bottom() - size.height()));
    window->move(topLeft);

    moveTo(page, window->tabs());
    window->show();
    bringToFront(window, window->tabs());
    core::Logger::getInstance().info("A text went to a window of its own: {}",
                                     tabText(page).toStdString());
    emit windowsChanged();
    return window;
}

void DocumentWindows::moveTo(QWidget* page, QTabWidget& tabs, int index) {
    QTabWidget* from = tabsOf(page);
    if (from == nullptr) {
        return;
    }
    if (from == &tabs) {
        if (index >= 0) {
            from->tabBar()->moveTab(from->indexOf(page), std::min(index, from->count() - 1));
        }
        from->setCurrentWidget(page);
        setFrontTabs(from);
        return;
    }

    const int at = from->indexOf(page);
    const QString text = from->tabText(at);
    const QIcon icon = from->tabIcon(at);
    const QString toolTip = from->tabToolTip(at);
    utils::removeTabKeepingFocus(*from, at);
    const int to = tabs.insertTab(index < 0 || index > tabs.count() ? tabs.count() : index, page,
                                  icon, text);
    tabs.setTabToolTip(to, toolTip);
    tabs.setCurrentIndex(to);
    setFrontTabs(&tabs);
    if (auto* window = qobject_cast<DetachedWindow*>(tabs.window())) {
        window->followFront();
    }
}

void DocumentWindows::returnToBook(QWidget* page) {
    if (!isDetached(page)) {
        return;
    }
    moveTo(page, *m_bookTabs);
    bringToFront(m_bookTabs->window(), *m_bookTabs);
}

QList<QWidget*> DocumentWindows::bookWindows() const {
    QList<QWidget*> list{m_bookTabs->window()};
    for (DetachedWindow* window : windows()) {
        list.append(window);
    }
    return list;
}

void DocumentWindows::activateNextWindow(int step) const {
    const QList<QWidget*> list = programWindows();
    if (list.size() < 2) {
        return;
    }
    QWidget* active = QApplication::activeWindow();
    qsizetype at = list.indexOf(active);
    if (at < 0) {
        at = list.indexOf(frontTabs()->window());
    }
    const qsizetype count = list.size();
    showWindow(list.at((((std::max<qsizetype>(at, 0) + step) % count) + count) % count));
}

// ----------------------------------------------------------------------------
// The bars of the tabs: dragging a tab off, dropping it, its menu
// ----------------------------------------------------------------------------

/// @brief The bar of tabs of the book an event came to, or its tabs in more rows
struct DocumentWindows::WatchedBar {
    QTabWidget* tabs = nullptr;
    QTabBar* bar = nullptr;
    PanelTabBar* rows = nullptr;  ///< The tabs in more rows it came to; nullptr: to the bar

    /// @brief The widget under the mouse
    [[nodiscard]] QWidget* shown() const {
        return rows != nullptr ? static_cast<QWidget*>(rows) : bar;
    }

    /// @brief A place on the widget under the mouse as a place on the bar
    [[nodiscard]] QPoint onBar(const QPoint& pos) const { return shown()->mapTo(bar, pos); }
};

bool DocumentWindows::eventFilter(QObject* watched, QEvent* event) {
    const std::optional<WatchedBar> bar = watchedBar(watched);
    if (bar && barEvent(*bar, event)) {
        return true;
    }
    return QObject::eventFilter(watched, event);
}

std::optional<DocumentWindows::WatchedBar> DocumentWindows::watchedBar(QObject* watched) const {
    // The bar of tabs of the book, or its tabs in more rows; none while the bar or its tabs are
    // being destroyed, nor the rows going away
    auto* rows = qobject_cast<PanelTabBar*>(watched);
    auto* bar = rows != nullptr ? qobject_cast<QTabBar*>(rows->parentWidget())
                                : qobject_cast<QTabBar*>(watched);
    auto* tabs = bar != nullptr ? qobject_cast<QTabWidget*>(bar->parentWidget()) : nullptr;
    if (tabs == nullptr || !allTabs().contains(tabs) ||
        (rows != nullptr && rows != rowsOf(*tabs))) {
        return std::nullopt;
    }
    return WatchedBar{.tabs = tabs, .bar = bar, .rows = rows};
}

bool DocumentWindows::barEvent(const WatchedBar& watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::ChildPolished: {
        // The tabs in more rows, made when the setting changes: polished before they show and
        // get the mouse
        QObject* child = static_cast<QChildEvent*>(event)->child();
        if (watched.rows == nullptr && qobject_cast<PanelTabBar*>(child) != nullptr) {
            child->installEventFilter(this);
        }
        return false;
    }
    case QEvent::MouseButtonPress:
        pressTab(watched, *static_cast<QMouseEvent*>(event));
        return false;
    case QEvent::MouseMove:
        return dragTabOff(watched, *static_cast<QMouseEvent*>(event));
    case QEvent::MouseButtonRelease:
        m_pressedBar = nullptr;
        m_pressedPage = nullptr;
        return false;
    case QEvent::DragEnter:
    case QEvent::DragMove:
        return acceptTab(*static_cast<QDragMoveEvent*>(event));
    case QEvent::Drop:
        return dropTab(watched, *static_cast<QDropEvent*>(event));
    case QEvent::ContextMenu:
        return tabMenuEvent(watched, *static_cast<QContextMenuEvent*>(event));
    default:
        return false;
    }
}

void DocumentWindows::pressTab(const WatchedBar& watched, const QMouseEvent& mouse) {
    if (mouse.button() != Qt::LeftButton) {
        return;
    }
    const QPoint pos = mouse.position().toPoint();
    const int index = tabAt(*watched.tabs, watched.onBar(pos));
    // Not the close button of a tab in the rows (Qt's are buttons of their own)
    const bool closing =
        watched.rows != nullptr && index >= 0 && watched.rows->closeRect(index).contains(pos);
    m_pressedBar = watched.bar;
    m_pressedPage = index >= 0 && !closing ? watched.tabs->widget(index) : nullptr;
    m_pressPos = pos;
}

bool DocumentWindows::dragTabOff(const WatchedBar& watched, const QMouseEvent& mouse) {
    if (m_pressedBar != watched.bar || m_pressedPage == nullptr ||
        !mouse.buttons().testFlag(Qt::LeftButton)) {
        return false;
    }
    // Off the tabs, further than a tab is high: the tab leaves them. Its page, if it is
    // still among them
    QTabWidget& tabs = *watched.tabs;
    const int index = tabs.indexOf(m_pressedPage);
    if (index < 0 || !canDetach(tabs.widget(index))) {
        return false;
    }
    const QPoint pos = mouse.position().toPoint();
    const int tabHeight =
        watched.rows != nullptr ? watched.rows->tabRect(index).height() : watched.bar->height();
    const int margin = std::max(QApplication::startDragDistance() * 2, tabHeight);
    if (watched.shown()->rect().adjusted(-margin, -margin, margin, margin).contains(pos)) {
        return false;
    }
    dragTab(tabs, index);
    return true;
}

bool DocumentWindows::acceptTab(QDragMoveEvent& drag) const {
    if (!drag.mimeData()->hasFormat(QString::fromLatin1(TAB_MIME)) || m_draggedPage == nullptr) {
        return false;
    }
    drag.setDropAction(Qt::MoveAction);
    drag.accept();
    return true;
}

bool DocumentWindows::dropTab(const WatchedBar& watched, QDropEvent& drop) {
    if (!drop.mimeData()->hasFormat(QString::fromLatin1(TAB_MIME)) || m_draggedPage == nullptr) {
        return false;
    }
    QWidget* page = m_draggedPage;
    m_dropped = true;
    drop.setDropAction(Qt::MoveAction);
    drop.accept();
    // Where it was dropped among the tabs; after the last one past them
    QTabWidget& tabs = *watched.tabs;
    moveTo(page, tabs, tabAt(tabs, watched.onBar(drop.position().toPoint())));
    bringToFront(tabs.window(), tabs);
    return true;
}

bool DocumentWindows::tabMenuEvent(const WatchedBar& watched, const QContextMenuEvent& menu) {
    // With the menu key, of the tab in front; with the mouse, of the tab under it
    QTabWidget& tabs = *watched.tabs;
    const int index = menu.reason() == QContextMenuEvent::Keyboard
                          ? tabs.currentIndex()
                          : tabAt(tabs, watched.onBar(menu.pos()));
    if (index < 0) {
        return false;
    }
    showTabMenu(tabs, index, menu.globalPos());
    return true;
}

void DocumentWindows::dragTab(QTabWidget& tabs, int index) {
    QWidget* page = tabs.widget(index);
    QTabBar* bar = tabs.tabBar();
    // Closed while it is dragged: nothing moves
    bool gone = false;
    const QMetaObject::Connection watching =
        connect(page, &QObject::destroyed, this, [this, &gone]() {
            gone = true;
            m_draggedPage = nullptr;
        });

    // The bar stops moving the tab among its tabs, as if the button was released where it was
    // pressed; the tabs in more rows stop showing where it goes, as if the mouse left them and
    // the button was released there
    const QPoint pressPos = m_pressPos;
    m_pressedBar = nullptr;
    m_pressedPage = nullptr;
    PanelTabBar* rows = rowsOf(tabs);
    if (rows != nullptr) {
        const QPoint away(-1, -1);
        QMouseEvent leave(QEvent::MouseMove, away, rows->mapToGlobal(away), Qt::NoButton,
                          Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(rows, &leave);
        QMouseEvent release(QEvent::MouseButtonRelease, away, rows->mapToGlobal(away),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(rows, &release);
    } else {
        QMouseEvent release(QEvent::MouseButtonRelease, pressPos, bar->mapToGlobal(pressPos),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(bar, &release);
    }

    auto* drag = new QDrag(bar);
    auto* data = new QMimeData;
    data->setData(QString::fromLatin1(TAB_MIME), QByteArray());
    drag->setMimeData(data);
    const int at = tabs.indexOf(page);
    if (at >= 0) {
        drag->setPixmap(rows != nullptr ? rows->grab(rows->tabRect(at))
                                        : bar->grab(bar->tabRect(at)));
    }
    m_draggedPage = page;
    m_dropped = false;
    drag->exec(Qt::MoveAction);
    m_draggedPage = nullptr;
    disconnect(watching);
    if (m_dropped || gone) {
        return;  // on a bar of tabs: moved there
    }

    // Dropped elsewhere: a window of its own where the mouse is; alone in one, it goes there
    QTabWidget* from = tabsOf(page);
    if (from == nullptr) {
        return;
    }
    auto* window = qobject_cast<DetachedWindow*>(from->window());
    if (window != nullptr && from->count() == 1) {
        window->move(QCursor::pos() - QPoint(window->width() / 4, TITLE_BAR_GRAB));
        bringToFront(window, *from);
        return;
    }
    detach(page, QCursor::pos());
}

void DocumentWindows::showTabMenu(QTabWidget& tabs, int index, const QPoint& globalPos) {
    QWidget* page = tabs.widget(index);
    // Closed while its menu is open: the menu does nothing
    bool gone = false;
    const QMetaObject::Connection watching =
        connect(page, &QObject::destroyed, this, [&gone]() { gone = true; });
    QMenu menu(tabs.tabBar());
    //: The menu of a tab of a text: it goes to a window of its own. In Polish: &Przenieś do
    //: nowego okna
    QAction* toWindow = menu.addAction(tr("&Move to New Window"));
    // The only tab of a window of its own is in one already
    const bool aloneInOwnWindow = isDetached(page) && tabs.count() == 1;
    toWindow->setEnabled(canDetach(page) && !aloneInOwnWindow);
    //: The menu of a tab in a window of its own: the text goes back to the book window. In
    //: Polish: Przy&wróć do okna książki
    QAction* back = menu.addAction(tr("&Return to Book Window"));
    back->setEnabled(isDetached(page));
    menu.addSeparator();
    //: The menu of a tab: closes it, as its cross does. In Polish: &Zamknij kartę
    QAction* close = menu.addAction(tr("&Close Tab"));

    // The item chosen with the mouse, its access key or a trigger() of its own, which exec()
    // does not return
    QAction* chosen = nullptr;
    connect(&menu, &QMenu::triggered, &menu, [&chosen](QAction* action) { chosen = action; });
    menu.exec(globalPos);
    disconnect(watching);
    if (chosen == nullptr || gone) {
        return;
    }
    if (chosen == toWindow) {
        detach(page);
    } else if (chosen == back) {
        returnToBook(page);
    } else if (chosen == close) {
        if (QTabWidget* in = tabsOf(page)) {
            emit in->tabCloseRequested(in->indexOf(page));
        }
    }
}

} // namespace kalahari::gui
