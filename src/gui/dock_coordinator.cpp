// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file dock_coordinator.cpp
/// @brief Dock widget and panel coordination implementation
///
/// OpenSpec #00038 - Phase 4: Extract Dock/Panel Management from MainWindow

#include "kalahari/gui/dock_coordinator.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/log_panel_sink.h"  // IWYU pragma: keep (Logger::addSink)
#include "kalahari/core/logger.h"
#include "kalahari/core/package_card.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/panel_tabs.h"
#include "kalahari/gui/panels/annotations_panel.h"
#include "kalahari/gui/panels/assistant_panel.h"
#include "kalahari/gui/panels/dashboard_panel.h"
#include "kalahari/gui/panels/figures_panel.h"
#include "kalahari/gui/panels/footnotes_panel.h"
#include "kalahari/gui/panels/log_panel.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/notifications_panel.h"
#include "kalahari/gui/panels/paragraph_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/panels/publishing_text_box.h"
#include "kalahari/gui/panels/repetitions_panel.h"
#include "kalahari/gui/panels/search_panel.h"
#include "kalahari/gui/panels/spelling_panel.h"
#include "kalahari/gui/panels/writing_stats_panel.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/utils/panel_toggle.h"
#include "kalahari/gui/widgets/central_tabs.h"
#include "kalahari/gui/widgets/fitting_scroll_area.h"
#include "kalahari/gui/widgets/info_bar.h"
#include "kalahari/gui/widgets/standalone_info_bar.h"

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QMargins>
#include <QMainWindow>
#include <QPainter>
#include <QRect>
#include <QResizeEvent>
#include <QScreen>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief Width of the Navigator on a small screen, in percent of the screen's width: 200
/// pixels of 911 (1366×768 at 150%), within its minimum and its usual width
constexpr int SMALL_SCREEN_NAVIGATOR_PERCENT = 22;

/// @brief Width of each side column of the layout set anew, in percent of the window's
/// width: 20% | 60% | 20%
constexpr int SIDE_COLUMN_PERCENT = 20;

/// @brief The whole width, in percent
constexpr int PERCENT = 100;

/// @brief The room around the icon, the title and the buttons of a panel's title bar
constexpr QMargins TITLE_MARGINS{utils::SMALL_SPACING, 2, utils::SMALL_SPACING, 2};

/// The setting that the Statistics panel has its place in the saved layout
/// (DockCoordinator::placeStatisticsPanel())
constexpr const char* STATISTICS_PLACED_SETTING = "window.statisticsPanelPlaced";

/// @brief The part of the screen of @p window that windows can take (the screen without the
/// taskbar); empty without a screen
QRect screenArea(const QWidget* window) {
    const QScreen* screen = window->screen();
    return screen != nullptr ? screen->availableGeometry() : QRect();
}

/// @brief Lines of text a panel keeps in a low window: the panels on the right one under
/// another and the Log panel fit a small screen (1366x768 at 150%)
constexpr int PANEL_MINIMUM_LINES = 3;

/// @brief @p panel in a scroll area as large as the panel, for @p dock: in a lower dock its
/// lists get lower first, then the panel scrolls
FittingScrollArea* scrollingPanel(QWidget* panel, QDockWidget* dock) {
    auto* area = new FittingScrollArea(panel, dock);
    area->setMinimumLines(PANEL_MINIMUM_LINES);
    return area;
}

/// @brief The setting that the lower part of the Properties panel (the Paragraph and Styles
/// panel) is folded to its band
constexpr const char* PARAGRAPH_FOLDED_KEY = "panels.paragraphFolded";

/// @brief The setting of the border of the parts of the Properties panel
constexpr const char* PROPERTIES_SPLIT_KEY = "panels.propertiesSplit";

/// How long a message of a command stays in the status bar (ms)
constexpr int STATUS_MESSAGE_MS = 4000;

/// The icon and the buttons of the title bar of a panel (px)
constexpr int TITLE_BAR_ICON = 16;

/// @brief The title on the title bar of a panel: cut with an ellipsis in a narrow panel, and
/// whole in its tooltip then, so a long title ("Paragraph and Styles") does not keep the
/// column of panels wide
class PanelTitleLabel : public QLabel {
public:
    using QLabel::QLabel;

    /// @brief Two letters and the ellipsis
    [[nodiscard]] QSize minimumSizeHint() const override {
        const QSize least = QLabel::minimumSizeHint();
        const int width = fontMetrics().horizontalAdvance(QStringLiteral("Ab\u2026"));
        return {std::min(least.width(), width), least.height()};
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter(this);
        const QRect area = contentsRect();
        const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, area.width());
        style()->drawItemText(&painter, area, static_cast<int>(alignment()), palette(),
                              isEnabled(), shown, foregroundRole());
    }

    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        const bool cut = fontMetrics().horizontalAdvance(text()) > contentsRect().width();
        setToolTip(cut ? text() : QString());
    }
};

} // anonymous namespace

DockCoordinator::DockCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                                 QMainWindow* mainWindow, QObject* parent)
    : QObject(parent), m_mainWindow(mainWindow), m_book(book), m_commands(commands) {
    auto& logger = core::Logger::getInstance();
    logger.debug("DockCoordinator created");
}

DashboardPanel* DockCoordinator::dashboardPanel() const {
    return m_dashboardPanel;
}

void DockCoordinator::setDashboardPanel(DashboardPanel* panel) {
    m_dashboardPanel = panel;  // QPointer accepts raw ptr
}

void DockCoordinator::createDocks() {
    auto& logger = core::Logger::getInstance();
    logger.debug("DockCoordinator: Creating dock widgets");

    // Create central tabbed workspace first
    createCentralWidget();

    // Create dock widgets
    createNavigatorDock();
    createPropertiesDock();
    createParagraphDock();
    createLogDock();
    createSearchDock();
    createAssistantDock();
    createAnnotationsDock();
    createFootnotesDock();
    createFiguresDock();
    createSpellingDock();
    createRepetitionsDock();
    createStatisticsDock();
    createNotificationsDock();

    // Tab right-side docks: Paragraph and Styles next to Properties
    m_mainWindow->tabifyDockWidget(m_propertiesDock, m_paragraphDock);
    m_mainWindow->tabifyDockWidget(m_paragraphDock, m_searchDock);
    m_mainWindow->tabifyDockWidget(m_searchDock, m_assistantDock);
    m_mainWindow->tabifyDockWidget(m_assistantDock, m_annotationsDock);
    m_mainWindow->tabifyDockWidget(m_annotationsDock, m_footnotesDock);
    m_mainWindow->tabifyDockWidget(m_footnotesDock, m_figuresDock);
    m_mainWindow->tabifyDockWidget(m_figuresDock, m_spellingDock);
    m_mainWindow->tabifyDockWidget(m_spellingDock, m_repetitionsDock);
    m_mainWindow->tabifyDockWidget(m_repetitionsDock, m_statisticsDock);
    m_mainWindow->tabifyDockWidget(m_statisticsDock, m_notificationsDock);

    // The Spelling and Grammar panel is closed until opened (View > Panels, Next Spelling or
    // Grammar Issue); then its tab is next to the Annotations tab, which is on top by default.
    // The Repetitions panel likewise (View > Panels, Tools > Word Repetitions), after them, the
    // Footnotes panel (View > Panels, the Panels toolbar), right after Annotations, the panel
    // Images and Tables after it, and the Notifications panel (View > Panels, or the
    // notifications when it is their place)
    m_spellingDock->hide();
    m_repetitionsDock->hide();
    m_footnotesDock->hide();
    m_figuresDock->hide();
    m_notificationsDock->hide();
    m_annotationsDock->raise();

    // A panel on the right shown again: the bar that says they were hidden has done its job
    QList<QDockWidget*> right = rightDocks();
    if (!right.contains(m_paragraphDock)) {
        right.append(m_paragraphDock);
    }
    for (QDockWidget* dock : right) {
        connect(dock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
            if (visible) {
                m_layoutNoticeBar->hide();
            }
        });
        dock->installEventFilter(this);
    }
    // A side dock that its content made wider (larger icons) takes its width back when the
    // content needs less
    m_navigatorDock->installEventFilter(this);
    m_mainWindow->installEventFilter(this);

    // Setup VIEW menu panel actions
    setupViewMenuActions();

    // The tabs of the panels docked one over another: the program's own, with the icons of
    // View > Panels, as the settings say
    m_panelTabs = new PanelTabs(m_commands, m_mainWindow, this);
    m_panelTabs->addPanel(m_navigatorDock, "view.navigator");
    m_panelTabs->addPanel(m_propertiesDock, "view.properties");
    m_panelTabs->addPanel(m_paragraphDock, "view.paragraph");
    m_panelTabs->addPanel(m_logDock, "view.log");
    m_panelTabs->addPanel(m_searchDock, "view.search");
    m_panelTabs->addPanel(m_assistantDock, "view.assistant");
    m_panelTabs->addPanel(m_annotationsDock, "view.annotations");
    m_panelTabs->addPanel(m_footnotesDock, "view.footnotes");
    m_panelTabs->addPanel(m_figuresDock, "view.figures");
    m_panelTabs->addPanel(m_spellingDock, "view.spelling");
    m_panelTabs->addPanel(m_statisticsDock, "view.statistics");
    m_panelTabs->addPanel(m_notificationsDock, "view.notifications");
    m_panelTabs->applySettings();

    // The Paragraph and Styles panel where the settings say
    placeParagraphPanel(false);

    logger.debug("DockCoordinator: Dock widgets created successfully");
}

void DockCoordinator::createCentralWidget() {
    auto& logger = core::Logger::getInstance();
    logger.debug("DockCoordinator: Creating central widget");

    // Create wrapper widget for info bar + tabs
    m_centralWrapper = new QWidget(m_mainWindow);
    QVBoxLayout* centralLayout = new QVBoxLayout(m_centralWrapper);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);

    // Above the text: why the panels on the right are hidden on a small screen (hidden until
    // then)
    m_layoutNoticeBar = new InfoBar(m_centralWrapper);
    m_layoutNoticeBar->setMessage(
        tr("The screen is small, so the panels on the right are hidden. "
           "View > Panels shows them again."));
    m_layoutNoticeBar->setActionText(tr("Show Panels"));
    m_layoutNoticeBar->setActionToolTip(tr("Show the panels on the right"));
    m_layoutNoticeBar->hide();
    centralLayout->addWidget(m_layoutNoticeBar);
    connect(m_layoutNoticeBar, &InfoBar::actionClicked, this, &DockCoordinator::showRightPanels);
    connect(m_layoutNoticeBar, &InfoBar::dismissed, m_layoutNoticeBar, &QWidget::hide);

    // Create central tabbed workspace: one row of tabs, or more as the settings say
    auto* centralTabs = new CentralTabs(m_centralWrapper);
    m_centralTabs = centralTabs;
    m_centralTabs->setTabsClosable(true);
    m_centralTabs->setMovable(true);
    m_centralTabs->setDocumentMode(true);
    centralTabs->applySettings();
    centralLayout->addWidget(m_centralTabs, 1);  // Stretch factor 1 to fill space
    // The texts of the tabs, also in the windows of their own, with the commands of the window
    DocumentWindows::of(*m_centralTabs).setCommands(m_commands);

    // Create standalone info bar at BOTTOM (hidden by default)
    m_standaloneInfoBar = new StandaloneInfoBar(m_centralWrapper);
    m_standaloneInfoBar->hide();
    centralLayout->addWidget(m_standaloneInfoBar);

    // Connect info bar signals
    connect(m_standaloneInfoBar, &StandaloneInfoBar::addToProjectClicked,
            this, &DockCoordinator::addToProjectRequested);
    connect(m_standaloneInfoBar, &StandaloneInfoBar::dismissed,
            this, &DockCoordinator::infoBarDismissed);
    connect(m_standaloneInfoBar, &StandaloneInfoBar::dismissed,
            m_standaloneInfoBar, &QWidget::hide);

    m_mainWindow->setCentralWidget(m_centralWrapper);

    // Add Dashboard as first tab (default at startup, closable). clang-analyzer takes the
    // shared reference count of the QPointer for a use after free.
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDelete)
    m_dashboardPanel = new DashboardPanel(m_commands, m_mainWindow);
    auto& artProvider = core::ArtProvider::getInstance();
    const QIcon dashboardIcon = artProvider.getIcon("view.dashboard");
    const int dashboardIndex = m_centralTabs->addTab(m_dashboardPanel, dashboardIcon,
                                                     QObject::tr("Dashboard"));
    m_dashboardPanel->setProperty("tabIconId", "view.dashboard");
    m_centralTabs->setCurrentIndex(dashboardIndex);

    // Connect Dashboard recent book signal
    connect(m_dashboardPanel, &DashboardPanel::openRecentBookRequested,
            this, &DockCoordinator::openRecentBookRequested);

    // Connect tab close signal
    connect(m_centralTabs, &QTabWidget::tabCloseRequested, this, [this](int index) {
        auto& logger = core::Logger::getInstance();
        QWidget* widget = m_centralTabs->widget(index);

        // Check if this is the Dashboard panel being closed
        // Note: m_dashboardPanel is QPointer - auto-nulls when widget is deleted
        if (widget == m_dashboardPanel) {
            emit dashboardClosed();
            logger.debug("DockCoordinator: Dashboard panel closed (QPointer will auto-null)");
        }

        // Emit signal for MainWindow to handle (unsaved changes check, etc.)
        emit tabCloseRequested(index);

        logger.debug("DockCoordinator: Tab close requested at index {}", index);
    });

    // Connect current tab changed signal
    connect(m_centralTabs, &QTabWidget::currentChanged,
            this, &DockCoordinator::currentTabChanged);

    logger.debug("DockCoordinator: Central widget created");
}

void DockCoordinator::createNavigatorDock() {
    auto& logger = core::Logger::getInstance();

    m_navigatorPanel = new NavigatorPanel(m_book, m_mainWindow);
    m_navigatorDock = new QDockWidget(QObject::tr("Navigator"), m_mainWindow);
    m_navigatorDock->setWidget(m_navigatorPanel);
    m_navigatorDock->setObjectName("NavigatorDock");  // Required for saveState!
    setupDockTitleBar(m_navigatorDock, "view.navigator", QObject::tr("Navigator"));
    m_mainWindow->addDockWidget(Qt::LeftDockWidgetArea, m_navigatorDock);

    // Connect Navigator element selection signal
    connect(m_navigatorPanel, &NavigatorPanel::elementSelected,
            this, &DockCoordinator::navigatorElementSelected);

    // Connect Navigator Move to Start and Move to End
    connect(m_navigatorPanel, &NavigatorPanel::elementMoved,
            this, &DockCoordinator::elementMoved);

    // Connect Navigator context menu signals
    connect(m_navigatorPanel, &NavigatorPanel::requestRename,
            this, &DockCoordinator::navigatorRequestRename);
    connect(m_navigatorPanel, &NavigatorPanel::requestDelete,
            this, &DockCoordinator::navigatorRequestDelete);
    connect(m_navigatorPanel, &NavigatorPanel::requestMoveElement,
            this, &DockCoordinator::navigatorRequestMove);
    connect(m_navigatorPanel, &NavigatorPanel::requestProperties,
            this, &DockCoordinator::navigatorRequestProperties);
    connect(m_navigatorPanel, &NavigatorPanel::requestSectionProperties,
            this, &DockCoordinator::navigatorRequestSectionProperties);
    connect(m_navigatorPanel, &NavigatorPanel::requestPartProperties,
            this, &DockCoordinator::navigatorRequestPartProperties);

    // The Properties command, Alt+Enter and a material chosen bring the panel to the front;
    // choosing another element only fills it, so a panel on top of the same tab group
    // (Annotations) stays there
    connect(m_navigatorPanel, &NavigatorPanel::requestPropertiesPanel, this, [this]() {
        m_propertiesDock->show();
        m_propertiesDock->raise();
    });
    // Alt+Enter: the keys go to the first field of the panel
    connect(m_navigatorPanel, &NavigatorPanel::requestPropertiesFocus, this,
            [this]() { m_propertiesPanel->focusFirstField(); });
    // The node of a series: its name and its volumes
    connect(m_navigatorPanel, &NavigatorPanel::requestSeriesProperties, this,
            [this]() { m_propertiesPanel->showSeriesProperties(); });

    logger.debug("DockCoordinator: Navigator dock created");
}

void DockCoordinator::createPropertiesDock() {
    auto& logger = core::Logger::getInstance();

    m_propertiesPanel = new PropertiesPanel(m_book, m_mainWindow);
    m_propertiesDock = new QDockWidget(QObject::tr("Properties"), m_mainWindow);
    m_propertiesDock->setObjectName("PropertiesDock");

    // Its own part and, when the settings put it there, the Paragraph and Styles panel under
    // it (placeParagraphPanel()), each scrolling by itself
    m_propertiesSplitter = new QSplitter(Qt::Vertical, m_propertiesDock);
    m_propertiesSplitter->setObjectName(QStringLiteral("propertiesSplitter"));
    m_propertiesSplitter->setChildrenCollapsible(false);
    m_propertiesSplitter->addWidget(scrollingPanel(m_propertiesPanel, m_propertiesDock));
    m_propertiesParagraph = new ParagraphPanel(m_commands, m_mainWindow);
    m_propertiesParagraph->setObjectName(QStringLiteral("propertiesParagraphPanel"));
    m_propertiesParagraph->setFoldable(true);
    m_propertiesParagraph->setFolded(
        core::SettingsManager::getInstance().get<bool>(PARAGRAPH_FOLDED_KEY, false));
    m_propertiesParagraphArea = scrollingPanel(m_propertiesParagraph, m_propertiesDock);
    m_propertiesSplitter->addWidget(m_propertiesParagraphArea);
    m_propertiesSplitter->setStretchFactor(0, 1);
    m_propertiesSplitter->setStretchFactor(1, 1);
    m_propertiesParagraphArea->hide();
    m_propertiesDock->setWidget(m_propertiesSplitter);

    setupDockTitleBar(m_propertiesDock, "view.properties", QObject::tr("Properties"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_propertiesDock);

    // The border of the parts where the writer puts it, kept while the lower part is unfolded
    connect(m_propertiesSplitter, &QSplitter::splitterMoved, this, [this]() {
        if (!m_propertiesParagraph->isFolded()) {
            core::SettingsManager::getInstance().setBinary(PROPERTIES_SPLIT_KEY,
                                                           m_propertiesSplitter->saveState());
        }
    });
    connect(m_propertiesParagraph, &ParagraphPanel::foldedChanged, this, [this](bool folded) {
        core::SettingsManager::getInstance().set<bool>(PARAGRAPH_FOLDED_KEY, folded);
        applyParagraphFold();
        updateParagraphAction();
    });

    // Connect PropertiesPanel status change to coordinator
    connect(m_propertiesPanel, &PropertiesPanel::chapterStatusChanged,
            this, &DockCoordinator::chapterStatusChanged);
    connect(m_propertiesPanel, &PropertiesPanel::chapterFirstPageChanged,
            this, &DockCoordinator::chapterFirstPageChanged);

    logger.debug("DockCoordinator: Properties dock created");
}

void DockCoordinator::createParagraphDock() {
    m_paragraphPanel = new ParagraphPanel(m_commands, m_mainWindow);
    m_paragraphDock = new QDockWidget(tr("Paragraph and Styles"), m_mainWindow);
    m_paragraphDock->setWidget(scrollingPanel(m_paragraphPanel, m_paragraphDock));
    m_paragraphDock->setObjectName("ParagraphDock");
    setupDockTitleBar(m_paragraphDock, "view.paragraph", tr("Paragraph and Styles"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_paragraphDock);

    core::Logger::getInstance().debug("DockCoordinator: Paragraph and Styles dock created");
}

bool DockCoordinator::paragraphInProperties() {
    return core::SettingsManager::getInstance().get<std::string>(
               PARAGRAPH_PLACE_KEY, PARAGRAPH_IN_PANEL) == PARAGRAPH_IN_PROPERTIES;
}

void DockCoordinator::placeParagraphPanel(bool moved) {
    const bool inProperties = paragraphInProperties();
    // Moved, it opens in its new place when it was open in the other one: one closed (also by
    // the program, on a small screen) stays closed, as in a window opened after
    const bool opens =
        moved && (inProperties ? utils::isPanelOpen(m_paragraphDock)
                               : utils::isPanelOpen(m_propertiesDock) &&
                                     !m_propertiesParagraph->isFolded());
    m_propertiesParagraphArea->setVisible(inProperties);
    // The text goes with the panel to its place
    const ParagraphPanel* other = inProperties ? m_paragraphPanel : m_propertiesParagraph;
    if (other->editor() != nullptr) {
        setParagraphEditor(other->editor());
    }
    if (inProperties) {
        m_paragraphDock->hide();
        if (opens) {
            m_propertiesParagraph->setFolded(false);
            m_propertiesDock->show();
            m_propertiesDock->raise();
        }
        applyParagraphFold();
    } else if (opens) {
        m_paragraphDock->show();
        m_paragraphDock->raise();
    }
    updateParagraphAction();
}

void DockCoordinator::setParagraphEditor(editor::BookEditor* editor) {
    // The panel in its place follows the text; the one in the other place follows none, so
    // that it shows nothing old when it comes back
    const bool inProperties = paragraphInProperties();
    (inProperties ? m_paragraphPanel : m_propertiesParagraph)->setEditor(nullptr);
    (inProperties ? m_propertiesParagraph : m_paragraphPanel)->setEditor(editor);
}

void DockCoordinator::applyParagraphFold() {
    if (m_propertiesParagraph->isFolded()) {
        // The band alone; the rest of the height for the properties
        m_propertiesParagraphArea->setMaximumHeight(
            m_propertiesParagraphArea->sizeHint().height());
        return;
    }
    m_propertiesParagraphArea->setMaximumHeight(QWIDGETSIZE_MAX);
    const QByteArray split =
        core::SettingsManager::getInstance().getBinary(PROPERTIES_SPLIT_KEY);
    if (split.isEmpty() || !m_propertiesSplitter->restoreState(split)) {
        const int half = m_propertiesSplitter->height() / 2;
        m_propertiesSplitter->setSizes({half, half});
    }
}

bool DockCoordinator::isParagraphOpen() const {
    if (paragraphInProperties()) {
        return utils::isPanelOpen(m_propertiesDock) && !m_propertiesParagraph->isFolded();
    }
    return utils::isPanelOpen(m_paragraphDock);
}

void DockCoordinator::toggleParagraph() {
    if (!paragraphInProperties()) {
        utils::togglePanel(m_paragraphDock);
        return;
    }
    if (isParagraphOpen() && utils::isPanelOnTop(m_propertiesDock)) {
        m_propertiesParagraph->setFolded(true);
        return;
    }
    m_propertiesParagraph->setFolded(false);
    m_propertiesDock->show();
    m_propertiesDock->raise();
}

void DockCoordinator::updateParagraphAction() {
    if (m_viewParagraphAction != nullptr) {
        m_viewParagraphAction->setChecked(isParagraphOpen());
    }
}

void DockCoordinator::createLogDock() {
    auto& logger = core::Logger::getInstance();

    // At startup, diagnostic mode is always false
    m_logPanel = new LogPanel(m_mainWindow, false);
    m_logDock = new QDockWidget(QObject::tr("Log"), m_mainWindow);
    m_logDock->setWidget(scrollingPanel(m_logPanel, m_logDock));
    m_logDock->setObjectName("LogDock");
    setupDockTitleBar(m_logDock, "view.log", QObject::tr("Log"));
    m_mainWindow->addDockWidget(Qt::BottomDockWidgetArea, m_logDock);

    // Register LogPanel's sink with spdlog logger
    core::Logger::getInstance().addSink(m_logPanel->getSink());

    // Connect LogPanel's Options button to open Settings Dialog
    connect(m_logPanel, &LogPanel::openSettingsRequested,
            this, &DockCoordinator::openSettingsRequested);

    // Hide log panel by default in normal mode
    m_logDock->hide();

    logger.debug("DockCoordinator: Log dock created");
}

void DockCoordinator::createSearchDock() {
    auto& logger = core::Logger::getInstance();

    m_searchPanel = new SearchPanel(m_mainWindow);
    m_searchDock = new QDockWidget(QObject::tr("Search"), m_mainWindow);
    m_searchDock->setWidget(scrollingPanel(m_searchPanel, m_searchDock));
    m_searchDock->setObjectName("SearchDock");
    setupDockTitleBar(m_searchDock, "view.search", QObject::tr("Search"));
    // The colors of the hits, as the gear of the find bar
    //: The gear of the Search panel: Settings > Editor > Colors. In Polish: Kolory znalezionych
    //: wystąpień
    addSettingsButton(m_searchDock, QString::fromLatin1(SettingsDialog::EDITOR_COLORS_PAGE),
                      tr("Colors of the Search Hits"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_searchDock);

    logger.debug("DockCoordinator: Search dock created");
}

void DockCoordinator::createAssistantDock() {
    auto& logger = core::Logger::getInstance();

    m_assistantPanel = new AssistantPanel(m_mainWindow);
    m_assistantDock = new QDockWidget(QObject::tr("Assistant"), m_mainWindow);
    m_assistantDock->setWidget(scrollingPanel(m_assistantPanel, m_assistantDock));
    m_assistantDock->setObjectName("AssistantDock");
    setupDockTitleBar(m_assistantDock, "view.assistant", QObject::tr("Assistant"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_assistantDock);

    logger.debug("DockCoordinator: Assistant dock created");
}

void DockCoordinator::createAnnotationsDock() {
    auto& logger = core::Logger::getInstance();

    m_annotationsPanel = new AnnotationsPanel(m_commands, m_mainWindow);
    m_annotationsDock = new QDockWidget(QObject::tr("Annotations"), m_mainWindow);
    m_annotationsDock->setWidget(scrollingPanel(m_annotationsPanel, m_annotationsDock));
    m_annotationsDock->setObjectName("AnnotationsDock");
    setupDockTitleBar(m_annotationsDock, "view.annotations", QObject::tr("Annotations"));
    addSettingsButton(m_annotationsDock, QString::fromLatin1(SettingsDialog::ANNOTATIONS_PAGE),
                      tr("Annotation Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_annotationsDock);

    logger.debug("DockCoordinator: Annotations dock created");
}

void DockCoordinator::createSpellingDock() {
    auto& logger = core::Logger::getInstance();

    m_spellingPanel = new SpellingPanel(m_mainWindow);
    m_spellingDock = new QDockWidget(tr("Spelling and Grammar"), m_mainWindow);
    m_spellingDock->setWidget(scrollingPanel(m_spellingPanel, m_spellingDock));
    m_spellingDock->setObjectName("SpellingDock");
    setupDockTitleBar(m_spellingDock, "view.spelling", tr("Spelling and Grammar"));
    // Its options and the colors of the issues are on the Spelling page
    addSettingsButton(m_spellingDock, QString::fromLatin1(SettingsDialog::SPELLING_PAGE),
                      tr("Spelling and Grammar Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_spellingDock);

    logger.debug("DockCoordinator: Spelling dock created");
}

void DockCoordinator::createFootnotesDock() {
    m_footnotesPanel = new FootnotesPanel(m_commands, m_mainWindow);
    //: The title of the Footnotes panel. In Polish: Przypisy
    m_footnotesDock = new QDockWidget(tr("Footnotes"), m_mainWindow);
    m_footnotesDock->setWidget(m_footnotesPanel);
    m_footnotesDock->setObjectName("FootnotesDock");
    setupDockTitleBar(m_footnotesDock, "view.footnotes", tr("Footnotes"));
    // The cards of the panel are set in Settings > Editor > Writing, group Footnotes and Endnotes
    //: The tooltip of the gear of the Footnotes panel. In Polish: Ustawienia przypisów
    addSettingsButton(m_footnotesDock, QString::fromLatin1(SettingsDialog::FOOTNOTES_PAGE),
                      tr("Footnote Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_footnotesDock);
    core::Logger::getInstance().debug("DockCoordinator: Footnotes dock created");
}

void DockCoordinator::createFiguresDock() {
    m_figuresPanel = new FiguresPanel(m_mainWindow);
    //: The title of the panel of the images and the tables of a text or the book. In Polish:
    //: Obrazy i tabele
    m_figuresDock = new QDockWidget(tr("Images and Tables"), m_mainWindow);
    m_figuresDock->setWidget(m_figuresPanel);
    m_figuresDock->setObjectName("FiguresDock");
    setupDockTitleBar(m_figuresDock, "view.figures", tr("Images and Tables"));
    // The cards of the panel are set in Settings > Editor > Images, group of the panel
    //: The tooltip of the gear of the panel Images and Tables. In Polish: Ustawienia obrazów
    addSettingsButton(m_figuresDock, QString::fromLatin1(SettingsDialog::FIGURES_PANEL_PAGE),
                      tr("Image Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_figuresDock);
    core::Logger::getInstance().debug("DockCoordinator: Images and Tables dock created");
}

void DockCoordinator::createRepetitionsDock() {
    auto& logger = core::Logger::getInstance();

    m_repetitionsPanel = new RepetitionsPanel(m_mainWindow);
    //: The panel of the words that come back too close. In Polish: Powtórzenia
    m_repetitionsDock = new QDockWidget(tr("Repetitions"), m_mainWindow);
    m_repetitionsDock->setWidget(scrollingPanel(m_repetitionsPanel, m_repetitionsDock));
    m_repetitionsDock->setObjectName("RepetitionsDock");
    setupDockTitleBar(m_repetitionsDock, "view.repetitionsPanel", tr("Repetitions"));
    // What counts as a repetition, the skipped words and the marks are on the Repetitions page
    //: The tooltip of the gear of the Repetitions panel. In Polish: Ustawienia powtórzeń
    addSettingsButton(m_repetitionsDock, QString::fromLatin1(SettingsDialog::REPETITIONS_PAGE),
                      tr("Repetition Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_repetitionsDock);

    logger.debug("DockCoordinator: Repetitions dock created");
}

void DockCoordinator::createStatisticsDock() {
    m_statisticsPanel = new WritingStatsPanel(m_mainWindow);
    m_statisticsDock = new QDockWidget(tr("Statistics"), m_mainWindow);
    // The box of the text pasted stays in view under the panel, which may scroll
    auto* body = new QWidget(m_statisticsDock);
    auto* column = new QVBoxLayout(body);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(scrollingPanel(m_statisticsPanel, m_statisticsDock), 1);
    column->addWidget(m_statisticsPanel->takeFooter());
    m_statisticsDock->setWidget(body);
    m_statisticsDock->setObjectName("StatisticsDock");
    setupDockTitleBar(m_statisticsDock, "view.statistics", tr("Statistics"));
    // What it shows, its colors and the statistics bar are on the pages of Statistics and Goals
    addSettingsButton(m_statisticsDock, QString::fromLatin1(SettingsDialog::STATS_BAR_PAGE),
                      tr("Statistics Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_statisticsDock);

    core::Logger::getInstance().debug("DockCoordinator: Statistics dock created");
}

void DockCoordinator::createNotificationsDock() {
    m_notificationsPanel = new NotificationsPanel(m_mainWindow);
    //: The panel of the notifications of the session. In Polish: Powiadomienia
    m_notificationsDock = new QDockWidget(tr("Notifications"), m_mainWindow);
    m_notificationsDock->setWidget(scrollingPanel(m_notificationsPanel, m_notificationsDock));
    m_notificationsDock->setObjectName("NotificationsDock");
    setupDockTitleBar(m_notificationsDock, "view.notifications", tr("Notifications"));
    // Where the notifications show and their colors are on the Notifications page, as the gear
    // of their bar says
    //: The gear of the Notifications panel. In Polish: Ustawienia powiadomień
    addSettingsButton(m_notificationsDock,
                      QString::fromLatin1(SettingsDialog::NOTIFICATIONS_PAGE),
                      tr("Notification Settings"));
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_notificationsDock);

    core::Logger::getInstance().debug("DockCoordinator: Notifications dock created");
}

void DockCoordinator::placeStatisticsPanel(bool savedLayout) {
    auto& settings = core::SettingsManager::getInstance();
    if (settings.get<bool>(STATISTICS_PLACED_SETTING, false)) {
        return;
    }
    settings.set<bool>(STATISTICS_PLACED_SETTING, true);
    if (!savedLayout || m_statisticsDock == nullptr || m_annotationsDock == nullptr) {
        return;
    }
    if (!m_annotationsDock->isFloating() &&
        m_mainWindow->dockWidgetArea(m_annotationsDock) != Qt::NoDockWidgetArea &&
        !m_mainWindow->tabifiedDockWidgets(m_annotationsDock).contains(m_statisticsDock)) {
        m_mainWindow->tabifyDockWidget(m_annotationsDock, m_statisticsDock);
        m_annotationsDock->raise();
    }
    m_statisticsDock->setVisible(!m_annotationsDock->isHidden());
    core::Logger::getInstance().info(
        "DockCoordinator: the Statistics panel placed after Annotations in a saved layout ({})",
        m_statisticsDock->isHidden() ? "closed" : "open");
}

QToolButton* DockCoordinator::addTitleBarButton(QDockWidget* dock, const QString& iconId,
                                                const QString& toolTip) {
    auto* row = dock->titleBarWidget()->findChild<QWidget*>(QString::fromLatin1(TITLE_ROW));
    auto* layout = qobject_cast<QHBoxLayout*>(row->layout());

    QToolButton* button = titleBarButton(row, iconId, toolTip);

    // Before the Float and Close buttons, which end the title bar
    int index = layout->count();
    for (int i = 0; i < layout->count(); ++i) {
        const QWidget* widget = layout->itemAt(i)->widget();
        const QString id = widget != nullptr ? widget->property("iconId").toString() : QString();
        if (id == QLatin1String("dock.float") || id == QLatin1String("dock.close")) {
            index = i;
            break;
        }
    }
    layout->insertWidget(index, button);
    return button;
}

QToolButton* DockCoordinator::titleBarButton(QWidget* row, const QString& iconId,
                                             const QString& toolTip) {
    auto* button = new QToolButton(row);
    button->setAutoRaise(true);
    button->setIcon(core::ArtProvider::getInstance().getIcon(iconId));
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);  // it shows an icon only
    button->setFixedSize(TITLE_BAR_ICON, TITLE_BAR_ICON);
    button->setProperty("iconId", iconId);  // Store for theme refresh
    m_dockToolButtons.append(button);
    return button;
}

void DockCoordinator::addSettingsButton(QDockWidget* dock, const QString& page,
                                        const QString& toolTip) {
    QToolButton* button = addTitleBarButton(dock, "dock.settings", toolTip);
    connect(button, &QToolButton::clicked, this,
            [this, page]() { emit settingsPageRequested(page); });
}

void DockCoordinator::setupDockTitleBar(QDockWidget* dock, const QString& iconId, const QString& title) {
    auto& artProvider = core::ArtProvider::getInstance();

    // Create custom title bar widget: its row, with room above it for the tabs of the panel's
    // group when the settings put them there (PanelTabs)
    QWidget* titleBar = new QWidget(dock);
    auto* titleLayout = new QVBoxLayout(titleBar);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(0);
    QWidget* row = new QWidget(titleBar);
    row->setObjectName(QString::fromLatin1(TITLE_ROW));
    titleLayout->addWidget(row);
    QHBoxLayout* layout = new QHBoxLayout(row);
    layout->setContentsMargins(TITLE_MARGINS);
    layout->setSpacing(4);

    // Icon label (16x16 for title bar)
    QLabel* iconLabel = new QLabel(row);
    const QIcon icon = artProvider.getIcon(iconId);
    iconLabel->setPixmap(icon.pixmap(TITLE_BAR_ICON, TITLE_BAR_ICON));
    iconLabel->setFixedSize(TITLE_BAR_ICON, TITLE_BAR_ICON);
    iconLabel->setProperty("iconId", iconId);  // Store icon ID for theme refresh
    layout->addWidget(iconLabel);

    // Store reference for theme refresh
    m_dockIconLabels.append(iconLabel);

    // Title label
    QLabel* titleLabel = new PanelTitleLabel(title, row);
    titleLabel->setStyleSheet("font-weight: bold;");
    layout->addWidget(titleLabel);

    // Stretch to push buttons to the right
    layout->addStretch();

    // Float button (if dock is floatable)
    const QDockWidget::DockWidgetFeatures features = dock->features();
    if (features.testFlag(QDockWidget::DockWidgetFloatable)) {
        QToolButton* floatButton =
            titleBarButton(row, QStringLiteral("dock.float"), QObject::tr("Float"));
        QObject::connect(floatButton, &QToolButton::clicked, dock, [dock]() {
            dock->setFloating(!dock->isFloating());
        });
        layout->addWidget(floatButton);
    }

    // Close button (if dock is closable)
    if (features.testFlag(QDockWidget::DockWidgetClosable)) {
        QToolButton* closeButton =
            titleBarButton(row, QStringLiteral("dock.close"), QObject::tr("Close"));
        QObject::connect(closeButton, &QToolButton::clicked, dock, &QDockWidget::close);
        layout->addWidget(closeButton);
    }

    dock->setTitleBarWidget(titleBar);
}

void DockCoordinator::refreshTabIcons() {
    if (m_centralTabs == nullptr) {
        return;
    }
    auto& artProvider = core::ArtProvider::getInstance();
    // Those of the windows of their own too
    for (QWidget* page : DocumentWindows::of(*m_centralTabs).pages()) {
        const QString iconId = page->property("tabIconId").toString();
        // A chapter of a kind the program does not have: the icon on the book's card of its
        // package
        const QString package = page->property("tabIconPackage").toString();
        const core::PackageCard* card =
            package.isEmpty() ? nullptr
                              : m_book.packageCard(package);
        if (!iconId.isEmpty()) {
            DocumentWindows::setTabIcon(page, artProvider.getPackageIcon(iconId, card));
        }
    }
}

void DockCoordinator::refreshDockIcons() {
    auto& artProvider = core::ArtProvider::getInstance();
    auto& logger = core::Logger::getInstance();

    int refreshedCount = 0;

    // Refresh icon labels (panel icons)
    for (QLabel* label : m_dockIconLabels) {
        if (label != nullptr) {
            const QString iconId = label->property("iconId").toString();
            if (!iconId.isEmpty()) {
                label->setPixmap(
                    artProvider.getIcon(iconId).pixmap(TITLE_BAR_ICON, TITLE_BAR_ICON));
                ++refreshedCount;
            }
        }
    }

    // Refresh tool buttons (float/close buttons)
    for (QToolButton* button : m_dockToolButtons) {
        if (button != nullptr) {
            const QString iconId = button->property("iconId").toString();
            if (!iconId.isEmpty()) {
                button->setIcon(artProvider.getIcon(iconId));
                ++refreshedCount;
            }
        }
    }

    logger.debug("DockCoordinator: Refreshed {} dock title bar icons", refreshedCount);
}

void DockCoordinator::setupViewMenuActions() {
    // Connect panel toggle commands to dock widgets
    connectPanelCommand("view.navigator", m_navigatorDock);
    connectPanelCommand("view.properties", m_propertiesDock);
    connectPanelCommand("view.log", m_logDock);
    connectPanelCommand("view.search", m_searchDock);
    connectPanelCommand("view.assistant", m_assistantDock);
    connectPanelCommand("view.annotations", m_annotationsDock);
    connectPanelCommand("view.footnotes", m_footnotesDock);
    connectPanelCommand("view.figures", m_figuresDock);
    connectPanelCommand("view.spelling", m_spellingDock);
    connectPanelCommand("view.repetitionsPanel", m_repetitionsDock);
    connectPanelCommand("view.statistics", m_statisticsDock);
    connectPanelCommand("view.notifications", m_notificationsDock);

    // Paragraph and Styles: a panel of its own or the lower part of Properties
    auto& registry = m_commands;
    if (Command* command = registry.getCommand("view.paragraph")) {
        command->execute = [this]() { toggleParagraph(); };
        command->isChecked = [this]() { return isParagraphOpen(); };
        registry.updateActionState("view.paragraph");
    }
    connectLinkPoint();

    // The panel toggles of the View > Panels submenu (built by MenuBuilder from the
    // commands) follow the docks' visibility
    m_viewNavigatorAction = createPanelAction("view.navigator", m_navigatorDock);
    m_viewPropertiesAction = createPanelAction("view.properties", m_propertiesDock);
    m_viewLogAction = createPanelAction("view.log", m_logDock);
    m_viewSearchAction = createPanelAction("view.search", m_searchDock);
    m_viewAssistantAction = createPanelAction("view.assistant", m_assistantDock);
    m_viewAnnotationsAction = createPanelAction("view.annotations", m_annotationsDock);
    m_viewFootnotesAction = createPanelAction("view.footnotes", m_footnotesDock);
    m_viewFiguresAction = createPanelAction("view.figures", m_figuresDock);
    m_viewSpellingAction = createPanelAction("view.spelling", m_spellingDock);
    m_viewRepetitionsAction = createPanelAction("view.repetitionsPanel", m_repetitionsDock);
    m_viewStatisticsAction = createPanelAction("view.statistics", m_statisticsDock);
    m_viewNotificationsAction = createPanelAction("view.notifications", m_notificationsDock);
    m_viewParagraphAction = registry.getAction(std::string("view.paragraph"));
    if (m_viewParagraphAction != nullptr) {
        m_viewParagraphAction->setCheckable(true);
        for (QDockWidget* dock : {m_paragraphDock, m_propertiesDock}) {
            connect(dock, &QDockWidget::visibilityChanged, this,
                    &DockCoordinator::updateParagraphAction);
        }
        updateParagraphAction();
    }
}

void DockCoordinator::connectLinkPoint() {
    Command* link = m_commands.getCommand("tools.publishing.linkPoint");
    if (link == nullptr) {
        return;
    }
    link->execute = [this]() {
        // The points of the version on the card For Publishers in front
        auto* card = qobject_cast<PublishingCardPanel*>(
            DocumentWindows::of(*m_centralTabs).frontPage());
        PublishingTextBox* box = card != nullptr ? card->textBox() : nullptr;
        if (box == nullptr || box->elementId().isEmpty() || box->points().isEmpty()) {
            //: Ctrl+Shift+D (Link to a Point) when the text in front has no points of a
            //: template. In Polish: Tekst na wierzchu nie ma punktów szablonu.
            m_mainWindow->statusBar()->showMessage(
                tr("The text in front has no template points."), STATUS_MESSAGE_MS);
            return;
        }
        box->showLinkMenu();  // without a selection the status bar says why
    };
    m_commands.updateActionState("tools.publishing.linkPoint");
}

void DockCoordinator::connectPanelCommand(const std::string& cmdId, QDockWidget* dock) {
    auto& registry = m_commands;
    Command* cmd = registry.getCommand(cmdId);
    if (cmd != nullptr) {
        // The command opens a closed panel on top, brings one under another tab on top and
        // closes the one on top
        cmd->execute = [dock]() {
            utils::togglePanel(dock);
        };
        // Checked while the panel is open, also with its tab under another panel's
        cmd->isChecked = [dock]() {
            return utils::isPanelOpen(dock);
        };
        // The action may already exist (disabled, since it had no callback yet)
        registry.updateActionState(cmdId);
    }
}

QAction* DockCoordinator::createPanelAction(const std::string& cmdId, QDockWidget* dock) {
    auto& logger = core::Logger::getInstance();
    auto& registry = m_commands;

    // Get action from CommandRegistry (single source of truth)
    // Action is already configured with icon, shortcut, checkable state from command
    QAction* action = registry.getAction(cmdId);
    if (action == nullptr) {
        logger.warn("DockCoordinator: Action not found for command: {}", cmdId);
        return nullptr;
    }

    // Checked while the panel is open. action->triggered is already connected to
    // executeCommand in CommandRegistry, which runs cmd->execute (set in
    // connectPanelCommand) to open or close the panel.
    utils::followPanel(action, dock);

    return action;
}

void DockCoordinator::resetLayout(bool diagnosticMode, bool devMode) {
    auto& logger = core::Logger::getInstance();
    logger.info("DockCoordinator: Resetting dock layout to default");

    // Remove all docks
    m_mainWindow->removeDockWidget(m_navigatorDock);
    m_mainWindow->removeDockWidget(m_propertiesDock);
    m_mainWindow->removeDockWidget(m_logDock);
    m_mainWindow->removeDockWidget(m_searchDock);
    m_mainWindow->removeDockWidget(m_assistantDock);
    m_mainWindow->removeDockWidget(m_annotationsDock);
    m_mainWindow->removeDockWidget(m_footnotesDock);
    m_mainWindow->removeDockWidget(m_figuresDock);
    m_mainWindow->removeDockWidget(m_spellingDock);
    m_mainWindow->removeDockWidget(m_repetitionsDock);
    m_mainWindow->removeDockWidget(m_paragraphDock);
    m_mainWindow->removeDockWidget(m_statisticsDock);
    m_mainWindow->removeDockWidget(m_notificationsDock);

    // Re-add in default layout
    m_mainWindow->addDockWidget(Qt::LeftDockWidgetArea, m_navigatorDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_propertiesDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_paragraphDock);
    m_mainWindow->addDockWidget(Qt::BottomDockWidgetArea, m_logDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_searchDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_assistantDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_annotationsDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_footnotesDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_figuresDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_spellingDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_repetitionsDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_statisticsDock);
    m_mainWindow->addDockWidget(Qt::RightDockWidgetArea, m_notificationsDock);

    // Tab right-side docks
    m_mainWindow->tabifyDockWidget(m_propertiesDock, m_paragraphDock);
    m_mainWindow->tabifyDockWidget(m_paragraphDock, m_searchDock);
    m_mainWindow->tabifyDockWidget(m_searchDock, m_assistantDock);
    m_mainWindow->tabifyDockWidget(m_assistantDock, m_annotationsDock);
    m_mainWindow->tabifyDockWidget(m_annotationsDock, m_footnotesDock);
    m_mainWindow->tabifyDockWidget(m_footnotesDock, m_figuresDock);
    m_mainWindow->tabifyDockWidget(m_figuresDock, m_spellingDock);
    m_mainWindow->tabifyDockWidget(m_spellingDock, m_repetitionsDock);
    m_mainWindow->tabifyDockWidget(m_repetitionsDock, m_statisticsDock);
    m_mainWindow->tabifyDockWidget(m_statisticsDock, m_notificationsDock);

    // Show docks (LogDock only in diagnostic/dev mode; the Spelling and Grammar panel and the
    // Repetitions and Notifications panels only when opened; Paragraph and Styles unfolded where
    // the settings put it)
    m_navigatorDock->show();
    m_propertiesDock->show();
    m_paragraphDock->setVisible(!paragraphInProperties());
    m_propertiesParagraph->setFolded(false);
    placeParagraphPanel(false);
    m_logDock->setVisible(diagnosticMode || devMode);
    m_searchDock->show();
    m_assistantDock->show();
    m_annotationsDock->show();
    m_spellingDock->hide();
    m_repetitionsDock->hide();
    m_footnotesDock->hide();
    m_figuresDock->hide();
    m_statisticsDock->show();
    m_notificationsDock->hide();

    // The Annotations tab is on top, as at the first start
    m_annotationsDock->raise();

    const int totalWidth = m_mainWindow->width();
    int sideWidth = totalWidth * SIDE_COLUMN_PERCENT / PERCENT;

    m_mainWindow->resizeDocks({m_navigatorDock}, {sideWidth}, Qt::Horizontal);
    m_mainWindow->resizeDocks({m_propertiesDock}, {sideWidth}, Qt::Horizontal);

    logger.info("DockCoordinator: Layout reset: side columns {}px each (diag={}, dev={})",
                sideWidth, diagnosticMode, devMode);

    // On a small screen the default leaves the text room, and the bar says why
    if (fitToScreen(screenArea(m_mainWindow))) {
        showLayoutNotice();
    } else {
        m_layoutNoticeBar->hide();
    }
}

void DockCoordinator::fitFirstLayout(const QRect& screenArea) {
    if (!fitToScreen(screenArea)) {
        return;
    }
    auto& settings = core::SettingsManager::getInstance();
    if (!settings.get<bool>("window.smallScreenNoticeShown", false)) {
        showLayoutNotice();
        settings.set<bool>("window.smallScreenNoticeShown", true);
    }
}

bool DockCoordinator::isSmallScreen(const QRect& screenArea) {
    return !screenArea.isEmpty() && screenArea.width() < SMALL_SCREEN_WIDTH;
}

bool DockCoordinator::fitToScreen(const QRect& screenArea) {
    if (!isSmallScreen(screenArea)) {
        return false;
    }

    for (QDockWidget* dock : rightDocks()) {
        dock->hide();
    }

    const int narrowest = m_navigatorDock->minimumSizeHint().width();
    const int width = std::clamp(screenArea.width() * SMALL_SCREEN_NAVIGATOR_PERCENT / PERCENT,
                                 narrowest, qMax(narrowest, m_navigatorDock->sizeHint().width()));
    m_mainWindow->resizeDocks({m_navigatorDock}, {width}, Qt::Horizontal);

    core::Logger::getInstance().info(
        "DockCoordinator: a small screen ({}px wide): the panels on the right are hidden, "
        "the Navigator is {}px wide",
        screenArea.width(), width);
    return true;
}

void DockCoordinator::showLayoutNotice() {
    m_layoutNoticeBar->show();
}

void DockCoordinator::showRightPanels() {
    for (QDockWidget* dock : rightDocks()) {
        dock->show();
    }
    m_annotationsDock->raise();
    m_layoutNoticeBar->hide();
}

bool DockCoordinator::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_mainWindow && event->type() == QEvent::LayoutRequest) {
        // Before the window lays out its docks, whose content asked for it
        giveBackWidths();
    } else if (const auto* dock = qobject_cast<const QDockWidget*>(watched);
               dock != nullptr && event->type() == QEvent::Resize &&
               static_cast<const QResizeEvent*>(event)->oldSize().width() != dock->width()) {
        // A new height alone (a higher status bar) gives the dock no width
        noteWidth(*dock);
    }
    return QObject::eventFilter(watched, event);
}

void DockCoordinator::noteWidth(const QDockWidget& dock) {
    const auto wanted = m_wantedWidths.constFind(&dock);
    const bool madeWider = wanted != m_wantedWidths.cend() && dock.width() > *wanted &&
                           dock.width() <= dock.minimumSizeHint().width();
    if (!madeWider) {
        m_wantedWidths.insert(&dock, dock.width());
    }
}

void DockCoordinator::giveBackWidths() {
    QList<QDockWidget*> docks = rightDocks();
    docks.prepend(m_navigatorDock);
    for (QDockWidget* dock : std::as_const(docks)) {
        const auto wanted = m_wantedWidths.constFind(dock);
        if (wanted == m_wantedWidths.cend() || !dock->isVisible() || dock->isFloating()) {
            continue;
        }
        const int width = std::max(*wanted, dock->minimumSizeHint().width());
        if (dock->width() > width) {
            m_mainWindow->resizeDocks({dock}, {width}, Qt::Horizontal);
        }
    }
}

QList<QDockWidget*> DockCoordinator::rightDocks() const {
    // Paragraph and Styles in the Properties panel has no dock of its own
    if (paragraphInProperties()) {
        return {m_propertiesDock, m_searchDock, m_assistantDock, m_annotationsDock,
                m_statisticsDock};
    }
    return {m_propertiesDock, m_paragraphDock, m_searchDock, m_assistantDock, m_annotationsDock,
            m_statisticsDock};
}

} // namespace kalahari::gui
