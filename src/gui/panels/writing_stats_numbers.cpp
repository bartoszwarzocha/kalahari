// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file writing_stats_numbers.cpp
/// @brief The numbers of a view of the Statistics panel, under its graph: the big ones, the
///        bar of a share and the details

#include "kalahari/gui/panels/detail/writing_stats_widgets.h"

#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/widgets/stats_painter.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QRectF>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace kalahari::gui {

namespace {

/// @brief The narrowest column of the big numbers
constexpr int NUMBER_WIDTH = 84;
/// @brief The gap between the rows of the big numbers; their columns have twice as much
constexpr int NUMBER_GAP = 6;
/// @brief The captions and the units of the big numbers, this many times the panel's font
constexpr qreal CAPTION_SCALE = 0.9;
/// @brief The height of the bar of a share, the width it asks for and the narrowest it takes
constexpr int BAR_HEIGHT = 8;
constexpr int BAR_WIDTH = 100;
constexpr int BAR_MIN_WIDTH = 20;
/// @brief The ends of the bar are round: their radius is this share of its height
constexpr double BAR_ROUNDING = 0.5;
/// @brief The width the details ask for, the narrowest they take and the narrowest they lay
/// out in
constexpr int DETAILS_WIDTH = 200;
constexpr int DETAILS_MIN_WIDTH = 80;
constexpr int DETAILS_LAYOUT_WIDTH = 40;
/// @brief The least room between a name and its value on one line
constexpr int DETAIL_GAP = 12;

/// @brief A label in the color of the notes
QLabel* noteLabel(const QString& text, const QFont& font, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setFont(font);
    label->setStyleSheet(QStringLiteral("color: %1;").arg(SettingsPage::noteColor().name()));
    return label;
}

}  // namespace

// =============================================================================
// The big numbers
// =============================================================================

StatsKpiGrid::Number::Number(QString numberCaption, QString numberValue, QString numberUnit)
    : caption(std::move(numberCaption))
    , value(std::move(numberValue))
    , unit(std::move(numberUnit))
{}

StatsKpiGrid::StatsKpiGrid(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void StatsKpiGrid::setNumbers(const QList<Number>& numbers, const QFont& big)
{
    qDeleteAll(m_cells);
    m_cells.clear();
    for (const Number& number : numbers) {
        QWidget* cell = cellOf(number, big);
        cell->show();
        m_cells.append(cell);
    }
    placeCells();
    updateGeometry();
}

QWidget* StatsKpiGrid::cellOf(const Number& number, const QFont& big)
{
    const QFont small = statsFont(font(), CAPTION_SCALE);
    auto* cell = new QWidget(this);
    auto* layout = new QVBoxLayout(cell);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(noteLabel(number.caption, small, cell));
    auto* row = new QHBoxLayout();
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(3);
    auto* value = new QLabel(number.value, cell);
    value->setFont(big);
    row->addWidget(value, 0, Qt::AlignBaseline);
    if (!number.unit.isEmpty()) {
        row->addWidget(noteLabel(number.unit, small, cell), 0, Qt::AlignBaseline);
    }
    row->addStretch();
    layout->addLayout(row);
    cell->setAccessibleName(
        QStringLiteral("%1: %2 %3").arg(number.caption, number.value, number.unit).trimmed());
    return cell;
}

bool StatsKpiGrid::hasHeightForWidth() const
{
    return true;
}

int StatsKpiGrid::heightForWidth(int width) const
{
    if (m_cells.isEmpty()) {
        return 0;
    }
    const int columns = columnsFor(width);
    const auto rows = static_cast<int>((m_cells.size() + columns - 1) / columns);
    return (rows * cellHeight()) + ((rows - 1) * NUMBER_GAP);
}

QSize StatsKpiGrid::sizeHint() const
{
    return {NUMBER_WIDTH * 3, heightForWidth(NUMBER_WIDTH * 3)};
}

QSize StatsKpiGrid::minimumSizeHint() const
{
    int width = 0;
    for (const QWidget* cell : m_cells) {
        width = std::max(width, cell->minimumSizeHint().width());
    }
    return {std::min(width, NUMBER_WIDTH * 2), heightForWidth(NUMBER_WIDTH)};
}

void StatsKpiGrid::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    placeCells();
}

int StatsKpiGrid::columnsFor(int width) const
{
    return std::clamp(width / NUMBER_WIDTH, 1, std::max(1, static_cast<int>(m_cells.size())));
}

int StatsKpiGrid::cellHeight() const
{
    int height = 0;
    for (const QWidget* cell : m_cells) {
        height = std::max(height, cell->sizeHint().height());
    }
    return height;
}

void StatsKpiGrid::placeCells()
{
    if (m_cells.isEmpty()) {
        return;
    }
    const int columns = columnsFor(width());
    const int cellWidth = (width() - ((columns - 1) * NUMBER_GAP * 2)) / columns;
    const int height = cellHeight();
    for (qsizetype i = 0; i < m_cells.size(); ++i) {
        const int column = static_cast<int>(i) % columns;
        const int row = static_cast<int>(i) / columns;
        m_cells[i]->setGeometry(column * (cellWidth + (NUMBER_GAP * 2)),
                                row * (height + NUMBER_GAP), cellWidth, height);
    }
}

// =============================================================================
// The bar of a share
// =============================================================================

StatsProgress::StatsProgress(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(BAR_HEIGHT);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void StatsProgress::setShare(double share, const StatsColors& colors)
{
    m_share = std::clamp(share, 0.0, 1.0);
    m_colors = colors;
    setAccessibleDescription(stats_painter::percent(m_share));
    update();
}

QSize StatsProgress::sizeHint() const
{
    return {BAR_WIDTH, BAR_HEIGHT};
}

QSize StatsProgress::minimumSizeHint() const
{
    return {BAR_MIN_WIDTH, BAR_HEIGHT};
}

void StatsProgress::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    const QRectF track = QRectF(rect()).adjusted(0, 1, 0, -1);
    const double radius = track.height() * BAR_ROUNDING;
    painter.setBrush(m_colors.grid);
    painter.drawRoundedRect(track, radius, radius);
    if (m_share > 0.0) {
        painter.setBrush(m_share >= 1.0 ? m_colors.done : m_colors.line);
        painter.drawRoundedRect(QRectF(track.left(), track.top(),
                                       std::max(track.height(), track.width() * m_share),
                                       track.height()),
                                radius, radius);
    }
}

// =============================================================================
// The details
// =============================================================================

StatsDetails::Detail::Detail(QString detailName, QString detailValue, const QColor& valueColor,
                             QString detailToolTip)
    : name(std::move(detailName))
    , value(std::move(detailValue))
    , color(valueColor)
    , toolTip(std::move(detailToolTip))
{}

StatsDetails::StatsDetails(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void StatsDetails::setDetails(const QList<Detail>& details)
{
    qDeleteAll(m_names);
    qDeleteAll(m_values);
    m_names.clear();
    m_values.clear();
    const QString note = SettingsPage::noteColor().name();
    for (const Detail& detail : details) {
        auto* name = new QLabel(detail.name, this);
        name->setWordWrap(true);
        name->setStyleSheet(QStringLiteral("color: %1;").arg(note));
        auto* value = new QLabel(detail.value, this);
        value->setWordWrap(true);
        value->setAlignment(Qt::AlignRight | Qt::AlignTop);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (detail.color.isValid()) {
            value->setStyleSheet(QStringLiteral("color: %1;").arg(detail.color.name()));
        }
        name->setBuddy(value);
        name->setToolTip(detail.toolTip);
        value->setToolTip(detail.toolTip);
        value->setAccessibleName(detail.name);
        value->setAccessibleDescription(detail.toolTip);
        name->show();
        value->show();
        m_names.append(name);
        m_values.append(value);
    }
    place();
    updateGeometry();
}

bool StatsDetails::hasHeightForWidth() const
{
    return true;
}

int StatsDetails::heightForWidth(int width) const
{
    return layoutIn(width).height;
}

QSize StatsDetails::sizeHint() const
{
    return {DETAILS_WIDTH, heightForWidth(DETAILS_WIDTH)};
}

QSize StatsDetails::minimumSizeHint() const
{
    return {DETAILS_MIN_WIDTH, heightForWidth(DETAILS_MIN_WIDTH)};
}

void StatsDetails::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    place();
}

StatsDetails::Layout StatsDetails::layoutIn(int width) const
{
    width = std::max(width, DETAILS_LAYOUT_WIDTH);
    Layout layout;
    int y = 0;
    for (qsizetype i = 0; i < m_names.size(); ++i) {
        const QLabel* name = m_names[i];
        const QLabel* value = m_values[i];
        const int nameWidth = name->fontMetrics().horizontalAdvance(name->text());
        const int valueWidth = value->fontMetrics().horizontalAdvance(value->text()) + 2;
        const int line = std::max(name->fontMetrics().height(), value->fontMetrics().height());
        if (nameWidth + DETAIL_GAP + valueWidth <= width) {
            layout.places.append(
                {QRect(0, y, nameWidth + 2, line), QRect(width - valueWidth, y, valueWidth, line)});
            y += line + 2;
            continue;
        }
        // Too narrow for both: the name, and the value under it at the right
        const int nameHeight = name->heightForWidth(width);
        const int valueHeight = value->heightForWidth(width);
        layout.places.append(
            {QRect(0, y, width, nameHeight), QRect(0, y + nameHeight, width, valueHeight)});
        y += nameHeight + valueHeight + 4;
    }
    layout.height = std::max(0, y - 2);
    return layout;
}

void StatsDetails::place()
{
    const Layout layout = layoutIn(width());
    for (qsizetype i = 0; i < layout.places.size(); ++i) {
        m_names[i]->setGeometry(layout.places[i].first);
        m_values[i]->setGeometry(layout.places[i].second);
    }
}

}  // namespace kalahari::gui
