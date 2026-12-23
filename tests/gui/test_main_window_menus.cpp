// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_main_window_menus.cpp
/// @brief The menus of the book window on a chapter in front, the keys in its text: the Table,
///        Image, Format, View, Edit, Insert and Book menus, what their commands do, which
///        windows they open and why a greyed out one is greyed out

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/chapter_window.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/mindmap/registered_mind_maps.h"
#include <kalahari/core/settings_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_appearance.h>
#include <kalahari/editor/text_images.h>
#include <kalahari/editor/view_modes.h>
#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/dialogs/message_dialog.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/editor_panel.h>
#include <kalahari/gui/settings_dialog.h>
#include <kalahari/gui/widgets/color_menu.h>
#include <kalahari_tests/own_file_dialogs.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QClipboard>
#include <QDockWidget>
#include <QGuiApplication>
#include <QImage>
#include <QPointer>
#include <QTabWidget>

#include <optional>
#include <string>
#include <utility>

namespace core = kalahari::core;
namespace editor = kalahari::editor;
namespace gui = kalahari::gui;
namespace test = kalahari::test;
using gui::MainWindow;
using gui::dialogs::MessageDialog;

namespace {

/// The selected image of the text, as it is now
editor::ImageProperties selectedImage(const editor::BookEditor& text) {
    const std::optional<int> position = text.selectedImage();
    REQUIRE(position.has_value());
    const std::optional<editor::ImageProperties> image =
        editor::imageAt(*text.textDocument(), *position);
    REQUIRE(image.has_value());
    return *image;
}

}  // namespace

// =============================================================================
// The Table menu
// =============================================================================

TEST_CASE("Main window menus: the Table menu in the table of the chapter in front",
          "[gui][windows][menus][tables]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("Before"), QStringLiteral("After")});
    editor::BookEditor& text = *window.text();
    text.moveCursorToDocStart();

    // Outside a table: the commands of a table say why they are greyed out
    CHECK(window.whyNot("table.deleteRows") == "The cursor is not in a table");
    CHECK(window.whyNot("table.selectCell") == "The cursor is not in a table");
    CHECK(window.whyNot("table.mergeCells") == "The cursor is not in a table");
    CHECK(window.whyNot("table.headerRows") == "The cursor is not in a table");
    CHECK(window.whyNot("table.insert").empty());
    // Table > Insert Table... opens its window, of the chapter's panel
    CHECK_FALSE(test::closingWindows(window, "table.insert").isEmpty());

    // In a table
    text.insertTable(2, 2, false);
    REQUIRE(text.isInTable());
    CHECK(window.whyNot("table.insert") == MainWindow::tr("A cell of a table holds only text").toStdString());
    CHECK(window.whyNot("insert.table") == MainWindow::tr("A cell of a table holds only text").toStdString());
    CHECK(window.whyNot("insert.pageBreak") == MainWindow::tr("A cell of a table holds only text").toStdString());
    CHECK(window.whyNot("table.mergeCells") == "Select the cells to merge");
    CHECK(window.whyNot("table.selectCell").empty());
    CHECK_FALSE(window.whyNot("table.textToTable").empty());
    CHECK(window.enabled("table.deleteRows"));

    // The changes of the table
    for (const char* id : {"table.insertRowsAbove", "table.insertRowsBelow",
                           "table.insertColumnsLeft", "table.insertColumnsRight",
                           "table.selectCell", "table.selectRow", "table.selectColumn",
                           "table.selectTable", "table.distributeRows", "table.distributeColumns",
                           "table.headerRows", "table.headerRows", "table.mergeCells"}) {
        INFO(id);
        CHECK(window.run(id));
        REQUIRE(text.isInTable());
    }
    // The windows of the table, of the chapter's panel; the caption's
    for (const char* id : {"table.splitCells", "table.sort", "table.tableToText",
                           "table.properties", "table.caption"}) {
        INFO(id);
        window.run("table.selectCell");
        test::closingWindows(window, id);
        REQUIRE(text.isInTable());
    }
    CHECK(window.run("table.deleteTable"));
    REQUIRE_FALSE(text.isInTable());
    // The deletions of a new table: the cell's column and row, then the whole table
    text.insertTable(3, 3, false);
    for (const char* id : {"table.deleteColumns", "table.deleteRows"}) {
        INFO(id);
        CHECK(window.run(id));
        REQUIRE(text.isInTable());
    }
    CHECK(window.run("table.deleteTable"));
    CHECK_FALSE(text.isInTable());
    // Text to Table... over paragraphs of text opens its window
    text.selectAll();
    CHECK(window.enabled("table.textToTable"));
    CHECK_FALSE(test::closingWindows(window, "table.textToTable").isEmpty());
}

// =============================================================================
// The Image menu
// =============================================================================

TEST_CASE("Main window menus: the Image menu on the image selected in the chapter in front",
          "[gui][windows][menus][images]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("Before"), QStringLiteral("After")});
    editor::BookEditor& text = *window.text();
    text.moveCursorToDocStart();

    // Without a selected image the commands say why they are greyed out
    for (const char* id : {"image.rotateRight", "image.crop", "image.saveAs", "image.wrapSquareLeft",
                           "image.originalSize", "image.change"}) {
        INFO(id);
        CHECK_FALSE(window.enabled(id));
        CHECK(window.whyNot(id) == "Select an image in the text");
    }
    CHECK_FALSE(window.checked("image.filterNone"));

    // A picture inserted in the chapter, selected
    QImage picture(40, 30, QImage::Format_RGB32);
    picture.fill(Qt::darkCyan);
    REQUIRE(text.insertPicture(picture));
    REQUIRE(text.selectedImage().has_value());
    window.giveKeys();
    CHECK(window.whyNot("image.rotateRight").empty());
    CHECK(window.whyNot("image.saveAs") == "The image's file is not in the book's folder");
    CHECK(window.whyNot("image.originalSize") == "The image already has the size of its file");
    CHECK(window.whyNot("image.change") ==
          "Save the file first: its images are kept in a folder next to it");
    CHECK(window.whyNot("image.wrapSquareLeft") ==
          "The text flows only around an image alone in its paragraph, outside a table");
    CHECK(window.enabled("image.saveAs"));
    CHECK(window.enabled("image.crop"));

    // The turns and the flips
    CHECK(window.run("image.rotateRight"));
    CHECK(selectedImage(text).rotation == 1);
    CHECK(window.run("image.rotateLeft"));
    CHECK(selectedImage(text).rotation == 0);
    CHECK(window.run("image.flipHorizontal"));
    CHECK(selectedImage(text).flipHorizontal);
    CHECK(window.run("image.flipVertical"));
    CHECK(selectedImage(text).flipVertical);

    // The filters, the one of the image checked
    for (const auto& [id, filter] : {std::pair{"image.filterGrayscale", editor::ImageFilter::Grayscale},
                                     std::pair{"image.filterSepia", editor::ImageFilter::Sepia},
                                     std::pair{"image.filterBlackWhite", editor::ImageFilter::BlackWhite},
                                     std::pair{"image.filterWash", editor::ImageFilter::Wash},
                                     std::pair{"image.filterNone", editor::ImageFilter::None}}) {
        INFO(id);
        CHECK(window.run(id));
        CHECK(selectedImage(text).filter == filter);
        CHECK(window.checked(id));
    }

    // The ways the text flows around it, the one of the image checked
    for (const auto& [id, wrap] : {std::pair{"image.wrapSquareLeft", editor::ImageWrap::SquareLeft},
                                   std::pair{"image.wrapSquareRight", editor::ImageWrap::SquareRight},
                                   std::pair{"image.wrapTopBottom", editor::ImageWrap::TopBottom},
                                   std::pair{"image.wrapInline", editor::ImageWrap::Inline}}) {
        INFO(id);
        REQUIRE(window.enabled(id));
        CHECK(window.run(id));
        CHECK(selectedImage(text).wrap == wrap);
        CHECK(window.checked(id));
    }

    // Crop: the marks in the text, Esc leaves them
    CHECK(window.run("image.crop"));
    CHECK(text.imageCropInProgress().has_value());
    text.finishImageCrop(false);
    CHECK_FALSE(text.imageCropInProgress().has_value());

    // The windows of the image, of the chapter's panel; the caption's; the files' of the system
    for (const char* id : {"image.properties", "image.altText", "image.rotateOptions",
                           "image.colorOptions", "image.addCaption", "image.change",
                           "image.saveAs", "image.filterAll"}) {
        INFO(id);
        REQUIRE(text.selectedImage().has_value());
        test::closingWindows(window, id);
        window.closeOthers();
    }
    if (window.enabled("image.originalSize")) {
        CHECK(window.run("image.originalSize"));
    }
}

// =============================================================================
// The View menu
// =============================================================================

TEST_CASE("Main window menus: the View menu over the chapter in front",
          "[gui][windows][menus][view]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("Rain fell on the roofs of the town.")});
    const editor::BookEditor& text = *window.text();

    // The view modes of the chapter
    CHECK(window.run("view.mode.page"));
    CHECK(text.viewMode() == editor::ViewMode::Page);
    CHECK(window.status() == "View mode: Page Layout");
    CHECK(window.run("view.mode.continuous"));
    CHECK(text.viewMode() == editor::ViewMode::Continuous);
    CHECK(window.status() == "View mode: Continuous");

    // The settings of every editor, on and off again
    auto& settings = core::SettingsManager::getInstance();
    for (const auto& [id, key] : {std::pair{"view.typewriter", "editor.typewriter.enabled"},
                                  std::pair{"view.focus", "editor.focus.enabled"},
                                  std::pair{"view.darkPaper", "editor.darkMode"},
                                  std::pair{"view.textFrameBorder", "editor.textFrameBorder.show"},
                                  std::pair{"view.annotationCards", "editor.annotationCards.show"},
                                  std::pair{"view.showFormattingMarks", "editor.showFormattingMarks"}}) {
        INFO(id);
        const test::ChangedSetting<bool> off(key, false);
        CHECK(window.run(id));
        CHECK(settings.get<bool>(key, false));
        const std::string on = window.status();
        CHECK(window.run(id));
        CHECK_FALSE(settings.get<bool>(key, true));
        CHECK(window.status() != on);
    }

    // The numbers on the margin: chosen again, they go off
    {
        const test::ChangedSetting<std::string> none("editor.marginNumbers.mode",
                                        editor::MARGIN_NUMBERING_NONE);
        CHECK(window.run("view.marginNumbers.lines"));
        CHECK(window.status() == "Margin numbering: lines");
        CHECK(window.run("view.marginNumbers.paragraphs"));
        CHECK(window.status() == "Margin numbering: paragraphs");
        CHECK(window.run("view.marginNumbers.paragraphs"));
        CHECK(window.status() == "Margin numbering: off");
        CHECK(window.run("view.marginNumbers.none"));
        CHECK(window.status() == "Margin numbering: off");
        // Numbering Settings... opens the page of the Settings dialog
        CHECK(test::closingWindows(window, "view.marginNumbers.settings").size() == 1);
    }

    // The zoom of the chapter
    const double zoom = text.zoomFactor();
    CHECK(window.run("view.zoomIn"));
    CHECK(text.zoomFactor() > zoom);
    CHECK(window.run("view.zoomOut"));
    CHECK(window.run("view.zoomPageWidth"));
    CHECK(window.run("view.zoomWholePage"));
    CHECK(window.run("view.resetZoom"));

    // Distraction-Free, which Full Screen leaves
    CHECK(window.run("view.mode.distraction-free"));
    CHECK(window.checked("view.mode.distraction-free"));
    CHECK(text.isDistractionFree());
    CHECK(window.run("view.fullScreen"));
    CHECK_FALSE(window.checked("view.mode.distraction-free"));
    CHECK_FALSE(text.isDistractionFree());
    // Full Screen on and off
    CHECK(window.run("view.fullScreen"));
    CHECK(window.window().isFullScreen());
    CHECK(window.checked("view.fullScreen"));
    CHECK(window.run("view.fullScreen"));
    CHECK_FALSE(window.window().isFullScreen());
    window.giveKeys();

    // The plan of the book, its outline and the card For Publishers on their tabs
    for (const char* id : {"view.plotBoard", "view.outline", "book.publishing"}) {
        INFO(id);
        CHECK(window.run(id));
        window.window().openChapter(window.chapter(), QStringLiteral("The Storm"));
        window.giveKeys();
    }
    CHECK(window.run("view.resetLayout"));
    CHECK(window.status() == "Layout reset to default");

    // The Dashboard in front: no document, the zoom and Distraction-Free greyed out
    CHECK(window.run("view.dashboard"));
    CHECK(window.window().getCurrentEditor() == nullptr);
    CHECK_FALSE(window.enabled("view.zoomIn"));
    CHECK_FALSE(window.enabled("view.mode.distraction-free"));
}

// =============================================================================
// The Format menu
// =============================================================================

TEST_CASE("Main window menus: the Format menu in the chapter in front",
          "[gui][windows][menus][format]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("rain fell on the roofs of the town")});
    editor::BookEditor& text = *window.text();
    text.selectAll();

    // The formats of the selection
    for (const char* id : {"format.bold", "format.italic", "format.underline",
                           "format.strikethrough", "format.superscript", "format.subscript",
                           "format.smallCaps", "format.allCaps", "format.clearFormatting",
                           "format.increaseIndent", "format.decreaseIndent",
                           "format.style.quote", "format.style.body"}) {
        INFO(id);
        CHECK(window.run(id));
    }
    // The case
    CHECK(window.run("format.case.upper"));
    CHECK(text.plainText().contains(QStringLiteral("RAIN FELL")));
    CHECK(window.run("format.case.lower"));
    CHECK(text.plainText().contains(QStringLiteral("rain fell")));
    for (const char* id : {"format.case.sentence", "format.case.capitalize", "format.case.toggle"}) {
        INFO(id);
        CHECK(window.run(id));
    }
    // The alignments, the one of the paragraph checked
    for (const char* id : {"format.alignCenter", "format.alignRight", "format.justify",
                           "format.alignLeft"}) {
        INFO(id);
        CHECK(window.run(id));
        CHECK(window.checked(id));
    }

    // The colors chosen last, and those chosen in their submenus, which frame the color at
    // the cursor
    CHECK(window.run("format.fontColor"));
    CHECK(window.run("format.highlightColor"));
    const QList<gui::ColorMenu*> colorMenus = window.window().findChildren<gui::ColorMenu*>();
    REQUIRE(colorMenus.size() == 2);
    for (gui::ColorMenu* menu : colorMenus) {
        menu->popup(QPoint());
        menu->close();
        emit menu->colorChosen(QColor(Qt::darkRed));
    }
    CHECK(text.shownCharacterFormat().color == QColor(Qt::darkRed));
    CHECK(text.shownCharacterFormat().highlight == QColor(Qt::darkRed));
    window.giveKeys();

    // Copy Formatting and Paste Formatting
    CHECK(window.run("format.copyFormatting"));
    CHECK(window.status() == "Formatting copied: select text and choose Format > Paste Formatting");
    CHECK(window.run("format.pasteFormatting"));

    // The lists, on and off
    for (const char* id : {"format.bullets", "format.bullets", "format.numbering",
                           "format.numbering"}) {
        INFO(id);
        CHECK(window.run(id));
    }
    // Pick List Set: its menu under the cursor
    CHECK(window.run("format.listSets"));
    CHECK(QApplication::activePopupWidget() != nullptr);
    window.closeOthers();

    // The tab guides of the text
    text.setCursorPosition({.paragraph = 0, .offset = 10});
    CHECK(window.run("format.tabGuide.removeAll"));
    CHECK(window.status() ==
          "The text has no tab guides: Format > Align Text > Set or Remove Tab Guide sets one at "
          "the cursor");
    CHECK(window.run("format.tabGuide.toggle"));
    CHECK(window.status().find("Tab guide at") == 0);
    CHECK(window.run("format.tabGuide.toggle"));
    CHECK(window.status().find("removed") != std::string::npos);
    CHECK(window.run("format.tabGuide.toggle"));
    CHECK(window.run("format.tabGuide.moveRight"));
    CHECK_FALSE(window.status().empty());
    CHECK(window.run("format.tabGuide.moveLeft"));
    CHECK_FALSE(window.status().empty());
    CHECK(window.run("format.tabGuide.removeAll"));
    CHECK(window.status() == "All tab guides removed");
    text.moveCursorToDocStart();
    CHECK(window.run("format.tabGuide.toggle"));
    CHECK_FALSE(window.status().empty());

    // The windows of the editor in front; the pages of the Settings dialog
    for (const char* id : {"format.font", "format.paragraph", "format.bulletsNumbering",
                           "format.page"}) {
        INFO(id);
        CHECK(test::closingWindows(window, id).size() == 1);
    }
}

// =============================================================================
// The Edit and Insert menus
// =============================================================================

TEST_CASE("Main window menus: the Edit menu in the chapter in front",
          "[gui][windows][menus][edit]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("Rain fell"), QStringLiteral("Wind blew")});
    editor::BookEditor& text = *window.text();
    text.moveCursorToDocStart();

    // Nothing to paste: the pastes say why
    QGuiApplication::clipboard()->clear();
    CHECK(window.whyNot("edit.pasteTextOnly") == "The clipboard holds nothing to paste here");

    CHECK(window.run("edit.selectWord"));
    CHECK(text.hasSelection());
    CHECK(window.run("edit.copy"));
    CHECK(window.status() == "Copied to clipboard");
    CHECK(window.run("edit.selectParagraph"));
    CHECK(text.hasSelection());
    CHECK(window.run("edit.cut"));
    CHECK(window.status() == "Cut to clipboard");
    CHECK_FALSE(text.plainText().contains(QStringLiteral("Rain fell")));
    CHECK(window.run("edit.undo"));
    CHECK(text.plainText().contains(QStringLiteral("Rain fell")));
    CHECK(window.run("edit.redo"));
    CHECK(window.run("edit.paste"));
    CHECK(window.status() == "Pasted from clipboard");
    for (const char* id : {"edit.pasteSourceFormatting", "edit.pasteMergeFormatting",
                           "edit.pasteTextOnly"}) {
        INFO(id);
        window.write({QStringLiteral("Rain fell")});
        text.moveCursorToDocEnd();
        CHECK(window.run(id));
        CHECK(window.status() == "Pasted from clipboard");
    }
    CHECK(test::closingWindows(window, "edit.pasteSpecial").size() == 1);

    // Find and its neighbours, in the chapter
    CHECK(window.run("edit.find"));
    window.giveKeys();
    for (const char* id : {"edit.findNext", "edit.findPrevious", "edit.findReplace"}) {
        INFO(id);
        CHECK(window.run(id));
        window.giveKeys();
    }

    CHECK(window.run("edit.selectAll"));
    CHECK(window.status() == "All text selected");
    CHECK(window.run("edit.delete"));
    CHECK(text.plainText().trimmed().isEmpty());
}

TEST_CASE("Main window menus: the Insert menu in the chapter in front",
          "[gui][windows][menus][insert]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;
    window.write({QStringLiteral("Rain")});
    editor::BookEditor& text = *window.text();
    text.moveCursorToDocEnd();

    // The characters and the objects at the cursor
    for (const char* id : {"insert.noBreakSpace", "insert.nonBreakingHyphen",
                           "insert.optionalHyphen", "insert.enDash", "insert.emDash",
                           "insert.horizontalLine", "insert.sceneBreak", "insert.pageBreak"}) {
        INFO(id);
        CHECK(window.whyNot(id).empty());
        CHECK(window.run(id));
    }
    CHECK(text.plainText().contains(QChar(0x2013)));
    CHECK(text.plainText().contains(QChar(0x2014)));

    // The list of quick insert, the palette of characters, the window of the characters
    for (const char* id : {"insert.quickInsert", "insert.quickCharacter", "insert.specialChar"}) {
        INFO(id);
        CHECK(window.run(id));
        window.closeOthers();
    }
    // The windows of a link, of a picture (the system's) and of a table
    for (const char* id : {"insert.link", "insert.image", "insert.table"}) {
        INFO(id);
        CHECK(test::closingWindows(window, id).size() == 1);
    }

    // In a table: the objects say why they are greyed out
    text.insertTable(2, 2, false);
    REQUIRE(text.isInTable());
    CHECK(window.whyNot("insert.horizontalLine") ==
          MainWindow::tr("A cell of a table holds only text").toStdString());
    CHECK_FALSE(window.enabled("insert.horizontalLine"));
    CHECK(window.enabled("insert.enDash"));
}

// =============================================================================
// The Book menu
// =============================================================================

TEST_CASE("Main window menus: the Book menu adds the elements of the book",
          "[gui][windows][menus][book]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::OwnFileDialogs ownDialogs;
    // New Relation Map... of the Book menu: the module, registered before the window
    const test::RegisteredMindMaps mindMaps;
    const test::ChapterWindow window;

    // The command of the module of the mind maps, as New Mind Map...
    CHECK(window.enabled("book.newRelationMap") == window.enabled("book.newMindMap"));
    test::closingWindows(window, "book.newRelationMap");
    window.closeOthers();

    // The kinds of the Workshop: their windows, or why the program cannot add them
    for (const char* id : {"book.newCharacter", "book.newLocation", "book.newItem",
                           "book.newMindMap", "book.newTimeline"}) {
        INFO(id);
        if (window.enabled(id)) {
            test::closingWindows(window, id);
            window.closeOthers();
        } else {
            CHECK_FALSE(window.whyNot(id).empty());
        }
    }
    // The texts of the book, a volume more, a book joined as a volume
    for (const char* id : {"book.addElement", "book.newChapter", "book.newVolume",
                           "book.joinVolume"}) {
        INFO(id);
        test::closingWindows(window, id);
        window.closeOthers();
    }
    // Book Properties: the panel of the properties
    CHECK(window.run("book.properties"));
    bool shown = false;
    for (const QDockWidget* dock : window.window().findChildren<QDockWidget*>()) {
        shown = shown || (dock->objectName().contains(QStringLiteral("roperties")) && dock->isVisible());
    }
    CHECK(shown);
}

// =============================================================================
// The changes of the chapter when its tab, or the window, closes
// =============================================================================

TEST_CASE("Main window menus: a chapter with changes asks before its tab closes",
          "[gui][windows][menus][close]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::ChapterWindow window;
    window.write({QStringLiteral("Rain")});
    QTabWidget* tabs = window.tabs();
    REQUIRE(tabs != nullptr);
    const QPointer<gui::EditorPanel> panel = window.window().getCurrentEditor();
    REQUIRE(panel->isModified());
    const auto close = [tabs, &panel]() { emit tabs->tabCloseRequested(tabs->indexOf(panel)); };

    QStringList said;
    CHECK(test::answering(close, MessageDialog::Answer::Cancel, said) == 1);
    CHECK(tabs->indexOf(panel) >= 0);
    CHECK(test::answering(close, MessageDialog::Answer::Alternative, said) == 1);
    CHECK(test::waitUntil([&panel] { return panel.isNull(); }));
}

TEST_CASE("Main window menus: the book window with changes asks before it closes",
          "[gui][windows][menus][close]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::RecentBooks recentBooks;
    const test::OwnFileDialogs ownDialogs;
    const test::ChapterWindow window;

    // File > New... and File > Open File...: their windows
    for (const char* id : {"file.new", "file.open.file"}) {
        INFO(id);
        test::closingWindows(window, id);
        window.closeOthers();
    }

    window.write({QStringLiteral("Rain")});
    QStringList said;
    CHECK(test::answering([&window] { window.window().close(); }, MessageDialog::Answer::Cancel,
                          said) == 1);
    CHECK(window.window().isVisible());
    // Saved, it closes
    CHECK(test::answering([&window] { window.window().close(); }, MessageDialog::Answer::Accept,
                          said) == 1);
    CHECK_FALSE(window.window().isVisible());
    CHECK_FALSE(window.window().getCurrentEditor()->isModified());
}

// =============================================================================
// A new window, the gear of a dialog
// =============================================================================

TEST_CASE("Main window menus: a new window takes the modes of its window, a dialog's gear "
          "opens the Settings dialog",
          "[gui][windows][menus][modes]") {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        SKIP(test::NEEDS_OFFSCREEN);
    }
    const test::RecentBooks recentBooks;
    const test::ChapterWindow window;
    window.window().enableDiagnosticMode();
    window.window().enableDevMode();
    const QPointer<MainWindow> other = window.window().openNewWindow();
    REQUIRE(other != nullptr);
    CHECK(other->isDiagnosticMode());
    CHECK(other->isDevMode());
    other->close();
    CHECK(test::waitUntil([&other] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return other.isNull();
    }));
    window.window().disableDevMode();
    window.window().disableDiagnosticMode();

    // The gear of a dialog over the window: the Settings dialog of the window, at its page
    CHECK(test::closingWindows(window, [&window]() {
              CHECK(gui::dialogs::KalahariDialog::openSettings(
                  &window.window(), QString::fromLatin1(gui::SettingsDialog::GENERAL_PAGE)));
          }).size() == 1);
}
