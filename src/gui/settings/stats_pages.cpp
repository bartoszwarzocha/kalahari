// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file stats_pages.cpp
/// @brief Settings > Statistics and Goals: Bar and Panel, Counting, Notifications and Colors

#include "kalahari/gui/settings/stats_pages.h"

#include "kalahari/core/clipping.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/core/writing_activity.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/widgets/color_config_widget.h"
#include "kalahari/gui/widgets/stats_painter.h"
#include "kalahari/gui/widgets/writing_stats_bar.h"

#include <nlohmann/json_fwd.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QTime>
#include <QTimeEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

using json = nlohmann::json;

namespace {

/// @brief The fewest characters a list of choices shows
constexpr int MIN_CHOICE_CHARACTERS = 14;

/// @brief The most opaque fill under the lines of the graphs (percent)
constexpr int MAX_FILL_OPACITY = 60;

/// @brief The size of the preview of the colors of a theme, in pixels: the least and the one
/// it likes
constexpr QSize PREVIEW_MIN_SIZE{220, 56};
constexpr QSize PREVIEW_SIZE{320, 56};

/// @brief The graph of the preview's day: its share of the width (the paces of work and the
/// times of writing are right of it)
constexpr double PREVIEW_GRAPH_SHARE = 0.62;

/// @brief The line of the goal: how far below the top it is, as a share of the height
constexpr double PREVIEW_GOAL_SHARE = 0.22;

/// @brief The grid of the preview: its columns and rows
constexpr int PREVIEW_GRID_COLUMNS = 8;
constexpr int PREVIEW_GRID_ROWS = 4;

/// @brief The words of a piece of the preview's day that fill the graph's height
constexpr double PREVIEW_PIECE_WORDS = 20;

/// @brief The words of the preview's day that the line of the words adding up reaches the
/// top at
constexpr double PREVIEW_DAY_WORDS = 125.0;

/// @brief The width of the line of the words adding up, in pixels
constexpr double PREVIEW_SUM_LINE_WIDTH = 1.6;

/// @brief Where the paces of work and the times of writing start, as a share of the width
constexpr double PREVIEW_LEGEND_SHARE = 0.66;

/// @brief The times of writing of the preview: five squares from the fewest words to the
/// most, the first in the color of no writing; the lightest of the others is this opaque
constexpr int PREVIEW_HOUR_SHADES = 5;
constexpr float PREVIEW_LIGHTEST_HOUR_OPACITY = 0.15F;

/// @brief A square of the times of writing: its side, the step to the next one and its
/// distance from the top, in pixels
constexpr double PREVIEW_HOUR_SIDE = 8;
constexpr double PREVIEW_HOUR_STEP = 9;
constexpr double PREVIEW_HOURS_TOP = 6;

/// @brief The small text of the preview: as large as the font times the scale, not smaller
/// than the least size (points)
constexpr double PREVIEW_SMALL_SCALE = 0.85;
constexpr double PREVIEW_SMALL_MIN_POINTS = 7.0;

/// @brief The words of the preview's day: where they stand right of the times of writing and
/// how far from the top their baseline is, in pixels
constexpr double PREVIEW_WORDS_LEFT = 50;
constexpr double PREVIEW_WORDS_BASELINE = 14;
constexpr int PREVIEW_WORDS = 1325;

/// @brief The tallest graph of the statistics bar the page lets one set, in pixels
constexpr int MAX_BAR_GRAPH_HEIGHT = 300;

/// @brief The latest hour the writing day can end at, after midnight
constexpr int LATEST_DAY_END_HOUR = 6;

/// @brief The ranges of the fields of the statistics
constexpr int MAX_GOAL_WORDS = 100000;        ///< Words of a goal, a streak, a large change
constexpr int MIN_LARGE_CHANGE_WORDS = 50;
constexpr int MAX_IDLE_MINUTES = 30;          ///< Time of writing stops after
constexpr int MAX_DEADLINE_NOTICE_DAYS = 14;  ///< The notice that a deadline is coming

/// @brief The minutes from midnight to @p time
int minutesAfterMidnight(QTime time) {
    return static_cast<int>(time.msecsSinceStartOfDay() / core::MS_PER_MINUTE);
}

/// @brief The time @p minutes after midnight
QTime timeAfterMidnight(int minutes) {
    return QTime::fromMSecsSinceStartOfDay(static_cast<int>(minutes * core::MS_PER_MINUTE));
}

/// @brief @p list without the width of its longest choice: the page fits a narrow window
QComboBox* narrow(QComboBox* list)
{
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(MIN_CHOICE_CHARACTERS);
    return list;
}

/// @brief A combo box whose items keep the values of a setting
QComboBox* valueCombo(const std::vector<std::pair<QString, json>>& items)
{
    auto* combo = new QComboBox();
    for (const auto& [text, value] : items) {
        if (value.is_number_integer()) {
            combo->addItem(text, value.get<int>());
        } else {
            combo->addItem(text, QString::fromStdString(value.get<std::string>()));
        }
    }
    return combo;
}

/// @brief A spin box of whole numbers
QSpinBox* numberBox(int minimum, int maximum, const QString& suffix = QString())
{
    auto* box = new QSpinBox();
    box->setRange(minimum, maximum);
    box->setSuffix(suffix);
    box->setGroupSeparatorShown(true);
    return box;
}

/// @brief A row of controls and texts, for a form
QWidget* rowOf(const QList<QWidget*>& parts)
{
    auto* row = new QWidget();
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    for (QWidget* part : parts) {
        layout->addWidget(part);
    }
    layout->addStretch();
    return row;
}

/// @brief The preview of the colors of a theme: a day of writing on the grid, with the line of
/// the goal, the words adding up and the four paces of work
class StatsPreview : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(StatsPreview)

public:
    explicit StatsPreview(std::function<StatsColors()> colors, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_colors(std::move(colors))
    {
        setMinimumSize(PREVIEW_MIN_SIZE);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAccessibleName(tr("Preview of the colors"));
    }

    [[nodiscard]] QSize sizeHint() const override { return PREVIEW_SIZE; }

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        const StatsColors colors = m_colors();
        QPainter painter(this);
        const QRectF area(editor::HALF_PIXEL, editor::HALF_PIXEL, width() - 1,
                          height() - 1);
        painter.fillRect(rect(), colors.background);
        stats_painter::drawGrid(painter, area, PREVIEW_GRID_COLUMNS, PREVIEW_GRID_ROWS,
                                colors.grid);
        // The words of each piece of a day
        const QList<double> pieces{0, 2, 9, 14, 6, 0, 0, 3, 0, 0, 0, 0, 5, 12, 18, 16, 9, 2, 0};
        const QRectF graph(area.left(), area.top() + 4, area.width() * PREVIEW_GRAPH_SHARE,
                           area.height() - 4);
        stats_painter::drawArea(painter, graph, pieces, PREVIEW_PIECE_WORDS, colors.line,
                                colors.fill());
        // The line of the goal and the words adding up to it
        QPen dashed(colors.goal, 1);
        dashed.setDashPattern({3, 3});
        painter.setPen(dashed);
        const double goalY =
            std::round(area.top() + (area.height() * PREVIEW_GOAL_SHARE)) + editor::HALF_PIXEL;
        painter.drawLine(QPointF(area.left(), goalY), QPointF(area.right(), goalY));
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath sum(QPointF(graph.left(), graph.bottom()));
        double total = 0;
        for (int i = 0; i < pieces.size(); ++i) {
            total += pieces[i];
            sum.lineTo(graph.left() +
                           (graph.width() * (i + 1) / static_cast<double>(pieces.size())),
                       graph.bottom() - (total / PREVIEW_DAY_WORDS * graph.height()));
        }
        painter.setPen(QPen(colors.done, PREVIEW_SUM_LINE_WIDTH));
        painter.drawPath(sum);
        // The paces of work and the times of writing
        const QList<QColor> swatches{colors.muchFast, colors.muchSlow, colors.littleFast,
                                     colors.littleSlow};
        const double size = 10;
        double x = area.width() * PREVIEW_LEGEND_SHARE;
        for (const QColor& color : swatches) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawRoundedRect(QRectF(x, area.bottom() - size - 4, size, size), 2, 2);
            x += size + 4;
        }
        for (int i = 0; i < PREVIEW_HOUR_SHADES; ++i) {
            QColor color = colors.hoursHigh;
            color.setAlphaF(PREVIEW_LIGHTEST_HOUR_OPACITY +
                            ((1.0F - PREVIEW_LIGHTEST_HOUR_OPACITY) * static_cast<float>(i) /
                             static_cast<float>(PREVIEW_HOUR_SHADES - 1)));
            painter.setBrush(i == 0 ? colors.hoursLow : color);
            painter.drawRect(QRectF((area.width() * PREVIEW_LEGEND_SHARE) + (i * PREVIEW_HOUR_STEP),
                                    area.top() + PREVIEW_HOURS_TOP, PREVIEW_HOUR_SIDE,
                                    PREVIEW_HOUR_SIDE));
        }
        painter.setPen(colors.text);
        QFont small = font();
        small.setPointSizeF(
            std::max(PREVIEW_SMALL_MIN_POINTS, small.pointSizeF() * PREVIEW_SMALL_SCALE));
        painter.setFont(small);
        painter.drawText(QPointF((area.width() * PREVIEW_LEGEND_SHARE) + PREVIEW_WORDS_LEFT,
                                 area.top() + PREVIEW_WORDS_BASELINE),
                         stats_painter::number(PREVIEW_WORDS));
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(colors.frame, 1));
        painter.drawRect(area);
    }

private:
    std::function<StatsColors()> m_colors;
};

/// @brief The color of @p key in @p theme; invalid when it has none
QColor themeColorOf(const core::Theme& theme, const std::string& key)
{
    const auto found = theme.editor.find(key);
    return found != theme.editor.end() ? found->second : QColor();
}

/// @brief The writer's own color of @p key in the theme @p name, else the theme's
QColor ownOrThemeColor(const std::string& name, const core::Theme& theme, const std::string& key)
{
    const auto own = core::SettingsManager::getInstance().get<std::string>(
        core::ThemeManager::editorColorSetting(name, key), std::string());
    const QColor ownColor(QString::fromStdString(own));
    return ownColor.isValid() ? ownColor : themeColorOf(theme, key);
}

/// @brief The colors the fields of a theme show (in the order of StatsColors::keys()), with
///        the fill under the lines
StatsColors colorsShown(const std::vector<ColorConfigWidget*>& widgets, int fillOpacity)
{
    StatsColors colors;
    const std::vector<QColor StatsColors::*> members{
        &StatsColors::background, &StatsColors::grid,       &StatsColors::frame,
        &StatsColors::line,       &StatsColors::goal,       &StatsColors::done,
        &StatsColors::muchFast,   &StatsColors::muchSlow,   &StatsColors::littleFast,
        &StatsColors::littleSlow, &StatsColors::hoursLow,   &StatsColors::hoursHigh,
        &StatsColors::text};
    for (std::size_t i = 0; i < members.size() && i < widgets.size(); ++i) {
        colors.*members[i] = widgets[i]->color();
    }
    colors.fillOpacity = fillOpacity;
    return colors;
}

}  // namespace

// =============================================================================
// StatsSettingsPage
// =============================================================================

StatsSettingsPage::StatsSettingsPage(QWidget* parent)
    : SettingsPage(parent)
{
}

QCheckBox* StatsSettingsPage::addOption(QLayout* layout, const QString& text,
                                        const std::string& key, const QString& note)
{
    auto* box = new QCheckBox(text);
    if (auto* form = qobject_cast<QFormLayout*>(layout)) {
        form->addRow(box);
    } else {
        layout->addWidget(box);
    }
    bind(box, key);
    if (!note.isEmpty()) {
        alignWithText(addNote(layout, note), box);
    }
    return box;
}

QLabel* StatsSettingsPage::addIntro(const QString& text)
{
    return addNote(pageLayout(), text);
}

QFormLayout* StatsSettingsPage::addAdvanced(const QString& title)
{
    QFormLayout* form = addAdvancedGroup(title);
    m_advancedGroup = qobject_cast<QGroupBox*>(form->parentWidget());
    return form;
}

// =============================================================================
// Bar and Panel
// =============================================================================

StatsBarPage::StatsBarPage(QWidget* parent)
    : StatsSettingsPage(parent)
{
    //: In Polish: Pasek statystyk nad kartami tekstów, panel „Statystyki” i pasek stanu. Kolory
    //: są na stronie „Kolory”.
    addIntro(tr("The statistics bar above the tabs of the texts, the Statistics panel and the "
                "status bar. The colors are on the Colors page."));

    QFormLayout* bar = addGroup(tr("Statistics Bar"));
    addOption(bar, tr("&Show the statistics bar"), "stats.bar.show",
              tr("Above the tabs of the texts. The button on the toolbar and the View menu show "
                 "and hide it too."));
    //: The look of the statistics bar. In Polish: &Wygląd:
    addChoice(bar, tr("&Look:"),
              {{.text = tr("Graph"), .value = QStringLiteral("graph")},
               //: In Polish: Jeden wiersz
               {.text = tr("One line"), .value = QStringLiteral("line")}},
              "stats.bar.mode")
        ->setObjectName(QStringLiteral("statsBarLook"));
    addFieldNote(bar, tr("The button in the top right corner of the bar switches it too."));
    QSpinBox* height =
        numberBox(WritingStatsBar::MIN_GRAPH_HEIGHT, MAX_BAR_GRAPH_HEIGHT, tr(" px"));
    addField(bar, tr("Graph &height:"), height, "stats.bar.height");
    addFieldNote(bar, tr("At least %1 px.").arg(WritingStatsBar::MIN_GRAPH_HEIGHT));
    //: In Polish: T&eksty na wykresie:
    addChoice(bar, tr("Te&xts on the graph:"),
              //: In Polish: Po prawej
              {{.text = tr("On the right"), .value = QStringLiteral("right")},
               //: In Polish: Po lewej
               {.text = tr("On the left"), .value = QStringLiteral("left")}},
              "stats.bar.textSide")
        ->setObjectName(QStringLiteral("statsBarTextSide"));
    auto* shown = new QWidget();
    auto* shownLayout = new QVBoxLayout(shown);
    shownLayout->setContentsMargins(0, 0, 0, 0);
    QCheckBox* words = addOption(shownLayout, tr("&Words today and the pace of work"),
                                 "stats.bar.showWords");
    addOption(shownLayout, tr("&Time of writing"), "stats.bar.showTime");
    addOption(shownLayout, tr("&Days in a row"), "stats.bar.showStreak");
    auto* shownLabel = new QLabel(tr("Show:"));
    shownLabel->setBuddy(words);
    bar->addRow(shownLabel, shown);
    QComboBox* mini = valueCombo({{tr("Today"), "day"},
                                  {tr("The last 7 days"), "7"},
                                  {tr("The last 30 days"), "30"}});
    addField(bar, tr("&Mini graph in one line:"), mini, "stats.bar.miniGraph");
    addFieldNote(bar, tr("A click on the mini graph switches it too: today, 7 or 30 days."));

    QFormLayout* panel = addGroup(tr("Statistics Panel"));
    // In two columns: three are too wide for the settings on a small screen
    auto* views = new QWidget();
    auto* viewsLayout = new QGridLayout(views);
    viewsLayout->setContentsMargins(0, 0, 0, 0);
    const std::vector<std::pair<QString, std::string>> panelViews{
        {tr("Today"), "stats.panel.today"},     {tr("Week"), "stats.panel.week"},
        {tr("30 days"), "stats.panel.month"},   {tr("Book"), "stats.panel.book"},
        //: The view of the Statistics panel. In Polish: Kiedy piszesz
        {tr("When you write"), "stats.panel.hours"},
        {tr("Achievements"), "stats.panel.awards"}};
    QCheckBox* firstView = nullptr;
    for (std::size_t i = 0; i < panelViews.size(); ++i) {
        auto* box = new QCheckBox(panelViews[i].first);
        bind(box, panelViews[i].second);
        viewsLayout->addWidget(box, static_cast<int>(i / 2), static_cast<int>(i % 2));
        if (firstView == nullptr) {
            firstView = box;
        }
    }
    auto* viewsLabel = new QLabel(tr("Views in the panel:"));
    viewsLabel->setBuddy(firstView);
    panel->addRow(viewsLabel, views);
    addFieldNote(panel, tr("Hidden views take no room in the panel."));

    QFormLayout* status = addGroup(tr("Status Bar"));
    // Short: the widest row of the page sets how narrow the settings can be
    addOption(status, tr("Time of writing and d&ays in a row"), "stats.statusBar",
              tr("Beside the words and the reading time, at the bottom of the window."));

    QFormLayout* advanced = addAdvanced(tr("Graph of the Bar"));
    std::vector<std::pair<QString, json>> fromHours;
    std::vector<std::pair<QString, json>> toHours;
    for (int hour = 0; hour <= core::HOURS_PER_DAY; ++hour) {
        const QString text = QStringLiteral("%1:00").arg(hour);
        if (hour < core::HOURS_PER_DAY) {
            fromHours.emplace_back(text, hour);
        }
        if (hour > 0) {
            toHours.emplace_back(text, hour);
        }
    }
    QComboBox* from = valueCombo(fromHours);
    QComboBox* to = valueCombo(toHours);
    bind(from, "stats.bar.fromHour");
    bind(to, "stats.bar.toHour");
    from->setAccessibleName(tr("From"));
    to->setAccessibleName(tr("To"));
    auto* hoursLabel = new QLabel(tr("Ho&urs: from"));
    hoursLabel->setBuddy(from);
    advanced->addRow(hoursLabel, rowOf({from, new QLabel(tr("to")), to}));
    addFieldNote(advanced, tr("When you write outside these hours, the graph widens by itself."));
    // The pieces of the graph the writer chooses from, in minutes
    const std::vector<std::pair<QString, json>> pieceMinutes{
        {tr("5 min"), 5}, {tr("10 min"), 10}, {tr("15 min"), 15}, {tr("20 min"), 20},
        {tr("30 min"), 30}};
    QComboBox* piece = valueCombo(pieceMinutes);
    addField(advanced, tr("&Piece of the graph:"), piece, "stats.bar.pieceMinutes");
    addFieldNote(advanced, tr("The graph shows the words written in each piece."));
    auto* lines = new QWidget();
    auto* linesLayout = new QVBoxLayout(lines);
    linesLayout->setContentsMargins(0, 0, 0, 0);
    QCheckBox* pieces = addOption(linesLayout, tr("Words in &each piece"), "stats.bar.showPieces");
    addOption(linesLayout, tr("Words today with the li&ne of the goal"),
              "stats.bar.showCumulative");
    auto* linesLabel = new QLabel(tr("Lines:"));
    linesLabel->setBuddy(pieces);
    advanced->addRow(linesLabel, lines);

    pageLayout()->addStretch();
}

// =============================================================================
// Counting
// =============================================================================

void StatsCountingPage::addClippingsOption(QFormLayout* counting, const QComboBox* goal)
{
    // For the words added, which a cut lowers as a deletion: the fragment waits in the
    // Workshop. With all the words written nothing lowers them.
    auto* option = new QWidget();
    option->setObjectName(QStringLiteral("statsClippingsKeepWordsRow"));
    auto* layout = new QVBoxLayout(option);
    layout->setContentsMargins(0, 0, 0, 0);
    //: Under the list "Counted" of Settings > Statistics and Goals > Counting. In Polish:
    //: Wycięcie do wycinków &nie jest usunięciem
    QCheckBox* keepWords = addOption(layout, tr("Cutting to the clippings is &not deleting"),
                                     core::Clippings::KEEP_WORDS_SETTING,
                                     //: In Polish: Wycięte słowa trafiają do Warsztatu, więc
                                     //: słowa dnia się nie zmieniają. Wstawienie wycinka z
                                     //: powrotem liczy się jak wklejenie.
                                     tr("The words cut go to the Workshop, so the words of the "
                                        "day stay as they were. Inserting a clipping back "
                                        "counts as a paste."));
    keepWords->setObjectName(QStringLiteral("statsClippingsKeepWords"));
    // In line with the list, under the note of the choice
    counting->addRow(QString(), option);
    const auto sync = [goal, keepWords]() {
        keepWords->setEnabled(goal->currentData().toString() == QLatin1String("net"));
    };
    connect(goal, &QComboBox::currentIndexChanged, this, sync);
    whenLoaded(sync);
}

StatsCountingPage::StatsCountingPage(QWidget* parent)
    : StatsSettingsPage(parent)
{
    //: In Polish: Jak program liczy słowa, czas pisania i dni z rzędu. Same cele i terminy
    //: ustawiasz na karcie „Cele i terminy pisania” (Narzędzia > Cele i terminy pisania).
    addIntro(tr("How the program counts the words, the time of writing and the days in a row. "
                "The goals and the deadlines themselves are on the tab Writing Goals and "
                "Deadlines (Tools > Writing Goals and Deadlines)."));

    QFormLayout* counting = addGroup(tr("What Counts toward the Goal"));
    //: What counts toward the goal. In Polish: &Liczone:
    QComboBox* goal = narrow(addChoice(counting, tr("&Counted:"),
              {{.text = tr("Words added: written minus deleted"), .value = QStringLiteral("net"),
                .note = tr("When you delete a paragraph, the words of the day go down.")},
               {.text = tr("All the words written"), .value = QStringLiteral("written"),
                .note = tr("Deleting does not lower the words of the day.")}},
              "stats.goalCounting"));
    goal->setObjectName(QStringLiteral("statsGoalCounting"));
    addClippingsOption(counting, goal);

    QFormLayout* books = addGroup(tr("Daily and Weekly Goal"));
    //: The words of which books count toward the daily and the weekly goal. In Polish:
    //: &Słowa z:
    narrow(addChoice(books, tr("Words &from:"),
                     //: In Polish: Wszystkich książek
                     {{.text = tr("All the books"),
                       .value = true,
                       .note = tr("The goal is your habit of writing, not that of one book.")},
                      //: In Polish: Tylko otwartej książki
                      {.text = tr("The open book only"), .value = false}},
                     "stats.dailyGoalAllBooks"))
        ->setObjectName(QStringLiteral("statsDailyGoalBooks"));

    QFormLayout* pasted = addGroup(tr("Pasted Text"));
    //: In Polish: Wliczaj wklejony tekst do statystyk
    addOption(pasted, tr("Count &pasted text in the statistics"), "stats.countPasted",
              //: In Polish: Wklejony albo upuszczony tekst to nie pisanie: nie liczy się do
              //: słów dnia, celów, dni z rzędu ani odznak. Długość książki liczy cały tekst.
              //: To samo pole jest na dole panelu „Statystyki”.
              tr("Text pasted or dropped is not writing: it does not count toward the words "
                 "of the day, the goals, the days in a row or the badges. The length of the "
                 "book counts the whole text. The same box is at the foot of the Statistics "
                 "panel."));

    QFormLayout* streak = addGroup(tr("Days in a Row"));
    //: In Polish: Dzi&eń się liczy, gdy:
    QComboBox* rule = narrow(addChoice(
        streak, tr("A day counts &when you:"),
        //: In Polish: napiszesz co najmniej tyle słów
        {{.text = tr("write at least so many words"), .value = QStringLiteral("minimumWords")},
         //: In Polish: osiągniesz cel dzienny
         {.text = tr("reach the daily goal"), .value = QStringLiteral("dailyGoal")}},
        "stats.streakRule"));
    rule->setObjectName(QStringLiteral("statsStreakRule"));
    auto* minimum = numberBox(1, MAX_GOAL_WORDS);
    minimum->setObjectName(QStringLiteral("statsStreakMinimum"));
    bind(minimum, "stats.streakMinimumWords");
    minimum->setAccessibleName(tr("Words a day"));
    //: The words a day of the days in a row. In Polish: &Co najmniej:
    auto* minimumLabel = new QLabel(tr("&At least:"));
    minimumLabel->setBuddy(minimum);
    streak->addRow(minimumLabel, rowOf({minimum, new QLabel(tr("words"))}));
    addFieldNote(streak, tr("Days off do not break the run."));
    // The words wait while the daily goal decides
    const auto syncMinimum = [rule, minimum, minimumLabel]() {
        const bool words = rule->currentData().toString() == QLatin1String("minimumWords");
        minimum->setEnabled(words);
        minimumLabel->setEnabled(words);
    };
    connect(rule, &QComboBox::currentIndexChanged, this, syncMinimum);
    whenLoaded(syncMinimum);

    QFormLayout* advanced = addAdvanced(tr("Details of Counting"));
    auto* dayEnd = new QTimeEdit();
    dayEnd->setDisplayFormat(QStringLiteral("H:mm"));
    dayEnd->setTimeRange(QTime(0, 0), QTime(LATEST_DAY_END_HOUR, 0));
    auto* dayEndLabel = new QLabel(tr("Writing day &ends at:"));
    dayEndLabel->setBuddy(dayEnd);
    advanced->addRow(dayEndLabel, rowOf({dayEnd}));
    Binding dayStart;
    dayStart.key = []() { return std::string("stats.dayStart"); };
    dayStart.stored = []() {
        return json(core::SettingsManager::getInstance().get<int>("stats.dayStart"));
    };
    dayStart.shown = [dayEnd]() { return json(minutesAfterMidnight(dayEnd->time())); };
    dayStart.show = [dayEnd](const json& value) {
        dayEnd->setTime(timeAfterMidnight(value.get<int>()));
    };
    dayStart.store = [](const json& value) {
        core::SettingsManager::getInstance().set<int>("stats.dayStart", value.get<int>());
    };
    bindCustom(std::move(dayStart));
    addFieldNote(advanced, tr("The words written after midnight, until this hour, still count "
                              "to the day before."));
    QSpinBox* idle = numberBox(1, MAX_IDLE_MINUTES, tr(" min"));
    auto* idleLabel = new QLabel(tr("Time of writing &stops after:"));
    idleLabel->setBuddy(idle);
    advanced->addRow(idleLabel, rowOf({idle, new QLabel(tr("without writing"))}));
    bind(idle, "stats.idleMinutes");
    addFieldNote(advanced, tr("A longer pause does not count as time of writing."));
    auto* skip = new QCheckBox(tr("Do not count &large changes at once, over"));
    bind(skip, "stats.skipLargeChanges");
    QSpinBox* large = numberBox(MIN_LARGE_CHANGE_WORDS, MAX_GOAL_WORDS);
    large->setAccessibleName(tr("Words of a large change"));
    bind(large, "stats.largeChangeWords");
    // The words beside the box, or under it in a narrow window
    advanced->addRow(skip, rowOf({large, new QLabel(tr("words"))}));
    //: In Polish: Wycięcie, przywrócenie wersji albo „Zamień wszystko” to nie pisanie.
    QLabel* skipNote = addNote(advanced, tr("Cutting, restoring a version or Replace All is not "
                                            "writing."));
    alignWithText(skipNote, skip);
    connect(skip, &QCheckBox::toggled, large, &QWidget::setEnabled);
    whenLoaded([skip, large]() { large->setEnabled(skip->isChecked()); });
    pageLayout()->addStretch();
}

// =============================================================================
// Notifications
// =============================================================================

StatsNotificationsPage::StatsNotificationsPage(QWidget* parent)
    : StatsSettingsPage(parent)
{
    //: In Polish: Wiadomości pokazują się tam, gdzie powiadomienia programu: domyślnie na pasku
    //: na dole okna (Ustawienia > Powiadomienia).
    addIntro(tr("The messages show where the program's notifications do: by default in the bar "
                "at the bottom of the window (Settings > Notifications)."));

    QFormLayout* messages = addGroup(tr("Messages"));
    addOption(messages, tr("&Daily goal reached"), "stats.notify.dailyGoal");
    //: In Polish: Pokazuj pa&nel „Statystyki”
    addOption(messages, tr("Show the Statistics &panel"), "stats.notify.showPanel",
              //: In Polish: Gdy cel dzienny zostanie osiągnięty, panel otwiera się na widoku
              //: „Dzisiaj”.
              tr("When the daily goal is reached, the panel opens on the view Today."));
    addOption(messages, tr("&Weekly goal reached"), "stats.notify.weeklyGoal");
    // The days under the box, in line with its text: in one row they are too wide in Polish for
    // the settings on a small screen
    auto* deadline = new QCheckBox(tr("A deadline is &coming"));
    bind(deadline, "stats.notify.deadline");
    QSpinBox* days = numberBox(1, MAX_DEADLINE_NOTICE_DAYS);
    days->setAccessibleName(tr("Days before the deadline"));
    bind(days, "stats.notify.deadlineDays");
    messages->addRow(deadline);
    QWidget* daysRow = rowOf({days, new QLabel(tr("days before"))});
    alignWithText(daysRow, deadline);
    messages->addRow(daysRow);
    alignWithText(addNote(messages, tr("The deadline of the book and the deadlines on the tab "
                                       "Writing Goals and Deadlines.")),
                  deadline);
    connect(deadline, &QCheckBox::toggled, days, &QWidget::setEnabled);
    whenLoaded([deadline, days]() { days->setEnabled(deadline->isChecked()); });

    QFormLayout* summary = addGroup(tr("Summary of the Session"));
    //: In Polish: Pokazuj &podsumowanie sesji
    addOption(summary, tr("Show a &summary of the session"), "stats.sessionSummary",
              //: In Polish: Przy zamknięciu książki albo programu: słowa, czas pisania i postęp
              //: celu dnia.
              tr("When the book or the program closes: the words, the time of writing and the "
                 "progress of the goal of the day."));

    QFormLayout* awards = addGroup(tr("Badges and Challenges"));
    addOption(awards, tr("&Badges"), "stats.badges",
              tr("For days in a row, for words and for goals reached."));
    addOption(awards, tr("C&hallenges"), "stats.challenges",
              tr("For those who like them, e.g. 50,000 words in a month."));
    pageLayout()->addStretch();
}

// =============================================================================
// Colors
// =============================================================================

StatsColorsPage::StatsColorsPage(QWidget* parent)
    : StatsSettingsPage(parent)
{
    //: In Polish: Kolory wykresów, paska celu dziennego i tempa pracy. Każdy motyw programu
    //: ma własne kolory; program używa tych, które pasują do bieżącego motywu.
    addIntro(tr("The colors of the graphs, of the bar of the daily goal and of the pace of "
                "work. Each theme of the program has its own; the program uses those of the "
                "theme in use."));
    QStringList themes = core::ThemeManager::getInstance().getAvailableThemes();
    // The light theme first, as the Theme page lists them
    themes.sort();
    std::ranges::stable_sort(themes, [](const QString& a, const QString& b) {
        return a == QLatin1String("Light") && b != QLatin1String("Light");
    });
    for (const QString& theme : themes) {
        addTheme(theme);
    }
    pageLayout()->addStretch();
}

void StatsColorsPage::addTheme(const QString& themeName)
{
    core::Theme theme;
    try {
        theme = core::ThemeManager::getInstance().loadTheme(themeName);
    } catch (const std::exception&) {
        return;
    }
    const bool dark = core::isDarkColor(theme.palette.window);
    QFormLayout* form = addGroup(themeTitle(themeName));
    const std::string name = themeName.toStdString();

    const std::vector<QString> labels = colorLabels();
    const std::vector<std::string>& keys = StatsColors::keys();
    // The colors that follow the theme's color lie over the background of the graphs: the
    // writer's own colors of this theme, or the theme's
    const QColor themePrimary(
        QString::fromStdString(core::SettingsManager::getInstance().getIconColorPrimaryForTheme(
            name, theme.colors.primary.name().toStdString())));
    const QColor background = ownOrThemeColor(name, theme, keys.front());
    auto widgets = std::make_shared<std::vector<ColorConfigWidget*>>();
    auto* restoreRow = new QHBoxLayout();
    auto* restore = new QPushButton(tr("Restore Default Colors"));
    std::vector<std::function<void()>> restorers;
    for (std::size_t i = 0; i < keys.size() && i < labels.size(); ++i) {
        const std::string& key = keys[i];
        const QColor themeColor = StatsColors::followsTheme(key)
                                      ? StatsColors::themeDefault(key, themePrimary, background)
                                      : themeColorOf(theme, key);
        ColorConfigWidget* widget = addColor(form, labels[i], name, key, themeColor);
        widgets->push_back(widget);
        restorers.emplace_back([widget, themeColor]() { widget->setColor(themeColor); });
    }

    // The fill under the lines
    const int defaultFill = StatsColors::defaultFillOpacity(dark);
    QSpinBox* fill = addFill(form, name, defaultFill);
    restorers.emplace_back([fill, defaultFill]() { fill->setValue(defaultFill); });

    // The preview of the colors shown
    auto* preview = new StatsPreview(
        [widgets, fill]() { return colorsShown(*widgets, fill->value()); });
    form->addRow(tr("Preview:"), preview);
    for (ColorConfigWidget* widget : *widgets) {
        connect(widget, &ColorConfigWidget::colorChanged, preview,
                qOverload<>(&QWidget::update));
    }
    connect(fill, qOverload<int>(&QSpinBox::valueChanged), preview,
            qOverload<>(&QWidget::update));

    restoreRow->addWidget(restore);
    restoreRow->addStretch();
    form->addRow(restoreRow);
    connect(restore, &QPushButton::clicked, this, [restorers]() {
        for (const auto& restoreOne : restorers) {
            restoreOne();
        }
    });
}

QString StatsColorsPage::themeTitle(const QString& themeName)
{
    if (themeName == QLatin1String("Light")) {
        return tr("Colors of the Light Theme");
    }
    if (themeName == QLatin1String("Dark")) {
        return tr("Colors of the Dark Theme");
    }
    return tr("Colors of the Theme %1").arg(themeName);
}

std::vector<QString> StatsColorsPage::colorLabels()
{
    return {
        tr("Background of the graphs"),
        tr("Grid"),
        tr("Frame of the graphs"),
        tr("Line and fill of the graphs"),
        tr("Line of the goal"),
        tr("Goal reached"),
        //: In Polish: Tempo: więcej i szybciej niż zwykle
        tr("Pace: more and faster than usual"),
        //: In Polish: Tempo: więcej, ale wolniej
        tr("Pace: more, but slower"),
        //: In Polish: Tempo: głównie poprawki
        tr("Pace: mostly corrections"),
        //: In Polish: Tempo: mniej i wolniej niż zwykle
        tr("Pace: less and slower than usual"),
        //: In Polish: Kiedy piszesz: najmniej słów
        tr("When you write: the fewest words"),
        //: In Polish: Kiedy piszesz: najwięcej słów
        tr("When you write: the most words"),
        tr("Texts on the graphs"),
        //: In Polish: Odznaki: brązowa
        tr("Badges: bronze"),
        //: In Polish: Odznaki: srebrna
        tr("Badges: silver"),
        //: In Polish: Odznaki: złota
        tr("Badges: gold"),
        //: In Polish: Odznaki: platynowa
        tr("Badges: platinum"),
        //: In Polish: Harmonogram: pasek pisania
        tr("Schedule: bar of writing"),
        //: In Polish: Harmonogram: pasek poprawek
        tr("Schedule: bar of revisions"),
        //: In Polish: Harmonogram: dziś
        tr("Schedule: today"),
        //: In Polish: Harmonogram: po terminie
        tr("Schedule: late"),
    };
}

ColorConfigWidget* StatsColorsPage::addColor(QFormLayout* form, const QString& label,
                                             const std::string& name, const std::string& key,
                                             const QColor& themeColor)
{
    auto* widget = new ColorConfigWidget(label);
    form->addRow(widget);
    Binding binding;
    binding.key = [name, key]() { return core::ThemeManager::editorColorSetting(name, key); };
    binding.stored = [name, key, themeColor]() {
        const QColor stored(QString::fromStdString(
            core::SettingsManager::getInstance().get<std::string>(
                core::ThemeManager::editorColorSetting(name, key), std::string())));
        return json((stored.isValid() ? stored : themeColor).name().toStdString());
    };
    binding.shown = [widget]() { return json(widget->color().name().toStdString()); };
    binding.show = [widget](const json& value) {
        widget->setColor(QColor(QString::fromStdString(value.get<std::string>())));
    };
    binding.store = [name, key, themeColor](const json& value) {
        // The theme's own color is not kept: the theme decides it again
        auto& settings = core::SettingsManager::getInstance();
        const std::string setting = core::ThemeManager::editorColorSetting(name, key);
        const QColor color(QString::fromStdString(value.get<std::string>()));
        if (color == themeColor) {
            settings.removeKey(setting);
        } else {
            settings.set<std::string>(setting, color.name().toStdString());
        }
    };
    bindCustom(std::move(binding));
    return widget;
}

QSpinBox* StatsColorsPage::addFill(QFormLayout* form, const std::string& name, int defaultFill)
{
    QSpinBox* fill = numberBox(0, MAX_FILL_OPACITY, tr(" %"));
    // The label repeats in the group of each theme: no access key, which would reach only one
    // of them, as the colors above it have none
    //: In the group of each theme, without an access key. In Polish: Wypełnienie pod liniami:
    auto* fillLabel = new QLabel(tr("Fill under the lines:"));
    setLabelOf(fillLabel, fill);  // outside the row of the field
    form->addRow(fillLabel, rowOf({fill}));
    const std::string fillKey = StatsColors::fillOpacitySetting(name);
    Binding fillBinding;
    fillBinding.key = [fillKey]() { return fillKey; };
    fillBinding.stored = [fillKey, defaultFill]() {
        return json(core::SettingsManager::getInstance().get<int>(fillKey, defaultFill));
    };
    fillBinding.shown = [fill]() { return json(fill->value()); };
    fillBinding.show = [fill](const json& value) { fill->setValue(value.get<int>()); };
    fillBinding.store = [fillKey, defaultFill](const json& value) {
        auto& settings = core::SettingsManager::getInstance();
        if (value.get<int>() == defaultFill) {
            settings.removeKey(fillKey);
        } else {
            settings.set<int>(fillKey, value.get<int>());
        }
    };
    bindCustom(std::move(fillBinding));
    return fill;
}

}  // namespace kalahari::gui
