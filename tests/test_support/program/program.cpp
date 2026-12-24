// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file program.cpp
/// @brief The program as the writer starts it, for the tests of the whole program

#include "kalahari_tests/program/program.h"

#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/test_support/built_in_book_types.h"

#include <kalahari/core/art_provider.h>
#include <kalahari/core/icon_registry.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/theme_manager.h>
#include <kalahari/editor/book_editor_accessible.h>
#include <kalahari/gui/icon_registrar.h>
#include <kalahari/gui/kalahari_style.h>
#include <kalahari/gui/widget_keys.h>
#include <kalahari/gui/widget_wheel.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QStringList>
#include <QStyle>
#include <QStyleHints>

namespace kalahari::test {

namespace {

/// The application of the tests
QApplication& application() {
    return *qobject_cast<QApplication*>(QCoreApplication::instance());
}

}  // namespace

Program::Program()
    : m_style(QApplication::style()->name()),
      m_cursorFlashTime(QApplication::cursorFlashTime()) {
    INFO("A test of the whole program begins with ranInOwnProcess()");
    REQUIRE(processIsNew());
    // The writer comes to every control with Tab, buttons too, as on Windows and Linux; on
    // macOS with the keyboard navigation of the system on (Full Keyboard Access: without it
    // Tab goes only to the fields and lists, qcocoatheme.mm of Qt)
    INFO("Tab does not go to every control: on macOS turn on System Settings > Keyboard > "
         "Keyboard navigation");
    REQUIRE(QGuiApplication::styleHints()->tabFocusBehavior() == Qt::TabFocusAllControls);
    QApplication& app = application();
    const QObjectList before = app.children();
    gui::installWidgetWheel(app);
    gui::installWidgetKeys(app);
    for (QObject* child : app.children()) {
        if (!before.contains(child)) {
            m_filters << child;
        }
    }
    editor::installBookEditorAccessibility();

    // The style before the palette, as the program sets them; the application owns it
    auto* style = new gui::KalahariStyle();
    style->setParent(qApp);
    QApplication::setStyle(style);
    gui::registerAllIcons();
    core::IconRegistry::getInstance().initialize();
    core::ArtProvider::getInstance().initialize();
    core::ThemeManager::getInstance().refreshTheme();
    core::ProjectManager::loadBookTypes({test::builtInBookTypes()});
    QApplication::setCursorFlashTime(0);
}

Program::~Program() {
    QApplication::setCursorFlashTime(m_cursorFlashTime);
    QApplication::setStyle(m_style);
    core::ThemeManager::getInstance().refreshTheme();
    for (const QPointer<QObject>& filter : m_filters) {
        delete filter.data();
    }
}

}  // namespace kalahari::test
