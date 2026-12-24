// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_panel.h
/// @brief The Statistics panel: a list of small graphs of the writing, as in the Performance
/// tab of the Task Manager of Windows 11, and the view chosen in it, large
///
/// The views are today, the week, 30 days, the book, when the writer writes and the achievements.
/// Each one but the last has a large graph on a fine grid, big numbers and a few details in
/// plain words; the achievements show the badge won last, large, and Add Challenge above it. Everything fits
/// the narrowest panel: the graphs are as wide as the panel, the numbers go to as many columns
/// as fit, and a detail that does not fit beside its name goes under it. At its foot, a box
/// says whether the text pasted counts in the statistics (the setting stats.countPasted).

#ifndef KALAHARI_GUI_PANELS_WRITING_STATS_PANEL_H
#define KALAHARI_GUI_PANELS_WRITING_STATS_PANEL_H

#include <QWidget>

#include <functional>

class QAbstractButton;
class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QToolButton;
class QVBoxLayout;

namespace kalahari::gui {

class WritingAwardsTracker;
class WritingStatsModel;
class BigBadgeButton;
class StatsGraph;
class StatsKpiGrid;
class StatsDetails;
class StatsProgress;

namespace writing_stats {
struct Context;
struct ViewData;
}  // namespace writing_stats

/// @brief The Statistics panel
class WritingStatsPanel : public QWidget {
    Q_OBJECT

public:
    /// @brief The views, in the order of the list
    enum class View {
        Today,  ///< "Today"
        Week,   ///< "Week"
        Month,  ///< "30 Days"
        Book,   ///< "Book"
        Hours,  ///< "When You Write": the hours and days the writer writes in
        Awards  ///< "Achievements": the badges and the challenges
    };

    /// @brief The height of the large graph
    static constexpr int GRAPH_HEIGHT = 112;
    /// @brief The width of the small graphs of the list
    static constexpr int MINI_WIDTH = 58;
    /// @brief The height of the small graphs of the list
    static constexpr int MINI_HEIGHT = 30;

    /// @brief The panel, empty until setModel()
    explicit WritingStatsPanel(QWidget* parent = nullptr);
    ~WritingStatsPanel() override;

    WritingStatsPanel(const WritingStatsPanel&) = delete;
    WritingStatsPanel& operator=(const WritingStatsPanel&) = delete;
    WritingStatsPanel(WritingStatsPanel&&) = delete;
    WritingStatsPanel& operator=(WritingStatsPanel&&) = delete;

    /// @brief The statistics it shows; nullptr: none (an empty panel)
    void setModel(WritingStatsModel* model);
    /// @brief The statistics it shows; nullptr: none
    [[nodiscard]] WritingStatsModel* model() const;

    /// @brief The badges and the challenges of the view Achievements; nullptr: none
    void setAwardsTracker(WritingAwardsTracker* tracker);

    /// @brief The badge won last, large, in the view Achievements: a click opens the tab
    /// Challenges and Badges
    [[nodiscard]] QAbstractButton* lastBadgeButton() const;

    /// @brief How the titles of the texts and of the book are found: by the id of a text, and
    /// the title of the book open
    void setTitleSources(std::function<QString(const QString&)> textTitle,
                         std::function<QString()> bookTitle);

    /// @brief The view in front
    [[nodiscard]] View view() const { return m_view; }
    /// @brief Bring a view to the front (also when the settings hide it from the list)
    void setView(View view);

    /// @brief The views of the list, as the settings say (stats.panel.*)
    [[nodiscard]] static QList<View> listedViews();

    /// @brief The list of the views
    [[nodiscard]] QListWidget* viewList() const { return m_list; }

    /// @brief The week or the 30 days shown: 0 the present ones, -1 those before, ...
    [[nodiscard]] int periodOffset() const { return m_offset; }
    /// @brief Show the week or the 30 days @p offset back: 0 the present ones (above 0 is 0)
    void setPeriodOffset(int offset);

    /// @brief What the view in front shows, for the tests and the screen readers: its title
    [[nodiscard]] QString titleText() const;
    /// @brief The subtitle of the view in front
    [[nodiscard]] QString subtitleText() const;
    /// @brief The numbers of the view in front ("Words today: 850")
    [[nodiscard]] QStringList numbers() const;
    /// @brief The details of the view in front ("Written: 972")
    [[nodiscard]] QStringList details() const;
    /// @brief The texts of the list of views: "Today: 850 of 1,000 words · 2:35"
    [[nodiscard]] QStringList listTexts() const;

    /// @brief The setting of a view in the list ("stats.panel.today")
    static const char* settingOf(View view);

    /// @brief The box "Count pasted text in the statistics", which follows the setting
    /// stats.countPasted and changes it
    [[nodiscard]] QCheckBox* countPastedBox() const { return m_countPasted; }

    /// @brief Take the foot of the panel (the box of the text pasted) out of the panel, to be
    /// put under a panel that scrolls, always in view; until then it is at the panel's foot
    QWidget* takeFooter();

public slots:
    /// @brief Count everything again and show it
    void refresh();

signals:
    /// @brief The tab Writing Goals and Deadlines was asked for
    void goalsRequested();

    /// @brief The tab Challenges and Badges was asked for (a click on the badge won last)
    void awardsRequested();

    /// @brief Add Challenge was pressed
    void addChallengeRequested();

protected:
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    using Context = writing_stats::Context;
    using ViewData = writing_stats::ViewData;

    /// @brief What every view counts from, once for each refresh
    [[nodiscard]] Context context() const;
    /// @brief What a view shows
    void viewOf(View view, const Context& context, ViewData& viewData) const;
    void showToday(const Context& context, ViewData& viewData) const;
    /// @brief The line of the details that says where the daily goal comes from, when it is
    /// not the writer's own
    void appendGoalSource(const Context& context, ViewData& viewData) const;
    /// @brief Where the daily goal of the schedule comes from: a day off, nothing planned for
    /// today, or the texts planned for today (without their titles, the words)
    [[nodiscard]] QString scheduleGoalSource(const Context& context) const;
    void showWeek(const Context& context, ViewData& viewData) const;
    void showMonth(const Context& context, ViewData& viewData) const;
    void showBook(const Context& context, ViewData& viewData) const;
    static void showHours(const Context& context, ViewData& viewData);
    void showAwards(const Context& context, ViewData& viewData) const;
    /// @brief The texts of the view Achievements in the language of the program
    void retranslateAwards();
    /// @brief The list of views: those the settings show, with their small graphs and texts
    void fillList(const Context& context);
    /// @brief The view in front
    void fillView(const Context& context);
    void updateFonts();
    /// @brief The box of the text pasted as the setting says
    void showCountPasted();

    // Plain pointers, cleared when their objects go: clang-tidy's analyzer reports a QPointer
    // as a use of freed memory
    WritingStatsModel* m_model{nullptr};
    WritingAwardsTracker* m_tracker{nullptr};
    std::function<QString(const QString&)> m_textTitle;
    std::function<QString()> m_bookTitle;
    View m_view{View::Today};
    int m_offset{0};
    bool m_dirty{true};
    bool m_filling{false};
    QList<View> m_listed;
    QStringList m_listTexts;
    QStringList m_numberTexts;
    QStringList m_detailTexts;

    QListWidget* m_list{nullptr};
    QLabel* m_title{nullptr};
    QLabel* m_subtitle{nullptr};
    QToolButton* m_previous{nullptr};
    QToolButton* m_next{nullptr};
    StatsGraph* m_graph{nullptr};
    QLabel* m_note{nullptr};
    StatsKpiGrid* m_numbers{nullptr};
    StatsProgress* m_progress{nullptr};
    StatsDetails* m_details{nullptr};
    QPushButton* m_goals{nullptr};
    QPushButton* m_addChallenge{nullptr};
    QLabel* m_awardsCaption{nullptr};
    BigBadgeButton* m_bigBadge{nullptr};
    QWidget* m_footer{nullptr};
    QCheckBox* m_countPasted{nullptr};
    QLabel* m_countPastedText{nullptr};
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PANELS_WRITING_STATS_PANEL_H
