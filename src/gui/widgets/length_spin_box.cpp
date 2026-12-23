// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file length_spin_box.cpp
/// @brief Implementation of LengthSpinBox

#include "kalahari/gui/widgets/length_spin_box.h"

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/render_context.h"

#include <QLocale>
#include <QString>

#include <string>

namespace kalahari::gui {

namespace {

/// The most decimals a typed length is kept with, in the unit of the setting: beyond the
/// finest of the units shown (two), so that the field shows it as typed
constexpr int MOST_KEPT_DECIMALS = 4;

/// The steps of the arrows of a field in centimetres and in inches: a millimetre, and a
/// twentieth of an inch
constexpr double CENTIMETRE_STEP = 0.1;
constexpr double INCH_STEP = 0.05;

/// @p value rounded to @p decimals, as a spin box rounds what it shows
double roundedTo(double value, int decimals) {
    return QString::number(value, 'f', decimals).toDouble();
}

/// Size of one unit in millimeters
double millimetersPer(LengthUnit unit) {
    switch (unit) {
    case LengthUnit::Pixels:      return editor::MM_PER_INCH / editor::DEFAULT_DPI;
    case LengthUnit::Millimeters: return 1.0;
    case LengthUnit::Centimeters: return editor::MM_PER_INCH / editor::CENTIMETRES_PER_INCH;
    case LengthUnit::Inches:      return editor::MM_PER_INCH;
    case LengthUnit::Points:      return editor::MM_PER_INCH / editor::POINTS_PER_INCH;
    }
    return 1.0;
}

int decimalsOf(LengthUnit unit) {
    switch (unit) {
    case LengthUnit::Pixels:
        return 0;
    case LengthUnit::Millimeters:
    case LengthUnit::Points:
        return 1;
    case LengthUnit::Centimeters:
    case LengthUnit::Inches:
        return 2;
    }
    return 1;
}

double stepOf(LengthUnit unit) {
    switch (unit) {
    case LengthUnit::Centimeters: return CENTIMETRE_STEP;
    case LengthUnit::Inches:      return INCH_STEP;
    default:                      return 1.0;
    }
}

QString suffixOf(LengthUnit unit) {
    switch (unit) {
    case LengthUnit::Pixels:      return LengthSpinBox::tr(" px");
    case LengthUnit::Millimeters: return LengthSpinBox::tr(" mm");
    case LengthUnit::Centimeters: return LengthSpinBox::tr(" cm");
    case LengthUnit::Inches:      return LengthSpinBox::tr(" in");
    case LengthUnit::Points:      return LengthSpinBox::tr(" pt");
    }
    return QString();
}

} // namespace

LengthUnit lengthUnitFromName(const QString& name) {
    if (name == QStringLiteral("px")) return LengthUnit::Pixels;
    if (name == QStringLiteral("cm")) return LengthUnit::Centimeters;
    if (name == QStringLiteral("in")) return LengthUnit::Inches;
    if (name == QStringLiteral("pt")) return LengthUnit::Points;
    return LengthUnit::Millimeters;
}

QString lengthUnitName(LengthUnit unit) {
    switch (unit) {
    case LengthUnit::Pixels:      return QStringLiteral("px");
    case LengthUnit::Millimeters: return QStringLiteral("mm");
    case LengthUnit::Centimeters: return QStringLiteral("cm");
    case LengthUnit::Inches:      return QStringLiteral("in");
    case LengthUnit::Points:      return QStringLiteral("pt");
    }
    return QStringLiteral("mm");
}

double convertLength(double value, LengthUnit from, LengthUnit to) {
    if (from == to) {
        return value;
    }
    return value * millimetersPer(from) / millimetersPer(to);
}

LengthUnit currentLengthUnit() {
    return lengthUnitFromName(QString::fromStdString(
        core::SettingsManager::getInstance().get<std::string>("ui.lengthUnit", "mm")));
}

QString lengthText(double value, LengthUnit storedUnit) {
    const LengthUnit unit = currentLengthUnit();
    return QLocale().toString(convertLength(value, storedUnit, unit), 'f', decimalsOf(unit)) +
           suffixOf(unit);
}

LengthSpinBox::LengthSpinBox(LengthUnit storedUnit, double minimum, double maximum, QWidget* parent)
    : QDoubleSpinBox(parent)
    , m_storedUnit(storedUnit)
    , m_displayUnit(storedUnit)
    , m_minimum(minimum)
    , m_maximum(maximum)
    , m_storedValue(minimum)
{
    connect(this, &QDoubleSpinBox::valueChanged, this, [this](double shown) {
        if (!m_updating) {
            m_storedValue = keptValue(shown);
        }
    });
    setDisplayUnit(currentLengthUnit());
}

void LengthSpinBox::setDisplayUnit(LengthUnit unit) {
    m_displayUnit = unit;
    m_updating = true;
    setDecimals(decimalsOf(unit));
    setSingleStep(stepOf(unit));
    setSuffix(suffixOf(unit));
    setRange(convertLength(m_minimum, m_storedUnit, unit), convertLength(m_maximum, m_storedUnit, unit));
    m_updating = false;
    showStoredValue();
}

void LengthSpinBox::setStoredValue(double value) {
    m_storedValue = value;
    showStoredValue();
}

double LengthSpinBox::keptValue(double shown) const {
    const double exact = convertLength(shown, m_displayUnit, m_storedUnit);
    const QString typed = QString::number(shown, 'f', decimals());
    int kept = 0;
    while (kept < MOST_KEPT_DECIMALS && shownText(roundedTo(exact, kept)) != typed) {
        ++kept;
    }
    return roundedTo(exact, kept);
}

QString LengthSpinBox::shownText(double value) const {
    return QString::number(convertLength(value, m_storedUnit, m_displayUnit), 'f', decimals());
}

void LengthSpinBox::showStoredValue() {
    m_updating = true;
    setValue(convertLength(m_storedValue, m_storedUnit, m_displayUnit));
    m_updating = false;
}

} // namespace kalahari::gui
