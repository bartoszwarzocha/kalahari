// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_elements.cpp
/// @brief The elements of a window as the writer sees them

#include "kalahari_tests/program/window_elements.h"

#include <QAbstractButton>
#include <QAction>
#include <QAccessible>
#include <QAccessibleInterface>
#include <QAbstractScrollArea>
#include <QComboBox>
#include <QDir>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTabBar>
#include <QTextDocumentFragment>
#include <QWidget>

namespace kalahari::test {

namespace {

/// The longest text of an element in describe()
constexpr qsizetype DESCRIBED_TEXT = 48;


/// The text of a label, also of a rich one
QString labelText(const QLabel& label) {
    const QString text = label.text();
    const bool rich = label.textFormat() == Qt::RichText ||
                      (label.textFormat() == Qt::AutoText && Qt::mightBeRichText(text));
    return rich ? QTextDocumentFragment::fromHtml(text).toPlainText()
                : withoutAccessKey(text);
}

/// The class of @p widget without the namespaces of the program
QString shortClassOf(const QWidget& widget) {
    return QString::fromLatin1(widget.metaObject()->className())
        .remove(QStringLiteral("kalahari::"));
}

/// The place of @p widget among the widgets of its class in its parent, from 1
qsizetype placeAmongItsKind(const QWidget& widget) {
    const QWidget* parent = widget.parentWidget();
    if (parent == nullptr) {
        return 1;
    }
    qsizetype place = 0;
    for (const QObject* child : parent->children()) {
        if (child->metaObject() == widget.metaObject()) {
            ++place;
        }
        if (child == &widget) {
            break;
        }
    }
    return place;
}

/// The text of @p widget that names it in every run of the tests (steady()): not what a
/// field holds (the writer's data)
QString steadyText(const QWidget& widget) {
    const bool holdsData = qobject_cast<const QComboBox*>(&widget) != nullptr ||
                           (qobject_cast<const QLineEdit*>(&widget) != nullptr &&
                            !qobject_cast<const QLineEdit*>(&widget)->text().isEmpty());
    return holdsData ? QString() : steady(shownText(widget));
}

}  // namespace

QString steady(const QString& text) {
    static const QRegularExpression TEMPORARY_FOLDER(QStringLiteral("kalahari-tests-\\w{6}"));
    static const QRegularExpression DIGIT(QStringLiteral("\\d"));
    return text.simplified()
        .replace(QDir::homePath(), QStringLiteral("~"))
        .replace(TEMPORARY_FOLDER, QStringLiteral("kalahari-tests-XXXXXX"))
        .replace(DIGIT, QStringLiteral("#"));
}

QString withoutAccessKey(const QString& text) {
    QString shown;
    shown.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('&') && i + 1 < text.size()) {
            ++i;
        }
        shown += text.at(i);
    }
    return shown;
}

QList<QWidget*> shownWidgets(const QWidget& window) {
    QList<QWidget*> shown;
    for (QWidget* widget : window.findChildren<QWidget*>()) {
        if (widget->window() == &window && widget->isVisibleTo(&window)) {
            shown << widget;
        }
    }
    return shown;
}

QString shownText(const QAction& action) {
    return withoutAccessKey(action.text().section(QLatin1Char('\t'), 0, 0));
}

QString shownText(const QWidget& widget) {
    if (const auto* label = qobject_cast<const QLabel*>(&widget)) {
        return labelText(*label);
    }
    if (const auto* button = qobject_cast<const QAbstractButton*>(&widget)) {
        return withoutAccessKey(button->text());
    }
    if (const auto* group = qobject_cast<const QGroupBox*>(&widget)) {
        return withoutAccessKey(group->title());
    }
    if (const auto* field = qobject_cast<const QLineEdit*>(&widget)) {
        return field->text().isEmpty() ? field->placeholderText() : field->text();
    }
    if (const auto* choice = qobject_cast<const QComboBox*>(&widget)) {
        return choice->currentText();
    }
    return {};
}

QString screenReaderName(QWidget& widget) {
    QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(&widget);
    return accessible == nullptr ? QString() : accessible->text(QAccessible::Name).trimmed();
}

QString describe(const QWidget& widget) {
    const QString kind = shortClassOf(widget);
    const QString text = steadyText(widget);
    if (!text.isEmpty()) {
        const QString shown =
            text.size() > DESCRIBED_TEXT ? text.left(DESCRIBED_TEXT) + QStringLiteral("...")
                                         : text;
        return QStringLiteral("%1 \"%2\"").arg(kind, shown);
    }
    if (!widget.objectName().isEmpty() && !widget.objectName().startsWith(QStringLiteral("qt_"))) {
        return QStringLiteral("%1 #%2").arg(kind, widget.objectName());
    }
    if (!widget.toolTip().isEmpty()) {
        return QStringLiteral("%1 tooltip \"%2\"")
            .arg(kind, steady(widget.toolTip()).left(DESCRIBED_TEXT));
    }
    return QStringLiteral("%1 (%2)").arg(kind).arg(placeAmongItsKind(widget));
}

QString pathOf(const QWidget& widget, const QWidget& window) {
    QStringList steps;
    for (const QWidget* each = &widget; each != nullptr && each != &window;
         each = each->parentWidget()) {
        // Not its place among its kind: a page made when it first shows takes the next place
        const QString name = each->objectName();
        steps.prepend(name.isEmpty() || name.startsWith(QStringLiteral("qt_"))
                          ? shortClassOf(*each)
                          : shortClassOf(*each) + QLatin1Char('#') + name);
    }
    return steps.join(QLatin1Char('/'));
}

bool scrolls(const QWidget& widget, const QWidget& window) {
    for (const QWidget* each = widget.parentWidget(); each != nullptr && each != &window;
         each = each->parentWidget()) {
        const auto* area = qobject_cast<const QAbstractScrollArea*>(each->parentWidget());
        const auto* tabs = qobject_cast<const QTabBar*>(each);
        if ((area != nullptr && area->viewport() == each) ||
            (tabs != nullptr && tabs->usesScrollButtons())) {
            return true;
        }
    }
    return false;
}

}  // namespace kalahari::test
