// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_window.cpp
/// @brief The book window of the tests of the whole program

#include "kalahari_tests/program/book_window.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/window_elements.h"

#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_places.h>
#include <kalahari/gui/command.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/editor_panel.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/gui/writing_stats_model.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDateTime>
#include <QPointer>
#include <QStringList>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <optional>

namespace kalahari::test {

namespace {

using editor::PlaceKind;

/// The kind of the places of Go To that @p place is; none for the places of the start
std::optional<PlaceKind> placeKindOf(Place place) {
    switch (place) {
    case Place::Heading:
        return PlaceKind::Heading;
    case Place::Note:
        return PlaceKind::Note;
    case Place::Image:
        return PlaceKind::Image;
    case Place::Table:
    case Place::Row:
        return PlaceKind::Table;
    case Place::Annotation:
        return PlaceKind::Annotation;
    case Place::Text:
    case Place::Word:
    case Place::List:
    case Place::Typed:
        break;
    }
    return std::nullopt;
}

/// The paragraph of the first list item of the text of @p editor
std::optional<int> firstListItem(const editor::BookEditor& editor) {
    const QTextDocument* document = editor.textDocument();
    REQUIRE(document != nullptr);
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        if (editor::isListItem(block.blockFormat())) {
            return block.blockNumber();
        }
    }
    return std::nullopt;
}

/// The texts of @p item and of the items it is in, from the top of its tree
QStringList wayTo(const QTreeWidgetItem& item) {
    QStringList way{item.text(0)};
    for (const QTreeWidgetItem* in = item.parent(); in != nullptr; in = in->parent()) {
        way.prepend(in->text(0));
    }
    return way;
}

/// The item of @p tree at @p way (wayTo()), if it has one
QTreeWidgetItem* itemAt(QTreeWidget& tree, const QStringList& way) {
    for (QTreeWidgetItemIterator each(&tree); *each != nullptr; ++each) {
        if (wayTo(**each) == way) {
            return *each;
        }
    }
    return nullptr;
}

}  // namespace

QString nameOf(Place place) {
    switch (place) {
    case Place::Text:
        return QStringLiteral("text");
    case Place::Word:
        return QStringLiteral("word");
    case Place::Heading:
        return QStringLiteral("heading");
    case Place::Note:
        return QStringLiteral("note");
    case Place::Image:
        return QStringLiteral("image");
    case Place::Table:
        return QStringLiteral("table");
    case Place::Row:
        return QStringLiteral("row");
    case Place::List:
        return QStringLiteral("list");
    case Place::Annotation:
        return QStringLiteral("annotation");
    case Place::Typed:
        return QStringLiteral("typed");
    }
    return {};
}

BookWindow::BookWindow() : m_window(std::make_unique<gui::MainWindow>()) {
    // The clock of the statistics of writing stands at the moment the window opens: the bar
    // of the day shows the same in each picture of the window
    auto* statistics = m_window->findChild<gui::WritingStatsModel*>();
    REQUIRE(statistics != nullptr);
    statistics->setClock([opened = QDateTime::currentDateTime()]() { return opened; });
    m_window->show();
    m_window->activateWindow();
    REQUIRE(waitUntil([this] { return QApplication::activeWindow() == m_window.get(); }));
    m_book = std::make_unique<SampleBook>(m_window->book());
    REQUIRE(putCursor(Place::Text));
}

BookWindow::~BookWindow() = default;

editor::BookEditor& BookWindow::text() const {
    gui::EditorPanel* panel = m_window->getCurrentEditor();
    REQUIRE(panel != nullptr);
    REQUIRE(panel->getBookEditor() != nullptr);
    return *panel->getBookEditor();
}

bool BookWindow::putCursor(Place place) const {
    // The chapter with every kind of element in front, as the writer goes back to it from
    // the card or the text that the last step put in front
    m_window->openChapter(m_book->richChapter(), SampleBook::richChapterTitle());
    editor::BookEditor& editor = text();
    m_window->activateWindow();
    editor.setFocus(Qt::OtherFocusReason);
    REQUIRE(waitUntil([&editor] { return QApplication::focusWidget() == &editor; }));
    editor.clearSelection();
    editor.setCursorPosition({.paragraph = 0, .offset = 0});
    if (place == Place::Word) {
        editor.selectWord();
        return editor.hasSelection();
    }
    if (place == Place::List) {
        const std::optional<int> item = firstListItem(editor);
        if (item) {
            editor.setCursorPosition({.paragraph = *item, .offset = 0});
        }
        return item.has_value();
    }
    if (place == Place::Typed) {
        // As the writer types: a word, then the word copied
        editor.typeText(QStringLiteral("Salt "));
        editor.setSelection({.start = {.paragraph = 0, .offset = 0},
                             .end = {.paragraph = 0, .offset = 4}});
        editor.copy();
        editor.clearSelection();
        return true;
    }
    const std::optional<PlaceKind> kind = placeKindOf(place);
    if (kind && editor.goToAdjacentPlace(*kind, true).result != editor::GoToResult::Done) {
        return false;
    }
    return place != Place::Row ||
           run("table.selectRow") == gui::CommandExecutionResult::Success;
}

bool BookWindow::enabled(const std::string& id) const {
    const gui::Command* command = m_window->commands().getCommand(id);
    REQUIRE(command != nullptr);
    return command->checkEnabled();
}

gui::CommandExecutionResult BookWindow::run(const std::string& id) const {
    return m_window->commands().executeCommand(id);
}

const QWidget* BookWindow::frontTab() const {
    const auto* tabs = m_window->findChild<QTabWidget*>(QStringLiteral("centralTabs"));
    REQUIRE(tabs != nullptr);
    return tabs->currentWidget();
}

QList<Opener> BookWindow::textMenus() const {
    QList<Opener> openers;
    for (const Place place : PLACES) {
        openers << Opener{.name = QStringLiteral("menu key in the text at the ") + nameOf(place),
                          .key = QStringLiteral("text/") + nameOf(place),
                          .from = QStringLiteral("text/") + nameOf(place),
                          .open = [this, place]() {
                              if (putCursor(place)) {
                                  pressMenuKey(text());
                              }
                          }};
    }
    return openers;
}

QList<Opener> BookWindow::elementOpeners() const {
    auto* navigator = m_window->findChild<gui::NavigatorPanel*>();
    REQUIRE(navigator != nullptr);
    const QPointer<QTreeWidget> tree(navigator->tree());
    tree->expandAll();
    QList<Opener> openers;
    for (QTreeWidgetItemIterator each(tree); *each != nullptr; ++each) {
        const QStringList way = wayTo(**each);
        const QString name = steady(way.join(QStringLiteral(" / ")));
        openers << Opener{.name = QStringLiteral("open \"%1\" in the Navigator").arg(name),
                          .key = QStringLiteral("navigator/") + name,
                          .from = QStringLiteral("navigator"),
                          .open = [tree, way]() {
                              // The tree is made anew when the book changes: the item by its way
                              QTreeWidgetItem* item = tree.isNull() ? nullptr : itemAt(*tree, way);
                              if (item != nullptr) {
                                  tree->setCurrentItem(item);
                                  emit tree->itemActivated(item, 0);
                              }
                          }};
    }
    return openers;
}

}  // namespace kalahari::test
