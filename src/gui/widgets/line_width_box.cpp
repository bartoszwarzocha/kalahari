// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file line_width_box.cpp
/// @brief Implementation of LineWidthBox

#include "kalahari/gui/widgets/line_width_box.h"

#include <QLocale>
#include <QString>

#include <array>
#include <cmath>

namespace kalahari::gui {

namespace {

/// The widths of a border's line, in points, as Word has them
constexpr std::array LINE_WIDTHS = {0.25, 0.5, 0.75, 1.0, 1.5, 2.25, 3.0, 4.5, 6.0};

/// Two widths closer than this are the same one (points)
constexpr double SAME_WIDTH = 0.005;

/// A width in the way of the language: "0,5 pt"
QString widthText(double points)
{
    //: The width of a border's line, in points: "0.5 pt". In Polish: %1 pt
    return LineWidthBox::tr("%1 pt").arg(QLocale().toString(points, 'g', 3));
}

}  // namespace

LineWidthBox::LineWidthBox(QWidget* parent)
    : QComboBox(parent)
{
    for (const double width : LINE_WIDTHS) {
        addItem(widthText(width), width);
    }
    connect(this, &QComboBox::currentIndexChanged, this,
            [this](int index) { emit lineWidthChanged(itemData(index).toDouble()); });
}

void LineWidthBox::setLineWidth(double points)
{
    int place = 0;
    for (; place < count(); ++place) {
        const double width = itemData(place).toDouble();
        if (std::abs(width - points) < SAME_WIDTH) {
            setCurrentIndex(place);
            return;
        }
        if (width > points) {
            break;
        }
    }
    // A width of its own, among the others in its place
    insertItem(place, widthText(points), points);
    setCurrentIndex(place);
}

double LineWidthBox::lineWidth() const
{
    return currentData().toDouble();
}

}  // namespace kalahari::gui
