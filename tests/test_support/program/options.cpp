// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file options.cpp
/// @brief The options of a window: the fields whose value the writer sets

#include "kalahari_tests/program/options.h"

#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"

#include <kalahari/gui/dialogs/color_dialog.h>
#include <kalahari/gui/widgets/color_config_widget.h>
#include <kalahari/gui/widgets/folder_field.h>

#include <QAbstractItemModel>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDir>
#include <QDoubleSpinBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTextEdit>

#include <optional>
#include <vector>

namespace kalahari::test {

namespace {

/// The colors the tests give a color: rare, so that they are found where they show
constexpr const char* TEST_COLOR = "#c81e8c";
constexpr const char* OTHER_TEST_COLOR = "#1e8cc8";

/// The text the tests type in a text field; in the field of a folder, the folder of that
/// name in the folder of the tests
constexpr const char* TEST_TEXT = "Kalahari Test";

/// The items of a longer list (the fonts) tried: its first and its last
constexpr int ALL_ITEMS_TRIED = 16;

/// The kind of option @p widget is; none for another widget, and for a part of a field of
/// Qt (the text field of a list or a number)
std::optional<Option::Kind> kindOf(const QWidget& widget) {
    const QWidget* parent = widget.parentWidget();
    if (qobject_cast<const QAbstractSpinBox*>(parent) != nullptr ||
        qobject_cast<const QComboBox*>(parent) != nullptr) {
        return std::nullopt;
    }
    if (qobject_cast<const gui::ColorConfigWidget*>(&widget) != nullptr) {
        return Option::Kind::Color;
    }
    if (qobject_cast<const QCheckBox*>(&widget) != nullptr ||
        qobject_cast<const QRadioButton*>(&widget) != nullptr) {
        return Option::Kind::Switch;
    }
    if (qobject_cast<const QComboBox*>(&widget) != nullptr) {
        return Option::Kind::Choice;
    }
    if (qobject_cast<const QSpinBox*>(&widget) != nullptr ||
        qobject_cast<const QDoubleSpinBox*>(&widget) != nullptr ||
        qobject_cast<const QDateTimeEdit*>(&widget) != nullptr) {
        return Option::Kind::Number;
    }
    const auto* line = qobject_cast<const QLineEdit*>(&widget);
    const auto* text = qobject_cast<const QTextEdit*>(&widget);
    const auto* plain = qobject_cast<const QPlainTextEdit*>(&widget);
    if ((line != nullptr && !line->isReadOnly()) || (text != nullptr && !text->isReadOnly()) ||
        (plain != nullptr && !plain->isReadOnly())) {
        return Option::Kind::Text;
    }
    return std::nullopt;
}

/// The locale of number field @p field, as it writes its numbers
QLocale numberLocale(const QAbstractSpinBox& field) {
    QLocale locale = field.locale();
    if (!field.isGroupSeparatorShown()) {
        locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);
    }
    return locale;
}

/// The numbers of number field @p field: the least, the greatest, the one it shows
struct Numbers {
    double least;
    double most;
    double shown;
};

Numbers numbersOf(const QAbstractSpinBox& field) {
    if (const auto* whole = qobject_cast<const QSpinBox*>(&field)) {
        return {.least = static_cast<double>(whole->minimum()),
                .most = static_cast<double>(whole->maximum()),
                .shown = static_cast<double>(whole->value())};
    }
    const auto& real = static_cast<const QDoubleSpinBox&>(field);
    return {.least = real.minimum(), .most = real.maximum(), .shown = real.value()};
}

/// Number @p number written as @p field writes it, without its prefix and its suffix
QString plainNumber(const QAbstractSpinBox& field, double number) {
    if (qobject_cast<const QSpinBox*>(&field) != nullptr) {
        return numberLocale(field).toString(static_cast<int>(number));
    }
    const int decimals = static_cast<const QDoubleSpinBox&>(field).decimals();
    return numberLocale(field).toString(number, 'f', decimals);
}

/// Number @p number as @p field shows it: its special text for the least one, if it has one
QString shownNumber(const QAbstractSpinBox& field, double number) {
    if (number == numbersOf(field).least && !field.specialValueText().isEmpty()) {
        return field.specialValueText();
    }
    return plainNumber(field, number);
}

/// The value number or time field @p field shows, without its prefix and its suffix
QString shownValueOf(const QAbstractSpinBox& field) {
    if (const auto* time = qobject_cast<const QDateTimeEdit*>(&field)) {
        return time->text();
    }
    return shownNumber(field, numbersOf(field).shown);
}

/// The least and the greatest value of number or time field @p field, as it shows them
QStringList endsOf(const QAbstractSpinBox& field) {
    if (const auto* time = qobject_cast<const QDateTimeEdit*>(&field)) {
        return {time->locale().toString(time->minimumDateTime(), time->displayFormat()),
                time->locale().toString(time->maximumDateTime(), time->displayFormat())};
    }
    const Numbers numbers = numbersOf(field);
    return {shownNumber(field, numbers.least), shownNumber(field, numbers.most)};
}

/// The text to type in @p field for @p value: the least number for its special text
QString typedNumber(const QAbstractSpinBox& field, const QString& value) {
    if (value != field.specialValueText() ||
        qobject_cast<const QDateTimeEdit*>(&field) != nullptr) {
        return value;
    }
    return plainNumber(field, numbersOf(field).least);
}

/// The items of @p list the writer can choose: those that work
QStringList choosableItems(const QComboBox& list) {
    QStringList items;
    const QAbstractItemModel* model = list.model();
    for (int row = 0; row < list.count(); ++row) {
        if ((model->flags(model->index(row, list.modelColumn())) & Qt::ItemIsEnabled) != 0) {
            items << list.itemText(row);
        }
    }
    return items;
}

/// Choose item @p text of @p list with the arrows, as the writer does
void chooseItem(QComboBox& list, const QString& text) {
    const int target = list.findText(text, Qt::MatchExactly);
    for (int step = 0; step < list.count() && list.currentIndex() != target; ++step) {
        press(list, list.currentIndex() < target ? Qt::Key_Down : Qt::Key_Up);
    }
}

/// The text of text field @p widget
QString textOf(const QWidget& widget) {
    if (const auto* line = qobject_cast<const QLineEdit*>(&widget)) {
        return line->text();
    }
    if (const auto* text = qobject_cast<const QTextEdit*>(&widget)) {
        return text->toPlainText();
    }
    return static_cast<const QPlainTextEdit&>(widget).toPlainText();
}

/// The text the tests type in text field @p widget
QString testTextFor(const QWidget& widget) {
    if (qobject_cast<const gui::FolderField*>(widget.parentWidget()) != nullptr) {
        return QDir::temp().filePath(QString::fromLatin1(TEST_TEXT));
    }
    return QString::fromLatin1(TEST_TEXT);
}

/// Whether @p widget is in an option of @p options (the button of a color, the field of a
/// list)
bool inOption(const QWidget& widget, const std::vector<Option>& options) {
    for (const Option& option : options) {
        if (option.widget().isAncestorOf(&widget)) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::vector<Option> Option::in(QWidget& area) {
    std::vector<Option> options;
    for (QWidget* widget : area.findChildren<QWidget*>()) {
        const std::optional<Kind> kind = kindOf(*widget);
        if (kind && widget->isVisibleTo(&area) && !inOption(*widget, options)) {
            options.push_back(Option(*widget, *kind));
        }
    }
    // Options of the same name: the second is "(2)"
    QHash<QString, int> names;
    for (Option& option : options) {
        option.m_twin = ++names[option.ownName()];
    }
    return options;
}

QString Option::name() const {
    const QString own = ownName();
    return m_twin == 1 ? own : QStringLiteral("%1 (%2)").arg(own).arg(m_twin);
}

QString Option::ownName() const {
    const QString kind = bareName(m_widget->metaObject()->className());
    if (m_kind == Kind::Switch) {
        return QStringLiteral("%1 \"%2\"").arg(kind, shownText(*m_widget));
    }
    // A color is named by its label
    const auto* label = m_kind == Kind::Color ? m_widget->findChild<QLabel*>() : nullptr;
    if (label != nullptr) {
        return QStringLiteral("%1 \"%2\"").arg(kind, shownText(*label));
    }
    // A list or a field without a label: a screen reader names it by its value
    const QString named = screenReaderName(*m_widget);
    if (!named.isEmpty() && named != value()) {
        return QStringLiteral("%1 \"%2\"").arg(kind, named);
    }
    if (!m_widget->objectName().isEmpty()) {
        return QStringLiteral("%1 #%2").arg(kind, m_widget->objectName());
    }
    const QWidget* parent = m_widget->parentWidget();
    return QStringLiteral("%1 in %2").arg(kind, parent != nullptr ? describe(*parent) : QString());
}

bool Option::settable() const {
    return !m_widget.isNull() && m_widget->isVisibleTo(m_widget->window()) &&
           m_widget->isEnabled();
}

QString Option::value() const {
    switch (m_kind) {
    case Kind::Switch:
        return static_cast<const QAbstractButton&>(*m_widget).isChecked() ? QStringLiteral("on")
                                                                           : QStringLiteral("off");
    case Kind::Choice:
        return static_cast<const QComboBox&>(*m_widget).currentText();
    case Kind::Number:
        return shownValueOf(static_cast<const QAbstractSpinBox&>(*m_widget));
    case Kind::Text:
        return textOf(*m_widget);
    case Kind::Color:
        return static_cast<const gui::ColorConfigWidget&>(*m_widget).color().name();
    }
    return {};
}

QStringList Option::otherValues() const {
    QStringList values;
    switch (m_kind) {
    case Kind::Switch:
        values << (value() == QStringLiteral("on") ? QStringLiteral("off") : QStringLiteral("on"));
        if (qobject_cast<const QRadioButton*>(m_widget.data()) != nullptr) {
            values.removeAll(QStringLiteral("off"));
        }
        break;
    case Kind::Choice: {
        values = choosableItems(static_cast<const QComboBox&>(*m_widget));
        if (values.size() > ALL_ITEMS_TRIED) {
            values = QStringList{values.first(), values.last()};
        }
        break;
    }
    case Kind::Number:
        values = endsOf(static_cast<const QAbstractSpinBox&>(*m_widget));
        break;
    case Kind::Text:
        values << testTextFor(*m_widget);
        break;
    case Kind::Color:
        values << QString::fromLatin1(value() == QLatin1String(TEST_COLOR) ? OTHER_TEST_COLOR
                                                                           : TEST_COLOR);
        break;
    }
    values.removeAll(value());
    values.removeDuplicates();
    return values;
}

void Option::set(const QString& value) const {
    QWidget& widget = *m_widget;
    focus(widget);
    switch (m_kind) {
    case Kind::Switch:
        if (this->value() != value) {
            press(widget, Qt::Key_Space);
        }
        break;
    case Kind::Choice:
        chooseItem(static_cast<QComboBox&>(widget), value);
        break;
    case Kind::Number:
        // A time field has its first part chosen as the writer comes in, and takes the time
        // typed part by part; a number field takes the number typed over its text
        if (qobject_cast<QDateTimeEdit*>(&widget) != nullptr) {
            type(widget, value);
        } else {
            typeOver(widget, typedNumber(static_cast<const QAbstractSpinBox&>(widget), value));
        }
        press(widget, Qt::Key_Tab);  // The field takes the number as the writer leaves it
        break;
    case Kind::Text:
        typeOver(widget, value);
        if (qobject_cast<QLineEdit*>(&widget) != nullptr) {
            press(widget, Qt::Key_Tab);
        }
        break;
    case Kind::Color:
        widget.findChild<QPushButton*>()->click();
        break;
    }
}

void Option::answerColorWindow(QWidget& window, const QString& color) {
    auto& colors = static_cast<gui::dialogs::ColorDialog&>(window);
    focus(*colors.hexField());
    typeOver(*colors.hexField(), color);
    press(*colors.hexField(), Qt::Key_Tab);
    colors.acceptButton()->click();
}

}  // namespace kalahari::test
