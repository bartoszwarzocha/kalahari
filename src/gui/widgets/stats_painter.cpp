// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file stats_painter.cpp
/// @brief The colors and the drawing of the statistics

#include "kalahari/gui/widgets/stats_painter.h"

#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/core/writing_statistics.h"
#include "kalahari/editor/render_context.h"

#include <QCoreApplication>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// @brief The colors when a theme file has none (those of the Light and the Dark theme); the
/// colors with a share of the theme's color follow that color instead
struct DefaultColor {
    const char* key = nullptr;
    const char* light = nullptr;
    const char* dark = nullptr;
    /// How much of the theme's color (the first color of the icons) the color has over the
    /// background of the graphs; 0: a color of its own
    double themeShare = 0.0;
};

constexpr std::array<DefaultColor, 21> DEFAULT_COLORS{{
    {.key = "statsBackground", .light = "#FFFFFF", .dark = "#1A1A1A"},
    {.key = "statsGrid", .light = "", .dark = "", .themeShare = 0.14},
    {.key = "statsFrame", .light = "", .dark = "", .themeShare = 0.45},
    {.key = "statsLine", .light = "", .dark = "", .themeShare = 1.0},
    {.key = "statsGoal", .light = "#A86F00", .dark = "#E3B341"},
    {.key = "statsDone", .light = "#2E7D32", .dark = "#5CC178"},
    {.key = "statsMuchFast", .light = "#D4521F", .dark = "#EF6B3B"},
    {.key = "statsMuchSlow", .light = "#B7790A", .dark = "#E7A93B"},
    {.key = "statsLittleFast", .light = "#1B88B3", .dark = "#4FB6DC"},
    {.key = "statsLittleSlow", .light = "#6B7088", .dark = "#8B90A6"},
    {.key = "statsHoursLow", .light = "", .dark = "", .themeShare = 0.06},
    {.key = "statsHoursHigh", .light = "", .dark = "", .themeShare = 1.0},
    {.key = "statsText", .light = "#333333", .dark = "#D0D0D0"},
    {.key = "statsBadgeBronze", .light = "#A3532A", .dark = "#C98A55"},
    {.key = "statsBadgeSilver", .light = "#6F7D88", .dark = "#B9C3CC"},
    {.key = "statsBadgeGold", .light = "#B08400", .dark = "#E3B341"},
    {.key = "statsBadgePlatinum", .light = "#23879A", .dark = "#8FD8E8"},
    {.key="statsPlanBar", .light="", .dark="", .themeShare=0.28},
    {.key="statsPlanRevision", .light="#9C86CF", .dark="#7D6AA8"},
    {.key="statsPlanToday", .light="#D9480F", .dark="#FF8C42"},
    {.key="statsPlanLate", .light="#C62828", .dark="#EF5350"},
}};

/// The colors of the graphs after the background (DEFAULT_COLORS[0]), in the order of
/// DEFAULT_COLORS
constexpr std::array<QColor StatsColors::*, DEFAULT_COLORS.size() - 1> TAKEN_COLORS{
    &StatsColors::grid,        &StatsColors::frame,        &StatsColors::line,
    &StatsColors::goal,        &StatsColors::done,         &StatsColors::muchFast,
    &StatsColors::muchSlow,    &StatsColors::littleFast,   &StatsColors::littleSlow,
    &StatsColors::hoursLow,    &StatsColors::hoursHigh,    &StatsColors::text,
    &StatsColors::bronze,      &StatsColors::silver,       &StatsColors::gold,
    &StatsColors::platinum,    &StatsColors::planBar,      &StatsColors::planRevision,
    &StatsColors::planToday,   &StatsColors::planLate};

/// @brief The entry of @p key; nullptr for a key not known
const DefaultColor* defaultOf(const std::string& key)
{
    for (const DefaultColor& entry : DEFAULT_COLORS) {
        if (key == entry.key) {
            return &entry;
        }
    }
    return nullptr;
}

/// @brief A whole opacity, in percent
constexpr int OPAQUE_PERCENT = 100;

/// @brief The fill under the lines of a theme the writer did not change, in percent: of a dark
/// theme and of a light one
constexpr int DARK_THEME_FILL_OPACITY = 22;
constexpr int LIGHT_THEME_FILL_OPACITY = 14;

bool isDarkTheme()
{
    return core::isDarkColor(core::ThemeManager::getInstance().getCurrentTheme().palette.window);
}

}  // namespace

// =============================================================================
// StatsColors
// =============================================================================

QColor StatsColors::color(const std::string& key) const
{
    static const std::array<std::pair<const char*, QColor StatsColors::*>, 21> MEMBERS{{
        {"statsBackground", &StatsColors::background},
        {"statsGrid", &StatsColors::grid},
        {"statsFrame", &StatsColors::frame},
        {"statsLine", &StatsColors::line},
        {"statsGoal", &StatsColors::goal},
        {"statsDone", &StatsColors::done},
        {"statsMuchFast", &StatsColors::muchFast},
        {"statsMuchSlow", &StatsColors::muchSlow},
        {"statsLittleFast", &StatsColors::littleFast},
        {"statsLittleSlow", &StatsColors::littleSlow},
        {"statsHoursLow", &StatsColors::hoursLow},
        {"statsHoursHigh", &StatsColors::hoursHigh},
        {"statsText", &StatsColors::text},
        {"statsBadgeBronze", &StatsColors::bronze},
        {"statsBadgeSilver", &StatsColors::silver},
        {"statsBadgeGold", &StatsColors::gold},
        {"statsBadgePlatinum", &StatsColors::platinum},
        {"statsPlanBar", &StatsColors::planBar},
        {"statsPlanRevision", &StatsColors::planRevision},
        {"statsPlanToday", &StatsColors::planToday},
        {"statsPlanLate", &StatsColors::planLate},
    }};
    for (const auto& [name, member] : MEMBERS) {
        if (key == name) {
            return this->*member;
        }
    }
    return {};
}

QColor StatsColors::fill() const
{
    QColor color = line;
    color.setAlphaF(static_cast<float>(std::clamp(fillOpacity, 0, OPAQUE_PERCENT)) /
                    static_cast<float>(OPAQUE_PERCENT));
    return color;
}

QColor StatsColors::temperature(core::WritingTemperature temperature) const
{
    switch (temperature) {
    case core::WritingTemperature::MuchFast:
        return muchFast;
    case core::WritingTemperature::MuchSlow:
        return muchSlow;
    case core::WritingTemperature::LittleFast:
        return littleFast;
    case core::WritingTemperature::LittleSlow:
        return littleSlow;
    case core::WritingTemperature::Unknown:
    case core::WritingTemperature::Idle:
        break;
    }
    return line;
}

QColor StatsColors::badge(int level) const
{
    switch (level) {
    case 0:
        return bronze;
    case 1:
        return silver;
    case 2:
        return gold;
    default:
        return platinum;
    }
}

bool StatsColors::followsTheme(const std::string& key)
{
    const DefaultColor* entry = defaultOf(key);
    return entry != nullptr && entry->themeShare > 0.0;
}

QColor StatsColors::themeDefault(const std::string& key, const QColor& themeColor,
                                 const QColor& under)
{
    const DefaultColor* entry = defaultOf(key);
    if (entry == nullptr || entry->themeShare <= 0.0) {
        return {};
    }
    // In whole steps, as the colors are kept and shown
    return core::mixedColor(under, themeColor, entry->themeShare);
}

StatsColors StatsColors::current()
{
    const auto& themes = core::ThemeManager::getInstance();
    const auto& settings = core::SettingsManager::getInstance();
    const core::Theme& theme = themes.getCurrentTheme();
    const bool dark = isDarkTheme();
    StatsColors colors;
    // The background first: the colors that follow the theme's color lie over it
    colors.background = themes.editorColor(
        DEFAULT_COLORS[0].key, QColor(QString::fromLatin1(dark ? DEFAULT_COLORS[0].dark
                                                               : DEFAULT_COLORS[0].light)));
    const auto take = [&](const DefaultColor& entry) {
        if (entry.themeShare > 0.0) {
            // The writer's own color of this theme, or the theme's color (with the writer's
            // color of the icons) over the background
            const QColor own(QString::fromStdString(settings.get<std::string>(
                core::ThemeManager::editorColorSetting(theme.name, entry.key), std::string())));
            return own.isValid() ? own
                                 : themeDefault(entry.key, theme.colors.primary,
                                                colors.background);
        }
        return themes.editorColor(entry.key, QColor(QString::fromLatin1(dark ? entry.dark
                                                                                : entry.light)));
    };
    for (std::size_t i = 0; i < TAKEN_COLORS.size(); ++i) {
        colors.*TAKEN_COLORS.at(i) = take(DEFAULT_COLORS.at(i + 1));
    }
    colors.fillOpacity = core::SettingsManager::getInstance().get<int>(
        fillOpacitySetting(themes.getCurrentTheme().name), defaultFillOpacity(dark));
    return colors;
}

const std::vector<std::string>& StatsColors::keys()
{
    static const std::vector<std::string> KEYS = [] {
        std::vector<std::string> keys;
        keys.reserve(DEFAULT_COLORS.size());
        for (const DefaultColor& entry : DEFAULT_COLORS) {
            keys.emplace_back(entry.key);
        }
        return keys;
    }();
    return KEYS;
}

std::string StatsColors::fillOpacitySetting(const std::string& themeName)
{
    return "stats.fillOpacity." + themeName;
}

int StatsColors::defaultFillOpacity(bool darkTheme)
{
    return darkTheme ? DARK_THEME_FILL_OPACITY : LIGHT_THEME_FILL_OPACITY;
}

// =============================================================================
// Drawing
// =============================================================================

namespace stats_painter {

namespace {

using editor::HALF_PIXEL;

/// @brief How much less than the value a top of the scale may be: 1200 stays 1200, not 1500
constexpr double NICE_MAX_TOLERANCE = 1e-9;

/// @brief The width of the line of a graph, in pixels
constexpr double GRAPH_LINE_WIDTH = 1.2;

/// @brief The glyphs are drawn in shares of their size, from their centre (y grows down); their
/// lines are this share wide, at least a pixel
constexpr double GLYPH_PEN_SHARE = 0.1;

/// @brief The radius of the clock and of the dial of the gauge
constexpr double GLYPH_RADIUS = 0.42;

/// @brief The hands of the clock, in shares of its radius: the long one up, the short one right
constexpr QPointF CLOCK_LONG_HAND{0, -0.6};
constexpr QPointF CLOCK_SHORT_HAND{0.5, 0};

/// @brief The flame: from the bottom, three curves (two control points and an end each) up its
/// left side to the tip and down its right side
constexpr QPointF FLAME_START{0, 0.44};
constexpr std::array<std::array<QPointF, 3>, 3> FLAME_CURVES{{
    {{{-0.37, 0.44}, {-0.32, 0.05}, {-0.1, -0.12}}},
    {{{-0.02, -0.25}, {0.02, -0.36}, {0, -0.46}}},
    {{{0.42, -0.2}, {0.32, 0.39}, {0, 0.44}}},
}};

/// @brief The gauge: its dial, this much below the centre, is open at the bottom: it starts this
/// many degrees below the right and goes round so many (QPainter counts sixteenths of a degree);
/// the needle points to the upper right, in shares of the radius
constexpr double GAUGE_DIAL_DROP = 0.08;
constexpr int GAUGE_ARC_START_DEGREES = -30;
constexpr int GAUGE_ARC_SPAN_DEGREES = 240;
constexpr int ARC_UNITS_PER_DEGREE = 16;
constexpr QPointF GAUGE_NEEDLE{0.55, -0.55};

/// @brief The check mark: its three points
constexpr std::array<QPointF, 3> CHECK_MARK{{{-0.36, 0}, {-0.1, 0.26}, {0.38, -0.28}}};

}  // namespace

double niceMax(double value, double minimum)
{
    const double v = std::max(value, minimum);
    if (!(v > 0.0) || !std::isfinite(v)) {
        return 1.0;
    }
    static constexpr std::array<double, 11> STEPS{1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10};
    const double power = std::pow(10.0, std::floor(std::log10(v)));
    for (const double step : STEPS) {
        // A little tolerance keeps 1200 at 1200, not 1500
        if (step * power >= v * (1.0 - NICE_MAX_TOLERANCE)) {
            return step * power;
        }
    }
    return STEPS.back() * power;
}

QString number(qint64 value)
{
    return QLocale().toString(value);
}

QString words(qint64 count)
{
    if (count == 1) {
        //: In Polish: 1 słowo
        return QCoreApplication::translate("StatsPainter", "1 word");
    }
    // The form of the language follows the number; the count of words fits easily
    const int forms = static_cast<int>(std::clamp<qint64>(count, -1'000'000'000, 1'000'000'000));
    //: In Polish: %1 słowo / %1 słowa / %1 słów
    return QCoreApplication::translate("StatsPainter", "%1 words", nullptr, forms)
        .arg(number(count));
}

QString hoursMinutes(qint64 ms)
{
    const qint64 minutes = std::max<qint64>(0, ms) / core::MS_PER_MINUTE;
    return QStringLiteral("%1:%2").arg(
        QString::number(minutes / core::MINUTES_PER_HOUR),
        QString::number(minutes % core::MINUTES_PER_HOUR).rightJustified(2, QLatin1Char('0')));
}

QString percent(double share)
{
    return QStringLiteral("%1%").arg(std::lround(share * 100.0));
}

QString temperatureName(core::WritingTemperature temperature)
{
    // The last 30 minutes compared with the writer's usual work of the last 4 weeks
    switch (temperature) {
    case core::WritingTemperature::MuchFast:
        //: The pace of work. In Polish: więcej i szybciej niż zwykle
        return QCoreApplication::translate("StatsPainter", "more and faster than usual");
    case core::WritingTemperature::MuchSlow:
        //: The pace of work. In Polish: więcej niż zwykle, ale wolniej
        return QCoreApplication::translate("StatsPainter", "more than usual, but slower");
    case core::WritingTemperature::LittleFast:
        //: The pace of work: fewer words, much typed and deleted. In Polish: głównie poprawki
        return QCoreApplication::translate("StatsPainter", "mostly corrections");
    case core::WritingTemperature::LittleSlow:
        //: The pace of work. In Polish: mniej i wolniej niż zwykle
        return QCoreApplication::translate("StatsPainter", "less and slower than usual");
    case core::WritingTemperature::Idle:
        //: The pace of work: nothing written lately. In Polish: przerwa
        return QCoreApplication::translate("StatsPainter", "pause");
    case core::WritingTemperature::Unknown:
        break;
    }
    return {};
}

void drawGrid(QPainter& painter, const QRectF& rect, int columns, int rows, const QColor& color)
{
    painter.save();
    painter.setPen(QPen(color, 1.0));
    painter.setRenderHint(QPainter::Antialiasing, false);
    for (int i = 1; i < columns; ++i) {
        const double x = std::round(rect.left() + (rect.width() * i / columns)) + HALF_PIXEL;
        painter.drawLine(QPointF(x, rect.top()), QPointF(x, rect.bottom()));
    }
    for (int i = 1; i < rows; ++i) {
        const double y = std::round(rect.top() + (rect.height() * i / rows)) + HALF_PIXEL;
        painter.drawLine(QPointF(rect.left(), y), QPointF(rect.right(), y));
    }
    painter.restore();
}

void drawArea(QPainter& painter, const QRectF& rect, const QList<double>& values, double max,
              const QColor& line, const QColor& fill)
{
    if (values.isEmpty() || !(max > 0.0)) {
        return;
    }
    const auto x = [&](int i) {
        return values.size() == 1
                   ? rect.center().x()
                   : rect.left() + (rect.width() * i / static_cast<double>(values.size() - 1));
    };
    const auto y = [&](double v) {
        return rect.bottom() - (std::clamp(v / max, 0.0, 1.0) * rect.height());
    };
    QPainterPath path(QPointF(x(0), y(values[0])));
    for (int i = 1; i < values.size(); ++i) {
        path.lineTo(x(i), y(values[i]));
    }
    QPainterPath area = path;
    area.lineTo(x(static_cast<int>(values.size()) - 1), rect.bottom());
    area.lineTo(x(0), rect.bottom());
    area.closeSubpath();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillPath(area, fill);
    painter.setPen(QPen(line, GRAPH_LINE_WIDTH));
    painter.drawPath(path);
    painter.restore();
}

void drawGlyph(QPainter& painter, Glyph glyph, const QRectF& rect, const QColor& color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const double s = std::min(rect.width(), rect.height());
    const QPointF c = rect.center();
    QPen pen(color, std::max(1.0, s * GLYPH_PEN_SHARE));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    switch (glyph) {
    case Glyph::Clock: {
        const double r = s * GLYPH_RADIUS;
        painter.drawEllipse(c, r, r);
        painter.drawLine(c, c + (CLOCK_LONG_HAND * r));
        painter.drawLine(c, c + (CLOCK_SHORT_HAND * r));
        break;
    }
    case Glyph::Flame: {
        QPainterPath path(c + (FLAME_START * s));
        for (const auto& [first, second, end] : FLAME_CURVES) {
            path.cubicTo(c + (first * s), c + (second * s), c + (end * s));
        }
        painter.drawPath(path);
        break;
    }
    case Glyph::Gauge: {
        const double r = s * GLYPH_RADIUS;
        const QPointF hub(c.x(), c.y() + (s * GAUGE_DIAL_DROP));
        const QRectF dial(hub.x() - r, hub.y() - r, 2 * r, 2 * r);
        painter.drawArc(dial, GAUGE_ARC_START_DEGREES * ARC_UNITS_PER_DEGREE,
                        GAUGE_ARC_SPAN_DEGREES * ARC_UNITS_PER_DEGREE);
        painter.drawLine(hub, hub + (GAUGE_NEEDLE * r));
        break;
    }
    case Glyph::Check: {
        QPainterPath path(c + (CHECK_MARK[0] * s));
        path.lineTo(c + (CHECK_MARK[1] * s));
        path.lineTo(c + (CHECK_MARK[2] * s));
        painter.drawPath(path);
        break;
    }
    }
    painter.restore();
}

}  // namespace stats_painter

}  // namespace kalahari::gui
