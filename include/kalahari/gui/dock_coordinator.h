// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file dock_coordinator.h
/// @brief Dock widget and panel coordination for MainWindow
///
/// OpenSpec #00038 - Phase 4: Extract Dock/Panel Management from MainWindow
/// This class manages dock widget creation, layout, title bar customization,
/// and panel instantiation.

#ifndef KALAHARI_GUI_DOCK_COORDINATOR_H
#define KALAHARI_GUI_DOCK_COORDINATOR_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>

class QMainWindow;
class QDockWidget;
class QTabWidget;
class QLabel;
class QToolButton;
class QWidget;
class QAction;
class QEvent;
class QRect;
class QSplitter;

namespace kalahari::core {
class ProjectManager;
enum class BookPlace;
}  // namespace kalahari::core
namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari {
namespace editor {
class BookEditor;
} // namespace editor
namespace gui {

// Forward declarations for panels
class NavigatorPanel;
class PropertiesPanel;
class LogPanel;
class DashboardPanel;
class SearchPanel;
class AssistantPanel;
class AnnotationsPanel;
class SpellingPanel;
class RepetitionsPanel;
class FiguresPanel;
class FootnotesPanel;
class NotificationsPanel;
class ParagraphPanel;
class WritingStatsPanel;
class FittingScrollArea;
class InfoBar;
class PanelTabs;
class StandaloneInfoBar;

/// @brief Coordinates dock widgets and panel management
///
/// Manages:
/// - Dock widget creation and layout
/// - Panel instantiation
/// - Dock title bar customization (icons, float/close buttons)
/// - Icon refresh on theme change
/// - Central tabbed workspace (Dashboard, editor tabs)
///
/// Example usage:
/// @code
/// auto coordinator = new DockCoordinator(this, this);
/// coordinator->createDocks();
/// // Access panels
/// NavigatorPanel* nav = coordinator->navigatorPanel();
/// @endcode
class DockCoordinator : public QObject {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param book The book of its window
    /// @param commands The commands of its window
    /// @param mainWindow Parent QMainWindow
    /// @param parent Parent QObject
    explicit DockCoordinator(core::ProjectManager& book, CommandRegistry& commands,
                             QMainWindow* mainWindow, QObject* parent = nullptr);

    /// @brief Destructor
    ~DockCoordinator() override = default;

    // =========================================================================
    // Dock/panel creation
    // =========================================================================

    /// @brief Create all dock widgets and panels
    /// @note Must be called after the commands are registered (the panel toggles use them)
    void createDocks();

    /// @brief Reset dock layout to default
    ///
    /// On a small screen the default is the layout of fitToScreen(), and the bar above the
    /// text says why the panels on the right are gone.
    /// @param diagnosticMode true if diagnostic mode is enabled
    /// @param devMode true if dev mode is enabled
    void resetLayout(bool diagnosticMode, bool devMode);

    /// @brief The first layout of a window without a saved one: on a small screen the layout
    /// of fitToScreen(), and the bar of showLayoutNotice() the first time only, so that later
    /// starts keep the writer's own layout without a word
    /// @param screenArea The part of the window's screen that windows can take (the screen
    ///        without the taskbar)
    void fitFirstLayout(const QRect& screenArea);

    /// @brief On a small screen (narrower than SMALL_SCREEN_WIDTH), a layout that leaves the
    /// text room: a narrower Navigator and no panels on the right
    ///
    /// The panels on the right are hidden, not removed: View > Panels shows each of them in
    /// its place again, as does the button of the bar of showLayoutNotice().
    /// @param screenArea The part of the window's screen that windows can take
    /// @return Whether the screen is small and the layout was fitted to it
    bool fitToScreen(const QRect& screenArea);

    /// @brief A screen whose part for windows is narrower than this, in the pixels Qt counts
    /// after the system's scaling, is small: the Navigator, the text and the panels on the
    /// right do not fit side by side. 1366×768 at 125% is 1093 pixels wide, at 150% 911.
    static constexpr int SMALL_SCREEN_WIDTH = 1200;

    /// @brief Whether a screen whose part for windows is @p screenArea is small
    ///        (SMALL_SCREEN_WIDTH)
    [[nodiscard]] static bool isSmallScreen(const QRect& screenArea);

    /// @brief Show the bar above the text that says the panels on the right were hidden for a
    /// small screen and how to show them again
    void showLayoutNotice();

    /// @brief Show the panels on the right again, with the Annotations panel on top, and hide
    /// the bar of showLayoutNotice()
    void showRightPanels();

    // =========================================================================
    // The Paragraph and Styles panel
    // =========================================================================

    /// @brief The setting of the place of the Paragraph and Styles panel (Settings >
    /// Appearance > General): a panel of its own (PARAGRAPH_IN_PANEL, the default) or the
    /// lower part of the Properties panel (PARAGRAPH_IN_PROPERTIES)
    static constexpr const char* PARAGRAPH_PLACE_KEY = "panels.paragraphPlace";
    static constexpr const char* PARAGRAPH_IN_PANEL = "panel";            ///< A panel of its own
    static constexpr const char* PARAGRAPH_IN_PROPERTIES = "properties";  ///< Part of Properties

    /// @brief Whether the settings put the Paragraph and Styles panel in the Properties panel
    [[nodiscard]] static bool paragraphInProperties();

    /// @brief Put the Paragraph and Styles panel where the settings say: after the window's
    /// layout is restored (a saved layout knows the panel of its own) and after the setting
    /// changes
    /// @param moved The setting changed now: when the panel was open in its place before, a
    ///        panel of its own opens on top, the lower part of the Properties panel opens
    ///        unfolded with the Properties panel on top; a closed one stays closed
    void placeParagraphPanel(bool moved);

    /// @brief The Statistics panel in a layout saved before it existed, once: Qt leaves it
    /// where it was before the layout came back, shown even when the panels on the right were
    /// closed. It goes in the tab after the Annotations panel, closed while that is closed.
    /// @param savedLayout The window took a saved layout; without one (the first start) the
    ///        panel stays where the default layout puts it
    void placeStatisticsPanel(bool savedLayout);

    /// @brief Follow the text in front with the Paragraph and Styles panel, in both its places
    /// @param editor The text, nullptr without one (the Dashboard, no tab)
    void setParagraphEditor(editor::BookEditor* editor);

    // =========================================================================
    // Dock customization
    // =========================================================================

    /// @brief The object name of the row of a panel's title bar: its icon, title and buttons
    static constexpr const char* TITLE_ROW = "panelTitleRow";

    /// @brief Setup custom title bar for dock widget
    /// @param dock The dock widget to customize
    /// @param iconId Icon command ID (e.g., "view.navigator")
    /// @param title Translated title text
    /// @note The title bar holds its row (TITLE_ROW: icon label + title label + float/close
    ///       buttons) in a vertical layout, with room above it for the tabs of the panel's
    ///       group (PanelTabs)
    void setupDockTitleBar(QDockWidget* dock, const QString& iconId, const QString& title);

    /// @brief Refresh all dock title bar icons
    /// @note Called when theme changes to update icon colors
    void refreshDockIcons();

    /// @brief Re-apply theme colors to central tab icons on resourcesChanged.
    /// Tab icons are plain QIcons (not managed QActions), so they do not
    /// auto-refresh. Each tab page stores its icon id in the "tabIconId"
    /// property; this re-fetches every tab's icon from ArtProvider.
    void refreshTabIcons();

    // =========================================================================
    // Panel accessors
    // =========================================================================

    /// @brief Get Navigator panel
    [[nodiscard]] NavigatorPanel* navigatorPanel() const { return m_navigatorPanel; }

    /// @brief Get Properties panel
    [[nodiscard]] PropertiesPanel* propertiesPanel() const { return m_propertiesPanel; }

    /// @brief Get Log panel
    [[nodiscard]] LogPanel* logPanel() const { return m_logPanel; }

    /// @brief Get Dashboard panel
    /// @note Defined in the .cpp: QPointer needs the complete DashboardPanel type
    [[nodiscard]] DashboardPanel* dashboardPanel() const;

    /// @brief Set Dashboard panel (when recreated from View > Dashboard)
    /// @note Uses QPointer for safe tracking of dynamically-deleted panel
    void setDashboardPanel(DashboardPanel* panel);

    /// @brief Get Search panel
    [[nodiscard]] SearchPanel* searchPanel() const { return m_searchPanel; }

    /// @brief Get Assistant panel
    [[nodiscard]] AssistantPanel* assistantPanel() const { return m_assistantPanel; }

    /// @brief Get Annotations panel
    [[nodiscard]] AnnotationsPanel* annotationsPanel() const { return m_annotationsPanel; }

    /// @brief Get the Spelling and Grammar panel
    [[nodiscard]] SpellingPanel* spellingPanel() const { return m_spellingPanel; }

    /// @brief Get the Repetitions panel
    [[nodiscard]] RepetitionsPanel* repetitionsPanel() const { return m_repetitionsPanel; }

    /// @brief Get the Footnotes panel
    [[nodiscard]] FootnotesPanel* footnotesPanel() const { return m_footnotesPanel; }

    /// @brief Get the panel Images and Tables
    [[nodiscard]] FiguresPanel* figuresPanel() const { return m_figuresPanel; }

    /// @brief The Statistics panel (its statistics come from WritingStatsCoordinator)
    [[nodiscard]] WritingStatsPanel* statisticsPanel() const { return m_statisticsPanel; }

    /// @brief The Notifications panel: the notifications of the session
    [[nodiscard]] NotificationsPanel* notificationsPanel() const { return m_notificationsPanel; }

    /// @brief The Paragraph and Styles panel of its own (paragraphDock())
    [[nodiscard]] ParagraphPanel* paragraphPanel() const { return m_paragraphPanel; }

    /// @brief The Paragraph and Styles panel in the lower part of the Properties panel
    [[nodiscard]] ParagraphPanel* propertiesParagraphPanel() const
    {
        return m_propertiesParagraph;
    }

    /// @brief The parts of the Properties panel: its own and the Paragraph and Styles panel
    [[nodiscard]] QSplitter* propertiesSplitter() const { return m_propertiesSplitter; }

    /// @brief The tabs of the panels docked one over another
    [[nodiscard]] PanelTabs* panelTabs() const { return m_panelTabs; }

    /// @brief Get Standalone info bar
    [[nodiscard]] StandaloneInfoBar* standaloneInfoBar() const { return m_standaloneInfoBar; }

    /// @brief The bar of showLayoutNotice()
    [[nodiscard]] InfoBar* layoutNoticeBar() const { return m_layoutNoticeBar; }

    // =========================================================================
    // Dock accessors
    // =========================================================================

    /// @brief Get Navigator dock widget
    [[nodiscard]] QDockWidget* navigatorDock() const { return m_navigatorDock; }

    /// @brief Get Properties dock widget
    [[nodiscard]] QDockWidget* propertiesDock() const { return m_propertiesDock; }

    /// @brief Get Log dock widget
    [[nodiscard]] QDockWidget* logDock() const { return m_logDock; }

    /// @brief Get Search dock widget
    [[nodiscard]] QDockWidget* searchDock() const { return m_searchDock; }

    /// @brief Get Assistant dock widget
    [[nodiscard]] QDockWidget* assistantDock() const { return m_assistantDock; }

    /// @brief Get Annotations dock widget
    [[nodiscard]] QDockWidget* annotationsDock() const { return m_annotationsDock; }

    /// @brief Get the dock of the Spelling and Grammar panel
    [[nodiscard]] QDockWidget* spellingDock() const { return m_spellingDock; }

    /// @brief Get the dock of the Repetitions panel
    [[nodiscard]] QDockWidget* repetitionsDock() const { return m_repetitionsDock; }

    /// @brief Get the dock of the Footnotes panel
    [[nodiscard]] QDockWidget* footnotesDock() const { return m_footnotesDock; }

    /// @brief Get the dock of the panel Images and Tables
    [[nodiscard]] QDockWidget* figuresDock() const { return m_figuresDock; }

    /// @brief The dock of the Statistics panel
    [[nodiscard]] QDockWidget* statisticsDock() const { return m_statisticsDock; }

    /// @brief The dock of the Notifications panel
    [[nodiscard]] QDockWidget* notificationsDock() const { return m_notificationsDock; }

    /// @brief The dock of the Paragraph and Styles panel of its own (hidden while the panel is
    /// in the Properties panel)
    [[nodiscard]] QDockWidget* paragraphDock() const { return m_paragraphDock; }

    // =========================================================================
    // Central widget accessors
    // =========================================================================

    /// @brief Get central tab widget
    [[nodiscard]] QTabWidget* centralTabs() const { return m_centralTabs; }

    /// @brief Get central wrapper widget (contains info bar + tabs)
    [[nodiscard]] QWidget* centralWrapper() const { return m_centralWrapper; }

    // =========================================================================
    // View action accessors
    // =========================================================================

    /// @brief Get Navigator toggle action
    [[nodiscard]] QAction* viewNavigatorAction() const { return m_viewNavigatorAction; }

    /// @brief Get Properties toggle action
    [[nodiscard]] QAction* viewPropertiesAction() const { return m_viewPropertiesAction; }

    /// @brief Get Log toggle action
    [[nodiscard]] QAction* viewLogAction() const { return m_viewLogAction; }

    /// @brief Get Search toggle action
    [[nodiscard]] QAction* viewSearchAction() const { return m_viewSearchAction; }

    /// @brief Get Assistant toggle action
    [[nodiscard]] QAction* viewAssistantAction() const { return m_viewAssistantAction; }

    /// @brief Get Annotations toggle action
    [[nodiscard]] QAction* viewAnnotationsAction() const { return m_viewAnnotationsAction; }

    /// @brief Get the Spelling and Grammar toggle action
    [[nodiscard]] QAction* viewSpellingAction() const { return m_viewSpellingAction; }

    /// @brief Get the Repetitions toggle action
    [[nodiscard]] QAction* viewRepetitionsAction() const { return m_viewRepetitionsAction; }

    /// @brief Get the Footnotes toggle action
    [[nodiscard]] QAction* viewFootnotesAction() const { return m_viewFootnotesAction; }

    /// @brief Get the Images and Tables toggle action
    [[nodiscard]] QAction* viewFiguresAction() const { return m_viewFiguresAction; }

    /// @brief The Notifications toggle action
    [[nodiscard]] QAction* viewNotificationsAction() const { return m_viewNotificationsAction; }

    /// @brief The Paragraph and Styles toggle action
    [[nodiscard]] QAction* viewParagraphAction() const { return m_viewParagraphAction; }

protected:
    /// @brief Notes each new width the writer or the layout gives a side dock (noteWidth()),
    ///        and gives it back as the window lays out its docks (giveBackWidths())
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    /// @brief Emitted when tab close is requested
    /// @param index Tab index to close
    void tabCloseRequested(int index);

    /// @brief Emitted when Dashboard tab is closed
    void dashboardClosed();

    /// @brief Emitted when navigator element is selected
    /// @param elementId Unique ID of the selected element
    /// @param elementTitle Display title of the element
    void navigatorElementSelected(const QString& elementId, const QString& elementTitle);

    /// @brief Emitted when recent book is requested to open
    /// @param filePath Path to the book file
    void openRecentBookRequested(const QString& filePath);

    /// @brief Emitted when add to project is requested from info bar
    void addToProjectRequested();

    /// @brief Emitted when info bar is dismissed
    void infoBarDismissed();

    /// @brief Emitted when an element is moved to the start or the end of its list in the
    /// navigator (Move to Start, Move to End)
    /// @param elementId Element ID
    /// @param index Its new index in its list
    void elementMoved(const QString& elementId, int index);

    /// @brief Emitted when rename is requested from navigator
    void navigatorRequestRename(const QString& elementId, const QString& currentTitle);

    /// @brief Emitted when delete is requested from navigator
    void navigatorRequestDelete(const QString& elementId);

    /// @brief Emitted when move is requested from navigator
    void navigatorRequestMove(const QString& elementId, int direction);

    /// @brief Emitted when properties are requested from navigator
    void navigatorRequestProperties(const QString& elementId);

    /// @brief Emitted when the Navigator asks for the properties of the section of @p place
    void navigatorRequestSectionProperties(kalahari::core::BookPlace place);

    /// @brief Emitted when part properties are requested from navigator
    void navigatorRequestPartProperties(const QString& partId);

    /// @brief Emitted when current tab changes
    /// @param index New current tab index
    void currentTabChanged(int index);

    /// @brief Emitted when the title or status of a chapter changes in the properties panel
    /// @param elementId Chapter element ID
    void chapterStatusChanged(const QString& elementId);

    /// @brief Emitted when whether a text element starts on a left page changes in the
    ///        properties panel
    void chapterFirstPageChanged(const QString& elementId);

    /// @brief Emitted when Log panel requests settings dialog
    void openSettingsRequested();

    /// @brief The gear on the title bar of a panel was clicked: the settings dialog is to open
    /// at the panel's page
    /// @param page The page (SettingsDialog::openPage())
    void settingsPageRequested(const QString& page);

private:
    /// @brief Create Navigator dock widget
    void createNavigatorDock();

    /// @brief Create Properties dock widget
    void createPropertiesDock();

    /// @brief Create Log dock widget
    void createLogDock();

    /// @brief Create Search dock widget
    void createSearchDock();

    /// @brief Create Assistant dock widget
    void createAssistantDock();

    /// @brief Create Annotations dock widget
    void createAnnotationsDock();

    /// @brief Create the dock of the Spelling and Grammar panel (hidden until opened)
    void createSpellingDock();

    /// @brief Create the dock of the Repetitions panel (hidden until opened)
    void createRepetitionsDock();

    /// @brief Create the dock of the Footnotes panel (hidden until opened)
    void createFootnotesDock();

    /// @brief Create the dock of the panel Images and Tables (hidden until opened)
    void createFiguresDock();

    /// @brief Create the dock of the Statistics panel, a tab after the Annotations panel
    void createStatisticsDock();

    /// @brief Create the dock of the Notifications panel (hidden until opened), a tab after the
    ///        Statistics panel
    void createNotificationsDock();

    /// @brief Create the dock of the Paragraph and Styles panel of its own
    void createParagraphDock();

    /// @brief The Paragraph and Styles command: in a panel of its own the click of the other
    /// panels (utils::togglePanel()); in the Properties panel the same cycle for its lower
    /// part: a folded part, or a closed panel, opens unfolded on top, a panel under another
    /// tab comes on top, and the part on top folds
    void toggleParagraph();

    /// @brief Whether the Paragraph and Styles panel is open: its own panel, or the
    /// Properties panel with its lower part unfolded
    [[nodiscard]] bool isParagraphOpen() const;

    /// @brief Check the Paragraph and Styles toggle while the panel is open
    void updateParagraphAction();

    /// @brief Fold the lower part of the Properties panel to its band, or give it the height
    /// it had (panels.propertiesSplit)
    void applyParagraphFold();

    /// @brief Add a button to the title bar of a dock (setupDockTitleBar()), before its Float
    /// and Close buttons; its icon follows the theme (refreshDockIcons())
    /// @param dock The dock
    /// @param iconId Icon command ID
    /// @param toolTip Translated tooltip
    /// @return The button
    QToolButton* addTitleBarButton(QDockWidget* dock, const QString& iconId,
                                   const QString& toolTip);

    /// @brief A button of the row of a title bar: an icon that follows the theme
    /// (refreshDockIcons()), its tooltip also its name for a screen reader
    /// @param row The row of the title bar (TITLE_ROW)
    /// @param iconId Icon command ID
    /// @param toolTip Translated tooltip
    /// @return The button, not in the row's layout yet
    QToolButton* titleBarButton(QWidget* row, const QString& iconId, const QString& toolTip);

    /// @brief Add the gear to the title bar of a dock: it opens the settings dialog at the
    /// panel's page (settingsPageRequested())
    /// @param dock The dock
    /// @param page The page (SettingsDialog::openPage())
    /// @param toolTip Translated tooltip
    void addSettingsButton(QDockWidget* dock, const QString& page, const QString& toolTip);

    /// @brief Create central tabbed workspace
    void createCentralWidget();

    /// @brief Setup VIEW menu panel actions
    void setupViewMenuActions();

    /// @brief Link to a Point (Ctrl+Shift+D): the menu of the points of the version on the
    /// card For Publishers in front
    void connectLinkPoint();

    /// @brief Connect panel toggle command to dock widget
    /// @param cmdId Command ID (e.g., "view.navigator")
    /// @param dock Dock widget to control
    void connectPanelCommand(const std::string& cmdId, QDockWidget* dock);

    /// @brief Make a panel command's action a check box that follows its dock
    /// @param cmdId Command ID
    /// @param dock Dock widget
    /// @return The command's action, or nullptr when there is none
    QAction* createPanelAction(const std::string& cmdId, QDockWidget* dock);

    /// @brief The docks on the right of the window, in the order of their tabs
    [[nodiscard]] QList<QDockWidget*> rightDocks() const;

    /// @brief Note the width @p dock has now as the one it wants, unless its content made it
    ///        wider: then it is at the least width of its content and wants the width before
    void noteWidth(const QDockWidget& dock);

    /// @brief A side dock that its content made wider (larger icons) takes the width it wants
    ///        back once its content needs less: Qt widens a dock that needs it, but leaves it
    ///        wider afterwards
    void giveBackWidths();

    QMainWindow* m_mainWindow;
    /// The widths the writer or the layout gave the side docks (noteWidth())
    QHash<const QDockWidget*, int> m_wantedWidths;

    // Dock widgets
    QDockWidget* m_navigatorDock{nullptr};
    QDockWidget* m_propertiesDock{nullptr};
    QDockWidget* m_logDock{nullptr};
    QDockWidget* m_searchDock{nullptr};
    QDockWidget* m_assistantDock{nullptr};
    QDockWidget* m_annotationsDock{nullptr};
    QDockWidget* m_spellingDock{nullptr};
    QDockWidget* m_repetitionsDock{nullptr};
    QDockWidget* m_footnotesDock{nullptr};
    QDockWidget* m_figuresDock{nullptr};
    QDockWidget* m_paragraphDock{nullptr};
    QDockWidget* m_statisticsDock{nullptr};
    QDockWidget* m_notificationsDock{nullptr};

    // Panels
    NavigatorPanel* m_navigatorPanel{nullptr};
    PropertiesPanel* m_propertiesPanel{nullptr};
    LogPanel* m_logPanel{nullptr};
    QPointer<DashboardPanel> m_dashboardPanel;  ///< QPointer: auto-nulls when panel is deleted by user
    SearchPanel* m_searchPanel{nullptr};
    AssistantPanel* m_assistantPanel{nullptr};
    AnnotationsPanel* m_annotationsPanel{nullptr};
    SpellingPanel* m_spellingPanel{nullptr};
    RepetitionsPanel* m_repetitionsPanel{nullptr};
    FootnotesPanel* m_footnotesPanel{nullptr};
    FiguresPanel* m_figuresPanel{nullptr};
    WritingStatsPanel* m_statisticsPanel{nullptr};
    NotificationsPanel* m_notificationsPanel{nullptr};
    ParagraphPanel* m_paragraphPanel{nullptr};       ///< In its own dock
    ParagraphPanel* m_propertiesParagraph{nullptr};  ///< The lower part of Properties
    QSplitter* m_propertiesSplitter{nullptr};        ///< Properties | Paragraph and Styles
    PanelTabs* m_panelTabs{nullptr};                 ///< The tabs of the docked panels
    FittingScrollArea* m_propertiesParagraphArea{nullptr};  ///< The lower part, scrolling

    // Central widget
    QTabWidget* m_centralTabs{nullptr};
    QWidget* m_centralWrapper{nullptr};
    StandaloneInfoBar* m_standaloneInfoBar{nullptr};
    InfoBar* m_layoutNoticeBar{nullptr};  ///< The panels on the right hidden for a small screen

    // View actions (panel toggles)
    QAction* m_viewNavigatorAction{nullptr};
    QAction* m_viewPropertiesAction{nullptr};
    QAction* m_viewLogAction{nullptr};
    QAction* m_viewSearchAction{nullptr};
    QAction* m_viewAssistantAction{nullptr};
    QAction* m_viewAnnotationsAction{nullptr};
    QAction* m_viewSpellingAction{nullptr};
    QAction* m_viewRepetitionsAction{nullptr};
    QAction* m_viewFootnotesAction{nullptr};
    QAction* m_viewFiguresAction{nullptr};
    QAction* m_viewParagraphAction{nullptr};
    QAction* m_viewStatisticsAction{nullptr};
    QAction* m_viewNotificationsAction{nullptr};

    // Icon tracking for refresh
    QList<QLabel*> m_dockIconLabels;
    QList<QToolButton*> m_dockToolButtons;
    core::ProjectManager& m_book;  ///< The book of its window
    CommandRegistry& m_commands;  ///< The commands of its window
};

} // namespace gui
} // namespace kalahari

#endif  // KALAHARI_GUI_DOCK_COORDINATOR_H
