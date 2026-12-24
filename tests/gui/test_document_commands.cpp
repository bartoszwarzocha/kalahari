// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_document_commands.cpp
/// @brief The commands that work on the document in front are greyed out without one, those of
/// the open book without a book, Save All without a document; a greyed out command says why,
/// also after its keys

#include "kalahari/editor/character_format.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/utils/document_commands.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QStatusBar>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace kalahari::gui {

namespace {

/// The callbacks of the program's commands, each doing nothing: the commands run, so only
/// their enabled state greys them out
CommandCallbacks runningCallbacks() {
    const auto none = []() {};
    CommandCallbacks callbacks;
    for (std::function<void()>* callback :
         {&callbacks.onSaveDocument, &callbacks.onUndo, &callbacks.onFind,
          &callbacks.onFindNext, &callbacks.onFindPrevious, &callbacks.onFindReplace,
          &callbacks.onFormatBold, &callbacks.onFormatItalic, &callbacks.onFormatUnderline,
          &callbacks.onFormatStrikethrough, &callbacks.onClearFormatting,
          &callbacks.onAlignLeft, &callbacks.onAlignCenter,
          &callbacks.onAlignRight, &callbacks.onAlignJustify, &callbacks.onIncreaseIndent,
          &callbacks.onDecreaseIndent, &callbacks.onBullets, &callbacks.onNumbering,
          &callbacks.onBulletsNumbering, &callbacks.onViewModeContinuous,
          &callbacks.onViewModePage, &callbacks.onDarkPaperToggle, &callbacks.onZoomIn,
          &callbacks.onZoomOut, &callbacks.onZoomReset, &callbacks.onZoomPageWidth,
          &callbacks.onZoomWholePage, &callbacks.onFont, &callbacks.onParagraph,
          &callbacks.onSuperscript, &callbacks.onSubscript, &callbacks.onSmallCaps,
          &callbacks.onAllCaps, &callbacks.onFontColor, &callbacks.onHighlightColor,
          &callbacks.onCopyFormatting, &callbacks.onPasteFormatting, &callbacks.onInsertLink,
          &callbacks.onInsertTable, &callbacks.onInsertImage, &callbacks.onListSets}) {
        *callback = none;
    }
    callbacks.onParagraphStyle = [](const QString&) {};
    callbacks.onChangeCase = [](kalahari::editor::CaseChange) {};
    callbacks.onTabGuide = [](TabGuideCommand) {};
    return callbacks;
}

bool isDocumentCommand(const std::string& id) {
    const std::vector<std::string>& ids = utils::documentCommands();
    return std::ranges::find(ids, id) != ids.end();
}

/// The keys of the window need an active window; the offscreen platform has one without a
/// window on screen
bool canActivateWindows() {
    return QGuiApplication::platformName() == QStringLiteral("offscreen");
}

constexpr const char* NEEDS_OFFSCREEN =
    "needs an active window without a window on screen: run with QT_QPA_PLATFORM=offscreen";

/// Keys pressed and released in a widget, as the keyboard does it: the window's shortcuts first
void press(QWidget* widget, const QKeySequence& keys) {
    const QKeyCombination combination = keys[0];
    QKeyEvent pressed(QEvent::KeyPress, combination.key(), combination.keyboardModifiers());
    QApplication::sendEvent(widget, &pressed);
    QKeyEvent released(QEvent::KeyRelease, combination.key(), combination.keyboardModifiers());
    QApplication::sendEvent(widget, &released);
}

}  // namespace

TEST_CASE("Document commands: greyed out without a document in front, with their keys",
          "[gui][commands]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    registerAllCommands(kalahari::test::commands(), runningCallbacks());

    // Every command of the list is one of the program's, and runs
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        const Command* command = registry.getCommand(id);
        REQUIRE(command != nullptr);
        CHECK(command->canExecute());
        REQUIRE(registry.getAction(id) != nullptr);
    }
    // Find, the windows and the formats, the alignments and the tab guides, the styles, the
    // view mode and the zoom, each with its keys
    for (const char* id : {"edit.find", "edit.findNext", "edit.findPrevious", "edit.findReplace",
                           "format.font", "format.paragraph", "insert.link", "insert.table",
                           "insert.image", "format.bold", "format.italic", "format.underline",
                           "format.strikethrough", "format.superscript", "format.subscript",
                           "format.smallCaps", "format.allCaps", "format.case.sentence",
                           "format.case.lower", "format.case.upper", "format.case.capitalize",
                           "format.case.toggle", "format.fontColor", "format.highlightColor",
                           "format.copyFormatting", "format.pasteFormatting",
                           "format.clearFormatting", "format.alignLeft",
                           "format.alignCenter", "format.alignRight", "format.justify",
                           "format.tabGuide.toggle", "format.tabGuide.moveLeft",
                           "format.tabGuide.moveRight", "format.tabGuide.removeAll",
                           "format.increaseIndent", "format.decreaseIndent", "format.bullets",
                           "format.numbering", "format.listSets", "format.bulletsNumbering",
                           "format.style.heading1",
                           "format.style.heading2", "format.style.heading3", "format.style.body",
                           "format.style.quote", "format.style.dialogue", "format.style.code",
                           "view.mode.continuous",
                           "view.mode.page", "view.zoomIn", "view.zoomOut", "view.resetZoom",
                           "view.zoomPageWidth", "view.zoomWholePage"}) {
        INFO(id);
        CHECK(isDocumentCommand(id));
    }
    // Not the commands that work without a document, or on the element with the cursor
    for (const char* id : {"file.save", "edit.undo", "view.darkPaper"}) {
        INFO(id);
        CHECK_FALSE(isDocumentCommand(id));
    }

    // The Dashboard in front: greyed out (a disabled action takes no keys either)
    bool hasDocument = false;
    utils::bindToDocument(registry, [&hasDocument]() { return hasDocument; });
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        CHECK_FALSE(registry.getAction(id)->isEnabled());
    }
    CHECK(registry.getAction(std::string("file.save"))->isEnabled());
    CHECK(registry.getAction(std::string("view.darkPaper"))->isEnabled());

    // A chapter comes to the front: the states shown again
    hasDocument = true;
    utils::updateDocumentCommands(registry);
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        CHECK(registry.getAction(id)->isEnabled());
    }

    // And back to the Dashboard
    hasDocument = false;
    utils::updateDocumentCommands(registry);
    CHECK_FALSE(registry.getAction(std::string("edit.find"))->isEnabled());
    CHECK_FALSE(registry.getAction(std::string("format.bold"))->isEnabled());

    registry.clear();
}

TEST_CASE("Document commands: over a read-only chapter those that change it are greyed out",
          "[gui][commands][readonly]") {
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    registerAllCommands(kalahari::test::commands(), runningCallbacks());
    CHECK(utils::changingDocumentCommands() ==
          std::vector<std::string>{"edit.findReplace", "format.font", "format.paragraph",
                                   "insert.link", "insert.table", "insert.image", "format.bold",
                                   "format.italic",
                                   "format.underline", "format.strikethrough",
                                   "format.superscript", "format.subscript", "format.smallCaps",
                                   "format.allCaps", "format.case.sentence", "format.case.lower",
                                   "format.case.upper", "format.case.capitalize",
                                   "format.case.toggle", "format.fontColor",
                                   "format.highlightColor", "format.pasteFormatting",
                                   "format.clearFormatting", "format.alignLeft",
                                   "format.alignCenter",
                                   "format.alignRight", "format.justify",
                                   "format.tabGuide.toggle", "format.tabGuide.moveLeft",
                                   "format.tabGuide.moveRight", "format.tabGuide.removeAll",
                                   "format.increaseIndent", "format.decreaseIndent",
                                   "format.bullets", "format.numbering", "format.listSets",
                                   "format.bulletsNumbering",
                                   "format.style.heading1", "format.style.heading2",
                                   "format.style.heading3", "format.style.body",
                                   "format.style.quote", "format.style.dialogue",
                                   "format.style.code"});
    const auto changes = [](const std::string& id) {
        const std::vector<std::string>& ids = utils::changingDocumentCommands();
        return std::ranges::find(ids, id) != ids.end();
    };

    // A chapter of a book open read-only in front: they are greyed out, saying why; Find,
    // the view mode and the zoom work
    bool hasDocument = true;
    bool readOnly = true;
    utils::bindToDocument(
        registry, [&hasDocument]() { return hasDocument; }, [&readOnly]() { return readOnly; });
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        QAction* action = registry.getAction(id);
        CHECK(action->isEnabled() == !changes(id));
        if (changes(id)) {
            CHECK(action->toolTip() == QStringLiteral("The book is open read-only"));
            CHECK(action->statusTip() == QStringLiteral("The book is open read-only"));
        }
    }

    // A chapter that can be changed: all of them work, with their usual tooltips
    readOnly = false;
    utils::updateDocumentCommands(registry);
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        CHECK(registry.getAction(id)->isEnabled());
        CHECK(registry.getAction(id)->statusTip().isEmpty());
    }

    // Without a document: all greyed out, as before, and none says the book is read-only
    readOnly = true;
    hasDocument = false;
    utils::updateDocumentCommands(registry);
    for (const std::string& id : utils::documentCommands()) {
        INFO(id);
        CHECK_FALSE(registry.getAction(id)->isEnabled());
        CHECK(registry.getAction(id)->statusTip().isEmpty());
    }

    registry.clear();
}

TEST_CASE("Document commands: the keys of a command greyed out over a read-only chapter say why",
          "[gui][commands][readonly]") {
    if (!canActivateWindows()) {
        SKIP(NEEDS_OFFSCREEN);
    }
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    CommandCallbacks callbacks = runningCallbacks();
    int bold = 0;
    callbacks.onFormatBold = [&bold]() { ++bold; };
    registerAllCommands(kalahari::test::commands(), callbacks);
    bool readOnly = true;
    utils::bindToDocument(registry, []() { return true; }, [&readOnly]() { return readOnly; });

    QMainWindow window;
    QStatusBar statusBar;  // not the window's own, as in test_dock_layout.cpp (QTBUG-137524)
    auto* text = new QLineEdit(&window);
    window.setCentralWidget(text);
    QAction* boldAction = registry.getAction(std::string("format.bold"));
    REQUIRE(boldAction != nullptr);
    REQUIRE(boldAction->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_B));
    window.addAction(boldAction);
    utils::explainGreyedKeys(registry, &window, &statusBar);
    window.show();
    window.activateWindow();
    REQUIRE(kalahari::test::waitUntil([&window] { return QApplication::activeWindow() == &window; }));
    text->setFocus(Qt::OtherFocusReason);

    press(text, QKeySequence(Qt::CTRL | Qt::Key_B));
    CHECK(statusBar.currentMessage() == QStringLiteral("The book is open read-only"));
    CHECK(bold == 0);

    // The chapter can be changed again: Bold takes its keys
    statusBar.clearMessage();
    readOnly = false;
    utils::updateDocumentCommands(registry);
    press(text, QKeySequence(Qt::CTRL | Qt::Key_B));
    CHECK(bold == 1);
    CHECK(statusBar.currentMessage().isEmpty());

    registry.clear();
}

TEST_CASE("Book commands: Close Book and the export of the archive greyed out without a book",
          "[gui][commands]") {
    // Round 3 report 19.2: without a book they could only say that one must be opened first
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    CommandCallbacks callbacks = runningCallbacks();
    const auto none = []() {};
    for (std::function<void()>* callback :
         {&callbacks.onNewDocument, &callbacks.onOpenDocument, &callbacks.onNewProject,
          &callbacks.onImportArchive, &callbacks.onCloseDocument, &callbacks.onExportArchive}) {
        *callback = none;
    }
    registerAllCommands(kalahari::test::commands(), callbacks);
    // Book > Book Dictionary... gets its callback from BookDictionaryCoordinator
    registry.getCommand("book.dictionary")->execute = none;
    CHECK(utils::openBookCommands() ==
          std::vector<std::string>{"file.close", "file.export.archive", "book.dictionary"});

    bool hasBook = false;
    utils::bindToOpenBook(registry, [&hasBook]() { return hasBook; });
    for (const std::string& id : utils::openBookCommands()) {
        INFO(id);
        REQUIRE(registry.getCommand(id)->canExecute());
        CHECK_FALSE(registry.getAction(id)->isEnabled());
        // Its tooltip and the status bar say why (KalahariStyle lets the mouse and the arrow
        // keys rest on grey menu items)
        CHECK(registry.getAction(id)->toolTip() == QStringLiteral("No book is open"));
        CHECK(registry.getAction(id)->statusTip() == QStringLiteral("No book is open"));
    }
    // The commands that work without a book
    for (const char* id : {"file.new", "file.open", "file.new.project", "file.import.archive"}) {
        INFO(id);
        CHECK(registry.getAction(std::string(id))->isEnabled());
    }

    // A book opens, and closes again
    hasBook = true;
    utils::updateOpenBookCommands(registry);
    for (const std::string& id : utils::openBookCommands()) {
        INFO(id);
        CHECK(registry.getAction(id)->isEnabled());
        // Their usual tooltips again, and nothing in the status bar
        CHECK(registry.getAction(id)->toolTip() != QStringLiteral("No book is open"));
        CHECK(registry.getAction(id)->statusTip().isEmpty());
    }
    hasBook = false;
    utils::updateOpenBookCommands(registry);
    CHECK_FALSE(registry.getAction(std::string("file.close"))->isEnabled());
    CHECK_FALSE(registry.getAction(std::string("file.export.archive"))->isEnabled());

    registry.clear();
}

TEST_CASE("Book commands: the keys of a greyed out command say why in the status bar",
          "[gui][commands]") {
    // A greyed out command takes no keys: Ctrl+F4 without a book did nothing, and once it said
    // that a document was closed
    if (!canActivateWindows()) {
        SKIP(NEEDS_OFFSCREEN);
    }
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    CommandCallbacks callbacks = runningCallbacks();
    int closed = 0;
    callbacks.onCloseDocument = [&closed]() { ++closed; };
    registerAllCommands(kalahari::test::commands(), callbacks);
    bool hasBook = false;
    utils::bindToOpenBook(registry, [&hasBook]() { return hasBook; });

    // The window takes the keys of Close Book, as from its menu bar
    QMainWindow window;
    QStatusBar statusBar;  // not the window's own, as in test_dock_layout.cpp (QTBUG-137524)
    auto* text = new QLineEdit(&window);
    window.setCentralWidget(text);
    QAction* close = registry.getAction(std::string("file.close"));
    REQUIRE(close != nullptr);
    REQUIRE(close->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_F4));
    window.addAction(close);
    utils::explainGreyedKeys(registry, &window, &statusBar);
    window.show();
    window.activateWindow();
    REQUIRE(kalahari::test::waitUntil([&window] { return QApplication::activeWindow() == &window; }));
    text->setFocus(Qt::OtherFocusReason);

    // Without a book: the status bar says why, and the command does not run
    press(text, QKeySequence(Qt::CTRL | Qt::Key_F4));
    CHECK(statusBar.currentMessage() == QStringLiteral("No book is open"));
    CHECK(closed == 0);

    // With a book: the command takes its keys again
    statusBar.clearMessage();
    hasBook = true;
    utils::updateOpenBookCommands(registry);
    press(text, QKeySequence(Qt::CTRL | Qt::Key_F4));
    CHECK(closed == 1);
    CHECK(statusBar.currentMessage().isEmpty());

    // Other keys given to the command say it as well, and the old ones nothing
    hasBook = false;
    utils::updateOpenBookCommands(registry);
    close->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_K));
    press(text, QKeySequence(Qt::CTRL | Qt::Key_F4));
    CHECK(statusBar.currentMessage().isEmpty());
    press(text, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_K));
    CHECK(statusBar.currentMessage() == QStringLiteral("No book is open"));
    CHECK(closed == 1);

    registry.clear();
}

TEST_CASE("Save commands: a key given to Save All says why it is greyed out",
          "[gui][commands]") {
    // Save All has no key of its own: one the writer gives it says why, as the keys of Save do
    if (!canActivateWindows()) {
        SKIP(NEEDS_OFFSCREEN);
    }
    CommandRegistry& registry = kalahari::test::commands();
    registry.clear();
    CommandCallbacks callbacks = runningCallbacks();
    int saved = 0;
    callbacks.onSaveAll = [&saved]() { ++saved; };
    registerAllCommands(kalahari::test::commands(), callbacks);
    QString whyNot = QStringLiteral("No document to save");
    const auto none = []() { return QString(); };
    utils::bindSaveCommands(registry, none, none, [&whyNot]() { return whyNot; });

    QMainWindow window;
    QStatusBar statusBar;  // not the window's own, as in test_dock_layout.cpp (QTBUG-137524)
    auto* text = new QLineEdit(&window);
    window.setCentralWidget(text);
    QAction* saveAll = registry.getAction(std::string("file.saveAll"));
    REQUIRE(saveAll != nullptr);
    CHECK(saveAll->shortcut().isEmpty());
    CHECK_FALSE(saveAll->isEnabled());
    CHECK(saveAll->statusTip() == whyNot);
    window.addAction(saveAll);
    utils::explainGreyedKeys(registry, &window, &statusBar);
    const QKeySequence keys(Qt::CTRL | Qt::ALT | Qt::Key_L);
    saveAll->setShortcut(keys);
    window.show();
    window.activateWindow();
    REQUIRE(kalahari::test::waitUntil([&window] { return QApplication::activeWindow() == &window; }));
    text->setFocus(Qt::OtherFocusReason);

    // Nothing to save: the status bar says why, and the command does not run
    press(text, keys);
    CHECK(statusBar.currentMessage() == QStringLiteral("No document to save"));
    CHECK(saved == 0);

    // A document to save: the command takes its key again
    statusBar.clearMessage();
    whyNot.clear();
    utils::updateSaveCommands(registry);
    CHECK(saveAll->isEnabled());
    press(text, keys);
    CHECK(saved == 1);
    CHECK(statusBar.currentMessage().isEmpty());

    registry.clear();
}

}  // namespace kalahari::gui
