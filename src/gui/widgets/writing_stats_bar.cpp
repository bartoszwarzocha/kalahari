// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_bar.cpp
/// @brief The statistics bar above the tabs of the texts

#include "kalahari/gui/widgets/writing_stats_bar.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/editor/render_context.h"
#include "kalahari/gui/widgets/stats_painter.h"
#include "kalahari/gui/writing_stats_model.h"

#include <QEvent>
#include <QHelpEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>

namespace kalahari::gui {

namespace {

/// The room of the column of the buttons on the right of the graph
constexpr int BUTTONS_ROOM = 24;
/// The gap between the texts in the line
constexpr int LINE_GAP = 8;
/// The days of the mini graph of a month (that of a week has the days of a week)
constexpr int MONTH_DAYS = 30;
/// The width of the mini graph of a week, and of the others
constexpr int MINI_WEEK_WIDTH = 44;
constexpr int MINI_WIDTH = 60;
/// The height of the mini graph
constexpr int MINI_HEIGHT = 13;
/// The gap between the mini graph and its text, and the room after the text
constexpr int MINI_TEXT_GAP = 4;
constexpr int MINI_TEXT_END = 8;
/// The narrowest the data of the graph are
constexpr double MIN_PLOT_WIDTH = 60;
/// The top of the data of the graph
constexpr double PLOT_TOP = 5;
/// The width the bar asks for, and the narrowest it takes
constexpr int BAR_WIDTH = 400;
constexpr int BAR_MIN_WIDTH = 120;
/// The icons of the buttons
constexpr int BUTTON_ICON_SIZE = 14;
/// The small texts are not smaller than this, in points or in pixels
constexpr double MIN_SMALL_POINTS = 7.0;
constexpr int MIN_SMALL_PIXELS = 9;
/// The mark before a text: this many times the height of the small font, with this room after
/// it
constexpr double GLYPH_SCALE = 0.8;
constexpr double GLYPH_GAP = 3;
/// The line: the fill of the share of the goal written, and the separators of its texts
constexpr float LINE_FILL_OPACITY = 0.16F;
constexpr float SEPARATOR_OPACITY = 0.45F;

using editor::HALF_PIXEL;

/// @brief The button of the mini graph: the graph and its text, framed under the mouse and
/// with the focus, without a panel that would cover them
class MiniGraphButton : public QToolButton {
public:
    using Paint = std::function<void(QPainter&, const QRect&)>;

    MiniGraphButton(Paint paint, QWidget* parent)
        : QToolButton(parent)
        , m_paint(std::move(paint))
    {
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter(this);
        m_paint(painter, rect());
        if (underMouse() || hasFocus() || isDown()) {
            painter.setRenderHint(QPainter::Antialiasing, true);
            const QColor frame = palette().color(QPalette::Highlight);
            painter.setPen(QPen(frame, 1));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(
                QRectF(rect()).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL), 3, 3);
        }
    }

private:
    Paint m_paint;
};

/// The value of the setting "stats.bar.miniGraph" of the mini graph @p graph
const char* miniGraphSetting(WritingStatsBar::MiniGraph graph)
{
    switch (graph) {
        case WritingStatsBar::MiniGraph::Today:
            return "day";
        case WritingStatsBar::MiniGraph::Month:
            return "30";
        case WritingStatsBar::MiniGraph::Week:
            break;
    }
    return "7";
}

/// The mini graph of the value @p value of the setting "stats.bar.miniGraph" (any other: the week)
WritingStatsBar::MiniGraph miniGraphOfSetting(const std::string& value)
{
    for (const auto graph : {WritingStatsBar::MiniGraph::Today, WritingStatsBar::MiniGraph::Month}) {
        if (value == miniGraphSetting(graph)) {
            return graph;
        }
    }
    return WritingStatsBar::MiniGraph::Week;
}

/// The mini graph a click shows after @p graph: today, the week, the month, today again
WritingStatsBar::MiniGraph nextMiniGraph(WritingStatsBar::MiniGraph graph)
{
    switch (graph) {
        case WritingStatsBar::MiniGraph::Today:
            return WritingStatsBar::MiniGraph::Week;
        case WritingStatsBar::MiniGraph::Week:
            return WritingStatsBar::MiniGraph::Month;
        case WritingStatsBar::MiniGraph::Month:
            break;
    }
    return WritingStatsBar::MiniGraph::Today;
}

}  // namespace

QString WritingStatsBar::Text::plain() const
{
    QString text;
    for (const Run& run : runs) {
        text += run.text;
    }
    return text;
}

WritingStatsBar::WritingStatsBar(WritingStatsModel* model, QWidget* parent)
    : QWidget(parent)
    , m_model(model)
{
    setObjectName(QStringLiteral("writingStatsBar"));
    setAccessibleName(tr("Statistics bar"));
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMouseTracking(true);

    const auto makeButton = [this](const QString& toolTip) {
        auto* button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setFixedSize(BUTTON_SIZE, BUTTON_SIZE);
        button->setIconSize(QSize(BUTTON_ICON_SIZE, BUTTON_ICON_SIZE));
        button->setToolTip(toolTip);
        button->setAccessibleName(toolTip);
        button->setFocusPolicy(Qt::TabFocus);
        return button;
    };
    m_fold = makeButton(QString());
    m_goals = makeButton(tr("Writing Goals and Deadlines"));
    m_panel = makeButton(tr("Statistics panel"));
    m_settings = makeButton(tr("Statistics settings"));
    // Now in the middle of the graph, and back to the day from the left
    m_graphModeButton = makeButton(QString());
    m_graphModeButton->setCheckable(true);
    // The mini graph of the line, a button of the mouse and the keys
    m_mini = new MiniGraphButton(
        [this](QPainter& painter, const QRect& area) { paintMiniGraph(painter, area); }, this);
    m_mini->setFocusPolicy(Qt::TabFocus);
    m_mini->setCursor(Qt::PointingHandCursor);

    connect(m_fold, &QToolButton::clicked, this, [this]() {
        // The writer's choice; a bar folded for a small screen unfolds to the graph it keeps
        const bool unfold = m_folded;
        m_foldedForScreen = false;
        core::SettingsManager::getInstance().set<std::string>("stats.bar.mode",
                                                              unfold ? "graph" : "line");
        refresh();
    });
    connect(m_goals, &QToolButton::clicked, this, &WritingStatsBar::goalsRequested);
    connect(m_panel, &QToolButton::clicked, this, &WritingStatsBar::panelRequested);
    connect(m_settings, &QToolButton::clicked, this, &WritingStatsBar::settingsRequested);
    connect(m_mini, &QToolButton::clicked, this, &WritingStatsBar::cycleMiniGraph);
    connect(m_graphModeButton, &QToolButton::clicked, this, [this](bool nowInMiddle) {
        core::SettingsManager::getInstance().set<std::string>("stats.bar.graphMode",
                                                              nowInMiddle ? "now" : "day");
        refresh();
    });

    if (m_model != nullptr) {
        connect(m_model, &WritingStatsModel::changed, this, &WritingStatsBar::refresh);
        connect(m_model, &WritingStatsModel::goalsChanged, this, &WritingStatsBar::refresh);
        connect(m_model, &QObject::destroyed, this, [this]() { m_model = nullptr; });
    }
    auto& themes = core::ThemeManager::getInstance();
    connect(&themes, &core::ThemeManager::themeChanged, this, &WritingStatsBar::refresh);
    connect(&themes, &core::ThemeManager::editorColorsChanged, this, &WritingStatsBar::refresh);
    connect(&core::ArtProvider::getInstance(), &core::ArtProvider::resourcesChanged, this,
            &WritingStatsBar::updateIcons);

    updateIcons();
    refresh();
}

// =============================================================================
// Settings and numbers
// =============================================================================

void WritingStatsBar::refresh()
{
    const bool wasFolded = m_folded;
    const int oldHeight = graphHeight();
    readSettings();
    readNumbers();
    if (wasFolded != m_folded || oldHeight != graphHeight()) {
        updateGeometry();
    }
    updateIcons();
    layoutParts();
    update();
    m_mini->update();
}

void WritingStatsBar::foldForScreen()
{
    m_foldedForScreen = true;
    refresh();
}

void WritingStatsBar::readSettings()
{
    auto& settings = core::SettingsManager::getInstance();
    m_folded = m_foldedForScreen || settings.get<std::string>("stats.bar.mode") == "line";
    m_graphHeight =
        std::clamp(settings.get<int>("stats.bar.height"), MIN_GRAPH_HEIGHT, MAX_GRAPH_HEIGHT);
    m_textsLeft = settings.get<std::string>("stats.bar.textSide") == "left";
    m_showWords = settings.get<bool>("stats.bar.showWords");
    m_showTime = settings.get<bool>("stats.bar.showTime");
    m_showStreak = settings.get<bool>("stats.bar.showStreak");
    m_showPieces = settings.get<bool>("stats.bar.showPieces");
    m_showCumulative = settings.get<bool>("stats.bar.showCumulative");
    m_miniGraph = miniGraphOfSetting(settings.get<std::string>("stats.bar.miniGraph"));
    m_graphMode = settings.get<std::string>("stats.bar.graphMode") == "now"
                      ? GraphMode::NowInMiddle
                      : GraphMode::Day;
    m_pieceMinutes = settings.get<int>("stats.bar.pieceMinutes");
    m_fromHour = std::clamp(settings.get<int>("stats.bar.fromHour"), 0, core::HOURS_PER_DAY - 1);
    m_toHour = std::clamp(settings.get<int>("stats.bar.toHour"), 1, core::HOURS_PER_DAY);
}

void WritingStatsBar::readNumbers()
{
    m_colors = StatsColors::current();
    m_texts.clear();
    m_lineText = {};
    if (m_model == nullptr) {
        return;
    }
    const core::WritingStatistics statistics = m_model->goalStatistics();
    const QDate today = m_model->today();
    readToday(statistics, today);
    placeHours();
    readMiniGraph(statistics, today);
    makeTexts();
}

void WritingStatsBar::readToday(const core::WritingStatistics& statistics, const QDate& today)
{
    m_counting = m_model->rules().counting;
    m_dayStart = statistics.rules().dayStartMinutes;
    m_pieces = WritingStatsModel::dayPieces(statistics, today, m_pieceMinutes);
    if (!m_pieces.isEmpty()) {
        m_pieceMinutes = core::MINUTES_PER_DAY / static_cast<int>(m_pieces.size());
    }
    const core::WritingTotals totals = statistics.day(today);
    m_words = totals.counted(m_counting);
    m_activeMs = totals.activeMs;
    m_goal = m_model->dailyGoalToday();
    m_streak = statistics.streak(today);
    const QDateTime now = m_model->now();
    m_temperature = statistics.temperature(now);
    m_nowMinute = std::clamp<qint64>(m_model->minutesIntoDay(today, now), 0, core::MINUTES_PER_DAY);
}

void WritingStatsBar::placeHours()
{
    const int piece = m_pieceMinutes;
    // The hours of the settings, wider when the writing or now is outside them
    const auto [from, to] = WritingStatsModel::shownMinutes(m_pieces, piece, m_dayStart,
                                                            m_fromHour, m_toHour,
                                                            static_cast<int>(m_nowMinute));
    m_dayFirstPiece = from / piece;
    m_firstPiece = m_dayFirstPiece;
    m_endPiece = std::max(m_firstPiece + 1, (to + piece - 1) / piece);
    m_fromMinute = static_cast<double>(m_firstPiece) * piece;
    m_toMinute = static_cast<double>(m_endPiece) * piece;
    if (m_graphMode != GraphMode::NowInMiddle) {
        return;
    }
    // The same hours as wide as the day from the left, now in the middle: the hours before the
    // start and after the end of the writing day have no pieces
    const double half = (m_toMinute - m_fromMinute) / 2;
    const int pieces = static_cast<int>(m_pieces.size());
    m_fromMinute = static_cast<double>(m_nowMinute) - half;
    m_toMinute = static_cast<double>(m_nowMinute) + half;
    m_firstPiece = std::clamp(static_cast<int>(std::floor(m_fromMinute / piece)), 0,
                              std::max(0, pieces - 1));
    m_endPiece = std::clamp(static_cast<int>(std::ceil(m_toMinute / piece)), m_firstPiece + 1,
                            std::max(m_firstPiece + 1, pieces));
}

void WritingStatsBar::readMiniGraph(const core::WritingStatistics& statistics, const QDate& today)
{
    // The mini graph of the line
    m_miniValues.clear();
    m_miniSum = 0;
    if (m_miniGraph == MiniGraph::Today) {
        const int nowPiece = static_cast<int>(m_nowMinute / m_pieceMinutes);
        const int last = std::min(nowPiece, static_cast<int>(m_pieces.size()) - 1);
        for (int i = m_dayFirstPiece; i <= last; ++i) {
            m_miniValues.append(std::max(0, m_pieces[i].counted(m_counting)));
        }
        m_miniSum = m_words;
        return;
    }
    const int days = m_miniGraph == MiniGraph::Week ? core::DAYS_PER_WEEK : MONTH_DAYS;
    for (int i = days - 1; i >= 0; --i) {
        const int words = statistics.day(today.addDays(-i)).counted(m_counting);
        m_miniValues.append(std::max(0, words));
        m_miniSum += words;
    }
}

void WritingStatsBar::makeTexts()
{
    const bool done = m_goal > 0 && m_words >= m_goal;
    m_stateColor = done ? m_colors.done : m_colors.temperature(m_temperature);
    if (m_showWords) {
        addWordsTexts(done);
    }
    if (m_showTime) {
        Text time;
        time.hasGlyph = true;
        time.glyph = stats_painter::Glyph::Clock;
        time.glyphColor = m_colors.text;
        time.runs.append({.text = tr("%1 of writing").arg(stats_painter::hoursMinutes(m_activeMs)),
                          .color = m_colors.text});
        m_texts.append(time);
    }
    if (m_showStreak) {
        Text streak;
        streak.hasGlyph = true;
        streak.glyph = stats_painter::Glyph::Flame;
        streak.glyphColor = m_colors.text;
        streak.runs.append({.text = m_streak == 1
                                        //: In Polish: 1 dzień z rzędu
                                        ? tr("1 day in a row")
                                        //: In Polish: %Ln dni z rzędu
                                        : tr("%Ln days in a row", nullptr, m_streak),
                            .color = m_colors.text});
        m_texts.append(streak);
    }
}

void WritingStatsBar::addWordsTexts(bool done)
{
    const QColor wordsColor = m_temperature == core::WritingTemperature::Unknown && !done
                                  ? m_colors.text
                                  : m_stateColor;
    const Text words = wordsText(wordsColor);
    m_texts.append(words);
    m_lineText = words;
    const QString paceName =
        done ? tr("goal reached") : stats_painter::temperatureName(m_temperature);
    if (paceName.isEmpty()) {
        return;
    }
    Text pace;
    pace.hasGlyph = true;
    pace.glyph = done ? stats_painter::Glyph::Check : stats_painter::Glyph::Gauge;
    pace.glyphColor = m_stateColor;
    pace.runs.append({.text = paceName, .color = m_stateColor});
    m_texts.append(pace);
    m_lineText.runs.append({.text = tr(", "), .color = m_colors.text});
    m_lineText.runs.append({.text = paceName, .color = m_stateColor});
}

QString WritingStatsBar::wordsPattern() const
{
    if (m_goal > 0) {
        //: In Polish: %1 z %2 słów
        return tr("%1 of %2 words");
    }
    if (m_words == 1) {
        //: In Polish: %1 słowo
        return tr("%1 word");
    }
    //: In Polish: %1 słowo / %1 słowa / %1 słów
    return tr("%1 words", nullptr, m_words);
}

WritingStatsBar::Text WritingStatsBar::wordsText(const QColor& wordsColor) const
{
    // The words: the numbers in their colors, the rest of the sentence as the language has it
    const QString pattern = wordsPattern();
    static const QRegularExpression PLACEHOLDER(QStringLiteral("%[12]"));
    Text words;
    qsizetype at = 0;
    for (auto match = PLACEHOLDER.globalMatch(pattern); match.hasNext();) {
        const QRegularExpressionMatch found = match.next();
        if (found.capturedStart() > at) {
            words.runs.append(
                {.text = pattern.mid(at, found.capturedStart() - at), .color = m_colors.text});
        }
        if (found.captured() == QLatin1String("%1")) {
            words.runs.append(
                {.text = stats_painter::number(m_words), .color = wordsColor, .bold = true});
        } else {
            words.runs.append({.text = stats_painter::number(m_goal), .color = m_colors.goal});
        }
        at = found.capturedEnd();
    }
    if (at < pattern.size()) {
        words.runs.append({.text = pattern.mid(at), .color = m_colors.text});
    }
    return words;
}

QStringList WritingStatsBar::texts() const
{
    QStringList list;
    for (const Text* text : lineParts()) {
        list.append(text->plain());
    }
    return list;
}

QList<const WritingStatsBar::Text*> WritingStatsBar::lineParts() const
{
    // Folded, the words and the pace of work are one text; the time and the days in a row
    // follow
    QList<const Text*> parts;
    if (m_folded && !m_lineText.runs.isEmpty()) {
        parts.append(&m_lineText);
    }
    for (const Text& text : m_texts) {
        const bool own = text.hasGlyph && (text.glyph == stats_painter::Glyph::Clock ||
                                           text.glyph == stats_painter::Glyph::Flame);
        if (!m_folded || own) {
            parts.append(&text);
        }
    }
    return parts;
}

// =============================================================================
// Sizes and places
// =============================================================================

QFont WritingStatsBar::smallFont(bool bold) const
{
    QFont small = font();
    if (small.pointSizeF() > 0) {
        small.setPointSizeF(
            std::max(MIN_SMALL_POINTS, small.pointSizeF() * stats_painter::SMALL_TEXT_SCALE));
    } else if (small.pixelSize() > 0) {
        small.setPixelSize(
            std::max(MIN_SMALL_PIXELS,
                     static_cast<int>(small.pixelSize() * stats_painter::SMALL_TEXT_SCALE)));
    }
    small.setBold(bold);
    return small;
}

int WritingStatsBar::rowHeight() const
{
    return QFontMetrics(smallFont()).height();
}

int WritingStatsBar::graphHeight() const
{
    // The buttons, and the texts under the line of the goal; on the right, under the button
    // of the graph mode too
    const int buttons = 2 + (4 * BUTTON_SIZE) + 1;
    const int texts = (static_cast<int>(m_texts.size()) * rowHeight()) + 22 + (m_textsLeft ? 0 : 6);
    return std::max({m_graphHeight, MIN_GRAPH_HEIGHT, buttons, texts});
}

QSize WritingStatsBar::sizeHint() const
{
    return {BAR_WIDTH, m_folded ? LINE_HEIGHT : graphHeight()};
}

QSize WritingStatsBar::minimumSizeHint() const
{
    return {BAR_MIN_WIDTH, m_folded ? LINE_HEIGHT : graphHeight()};
}

double WritingStatsBar::textWidth(const Text& text) const
{
    const QFontMetricsF plain(smallFont());
    const QFontMetricsF bold(smallFont(true));
    double width = text.hasGlyph ? (plain.height() * GLYPH_SCALE) + GLYPH_GAP : 0;
    for (const Run& run : text.runs) {
        width += (run.bold ? bold : plain).horizontalAdvance(run.text);
    }
    return width;
}

QString WritingStatsBar::miniGraphText() const
{
    switch (m_miniGraph) {
    case MiniGraph::Today:
        return tr("today: %1").arg(stats_painter::number(m_miniSum));
    case MiniGraph::Week:
        return tr("7 days: %1").arg(stats_painter::number(m_miniSum));
    case MiniGraph::Month:
        return tr("30 days: %1").arg(stats_painter::number(m_miniSum));
    }
    return {};
}

int WritingStatsBar::miniGraphWidth() const
{
    return m_miniGraph == MiniGraph::Week ? MINI_WEEK_WIDTH : MINI_WIDTH;
}

void WritingStatsBar::layoutParts()
{
    const int top = m_folded ? (LINE_HEIGHT - BUTTON_SIZE) / 2 : 2;
    placeButtons(top);
    m_mini->setVisible(m_folded);
    if (m_folded) {
        placeMiniGraph();
        m_plot = {};
        m_textsRect = {};
    } else {
        placeGraph();
    }
}

void WritingStatsBar::placeButtons(int top)
{
    const int w = width();
    // The fold button is always in the top right corner; the others beside it or under it
    m_fold->move(w - 1 - BUTTON_SIZE, top);
    const QList<QToolButton*> others{m_goals, m_panel, m_settings};
    for (int i = 0; i < others.size(); ++i) {
        if (m_folded) {
            others[i]->move(w - 1 - (BUTTON_SIZE * (4 - i)), top);
        } else {
            others[i]->move(w - 1 - BUTTON_SIZE, top + (BUTTON_SIZE * (i + 1)));
        }
    }

    // The button of the graph mode beside the fold button, on the graph only
    m_graphModeButton->move(w - 1 - (2 * BUTTON_SIZE), top);
    m_graphModeButton->setVisible(!m_folded);
}

void WritingStatsBar::placeMiniGraph()
{
    const QFontMetrics metrics(smallFont());
    const QString name = miniGraphText();
    m_miniRect = QRect(4, 2,
                       miniGraphWidth() + MINI_TEXT_GAP + metrics.horizontalAdvance(name) +
                           MINI_TEXT_END,
                       LINE_HEIGHT - 4);
    m_mini->setGeometry(m_miniRect);
    m_mini->setToolTip(tr("%1. Click: today, 7 or 30 days").arg(name));
    m_mini->setAccessibleName(name);
}

void WritingStatsBar::placeGraph()
{
    double textsWidth = 0;
    for (const Text& text : m_texts) {
        textsWidth = std::max(textsWidth, textWidth(text));
    }
    const double box = m_texts.isEmpty() ? 0 : textsWidth + (2 * TEXTS_PADDING);
    const double w = width();
    // The button of the graph mode at the top, left of the column of the buttons: over the
    // texts on the right, which begin under it, or beside the data
    const double modeRoom = BUTTON_SIZE + 2;
    double x0 = 1;
    double x1 = w - BUTTONS_ROOM - std::max(box, modeRoom) - 2;
    if (m_textsLeft) {
        x0 = box + 4;
        x1 = w - BUTTONS_ROOM - modeRoom - 2;
    }
    x1 = std::max(x1, x0 + MIN_PLOT_WIDTH);
    m_plot = QRectF(x0, PLOT_TOP, x1 - x0, graphHeight() - PLOT_TOP - 1);
    placeGraphTexts(box);
}

void WritingStatsBar::placeGraphTexts(double box)
{
    // The texts under the line of the goal, so that it does not cross them
    double textsTop = PLOT_TOP;
    if (m_goal > 0 && m_showCumulative) {
        textsTop = std::round(wordsY(m_goal)) + 2;
    }
    if (!m_textsLeft) {
        textsTop =
            std::max(textsTop, static_cast<double>(m_graphModeButton->geometry().bottom()) + 2);
    }
    const double textsHeight = (static_cast<double>(m_texts.size()) * rowHeight()) + 3;
    textsTop = std::max<double>(2, std::min(textsTop, graphHeight() - textsHeight - 2));
    const double left = m_textsLeft ? 4 : width() - BUTTONS_ROOM - 2 - box;
    m_textsRect = QRectF(left, textsTop, box, textsHeight);
}

void WritingStatsBar::updateIcons()
{
    auto& art = core::ArtProvider::getInstance();
    m_fold->setIcon(art.getIcon(m_folded ? QStringLiteral("common.expandMore")
                                         : QStringLiteral("common.expandLess"),
                                core::IconContext::Menu));
    const QString foldTip = m_folded ? tr("Unfold the bar to the graph")
                                     : tr("Fold the bar to one line");
    m_fold->setToolTip(foldTip);
    m_fold->setAccessibleName(foldTip);
    m_goals->setIcon(art.getIcon(QStringLiteral("tools.writingGoals"), core::IconContext::Menu));
    m_panel->setIcon(art.getIcon(QStringLiteral("menu.statistics"), core::IconContext::Menu));
    m_settings->setIcon(art.getIcon(QStringLiteral("edit.settings"), core::IconContext::Menu));
    m_graphModeButton->setIcon(
        art.getIcon(QStringLiteral("stats.nowInMiddle"), core::IconContext::Menu));
    m_graphModeButton->setChecked(m_graphMode == GraphMode::NowInMiddle);
    //: The button on the graph of the statistics bar, checked or not. In Polish: Teraz
    //: pośrodku – wykres przesuwa się w lewo
    const QString modeTip = tr("Now in the middle: the graph moves to the left");
    m_graphModeButton->setToolTip(modeTip);
    m_graphModeButton->setAccessibleName(modeTip);
}

void WritingStatsBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    layoutParts();
}

void WritingStatsBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::LanguageChange) {
        refresh();
    }
}

// =============================================================================
// Painting
// =============================================================================

void WritingStatsBar::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    painter.fillRect(rect(), m_colors.background);
    if (m_folded) {
        paintLine(painter);
    } else {
        paintGraph(painter);
    }
}

double WritingStatsBar::xOfMinute(double minute) const
{
    return m_plot.left() +
           ((minute - m_fromMinute) / std::max(1.0, m_toMinute - m_fromMinute) * m_plot.width());
}

double WritingStatsBar::drawText(QPainter& painter, const Text& text, double x,
                                 double baseline) const
{
    const QFont plain = smallFont();
    const QFont bold = smallFont(true);
    const QFontMetricsF metrics(plain);
    if (text.hasGlyph) {
        const double size = metrics.height() * GLYPH_SCALE;
        stats_painter::drawGlyph(
            painter, text.glyph,
            QRectF(x, baseline - metrics.ascent() + ((metrics.ascent() - size) / 2) + 1, size, size),
            text.glyphColor);
        x += size + GLYPH_GAP;
    }
    for (const Run& run : text.runs) {
        painter.setFont(run.bold ? bold : plain);
        painter.setPen(run.color);
        painter.drawText(QPointF(x, baseline), run.text);
        x += QFontMetricsF(run.bold ? bold : plain).horizontalAdvance(run.text);
    }
    return x;
}

void WritingStatsBar::paintLine(QPainter& painter)
{
    const double w = width();
    const double h = height();

    // The line fills up with the color of the pace of work as the words of the day grow
    if (m_goal > 0) {
        const double share = std::clamp(static_cast<double>(m_words) / m_goal, 0.0, 1.0);
        QColor fill = m_stateColor;
        fill.setAlphaF(LINE_FILL_OPACITY);
        painter.fillRect(QRectF(0, 0, w * share, h), fill);
        painter.fillRect(QRectF(0, h - 2, w * share, 2), m_stateColor);
    }

    const QFontMetricsF metrics(smallFont());
    const double baseline = ((h - metrics.height()) / 2) + metrics.ascent();

    // The texts, as far as there is room before the buttons
    const double end = w - 1 - (4 * BUTTON_SIZE) - 6;
    double x = m_miniRect.right() + LINE_GAP;
    painter.save();
    painter.setClipRect(QRectF(x, 0, std::max(0.0, end - x), h));
    QColor separator = m_colors.text;
    separator.setAlphaF(SEPARATOR_OPACITY);
    for (const Text* text : lineParts()) {
        painter.setFont(smallFont());
        painter.setPen(separator);
        painter.drawText(QPointF(x, baseline), QStringLiteral("|"));
        x += metrics.horizontalAdvance(QStringLiteral("|")) + LINE_GAP;
        x = drawText(painter, *text, x, baseline) + LINE_GAP;
    }
    painter.restore();
}

void WritingStatsBar::paintMiniGraph(QPainter& painter, const QRect& area) const
{
    const QFontMetricsF metrics(smallFont());
    const double baseline = ((area.height() - metrics.height()) / 2) + metrics.ascent();
    const QRectF graph(3, static_cast<double>(area.height() - MINI_HEIGHT) / 2, miniGraphWidth(),
                       MINI_HEIGHT);
    QList<double> values;
    double top = 1;
    for (const int v : m_miniValues) {
        values.append(v);
        top = std::max<double>(top, v);
    }
    stats_painter::drawArea(painter, graph, values, top, m_colors.line, m_colors.fill());
    painter.setFont(smallFont());
    painter.setPen(m_colors.text);
    painter.drawText(QPointF(graph.right() + 4, baseline), miniGraphText());
}

// =============================================================================
// Tooltips and the mini graph
// =============================================================================

int WritingStatsBar::pieceAt(double x) const
{
    if (m_folded || !m_plot.isValid() || x < m_plot.left() || x >= m_plot.right()) {
        return -1;
    }
    const double minute =
        m_fromMinute + ((x - m_plot.left()) / m_plot.width() * (m_toMinute - m_fromMinute));
    if (minute < 0) {
        return -1;
    }
    const int piece = static_cast<int>(minute / m_pieceMinutes);
    return piece < m_pieces.size() ? piece : -1;
}

QString WritingStatsBar::pieceToolTip(int piece) const
{
    const auto clock = [this](int minute) {
        return WritingStatsModel::clockAt(minute, m_dayStart).toString(QStringLiteral("H:mm"));
    };
    QString time = tr("%1–%2").arg(clock(piece * m_pieceMinutes),
                                   clock((piece + 1) * m_pieceMinutes));
    if (piece * m_pieceMinutes > m_nowMinute) {
        return time;
    }
    const DayPiece& entry = m_pieces[piece];
    if (entry.written == 0 && entry.deleted == 0) {
        return tr("%1: no writing").arg(time);
    }
    //: %1: the hours, %2: the words. In Polish: %1: %2 (napisane %3, usunięte %4)
    return tr("%1: %2 (written %3, deleted %4)")
        .arg(time, stats_painter::words(entry.counted(m_counting)),
             stats_painter::number(entry.written), stats_painter::number(entry.deleted));
}

QString WritingStatsBar::textsToolTip() const
{
    QStringList lines;
    if (m_showWords) {
        lines.append(m_goal > 0
                         //: In Polish: Słowa dziś: %1 z %2 (cel dzienny)
                         ? tr("Words today: %1 of %2 (the daily goal)")
                               .arg(stats_painter::number(m_words), stats_painter::number(m_goal))
                         //: In Polish: Słowa dziś: %1
                         : tr("Words today: %1").arg(stats_painter::number(m_words)));
        if (m_goal > 0 && m_words >= m_goal) {
            //: In Polish: Cel dzienny osiągnięty.
            lines.append(tr("The daily goal is reached."));
        } else if (m_temperature == core::WritingTemperature::Unknown) {
            //: In Polish: Tempo pracy pojawi się po godzinie pisania w poprzednich dniach.
            lines.append(tr("The pace of work shows after an hour of writing on the days "
                            "before."));
        } else {
            //: In Polish: Tempo pracy: %1
            lines.append(tr("Pace of work: %1")
                             .arg(stats_painter::temperatureName(m_temperature)));
            //: In Polish: (ostatnie 30 minut w porównaniu ze zwykłym pisaniem z ostatnich
            //: 4 tygodni)
            lines.append(tr("(the last 30 minutes compared with the usual writing of the last "
                            "4 weeks)"));
        }
    }
    if (m_showTime) {
        //: In Polish: Czas pisania dziś: %1
        lines.append(tr("Time of writing today: %1").arg(stats_painter::hoursMinutes(m_activeMs)));
    }
    if (m_showStreak) {
        //: In Polish: Dni pisania z rzędu: %1
        lines.append(tr("Writing days in a row: %1").arg(stats_painter::number(m_streak)));
    }
    return lines.join(QLatin1Char('\n'));
}

bool WritingStatsBar::event(QEvent* event)
{
    if (event->type() == QEvent::ToolTip) {
        auto* help = static_cast<QHelpEvent*>(event);
        const int piece = pieceAt(help->pos().x());
        // The texts say what they mean; in one line, from the mini graph to the buttons
        const bool overTexts =
            m_folded ? help->pos().x() > m_miniRect.right() &&
                           help->pos().x() < width() - 1 - (4 * BUTTON_SIZE)
                     : m_textsRect.contains(help->pos());
        if (overTexts && !m_texts.isEmpty()) {
            QToolTip::showText(help->globalPos(), textsToolTip(), this);
        } else if (piece >= 0 && !m_textsRect.contains(help->pos())) {
            QToolTip::showText(help->globalPos(), pieceToolTip(piece), this);
        } else {
            QToolTip::hideText();
            event->ignore();
        }
        return true;
    }
    return QWidget::event(event);
}

void WritingStatsBar::cycleMiniGraph()
{
    core::SettingsManager::getInstance().set<std::string>(
        "stats.bar.miniGraph", miniGraphSetting(nextMiniGraph(m_miniGraph)));
    refresh();
}

}  // namespace kalahari::gui
