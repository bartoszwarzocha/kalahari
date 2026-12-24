// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_editor_panel.cpp
/// @brief The editor panel between the settings and its editor

#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/statistics_collector.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/context_menu_reader.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QList>
#include <QScreen>
#include <QTabWidget>

#include <algorithm>
#include <memory>
#include <vector>

namespace kalahari {

using Catch::Approx;

TEST_CASE("Editor panel: the paper chosen in the editor is kept in the settings", "[gui][editor]") {
    // Regression: Switch to Light Mode / Switch to Dark Mode in the editor's context menu
    // changed only the editor on the screen, so the next start, or Apply in the settings,
    // brought the saved paper back
    auto& settings = core::SettingsManager::getInstance();
    settings.set<bool>("editor.darkMode", true);
    gui::EditorPanel panel(kalahari::test::book(), kalahari::test::commands());
    editor::BookEditor* bookEditor = panel.getBookEditor();
    REQUIRE(bookEditor->editorColorMode() == editor::EditorColorMode::Dark);

    bookEditor->toggleEditorColorMode();
    CHECK(bookEditor->editorColorMode() == editor::EditorColorMode::Light);
    CHECK_FALSE(settings.get<bool>("editor.darkMode", true));

    // The settings applied again keep the paper
    panel.applySettings();
    CHECK(bookEditor->editorColorMode() == editor::EditorColorMode::Light);

    bookEditor->toggleEditorColorMode();
    CHECK(bookEditor->editorColorMode() == editor::EditorColorMode::Dark);
    CHECK(settings.get<bool>("editor.darkMode", false));
}

TEST_CASE("Editor panel: Focus comes from the settings", "[gui][editor]") {
    auto& settings = core::SettingsManager::getInstance();
    gui::EditorPanel panel(kalahari::test::book(), kalahari::test::commands());
    CHECK_FALSE(panel.getBookEditor()->isFocusModeEnabled());

    // View > Focus keeps its state in the settings of all editors
    settings.set<bool>("editor.focus.enabled", true);
    panel.applySettings();
    CHECK(panel.getBookEditor()->isFocusModeEnabled());

    settings.set<bool>("editor.focus.enabled", false);
    panel.applySettings();
    CHECK_FALSE(panel.getBookEditor()->isFocusModeEnabled());
}

TEST_CASE("Editor panel: every document opens at 100%, or at the page's width when it is wider",
          "[gui][editor]") {
    // Regression: only the first chapter of the run fitted a small screen; a chapter
    // opened after it opened at 100%, wider than the editor
    const auto open = [](int editorWidth) {
        auto panel =
            std::make_unique<gui::EditorPanel>(kalahari::test::book(), kalahari::test::commands());
        test::resizeWidget(*panel, QSize(editorWidth, 600));  // the size of its tab
        editor::BookEditor* bookEditor = panel->getBookEditor();
        test::resizeWidget(*bookEditor, panel->size());  // all of the panel
        bookEditor->fromKml(test::kmlOf({QStringLiteral("A chapter")}));
        return panel;
    };

    // The width of the page at 100%, as Page Width counts it: the screen's resolution and
    // the paper's scale make it differ between the systems
    const auto probe = open(1000);
    probe->getBookEditor()->zoomToPageWidth();
    const double pageAt100 = 1000.0 / probe->getBookEditor()->zoomFactor();

    struct Opened {
        double editorPerPage;  ///< The editor's width for the page's width at 100%
        bool pageWiderThanEditor;
    };
    for (const Opened& document : {Opened{.editorPerPage = 0.6, .pageWiderThanEditor = true},
                                   Opened{.editorPerPage = 0.6, .pageWiderThanEditor = true},
                                   Opened{.editorPerPage = 1.5, .pageWiderThanEditor = false}}) {
        const int editorWidth = static_cast<int>(document.editorPerPage * pageAt100);
        CAPTURE(editorWidth);
        const auto panel = open(editorWidth);
        editor::BookEditor* bookEditor = panel->getBookEditor();
        const double opened = bookEditor->zoomFactor();

        bookEditor->zoomToPageWidth();
        const double pageWidth = bookEditor->zoomFactor();
        REQUIRE((pageWidth < 1.0) == document.pageWiderThanEditor);
        CHECK(opened == Approx(std::min(1.0, pageWidth)));
    }
}

TEST_CASE("Editor panel: the pages keep their size on paper when the screen's scaling changes",
          "[gui][editor]") {
    // Regression: another display scaling (125% to 150% on Windows) while the program ran
    // left the pages at the old scale, so zoom 100% no longer showed their size on paper
    // until the next start
    gui::EditorPanel panel(kalahari::test::book(), kalahari::test::commands());
    editor::BookEditor* bookEditor = panel.getBookEditor();
    QScreen* screen = panel.screen();
    REQUIRE(screen != nullptr);
    const double onPaper = editor::BookEditor::paperScaleOf(screen);

    // The scale from the screen before the change
    bookEditor->setPaperScale(onPaper + 0.25);
    REQUIRE(bookEditor->paperScale() == Approx(onPaper + 0.25));

    SECTION("another display scaling or resolution: the screen's size in pixels changes") {
        emit screen->physicalDotsPerInchChanged(screen->physicalDotsPerInch());
    }
    SECTION("another logical resolution of the screen") {
        emit screen->logicalDotsPerInchChanged(screen->logicalDotsPerInch());
    }
    CHECK(bookEditor->paperScale() == Approx(onPaper));
}

TEST_CASE("Editor panel: the words written are counted in the chapter in front",
          "[gui][editor][statistics]") {
    // Regression: the writing session followed the chapter opened last, not the one in
    // front, and closing any tab stopped it
    editor::StatisticsCollector collector;
    QTabWidget tabs;
    auto* first = new gui::EditorPanel(kalahari::test::book(), kalahari::test::commands());
    first->getBookEditor()->fromKml(test::kmlOf({QStringLiteral("One two")}));
    auto* second = new gui::EditorPanel(kalahari::test::book(), kalahari::test::commands());
    second->getBookEditor()->fromKml(test::kmlOf({QStringLiteral("Three four five")}));
    tabs.addTab(first, QStringLiteral("First"));
    tabs.addTab(second, QStringLiteral("Second"));
    tabs.show();

    // As the Navigator gives it to every chapter it opens
    first->setStatisticsCollector(&collector);
    second->setStatisticsCollector(&collector);
    CHECK(collector.wordCount() == 2);

    tabs.setCurrentIndex(1);
    CHECK(collector.wordCount() == 3);
    tabs.setCurrentIndex(0);
    CHECK(collector.wordCount() == 2);

    // The tab behind closed: the chapter in front is still followed
    delete second;
    CHECK(collector.wordCount() == 2);

    // The chapter in front closed: it is forgotten
    delete first;
    CHECK(collector.wordCount() == 0);
}

TEST_CASE("Editor panel: the text's context menu has the commands of the Edit menu",
          "[gui][editor]") {
    // Regression: the menu cut, copied, pasted and selected all with items of its own,
    // without the icons and the keys of the Edit menu
    gui::registerAllCommands(kalahari::test::commands(), gui::CommandCallbacks{});
    auto& registry = test::commands();
    gui::EditorPanel panel(kalahari::test::book(), kalahari::test::commands());
    editor::BookEditor* bookEditor = panel.getBookEditor();
    bookEditor->fromKml(test::kmlOf({QStringLiteral("One two")}));
    bookEditor->selectAll();

    // The menu key opens it at the cursor
    const test::ContextMenuReader reader(bookEditor);
    QContextMenuEvent event(QContextMenuEvent::Keyboard, QPoint(), QPoint());
    QCoreApplication::sendEvent(bookEditor, &event);
    CHECK(test::waitUntil([] { return QApplication::activePopupWidget() == nullptr; }));
    REQUIRE(reader.menusRead() == 1);
    QList<const QAction*> commands;
    QStringList texts;
    for (const test::MenuItem& item : reader.items()) {
        if (!item.separator) {
            commands.append(item.action);
            texts.append(item.text.section(QLatin1Char('\t'), 0, 0));
        }
    }
    const QList<const QAction*> edit = {registry.getAction(QStringLiteral("edit.cut")),
                                        registry.getAction(QStringLiteral("edit.copy")),
                                        registry.getAction(QStringLiteral("edit.paste")),
                                        registry.getAction(QStringLiteral("edit.selectAll"))};
    REQUIRE_FALSE(edit.contains(nullptr));
    REQUIRE(commands.size() > edit.size() + 3);
    // Cut to Clippings under Cut, Paste Special and Insert > Clipping under Paste, under names
    // of the menu
    CHECK(commands.at(0) == edit.at(0));
    CHECK(texts.at(1) == QStringLiteral("Cut to C&lippings"));
    CHECK(commands.at(2) == edit.at(1));
    CHECK(commands.at(3) == edit.at(2));
    CHECK(texts.at(4) == QStringLiteral("Paste &Special"));
    CHECK(texts.at(5) == QStringLiteral("&Insert Clipping..."));
    CHECK(commands.at(6) == edit.at(3));
}

TEST_CASE("Editor panel: says whether its text differs from the saved text", "[gui][editor]") {
    gui::EditorPanel panel(kalahari::test::book(), kalahari::test::commands());
    REQUIRE(panel.setContent(test::kmlOf({QStringLiteral("One two.")})));
    std::vector<bool> said;  // what modifiedChanged() said, in order
    QObject::connect(&panel, &gui::EditorPanel::modifiedChanged,
                     [&said](bool modified) { said.push_back(modified); });
    CHECK_FALSE(panel.isModified());

    editor::BookEditor* bookEditor = panel.getBookEditor();
    bookEditor->setCursorPosition({.paragraph = 0, .offset = 3});
    bookEditor->insertText(QStringLiteral(","));
    CHECK(panel.isModified());
    CHECK(said == std::vector<bool>{true});

    panel.setUnmodified();  // as after saving it
    CHECK_FALSE(panel.isModified());
    CHECK(said == std::vector<bool>{true, false});

    // The text of a plain text file, typed in and brought back
    panel.setText(QStringLiteral("Line one\nLine two"));
    bookEditor->setCursorPosition({.paragraph = 1, .offset = 0});
    bookEditor->insertText(QStringLiteral("x"));
    CHECK(panel.isModified());
    bookEditor->deleteBackward();
    CHECK_FALSE(panel.isModified());
    CHECK(test::waitUntil([&said]() { return !said.back(); }));
}

}  // namespace kalahari
