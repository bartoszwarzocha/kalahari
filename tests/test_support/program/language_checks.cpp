// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file language_checks.cpp
/// @brief The checks of a window: whether it speaks the language of the program

#include "kalahari_tests/program/window_checks.h"

#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/program_translation.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"

#include <QAction>
#include <QMenu>
#include <QTabBar>
#include <QWidget>

#include <algorithm>

namespace kalahari::test {

namespace {

/// Whether @p text is a piece of what the writer wrote, @p written
bool isWritten(const QString& text, const QStringList& written) {
    return std::ranges::any_of(written,
                               [&text](const QString& piece) { return piece.contains(text); });
}

}  // namespace

QList<Finding> englishTexts(const QWidget& window, const QString& language,
                            const QStringList& written) {
    const ProgramTranslation& translation = ProgramTranslation::into(language);
    QList<Finding> found;
    const auto check = [&window, &translation, &written, &found](const QString& element,
                                                                 const QString& text) {
        if (translation.isEnglish(text) && !isWritten(text, written)) {
            found << Finding{.check = QStringLiteral("in English"),
                             .window = classOf(window),
                             .element = element,
                             .detail = text};
        }
    };
    check(QString(), window.windowTitle());
    for (const QWidget* widget : shownWidgets(window)) {
        check(describe(*widget), shownText(*widget));
        check(describe(*widget), widget->toolTip());
        if (const auto* tabs = qobject_cast<const QTabBar*>(widget)) {
            for (int tab = 0; tab < tabs->count(); ++tab) {
                check(describe(*widget), withoutAccessKey(tabs->tabText(tab)));
            }
        }
    }
    if (const auto* menu = qobject_cast<const QMenu*>(&window)) {
        for (const QAction* action : menu->actions()) {
            check(QStringLiteral("item"), shownText(*action));
        }
    }
    return found;
}

}  // namespace kalahari::test
