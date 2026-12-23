// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_plan_chronology_view.cpp
/// @brief The chronology of the Book Plan on its own: the cards painted and chosen with the keys
///        and the mouse, what the line under it says of each card, its commands on the cards
///        and on the events outside the text, its options, and the windows Card and Periods

#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/plan_chronology.h>
#include <kalahari/timeline/plan_chronology_layout.h>
#include <kalahari/timeline/plan_chronology_view.h>
#include <kalahari/timeline/story_time.h>
#include <kalahari/timeline/timeline.h>
#include <kalahari/timeline/timeline_look.h>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPoint>
#include <QPointF>
#include <QPushButton>
#include <QScrollBar>
#include <QString>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace gui = kalahari::gui;
namespace timeline = kalahari::timeline;
using gui::PlanChronologyCard;
using gui::PlanChronologyEdit;
using timeline::ChronologyItem;
using timeline::ChronologyLayout;
using timeline::PlanChronologyGrid;
using timeline::PlanChronologyView;
using timeline::TimelineView;
using Command = PlanChronologyView::Command;

namespace {

/// 14 April 1931, day one of the story
qint64 dayOne() {
    return timeline::CalendarDay{.year = 1931, .month = 4, .day = 14}.julianDay().value_or(0);
}

void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &event);
}

/// A card "Card <id>" told by @p pov at @p time
ChronologyItem itemOf(const QString& id, const QString& time, const QString& pov = QString()) {
    ChronologyItem item;
    item.id = id;
    item.number = id;
    item.title = QStringLiteral("Card %1").arg(id);
    item.pov = pov;
    item.timeText = time;
    item.time = ChronologyLayout::timeOf(time, dayOne(), {});
    return item;
}

timeline::ChronologyOptions optionsOf(TimelineView::Lanes lanes) {
    timeline::ChronologyOptions options;
    options.scale = TimelineView::Scale::Days;
    options.lanes = lanes;
    options.dayOne = dayOne();
    return options;
}

/// Where card @p item of @p grid is in its viewport
QPointF pointOf(const PlanChronologyGrid& grid, int item) {
    return grid.rectOf(item).center() - QPointF(grid.horizontalScrollBar()->value(),
                                                grid.verticalScrollBar()->value());
}

void mouse(PlanChronologyGrid& grid, QEvent::Type type, const QPointF& at,
           Qt::MouseButton button = Qt::LeftButton) {
    QWidget* viewport = grid.viewport();
    QMouseEvent event(type, at, viewport->mapToGlobal(at), button,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : button,
                      Qt::NoModifier);
    QApplication::sendEvent(viewport, &event);
}

void contextMenu(PlanChronologyGrid& grid, QContextMenuEvent::Reason reason, const QPoint& at) {
    QWidget* viewport = grid.viewport();
    QContextMenuEvent event(reason, at, viewport->mapToGlobal(at));
    QApplication::sendEvent(viewport, &event);
}

/// The window @p name shown now; nullptr: none
gui::dialogs::KalahariDialog* shownDialog(const QString& name) {
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        auto* dialog = qobject_cast<gui::dialogs::KalahariDialog*>(widget);
        if (dialog != nullptr && dialog->isVisible() && dialog->objectName() == name) {
            return dialog;
        }
    }
    return nullptr;
}

/// Run @p command; @p act does what the writer does in the window @p name it shows and closes it
/// @return Whether the window was shown
bool inWindow(const char* name, const std::function<void(gui::dialogs::KalahariDialog&)>& act,
              const std::function<void()>& command) {
    bool shown = false;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown, &act, name]() {
        gui::dialogs::KalahariDialog* dialog = shownDialog(QString::fromLatin1(name));
        if (dialog == nullptr) {
            return;
        }
        shown = true;
        act(*dialog);
    });
    timer.start();
    command();
    return shown;
}

QLineEdit* fieldOf(QWidget& dialog, const char* name) {
    auto* field = dialog.findChild<QLineEdit*>(QString::fromLatin1(name));
    REQUIRE(field != nullptr);
    return field;
}

/// Whether a note of window @p dialog begins with @p start
bool saysNote(const QWidget& dialog, const QString& start) {
    const QList<QLabel*> labels = dialog.findChildren<QLabel*>();
    return std::ranges::any_of(
        labels, [&start](const QLabel* label) { return label->text().startsWith(start); });
}

QPushButton* buttonOf(const QWidget& dialog, const QString& text) {
    const QList<QPushButton*> buttons = dialog.findChildren<QPushButton*>();
    const auto found = std::ranges::find_if(
        buttons, [&text](const QPushButton* button) { return button->text() == text; });
    REQUIRE(found != buttons.cend());
    return *found;
}

/// The texts of the menu that @p command opens, which is closed then
QStringList menuOf(const std::function<void()>& command) {
    QStringList texts;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&texts]() {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (menu == nullptr) {
            return;
        }
        for (const QAction* action : menu->actions()) {
            if (!action->isSeparator()) {
                texts << action->text();
            }
        }
        menu->close();
    });
    timer.start();
    command();
    return texts;
}

/// What the chronology told the board
struct Heard {
    QStringList opened;
    QList<std::pair<QString, PlanChronologyEdit>> edited;
    QList<QJsonObject> plans;
    QStringList undoTexts;
    QStringList messages;
    QList<QJsonObject> views;
    QStringList told;
    int undo = 0;
    int redo = 0;

    explicit Heard(PlanChronologyView& view) {
        QObject::connect(&view, &gui::PlanChronology::openRequested,
                         [this](const QString& id) { opened << id; });
        QObject::connect(&view, &gui::PlanChronology::cardEdited,
                         [this](const QString& id, const PlanChronologyEdit& edit) {
                             edited.append({id, edit});
                         });
        QObject::connect(&view, &gui::PlanChronology::planEdited,
                         [this](const QJsonObject& plan, const QString& undoText,
                                const QString& message) {
                             plans << plan;
                             undoTexts << undoText;
                             messages << message;
                         });
        QObject::connect(&view, &gui::PlanChronology::planViewChanged,
                         [this](const QJsonObject& plan) { views << plan; });
        QObject::connect(&view, &gui::PlanChronology::told,
                         [this](const QString& message) { told << message; });
        QObject::connect(&view, &gui::PlanChronology::undoRequested, [this]() { ++undo; });
        QObject::connect(&view, &gui::PlanChronology::redoRequested, [this]() { ++redo; });
    }
};

PlanChronologyCard cardOf(const QString& id, const QString& number, const QString& title,
                          const QString& time, const QString& pov = QString()) {
    PlanChronologyCard card;
    card.id = id;
    card.number = number;
    card.title = title;
    card.time = time;
    card.pov = pov;
    card.textTitle = title;
    return card;
}

/// A book of seven cards and a plan with three events outside the text: "Map drawn" on day 3,
/// "Rumours" "long ago" and "The trek" in the writer's period "Expedition", spring 1931
struct ShownChronology {
    PlanChronologyView view;
    Heard heard{view};
    QString map;
    QString rumours;
    QString trek;

    ShownChronology() {
        QList<PlanChronologyCard> cards{
            cardOf(QStringLiteral("t1"), QStringLiteral("1"), QStringLiteral("Chapter 1"),
                   QStringLiteral("Day 5"), QStringLiteral("Amara")),
            cardOf(QStringLiteral("t2:0"), QStringLiteral("2.1"), QStringLiteral("Dawn"),
                   QStringLiteral("Day 2"), QStringLiteral("Selim")),
            cardOf(QStringLiteral("t2:1"), QStringLiteral("2.2"), QStringLiteral("Night"),
                   QStringLiteral("Day 6"), QStringLiteral("Selim")),
            cardOf(QStringLiteral("t3"), QStringLiteral("3"), QStringLiteral("Return"),
                   QStringLiteral("April 1931")),
            cardOf(QStringLiteral("t4"), QStringLiteral("4"), QStringLiteral("Letters"),
                   QStringLiteral("someday")),
            cardOf(QStringLiteral("t5"), QStringLiteral("5"), QStringLiteral("Epilogue"),
                   QString()),
            cardOf(QStringLiteral("t6"), QStringLiteral("6"), QStringLiteral("Oasis"),
                   QStringLiteral("Day 7"), QStringLiteral("Amara")),
        };
        cards[0].place = QStringLiteral("Cairo");
        cards[1].place = QStringLiteral("Desert");
        cards[2].textTitle = QStringLiteral("The Storm");
        cards[2].textTime = true;
        cards[3].planned = true;

        timeline::Timeline plan;
        plan.setDayOne(dayOne());
        TimelineView shown;
        shown.scale = TimelineView::Scale::Days;
        shown.lanes = TimelineView::Lanes::Characters;
        plan.setView(shown);
        timeline::TimelineEvent drawn;
        drawn.title = QStringLiteral("Map drawn");
        drawn.characters = {QStringLiteral("Selim")};
        drawn.place = QStringLiteral("Cairo");
        drawn.color = QStringLiteral("2");
        plan.setTimeOf(drawn, QStringLiteral("Day 3"));
        map = plan.addEvent(drawn);
        timeline::TimelineEvent told;
        told.title = QStringLiteral("Rumours");
        plan.setTimeOf(told, QStringLiteral("long ago"));
        rumours = plan.addEvent(told);
        timeline::TimelineEvent walk;
        walk.title = QStringLiteral("The trek");
        plan.setTimeOf(walk, QStringLiteral("Expedition"));
        trek = plan.addEvent(walk);
        QJsonObject json = plan.toJson();
        const std::optional<timeline::StoryTime> spring =
            timeline::StoryTime::parse(QStringLiteral("spring 1931"), dayOne());
        REQUIRE(spring);
        json.insert(QStringLiteral("periods"),
                    timeline::PlanPeriod::toJson(
                        {timeline::PlanPeriod{.name = QStringLiteral("Expedition"), .time = *spring}}));

        view.setPlan(json);
        view.setCards(cards);
        view.resize(900, 640);
        view.show();
    }

    [[nodiscard]] static QString eventOf(const QString& id) {
        return QString::fromLatin1(gui::PlanChronology::EVENT_PREFIX) + id;
    }
    /// Event @p id of plan @p plan; nullopt: it has none
    [[nodiscard]] static std::optional<timeline::TimelineEvent> eventIn(const QJsonObject& plan,
                                                                        const QString& id) {
        timeline::Timeline read;
        REQUIRE(read.fromJson(plan));
        const timeline::TimelineEvent* event = read.event(id);
        return event != nullptr ? std::optional(*event) : std::nullopt;
    }
    void choose(const QString& id) { REQUIRE(view.setCurrentCard(id)); }
    void key(int pressed, Qt::KeyboardModifiers modifiers = Qt::NoModifier) const {
        press(view.grid(), pressed, modifiers);
    }
};

}  // namespace

TEST_CASE("Plan chronology grid: the cards painted and chosen with the keys and the mouse",
          "[timeline][chronology][gui]") {
    const timeline::TimelineLook look = timeline::TimelineLook::current();
    PlanChronologyGrid grid;
    grid.setUntimedTitle(QStringLiteral("Without a time of the action:"));
    grid.resize(420, 260);
    grid.show();
    // Without cards: nothing to choose, an empty window painted
    CHECK(grid.chronology() == nullptr);
    CHECK_FALSE(grid.grab().isNull());
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == -1);

    // Amara on day 5 twice and on day 40 in the plan; Selim on day 2 (told after day 5: a
    // flashback) and an event of his on day 1; a card without a point of view on day 3; two
    // cards without a time
    QList<ChronologyItem> items{
        itemOf(QStringLiteral("1"), QStringLiteral("Day 5"), QStringLiteral("Amara")),
        itemOf(QStringLiteral("2"), QStringLiteral("Day 2"), QStringLiteral("Selim")),
        itemOf(QStringLiteral("3"), QStringLiteral("Day 5"), QStringLiteral("Amara")),
        itemOf(QStringLiteral("4"), QStringLiteral("Day 40"), QStringLiteral("Amara")),
        itemOf(QStringLiteral("5"), QStringLiteral("Day 3")),
        itemOf(QStringLiteral("6"), QStringLiteral("someday"), QStringLiteral("Amara")),
        itemOf(QStringLiteral("7"), QString()),
        itemOf(QStringLiteral("event:e1"), QStringLiteral("Day 1"), QStringLiteral("Selim")),
    };
    items[0].color = look.paletteColor(QStringLiteral("1"));
    items[3].planned = true;
    items[7].outside = true;
    items[7].number.clear();
    const auto layout = std::make_shared<const ChronologyLayout>(
        items, optionsOf(TimelineView::Lanes::Characters));
    REQUIRE(layout->lanes().size() == 3);
    REQUIRE(layout->items().at(1).flashback);
    grid.setChronology(layout, look, QStringLiteral("Without a point of view"),
                       QStringLiteral("All cards"));
    CHECK(grid.chronology() == layout.get());
    QList<int> chosen;
    QObject::connect(&grid, &PlanChronologyGrid::currentChanged,
                     [&chosen, &grid]() { chosen << grid.current(); });
    QList<int> activated;
    QObject::connect(&grid, &PlanChronologyGrid::activated,
                     [&activated](int item) { activated << item; });
    QList<int> menus;
    QList<QPoint> menuPlaces;
    QObject::connect(&grid, &PlanChronologyGrid::menuRequested,
                     [&menus, &menuPlaces](int item, const QPoint& globalPos) {
                         menus << item;
                         menuPlaces << globalPos;
                     });
    CHECK_FALSE(grid.grab().isNull());

    // An arrow without a card chosen: the first card of the first band
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == 0);
    // Left and Right in the band, Home and End to its first and last card
    press(&grid, Qt::Key_Right);
    CHECK(grid.current() == 2);
    press(&grid, Qt::Key_Right);
    CHECK(grid.current() == 3);
    press(&grid, Qt::Key_Right);
    CHECK(grid.current() == 3);
    press(&grid, Qt::Key_Home);
    CHECK(grid.current() == 0);
    press(&grid, Qt::Key_End);
    CHECK(grid.current() == 3);
    press(&grid, Qt::Key_Left);
    CHECK(grid.current() == 2);
    CHECK(chosen == QList<int>{0, 2, 3, 0, 3, 2});
    // Up and Down in the column first, then to the nearest card of the band above or below
    press(&grid, Qt::Key_Up);
    CHECK(grid.current() == 0);
    press(&grid, Qt::Key_Up);
    CHECK(grid.current() == 0);
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == 2);
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == 1);
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == 4);
    press(&grid, Qt::Key_Down);
    CHECK(layout->laneOf(grid.current()) == -1);
    const int untimed = grid.current();
    press(&grid, Qt::Key_Down);
    CHECK(grid.current() == untimed);
    press(&grid, Qt::Key_Up);
    CHECK(grid.current() == 4);
    // Enter: the card; keys with Ctrl are not the grid's
    press(&grid, Qt::Key_Return);
    CHECK(activated == QList<int>{4});
    press(&grid, Qt::Key_Right, Qt::ControlModifier);
    CHECK(grid.current() == 4);
    press(&grid, Qt::Key_PageDown);
    CHECK(grid.current() == 4);

    // The window scrolls so that the card chosen shows, the painted cards with it
    grid.setCurrent(3);
    CHECK(grid.horizontalScrollBar()->value() > 0);
    CHECK_FALSE(grid.grab().isNull());
    // Back to the first column and the first band: the times and the names of the bands
    // stay beside them
    const auto margin = static_cast<int>(PlanChronologyGrid::PADDING);
    grid.setCurrent(7);
    CHECK(grid.horizontalScrollBar()->value() == margin);
    grid.setCurrent(6);
    CHECK(grid.verticalScrollBar()->value() > margin);
    grid.setCurrent(0);
    CHECK(grid.verticalScrollBar()->value() == margin);
    grid.setCurrent(static_cast<int>(items.size()));
    CHECK(grid.current() == -1);
    CHECK(grid.rectOf(-1).isNull());

    // The mouse: a click chooses, a double click opens, the right button gives the menu
    mouse(grid, QEvent::MouseButtonPress, pointOf(grid, 2));
    CHECK(grid.current() == 2);
    mouse(grid, QEvent::MouseButtonPress, pointOf(grid, 1), Qt::RightButton);
    CHECK(grid.current() == 1);
    const QPointF corner(4, 4);
    CHECK(grid.itemAt(corner) == -1);
    mouse(grid, QEvent::MouseButtonPress, corner);
    CHECK(grid.current() == 1);
    mouse(grid, QEvent::MouseButtonDblClick, pointOf(grid, 0));
    CHECK(grid.current() == 0);
    CHECK(activated == QList<int>{4, 0});
    mouse(grid, QEvent::MouseButtonDblClick, corner);
    CHECK(activated.size() == 2);
    contextMenu(grid, QContextMenuEvent::Mouse, pointOf(grid, 4).toPoint());
    CHECK(grid.current() == 4);
    contextMenu(grid, QContextMenuEvent::Mouse, corner.toPoint());
    // Shift+F10: the menu of the card chosen, under it; without one in the middle
    contextMenu(grid, QContextMenuEvent::Keyboard, QPoint());
    grid.setCurrent(-1);
    contextMenu(grid, QContextMenuEvent::Keyboard, QPoint());
    CHECK(menus == QList<int>{4, -1, 4, -1});
    CHECK(menuPlaces.at(3) == grid.viewport()->mapToGlobal(grid.viewport()->rect().center()));

    // One band of all cards
    grid.setChronology(
        std::make_shared<const ChronologyLayout>(items, optionsOf(TimelineView::Lanes::One)), look,
        QStringLiteral("Without a point of view"), QStringLiteral("All cards"));
    REQUIRE(grid.chronology()->lanes().size() == 1);
    CHECK(grid.chronology()->lanes().at(0).key == QStringLiteral("*"));
    CHECK_FALSE(grid.grab().isNull());

    // Only cards without a time: in rows as wide as the window; the card chosen goes with
    // the cards it is not among
    grid.setCurrent(7);
    grid.resize(300, 260);
    const QList<ChronologyItem> waiting{itemOf(QStringLiteral("a"), QString()),
                                        itemOf(QStringLiteral("b"), QString()),
                                        itemOf(QStringLiteral("c"), QString())};
    grid.setChronology(
        std::make_shared<const ChronologyLayout>(waiting,
                                                 optionsOf(TimelineView::Lanes::Characters)),
        look, QStringLiteral("Without a point of view"), QStringLiteral("All cards"));
    CHECK(grid.current() == -1);
    CHECK(grid.rectOf(1).top() > grid.rectOf(0).top());
    CHECK_FALSE(grid.grab().isNull());
}

TEST_CASE("Plan chronology view: what the line under the cards says and the commands offered",
          "[timeline][chronology][gui]") {
    ShownChronology shown;
    PlanChronologyView& view = shown.view;
    const timeline::ChronologyLayout* layout = view.grid()->chronology();
    REQUIRE(layout != nullptr);
    CHECK(layout->items().size() == 10);
    CHECK_FALSE(view.grab().isNull());

    // Nothing chosen
    CHECK_FALSE(view.setCurrentCard(QStringLiteral("none")));
    CHECK(view.currentCard().isEmpty());
    CHECK(view.hint().startsWith(QStringLiteral("The arrows choose a card")));
    CHECK_FALSE(view.command(Command::Edit)->isEnabled());
    CHECK(view.command(Command::NewEvent)->isEnabled());

    // Each kind of card
    shown.choose(ShownChronology::eventOf(shown.map));
    CHECK(view.currentCard() == ShownChronology::eventOf(shown.map));
    CHECK(view.hint() == QStringLiteral("“Map drawn”: an event outside the text – it happens, "
                                        "but the book does not tell it."));
    CHECK(view.command(Command::Delete)->text() == QStringLiteral("Delete the Event"));
    CHECK_FALSE(view.command(Command::Open)->isEnabled());
    shown.choose(QStringLiteral("t5"));
    CHECK(view.hint().startsWith(QStringLiteral("5 Epilogue: no time of the action. F2 gives it "
                                                "one, e.g. ")));
    CHECK_FALSE(view.command(Command::Delete)->isEnabled());
    CHECK_FALSE(view.command(Command::Later)->isEnabled());
    shown.choose(QStringLiteral("t4"));
    CHECK(view.hint() == QStringLiteral("4 Letters: the program does not read the time "
                                        "“someday”. F2 changes it; names of your own: "
                                        "Periods…."));
    shown.choose(QStringLiteral("t2:0"));
    CHECK(view.hint() == QStringLiteral("2.1 Dawn: Day 2 – a flashback: the book tells it after "
                                        "a scene that happens later."));
    shown.choose(QStringLiteral("t2:1"));
    CHECK(view.hint() == QStringLiteral("2.2 Night: Day 6 – the time of the text “The Storm”. "
                                        "F2 or Ctrl+Left and Ctrl+Right give the scene its "
                                        "own."));
    CHECK_FALSE(view.command(Command::Delete)->isEnabled());
    CHECK(view.command(Command::Earlier)->text() == QStringLiteral("A Day Earlier"));
    // A month: a step is a month
    shown.choose(QStringLiteral("t3"));
    CHECK(view.hint() == QStringLiteral("3 Return: April 1931, in the plan – no text yet."));
    CHECK(view.command(Command::Earlier)->text() == QStringLiteral("Earlier"));
    CHECK(view.command(Command::Later)->text() == QStringLiteral("Later"));
    CHECK_FALSE(view.command(Command::Open)->isEnabled());
    CHECK(view.command(Command::Delete)->isEnabled());
    shown.choose(QStringLiteral("t6"));
    CHECK(view.hint() == QStringLiteral("6 Oasis: Day 7."));
    CHECK(view.command(Command::Open)->isEnabled());
    CHECK(view.command(Command::Delete)->text() == QStringLiteral("Delete the Time of the Action"));

    // The menu of a card: its commands
    const QStringList texts = menuOf([&view]() {
        contextMenu(*view.grid(), QContextMenuEvent::Keyboard, QPoint());
    });
    CHECK(texts == QStringList{QStringLiteral("Open the Text"), QStringLiteral("Edit the Card..."),
                               QStringLiteral("A Day Earlier"), QStringLiteral("A Day Later"),
                               QStringLiteral("Delete the Time of the Action"),
                               QStringLiteral("New Event Outside the Text...")});
    CHECK(view.currentCard() == QStringLiteral("t6"));
    // A change of the colors keeps the card chosen
    QEvent palette(QEvent::PaletteChange);
    QApplication::sendEvent(&view, &palette);
    CHECK(view.currentCard() == QStringLiteral("t6"));

    // Undo and Redo go to the board; theirs are the keys, not the window's
    view.setUndoState(true, false);
    CHECK(view.command(Command::Undo)->isEnabled());
    CHECK_FALSE(view.command(Command::Redo)->isEnabled());
    QKeyEvent override(QEvent::ShortcutOverride, Qt::Key_Z, Qt::ControlModifier);
    override.ignore();
    QApplication::sendEvent(view.grid(), &override);
    CHECK(override.isAccepted());
    shown.key(Qt::Key_Z, Qt::ControlModifier);
    shown.key(Qt::Key_Y, Qt::ControlModifier);
    view.runCommand(Command::Count);
    CHECK(shown.heard.undo == 1);
    CHECK(shown.heard.redo == 1);

    // A book open to read: no changes
    view.setReadOnly(true);
    CHECK_FALSE(view.command(Command::NewEvent)->isEnabled());
    CHECK_FALSE(view.command(Command::Edit)->isEnabled());
    CHECK_FALSE(view.command(Command::Undo)->isEnabled());
    const auto rejecting = [](gui::dialogs::KalahariDialog& dialog) { dialog.reject(); };
    CHECK_FALSE(inWindow("planCardDialog", rejecting,
                         [&view]() { view.runCommand(Command::NewEvent); }));
    CHECK_FALSE(inWindow("planCardDialog", rejecting, [&view]() { view.runCommand(Command::Edit); }));
    auto* periods = view.findChild<QToolButton*>(QStringLiteral("planChronologyPeriods"));
    REQUIRE(periods != nullptr);
    CHECK_FALSE(periods->isEnabled());
    view.runCommand(Command::Later);
    view.runCommand(Command::Delete);
    CHECK(shown.heard.edited.isEmpty());
    view.setReadOnly(false);
    CHECK(view.command(Command::NewEvent)->isEnabled());
}

TEST_CASE("Plan chronology view: the cards of the book opened, moved in time and edited",
          "[timeline][chronology][gui]") {
    ShownChronology shown;
    PlanChronologyView& view = shown.view;
    Heard& heard = shown.heard;

    // Enter opens the text; a card in the plan has none yet
    shown.choose(QStringLiteral("t1"));
    shown.key(Qt::Key_Return);
    CHECK(heard.opened == QStringList{QStringLiteral("t1")});
    shown.choose(QStringLiteral("t3"));
    view.runCommand(Command::Open);
    CHECK(heard.opened.size() == 1);
    CHECK(heard.told == QStringList{QStringLiteral("“Return” is in the plan: Create the Chapter "
                                                   "File or Write the Scene on the board gives "
                                                   "it its text.")});

    // Ctrl+Right: a month later, as exactly as the time is known
    shown.key(Qt::Key_Right, Qt::ControlModifier);
    REQUIRE(heard.edited.size() == 1);
    CHECK(heard.edited.at(0).first == QStringLiteral("t3"));
    CHECK(heard.edited.at(0).second.time == QStringLiteral("May 1931"));
    CHECK(heard.edited.at(0).second.title == QStringLiteral("Return"));
    // Delete takes the time of the action of a card away; a card without one keeps it
    shown.choose(QStringLiteral("t6"));
    shown.key(Qt::Key_Delete);
    REQUIRE(heard.edited.size() == 2);
    CHECK(heard.edited.at(1).first == QStringLiteral("t6"));
    CHECK(heard.edited.at(1).second.time.isEmpty());
    CHECK(heard.edited.at(1).second.pov == QStringLiteral("Amara"));
    shown.choose(QStringLiteral("t5"));
    view.runCommand(Command::Delete);
    view.runCommand(Command::Later);
    CHECK(heard.edited.size() == 2);

    // F2: the window Card with what the card says; the note under When says what it reads
    shown.choose(QStringLiteral("t3"));
    CHECK(inWindow(
        "planCardDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            CHECK(fieldOf(dialog, "planCardTitle")->text() == QStringLiteral("Return"));
            CHECK(saysNote(dialog, QStringLiteral("Recognized: April 1931.")));
            QLineEdit* when = fieldOf(dialog, "planCardTime");
            when->setText(QString());
            CHECK(saysNote(dialog, QStringLiteral("No time – the card waits")));
            when->setText(QStringLiteral("someday"));
            CHECK(saysNote(dialog, QStringLiteral("Not recognized – the card waits")));
            when->setText(QStringLiteral("Day 9"));
            CHECK(saysNote(dialog, QStringLiteral("Recognized: 22 April 1931 – Day 9.")));
            fieldOf(dialog, "planCardPov")->setText(QStringLiteral("  Nadia "));
            fieldOf(dialog, "planCardPlace")->setText(QStringLiteral("Siwa"));
            auto* description =
                dialog.findChild<QPlainTextEdit*>(QStringLiteral("planCardDescription"));
            REQUIRE(description != nullptr);
            description->setPlainText(QStringLiteral("The way back. "));
            dialog.acceptButton()->click();
        },
        [&shown]() { shown.key(Qt::Key_F2); }));
    REQUIRE(heard.edited.size() == 3);
    const PlanChronologyEdit edit = heard.edited.at(2).second;
    CHECK(edit == PlanChronologyEdit{.title = QStringLiteral("Return"),
                                     .description = QStringLiteral("The way back."),
                                     .pov = QStringLiteral("Nadia"),
                                     .place = QStringLiteral("Siwa"),
                                     .time = QStringLiteral("Day 9")});
    // Saved without a change, or closed: nothing changes
    CHECK(inWindow(
        "planCardDialog",
        [](gui::dialogs::KalahariDialog& dialog) { dialog.acceptButton()->click(); },
        [&view]() { view.runCommand(Command::Edit); }));
    CHECK(inWindow(
        "planCardDialog", [](gui::dialogs::KalahariDialog& dialog) { dialog.reject(); },
        [&view]() { view.runCommand(Command::Edit); }));
    CHECK(heard.edited.size() == 3);
    CHECK(heard.plans.isEmpty());
}

TEST_CASE("Plan chronology view: the events outside the text added, moved, edited and deleted",
          "[timeline][chronology][gui]") {
    ShownChronology shown;
    PlanChronologyView& view = shown.view;
    Heard& heard = shown.heard;

    // Ctrl+Left: a day earlier, the date of day 2
    shown.choose(ShownChronology::eventOf(shown.map));
    shown.key(Qt::Key_Left, Qt::ControlModifier);
    REQUIRE(heard.plans.size() == 1);
    CHECK(heard.undoTexts.last() == QStringLiteral("moving the event “Map drawn”"));
    CHECK(heard.messages.last() == QStringLiteral("“Map drawn”: now 15 April 1931."));
    std::optional<timeline::TimelineEvent> event =
        ShownChronology::eventIn(heard.plans.last(), shown.map);
    REQUIRE(event);
    REQUIRE(event->time);
    CHECK(event->time->dayText(dayOne(), timeline::StoryTimeStyle{}) == QStringLiteral("Day 2"));
    CHECK(view.plan() == heard.plans.last());
    // An event in a period of the writer: a step of its time, a season
    shown.choose(ShownChronology::eventOf(shown.trek));
    shown.key(Qt::Key_Right, Qt::ControlModifier);
    REQUIRE(heard.plans.size() == 2);
    CHECK(heard.messages.last() == QStringLiteral("“The trek”: now summer 1931."));
    // A time the program does not read has no step
    shown.choose(ShownChronology::eventOf(shown.rumours));
    view.runCommand(Command::Earlier);
    CHECK(heard.plans.size() == 2);

    // A double click on an event: the window Event Outside the Text
    shown.choose(ShownChronology::eventOf(shown.map));
    PlanChronologyGrid& grid = *view.grid();
    const int index = grid.current();
    CHECK(inWindow(
        "planCardDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            CHECK(fieldOf(dialog, "planCardPov")->text() == QStringLiteral("Selim"));
            fieldOf(dialog, "planCardTitle")->setText(QStringLiteral("Map of the oasis"));
            fieldOf(dialog, "planCardPov")->setText(QString());
            fieldOf(dialog, "planCardPlace")->setText(QStringLiteral("Siwa"));
            fieldOf(dialog, "planCardTime")->setText(QStringLiteral("Day 4"));
            dialog.acceptButton()->click();
        },
        [&grid, index]() { mouse(grid, QEvent::MouseButtonDblClick, pointOf(grid, index)); }));
    REQUIRE(heard.plans.size() == 3);
    CHECK(heard.undoTexts.last() == QStringLiteral("change of the event “Map drawn”"));
    CHECK(heard.messages.last() == QStringLiteral("The event “Map of the oasis” changed."));
    event = ShownChronology::eventIn(heard.plans.last(), shown.map);
    REQUIRE(event);
    CHECK(event->title == QStringLiteral("Map of the oasis"));
    CHECK(event->characters.isEmpty());
    CHECK(event->place == QStringLiteral("Siwa"));

    // Insert: a new event at the time and in the band of the card chosen
    shown.choose(QStringLiteral("t1"));
    CHECK(inWindow(
        "planCardDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            CHECK(dialog.acceptButton()->text() == QStringLiteral("Add"));
            CHECK(fieldOf(dialog, "planCardTitle")->text() == QStringLiteral("New event"));
            CHECK(fieldOf(dialog, "planCardTime")->text() == QStringLiteral("Day 5"));
            CHECK(fieldOf(dialog, "planCardPov")->text() == QStringLiteral("Amara"));
            fieldOf(dialog, "planCardTitle")->setText(QString());
            dialog.acceptButton()->click();
        },
        [&shown]() { shown.key(Qt::Key_Insert); }));
    REQUIRE(heard.plans.size() == 4);
    CHECK(heard.undoTexts.last() == QStringLiteral("adding the event “New event”"));
    CHECK(heard.messages.last() ==
          QStringLiteral("Added the event outside the text “New event”."));
    CHECK(view.currentCard().startsWith(QLatin1String(gui::PlanChronology::EVENT_PREFIX)));
    // With the bands of the places: in the place of the card chosen
    auto* lanes = view.findChild<QComboBox*>(QStringLiteral("planChronologyLanes"));
    REQUIRE(lanes != nullptr);
    press(lanes, Qt::Key_Down);
    REQUIRE(heard.views.size() == 1);
    CHECK(lanes->currentIndex() == 1);
    shown.choose(QStringLiteral("t1"));
    CHECK(inWindow(
        "planCardDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            CHECK(fieldOf(dialog, "planCardPlace")->text() == QStringLiteral("Cairo"));
            CHECK(fieldOf(dialog, "planCardPov")->text().isEmpty());
            dialog.reject();
        },
        [&view]() { view.runCommand(Command::NewEvent); }));
    CHECK(heard.plans.size() == 4);

    // Delete: the event goes from the plan
    shown.choose(ShownChronology::eventOf(shown.rumours));
    shown.key(Qt::Key_Delete);
    REQUIRE(heard.plans.size() == 5);
    CHECK(heard.undoTexts.last() == QStringLiteral("deleting the event “Rumours”"));
    CHECK_FALSE(ShownChronology::eventIn(heard.plans.last(), shown.rumours).has_value());
}

TEST_CASE("Plan chronology view: the scale, the bands, the gaps and the window Periods",
          "[timeline][chronology][gui]") {
    ShownChronology shown;
    const PlanChronologyView& view = shown.view;
    Heard& heard = shown.heard;
    const auto viewOf = [&heard]() {
        timeline::Timeline read;
        REQUIRE(read.fromJson(heard.views.last()));
        return read.view();
    };

    // The scale and the gaps: how the chronology shows the plan, kept without a step of Undo
    auto* scale = view.findChild<QComboBox*>(QStringLiteral("planChronologyScale"));
    REQUIRE(scale != nullptr);
    press(scale, Qt::Key_Down);
    REQUIRE(heard.views.size() == 1);
    CHECK(viewOf().scale == TimelineView::Scale::Dates);
    auto* compress = view.findChild<QToolButton*>(QStringLiteral("planChronologyCompress"));
    REQUIRE(compress != nullptr);
    const bool compressed = compress->isChecked();
    compress->click();
    REQUIRE(heard.views.size() == 2);
    CHECK(viewOf().compress == !compressed);
    press(scale, Qt::Key_Down);
    CHECK(viewOf().scale == TimelineView::Scale::Order);
    CHECK_FALSE(compress->isEnabled());
    // The one band
    auto* lanes = view.findChild<QComboBox*>(QStringLiteral("planChronologyLanes"));
    REQUIRE(lanes != nullptr);
    press(lanes, Qt::Key_End);
    CHECK(viewOf().lanes == TimelineView::Lanes::One);
    CHECK(heard.plans.isEmpty());

    // Periods...: day one and the periods of the writer
    auto* periods = view.findChild<QToolButton*>(QStringLiteral("planChronologyPeriods"));
    REQUIRE(periods != nullptr);
    CHECK(inWindow(
        "planPeriodsDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            QLineEdit* day = fieldOf(dialog, "planDayOne");
            CHECK(day->text() == QStringLiteral("14 April 1931"));
            CHECK(saysNote(dialog, QStringLiteral("Recognized: 14 April 1931.")));
            auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("planPeriods"));
            REQUIRE(table != nullptr);
            REQUIRE(table->rowCount() == 1);
            CHECK(table->item(0, 0)->text() == QStringLiteral("Expedition"));
            CHECK(table->item(0, 1)->text() == QStringLiteral("spring 1931"));
            CHECK(saysNote(dialog, QStringLiteral("The time of a period is any time")));
            // Day one is one day
            day->setText(QStringLiteral("April 1931"));
            CHECK(saysNote(dialog, QStringLiteral("Day one is one day of the calendar")));
            day->setText(QStringLiteral("1 May 1931"));
            CHECK(saysNote(dialog, QStringLiteral("Recognized: 1 May 1931.")));
            // A period added, one the program does not read, one removed
            buttonOf(dialog, QStringLiteral("&Add Period"))->click();
            REQUIRE(table->rowCount() == 2);
            CHECK(table->item(1, 0)->text() == QStringLiteral("New period"));
            CHECK(table->item(1, 1)->text() == QStringLiteral("summer 1931"));
            table->item(1, 0)->setText(QStringLiteral("Return"));
            buttonOf(dialog, QStringLiteral("&Add Period"))->click();
            table->item(2, 0)->setText(QStringLiteral("Later"));
            table->item(2, 1)->setText(QStringLiteral("never"));
            CHECK(saysNote(dialog, QStringLiteral("The program does not read the time of the "
                                                  "periods: Later.")));
            table->setCurrentCell(0, 0);
            buttonOf(dialog, QStringLiteral("&Remove Period"))->click();
            CHECK(table->rowCount() == 2);
            dialog.acceptButton()->click();
        },
        [periods]() { periods->click(); }));
    REQUIRE(heard.plans.size() == 1);
    CHECK(heard.undoTexts.last() == QStringLiteral("change of the periods"));
    CHECK(heard.messages.last() == QStringLiteral("Day one and the periods changed."));
    timeline::Timeline read;
    REQUIRE(read.fromJson(heard.plans.last()));
    CHECK(read.dayOne() ==
          timeline::CalendarDay{.year = 1931, .month = 5, .day = 1}.julianDay().value_or(0));
    const QList<timeline::PlanPeriod> kept = timeline::PlanPeriod::fromJson(
        heard.plans.last().value(QStringLiteral("periods")).toArray());
    REQUIRE(kept.size() == 1);
    CHECK(kept.at(0).name == QStringLiteral("Return"));

    // Saved without a change, or closed: the plan stays
    CHECK(inWindow(
        "planPeriodsDialog",
        [](gui::dialogs::KalahariDialog& dialog) { dialog.acceptButton()->click(); },
        [periods]() { periods->click(); }));
    CHECK(inWindow(
        "planPeriodsDialog", [](gui::dialogs::KalahariDialog& dialog) { dialog.reject(); },
        [periods]() { periods->click(); }));
    CHECK(heard.plans.size() == 1);
    // Remove Period without a period chosen does nothing
    CHECK(inWindow(
        "planPeriodsDialog",
        [](gui::dialogs::KalahariDialog& dialog) {
            auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("planPeriods"));
            REQUIRE(table != nullptr);
            table->setCurrentCell(-1, -1);
            buttonOf(dialog, QStringLiteral("&Remove Period"))->click();
            CHECK(table->rowCount() == 1);
            dialog.reject();
        },
        [periods]() { periods->click(); }));
}
