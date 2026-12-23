// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file length_spin_box.h
/// @brief A spin box for a length, shown in the unit the user chose
///
/// Each length setting is stored in its own unit (pixels or millimeters), so the files
/// do not change with the user's choice; the field shows the value in the unit set in
/// Settings > General > Units (ui.lengthUnit). One inch is 25.4 mm, 72 points and
/// 96 pixels (the CSS convention, also the size of a pixel at 100% zoom on Windows).

#ifndef KALAHARI_GUI_WIDGETS_LENGTH_SPIN_BOX_H
#define KALAHARI_GUI_WIDGETS_LENGTH_SPIN_BOX_H

#include <QDoubleSpinBox>
#include <QString>

namespace kalahari::gui {

/// @brief Units a length can be shown in
enum class LengthUnit {
    Pixels,       ///< Pixels (px), 96 per inch
    Millimeters,  ///< Millimeters (mm)
    Centimeters,  ///< Centimeters (cm)
    Inches,       ///< Inches (in)
    Points        ///< Points (pt), 72 per inch
};

/// @brief The unit stored in ui.lengthUnit ("px", "mm", "cm", "in", "pt"); millimeters
///        for an unknown name
[[nodiscard]] LengthUnit lengthUnitFromName(const QString& name);

/// @brief The name of a unit as stored in ui.lengthUnit
[[nodiscard]] QString lengthUnitName(LengthUnit unit);

/// @brief Convert a length from one unit to another
[[nodiscard]] double convertLength(double value, LengthUnit from, LengthUnit to);

/// @brief The unit chosen in the settings (ui.lengthUnit)
[[nodiscard]] LengthUnit currentLengthUnit();

/// @brief A length as a field of it shows it: in the unit chosen in the settings, with the
///        unit's decimals and name ("6.4 mm"; "6,4 mm" in Polish)
/// @param value The length
/// @param storedUnit The unit of @p value
[[nodiscard]] QString lengthText(double value, LengthUnit storedUnit);

/// @brief A spin box for a length stored in one unit and shown in another
///
/// The stored value changes only when the user edits the field, so switching the shown
/// unit back and forth does not round it. A value typed is kept as the simplest length the
/// field shows as typed, so that a length typed back as the field showed it is the length it
/// was (24 px shows as 6.3 mm, and 6.3 mm typed is 24 px).
class LengthSpinBox : public QDoubleSpinBox {
    Q_OBJECT

public:
    /// @brief Constructor
    /// @param storedUnit Unit of the setting
    /// @param minimum Smallest value, in the stored unit
    /// @param maximum Largest value, in the stored unit
    /// @param parent Parent widget
    LengthSpinBox(LengthUnit storedUnit, double minimum, double maximum, QWidget* parent = nullptr);

    /// @brief Show the value in another unit (the stored value stays)
    void setDisplayUnit(LengthUnit unit);

    /// @brief The unit the value is shown in
    [[nodiscard]] LengthUnit displayUnit() const { return m_displayUnit; }

    /// @brief The unit of the setting
    [[nodiscard]] LengthUnit storedUnit() const { return m_storedUnit; }

    /// @brief The value in the stored unit
    [[nodiscard]] double storedValue() const { return m_storedValue; }

    /// @brief Set the value, in the stored unit
    void setStoredValue(double value);

private:
    /// @brief Show m_storedValue in the display unit
    void showStoredValue();

    /// @brief The value @p shown in the display unit as the field keeps it, in the stored
    ///        unit: of the lengths the field shows as @p shown, the one with the fewest
    ///        decimals (at most four)
    [[nodiscard]] double keptValue(double shown) const;

    /// @brief @p value as the field shows it in the display unit, with its decimals
    [[nodiscard]] QString shownText(double value) const;

    LengthUnit m_storedUnit;
    LengthUnit m_displayUnit;
    double m_minimum;
    double m_maximum;
    double m_storedValue;
    bool m_updating = false;  ///< The value is being set by the program, not the user
};

} // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_LENGTH_SPIN_BOX_H
