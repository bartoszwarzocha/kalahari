// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_window.cpp
/// @brief The book window of the tests of the whole program

#include "kalahari_tests/program/book_window.h"

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/window_elements.h"

#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/text_lists.h>
#include <kalahari/editor/text_places.h>
#include <kalahari/gui/command.h>
#include <kalahari/gui/command_registry.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/editor_panel.h>
#include <kalahari/gui/panels/material_list_panel.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/gui/recent_books_menu.h>
#include <kalahari/gui/widgets/info_bar.h>
#include <kalahari/gui/writing_stats_model.h>
#include <kalahari_tests/program/window_openers.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextDocument>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <cstddef>
#include <memory>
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

/// The moment the clock of the statistics of writing stands at in every book window of the
/// tests: the first book window's opening
QDateTime statisticsClock() {
    static const QDateTime opened = QDateTime::currentDateTime();
    return opened;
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

/// The title of @p item of the Navigator as the writer reads it: without the "*" of the
/// changes not saved before it and the status after it ("Chapter One [Draft]")
QString titleOf(const QTreeWidgetItem& item) {
    QString title = item.text(0);
    if (title.startsWith(QLatin1Char('*'))) {
        title.remove(0, 1);
    }
    if (const qsizetype status = title.lastIndexOf(QStringLiteral(" ["));
        status > 0 && title.endsWith(QLatin1Char(']'))) {
        title.truncate(status);
    }
    return title;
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

QString paragraphsOf(const editor::BookEditor& text) {
    QStringList paragraphs;
    for (size_t index = 0; index < text.paragraphCount(); ++index) {
        paragraphs << text.paragraphPlainText(index);
    }
    return paragraphs.join(QStringLiteral(" | "));
}

BookWindow::BookWindow() : m_window(std::make_unique<gui::MainWindow>()) {
    // The clock of the statistics of writing stands, at the same moment in every window: the
    // bar of the day shows the same in each picture of a window and in each window
    auto* statistics = m_window->findChild<gui::WritingStatsModel*>();
    REQUIRE(statistics != nullptr);
    statistics->setClock(statisticsClock);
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

QMap<QString, QString> BookWindow::texts() const {
    QMap<QString, QString> texts;
    for (const SampleBook::Text& each : m_book->texts()) {
        m_window->openChapter(each.id, each.title);
        texts.insert(each.title, text().toKml());
    }
    REQUIRE(putCursor(Place::Text));
    return texts;
}

void BookWindow::openAgain() const {
    auto* recentBooks = m_window->findChild<gui::RecentBooksMenu*>();
    REQUIRE(recentBooks != nullptr);
    const QList<QAction*> items = recentBooks->actions();
    const QFileInfo file(m_book->file());
    const auto item = std::ranges::find_if(items, [&file](const QAction* action) {
        return QFileInfo(action->data().toString()) == file;
    });
    REQUIRE(item != items.cend());
    (*item)->trigger();
    REQUIRE(waitUntil([this] { return m_window->book().isProjectOpen(); }));
    REQUIRE(putCursor(Place::Text));
}

QTreeWidget& BookWindow::navigatorTree() const {
    auto* navigator = m_window->findChild<gui::NavigatorPanel*>();
    REQUIRE(navigator != nullptr);
    QTreeWidget& tree = *navigator->tree();
    tree.expandAll();
    return tree;
}

editor::BookEditor& BookWindow::keysIn(const QString& id, const QString& title) const {
    m_window->openChapter(id, title);
    editor::BookEditor& editor = text();
    m_window->activateWindow();
    editor.setFocus(Qt::OtherFocusReason);
    REQUIRE(waitUntil([&editor] { return QApplication::focusWidget() == &editor; }));
    editor.clearSelection();
    return editor;
}

editor::BookEditor& BookWindow::goOnWriting() const {
    const QString title = SampleBook::plainChapterTitle();
    const auto text = std::ranges::find(m_book->texts(), title, &SampleBook::Text::title);
    REQUIRE(text != m_book->texts().cend());
    editor::BookEditor& editor = keysIn(text->id, title);
    const auto last = static_cast<int>(editor.paragraphCount()) - 1;
    editor.setCursorPosition(
        {.paragraph = last,
         .offset = static_cast<int>(editor.paragraphPlainText(static_cast<size_t>(last)).size())});
    return editor;
}

bool BookWindow::putCursor(Place place) const {
    // The chapter with every kind of element in front, as the writer goes back to it from
    // the card or the text that the last step put in front
    editor::BookEditor& editor = keysIn(m_book->richChapter(), SampleBook::richChapterTitle());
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

std::optional<Place> BookWindow::placeFor(const std::string& id) const {
    for (const Place place : PLACES) {
        if (putCursor(place) && enabled(id)) {
            return place;
        }
    }
    return std::nullopt;
}

gui::CommandExecutionResult BookWindow::run(const std::string& id) const {
    return m_window->commands().executeCommand(id);
}

const QWidget* BookWindow::frontTab() const {
    return centralTabs().currentWidget();
}

QString BookWindow::frontTabTitle() const {
    const QTabWidget& tabs = centralTabs();
    return tabs.tabText(tabs.currentIndex());
}

const QTabWidget& BookWindow::centralTabs() const {
    const auto* tabs = m_window->findChild<QTabWidget*>(QStringLiteral("centralTabs"));
    REQUIRE(tabs != nullptr);
    return *tabs;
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

QStringList BookWindow::notices() const {
    QStringList messages;
    for (const gui::InfoBar* bar : m_window->findChildren<gui::InfoBar*>()) {
        if (bar->isVisible()) {
            messages << bar->message();
        }
    }
    return messages;
}

QTreeWidget& BookWindow::chooseInNavigator(const QString& title) const {
    QTreeWidget& tree = navigatorTree();
    QTreeWidgetItem* item = nullptr;
    for (QTreeWidgetItemIterator each(&tree); *each != nullptr && item == nullptr; ++each) {
        if (titleOf(**each) == title) {
            item = *each;
        }
    }
    INFO("The item " << title.toStdString() << " in the Navigator");
    REQUIRE(item != nullptr);
    focus(tree);
    tree.setCurrentItem(item);
    REQUIRE(waitUntil([&tree] { return QApplication::focusWidget() == &tree; }));
    return tree;
}

QList<Opener> BookWindow::elementOpeners() const {
    const QPointer<QTreeWidget> tree(&navigatorTree());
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

QList<Opener> BookWindow::materialOpeners() const {
    QList<Opener> openers;
    QSet<QString> listed;  // A material in several lists opens once
    for (gui::MaterialListPanel* each : m_window->findChildren<gui::MaterialListPanel*>()) {
        const QPointer<gui::MaterialListPanel> list(each);
        const QAbstractItemModel& rows = *each->view()->model();
        for (int row = 0; row < rows.rowCount(); ++row) {
            const QString id =
                rows.index(row, 0).data(gui::MaterialListPanel::ID_ROLE).toString();
            // The row of a volume names no material
            const core::ProjectElement* material = m_window->book().findElement(id);
            if (material == nullptr || listed.contains(id)) {
                continue;
            }
            listed.insert(id);
            const QString name = steady(material->title);
            openers << Opener{.name = QStringLiteral("open \"%1\" on its card from its list")
                                          .arg(name),
                              .key = QStringLiteral("material/") + name,
                              .from = QStringLiteral("materials"),
                              .open = [list, id]() {
                                  // The writer comes to the list, then Enter on the material
                                  if (!list.isNull() && list->selectMaterial(id)) {
                                      focus(*list->view());
                                      press(*list->view(), Qt::Key_Return);
                                  }
                              }};
        }
    }
    return openers;
}

}  // namespace kalahari::test
