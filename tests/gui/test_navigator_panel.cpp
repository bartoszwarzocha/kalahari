// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_navigator_panel.cpp
/// @brief The Navigator's tree of a book project and the places elements are dragged to

#include "kalahari_tests/test_support/built_in_book_types.h"
#include "kalahari_tests/test_support/window_parts.h"
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/gui/panels/detail/navigator_panel_internal.h>
#include <kalahari/gui/panels/navigator_panel.h>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QLineEdit>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>

#include <optional>

namespace kalahari {

using Spot = gui::NavigatorPanel::DropSpot;

namespace {

/// @brief Packages of the resources folder
const core::BookTypeRegistry& registry() {
    static const core::BookTypeRegistry packages = [] {
        core::BookTypeRegistry loaded;
        loaded.load({test::builtInBookTypes()});
        return loaded;
    }();
    return packages;
}

/// @brief Element @p id of kind @p kind ("kalahari.base:chapter"), titled as its id
core::ProjectElement element(const QString& id, const QString& kind, const QString& file = {},
                             const QString& status = {}) {
    core::ProjectElement result;
    result.id = id;
    result.kind = *core::KindReference::parse(kind);
    result.title = id;
    result.file = file;
    result.status = status;
    return result;
}

/// @brief A novel with @p front, @p main and @p back elements
core::BookProject novel(const QList<core::ProjectElement>& front,
                        const QList<core::ProjectElement>& main,
                        const QList<core::ProjectElement>& back = {}) {
    core::ProjectBook book;
    book.title = QStringLiteral("Test Book");
    book.frontElements = front;
    book.mainElements = main;
    book.backElements = back;

    core::BookProject project;
    project.type = core::ProjectType{.id = QStringLiteral("kalahari.novel"),
                                     .version = QStringLiteral("1.0"),
                                     .extra = {}};
    project.books.append(book);
    return project;
}

QTreeWidgetItem* findItem(QTreeWidget* tree, const QString& id) {
    for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
        if ((*it)->data(0, Qt::UserRole).toString() == id) {
            return *it;
        }
    }
    return nullptr;
}

QTreeWidgetItem* findSection(QTreeWidget* tree, const QString& type) {
    for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
        if ((*it)->data(0, Qt::UserRole + 1).toString() == type) {
            return *it;
        }
    }
    return nullptr;
}

QString typeOf(const QTreeWidgetItem* item) {
    return item->data(0, Qt::UserRole + 1).toString();
}

/// @brief Place @p index of @p place of the book, in group @p groupId or in the part itself
std::optional<core::ElementPlace> placeAt(core::BookPlace place, const char* groupId,
                                          qsizetype index) {
    return core::ElementPlace{.place = place,
                              .groupId = QString::fromLatin1(groupId),
                              .index = index};
}

} // namespace

TEST_CASE("Navigator: the elements of a book in its three sections", "[gui][navigator]") {
    core::ProjectElement part = element("Part One", "kalahari.base:part");
    part.elements.append(
        element("Chapter 1", "kalahari.base:chapter", "book/chapter_001.kchapter", "draft"));
    const core::BookProject project = novel(
        {element("Motto", "kalahari.base:motto", "book/motto_001.kchapter", "final"),
         element("Contents", "kalahari.base:toc", "book/toc.json")},
        {element("Prologue", "kalahari.base:chapter", "book/chapter_002.kchapter", "revision"),
         part},
        {element("Afterword", "kalahari.base:afterword", "book/afterword_001.kchapter")});

    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(project, registry());

    // The project, named by the title of its book, with the book and the Workshop; the book
    // has its sections
    REQUIRE(tree->topLevelItemCount() == 1);
    const QTreeWidgetItem* root = tree->topLevelItem(0);
    CHECK(root->text(0) == QStringLiteral("Test Book"));
    CHECK(typeOf(root) == QStringLiteral("document"));
    REQUIRE(root->childCount() == 2);
    const QTreeWidgetItem* book = root->child(0);
    CHECK(typeOf(book) == QStringLiteral("book"));
    CHECK(book->text(0) == QStringLiteral("Book"));
    CHECK(book->isExpanded());
    CHECK(typeOf(root->child(1)) == QStringLiteral("workshop"));
    CHECK(root->child(1)->text(0) == QStringLiteral("Workshop"));
    REQUIRE(book->childCount() == 3);
    CHECK(typeOf(book->child(0)) == QStringLiteral("section_frontmatter"));
    CHECK(typeOf(book->child(1)) == QStringLiteral("section_body"));
    CHECK(typeOf(book->child(2)) == QStringLiteral("section_backmatter"));

    // A chapter can be in the body itself or in a part; text elements show their status
    // unless it is final, a chapter without one is a draft
    const QTreeWidgetItem* body = book->child(1);
    REQUIRE(body->childCount() == 2);
    CHECK(body->child(0)->text(0) == QStringLiteral("Prologue [Revision]"));
    CHECK(typeOf(body->child(0)) == QStringLiteral("text_element"));
    CHECK(body->child(1)->text(0) == QStringLiteral("Part One"));
    CHECK(typeOf(body->child(1)) == QStringLiteral("group_element"));
    REQUIRE(body->child(1)->childCount() == 1);
    CHECK(body->child(1)->child(0)->text(0) == QStringLiteral("Chapter 1 [Draft]"));
    CHECK(body->child(1)->isExpanded());
    CHECK(findItem(tree, "Afterword")->text(0) == QStringLiteral("Afterword [Draft]"));

    // Elements of the front matter
    CHECK(findItem(tree, "Motto")->text(0) == QStringLiteral("Motto"));
    CHECK(typeOf(findItem(tree, "Contents")) == QStringLiteral("window_element"));

    // Elements are dragged; sections and parts take them. The sections are dragged only to
    // the links of a material.
    CHECK(findItem(tree, "Prologue")->flags().testFlag(Qt::ItemIsDragEnabled));
    CHECK_FALSE(findItem(tree, "Prologue")->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK(findItem(tree, "Part One")->flags().testFlag(Qt::ItemIsDragEnabled));
    CHECK(findItem(tree, "Part One")->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK(body->flags().testFlag(Qt::ItemIsDragEnabled));
    CHECK(body->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK_FALSE(root->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK_FALSE(book->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK_FALSE(book->flags().testFlag(Qt::ItemIsDragEnabled));

    // A chapter with unsaved changes keeps its mark when the tree is loaded again
    panel.setElementModified(QStringLiteral("Chapter 1"), true);
    panel.loadProject(project, registry());
    CHECK(findItem(tree, "Chapter 1")->text(0) == QStringLiteral("*Chapter 1 [Draft]"));
}

TEST_CASE("Navigator: the node of a book shows no note at its right", "[gui][navigator]") {
    // Regression: the role of the id of a book was also that of the note at the right of a row,
    // so the tree showed the id of the book at the right of its node
    core::BookProject project =
        novel({}, {element("Chapter 1", "kalahari.base:chapter", "book/chapter_001.kchapter")});
    project.books.first().id = QStringLiteral("b3c1e2d4-0000-4000-8000-000000000001");

    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(project, registry());

    const QTreeWidgetItem* book = findSection(tree, QStringLiteral("book"));
    REQUIRE(book != nullptr);
    CHECK(book->data(0, gui::navigator::BOOK_ROLE).toString() == project.books.first().id);
    CHECK_FALSE(book->data(0, gui::navigator::NOTE_ROLE).isValid());
}

TEST_CASE("Navigator: the book's dictionary at the top of the Workshop opens its page",
          "[gui][navigator][dictionary]") {
    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(novel({}, {element("Prologue", "kalahari.base:chapter")}), registry());

    QTreeWidgetItem* dictionary = findItem(tree, "workshop:dictionary");
    REQUIRE(dictionary != nullptr);
    CHECK(dictionary->text(0) == QStringLiteral("Book Dictionary"));
    CHECK(typeOf(dictionary) == QStringLiteral("book_dictionary"));
    CHECK(typeOf(dictionary->parent()) == QStringLiteral("workshop"));
    // After the Book Plan, the first of the Workshop
    CHECK(dictionary->parent()->indexOfChild(dictionary) == 1);
    CHECK_FALSE(dictionary->flags().testFlag(Qt::ItemIsDragEnabled));
    CHECK_FALSE(dictionary->flags().testFlag(Qt::ItemIsDropEnabled));

    // A click shows the page; Enter (or a double click) gives it the keys too
    QList<bool> opened;
    QObject::connect(&panel, &gui::NavigatorPanel::requestOpenBookDictionary,
                     [&opened](bool keys) { opened.append(keys); });
    QStringList selected;
    QObject::connect(&panel, &gui::NavigatorPanel::elementSelected,
                     [&selected](const QString& id) { selected.append(id); });
    emit tree->itemClicked(dictionary, 0);
    emit tree->itemActivated(dictionary, 0);
    CHECK(opened == QList<bool>{false, true});
    CHECK(selected.isEmpty());
}

TEST_CASE("Navigator: the Book Plan, the first node of the Workshop, opens on its tab",
          "[gui][navigator][plotboard]") {
    // Test of 22.11: where to open the plot board from; the Book Plan is its board, its outline
    // and its chronology
    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(novel({}, {element("Prologue", "kalahari.base:chapter")}), registry());

    QTreeWidgetItem* board = findItem(tree, "workshop:plan");
    REQUIRE(board != nullptr);
    CHECK(board->text(0) == QStringLiteral("Book Plan"));
    CHECK(typeOf(board) == QStringLiteral("book_plan"));
    CHECK(typeOf(board->parent()) == QStringLiteral("workshop"));
    CHECK(board->parent()->indexOfChild(board) == 0);
    // The icon of Book > Book Plan (the tests register no icons)
    CHECK(board->data(0, Qt::UserRole + 2).toString() == QStringLiteral("view.plotBoard"));
    CHECK_FALSE(board->flags().testFlag(Qt::ItemIsDragEnabled));
    CHECK_FALSE(board->flags().testFlag(Qt::ItemIsDropEnabled));

    // A click shows the plan; Enter (or a double click) gives it the keys too
    QList<bool> opened;
    QObject::connect(&panel, &gui::NavigatorPanel::requestOpenBookPlan,
                     [&opened](bool keys) { opened.append(keys); });
    QList<bool> dictionary;
    QObject::connect(&panel, &gui::NavigatorPanel::requestOpenBookDictionary,
                     [&dictionary](bool keys) { dictionary.append(keys); });
    QStringList selected;
    QObject::connect(&panel, &gui::NavigatorPanel::elementSelected,
                     [&selected](const QString& id) { selected.append(id); });
    emit tree->itemClicked(board, 0);
    emit tree->itemActivated(board, 0);
    CHECK(opened == QList<bool>{false, true});
    CHECK(dictionary.isEmpty());
    CHECK(selected.isEmpty());
}

namespace {

/// @brief Wait for the filter of the Navigator, which filters the tree a moment after the last
/// key
void waitForFilter() {
    QEventLoop loop;
    QTimer::singleShot(400, &loop, &QEventLoop::quit);
    loop.exec();
}

/// @brief The texts of the elements and the files of @p tree that are shown: not hidden, nor
/// is any node above them
QStringList shownNodes(QTreeWidget* tree) {
    static const QStringList named{QStringLiteral("text_element"), QStringLiteral("group_element"),
                                   QStringLiteral("standalone_file")};
    QStringList texts;
    for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
        bool shown = named.contains(typeOf(*it));
        for (const QTreeWidgetItem* node = *it; shown && node != nullptr; node = node->parent()) {
            shown = !node->isHidden();
        }
        if (shown) {
            texts << (*it)->text(0);
        }
    }
    return texts;
}

} // namespace

TEST_CASE("Navigator: the filter shows the nodes with its text, of the type chosen",
          "[gui][navigator]") {
    core::ProjectElement part = element("Part One", "kalahari.base:part");
    part.elements.append(
        element("Chapter 1", "kalahari.base:chapter", "book/chapter_001.kchapter", "final"));
    const core::BookProject project =
        novel({element("Motto", "kalahari.base:motto", "book/motto_001.kchapter", "final")},
              {element("Prologue", "kalahari.base:chapter", "book/chapter_002.kchapter", "final"),
               part});

    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    auto* text = panel.findChild<QLineEdit*>();
    auto* type = panel.findChild<QComboBox*>();
    REQUIRE(tree != nullptr);
    REQUIRE(text != nullptr);
    REQUIRE(type != nullptr);
    panel.loadProject(project, registry());
    panel.addStandaloneFile(QDir::temp().filePath(QStringLiteral("ideas.kmap")));
    panel.addStandaloneFile(QDir::temp().filePath(QStringLiteral("notes.txt")));
    const QStringList all{"Motto",     "Prologue",   "Part One",
                          "Chapter 1", "ideas.kmap", "notes.txt"};
    REQUIRE(shownNodes(tree) == all);

    // The text, in any case: a part with a node that has it is shown and opens
    QTreeWidgetItem* partItem = findItem(tree, QStringLiteral("Part One"));
    REQUIRE(partItem != nullptr);
    partItem->setExpanded(false);
    text->setText(QStringLiteral("CHAP"));
    waitForFilter();
    CHECK(shownNodes(tree) == QStringList{"Part One", "Chapter 1"});
    CHECK(partItem->isExpanded());

    // The button clears the text: all the nodes are shown again
    QToolButton* clear = nullptr;
    for (QToolButton* button : panel.findChildren<QToolButton*>()) {
        if (button->toolTip() == QStringLiteral("Clear filter")) {
            clear = button;
        }
    }
    REQUIRE(clear != nullptr);
    clear->click();
    waitForFilter();
    CHECK(text->text().isEmpty());
    CHECK(shownNodes(tree) == all);

    // The types: the texts; the mind maps, the timelines (none) and the files outside the book;
    // with a text, the texts that have it
    type->setCurrentIndex(type->findText(QStringLiteral("Text")));
    CHECK(shownNodes(tree) == QStringList{"Motto", "Prologue", "Part One", "Chapter 1"});
    type->setCurrentIndex(type->findText(QStringLiteral("Mind Maps")));
    CHECK(shownNodes(tree) == QStringList{"ideas.kmap"});
    type->setCurrentIndex(type->findText(QStringLiteral("Timelines")));
    CHECK(shownNodes(tree).isEmpty());
    type->setCurrentIndex(type->findText(QStringLiteral("Other")));
    CHECK(shownNodes(tree) == QStringList{"ideas.kmap", "notes.txt"});
    type->setCurrentIndex(type->findText(QStringLiteral("Text")));
    text->setText(QStringLiteral("o"));
    waitForFilter();
    CHECK(shownNodes(tree) == QStringList{"Motto", "Prologue"});

    // Both filters empty: all the nodes
    type->setCurrentIndex(type->findText(QStringLiteral("All")));
    text->clear();
    waitForFilter();
    CHECK(shownNodes(tree) == all);
}

TEST_CASE("Navigator: the header says whether a book is open", "[gui][navigator]") {
    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    CHECK(tree->headerItem()->text(0) == QStringLiteral("No book is open"));

    panel.loadProject(novel({}, {element("Chapter 1", "kalahari.base:chapter",
                                         "book/chapter_001.kchapter")}),
                      registry());
    CHECK(tree->headerItem()->text(0) == QStringLiteral("Book Structure"));

    panel.clearDocument();
    CHECK(tree->headerItem()->text(0) == QStringLiteral("No book is open"));
}

TEST_CASE("Navigator: the sections have the names the book gives them", "[gui][navigator]") {
    core::BookProject project = novel({}, {element("Chapter 1", "kalahari.base:chapter")},
                                      {element("Afterword", "kalahari.base:afterword")});
    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    const auto names = [tree]() {
        const QTreeWidgetItem* book = findSection(tree, QStringLiteral("book"));
        REQUIRE(book != nullptr);
        QStringList list;
        for (int i = 0; i < book->childCount(); ++i) {
            list << book->child(i)->text(0);
        }
        return list.join(QStringLiteral(", ")).toStdString();
    };
    core::ProjectBook& book = project.books[0];

    // The first set, in the language of the book
    panel.loadProject(project, registry());
    CHECK(names() == "Front Section, Main Section, Back Section");
    book.language = QStringLiteral("pl");
    panel.loadProject(project, registry());
    CHECK(names() == "Sekcja początkowa, Sekcja główna, Sekcja końcowa");

    // Another set, and the writer's own names
    book.setSections({.shown = true, .set = QStringLiteral("matter"), .names = {}});
    panel.loadProject(project, registry());
    CHECK(names() == "Strony początkowe, Tekst główny, Strony końcowe");
    const QString custom = QString::fromLatin1(core::ProjectBook::CUSTOM_SECTIONS);
    book.setSections({.shown = true, .set = custom,
                      .names = {QStringLiteral("Wstęp"), QStringLiteral("Opowieść"),
                       QStringLiteral("Dodatki")}});
    panel.loadProject(project, registry());
    CHECK(names() == "Wstęp, Opowieść, Dodatki");

    // A renamed section stays expanded or collapsed
    findSection(tree, QStringLiteral("section_backmatter"))->setExpanded(true);
    findSection(tree, QStringLiteral("section_body"))->setExpanded(false);
    const QStringList expanded = panel.expandedItemIds();
    book.setSections({.shown = true, .set = custom,
                      .names = {QStringLiteral("Wstęp"), QStringLiteral("Historia"),
                       QStringLiteral("Aneksy")}});
    panel.loadProject(project, registry());
    panel.setExpandedItemIds(expanded);
    CHECK(names() == "Wstęp, Historia, Aneksy");
    CHECK(findSection(tree, QStringLiteral("section_backmatter"))->isExpanded());
    CHECK_FALSE(findSection(tree, QStringLiteral("section_body"))->isExpanded());
}

TEST_CASE("Navigator: a book without sections shows its elements one after another",
          "[gui][navigator]") {
    core::ProjectElement part = element("Part One", "kalahari.base:part");
    part.elements.append(element("Chapter 2", "kalahari.base:chapter"));
    core::BookProject project =
        novel({element("Title", "kalahari.base:title_page"),
               element("Dedication", "kalahari.base:dedication")},
              {element("Chapter 1", "kalahari.base:chapter"), part},
              {element("Afterword", "kalahari.base:afterword")});
    project.books[0].partsLayer = false;

    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(project, registry());

    // No items of sections: the elements of the front, main and back section in reading order
    REQUIRE(tree->topLevelItemCount() == 1);
    const QTreeWidgetItem* book = findSection(tree, QStringLiteral("book"));
    REQUIRE(book != nullptr);
    QStringList ids;
    for (int i = 0; i < book->childCount(); ++i) {
        ids << book->child(i)->data(0, Qt::UserRole).toString();
    }
    CHECK(ids.join(QStringLiteral(", ")).toStdString() ==
          "Title, Dedication, Chapter 1, Part One, Afterword");
    CHECK(findSection(tree, QStringLiteral("section_body")) == nullptr);
    CHECK(findItem(tree, "Chapter 2")->parent() == findItem(tree, "Part One"));

    // The book's item takes the drops of its elements. The line between the last element of
    // a section and the first one of the next is in both of them: the element goes to the
    // first one that can have it (the section of the element below which it is dropped, or
    // above which), unless it is there already
    CHECK(book->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK_FALSE(tree->topLevelItem(0)->flags().testFlag(Qt::ItemIsDropEnabled));
    const auto drop = [tree, &project](const char* dragged, const char* target, Spot spot) {
        return gui::NavigatorPanel::dropPlaceOf(project, registry(),
                                                findItem(tree, QString::fromLatin1(dragged)),
                                                findItem(tree, QString::fromLatin1(target)), spot);
    };
    using core::BookPlace;
    CHECK(drop("Part One", "Chapter 1", Spot::Above) == placeAt(BookPlace::Main, "", 0));
    CHECK(drop("Chapter 1", "Title", Spot::Below) == placeAt(BookPlace::Front, "", 1));
    CHECK_FALSE(drop("Title", "Chapter 1", Spot::Above));  // the title page stays first
    CHECK_FALSE(drop("Dedication", "Title", Spot::Above));
    CHECK(drop("Chapter 2", "Dedication", Spot::Below) == placeAt(BookPlace::Front, "", 2));
    CHECK(drop("Chapter 1", "Afterword", Spot::Above) == placeAt(BookPlace::Back, "", 0));
    CHECK_FALSE(drop("Part One", "Afterword", Spot::Above));     // where it is
    CHECK_FALSE(drop("Dedication", "Chapter 1", Spot::Above));  // where it is
    CHECK_FALSE(drop("Chapter 1", "Dedication", Spot::Below));
    CHECK_FALSE(drop("Chapter 1", "Part One", Spot::Above));
    CHECK_FALSE(drop("Afterword", "Chapter 1", Spot::Above));   // neither in the body nor in
    CHECK_FALSE(drop("Afterword", "Chapter 2", Spot::Below));   // the front, nor in a part

    // With sections, the elements are in the items of their sections
    project.books[0].partsLayer = true;
    panel.loadProject(project, registry());
    CHECK(findItem(tree, "Chapter 1")->parent() ==
          findSection(tree, QStringLiteral("section_body")));
    CHECK(findItem(tree, "Title")->parent() ==
          findSection(tree, QStringLiteral("section_frontmatter")));
    CHECK_FALSE(findSection(tree, QStringLiteral("book"))->flags().testFlag(Qt::ItemIsDropEnabled));
    CHECK(drop("Part One", "Chapter 1", Spot::Above) == placeAt(BookPlace::Main, "", 0));
    CHECK_FALSE(drop("Part One", "Dedication", Spot::Below));  // the sections are apart
    CHECK(drop("Chapter 1", "Dedication", Spot::Below) == placeAt(BookPlace::Front, "", 2));
}

TEST_CASE("Navigator: elements show the icons of their kinds", "[gui][navigator]") {
    const core::ProjectElement motto =
        element("Motto", "kalahari.base:motto", "book/motto_001.kchapter");
    const core::ProjectElement chapter =
        element("Chapter 1", "kalahari.base:chapter", "book/chapter_001.kchapter");
    const core::ProjectElement part = element("Part One", "kalahari.base:part");

    CHECK(gui::NavigatorPanel::iconIdOf(registry(), motto) == QStringLiteral("format.style.quote"));
    CHECK(gui::NavigatorPanel::iconIdOf(registry(), chapter) == QStringLiteral("template.chapter"));
    CHECK(gui::NavigatorPanel::iconIdOf(registry(), part) == QStringLiteral("structure.part"));
}

TEST_CASE("Navigator: elements of a package that is not installed stay in the tree",
          "[gui][navigator]") {
    // A package of thrillers that this installation does not have
    core::ProjectElement arc = element("Arc", "acme.thriller:arc");
    arc.elements.append(
        element("Scene", "acme.thriller:scene", "book/scene_001.kchapter", "final"));
    const core::BookProject project =
        novel({}, {arc, element("Board", "acme.thriller:board", "book/board.json")});

    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(project, registry());

    // Their form comes from their files: a chapter file is a text, no file a group
    REQUIRE(findItem(tree, "Arc") != nullptr);
    REQUIRE(findItem(tree, "Scene") != nullptr);
    REQUIRE(findItem(tree, "Board") != nullptr);
    CHECK(typeOf(findItem(tree, "Arc")) == QStringLiteral("group_element"));
    CHECK(findItem(tree, "Scene")->parent() == findItem(tree, "Arc"));
    CHECK(typeOf(findItem(tree, "Scene")) == QStringLiteral("text_element"));
    CHECK(typeOf(findItem(tree, "Board")) == QStringLiteral("window_element"));
    CHECK(findSection(tree, "section_body")->childCount() == 2);

    CHECK(gui::NavigatorPanel::iconIdOf(registry(), arc) == QStringLiteral("structure.part"));
    CHECK(gui::NavigatorPanel::iconIdOf(registry(), arc.elements.first()) ==
          QStringLiteral("template.chapter"));
    CHECK(gui::NavigatorPanel::iconIdOf(registry(), project.books.first().mainElements.last()) ==
          QStringLiteral("common.file"));
}

TEST_CASE("Navigator: an element is dragged to any place its kind can have",
          "[gui][navigator]") {
    core::ProjectElement part = element("Part One", "kalahari.base:part");
    part.elements.append(element("Chapter 2", "kalahari.base:chapter"));
    const core::BookProject project =
        novel({element("Title", "kalahari.base:title_page")},
              {element("Prologue", "kalahari.novel:prologue"),
               element("Chapter 1", "kalahari.base:chapter"), part,
               element("Epilogue", "kalahari.novel:epilogue")},
              {element("Afterword", "kalahari.base:afterword")});
    gui::NavigatorPanel panel(kalahari::test::book());
    auto* tree = panel.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    panel.loadProject(project, registry());
    const auto item = [tree](const char* id) { return findItem(tree, QString::fromLatin1(id)); };
    const auto drop = [&project, &item](const char* dragged, const QTreeWidgetItem* target,
                                        Spot spot) {
        return gui::NavigatorPanel::dropPlaceOf(project, registry(), item(dragged), target, spot);
    };
    using core::BookPlace;
    REQUIRE(item("Part One") != nullptr);
    REQUIRE(item("Part One")->isExpanded());

    // Into the part: below its last chapter, or on the part, where an epilogue goes
    CHECK(drop("Epilogue", item("Chapter 2"), Spot::Below) ==
          placeAt(BookPlace::Main, "Part One", 1));
    CHECK(drop("Epilogue", item("Part One"), Spot::On) ==
          placeAt(BookPlace::Main, "Part One", 1));

    // Below a part that shows its chapters: first in it; below a collapsed one: after it,
    // where the epilogue is already
    CHECK(drop("Epilogue", item("Part One"), Spot::Below) ==
          placeAt(BookPlace::Main, "Part One", 0));
    item("Part One")->setExpanded(false);
    CHECK_FALSE(drop("Epilogue", item("Part One"), Spot::Below));
    item("Part One")->setExpanded(true);

    // Out of the part; on the main section, where a chapter is added: before the epilogue
    CHECK(drop("Chapter 2", item("Chapter 1"), Spot::Above) == placeAt(BookPlace::Main, "", 1));
    CHECK(drop("Chapter 1", findSection(tree, "section_body"), Spot::On) ==
          placeAt(BookPlace::Main, "", 2));

    // A part only in the main section: neither in a part nor in itself
    CHECK(drop("Part One", item("Prologue"), Spot::Below) == placeAt(BookPlace::Main, "", 1));
    CHECK_FALSE(drop("Part One", item("Chapter 2"), Spot::Above));

    // A chapter in the front and the back section too (test report of 19 October, part 3)
    CHECK(drop("Chapter 1", findSection(tree, "section_frontmatter"), Spot::On) ==
          placeAt(BookPlace::Front, "", 1));
    CHECK(drop("Chapter 1", item("Afterword"), Spot::Below) ==
          placeAt(BookPlace::Back, "", 1));

    // Nothing above the title page, which opens the book (test report of 19 October, part 1)
    CHECK_FALSE(drop("Chapter 1", item("Title"), Spot::Above));
    CHECK(drop("Chapter 1", item("Title"), Spot::Below) == placeAt(BookPlace::Front, "", 1));

    // Where the kind cannot be: a part in the front section, an afterword in the body
    CHECK_FALSE(drop("Part One", findSection(tree, "section_frontmatter"), Spot::On));
    CHECK_FALSE(drop("Part One", item("Title"), Spot::Below));
    CHECK_FALSE(drop("Afterword", item("Chapter 1"), Spot::Above));

    // Where it is, on itself, on the book, on the project, in the Workshop; a section is not
    // dragged
    CHECK_FALSE(drop("Chapter 2", item("Part One"), Spot::On));
    CHECK_FALSE(drop("Chapter 1", item("Chapter 1"), Spot::Above));
    CHECK_FALSE(drop("Chapter 1", findSection(tree, "book"), Spot::On));
    CHECK_FALSE(drop("Chapter 1", tree->topLevelItem(0), Spot::On));
    CHECK_FALSE(drop("Chapter 1", findSection(tree, "workshop"), Spot::On));
    CHECK_FALSE(gui::NavigatorPanel::dropPlaceOf(project, registry(),
                                                 findSection(tree, "section_body"),
                                                 item("Chapter 1"), Spot::Above));
}

}  // namespace kalahari
