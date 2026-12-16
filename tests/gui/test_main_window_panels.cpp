// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_main_window_panels.cpp
/// @brief What the panels of the book window and its Navigator ask of the window, a chapter in
///        front: the status bar, the commands, the cards, Find in Book, the own fields, the tabs
///        of the Workshop and the gears

#include "kalahari_tests/gui/chapter_window.h"
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/navigator_coordinator.h>
#include <kalahari/gui/panels/editor_panel.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/gui/panels/properties_panel.h>
#include <kalahari/gui/panels/search_panel.h>
#include <kalahari/gui/panels/spread_card.h>

#include <catch2/catch_test_macros.hpp>

#include <QDockWidget>
#include <QGuiApplication>
#include <QTabWidget>

namespace core = kalahari::core;
namespace gui = kalahari::gui;
namespace test = kalahari::test;

namespace {

/// A panel or a coordinator of @p window; the test stops without it
template <typename Part>
Part& partOf(const test::ChapterWindow& window) {
    auto* part = window.window().findChild<Part*>();
    REQUIRE(part != nullptr);
    return *part;
}

/// A new card @p title of the characters of the Workshop of the book of @p window
QString addCharacter(const test::ChapterWindow& window, const QString& title) {
    core::ProjectManager& book = window.window().book();
    const core::KindRef character = core::ProjectManager::installedBookTypes().findKind(
        QStringLiteral("kalahari.base"), QStringLiteral("character"));
    REQUIRE(character);
    const QString id = book.addElement(character, title, core::BookPlace::Workshop);
    REQUIRE_FALSE(id.isEmpty());
    return id;
}

}  // namespace

TEST_CASE("Main window panels: what the Properties panel and the Navigator ask of the window",
          "[gui][windows][panels]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::ChapterWindow window;
    window.write({QStringLiteral("Anna went out into the rain.")});
    auto& properties = partOf<gui::PropertiesPanel>(window);
    auto& navigator = partOf<gui::NavigatorPanel>(window);
    auto& coordinator = partOf<gui::NavigatorCoordinator>(window);

    // A message of the Properties panel in the status bar
    emit properties.message(QStringLiteral("The card is saved"));
    CHECK(window.status() == "The card is saved");

    // A command of a module in a menu of the Navigator runs as in the menus
    emit navigator.moduleCommandRequested(QStringLiteral("edit.selectAll"));
    CHECK(window.text()->hasSelection());

    // Find in Book of a card: the Search panel comes to the front with its name
    const QString anna = addCharacter(window, QStringLiteral("Anna"));
    emit coordinator.findInBookRequested(anna);
    const auto* searchDock = window.window().findChild<QDockWidget*>(QStringLiteral("SearchDock"));
    REQUIRE(searchDock != nullptr);
    CHECK(searchDock->isVisible());
    CHECK(partOf<gui::SearchPanel>(window).searchText() == QStringLiteral("Anna"));
    window.closeOthers();

    // "+" of the cards of the paragraph: the window linking the paragraph at the cursor with a
    // card; New Field... and Insert in Text... of the own fields: their windows
    CHECK(test::closingWindows(window, [&properties]() {
              emit properties.requestLinkParagraphCard();
          }).size() == 1);
    CHECK(test::closingWindows(window, [&properties]() {
              emit properties.requestNewOwnField();
          }).size() == 1);
    CHECK(test::closingWindows(window, [&properties]() {
              emit properties.requestInsertOwnField(QString());
          }).size() == 1);

    // The gear of the card of a spread: Settings at its page
    gui::SpreadCard spread(window.window().book(), nullptr, QString());
    emit coordinator.spreadCardCreated(&spread);
    CHECK(test::closingWindows(window, [&spread]() { emit spread.settingsRequested(); }) ==
          QStringList{QStringLiteral("kalahari::gui::SettingsDialog")});

    // Insert > Footnote is not greyed out in a chapter: it says no reason
    CHECK(window.whyNot("insert.footnote").empty());

    // A card asked for by the Properties panel opens, as a chapter does
    core::ProjectManager& book = window.window().book();
    const QString calm = book.addElement(book.chapterKindFor(core::BookPlace::Main),
                                         QStringLiteral("Calm"), core::BookPlace::Main);
    REQUIRE_FALSE(calm.isEmpty());
    emit properties.requestOpenCard(calm);
    const gui::EditorPanel* front = window.window().getCurrentEditor();
    REQUIRE(front != nullptr);
    CHECK(front->property("elementId").toString() == calm);

    // Book Plan and For Publishers at the top of the Workshop of the Navigator: their tabs
    QTabWidget* tabs = window.tabs();
    REQUIRE(tabs != nullptr);
    const int count = tabs->count();
    emit navigator.requestOpenBookPlan(false);
    CHECK(tabs->count() == count + 1);
    emit navigator.requestOpenPublishing(false);
    CHECK(tabs->count() == count + 2);
}
