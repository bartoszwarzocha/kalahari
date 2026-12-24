// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_timeline_editor.cpp
/// @brief The editor of timelines: the timeline open on its tab with Undo, where the axis
/// draws the events, the changes the views share, the axis and the list worked with the keys,
/// the time and the book, and the module the program knows

#include <catch2/catch_test_macros.hpp>
#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/extension_points.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/window_editor_provider.h>
#include <kalahari/gui/icon_registrar.h>
#include <kalahari/gui/settings/settings_page.h>
#include <kalahari/gui/widgets/card_bar.h>
#include <kalahari/gui/widgets/info_bar.h>
#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_axis_view.h>
#include <kalahari/timeline/timeline_book_view.h>
#include <kalahari/timeline/timeline_document.h>
#include <kalahari/timeline/timeline_editor.h>
#include <kalahari/timeline/timeline_edits.h>
#include <kalahari/timeline/timeline_index.h>
#include <kalahari/timeline/timeline_list.h>
#include <kalahari/timeline/timeline_look.h>
#include <kalahari/timeline/timeline_module.h>
#include <kalahari/timeline/timeline_scene.h>
#include <kalahari/timeline/timeline_settings_page.h>

#include "kalahari_tests/test_support/window_parts.h"

#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDialog>
#include <QFileInfo>
#include <QHelpEvent>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace kalahari::timeline {

namespace {

/// 14 April 1931, day one of the timeline of the tests
qint64 april14() {
    return CalendarDay{.year = 1931, .month = 4, .day = 14}.julianDay().value_or(0);
}

/// A key press sent to a widget
void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
           const QString& text = QString()) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers, text);
    QApplication::sendEvent(widget, &event);
}

/// Whether a widget with the keys keeps a key from the window's shortcuts
bool keepsFromShortcuts(QWidget* widget, int key, Qt::KeyboardModifiers modifiers) {
    QKeyEvent event(QEvent::ShortcutOverride, key, modifiers);
    event.ignore();
    QApplication::sendEvent(widget, &event);
    return event.isAccepted();
}

/// The program in Polish while it lives: the translation it ships and the language of the times
class Polish {
public:
    Polish()
        : m_before(kalahari::core::SettingsManager::getInstance().get<std::string>("ui.language",
                                                                                  "en")) {
        m_loaded = m_translator.load(QStringLiteral(":/i18n/kalahari_pl.qm"));
        if (m_loaded) {
            QCoreApplication::installTranslator(&m_translator);
        }
        kalahari::core::SettingsManager::getInstance().set<std::string>("ui.language", "pl");
    }
    ~Polish() {
        QCoreApplication::removeTranslator(&m_translator);
        try {
            kalahari::core::SettingsManager::getInstance().set<std::string>("ui.language",
                                                                            m_before);
        } catch (...) {
            // A destructor may not throw: the later tests then write the times in Polish
            static_cast<void>(std::fputs("Polish: the language of the test stays\n", stderr));
        }
    }
    Polish(const Polish&) = delete;
    Polish& operator=(const Polish&) = delete;
    Polish(Polish&&) = delete;
    Polish& operator=(Polish&&) = delete;

    [[nodiscard]] bool loaded() const { return m_loaded; }

private:
    QTranslator m_translator;
    std::string m_before;
    bool m_loaded = false;
};

/// An event of thread @p thread at day @p day (none: without a time)
TimelineEvent eventOf(const QString& title, const QString& thread, std::optional<qint64> day) {
    TimelineEvent event;
    event.title = title;
    event.thread = thread;
    if (day) {
        event.time = StoryTime::day(*day);
    }
    return event;
}

/// A timeline open on its tab, its file in a folder of its own, with two threads
struct OpenTimeline {
    QTemporaryDir dir;
    QString journey;
    QString well;
    TimelineDocument document{dir.filePath(QStringLiteral("timeline.ktl"))};

    OpenTimeline() {
        Timeline timeline;
        timeline.setDayOne(april14());
        journey = timeline.addThread(QStringLiteral("Wyprawa"), QStringLiteral("1"));
        well = timeline.addThread(QStringLiteral("Studnia"), QStringLiteral("2"));
        timeline.save(document.path());
        document.load();
    }

    /// Event @p title of thread @p thread at day @p day (none: without a time)
    QString add(const QString& title, const QString& thread, std::optional<qint64> day) {
        QString added;
        document.change(QStringLiteral("adding"), [&](Timeline& timeline) {
            added = timeline.addEvent(eventOf(title, thread, day));
            return true;
        });
        return added;
    }

    [[nodiscard]] const TimelineEvent& event(const QString& id) const {
        return *document.timeline().event(id);
    }
};

/// A timeline of a new book, the element that its editor opens; the book closes at the end
struct TimelineOfBook {
    QTemporaryDir dir;
    QString id;  ///< The element of the timeline

    TimelineOfBook() {
        kalahari::gui::registerAllIcons();
        registerTimelineModule();
        auto& book = kalahari::test::book();
        kalahari::core::ProjectManager::loadBookTypes(
            {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
        REQUIRE(book.createProject({.parentDir = dir.path(),
                                    .title = "Times",
                                    .author = "Anna",
                                    .language = "pl",
                                    .typeId = "kalahari.novel"}));
        const kalahari::core::KindRef kind =
            kalahari::core::ProjectManager::installedBookTypes().findKind(
                QStringLiteral("kalahari.base"), QStringLiteral("timeline"));
        REQUIRE(kind);
        id = book.addElement(kind, "Czas akcji", kalahari::core::BookPlace::Workshop);
        REQUIRE_FALSE(id.isEmpty());
    }
    ~TimelineOfBook() {
        kalahari::test::book().closeProject(false);
        kalahari::core::ExtensionPointRegistry::getInstance().unregisterPlugin(
            "kalahari.timelines");
    }
    TimelineOfBook(const TimelineOfBook&) = delete;
    TimelineOfBook& operator=(const TimelineOfBook&) = delete;
    TimelineOfBook(TimelineOfBook&&) = delete;
    TimelineOfBook& operator=(TimelineOfBook&&) = delete;

    /// The editor of the timeline on a tab, shown
    [[nodiscard]] std::unique_ptr<QWidget> openTab() const {
        const std::shared_ptr<kalahari::core::IWindowEditorProvider> provider =
            kalahari::core::windowEditorProvider(QStringLiteral("timeline"));
        REQUIRE(provider != nullptr);
        const kalahari::core::WindowEditorContext context{.book = &kalahari::test::book(),
                                                          .commands = &kalahari::test::commands(),
                                                          .elementId = id,
                                                          .openSettings = {},
                                                          .openElement = {}};
        std::unique_ptr<QWidget> tab(provider->createEditor(context, nullptr));
        REQUIRE(qobject_cast<TimelineEditor*>(tab.get()) != nullptr);
        tab->resize(1100, 600);
        tab->show();
        QApplication::processEvents();
        return tab;
    }
};

}  // namespace

TEST_CASE("Timeline document: each change is a step of Undo, saved to the file at once",
          "[timeline][document]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    CHECK_FALSE(document.canUndo());

    int changes = 0;
    QObject::connect(&document, &TimelineDocument::changed, [&changes]() { ++changes; });
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    REQUIRE_FALSE(compass.isEmpty());
    CHECK(changes == 1);
    CHECK(document.undoText() == QStringLiteral("adding"));

    Timeline saved;
    REQUIRE(saved.load(document.path()));
    REQUIRE(saved.event(compass) != nullptr);
    CHECK(saved.event(compass)->title == QStringLiteral("Kompas"));

    // A change that changes nothing is no step
    CHECK_FALSE(document.changeEvent(compass, QStringLiteral("nothing"),
                                     [](TimelineEvent& event) { event.title = "Kompas"; }));
    CHECK(document.undoText() == QStringLiteral("adding"));

    REQUIRE(document.changeEvent(compass, QStringLiteral("renaming"), [](TimelineEvent& event) {
        event.title = QStringLiteral("Kompas przy studni");
    }));
    document.undo();
    CHECK(open.event(compass).title == QStringLiteral("Kompas"));
    CHECK(document.redoText() == QStringLiteral("renaming"));
    document.redo();
    CHECK(open.event(compass).title == QStringLiteral("Kompas przy studni"));

    // The view is saved, but it is no step of Undo, and Undo keeps it
    document.changeView([](TimelineView& view) { view.zoom = 2; });
    CHECK(document.undoText() == QStringLiteral("renaming"));
    REQUIRE(saved.load(document.path()));
    CHECK(saved.view().zoom == 2);
    document.undo();
    CHECK(document.timeline().view().zoom == 2);
}

TEST_CASE("Timeline scene: a lane for each thread, rows that do not overlap, the tray",
          "[timeline][scene]") {
    OpenTimeline open;
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14());
    const QString storm = open.add(QStringLiteral("Burza"), open.journey, april14());
    open.add(QStringLiteral("Selim rysuje mapę"), open.journey, std::nullopt);
    const TimelineIndex index;
    const TimelineLook look = TimelineLook::current();
    TimelineScene scene(open.document.timeline(), index, look, QApplication::font());
    scene.layout(900.0);

    // Without events without a thread, no lane for them
    REQUIRE(scene.lanes().size() == 2);
    CHECK(scene.lanes().at(0).name == QStringLiteral("Wyprawa"));
    CHECK(scene.lanes().at(0).count == 2);
    CHECK(scene.lanes().at(1).count == 0);

    // Two events of the same day in one lane: two rows
    const TimelineItem* first = scene.itemOf(compass, open.journey);
    const TimelineItem* second = scene.itemOf(storm, open.journey);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    CHECK_FALSE(first->rect.intersects(second->rect));
    CHECK(scene.itemAt(first->rect.center()) == first);
    CHECK(scene.lane(open.journey)->height > first->rect.height() * 2);

    // An event without a time waits in the tray, not on the axis
    REQUIRE(scene.trayItems().size() == 1);
    CHECK(scene.trayHeight() > 0.0);
    CHECK(scene.onAxis().size() == 2);

    // An event without a thread brings its lane
    open.add(QStringLiteral("Ktoś zasypuje źródło"), QString(), april14() + 5);
    TimelineScene again(open.document.timeline(), index, look, QApplication::font());
    again.layout(900.0);
    REQUIRE(again.lanes().size() == 3);
    CHECK(again.lanes().at(2).key.isEmpty());
}

TEST_CASE("Timeline edits: add after an event, move it in time and between lanes",
          "[timeline][edits]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const TimelineLook look = TimelineLook::current();
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    QString message;

    // A new event: the day after, in the lane of the event before
    const QString added = TimelineEdits::addAfter(document, compass, std::nullopt, &message);
    REQUIRE_FALSE(added.isEmpty());
    CHECK(document.selected() == added);
    CHECK(open.event(added).thread == open.journey);
    REQUIRE(open.event(added).time.has_value());
    CHECK(open.event(added).time->first == april14() + 3);
    CHECK_FALSE(message.isEmpty());

    // At 30 pixels a day a step is a day; at 1 pixel a day it is a year
    REQUIRE(TimelineEdits::shift(document, compass, 1, 30.0, look, &message));
    CHECK(open.event(compass).time->first == april14() + 3);
    REQUIRE(TimelineEdits::shift(document, compass, -1, 1.0, look, &message));
    CHECK(CalendarDay::of(open.event(compass).time->first).year == 1930);
    document.undo();
    CHECK(open.event(compass).time->first == april14() + 3);

    // Without a time it cannot move, and it says why
    const QString drawing = open.add(QStringLiteral("Selim rysuje mapę"), QString(), std::nullopt);
    message.clear();
    CHECK_FALSE(TimelineEdits::shift(document, drawing, 1, 30.0, look, &message));
    CHECK_FALSE(message.isEmpty());

    // In the order of the story a step is a place
    document.changeView([](TimelineView& view) { view.scale = TimelineView::Scale::Order; });
    const QList<const TimelineEvent*> before = document.timeline().eventsInOrder();
    REQUIRE(before.constFirst()->id == compass);
    REQUIRE(TimelineEdits::shift(document, compass, 1, 0.0, look, &message));
    CHECK(document.timeline().eventsInOrder().at(1)->id == compass);

    // To another thread
    REQUIRE(TimelineEdits::moveToLane(document, compass, open.journey, open.well,
                                      QStringLiteral("Studnia"), &message));
    CHECK(open.event(compass).thread == open.well);
    CHECK(document.selectedLane() == open.well);

    // A character an event already has is not added twice
    TimelineEvent both = open.event(compass);
    both.characters = {QStringLiteral("Amara"), QStringLiteral("Idris")};
    CHECK_FALSE(TimelineEdits::setLane(both, TimelineView::Lanes::Characters,
                                       QStringLiteral("Amara"), QStringLiteral("Idris")));
    REQUIRE(TimelineEdits::setLane(both, TimelineView::Lanes::Characters,
                                   QStringLiteral("Amara"), QStringLiteral("Selim")));
    CHECK(both.characters == QStringList{QStringLiteral("Idris"), QStringLiteral("Selim")});

    // Deleting selects the event after it
    REQUIRE(TimelineEdits::remove(document, compass, &message));
    CHECK(document.timeline().event(compass) == nullptr);
    CHECK_FALSE(document.selected().isEmpty());
}

TEST_CASE("Timeline axis: drawn with a long gap short, the lanes of characters and of places",
          "[timeline][axis][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString start = open.add(QStringLiteral("Wyjazd z Kairu"), open.journey, april14());
    open.add(QStringLiteral("Powrót"), open.journey, april14() + 3650);
    open.add(QStringLiteral("Selim rysuje mapę"), open.journey, std::nullopt);
    document.changeEvent(start, QStringLiteral("who and where"), [](TimelineEvent& event) {
        event.characters = {QStringLiteral("selim"), QStringLiteral("Ahmed")};
        event.place = QStringLiteral("Kair");
    });
    TimelineIndex index;
    index.characters = {
        {.id = QStringLiteral("selim"), .name = QStringLiteral("Selim"), .color = QColor()}};
    index.places = {
        {.id = QStringLiteral("oasis"), .name = QStringLiteral("Oaza"), .color = QColor()}};
    TimelineAxisView axis(document);
    axis.setIndex(&index);
    axis.resize(1000, 500);

    // Ten years without events are drawn short, the tip of the axis over them says how long;
    // the event without a time waits in the tray
    REQUIRE(axis.scene().gaps().size() == 1);
    CHECK(axis.scene().trayHeight() > 0.0);
    CHECK_FALSE(axis.grab().toImage().isNull());
    const TimelineGapMark& gap = axis.scene().gaps().front();
    const QPoint overGap(
        static_cast<int>(TimelineScene::HEAD_WIDTH + gap.x + (gap.width / 2.0)),
        static_cast<int>(TimelineScene::AXIS_HEIGHT / 2.0));
    QHelpEvent help(QEvent::ToolTip, axis.viewport()->mapTo(&axis, overGap),
                    axis.mapToGlobal(overGap));
    QApplication::sendEvent(&axis, &help);
    CHECK(QToolTip::text().startsWith(QStringLiteral("A gap without events: ")));
    QToolTip::hideText();

    // A lane for each card of a character, then for each name without a card, then one for
    // the events of none; an event of two characters in both, a line through them
    document.changeView([](TimelineView& view) { view.lanes = TimelineView::Lanes::Characters; });
    QStringList names;
    for (const TimelineLane& lane : axis.scene().lanes()) {
        names.append(lane.name);
    }
    REQUIRE(names.size() == 3);
    CHECK(names.mid(0, 2) == QStringList{QStringLiteral("Selim"), QStringLiteral("Ahmed")});
    CHECK(axis.scene().itemOf(start, QStringLiteral("selim")) != nullptr);
    CHECK(axis.scene().itemOf(start, QStringLiteral("Ahmed")) != nullptr);
    CHECK_FALSE(axis.grab().toImage().isNull());

    // The lanes of places: the cards, the names without a card, then the events of none
    document.changeView([](TimelineView& view) { view.lanes = TimelineView::Lanes::Places; });
    names.clear();
    for (const TimelineLane& lane : axis.scene().lanes()) {
        names.append(lane.name);
    }
    REQUIRE(names.size() == 3);
    CHECK(names.mid(0, 2) == QStringList{QStringLiteral("Oaza"), QStringLiteral("Kair")});
    CHECK_FALSE(axis.grab().toImage().isNull());
}

TEST_CASE("Timeline axis: the keys add, rename, move and delete events",
          "[timeline][axis][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    TimelineAxisView axis(document);
    axis.resize(1000, 500);
    axis.show();
    QApplication::processEvents();

    // The view keeps its keys from the shortcuts of the window
    CHECK(keepsFromShortcuts(&axis, Qt::Key_Z, Qt::ControlModifier));
    CHECK(keepsFromShortcuts(&axis, Qt::Key_Delete, Qt::NoModifier));

    QString told;
    QObject::connect(&axis, &TimelineAxisView::told,
                     [&told](const QString& message, bool /*undoable*/) { told = message; });
    document.select(compass, open.journey);

    // Insert: a new event the day after, its title typed in place
    press(&axis, Qt::Key_Insert);
    REQUIRE(axis.isEditing());
    const QString added = document.selected();
    REQUIRE(added != compass);
    auto* editor = axis.viewport()->findChild<QLineEdit*>();
    REQUIRE(editor != nullptr);
    editor->setText(QStringLiteral("Burza piaskowa"));
    press(editor, Qt::Key_Return);
    CHECK_FALSE(axis.isEditing());
    CHECK(open.event(added).title == QStringLiteral("Burza piaskowa"));
    CHECK(open.event(added).time->first == april14() + 3);

    // A new event left without a title goes away
    press(&axis, Qt::Key_Insert);
    REQUIRE(axis.isEditing());
    const QString empty = document.selected();
    press(axis.viewport()->findChild<QLineEdit*>(), Qt::Key_Escape);
    CHECK(document.timeline().event(empty) == nullptr);

    // Ctrl+Right: a day later; Ctrl+Z undoes it
    document.select(compass, open.journey);
    press(&axis, Qt::Key_Right, Qt::ControlModifier);
    CHECK(open.event(compass).time->first == april14() + 3);
    CHECK(told.contains(QStringLiteral("Kompas")));
    press(&axis, Qt::Key_Z, Qt::ControlModifier);
    CHECK(open.event(compass).time->first == april14() + 2);

    // Ctrl+Down: to the next thread
    press(&axis, Qt::Key_Down, Qt::ControlModifier);
    CHECK(open.event(compass).thread == open.well);

    // Right: the next event in time
    document.select(compass, open.well);
    press(&axis, Qt::Key_Right);
    CHECK(document.selected() == added);

    // Typing renames the event
    press(&axis, Qt::Key_K, Qt::NoModifier, QStringLiteral("K"));
    REQUIRE(axis.isEditing());
    CHECK(axis.viewport()->findChild<QLineEdit*>()->text() == QStringLiteral("K"));
    press(axis.viewport()->findChild<QLineEdit*>(), Qt::Key_Escape);
    CHECK(open.event(added).title == QStringLiteral("Burza piaskowa"));

    // Delete, and Undo brings it back
    press(&axis, Qt::Key_Delete);
    CHECK(document.timeline().event(added) == nullptr);
    press(&axis, Qt::Key_Z, Qt::ControlModifier);
    CHECK(document.timeline().event(added) != nullptr);

    // Zoom: Ctrl+minus, Ctrl+0
    const int percent = axis.zoomPercent();
    press(&axis, Qt::Key_Minus, Qt::ControlModifier);
    CHECK(axis.zoomPercent() < percent);
    press(&axis, Qt::Key_0, Qt::ControlModifier);
    CHECK(axis.zoomPercent() == 100);
}

TEST_CASE("Timeline axis: the keys zoom, go to the first, the last and the next lane, and open",
          "[timeline][axis][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    const QString storm = open.add(QStringLiteral("Burza"), open.journey, april14() + 9);
    const QString spring = open.add(QStringLiteral("Źródło"), open.well, april14() + 3);
    TimelineAxisView axis(document);
    axis.resize(1000, 500);
    axis.show();
    QApplication::processEvents();
    QStringList events;
    QStringList chapters;
    QObject::connect(&axis, &TimelineAxisView::eventRequested,
                     [&events](const QString& id) { events.append(id); });
    QObject::connect(&axis, &TimelineAxisView::chapterRequested,
                     [&chapters](const QString& id) { chapters.append(id); });

    // Ctrl+Plus and Ctrl+= zoom in
    const int percent = axis.zoomPercent();
    press(&axis, Qt::Key_Plus, Qt::ControlModifier);
    const int closer = axis.zoomPercent();
    CHECK(closer > percent);
    press(&axis, Qt::Key_Equal, Qt::ControlModifier);
    CHECK(axis.zoomPercent() > closer);

    // Home and End: the first and the last event in time; Down and Up: the nearest one of the
    // next lane and of the one before
    press(&axis, Qt::Key_End);
    CHECK(document.selected() == storm);
    press(&axis, Qt::Key_Home);
    CHECK(document.selected() == compass);
    press(&axis, Qt::Key_Down);
    CHECK(document.selected() == spring);
    press(&axis, Qt::Key_Up);
    CHECK(document.selected() == compass);

    // Enter opens the event, Ctrl+Enter its chapter, F2 edits its title
    press(&axis, Qt::Key_Return);
    CHECK(events == QStringList{compass});
    press(&axis, Qt::Key_Return, Qt::ControlModifier);
    CHECK(chapters == QStringList{compass});
    press(&axis, Qt::Key_F2);
    REQUIRE(axis.isEditing());
    press(axis.viewport()->findChild<QLineEdit*>(), Qt::Key_Escape);
    CHECK_FALSE(axis.isEditing());

    // Escape selects none; a key that is not the axis's goes on
    press(&axis, Qt::Key_Escape);
    CHECK(document.selected().isEmpty());
    press(&axis, Qt::Key_PageDown);
    CHECK(document.selected().isEmpty());
}

TEST_CASE("Timeline list: a row for a long time without events, the keys open, delete and undo",
          "[timeline][list][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    open.add(QStringLiteral("Powrót"), open.journey, april14() + 3650);
    open.add(QStringLiteral("Selim rysuje mapę"), open.journey, std::nullopt);
    TimelineList list(document);
    list.resize(900, 400);
    QStringList events;
    QStringList chapters;
    QObject::connect(&list, &TimelineList::eventRequested,
                     [&events](const QString& id) { events.append(id); });
    QObject::connect(&list, &TimelineList::chapterRequested,
                     [&chapters](const QString& id) { chapters.append(id); });

    // A row between two events says how long the time without events is
    QStringList firsts;
    for (int row = 0; row < list.rowCount(); ++row) {
        if (const QTableWidgetItem* cell = list.item(row, 0); cell != nullptr) {
            firsts.append(cell->text());
        }
    }
    CHECK(std::ranges::any_of(firsts, [](const QString& text) {
        return text.endsWith(QStringLiteral(" without events"));
    }));

    // Enter opens the event, Ctrl+Enter its chapter; in the column of the book F2 and a letter
    // open the window of the event, where its chapters are chosen
    document.select(compass);
    REQUIRE(list.currentRow() >= 0);
    press(&list, Qt::Key_Return);
    CHECK(events == QStringList{compass});
    press(&list, Qt::Key_Return, Qt::ControlModifier);
    CHECK(chapters == QStringList{compass});
    list.setCurrentCell(list.currentRow(), TimelineList::Book);
    press(&list, Qt::Key_F2);
    press(&list, Qt::Key_R, Qt::NoModifier, QStringLiteral("r"));
    CHECK(events == QStringList{compass, compass, compass});

    // Delete; Ctrl+Z brings it back, Ctrl+Y deletes it again
    press(&list, Qt::Key_Delete);
    CHECK(document.timeline().event(compass) == nullptr);
    press(&list, Qt::Key_Z, Qt::ControlModifier);
    CHECK(document.timeline().event(compass) != nullptr);
    press(&list, Qt::Key_Y, Qt::ControlModifier);
    CHECK(document.timeline().event(compass) == nullptr);
}

TEST_CASE("Timeline list: a time it does not read stays as typed, the event waits in the tray",
          "[timeline][list][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString compass = open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    TimelineIndex index;
    index.characters.append(
        TimelineIndex::Entry{.id = QStringLiteral("card-amara"),
                             .name = QStringLiteral("Amara"),
                             .color = QColor()});
    TimelineList list(document);
    list.setIndex(&index);

    list.applyEdit(compass, TimelineList::When, QStringLiteral("16 kwietnia 1931, wieczorem"));
    REQUIRE(open.event(compass).time.has_value());
    CHECK(open.event(compass).time->first == april14() + 2);
    CHECK(open.event(compass).time->part == StoryTime::Part::Evening);

    QString told;
    QObject::connect(&list, &TimelineList::told,
                     [&told](const QString& message, bool /*undoable*/) { told = message; });
    list.applyEdit(compass, TimelineList::When, QStringLiteral("rok później"));
    CHECK_FALSE(open.event(compass).time.has_value());
    CHECK(open.event(compass).timeText == QStringLiteral("rok później"));
    CHECK(told.contains(QStringLiteral("rok później")));
    document.undo();
    CHECK(open.event(compass).time.has_value());

    // The characters: a card by its name, else the name
    list.applyEdit(compass, TimelineList::Characters, QStringLiteral("amara, Ktoś"));
    CHECK(open.event(compass).characters ==
          QStringList{QStringLiteral("card-amara"), QStringLiteral("Ktoś")});
    CHECK(list.editText(compass, TimelineList::Characters) == QStringLiteral("Amara, Ktoś"));

    // Ctrl+Z in the list
    list.applyEdit(compass, TimelineList::Title, QStringLiteral("Kompas przy studni"));
    CHECK(open.event(compass).title == QStringLiteral("Kompas przy studni"));
    press(&list, Qt::Key_Z, Qt::ControlModifier);
    CHECK(open.event(compass).title == QStringLiteral("Kompas"));
}

TEST_CASE("Timeline book view: a chapter that goes back in time shows a flashback",
          "[timeline][book][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString start = open.add(QStringLiteral("Wyjazd z Kairu"), open.journey, april14());
    const QString oasis = open.add(QStringLiteral("Oaza"), open.journey, april14() + 30);
    const QString child =
        open.add(QStringLiteral("Dzieciństwo Selima"), open.well, april14() - 3650);
    open.add(QStringLiteral("Ktoś zasypuje źródło"), open.well, april14() + 10);
    const auto tell = [&document](const QString& id, const QString& chapter) {
        document.changeEvent(id, QStringLiteral("chapters"),
                             [&chapter](TimelineEvent& event) { event.chapters = {chapter}; });
    };
    tell(start, QStringLiteral("c1"));
    tell(oasis, QStringLiteral("c2"));
    tell(child, QStringLiteral("c3"));
    TimelineIndex index;
    index.chapters = {
        {.id = QStringLiteral("c1"), .name = QStringLiteral("Rozdział 1"), .color = QColor()},
        {.id = QStringLiteral("c2"), .name = QStringLiteral("Rozdział 2"), .color = QColor()},
        {.id = QStringLiteral("c3"), .name = QStringLiteral("Rozdział 3"), .color = QColor()}};
    TimelineBookView view(document);
    view.resize(1000, 500);
    view.setIndex(&index);

    REQUIRE(view.marks().size() == 3);
    CHECK_FALSE(view.marks().at(0).flashback);
    CHECK_FALSE(view.marks().at(1).flashback);
    CHECK(view.marks().at(2).id == child);
    CHECK(view.marks().at(2).flashback);
    CHECK(view.marks().at(0).from < view.marks().at(1).from);

    // The event the book does not tell is a chip under the drawing
    REQUIRE(view.chips().size() == 1);

    // The marks drawn, the flashback in a ring, the one selected with its title
    document.select(child);
    CHECK_FALSE(view.grab().toImage().isNull());
}

TEST_CASE("Timeline book view: the keys select the marks, add, delete, open and undo",
          "[timeline][book][gui]") {
    OpenTimeline open;
    TimelineDocument& document = open.document;
    const QString start = open.add(QStringLiteral("Wyjazd z Kairu"), open.journey, april14());
    const QString oasis = open.add(QStringLiteral("Oaza"), open.journey, april14() + 30);
    const QString child =
        open.add(QStringLiteral("Dzieciństwo Selima"), open.well, april14() - 3650);
    const auto tell = [&document](const QString& id, const QString& chapter) {
        document.changeEvent(id, QStringLiteral("chapters"),
                             [&chapter](TimelineEvent& event) { event.chapters = {chapter}; });
    };
    tell(start, QStringLiteral("c1"));
    tell(oasis, QStringLiteral("c2"));
    tell(child, QStringLiteral("c3"));
    TimelineIndex index;
    index.chapters = {
        {.id = QStringLiteral("c1"), .name = QStringLiteral("Rozdział 1"), .color = QColor()},
        {.id = QStringLiteral("c2"), .name = QStringLiteral("Rozdział 2"), .color = QColor()},
        {.id = QStringLiteral("c3"), .name = QStringLiteral("Rozdział 3"), .color = QColor()}};
    TimelineBookView view(document);
    view.resize(1000, 500);
    view.setIndex(&index);
    QStringList told;
    QObject::connect(&view, &TimelineBookView::told,
                     [&told](const QString& message, bool) { told.append(message); });
    int added = 0;
    int deleted = 0;
    QStringList events;
    QStringList chapters;
    QObject::connect(&view, &TimelineBookView::addRequested, [&added] { ++added; });
    QObject::connect(&view, &TimelineBookView::deleteRequested, [&deleted] { ++deleted; });
    QObject::connect(&view, &TimelineBookView::eventRequested,
                     [&events](const QString& id) { events.append(id); });
    QObject::connect(&view, &TimelineBookView::chapterRequested,
                     [&chapters](const QString& id) { chapters.append(id); });
    REQUIRE(view.marks().size() == 3);

    // Home and End go to the first and the last mark in time, the arrows from mark to mark
    press(&view, Qt::Key_Home);
    CHECK(document.selected() == child);
    press(&view, Qt::Key_End);
    CHECK(document.selected() == oasis);
    press(&view, Qt::Key_Left);
    CHECK(document.selected() == start);
    press(&view, Qt::Key_Right);
    CHECK(document.selected() == oasis);
    // Up and Down go to the nearest mark of the chapter above and below
    press(&view, Qt::Key_Up);
    CHECK(document.selected() == start);
    press(&view, Qt::Key_Down);
    CHECK(document.selected() == oasis);

    // Enter opens the event, Ctrl+Enter its chapter; Insert asks for a new event, Delete
    // deletes the one selected
    press(&view, Qt::Key_Return);
    CHECK(events == QStringList{oasis});
    press(&view, Qt::Key_Enter, Qt::ControlModifier);
    CHECK(chapters == QStringList{oasis});
    press(&view, Qt::Key_Insert);
    CHECK(added == 1);
    press(&view, Qt::Key_Delete);
    CHECK(deleted == 1);
    // Escape selects none: Enter and Delete have nothing to do
    press(&view, Qt::Key_Escape);
    CHECK(document.selected().isEmpty());
    press(&view, Qt::Key_Return);
    press(&view, Qt::Key_Delete);
    CHECK(events.size() == 1);
    CHECK(deleted == 1);

    // Ctrl+Z undoes the last change, Ctrl+Y and Ctrl+Shift+Z do it again
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(open.event(child).chapters.isEmpty());
    CHECK(told.last().startsWith(QStringLiteral("Undone: ")));
    press(&view, Qt::Key_Y, Qt::ControlModifier);
    CHECK(open.event(child).chapters == QStringList{QStringLiteral("c3")});
    CHECK(told.last().startsWith(QStringLiteral("Redone: ")));
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    press(&view, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(open.event(child).chapters == QStringList{QStringLiteral("c3")});
    // Z alone is not a command of the view
    press(&view, Qt::Key_Z);
    CHECK(open.event(child).chapters == QStringList{QStringLiteral("c3")});
}

TEST_CASE("Timeline in Polish: the list, its dates and Settings > Timelines",
          "[timeline][list][gui]") {
    const Polish polish;
    REQUIRE(polish.loaded());
    OpenTimeline open;
    open.add(QStringLiteral("Kompas"), open.journey, april14() + 2);
    TimelineList list(open.document);
    list.setLook(TimelineLook::current());
    REQUIRE(list.rowCount() == 1);
    CHECK(list.item(0, TimelineList::When)->text() == QStringLiteral("16 kwietnia 1931"));
    CHECK(list.horizontalHeaderItem(TimelineList::Title)->text() ==
          QStringLiteral("Wydarzenie"));
    CHECK(TimelineWords::trayName() == QStringLiteral("Bez miejsca na osi"));

    const TimelineSettingsPage page;
    const auto* scale = page.findChild<QComboBox*>(QStringLiteral("timelinesNewScale"));
    REQUIRE(scale != nullptr);
    CHECK(scale->itemText(0) == QStringLiteral("daty"));
}

TEST_CASE("Timeline module: the program finds its editor, its new files and its settings",
          "[timeline][module]") {
    // A picture of the tab in Polish, with KALAHARI_TIMELINE_SHOT_PL (see below)
    std::unique_ptr<Polish> polish;
    if (!qgetenv("KALAHARI_TIMELINE_SHOT_PL").isEmpty()) {
        polish = std::make_unique<Polish>();
    }
    kalahari::gui::registerAllIcons();  // the icons of the bar, in the picture
    registerTimelineModule();
    const std::shared_ptr<kalahari::core::IWindowEditorProvider> provider =
        kalahari::core::windowEditorProvider(QStringLiteral("timeline"));
    REQUIRE(provider != nullptr);
    CHECK(provider->fileSuffix() == QStringLiteral("ktl"));
    CHECK_FALSE(provider->settingsTitle().isEmpty());

    Timeline timeline;
    REQUIRE(timeline.fromJson(QJsonDocument::fromJson(provider->newFile()).object()));
    CHECK(timeline.threads().size() == 1);
    CHECK(timeline.events().isEmpty());
    CHECK(timeline.dayOne() > 0);
    CHECK(timeline.view() == TimelineLook::newView());

    const std::unique_ptr<QWidget> page(provider->createSettingsPage());
    CHECK(qobject_cast<kalahari::gui::SettingsPage*>(page.get()) != nullptr);

    // A timeline added to the Workshop gets its file from the module, and opens on its tab
    const QTemporaryDir dir;
    auto& book = kalahari::test::book();
    kalahari::core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    REQUIRE(book.createProject({.parentDir = dir.path(), .title = "Times", .author = "Anna",
                                .language = "pl", .typeId = "kalahari.novel"}));
    const kalahari::core::KindRef kind =
        kalahari::core::ProjectManager::installedBookTypes().findKind(
            QStringLiteral("kalahari.base"), QStringLiteral("timeline"));
    REQUIRE(kind);
    CHECK(kalahari::core::ProjectManager::canAdd(kind));
    const QString id = book.addElement(kind, "Czas akcji", kalahari::core::BookPlace::Workshop);
    REQUIRE_FALSE(id.isEmpty());
    const kalahari::core::ProjectElement* element = book.findElement(id);
    REQUIRE(element != nullptr);
    CHECK(element->file.endsWith(QStringLiteral(".ktl")));
    Timeline added;
    REQUIRE(added.load(book.filePathOf(*element)));

    const kalahari::core::WindowEditorContext context{.book = &book,
                                                      .commands = &kalahari::test::commands(),
                                                      .elementId = id,
                                                      .openSettings = {},
                                                      .openElement = {}};
    const std::unique_ptr<QWidget> tab(provider->createEditor(context, nullptr));
    auto* editor = qobject_cast<TimelineEditor*>(tab.get());
    REQUIRE(editor != nullptr);
    CHECK(editor->document().timeline().threads().size() == 1);
    CHECK(editor->axis() != nullptr);
    CHECK(editor->list() != nullptr);
    CHECK(editor->bookView() != nullptr);
    if (const QByteArray shot = qgetenv("KALAHARI_TIMELINE_SHOT"); !shot.isEmpty()) {
        // A picture of the tab, to look at it (not checked)

        TimelineDocument& document = editor->document();
        const QString journey = document.timeline().threads().constFirst().id;
        QString well;
        document.change(QStringLiteral("shot"), [&](Timeline& changed) {
            changed.setDayOne(april14());
            well = changed.addThread(QStringLiteral("Studnia"), QStringLiteral("2"));
            changed.addEvent(eventOf(QStringLiteral("Amara znajduje mapę"), journey, april14()));
            changed.addEvent(eventOf(QStringLiteral("Wyjazd z Kairu"), journey, april14() + 2));
            changed.addEvent(eventOf(QStringLiteral("Burza piaskowa"), journey, april14() + 5));
            changed.addEvent(eventOf(QStringLiteral("Kompas przy studni"), well, april14() + 3));
            changed.addEvent(
                eventOf(QStringLiteral("Ktoś zasypuje źródło"), well, april14() + 300));
            changed.addEvent(eventOf(QStringLiteral("Selim rysuje mapę"), QString(), {}));
            return true;
        });
        editor->resize(1100, 600);
        editor->show();
        QApplication::processEvents();
        const QString path = QString::fromLocal8Bit(shot);
        editor->grab().save(path);
        // The other views, beside it: "-1.png", "-2.png"
        int view = 0;
        for (QToolButton* button : editor->findChildren<QToolButton*>()) {
            if (const QString text = button->text();
                text == QStringLiteral("List") || text == QStringLiteral("Lista") ||
                text == QStringLiteral("Time and the Book") ||
                text == QStringLiteral("Czas i książka")) {
                button->click();
                for (int pass = 0; pass < 3; ++pass) {
                    QApplication::processEvents();  // The bar wraps again after a few passes
                }
                editor->grab().save(QString(path).replace(QStringLiteral(".png"),
                                                          QStringLiteral("-%1.png").arg(++view)));
            }
        }
    }
    REQUIRE(book.closeProject(false));
    kalahari::core::ExtensionPointRegistry::getInstance().unregisterPlugin("kalahari.timelines");
    CHECK(kalahari::core::windowEditorProvider(QStringLiteral("timeline")) == nullptr);
}

TEST_CASE("Timeline editor: the commands of its bar add, move, delete and undo events",
          "[timeline][editor][gui]") {
    const TimelineOfBook timelines;
    const std::unique_ptr<QWidget> tab = timelines.openTab();
    auto* editor = qobject_cast<TimelineEditor*>(tab.get());
    TimelineDocument& document = editor->document();
    using Command = TimelineEditor::Command;
    const auto command = [editor](Command which) { return editor->command(which); };
    const auto button = [editor](const char* name) {
        return editor->findChild<QToolButton*>(QString::fromLatin1(name));
    };

    // Without events: the axis says how to add one; only New Event can be given
    REQUIRE(document.timeline().events().isEmpty());
    CHECK_FALSE(TimelineAxisView::emptyHint().isEmpty());
    CHECK(command(Command::New)->isEnabled());
    for (const Command which : {Command::Edit, Command::Chapter, Command::Earlier, Command::Later,
                                Command::Delete, Command::Undo, Command::Redo}) {
        CHECK_FALSE(command(which)->isEnabled());
    }
    // The buttons: the main ones with their names, all with their keys in the tooltip
    REQUIRE(button("timelineNewEvent") != nullptr);
    CHECK(button("timelineNewEvent")->toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
    CHECK(button("timelineDeleteEvent")->toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
    CHECK(button("timelineUndo")->toolButtonStyle() == Qt::ToolButtonIconOnly);
    CHECK(command(Command::New)->toolTip() ==
          kalahari::gui::CardBar::withKeys(command(Command::New)->text(),
                                           QKeyCombination(Qt::Key_Insert)));
    CHECK(command(Command::Delete)->toolTip().endsWith(QLatin1Char(')')));
    CHECK_FALSE(command(Command::New)->icon().isNull());
    CHECK(button("timelineEarlier")->isVisible());

    // New Event: on the axis, its title typed in place
    command(Command::New)->trigger();
    REQUIRE(editor->axis()->isEditing());
    auto* title = editor->axis()->viewport()->findChild<QLineEdit*>();
    REQUIRE(title != nullptr);
    title->setText(QStringLiteral("Burza piaskowa"));
    press(title, Qt::Key_Return);
    REQUIRE(document.timeline().events().size() == 1);
    const QString storm = document.selected();
    REQUIRE(document.timeline().event(storm) != nullptr);
    CHECK(document.timeline().event(storm)->title == QStringLiteral("Burza piaskowa"));

    // The event selected: the commands that change it can be given
    for (const Command which : {Command::Edit, Command::Delete, Command::Undo}) {
        CHECK(command(which)->isEnabled());
    }
    CHECK_FALSE(command(Command::Chapter)->isEnabled());  // in no chapter yet

    // Without a time it waits in the tray: no steps in time
    CHECK_FALSE(document.timeline().event(storm)->time.has_value());
    CHECK_FALSE(command(Command::Later)->isEnabled());

    // Later: a step later on the axis; Undo and Redo
    document.changeEvent(storm, QStringLiteral("time"),
                         [](TimelineEvent& event) { event.time = StoryTime::day(april14()); });
    document.select(storm);
    REQUIRE(command(Command::Later)->isEnabled());
    command(Command::Later)->trigger();
    CHECK(document.timeline().event(storm)->time->first == april14() + 1);
    command(Command::Undo)->trigger();
    CHECK(document.timeline().event(storm)->time->first == april14());
    CHECK(command(Command::Redo)->isEnabled());
    command(Command::Redo)->trigger();
    CHECK(document.timeline().event(storm)->time->first == april14() + 1);
    CHECK(command(Command::LaneUp)->isEnabled());

    // Delete the Event, and Undo brings it back
    document.select(storm);
    command(Command::Delete)->trigger();
    CHECK(document.timeline().event(storm) == nullptr);
    command(Command::Undo)->trigger();
    CHECK(document.timeline().event(storm) != nullptr);

    // The list: no steps of the axis; New Event adds a row
    QToolButton* listButton = nullptr;
    QToolButton* bookButton = nullptr;
    for (QToolButton* each : editor->findChildren<QToolButton*>()) {
        if (each->text() == QStringLiteral("List")) {
            listButton = each;
        } else if (each->text() == QStringLiteral("Time and the Book")) {
            bookButton = each;
        }
    }
    REQUIRE(listButton != nullptr);
    REQUIRE(bookButton != nullptr);
    listButton->click();
    QApplication::processEvents();
    CHECK_FALSE(button("timelineEarlier")->isVisible());
    CHECK_FALSE(TimelineList::emptyHint().isEmpty());
    command(Command::New)->trigger();
    QApplication::processEvents();
    CHECK(document.timeline().events().size() == 2);
    command(Command::Undo)->trigger();
    QApplication::processEvents();
    CHECK(document.timeline().events().size() == 1);

    // The time and the book: a new event in the window "Event", gone when it is cancelled
    bookButton->click();
    QApplication::processEvents();
    bool asked = false;
    QTimer::singleShot(0, [&asked]() {
        if (auto* window = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            asked = true;
            window->reject();
        }
    });
    press(editor->bookView(), Qt::Key_Insert);
    CHECK(asked);
    CHECK(document.timeline().events().size() == 1);
    // Delete there deletes the event selected
    document.select(storm);
    press(editor->bookView(), Qt::Key_Delete);
    CHECK(document.timeline().event(storm) == nullptr);
    CHECK_FALSE(command(Command::Delete)->isEnabled());
}

TEST_CASE("Timeline editor: opens on the view of the settings, keeps the threads of the window, "
          "Undo of the bar under it",
          "[timeline][editor][gui]") {
    const TimelineOfBook timelines;
    auto& settings = kalahari::core::SettingsManager::getInstance();

    // Settings > Timelines > Open on: the axis, the list or the time and the book
    const auto openOn = [&settings, &timelines](const char* mode) {
        settings.set<std::string>(TimelineSettings::OPEN_ON, mode);
        return timelines.openTab();
    };
    const auto editorOf = [](const std::unique_ptr<QWidget>& tab) {
        return qobject_cast<TimelineEditor*>(tab.get());
    };
    CHECK(editorOf(openOn("list"))->list()->isVisible());
    CHECK(editorOf(openOn("book"))->bookView()->isVisible());
    const std::unique_ptr<QWidget> tab = openOn("axis");
    settings.set<std::string>(TimelineSettings::OPEN_ON, "last");
    TimelineEditor* editor = editorOf(tab);
    CHECK(editor->axis()->isVisible());
    const TimelineDocument& document = editor->document();

    // Day One and Threads: the thread of a new timeline renamed, one added; the new one
    // deleted, another added
    QStringList names;
    const auto saveThreads = [&names, editor](const std::function<void(QDialog*)>& edit) {
        QTimer::singleShot(0, [&edit]() {
            if (auto* window = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                edit(window);
                window->accept();
            }
        });
        editor->editTimeline();
        names.clear();
        for (const TimelineThread& thread : editor->document().timeline().threads()) {
            names.append(thread.name);
        }
    };
    const auto pressAdd = [](QDialog* window) {
        for (QPushButton* each : window->findChildren<QPushButton*>()) {
            if (each->text() == QStringLiteral("Add a Thread")) {
                each->click();
            }
        }
    };
    const auto threadsOf = [](QDialog* window) {
        return window->findChild<QTableWidget*>(QStringLiteral("timelineThreads"));
    };
    saveThreads([&pressAdd, &threadsOf](QDialog* window) {
        if (QTableWidget* threads = threadsOf(window); threads != nullptr) {
            threads->item(0, 0)->setText(QStringLiteral("Wyprawa"));
            pressAdd(window);
        }
    });
    const QStringList added = names;
    REQUIRE(added.size() == 2);
    CHECK(added.front() == QStringLiteral("Wyprawa"));
    CHECK(added.back() == QStringLiteral("New thread"));
    saveThreads([&pressAdd, &threadsOf](QDialog* window) {
        if (QTableWidget* threads = threadsOf(window); threads != nullptr) {
            threads->removeRow(threads->rowCount() - 1);
            pressAdd(window);
            threads->item(threads->rowCount() - 1, 0)->setText(QStringLiteral("Studnia"));
        }
    });
    CHECK(names.size() == added.size());
    CHECK(names.back() == QStringLiteral("Studnia"));

    // The bar under the timeline: its Undo undoes the change it tells of
    auto* bar = editor->findChild<kalahari::gui::InfoBar*>();
    REQUIRE(bar != nullptr);
    editor->tell(QStringLiteral("Saved the threads."), true);
    emit bar->actionClicked();
    QApplication::processEvents();
    CHECK(document.timeline().threads().size() == added.size());
    CHECK(document.timeline().threads().back().name == QStringLiteral("New thread"));
}

}  // namespace kalahari::timeline
