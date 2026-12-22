// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file options.h
/// @brief The options of a window, for the tests of the whole program: the fields whose value
///        the writer sets, each with the values the tests give it

#ifndef KALAHARI_TESTS_PROGRAM_OPTIONS_H
#define KALAHARI_TESTS_PROGRAM_OPTIONS_H

#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <vector>

namespace kalahari::test {

/// @brief An option of a window: a field that holds a value the writer sets – a check box, a
///        radio button, a list to choose from, a number, a text or a color
///
/// Its value is a text: "on" or "off", the item chosen, the number or the time as the field
/// shows it, the text, the color ("#c81e8c"). The writer's ways set it: the keys, the color window.
class Option {
public:
    /// @brief The kinds of options
    enum class Kind {
        Switch,  ///< A check box or a radio button: "on", "off"
        Choice,  ///< A list to choose from: the text of the item chosen
        Number,  ///< A number or a time field: the number without its unit, the time
        Text,    ///< A text field
        Color,   ///< A color, chosen in the color window of the program
    };

    /// @brief The options of @p area that show, in the order of its widgets: each field once,
    ///        none inside another (the button of a color)
    [[nodiscard]] static std::vector<Option> in(QWidget& area);

    /// @brief The widget of the option
    [[nodiscard]] QWidget& widget() const { return *m_widget; }

    /// @brief Its kind
    [[nodiscard]] Kind kind() const { return m_kind; }

    /// @brief The option for the writer: its kind and its label or text; "(2)" after the
    ///        second option of the same name in its part of the window
    [[nodiscard]] QString name() const;

    /// @brief Whether the writer can set it now: it shows and works
    [[nodiscard]] bool settable() const;

    /// @brief The value it shows
    [[nodiscard]] QString value() const;

    /// @brief The values the tests give it, each other than its value: the other state of a
    ///        check box ("on" only for a radio button that is off: another one turns it off),
    ///        each other item of a list, the least and the greatest number, a text and a color
    ///        of the tests
    [[nodiscard]] QStringList otherValues() const;

    /// @brief Set @p value as the writer does: the space for a switch, the arrows for a list,
    ///        a number or a text typed over the old one; for a color its button, which opens
    ///        the color window of the program – the caller answers it (answerColorWindow())
    void set(const QString& value) const;

    /// @brief Answer the color window of the program, opened by set(), with @p color, as
    ///        the writer does: the color typed in its field, then OK
    static void answerColorWindow(QWidget& window, const QString& color);

private:
    Option(QWidget& widget, Kind kind) : m_widget(&widget), m_kind(kind) {}

    /// Its name, without its place among the options of the same name
    [[nodiscard]] QString ownName() const;

    QPointer<QWidget> m_widget;
    Kind m_kind;
    int m_twin = 1;  ///< Its place among the options of the same name in its part of the window
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_OPTIONS_H
