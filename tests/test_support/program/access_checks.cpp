// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file access_checks.cpp
/// @brief The checks of a window: whether the writer uses it from the keyboard and with a
///        screen reader

#include "kalahari_tests/program/window_checks.h"

#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/test_support/dialog_checks.h"

#include <kalahari/gui/widgets/collapsible_section.h>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAccessible>
#include <QAccessibleInterface>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStringList>
#include <QTextEdit>
#include <QWidget>

namespace kalahari::test {

namespace {

/// The findings of the check of the access keys in @p problems (the texts of one key in a
/// problem, "; " between the problems)
QList<Finding> keyFindings(const QWidget& window, const QString& problems) {
    QList<Finding> found;
    for (const QString& problem : problems.split(QStringLiteral("; "), Qt::SkipEmptyParts)) {
        found << Finding{.check = QStringLiteral("access keys"),
                         .window = classOf(window),
                         .element = problem,
                         .detail = QStringLiteral("the same key, or one Alt does not reach")};
    }
    return found;
}

/// Whether @p widget is a part of a field or a list of Qt (the field of a spin box, the
/// list of a combo box), which has the name of the whole
bool partOfQtWidget(const QWidget& widget) {
    const QWidget* parent = widget.parentWidget();
    return widget.objectName().startsWith(QStringLiteral("qt_")) ||
           qobject_cast<const QComboBox*>(parent) != nullptr ||
           qobject_cast<const QAbstractSpinBox*>(parent) != nullptr;
}

/// Whether @p widget is a control that the writer reaches with Tab and a screen reader names
/// by its label or its own name: a field, a list, a slider, a button without a text
bool needsName(const QWidget& widget) {
    if ((widget.focusPolicy() & Qt::TabFocus) == 0 || !widget.isEnabled() ||
        partOfQtWidget(widget)) {
        return false;
    }
    if (const auto* button = qobject_cast<const QAbstractButton*>(&widget)) {
        return button->text().isEmpty();
    }
    return qobject_cast<const QLineEdit*>(&widget) != nullptr ||
           qobject_cast<const QComboBox*>(&widget) != nullptr ||
           qobject_cast<const QAbstractSpinBox*>(&widget) != nullptr ||
           qobject_cast<const QAbstractSlider*>(&widget) != nullptr ||
           qobject_cast<const QAbstractItemView*>(&widget) != nullptr ||
           qobject_cast<const QTextEdit*>(&widget) != nullptr ||
           qobject_cast<const QPlainTextEdit*>(&widget) != nullptr;
}

/// The name a screen reader gives @p widget
QString nameForScreenReader(QWidget& widget) {
    QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(&widget);
    return accessible == nullptr ? QString() : accessible->text(QAccessible::Name).trimmed();
}

}  // namespace

QList<Finding> accessKeyProblems(const QWidget& window) {
    // Alt and the key of a field go from one section to the next: two sections may share keys
    return keyFindings(window, window.findChildren<gui::CollapsibleSection*>().isEmpty()
                                   ? shownKeyProblems(window)
                                   : sectionKeyProblems(window));
}

QList<Finding> unnamedControls(const QWidget& window) {
    QList<Finding> found;
    for (QWidget* widget : shownWidgets(window)) {
        if (needsName(*widget) && nameForScreenReader(*widget).isEmpty()) {
            found << Finding{.check = QStringLiteral("screen reader"),
                             .window = classOf(window),
                             .element = describe(*widget),
                             .detail = QStringLiteral("no label and no name of its own")};
        }
    }
    return found;
}

}  // namespace kalahari::test
