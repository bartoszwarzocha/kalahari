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

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/program/writer_task.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/chapter_versions.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/gui/dialogs/version_history_dialog.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/annotations_panel.h>
#include <kalahari/gui/panels/plot_board_panel.h>
#include <kalahari/gui/panels/properties_panel.h>
#include <kalahari/gui/plot_board.h>
#include <kalahari/gui/widgets/plot_board_view.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_editor.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_document.h>
#include <kalahari/timeline/timeline_editor.h>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QLatin1StringView>
#include <QList>
#include <QListWidget>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <vector>

namespace {

using kalahari::core::ProjectElement;
using kalahari::editor::AnnotationPlace;
using kalahari::editor::BookEditor;
using kalahari::gui::AnnotationsPanel;
using kalahari::gui::MainWindow;
using kalahari::gui::PlotBoardPanel;
using kalahari::gui::PropertiesPanel;
using kalahari::gui::dialogs::VersionHistoryDialog;
using kalahari::mindmap::MindMap;
using kalahari::mindmap::MindMapEditor;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BookWindow;
using kalahari::test::keysPlace;
using kalahari::test::keysWidget;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::showed;
using kalahari::test::ShownWindow;
using kalahari::test::TaskCheck;
using kalahari::test::TaskKeys;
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

/// The other chapter of the part of the sample book, after the chapter with every kind of
/// element
constexpr QLatin1StringView OTHER_CHAPTER("Chapter Two: The Well");

/// The mind map, the timeline, the character and the place of the Workshop of the sample
/// book
constexpr QLatin1StringView MIND_MAP_TITLE("Threads");
constexpr QLatin1StringView TIMELINE_TITLE("Events");
constexpr QLatin1StringView CHARACTER("Leila");
constexpr QLatin1StringView PLACE("The Old Well");

/// What the writer names a new text, a text renamed, a card edited, a version and its new
/// description
constexpr QLatin1StringView NEW_TITLE("Chapter Four: Dunes");
constexpr QLatin1StringView RENAMED("Chapter Three: Sand");
constexpr QLatin1StringView CARD_TITLE("The Storm Again");
constexpr QLatin1StringView VERSION_NAME("Before the storm");
constexpr QLatin1StringView VERSION_DESCRIPTION("After the storm");

/// What the writer types on the nodes of a mind map
constexpr QLatin1StringView FIRST_NODE("Compass");
constexpr QLatin1StringView NEXT_NODE("Map");

/// What the writer calls a new event of a timeline
constexpr QLatin1StringView EVENT_TITLE("The storm comes");

/// The keys that come on the Plot Board from its last card, the plain chapter, two cards back
/// to the chapter with every kind of element, past the other chapter of its part
constexpr QLatin1StringView TO_RICH_CARD("{End}{Left}{Left}");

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
    const QList<Tool*> tools = book.window().findChildren<Tool*>();
    const auto shown =
        std::ranges::find_if(tools, [](const Tool* tool) { return tool->isVisible(); });
    return shown == tools.cend() ? nullptr : *shown;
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

/// Alt+Shift+H on the plain chapter in the Navigator: the Version History window
void historyFromNavigator(TaskCheck& check) {
    const BookWindow book;
    book.chooseInNavigator(SampleBook::plainChapterTitle());
    const QList<ShownWindow> shown = check.write(QStringLiteral("{Alt+Shift+H}"));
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

/// Insert on the card of the chapter with every kind of element: a new text right after it
void cardAdded(TaskCheck& check) {
    onBoard(check, TO_RICH_CARD + QStringLiteral("{Insert}"),
            [&check](const BookWindow& book, const QList<ShownWindow>& shown) {
                const QList<const ProjectElement*> order = readingOrderOf(book);
                const qsizetype next = placeOf(book, book.book().richChapter()) + 1;
                const bool added = next > 0 && next < order.size() &&
                                   order.at(next)->title != OTHER_CHAPTER;
                check.expect(added, PLOT_BOARD, QStringLiteral("the new text after the card"),
                             titlesOf(shown) + QStringLiteral("; ") + titlesInOrder(book));
            });
}

/// End and Delete: the window Delete from Book
void cardDeleted(TaskCheck& check) {
    onBoard(check, QStringLiteral("{End}{Delete}"),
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

/// F9, Home and Delete: the comment gone from the text
void annotationDeleted(TaskCheck& check) {
    const BookWindow book;
    inAnnotations(check, QStringLiteral("{Home}{Delete}"));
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

/// A version of the chapter in front saved (Alt+Shift+S, named VERSION_NAME), then the
/// Version History (Alt+Shift+H) and @p keys in its list, at its newest version; each window
/// they show takes the keys @p typed
void inHistory(TaskCheck& check, const QString& keys, const QString& typed) {
    check.write(QStringLiteral("{Alt+Shift+S}"), ProgramTour::typing(QString(VERSION_NAME)));
    bool inList = false;
    check.write(QStringLiteral("{Alt+Shift+H}"), [&inList, &keys, &typed](QWidget& window) {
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

/// Delete in the list of the Version History: the version gone
void versionDeleted(TaskCheck& check) {
    const BookWindow book;
    const qsizetype before = versionsOf(book).size();
    inHistory(check, QStringLiteral("{Delete}"), QString());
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

/// The keys that add an event on the timeline: Insert, its title typed in its place, Enter
QString newEvent() {
    return QStringLiteral("{Insert}") + EVENT_TITLE + QStringLiteral("{Return}");
}

/// Insert on the timeline, a title and Enter: an event with the title on it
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

/// Enter on @p title in the Navigator: its full card in front, on its tab
void cardOfWorkshop(TaskCheck& check, const QString& title) {
    inWorkshop(check, title, QString(),
               [&check, &title](const BookWindow& book, const QList<ShownWindow>&) {
                   check.compare(NAVIGATOR, QStringLiteral("the tab in front"), title,
                                 frontTitle(book));
               });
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

// ============================================================================
// The tasks
// ============================================================================

/// The tasks of the Navigator and of the tabs
QList<WriterTask> navigatorTasks() {
    using enum TaskKeys;
    const QString navigator = QStringLiteral("design: Keys Outside the Menus (Navigator)");
    return {
        {.name = QStringLiteral("Insert on a chapter in the Navigator adds a text named in the "
                                "window Add to Book"),
         .source = navigator,
         .run = [](TaskCheck& check) { addInNavigator(check, QStringLiteral("{Insert}")); },
         .keys = WindowsAndLinux},
        {.name = QStringLiteral("Ctrl+Shift+Enter on a chapter in the Navigator adds a text too"),
         .source = navigator,
         .run =
             [](TaskCheck& check) {
                 addInNavigator(check, QStringLiteral("{Ctrl+Shift+Return}"));
             }},
        {.name = QStringLiteral("F2 on a chapter in the Navigator renames it"),
         .source = navigator,
         .run = renameInNavigator},
        {.name = QStringLiteral("Alt+Shift+H on a chapter in the Navigator shows its versions"),
         .source = navigator,
         .run = historyFromNavigator,
         .keys = WindowsAndLinux},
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
    using enum TaskKeys;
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
        {.name = QStringLiteral("Insert on a card adds a new text after it"),
         .source = board,
         .run = cardAdded,
         .keys = WindowsAndLinux},
        {.name = QStringLiteral("Delete on a card asks in the window Delete from Book"),
         .source = board,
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

/// The tasks of the Annotations panel and of the versions of a chapter
QList<WriterTask> annotationAndVersionTasks() {
    using enum TaskKeys;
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
        {.name = QStringLiteral("Delete in the Annotations panel deletes the annotation chosen"),
         .source = QStringLiteral("concept of annotations, point 11; ") + panel,
         .run = annotationDeleted},
        {.name = QStringLiteral("Esc in the Annotations panel takes the keys back to the text"),
         .source = panel,
         .run = annotationsLeft},
        {.name = QStringLiteral("F2 in the Version History changes the description of a "
                                "version"),
         .source = history,
         .run = versionDescribed,
         .keys = WindowsAndLinux},
        {.name = QStringLiteral("Delete in the Version History deletes a version"),
         .source = history,
         .run = versionDeleted,
         .keys = WindowsAndLinux},
    };
}

/// The tasks of mind maps
QList<WriterTask> mindMapTasks() {
    using enum TaskKeys;
    const QString map = QStringLiteral("plan: PR #150; mock-up: Mind Maps and Timelines (keys "
                                       "of the mind map)");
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
        {.name = QStringLiteral("Insert on the main topic adds a node under it too"),
         .source = map,
         .run =
             [](TaskCheck& check) { nodesAfter(check, QStringLiteral("{Home}{Insert}"), 1, {}); },
         .keys = WindowsAndLinux},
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
        {.name = QStringLiteral("Delete takes a node out of the map"),
         .source = map,
         .run =
             [typed](TaskCheck& check) {
                 nodesAfter(check, typed + QStringLiteral("{Delete}"), 0, {});
             }},
        {.name = QStringLiteral("Ctrl+Z on the map brings back the node taken out"),
         .source = map,
         .run =
             [typed, first](TaskCheck& check) {
                 nodesAfter(check, typed + QStringLiteral("{Delete}{Ctrl+Z}"), 1, first);
             }},
    };
}

/// The tasks of timelines, of the cards of the Workshop and of the windows of the program
QList<WriterTask> timelineCardAndWindowTasks() {
    using enum TaskKeys;
    const QString timeline = QStringLiteral("plan: PR #150; mock-up: Mind Maps and Timelines "
                                            "(keys of the timeline)");
    const QString cards = QStringLiteral("plan: PR #141; mock-up: Cards of Characters, Places "
                                         "and Items (Enter in the Navigator)");
    const QString windows = QStringLiteral("mock-up: Many Windows (the Window menu)");
    return {
        {.name = QStringLiteral("Enter on a timeline in the Navigator opens it, the keys on it"),
         .source = timeline,
         .run =
             [](TaskCheck& check) {
                 toolOpens<TimelineEditor>(check, QString(TIMELINE_TITLE), TIMELINE);
             }},
        {.name = QStringLiteral("Insert on the timeline adds an event, Enter keeps its title "
                                "typed"),
         .source = timeline,
         .run = eventAdded,
         .keys = WindowsAndLinux},
        {.name = QStringLiteral("Enter on an event opens its window Event"),
         .source = timeline,
         .run = eventWindow,
         .keys = WindowsAndLinux},
        {.name = QStringLiteral("Enter on a character in the Navigator opens its full card"),
         .source = cards,
         .run = [](TaskCheck& check) { cardOfWorkshop(check, QString(CHARACTER)); }},
        {.name = QStringLiteral("Enter on a place in the Navigator opens its full card"),
         .source = cards,
         .run = [](TaskCheck& check) { cardOfWorkshop(check, QString(PLACE)); }},
        {.name = QStringLiteral("Ctrl+F6 puts the next window of the program in front"),
         .source = windows,
         .run = [](TaskCheck& check) { otherWindow(check, QStringLiteral("{Ctrl+F6}")); }},
        {.name = QStringLiteral("Ctrl+Shift+F6 puts the previous window of the program in "
                                "front"),
         .source = windows,
         .run =
             [](TaskCheck& check) { otherWindow(check, QStringLiteral("{Ctrl+Shift+F6}")); }},
    };
}

}  // namespace

TEST_CASE("The writer works on the book with its tools", "[program][author-tools]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("author_tools"));
    QList<WriterTask> tasks = navigatorTasks();
    tasks << boardTasks() << boardChangeTasks() << annotationAndVersionTasks() << mindMapTasks()
          << timelineCardAndWindowTasks();
    kalahari::test::doTasks(tour, tasks);
    tour.report();
}
