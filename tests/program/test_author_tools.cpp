// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_author_tools.cpp
/// @brief The writer works on the book with its tools: the Navigator, the tabs, the Plot Board,
///        the Annotations panel, the versions of a chapter, mind maps, timelines, the cards of
///        the Workshop and the windows of the program, with the keys the plan of the program,
///        its mock-ups and its design give them
///
/// The sources of the tasks: "plan" – an item done in the detailed plan of the phases with
/// its change; "mock-up" – an accepted mock-up (przeglad/makiety); "design" – Keys Outside the
/// Menus of the design of the window (project_docs/08_gui_design.md); "concept" – the concept
/// of annotations (przeglad/edytor-uwagi-koncepcja.md). Each task starts in a book window of
/// its own with the sample book, its chapter with every kind of element in front.

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/system_keys.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/program/writer_task.h"
#include "kalahari_tests/test_support/dialog_checks.h"

#include <kalahari/core/book_dictionary.h>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/element_tree.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/gui/dialogs/version_history_dialog.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/annotations_panel.h>
#include <kalahari/gui/panels/card_page.h>
#include <kalahari/gui/panels/plot_board_panel.h>
#include <kalahari/gui/panels/properties_panel.h>
#include <kalahari/gui/plot_board.h>
#include <kalahari/gui/plot_outline_model.h>
#include <kalahari/gui/widgets/plot_board_view.h>
#include <kalahari/gui/widgets/relations_box.h>
#include <kalahari/gui/widgets/writing_stats_bar.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_editor.h>
#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_document.h>
#include <kalahari/timeline/timeline_editor.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QLatin1StringView>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QScreen>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTableView>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace {

using kalahari::core::ProjectElement;
using kalahari::editor::AnnotationPlace;
using kalahari::editor::BookEditor;
using kalahari::gui::AnnotationsPanel;
using kalahari::gui::CardPage;
using kalahari::gui::MainWindow;
using kalahari::gui::PlotBoard;
using kalahari::gui::PlotBoardPanel;
using kalahari::gui::PlotOutlineModel;
using kalahari::gui::PropertiesPanel;
using kalahari::gui::RelationsBox;
using kalahari::gui::WritingStatsBar;
using kalahari::gui::dialogs::VersionHistoryDialog;
using kalahari::mindmap::MindMap;
using kalahari::mindmap::MindMapEditor;
using kalahari::test::ADD_KEYS;
using kalahari::test::ADD_NAME;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BySystem;
using kalahari::test::ChangedSetting;
using kalahari::test::BookWindow;
using kalahari::test::DELETE_KEYS;
using kalahari::test::DELETE_NAME;
using kalahari::test::keysPlace;
using kalahari::test::keysWidget;
using kalahari::test::onThisSystem;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::showed;
using kalahari::test::ShownWindow;
using kalahari::test::TaskCheck;
using kalahari::test::titlesOf;
using kalahari::test::WriterTask;
using kalahari::timeline::TimelineEditor;

/// The tools, as a finding names them in place of a window
constexpr QLatin1StringView NAVIGATOR("kalahari::gui::NavigatorPanel");
constexpr QLatin1StringView PLOT_BOARD("kalahari::gui::PlotBoardPanel");
constexpr QLatin1StringView ANNOTATIONS("kalahari::gui::AnnotationsPanel");
constexpr QLatin1StringView HISTORY("kalahari::gui::dialogs::VersionHistoryDialog");
constexpr QLatin1StringView MIND_MAP("kalahari::mindmap::MindMapEditor");
constexpr QLatin1StringView TIMELINE("kalahari::timeline::TimelineEditor");
constexpr QLatin1StringView PROPERTIES("kalahari::gui::PropertiesPanel");
constexpr QLatin1StringView CARD("kalahari::gui::CardPage");

/// The other chapter of the part of the sample book, after the chapter with every kind of
/// element
constexpr QLatin1StringView OTHER_CHAPTER("Chapter Two: The Well");

/// The mind map and the timeline of the Workshop of the sample book
constexpr QLatin1StringView MIND_MAP_TITLE("Threads");
constexpr QLatin1StringView TIMELINE_TITLE("Events");

/// What the writer names a new text, a text renamed, a card edited, a version and its new
/// description
constexpr QLatin1StringView NEW_TITLE("Chapter Four: Dunes");
constexpr QLatin1StringView RENAMED("Chapter Three: Sand");
constexpr QLatin1StringView CARD_TITLE("The Storm Again");
constexpr QLatin1StringView VERSION_NAME("Before the storm");
constexpr QLatin1StringView VERSION_DESCRIPTION("After the storm");

/// The setting of the look of the statistics bar: the whole graph, or one line
constexpr const char* STATS_BAR_MODE = "stats.bar.mode";

/// A large screen: Full HD, 1920 x 1080 pixels at 100 %, the screen of an ordinary desktop
/// computer
constexpr QSize LARGE_SCREEN(1920, 1080);

/// A name no card of the sample book has, which the writer writes and makes a card of
constexpr QLatin1StringView NEW_NAME("Kirran");

/// A kind of the cards the menu of a selection makes, by its id in the base package and its
/// name there
struct CardKind {
    QLatin1StringView id;
    QLatin1StringView name;
};

/// The kinds of the menu Create Card of the text: characters, places and items
constexpr std::array CARD_KINDS = {
    CardKind{.id = QLatin1StringView("character"), .name = QLatin1StringView("Character")},
    CardKind{.id = QLatin1StringView("location"), .name = QLatin1StringView("Location")},
    CardKind{.id = QLatin1StringView("item"), .name = QLatin1StringView("Item")},
};

/// What the writer types on the nodes of a mind map: under its main topic, and under that
/// node
constexpr QLatin1StringView FIRST_NODE("Compass");
constexpr QLatin1StringView NEXT_NODE("Map");
constexpr QLatin1StringView BRANCH_NODE("North");
constexpr QLatin1StringView OTHER_BRANCH_NODE("South");

/// What the writer calls the new events of a timeline: the first, and the one after it
constexpr QLatin1StringView EVENT_TITLE("The storm comes");
constexpr QLatin1StringView LATER_EVENT("The wind falls");
/// The time that the writer gives an event, as the window Event shows its example
constexpr QLatin1StringView EVENT_TIME("14 April 1931");

/// The keys that come on the Plot Board from its last card, the plain chapter, two cards back
/// to the chapter with every kind of element, past the other chapter of its part
constexpr QLatin1StringView TO_RICH_CARD("{End}{Left}{Left}");

/// The command of Window > Move Tab to New Window
constexpr const char* MOVE_TAB_COMMAND = "window.moveTabToNewWindow";

/// The command of Window > Return Tab to Book Window
constexpr const char* RETURN_TAB_COMMAND = "window.returnTab";

/// The source of the keys of macOS of a task: the design of the window
constexpr QLatin1StringView MACOS_KEYS("; design: Keyboard Shortcuts (macOS)");

/// The keys that come on the Plot Board from its last card to the card before it, the other
/// chapter of the part, whose text has two scenes
constexpr QLatin1StringView TO_OTHER_CARD("{End}{Left}");

/// Cards of the board by their place (cardsOf()): the first, the second and the last
constexpr qsizetype FIRST_CARD = 0;
constexpr qsizetype SECOND_CARD = 1;
constexpr qsizetype LAST_CARD = -1;

/// The comment of the chapter with every kind of element (export_samples.h, richKml())
constexpr QLatin1StringView COMMENT_ID("a1");

/// What the writer sees after a task: the book window, and the windows the last keys showed
using Outcome = std::function<void(const BookWindow& book, const QList<ShownWindow>& shown)>;

// ============================================================================
// What the tools show
// ============================================================================

/// The elements of the book of @p book in the order the writer reads them, each part before
/// its texts
QList<const ProjectElement*> readingOrderOf(const BookWindow& book) {
    return book.window().book().project()->readingOrder();
}

/// Where element @p id is in the order of the book of @p book; -1 when it is not there
qsizetype placeOf(const BookWindow& book, const QString& id) {
    const QList<const ProjectElement*> order = readingOrderOf(book);
    const auto found = std::ranges::find_if(
        order, [&id](const ProjectElement* element) { return element->id == id; });
    return found == order.cend() ? -1 : found - order.cbegin();
}

/// The titles of the elements of the book of @p book in the order the writer reads them, for
/// a finding
QString titlesInOrder(const BookWindow& book) {
    QStringList titles;
    for (const ProjectElement* element : readingOrderOf(book)) {
        titles << element->title;
    }
    return titles.join(QStringLiteral(" | "));
}

/// The title of element @p id of the book of @p book; empty without one
QString titleOf(const BookWindow& book, const QString& id) {
    const ProjectElement* element = book.window().book().findElement(id);
    return element == nullptr ? QString() : element->title;
}

/// The id of the text titled @p title of the sample book
QString idOf(const BookWindow& book, const QString& title) {
    const QList<SampleBook::Text>& texts = book.book().texts();
    const auto text = std::ranges::find_if(
        texts, [&title](const SampleBook::Text& each) { return each.title == title; });
    REQUIRE(text != texts.cend());
    return text->id;
}

/// The tool @p Tool shown in the window of @p book: the one on the tab in front, or a panel
template <typename Tool>
Tool* shownTool(const BookWindow& book) {
    return kalahari::test::shownChild<Tool>(book.window());
}

/// Whether the keys are in @p widget or in a widget inside it
bool keysIn(const QWidget* widget) {
    const QWidget* keys = keysWidget();
    return widget != nullptr && keys != nullptr && (keys == widget || widget->isAncestorOf(keys));
}

/// The title of the tab in front of the window of @p book, without the mark of a text not
/// saved
QString frontTitle(const BookWindow& book) {
    QString title = book.frontTabTitle();
    return title.remove(QLatin1Char('*')).trimmed();
}

/// Whether one of @p shown is a menu
bool menuShown(const QList<ShownWindow>& shown) {
    return std::ranges::any_of(shown, [](const ShownWindow& window) {
        return window.className == QStringLiteral("QMenu");
    });
}

/// The keys in the Properties panel of the window of @p book, as Alt+Enter gives them there
void keysInProperties(TaskCheck& check, const BookWindow& book, QLatin1StringView window) {
    check.expect(keysIn(shownTool<PropertiesPanel>(book)), window,
                 QStringLiteral("the keys in the Properties panel"), keysPlace());
}

// ============================================================================
// The Navigator and the tabs
// ============================================================================

/// @p keys on the plain chapter in the Navigator, the title of a new text typed in the window
/// they show: the text in the book
void addInNavigator(TaskCheck& check, const QString& keys) {
    const BookWindow book;
    book.chooseInNavigator(SampleBook::plainChapterTitle());
    const QList<ShownWindow> shown = check.write(keys, ProgramTour::typing(QString(NEW_TITLE)));
    const QList<const ProjectElement*> order = readingOrderOf(book);
    const bool added = std::ranges::any_of(
        order, [](const ProjectElement* element) { return element->title == NEW_TITLE; });
    check.expect(added, NAVIGATOR, QStringLiteral("the new text"),
                 titlesOf(shown) + QStringLiteral("; ") + titlesInOrder(book));
}

/// F2 on the plain chapter in the Navigator, a new name typed in its window: the chapter has it
void renameInNavigator(TaskCheck& check) {
    const BookWindow book;
    const QString id = idOf(book, SampleBook::plainChapterTitle());
    book.chooseInNavigator(SampleBook::plainChapterTitle());
    check.write(QStringLiteral("{F2}"), ProgramTour::typing(QStringLiteral("{Ctrl+A}") + RENAMED));
    check.compare(NAVIGATOR, QStringLiteral("the title of the chapter"), QString(RENAMED),
                  titleOf(book, id));
}

/// Alt+Shift+H (macOS: Option+Shift+Cmd+H) on the plain chapter in the Navigator: the Version
/// History window
void historyFromNavigator(TaskCheck& check) {
    const BookWindow book;
    book.chooseInNavigator(SampleBook::plainChapterTitle());
    const QList<ShownWindow> shown = check.write(QString(kalahari::test::VERSION_HISTORY_KEYS));
    check.expect(showed(shown, QStringLiteral("Version History")), NAVIGATOR,
                 QStringLiteral("the window of the versions"), titlesOf(shown));
}

/// Alt+Enter on the plain chapter in the Navigator: the keys in the Properties panel
void propertiesFromNavigator(TaskCheck& check) {
    const BookWindow book;
    book.chooseInNavigator(SampleBook::plainChapterTitle());
    check.write(QStringLiteral("{Alt+Return}"));
    keysInProperties(check, book, NAVIGATOR);
}

/// Ctrl+Shift+Tab: another tab of the texts in front
void previousTab(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    const QWidget* before = book.frontTab();
    check.write(QStringLiteral("{Ctrl+Shift+Tab}"));
    check.expect(book.frontTab() != before, BOOK_WINDOW, QStringLiteral("the tab in front"),
                 book.frontTabTitle());
}

// ============================================================================
// The Plot Board
// ============================================================================

/// The Plot Board opened (Ctrl+Shift+T), then @p keys on its board; @p outcome looks at what
/// came of them
void onBoard(TaskCheck& check, const QString& keys, const Outcome& outcome) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+Shift+T}"));
    outcome(book, check.write(keys));
}

/// The card chosen on the Plot Board of the window of @p book; empty without the board
QString currentCard(const BookWindow& book) {
    const PlotBoardPanel* board = shownTool<PlotBoardPanel>(book);
    return board == nullptr ? QString() : board->board()->currentCard();
}

/// The cards of the board of the book of @p book, as the Plot Board shows them: the texts of
/// its main section in its order, those of a part in the place of the part (the parts of the
/// sample book hold texts only); the texts before and after it are not cards
QStringList cardsOf(const BookWindow& book) {
    QStringList cards;
    const QList<ProjectElement>& main =
        book.window().book().project()->elementsIn(kalahari::core::BookPlace::Main);
    for (const ProjectElement& element : main) {
        if (element.elements.isEmpty()) {
            cards << element.id;
        }
        for (const ProjectElement& text : element.elements) {
            cards << text.id;
        }
    }
    return cards;
}

/// Ctrl+Shift+T: the Plot Board in front, the keys on its board
void boardOpens(TaskCheck& check) {
    onBoard(check, QString(), [&check](const BookWindow& book, const QList<ShownWindow>&) {
        const PlotBoardPanel* board = shownTool<PlotBoardPanel>(book);
        check.expect(board != nullptr && keysIn(board->board()), PLOT_BOARD,
                     QStringLiteral("the keys on the board"), keysPlace());
    });
}

/// Ctrl+Shift+L: the Plot Board in front with its outline
void outlineOpens(TaskCheck& check) {
    const BookWindow book;
    check.write(QStringLiteral("{Ctrl+Shift+L}"));
    const PlotBoardPanel* board = shownTool<PlotBoardPanel>(book);
    check.compare(PLOT_BOARD, QStringLiteral("the view of the board"),
                  QString::fromLatin1(kalahari::gui::PlotBoard::VIEW_OUTLINE),
                  board == nullptr ? QStringLiteral("not shown") : board->view());
}

/// @p keys on the board choose card @p place of the board (cardsOf()), from its first; from
/// its last when below 0
void cardChosen(TaskCheck& check, const QString& keys, qsizetype place) {
    onBoard(check, keys, [&check, place](const BookWindow& book, const QList<ShownWindow>&) {
        const QStringList cards = cardsOf(book);
        const QString& card = cards.at(place < 0 ? cards.size() + place : place);
        check.compare(PLOT_BOARD, QStringLiteral("the card chosen"), titleOf(book, card),
                      titleOf(book, currentCard(book)));
    });
}

/// @p keys on the board put the chapter with every kind of element right after the text
/// titled @p before
void cardMovedAfter(TaskCheck& check, const QString& keys, const QString& before) {
    onBoard(check, keys, [&check, &before](const BookWindow& book, const QList<ShownWindow>&) {
        const qsizetype other = placeOf(book, idOf(book, before));
        check.expect(other >= 0 && placeOf(book, book.book().richChapter()) == other + 1,
                     PLOT_BOARD, QStringLiteral("the order of the book"), titlesInOrder(book));
    });
}

/// Ctrl+Right on the card of the chapter with every kind of element, then Ctrl+Z: the order
/// of the book as it was
void moveUndone(TaskCheck& check) {
    const BookWindow book;
    const QString before = titlesInOrder(book);
    check.write(QStringLiteral("{Ctrl+Shift+T}") + TO_RICH_CARD +
                QStringLiteral("{Ctrl+Right}{Ctrl+Z}"));
    check.compare(PLOT_BOARD, QStringLiteral("the order of the book"), before,
                  titlesInOrder(book));
}

/// End and Enter: the text of the last card in front, the keys in it
void cardOpened(TaskCheck& check) {
    onBoard(check, QStringLiteral("{End}{Return}"),
            [&check](const BookWindow& book, const QList<ShownWindow>&) {
                check.compare(PLOT_BOARD, QStringLiteral("the tab in front"),
                              SampleBook::plainChapterTitle(), frontTitle(book));
                check.expect(qobject_cast<const BookEditor*>(keysWidget()) != nullptr,
                             PLOT_BOARD, QStringLiteral("the keys in the text"), keysPlace());
            });
}

/// ADD_KEYS on the card of the chapter with every kind of element: a new text right after it
void cardAdded(TaskCheck& check) {
    onBoard(check, QString(TO_RICH_CARD) + ADD_KEYS,
            [&check](const BookWindow& book, const QList<ShownWindow>& shown) {
                const QList<const ProjectElement*> order = readingOrderOf(book);
                const qsizetype next = placeOf(book, book.book().richChapter()) + 1;
                const bool added = next > 0 && next < order.size() &&
                                   order.at(next)->title != OTHER_CHAPTER;
                check.expect(added, PLOT_BOARD, QStringLiteral("the new text after the card"),
                             titlesOf(shown) + QStringLiteral("; ") + titlesInOrder(book));
            });
}

/// End and DELETE_KEYS: the window Delete from Book
void cardDeleted(TaskCheck& check) {
    onBoard(check, QStringLiteral("{End}") + DELETE_KEYS,
            [&check](const BookWindow& /*book*/, const QList<ShownWindow>& shown) {
                check.expect(showed(shown, QStringLiteral("Delete from Book")), PLOT_BOARD,
                             QStringLiteral("the window of deleting"), titlesOf(shown));
            });
}

/// F2 on the card of the chapter with every kind of element, a new title and @p ending: the
/// chapter titled @p title
void cardEdited(TaskCheck& check, const QString& ending, const QString& title) {
    onBoard(check, TO_RICH_CARD + QStringLiteral("{F2}{Ctrl+A}") + CARD_TITLE + ending,
            [&check, &title](const BookWindow& book, const QList<ShownWindow>&) {
                check.compare(PLOT_BOARD, QStringLiteral("the title of the card"), title,
                              titleOf(book, book.book().richChapter()));
            });
}

/// Home and Alt+Enter: the keys in the Properties panel
void cardProperties(TaskCheck& check) {
    onBoard(check, QStringLiteral("{Home}{Alt+Return}"),
            [&check](const BookWindow& book, const QList<ShownWindow>&) {
                keysInProperties(check, book, PLOT_BOARD);
            });
}

/// Home and Shift+F10: the menu of the card
void cardMenu(TaskCheck& check) {
    onBoard(check, QStringLiteral("{Home}{Shift+F10}"),
            [&check](const BookWindow& /*book*/, const QList<ShownWindow>& shown) {
                check.expect(menuShown(shown), PLOT_BOARD, QStringLiteral("the menu of the card"),
                             titlesOf(shown));
            });
}

/// The cards of the two scenes of the other chapter of the part of the sample book, as the
/// board of @p book names them
QStringList scenesOfOther(const BookWindow& book) {
    const QString other = idOf(book, QString(OTHER_CHAPTER));
    return {PlotBoard::sceneId(other, 0), PlotBoard::sceneId(other, 1)};
}

/// The card chosen on the board of @p book, for a finding: its title, or its id for a scene
QString chosenCard(const BookWindow& book) {
    const QString card = currentCard(book);
    const QString title = titleOf(book, card);
    return title.isEmpty() ? card : title;
}

/// How the board shows its cards
struct BoardLayout {
    const char* layout;  ///< PlotBoard::LAYOUT_COLUMNS or LAYOUT_GRID
    bool scenes;         ///< Whether it shows the scenes (in Grid: the drawers open)
};

/// @p keys on the board laid out as @p board from the card of the other chapter of the part: a
/// card of one of its scenes chosen when @p onScene, else none of them
void sceneCardChosen(TaskCheck& check, const BoardLayout& board, const QString& keys,
                     bool onScene) {
    const ChangedSetting<std::string> cards(PlotBoard::LAYOUT_SETTING, board.layout);
    const ChangedSetting<bool> scenes(PlotBoard::SCENES_SETTING, board.scenes);
    onBoard(check, TO_OTHER_CARD + keys,
            [&check, onScene](const BookWindow& book, const QList<ShownWindow>&) {
                const bool scene = scenesOfOther(book).contains(currentCard(book));
                check.expect(scene == onScene, PLOT_BOARD,
                             onScene ? QStringLiteral("a scene of the text chosen")
                                     : QStringLiteral("no scene of the text chosen"),
                             chosenCard(book));
            });
}

/// Down twice and Enter in Columns from the card of the other chapter of the part: its text
/// in front, the cursor in the first paragraph of its second scene, the keys in it
void sceneOpened(TaskCheck& check) {
    const ChangedSetting<std::string> cards(PlotBoard::LAYOUT_SETTING, PlotBoard::LAYOUT_COLUMNS);
    const ChangedSetting<bool> scenes(PlotBoard::SCENES_SETTING, true);
    onBoard(check, TO_OTHER_CARD + QStringLiteral("{Down}{Down}{Return}"),
            [&check](const BookWindow& book, const QList<ShownWindow>&) {
                check.compare(PLOT_BOARD, QStringLiteral("the tab in front"),
                              QString(OTHER_CHAPTER), frontTitle(book));
                const auto* text = qobject_cast<const BookEditor*>(keysWidget());
                const QString paragraph =
                    text == nullptr ? keysPlace()
                                    : text->paragraphPlainText(
                                          static_cast<size_t>(text->cursorPosition().paragraph));
                check.compare(PLOT_BOARD, QStringLiteral("the paragraph of the cursor"),
                              QString(SampleBook::SECOND_SCENE), paragraph);
            });
}

// ============================================================================
// The outline of the Plot Board
// ============================================================================

/// The outline of the Plot Board of @p book; nullptr without it
QTableView* outlineOf(const BookWindow& book) {
    const PlotBoardPanel* board = shownTool<PlotBoardPanel>(book);
    return board == nullptr ? nullptr : board->outline();
}

/// The id of the row of the cell chosen in @p outline: of a text or a part
QString rowChosen(const QTableView& outline) {
    return outline.currentIndex().data(PlotOutlineModel::ID_ROLE).toString();
}

/// The outline opened (Ctrl+Shift+L), then the keys on the cell of the title of the chapter
/// with every kind of element, as the writer comes to it: Up to the first row, Down to the
/// row of the chapter, Home and Right to its title
/// @return Whether the keys came there
bool toRichTitle(TaskCheck& check, const BookWindow& book) {
    check.write(QStringLiteral("{Ctrl+Shift+L}"));
    const QTableView* outline = outlineOf(book);
    if (outline == nullptr || !keysIn(outline)) {
        return false;
    }
    const int rows = outline->model()->rowCount();
    for (int row = 0; row < rows; ++row) {
        check.write(QStringLiteral("{Up}"));
    }
    const QString rich = book.book().richChapter();
    for (int row = 0; row < rows && rowChosen(*outline) != rich; ++row) {
        check.write(QStringLiteral("{Down}"));
    }
    check.write(QStringLiteral("{Home}{Right}"));
    return rowChosen(*outline) == rich &&
           outline->currentIndex().column() == PlotOutlineModel::TITLE_COLUMN;
}

/// The cell of the title of the chapter with every kind of element in the outline
/// (toRichTitle()), then @p keys: the chapter titled @p title, and the cell chosen in column
/// @p column unless it is below 0
void cellAfter(TaskCheck& check, const QString& keys, const QString& title, int column = -1) {
    const BookWindow book;
    const bool there = toRichTitle(check, book);
    check.expect(there, PLOT_BOARD, QStringLiteral("the cell of the title in the outline"),
                 keysPlace());
    if (!there) {
        return;
    }
    check.write(keys);
    check.compare(PLOT_BOARD, QStringLiteral("the title of the chapter"), title,
                  titleOf(book, book.book().richChapter()));
    if (column < 0) {
        return;
    }
    const QTableView* outline = outlineOf(book);
    check.compare(PLOT_BOARD, QStringLiteral("the column of the cell chosen"),
                  QString::number(column),
                  outline == nullptr ? QStringLiteral("no outline")
                                     : QString::number(outline->currentIndex().column()));
}

/// Ctrl+Down on the row of the chapter with every kind of element in the outline: the
/// chapter after the other chapter of its part, as its card moves
void rowMoved(TaskCheck& check) {
    const BookWindow book;
    const bool there = toRichTitle(check, book);
    check.expect(there, PLOT_BOARD, QStringLiteral("the cell of the title in the outline"),
                 keysPlace());
    if (!there) {
        return;
    }
    check.write(QStringLiteral("{Ctrl+Down}"));
    const qsizetype other = placeOf(book, idOf(book, QString(OTHER_CHAPTER)));
    check.expect(other >= 0 && placeOf(book, book.book().richChapter()) == other + 1,
                 PLOT_BOARD, QStringLiteral("the order of the book"), titlesInOrder(book));
}

// ============================================================================
// The Annotations panel
// ============================================================================

/// The comment of the text in front of the window of @p book; none when it is gone
std::optional<AnnotationPlace> commentOf(const BookWindow& book) {
    const std::vector<AnnotationPlace> places = book.text().annotations();
    const auto comment = std::ranges::find_if(places, [](const AnnotationPlace& place) {
        return place.annotation.id == COMMENT_ID;
    });
    return comment == places.cend() ? std::nullopt : std::optional(*comment);
}

/// F9, then @p keys in the Annotations panel
void inAnnotations(TaskCheck& check, const QString& keys) {
    check.write(QStringLiteral("{F9}") + keys);
}

/// F9: the Annotations panel shown, the keys in it
void annotationsOpen(TaskCheck& check) {
    const BookWindow book;
    inAnnotations(check, QString());
    const AnnotationsPanel* panel = shownTool<AnnotationsPanel>(book);
    check.expect(panel != nullptr && panel->hasFocusInside(), ANNOTATIONS,
                 QStringLiteral("the keys in the panel"), keysPlace());
}

/// F9, Home and Space: the comment resolved
void annotationResolved(TaskCheck& check) {
    const BookWindow book;
    inAnnotations(check, QStringLiteral("{Home}{Space}"));
    const std::optional<AnnotationPlace> comment = commentOf(book);
    check.expect(comment && comment->annotation.done, ANNOTATIONS,
                 QStringLiteral("the comment resolved"),
                 comment ? QStringLiteral("not resolved") : QStringLiteral("gone"));
}

/// F9, Home and DELETE_KEYS: the comment gone from the text
void annotationDeleted(TaskCheck& check) {
    const BookWindow book;
    inAnnotations(check, QStringLiteral("{Home}") + DELETE_KEYS);
    check.expect(!commentOf(book), ANNOTATIONS, QStringLiteral("the comment deleted"),
                 QStringLiteral("still in the text"));
}

/// F9 and Esc: the keys back in the text
void annotationsLeft(TaskCheck& check) {
    const BookWindow book;
    inAnnotations(check, QStringLiteral("{Esc}"));
    check.expect(keysWidget() == &book.text(), ANNOTATIONS,
                 QStringLiteral("the keys after Esc"), keysPlace());
}

// ============================================================================
// The versions of a chapter
// ============================================================================

/// The versions of the chapter with every kind of element of @p book, newest first
QList<kalahari::core::ChapterVersion> versionsOf(const BookWindow& book) {
    const std::optional<kalahari::core::ChapterVersions> versions =
        book.window().book().versionsOf(book.book().richChapter());
    return versions ? versions->list() : QList<kalahari::core::ChapterVersion>{};
}

/// A version of the chapter in front saved (SAVE_VERSION_KEYS, named VERSION_NAME), then the
/// Version History (VERSION_HISTORY_KEYS) and @p keys in its list, at its newest version; each
/// window they show takes the keys @p typed
void inHistory(TaskCheck& check, const QString& keys, const QString& typed) {
    check.write(QString(kalahari::test::SAVE_VERSION_KEYS),
                ProgramTour::typing(QString(VERSION_NAME)));
    bool inList = false;
    check.write(QString(kalahari::test::VERSION_HISTORY_KEYS), [&inList, &keys,
                                                                 &typed](QWidget& window) {
        const auto* history = qobject_cast<VersionHistoryDialog*>(&window);
        if (history == nullptr) {
            kalahari::test::write(typed);
            return;
        }
        // The writer comes to the list with Tab, then to its newest version with Home
        kalahari::test::focus(*history->versionList());
        inList = keysIn(history->versionList());
        kalahari::test::write(QStringLiteral("{Home}") + keys);
    });
    check.expect(inList, HISTORY, QStringLiteral("the keys in the list"), keysPlace());
}

/// F2 in the list of the Version History and a new description: the version has it
void versionDescribed(TaskCheck& check) {
    const BookWindow book;
    inHistory(check, QStringLiteral("{F2}"), QStringLiteral("{Ctrl+A}") + VERSION_DESCRIPTION);
    const QList<kalahari::core::ChapterVersion> versions = versionsOf(book);
    check.compare(HISTORY, QStringLiteral("the description of the version"),
                  QString(VERSION_DESCRIPTION),
                  versions.isEmpty() ? QStringLiteral("no version") : versions.constFirst().name);
}

/// DELETE_KEYS in the list of the Version History: the version gone
void versionDeleted(TaskCheck& check) {
    const BookWindow book;
    const qsizetype before = versionsOf(book).size();
    inHistory(check, QString(DELETE_KEYS), QString());
    check.compare(HISTORY, QStringLiteral("the versions"), QString::number(before),
                  QString::number(versionsOf(book).size()));
}

// ============================================================================
// Mind maps, timelines and cards
// ============================================================================

/// The element titled @p title of the Workshop opened from the Navigator by Enter, as the
/// writer opens it, then @p keys; @p outcome looks at what came of them
void inWorkshop(TaskCheck& check, const QString& title, const QString& keys,
                const Outcome& outcome) {
    const BookWindow book;
    book.chooseInNavigator(title);
    check.write(QStringLiteral("{Return}"));
    outcome(book, check.write(keys));
}

/// The texts of the nodes of @p map, for a finding
QString nodesOf(const MindMap& map) {
    QStringList nodes;
    for (const QString& id : map.nodeIds()) {
        nodes << map.node(id)->text;
    }
    return nodes.join(QStringLiteral(" | "));
}

/// @p keys on the mind map of the sample book: its main topic then has @p count nodes, the
/// last of them with the text @p text, when there is one
void nodesAfter(TaskCheck& check, const QString& keys, qsizetype count, const QString& text) {
    inWorkshop(check, QString(MIND_MAP_TITLE), keys,
               [&check, count, &text](const BookWindow& book, const QList<ShownWindow>&) {
                   MindMapEditor* editor = shownTool<MindMapEditor>(book);
                   check.expect(editor != nullptr, MIND_MAP, QStringLiteral("the map in front"),
                                frontTitle(book));
                   if (editor == nullptr) {
                       return;
                   }
                   const MindMap& map = editor->document().map();
                   const QStringList nodes = map.node(map.root())->children;
                   const bool made = nodes.size() == count &&
                                     (text.isEmpty() || map.node(nodes.constLast())->text == text);
                   check.expect(made, MIND_MAP, QStringLiteral("the nodes of the main topic"),
                                nodesOf(map));
               });
}

/// The texts of the nodes under the node of the text @p parent of @p map, in their order
QStringList childrenOf(const MindMap& map, const QString& parent) {
    const QStringList ids = map.nodeIds();
    const auto found = std::ranges::find_if(
        ids, [&map, &parent](const QString& id) { return map.node(id)->text == parent; });
    QStringList texts;
    if (found != ids.cend()) {
        for (const QString& child : map.node(*found)->children) {
            texts << map.node(child)->text;
        }
    }
    return texts;
}

/// A node FIRST_NODE typed under the main topic of the mind map of the sample book, a node
/// BRANCH_NODE under it, then @p keys: the nodes under FIRST_NODE are @p expected, in order
void branchAfter(TaskCheck& check, const QString& keys, const QStringList& expected) {
    const QString typed = QStringLiteral("{Home}{Tab}") + FIRST_NODE +
                          QStringLiteral("{Return}{Tab}") + BRANCH_NODE +
                          QStringLiteral("{Return}") + keys;
    inWorkshop(check, QString(MIND_MAP_TITLE), typed,
               [&check, &expected](const BookWindow& book, const QList<ShownWindow>&) {
                   MindMapEditor* editor = shownTool<MindMapEditor>(book);
                   check.compare(MIND_MAP, QStringLiteral("the nodes of the branch"),
                                 expected.join(QStringLiteral(", ")),
                                 editor == nullptr
                                     ? QStringLiteral("no map")
                                     : childrenOf(editor->document().map(), QString(FIRST_NODE))
                                           .join(QStringLiteral(", ")));
               });
}

/// Enter on the element titled @p title in the Navigator: its tool @p Tool in front, the keys
/// in it
template <typename Tool>
void toolOpens(TaskCheck& check, const QString& title, QLatin1StringView tool) {
    inWorkshop(check, title, QString(),
               [&check, tool](const BookWindow& book, const QList<ShownWindow>&) {
                   check.expect(keysIn(shownTool<Tool>(book)), tool,
                                QStringLiteral("the keys in the tool"), keysPlace());
               });
}

/// The events of the timeline in front of the window of @p book, for a check: how many, and
/// their titles
QString eventsOf(const BookWindow& book) {
    TimelineEditor* editor = shownTool<TimelineEditor>(book);
    if (editor == nullptr) {
        return QStringLiteral("no timeline");
    }
    QStringList titles;
    for (const kalahari::timeline::TimelineEvent& event : editor->document().timeline().events()) {
        titles << event.title;
    }
    return QString::number(titles.size()) + QStringLiteral(": ") +
           titles.join(QStringLiteral(" | "));
}

/// The keys that add an event on the timeline: ADD_KEYS, its title typed in its place, Enter
QString newEvent() {
    return QString(ADD_KEYS) + EVENT_TITLE + QStringLiteral("{Return}");
}

/// ADD_KEYS on the timeline, a title and Enter: an event with the title on it
void eventAdded(TaskCheck& check) {
    inWorkshop(check, QString(TIMELINE_TITLE), newEvent(),
               [&check](const BookWindow& book, const QList<ShownWindow>&) {
                   check.compare(TIMELINE, QStringLiteral("the events"),
                                 QStringLiteral("1: ") + EVENT_TITLE, eventsOf(book));
               });
}

/// A new event, then Enter on it: the window Event
void eventWindow(TaskCheck& check) {
    inWorkshop(check, QString(TIMELINE_TITLE), newEvent(),
               [&check](const BookWindow& /*book*/, const QList<ShownWindow>&) {
                   const QList<ShownWindow> shown = check.write(QStringLiteral("{Return}"));
                   check.expect(showed(shown, QStringLiteral("Event")), TIMELINE,
                                QStringLiteral("the window of the event"), titlesOf(shown));
               });
}

/// The title of the event selected on the timeline in front of the window of @p book, for a
/// check
QString selectedEvent(const BookWindow& book) {
    TimelineEditor* editor = shownTool<TimelineEditor>(book);
    if (editor == nullptr) {
        return QStringLiteral("no timeline");
    }
    const kalahari::timeline::TimelineDocument& document = editor->document();
    for (const kalahari::timeline::TimelineEvent& event : document.timeline().events()) {
        if (event.id == document.selected()) {
            return event.title;
        }
    }
    return QStringLiteral("none");
}

/// Two new events on the timeline, the second after the first (ADD_KEYS), then @p keys: the
/// event titled @p chosen selected
void eventChosen(TaskCheck& check, const QString& keys, const QString& chosen) {
    const QString events = newEvent() + ADD_KEYS + LATER_EVENT +
                           QStringLiteral("{Return}") + keys;
    inWorkshop(check, QString(TIMELINE_TITLE), events,
               [&check, &chosen](const BookWindow& book, const QList<ShownWindow>&) {
                   check.compare(TIMELINE, QStringLiteral("the event selected"), chosen,
                                 selectedEvent(book));
               });
}

/// Where the event titled EVENT_TITLE starts on the timeline in front of the window of
/// @p book; none without the event or its time
std::optional<double> startOfEvent(const BookWindow& book) {
    TimelineEditor* editor = shownTool<TimelineEditor>(book);
    if (editor == nullptr) {
        return std::nullopt;
    }
    for (const kalahari::timeline::TimelineEvent& event : editor->document().timeline().events()) {
        if (event.title == EVENT_TITLE && event.time) {
            return event.time->start();
        }
    }
    return std::nullopt;
}

/// A start on the timeline, for a finding
QString startText(const std::optional<double>& start) {
    return start ? QString::number(*start) : QStringLiteral("no time");
}

/// What the writer does in the window Event: gives the event the time EVENT_TIME
void eventTime(QWidget& window) {
    ProgramTour::typing(QStringLiteral("{Tab}") + EVENT_TIME)(window);
    ProgramTour::accepting()(window);
}

/// A new event on the timeline, its time given in the window Event (Enter), then @p keys: the
/// event earlier on the axis when @p earlier, else later
void eventMoved(TaskCheck& check, const QString& keys, bool earlier) {
    inWorkshop(check, QString(TIMELINE_TITLE), newEvent(),
               [&check, &keys, earlier](const BookWindow& book, const QList<ShownWindow>&) {
                   check.write(QStringLiteral("{Return}"), eventTime);
                   const std::optional<double> before = startOfEvent(book);
                   check.write(keys);
                   const std::optional<double> after = startOfEvent(book);
                   const bool moved = before && after && (earlier ? *after < *before
                                                                  : *after > *before);
                   check.expect(moved, TIMELINE, QStringLiteral("the time of the event"),
                                startText(before) + QStringLiteral(" -> ") + startText(after));
               });
}

/// Enter on @p title in the Navigator: its full card in front, on its tab
void cardOfWorkshop(TaskCheck& check, const QString& title) {
    inWorkshop(check, title, QString(),
               [&check, &title](const BookWindow& book, const QList<ShownWindow>&) {
                   check.compare(NAVIGATOR, QStringLiteral("the tab in front"), title,
                                 frontTitle(book));
               });
}

/// The card of the Workshop of @p book titled @p title; null without one
const ProjectElement* cardTitled(const BookWindow& book, const QString& title) {
    const kalahari::core::BookProject* project = book.window().book().project();
    REQUIRE(project != nullptr);
    const QList<const ProjectElement*> workshop =
        kalahari::core::allElementsIn(project->workshop.elements);
    const auto found = std::ranges::find(workshop, title, &ProjectElement::title);
    return found == workshop.cend() ? nullptr : *found;
}

/// NEW_NAME written at the end of the chapter in front and selected, then the Menu key and
/// Create Card > the kind @p kind: a card of that kind named so at once, the name with its
/// forms in the book's dictionary, and its form in front with the name selected, so that
/// what the writer types next replaces it
void cardOfSelection(TaskCheck& check, const CardKind& kind) {
    const BookWindow book;
    book.goOnWriting();
    const QString name(NEW_NAME);
    const QStringList item{
        kalahari::test::withoutAccessKey(QCoreApplication::translate(
            "kalahari::editor::BookEditor", "C&reate Card")),
        QString(kind.name) + QStringLiteral("...")};
    check.write(QStringLiteral(" ") + name +
                    QStringLiteral("{Shift+Left}").repeated(name.size()) +
                    QStringLiteral("{Menu}"),
                ProgramTour::choosing(item));
    const ProjectElement* card = cardTitled(book, name);
    check.compare(NAVIGATOR, QStringLiteral("the kind of the card ") + name, QString(kind.id),
                  card == nullptr ? QStringLiteral("no card") : card->kind.kindId);
    const kalahari::core::DictionaryName* inDictionary =
        card == nullptr ? nullptr
                        : book.window().book().bookDictionary().findNameOfCard(card->id);
    check.expect(inDictionary != nullptr && inDictionary->allForms().contains(name), NAVIGATOR,
                 QStringLiteral("the name of the card with its forms in the dictionary of the "
                                "book"),
                 inDictionary == nullptr ? QStringLiteral("not there")
                                         : inDictionary->allForms().join(QStringLiteral(", ")));
    const auto* field = qobject_cast<const QLineEdit*>(QApplication::focusWidget());
    check.compare(CARD, QStringLiteral("the name selected in the form of the card"), name,
                  field == nullptr ? QStringLiteral("no field in focus") : field->selectedText());
}

/// The size of the screen of the program, as its system gives it
QSize screenSize() {
    const QScreen* screen = QGuiApplication::primaryScreen();
    REQUIRE(screen != nullptr);
    return screen->size();
}

/// The statistics bar as the writer sees it, folded as @p folded says
QString foldedOrNot(bool folded) {
    return folded ? QStringLiteral("folded") : QStringLiteral("unfolded");
}

/// @brief The statistics bar of @p book, a new book window, the writer's look of it the whole
///        graph: folded as @p folded says, the writer's choice of its look kept
/// @return The bar
WritingStatsBar& statsBarOf(TaskCheck& check, const BookWindow& book, bool folded) {
    WritingStatsBar* bar = kalahari::test::shownChild<WritingStatsBar>(book.window());
    REQUIRE(bar != nullptr);
    check.compare(BOOK_WINDOW, QStringLiteral("the statistics bar"), foldedOrNot(folded),
                  foldedOrNot(bar->isFolded()));
    check.compare(BOOK_WINDOW, QStringLiteral("the writer's choice of the look of the bar"),
                  QStringLiteral("graph"),
                  QString::fromStdString(kalahari::core::SettingsManager::getInstance()
                                             .get<std::string>(STATS_BAR_MODE, "")));
    return *bar;
}

/// A book window on the screen of the tests, smaller than the smallest screen a window has to
/// fit: its statistics bar starts folded, the writer's choice of its look (the whole graph)
/// stays as it was, and the button of the bar unfolds it
void statsBarOnSmallScreen(TaskCheck& check) {
    REQUIRE(screenSize().width() <= kalahari::test::smallScreen().width());
    const ChangedSetting<std::string> graph(std::string(STATS_BAR_MODE), "graph");
    const BookWindow book;
    WritingStatsBar& bar = statsBarOf(check, book, true);
    bar.foldButton()->click();
    check.expect(!bar.isFolded(), BOOK_WINDOW, QStringLiteral("the bar unfolded by its button"),
                 QStringLiteral("folded"));
}

/// A book window on a large screen (LARGE_SCREEN): its statistics bar starts unfolded, as the
/// writer chose its look (the whole graph)
void statsBarOnLargeScreen(TaskCheck& check) {
    REQUIRE(screenSize() == LARGE_SCREEN);
    const ChangedSetting<std::string> graph(std::string(STATS_BAR_MODE), "graph");
    const BookWindow book;
    static_cast<void>(statsBarOf(check, book, false));
}

/// @p keys in a book window with another window of the program open: the other in front
void otherWindow(TaskCheck& check, const QString& keys) {
    const BookWindow book;
    const QPointer<MainWindow> other(book.window().openNewWindow());
    REQUIRE_FALSE(other.isNull());
    kalahari::test::focus(book.window());
    book.goOnWriting();
    check.write(keys);
    const bool switched =
        kalahari::test::waitUntil([&other] { return QApplication::activeWindow() == other; });
    check.expect(switched, BOOK_WINDOW, QStringLiteral("the window in front"),
                 QApplication::activeWindow() == &book.window() ? QStringLiteral("the same")
                                                               : QStringLiteral("another"));
    if (!other.isNull()) {
        other->close();
    }
}

/// The id of the card titled @p title in the Workshop of the book of @p book
QString cardIdOf(const BookWindow& book, const QString& title) {
    const kalahari::core::BookProject& project = *book.window().book().project();
    const QList<const ProjectElement*> elements = kalahari::core::allElementsOf(project);
    const auto card = std::ranges::find_if(
        elements, [&title](const ProjectElement* element) { return element->title == title; });
    REQUIRE(card != elements.cend());
    return (*card)->id;
}

/// How many relations the card of the character of the sample book has in @p book
qsizetype relationsOfCharacter(const BookWindow& book) {
    return kalahari::core::CardRelations(book.window().book())
        .of(cardIdOf(book, QString(SampleBook::CHARACTER)))
        .size();
}

/// The relations of the short card in the Properties panel of the card chosen in the
/// Navigator, as the writer comes to them: Alt+Enter to the panel
/// @return The relations, the keys not in them yet
RelationsBox& relationsInProperties(TaskCheck& check, const BookWindow& book) {
    check.write(QStringLiteral("{Alt+Return}"));
    const PropertiesPanel* panel = shownTool<PropertiesPanel>(book);
    RelationsBox* relations =
        panel == nullptr ? nullptr : kalahari::test::shownChild<RelationsBox>(*panel);
    REQUIRE(relations != nullptr);
    return *relations;
}

/// In the window Relation, the place of the sample book chosen as the writer chooses it: its
/// name typed to filter the cards, Down to it, Enter
void relationWithPlace(QWidget& window) {
    ProgramTour::typing(QString(SampleBook::PLACE) + QStringLiteral("{Down}{Return}"))(window);
}

/// The window Relation in @p shown, as the task @p tool finds it
void relationWindowShown(TaskCheck& check, QLatin1StringView tool,
                         const QList<ShownWindow>& shown) {
    check.expect(showed(shown, QStringLiteral("Relation")), tool,
                 QStringLiteral("the window Relation"), titlesOf(shown));
}

/// Tab into the relations of the short card of the character, which has none, then @p keys:
/// the window Relation
void relationWindow(TaskCheck& check, const QString& keys) {
    const BookWindow book;
    book.chooseInNavigator(QString(SampleBook::CHARACTER));
    kalahari::test::tabInto(relationsInProperties(check, book));
    relationWindowShown(check, PROPERTIES, check.write(keys));
}

/// What comes of the keys on a new relation of the character
struct RelationOutcome {
    qsizetype added;  ///< How many more relations the character has than before the task
    QString chosen;   ///< The element the Navigator chooses, unless empty
    bool window;      ///< Whether the window Relation shows
};

/// A relation of the character with the place added in the window Relation (Tab into the
/// relations of its short card, Space on "+", the place, Enter), then @p keys in their list,
/// from its top: what comes of them is @p expected
void onNewRelation(TaskCheck& check, const QString& keys, const RelationOutcome& expected) {
    const BookWindow book;
    const qsizetype before = relationsOfCharacter(book);
    const QTreeWidget& navigator = book.chooseInNavigator(QString(SampleBook::CHARACTER));
    RelationsBox& relations = relationsInProperties(check, book);
    kalahari::test::tabInto(relations);
    check.write(QStringLiteral("{Space}"), relationWithPlace);
    kalahari::test::focus(*relations.list());
    const QList<ShownWindow> shown = check.write(QStringLiteral("{Home}") + keys);
    if (expected.window) {
        relationWindowShown(check, PROPERTIES, shown);
    }
    check.compare(PROPERTIES, QStringLiteral("the relations of the card"),
                  QString::number(before + expected.added),
                  QString::number(relationsOfCharacter(book)));
    if (!expected.chosen.isEmpty()) {
        const QTreeWidgetItem* item = navigator.currentItem();
        check.compare(NAVIGATOR, QStringLiteral("the element chosen"), expected.chosen,
                      item == nullptr ? QStringLiteral("none") : item->text(0));
    }
}

/// The full card of the character on tabs (CardPage::LAYOUT_TABS), opened from the Navigator
/// (Enter), then Alt+R (macOS: Option+Cmd+R): its tab Relations in front; then Tab into its
/// relations and @p keys, unless they are none, and @p outcome looks at what came of them
void onFullCardRelations(TaskCheck& check, const QString& keys, const Outcome& outcome) {
    const ChangedSetting<std::string> tabs(CardPage::LAYOUT_SETTING, CardPage::LAYOUT_TABS);
    inWorkshop(check, QString(SampleBook::CHARACTER),
               onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Alt+R}"),
                                              .macOS = QStringLiteral("{Ctrl+Alt+R}")}),
               [&check, &keys, &outcome](const BookWindow& book, const QList<ShownWindow>&) {
                   const QWidget* card = book.frontTab();
                   const auto* pages = card == nullptr
                                           ? nullptr
                                           : kalahari::test::shownChild<QTabWidget>(*card);
                   check.compare(CARD, QStringLiteral("the tab in front"),
                                 kalahari::test::withoutAccessKey(QCoreApplication::translate(
                                     "kalahari::gui::CardPage", "&Relations")),
                                 pages == nullptr ? QStringLiteral("no tabs")
                                                  : kalahari::test::withoutAccessKey(
                                                        pages->tabText(pages->currentIndex())));
                   RelationsBox* relations =
                       card == nullptr ? nullptr : kalahari::test::shownChild<RelationsBox>(*card);
                   if (relations == nullptr || keys.isEmpty()) {
                       return;
                   }
                   kalahari::test::tabInto(*relations);
                   outcome(book, check.write(keys));
               });
}

/// Window > Move Tab to New Window, as the writer chooses it from the keyboard: Alt+W, then
/// the item; on macOS, whose menus have no access keys (Qt: qt_set_sequence_auto_mnemonic) and
/// whose menu bar is the system's, beyond the reach of the tests, the command of the item. The
/// text in front in a window of its own; the tour closes the window after
void tabMoved(TaskCheck& check) {
    const BookWindow book;
    const QPointer<BookEditor> text(&book.goOnWriting());
    const QStringList item{kalahari::test::withoutAccessKey(QCoreApplication::translate(
        "kalahari::gui::DocumentWindows", "&Move Tab to New Window"))};
    QString where = QStringLiteral("the book window");
    const ProgramTour::Preparing watch = [&text, &item, &where, &book](QWidget& window) {
        if (qobject_cast<QMenu*>(&window) != nullptr) {
            ProgramTour::choosing(item)(window);
        } else if (!text.isNull() && text->window() == &window && &window != &book.window()) {
            where = QStringLiteral("a window of its own");
        }
    };
    if constexpr (kalahari::test::ON_MACOS) {
        check.tour().run(item.constFirst(), [&book] { book.run(MOVE_TAB_COMMAND); }, watch);
    } else {
        check.write(QStringLiteral("{Alt+W}"), watch);
    }
    check.compare(BOOK_WINDOW, QStringLiteral("the window of the text"),
                  QStringLiteral("a window of its own"), where);
}

/// The text in front moved to a window of its own, then in that window Window > Return Tab
/// to Book Window, as its menu item runs it: the text is in the book window again
void tabReturned(TaskCheck& check) {
    const BookWindow book;
    const QPointer<BookEditor> text(&book.goOnWriting());
    bool moved = false;
    const ProgramTour::Preparing returning = [&text, &moved, &book](QWidget& window) {
        if (!text.isNull() && text->window() == &window && &window != &book.window()) {
            moved = true;
            book.run(RETURN_TAB_COMMAND);
        }
    };
    check.tour().run(QStringLiteral("Move Tab to New Window, then Return Tab to Book Window"),
                     [&book] { book.run(MOVE_TAB_COMMAND); }, returning);
    check.expect(moved, BOOK_WINDOW, QStringLiteral("the window of its own"),
                 QStringLiteral("not shown"));
    check.expect(!text.isNull() && text->window() == &book.window(), BOOK_WINDOW,
                 QStringLiteral("the window of the text"), QStringLiteral("not the book window"));
}

// ============================================================================
// The tasks
// ============================================================================

/// The tasks of the Navigator and of the tabs
QList<WriterTask> navigatorTasks() {
    const QString navigator = QStringLiteral("design: Keys Outside the Menus (Navigator)");
    return {
        {.name = QStringLiteral("Insert on a chapter in the Navigator adds a text named in the "
                                "window Add to Book"),
         .source = navigator,
         .run = [](TaskCheck& check) { addInNavigator(check, QStringLiteral("{Insert}")); },
         .notOnMacOS = QStringLiteral("the keyboards of macOS have no Insert; Cmd+Shift+Return "
                                      "adds the text there, its own task")},
        {.name = QStringLiteral("Ctrl+Shift+Enter on a chapter in the Navigator adds a text too"),
         .source = navigator,
         .run =
             [](TaskCheck& check) {
                 addInNavigator(check, QStringLiteral("{Ctrl+Shift+Return}"));
             }},
        {.name = QStringLiteral("F2 on a chapter in the Navigator renames it"),
         .source = navigator,
         .run = renameInNavigator},
        {.name = QStringLiteral("Alt+Shift+H (macOS: Option+Shift+Cmd+H) on a chapter in the "
                                "Navigator shows its versions"),
         .source = navigator + MACOS_KEYS,
         .run = historyFromNavigator},
        {.name = QStringLiteral("Alt+Enter on a chapter in the Navigator gives the keys to the "
                                "Properties panel"),
         .source = QStringLiteral("mock-up: Plot Board (Alt+Enter, as in the Navigator)"),
         .run = propertiesFromNavigator},
        {.name = QStringLiteral("Ctrl+Shift+Tab puts another tab of the texts in front"),
         .source = QStringLiteral("design: Keys Outside the Menus (Tabs of the texts)"),
         .run = previousTab},
    };
}

/// The tasks of the Plot Board that open it and choose its cards
QList<WriterTask> boardTasks() {
    const QString board = QStringLiteral("plan: PR #137; mock-up: Plot Board; design: Keys "
                                         "Outside the Menus (Plot board)");
    return {
        {.name = QStringLiteral("Ctrl+Shift+T opens the Plot Board, the keys on its board"),
         .source = QStringLiteral("plan: PR #137; mock-up: Plot Board"),
         .run = boardOpens},
        {.name = QStringLiteral("Ctrl+Shift+L opens the outline of the Plot Board"),
         .source = QStringLiteral("plan: PR #137; mock-up: Plot Board"),
         .run = outlineOpens},
        {.name = QStringLiteral("End chooses the last card of the board"),
         .source = board,
         .run =
             [](TaskCheck& check) { cardChosen(check, QStringLiteral("{End}"), LAST_CARD); }},
        {.name = QStringLiteral("Home chooses the first card of the board"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardChosen(check, QStringLiteral("{End}{Home}"), FIRST_CARD);
             }},
        {.name = QStringLiteral("Right chooses the next card of the board"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardChosen(check, QStringLiteral("{Home}{Right}"), SECOND_CARD);
             }},
        {.name = QStringLiteral("Enter on a card opens its text, the keys in it"),
         .source = board,
         .run = cardOpened},
        {.name = QStringLiteral("Down on the card of a text in Columns chooses a scene of the "
                                "text, under its card"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 sceneCardChosen(check, {.layout = PlotBoard::LAYOUT_COLUMNS, .scenes = true},
                                 QStringLiteral("{Down}"), true);
             }},
        {.name = QStringLiteral("Enter on the card of a scene opens its text at the scene"),
         .source = board,
         .run = sceneOpened},
        {.name = QStringLiteral("Space on the card of a text in Grid opens the closed drawer of "
                                "its scenes, Down goes to them"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 sceneCardChosen(check, {.layout = PlotBoard::LAYOUT_GRID, .scenes = false},
                                 QStringLiteral("{Space}{Down}"), true);
             }},
        {.name = QStringLiteral("Space on the card of a text in Grid closes the open drawer of "
                                "its scenes, Down goes past them"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 sceneCardChosen(check, {.layout = PlotBoard::LAYOUT_GRID, .scenes = true},
                                 QStringLiteral("{Space}{Down}"), false);
             }},
        {.name = QStringLiteral("Alt+Enter on a card gives the keys to the Properties panel"),
         .source = board,
         .run = cardProperties},
        {.name = QStringLiteral("Shift+F10 on a card opens its menu"),
         .source = board,
         .run = cardMenu},
    };
}

/// The tasks of the Plot Board that change the book
QList<WriterTask> boardChangeTasks() {
    const QString board = QStringLiteral("plan: PR #137; mock-up: Plot Board; design: Keys "
                                         "Outside the Menus (Plot board)");
    return {
        {.name = QStringLiteral("Ctrl+Right moves a card a place on, and its text in the book"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardMovedAfter(check, TO_RICH_CARD + QStringLiteral("{Ctrl+Right}"),
                                QString(OTHER_CHAPTER));
             }},
        {.name = QStringLiteral("Ctrl+X and Ctrl+V move a card after another"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardMovedAfter(check, TO_RICH_CARD + QStringLiteral("{Ctrl+X}{End}{Ctrl+V}"),
                                SampleBook::plainChapterTitle());
             }},
        {.name = QStringLiteral("Ctrl+Z on the board undoes the move of a card"),
         .source = board,
         .run = moveUndone},
        {.name = QStringLiteral("Ctrl+Y on the board makes the move undone again"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardMovedAfter(check,
                                TO_RICH_CARD + QStringLiteral("{Ctrl+Right}{Ctrl+Z}{Ctrl+Y}"),
                                QString(OTHER_CHAPTER));
             }},
        {.name = QStringLiteral("%1 on a card adds a new text after it").arg(ADD_NAME),
         .source = board + MACOS_KEYS,
         .run = cardAdded},
        {.name =
             QStringLiteral("%1 on a card asks in the window Delete from Book").arg(DELETE_NAME),
         .source = board + MACOS_KEYS,
         .run = cardDeleted},
        {.name = QStringLiteral("F2 on a card edits it, Ctrl+Enter keeps the new title"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardEdited(check, QStringLiteral("{Ctrl+Return}"), QString(CARD_TITLE));
             }},
        {.name = QStringLiteral("Esc in the edit of a card leaves its title as it was"),
         .source = board,
         .run =
             [](TaskCheck& check) {
                 cardEdited(check, QStringLiteral("{Esc}"), SampleBook::richChapterTitle());
             }},
    };
}

/// The tasks of the outline of the Plot Board
QList<WriterTask> outlineTasks() {
    const QString outline = QStringLiteral("plan: PR #137; mock-up: Plot Board (Outline: the "
                                           "cells edited as in a sheet; Keyboard, Outline)");
    const QString edit = QStringLiteral("{F2}{Ctrl+A}") + CARD_TITLE;
    return {
        {.name = QStringLiteral("F2 on a cell of the outline edits it, Enter keeps the change"),
         .source = outline,
         .run =
             [edit](TaskCheck& check) {
                 cellAfter(check, edit + QStringLiteral("{Return}"), QString(CARD_TITLE));
             }},
        {.name = QStringLiteral("Typing on a cell of the outline edits it at once"),
         .source = outline,
         .run =
             [](TaskCheck& check) {
                 cellAfter(check, CARD_TITLE + QStringLiteral("{Return}"), QString(CARD_TITLE));
             }},
        {.name = QStringLiteral("Esc in the edit of a cell leaves the cell as it was"),
         .source = outline,
         .run =
             [edit](TaskCheck& check) {
                 cellAfter(check, edit + QStringLiteral("{Esc}"), SampleBook::richChapterTitle());
             }},
        {.name = QStringLiteral("Tab in the edit of a cell keeps the change and goes to the next "
                                "cell"),
         .source = outline,
         .run =
             [edit](TaskCheck& check) {
                 cellAfter(check, edit + QStringLiteral("{Tab}"), QString(CARD_TITLE),
                           PlotOutlineModel::DESCRIPTION_COLUMN);
             }},
        {.name = QStringLiteral("Ctrl+Z in the outline undoes the change of a cell"),
         .source = outline,
         .run =
             [edit](TaskCheck& check) {
                 cellAfter(check, edit + QStringLiteral("{Return}{Ctrl+Z}"),
                           SampleBook::richChapterTitle());
             }},
        {.name = QStringLiteral("Ctrl+Down on a row of the outline moves it a place on, as its "
                                "card"),
         .source = outline,
         .run = rowMoved},
    };
}

/// The tasks of the Annotations panel and of the versions of a chapter
QList<WriterTask> annotationAndVersionTasks() {
    const QString panel = QStringLiteral("design: Keys Outside the Menus (Annotations panel)");
    const QString history = QStringLiteral("design: Keys Outside the Menus (Version History "
                                           "window)");
    return {
        {.name = QStringLiteral("F9 shows the Annotations panel, the keys in it"),
         .source = QStringLiteral("concept of annotations, point 8; ") + panel,
         .run = annotationsOpen},
        {.name = QStringLiteral("Space in the Annotations panel resolves the comment chosen"),
         .source = QStringLiteral("concept of annotations, point 10; ") + panel,
         .run = annotationResolved},
        {.name = QStringLiteral("%1 in the Annotations panel deletes the annotation chosen")
                     .arg(DELETE_NAME),
         .source = QStringLiteral("concept of annotations, point 11; ") + panel + MACOS_KEYS,
         .run = annotationDeleted},
        {.name = QStringLiteral("Esc in the Annotations panel takes the keys back to the text"),
         .source = panel,
         .run = annotationsLeft},
        {.name = QStringLiteral("F2 in the Version History changes the description of a "
                                "version"),
         .source = history,
         .run = versionDescribed},
        {.name = QStringLiteral("%1 in the Version History deletes a version").arg(DELETE_NAME),
         .source = history + MACOS_KEYS,
         .run = versionDeleted},
    };
}

/// The tasks of mind maps
QList<WriterTask> mindMapTasks() {
    const QString map = QStringLiteral("plan: PR #150; mock-up: Mind Maps and Timelines (keys "
                                       "of the mind map)");
    const QString moved = QStringLiteral("plan: PR #150; mock-up: Mind Maps and Timelines "
                                         "(Ctrl+arrows: along the siblings in the layouts A to "
                                         "C; a new map in A, the decision)");
    const QString first(FIRST_NODE);
    const QString typed = QStringLiteral("{Home}{Tab}") + first + QStringLiteral("{Return}");
    return {
        {.name = QStringLiteral("Enter on a mind map in the Navigator opens it, the keys on it"),
         .source = map,
         .run =
             [](TaskCheck& check) {
                 toolOpens<MindMapEditor>(check, QString(MIND_MAP_TITLE), MIND_MAP);
             }},
        {.name = QStringLiteral("Tab on the main topic adds a node under it"),
         .source = map,
         .run =
             [](TaskCheck& check) { nodesAfter(check, QStringLiteral("{Home}{Tab}"), 1, {}); }},
        {.name = QStringLiteral("%1 on the main topic adds a node under it too").arg(ADD_NAME),
         .source = map + MACOS_KEYS,
         .run =
             [](TaskCheck& check) {
                 nodesAfter(check, QStringLiteral("{Home}") + ADD_KEYS, 1, {});
             }},
        {.name = QStringLiteral("Typing on a new node gives it its text, Enter ends it"),
         .source = map,
         .run = [typed, first](TaskCheck& check) { nodesAfter(check, typed, 1, first); }},
        {.name = QStringLiteral("Enter on a node adds the next one beside it"),
         .source = map,
         .run =
             [typed](TaskCheck& check) {
                 nodesAfter(check, typed + QStringLiteral("{Return}") + NEXT_NODE +
                                       QStringLiteral("{Return}"),
                            2, QString(NEXT_NODE));
             }},
        {.name = QStringLiteral("%1 takes a node out of the map").arg(DELETE_NAME),
         .source = map + MACOS_KEYS,
         .run = [typed](TaskCheck& check) { nodesAfter(check, typed + DELETE_KEYS, 0, {}); }},
        {.name = QStringLiteral("Ctrl+Z on the map brings back the node taken out"),
         .source = map,
         .run =
             [typed, first](TaskCheck& check) {
                 nodesAfter(check, typed + DELETE_KEYS + QStringLiteral("{Ctrl+Z}"), 1, first);
             }},
        {.name = QStringLiteral("Shift+Enter on a node adds a node before it"),
         .source = map,
         .run =
             [](TaskCheck& check) {
                 branchAfter(check,
                             QStringLiteral("{Shift+Return}") + OTHER_BRANCH_NODE +
                                 QStringLiteral("{Return}"),
                             {QString(OTHER_BRANCH_NODE), QString(BRANCH_NODE)});
             }},
        {.name = QStringLiteral("Ctrl+Up moves a node before the node above it"),
         .source = moved,
         .run =
             [](TaskCheck& check) {
                 branchAfter(check,
                             QStringLiteral("{Return}") + OTHER_BRANCH_NODE +
                                 QStringLiteral("{Return}{Ctrl+Up}"),
                             {QString(OTHER_BRANCH_NODE), QString(BRANCH_NODE)});
             }},
        {.name = QStringLiteral("Ctrl+Down moves a node after the node below it"),
         .source = moved,
         .run =
             [](TaskCheck& check) {
                 branchAfter(check,
                             QStringLiteral("{Shift+Return}") + OTHER_BRANCH_NODE +
                                 QStringLiteral("{Return}{Ctrl+Down}"),
                             {QString(BRANCH_NODE), QString(OTHER_BRANCH_NODE)});
             }},
    };
}

/// The tasks of timelines
QList<WriterTask> timelineTasks() {
    const QString timeline = QStringLiteral("plan: PR #150; mock-up: Mind Maps and Timelines "
                                            "(keys of the timeline)");
    return {
        {.name = QStringLiteral("Enter on a timeline in the Navigator opens it, the keys on it"),
         .source = timeline,
         .run =
             [](TaskCheck& check) {
                 toolOpens<TimelineEditor>(check, QString(TIMELINE_TITLE), TIMELINE);
             }},
        {.name = QStringLiteral("%1 on the timeline adds an event, Enter keeps its title typed")
                     .arg(ADD_NAME),
         .source = timeline + MACOS_KEYS,
         .run = eventAdded},
        {.name = QStringLiteral("Enter on an event opens its window Event"),
         .source = timeline,
         .run = eventWindow},
        {.name = QStringLiteral("Left on the timeline chooses the event before in time"),
         .source = timeline,
         .run =
             [](TaskCheck& check) {
                 eventChosen(check, QStringLiteral("{Left}"), QString(EVENT_TITLE));
             }},
        {.name = QStringLiteral("Right on the timeline chooses the event after in time"),
         .source = timeline,
         .run =
             [](TaskCheck& check) {
                 eventChosen(check, QStringLiteral("{Left}{Right}"), QString(LATER_EVENT));
             }},
        {.name = QStringLiteral("Ctrl+Right on an event moves it later on the axis"),
         .source = timeline,
         .run =
             [](TaskCheck& check) { eventMoved(check, QStringLiteral("{Ctrl+Right}"), false); }},
        {.name = QStringLiteral("Ctrl+Left on an event moves it earlier on the axis"),
         .source = timeline,
         .run =
             [](TaskCheck& check) { eventMoved(check, QStringLiteral("{Ctrl+Left}"), true); }},
    };
}

/// The tasks of the cards of the Workshop and of their relations
QList<WriterTask> cardTasks() {
    const QString mockUp = QStringLiteral("plan: PR #141; mock-up: Cards of Characters, Places "
                                          "and Items ");
    const QString ofText = mockUp + QStringLiteral("(part 5, point 3: Create Card in the menu "
                                                   "of a selection); test list of 23.11, part "
                                                   "14: a card of a kind is added at once, its "
                                                   "form open with the name selected");
    const QString cards = mockUp + QStringLiteral("(Enter in the Navigator)");
    const QString shortCard = mockUp + QStringLiteral("(part 1, point 5: the relations)");
    const QString window = mockUp + QStringLiteral("(part 3, point 6: the keys of the window "
                                                   "Relation)");
    const QString fullCard = mockUp + QStringLiteral("(part 2, point 10: a tab by Alt and its "
                                                     "letter; part 3: the window Relation from "
                                                     "the short and the full card)");
    return {
        {.name = QStringLiteral("Enter on a character in the Navigator opens its full card"),
         .source = cards,
         .run =
             [](TaskCheck& check) { cardOfWorkshop(check, QString(SampleBook::CHARACTER)); }},
        {.name = QStringLiteral("Enter on a place in the Navigator opens its full card"),
         .source = cards,
         .run = [](TaskCheck& check) { cardOfWorkshop(check, QString(SampleBook::PLACE)); }},
        {.name = QStringLiteral("Create Card > Character... in the menu of a selection makes a "
                                "character of it, its form open"),
         .source = ofText,
         .run = [](TaskCheck& check) { cardOfSelection(check, CARD_KINDS[0]); }},
        {.name = QStringLiteral("Create Card > Location... in the menu of a selection makes a "
                                "place of it, its form open"),
         .source = ofText,
         .run = [](TaskCheck& check) { cardOfSelection(check, CARD_KINDS[1]); }},
        {.name = QStringLiteral("Create Card > Item... in the menu of a selection makes an item "
                                "of it, its form open"),
         .source = ofText,
         .run = [](TaskCheck& check) { cardOfSelection(check, CARD_KINDS[2]); }},
        {.name = QStringLiteral("Space on \"+\" in the relations of a card opens the window "
                                "Relation"),
         .source = shortCard,
         .run = [](TaskCheck& check) { relationWindow(check, QStringLiteral("{Space}")); }},
        {.name = QStringLiteral("%1 in the relations of a card without relations opens the "
                                "window Relation")
                     .arg(ADD_NAME),
         .source = shortCard + MACOS_KEYS,
         .run = [](TaskCheck& check) { relationWindow(check, QString(ADD_KEYS)); }},
        {.name = QStringLiteral("Letters, Down and Enter in the window Relation add the relation "
                                "with the card chosen"),
         .source = window,
         .run =
             [](TaskCheck& check) {
                 onNewRelation(check, QString(),
                               {.added = 1, .chosen = QString(), .window = false});
             }},
        {.name = QStringLiteral("%1 in the list of the relations of a card opens the window "
                                "Relation")
                     .arg(ADD_NAME),
         .source = shortCard + MACOS_KEYS,
         .run =
             [](TaskCheck& check) {
                 onNewRelation(check, QString(ADD_KEYS),
                               {.added = 1, .chosen = QString(), .window = true});
             }},
        {.name = QStringLiteral("%1 in the relations of a card deletes the relation chosen")
                     .arg(DELETE_NAME),
         .source = shortCard + MACOS_KEYS,
         .run =
             [](TaskCheck& check) {
                 onNewRelation(check, QString(DELETE_KEYS),
                               {.added = 0, .chosen = QString(), .window = false});
             }},
        {.name = QStringLiteral("Enter on a relation of a card chooses the other card in the "
                                "Navigator"),
         .source = shortCard,
         .run =
             [](TaskCheck& check) {
                 onNewRelation(check, QStringLiteral("{Return}"),
                               {.added = 1,
                                .chosen = QString(SampleBook::PLACE),
                                .window = false});
             }},
        {.name = QStringLiteral("Alt+R (macOS: Option+Cmd+R) on a full card on tabs shows its "
                                "tab Relations"),
         .source = fullCard + MACOS_KEYS,
         .run =
             [](TaskCheck& check) {
                 onFullCardRelations(check, QString(),
                                     [](const BookWindow&, const QList<ShownWindow>&) {});
             }},
        {.name = QStringLiteral("Space on \"+\" in the relations of a full card opens the window "
                                "Relation"),
         .source = fullCard,
         .run =
             [](TaskCheck& check) {
                 onFullCardRelations(
                     check, QStringLiteral("{Space}"),
                     [&check](const BookWindow& /*book*/, const QList<ShownWindow>& shown) {
                         relationWindowShown(check, CARD, shown);
                     });
             }},
    };
}

/// The tasks of the windows of the program
QList<WriterTask> windowTasks() {
    const QString windows = QStringLiteral("mock-up: Many Windows (the Window menu)");
    return {
        {.name = QStringLiteral("Ctrl+F6 puts the next window of the program in front"),
         .source = windows,
         .run = [](TaskCheck& check) { otherWindow(check, QStringLiteral("{Ctrl+F6}")); }},
        {.name = QStringLiteral("Ctrl+Shift+F6 puts the previous window of the program in "
                                "front"),
         .source = windows,
         .run =
             [](TaskCheck& check) { otherWindow(check, QStringLiteral("{Ctrl+Shift+F6}")); }},
        {.name = QStringLiteral("Window > Move Tab to New Window moves the text in front to a "
                                "window of its own"),
         .source = QStringLiteral("mock-up: Many Windows (Window > Move Tab to New Window)"),
         .run = tabMoved},
        {.name = QStringLiteral("Window > Return Tab to Book Window in the window of a text "
                                "moved out puts the text back in the book window"),
         .source = QStringLiteral("mock-up wiele-okien.html: a text goes back to the book "
                                  "window with Return to Book Window"),
         .run = tabReturned},
        {.name = QStringLiteral("On a small screen the statistics bar starts folded, the "
                                "writer's choice kept, and its button unfolds it"),
         .source = QStringLiteral("decision of 23.12 (poprawki-wynik.md): the bar starts "
                                  "folded on a small screen, unfolds at any time, the folding "
                                  "is not saved as a choice"),
         .run = statsBarOnSmallScreen},
    };
}

/// The tasks of the writer on a large screen (LARGE_SCREEN)
QList<WriterTask> largeScreenTasks() {
    return {
        {.name = QStringLiteral("On a large screen the statistics bar starts as the writer "
                                "chose it"),
         .source = QStringLiteral("decision of 23.12 (poprawki-wynik.md): the bar starts folded "
                                  "on a small screen only, not on a large one"),
         .run = statsBarOnLargeScreen},
    };
}

}  // namespace

TEST_CASE("The writer works on the book with its tools", "[program][author-tools]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("author_tools"));
    QList<WriterTask> tasks = navigatorTasks();
    tasks << boardTasks() << boardChangeTasks() << outlineTasks() << annotationAndVersionTasks()
          << mindMapTasks() << timelineTasks() << cardTasks() << windowTasks();
    kalahari::test::doTasks(tour, tasks);
    tour.report();
}

TEST_CASE("The writer works on the book with its tools on a large screen",
          "[program][author-tools]") {
    if (kalahari::test::ranInOwnProcess(LARGE_SCREEN)) {
        return;
    }
    ProgramTour tour(QStringLiteral("large_screen"));
    kalahari::test::doTasks(tour, largeScreenTasks());
    tour.report();
}
