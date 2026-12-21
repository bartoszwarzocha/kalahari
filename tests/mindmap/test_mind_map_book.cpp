// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_mind_map_book.cpp
/// @brief A mind map of a book: what the nodes of its cards, texts, scenes and threads show,
///        what the book offers to Add Node, the relations of two cards joined, changed and
///        deleted on the map, and the cards dragged from the Navigator

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_package.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/card_data.h>
#include <kalahari/core/card_relations.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/gui/avatar.h>
#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/dialogs/relation_dialog.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_content.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_picker.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/mindmap/registered_mind_maps.h"
#include "kalahari_tests/timeline/registered_timelines.h"

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLatin1StringView>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QObject>
#include <QPixmap>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <functional>
#include <optional>
#include <ranges>

namespace core = kalahari::core;
namespace mindmap = kalahari::mindmap;
namespace test = kalahari::test;
using mindmap::CatalogEntry;
using mindmap::LinkLine;
using mindmap::MindMapContent;
using mindmap::MindMapDocument;
using mindmap::MindMapNode;
using mindmap::MindMapView;
using mindmap::NodeContent;
using mindmap::NodeRows;
using mindmap::SocketKind;

namespace {

constexpr QLatin1StringView CHARACTER{"kalahari.base:character"};
constexpr QLatin1StringView LOCATION{"kalahari.base:location"};
constexpr QLatin1StringView ITEM{"kalahari.base:item"};

/// A card of kind @p kindId titled @p title in the Workshop of @p book
QString addCard(core::ProjectManager& book, const char* kindId, const QString& title,
                const QString& gender = QString()) {
    const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
        QStringLiteral("kalahari.base"), QString::fromLatin1(kindId));
    REQUIRE(kind);
    const QString id = book.addElement(kind, title, core::BookPlace::Workshop);
    REQUIRE_FALSE(id.isEmpty());
    if (!gender.isEmpty()) {
        REQUIRE(book.setCardValue(id, QStringLiteral("gender"), gender));
    }
    return id;
}

/// The relations card @p card has with card @p other
qsizetype relationsBetween(const core::ProjectManager& book, const QString& card,
                           const QString& other) {
    const QList<core::ShownRelation> relations = book.cardRelations().of(card);
    return std::ranges::count_if(relations, [&other](const core::ShownRelation& relation) {
        return relation.otherId == other;
    });
}

/// The book of the tests of this file: "Karawana" with its cards, its chapter of three scenes
/// and one more in its plan, and a timeline of two threads
struct CaravanBook {
    test::OpenNovel novel{QStringLiteral("Karawana")};
    core::ProjectManager& book = novel.pm;
    QString amara;
    QString selim;
    QString well;
    QString compass;
    QString timeline;

    CaravanBook() {
        amara = addCard(book, "character", QStringLiteral("Amara"), QStringLiteral("woman"));
        selim = addCard(book, "character", QStringLiteral("Selim"), QStringLiteral("man"));
        well = addCard(book, "location", QStringLiteral("Studnia"));
        compass = addCard(book, "item", QStringLiteral("Kompas"));
        REQUIRE(book.setCardValue(amara, QStringLiteral("role"), QStringLiteral("main")));
        REQUIRE(book.addRelation(amara, well, QStringLiteral("visits"), QString()));
        REQUIRE(book.addRelation(amara, compass, QStringLiteral("property"), QString()));
        // Amara's main portrait is put together from parts
        core::CardData data = book.findElement(amara)->card;
        core::CardPortrait portrait;
        portrait.avatar = kalahari::gui::Avatar::defaults();
        data.portraits.append(portrait);
        REQUIRE(book.setCard(amara, data));
        writeChapter();
        addTimeline();
    }

    /// The chapter: three scenes, the first two with their plots, and one in its plan
    void writeChapter() const {
        const QString chapter = novel.chapterId;
        book.setChapterContent(chapter, QStringLiteral("<kml><p>Karawana staje.</p>"
                                                       "<scene-break/><p>Noc przy studni.</p>"
                                                       "<scene-break/><p>Świt.</p></kml>"));
        REQUIRE(book.saveChapterContent(chapter));
        core::ScenePlot evening;
        evening.title = QStringLiteral("Wieczór");
        evening.description = QStringLiteral("Karawana staje przy studni.");
        evening.pov = QStringLiteral("Amara");
        evening.place = QStringLiteral("Pustynia");
        evening.time = QStringLiteral("Dzień 1");
        REQUIRE(book.setScenePlot(chapter, 0, evening));
        core::ScenePlot night;
        night.title = QStringLiteral("Noc");
        night.status = QStringLiteral("revision");
        REQUIRE(book.setScenePlot(chapter, 1, night));
        core::ElementPlot plot = book.findElement(chapter)->plot;
        core::PlannedScene back;
        back.plot.description = QStringLiteral("Powrót do Kairu.");
        back.after = 3;
        plot.planned.append(back);
        plot.pov = QStringLiteral("Selim");
        REQUIRE(book.setPlot(chapter, QStringLiteral("Burza nadchodzi."), plot));
    }

    /// A timeline of the Workshop with two threads: "Wyprawa" of two events, "Studnia" of one
    void addTimeline() {
        const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
            QStringLiteral("kalahari.base"), QStringLiteral("timeline"));
        REQUIRE(kind);
        timeline = book.addElement(kind, QStringLiteral("Czas akcji"), core::BookPlace::Workshop);
        REQUIRE_FALSE(timeline.isEmpty());
        QJsonObject json;
        json.insert(QStringLiteral("threads"),
                    QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("t1")},
                                           {QStringLiteral("name"), QStringLiteral("Wyprawa")}},
                               QJsonObject{{QStringLiteral("id"), QStringLiteral("t2")},
                                           {QStringLiteral("name"), QStringLiteral("Studnia")}}});
        json.insert(QStringLiteral("events"),
                    QJsonArray{QJsonObject{{QStringLiteral("thread"), QStringLiteral("t1")}},
                               QJsonObject{{QStringLiteral("thread"), QStringLiteral("t1")}},
                               QJsonObject{{QStringLiteral("thread"), QStringLiteral("t2")}}});
        QFile file(book.filePathOf(*book.findElement(timeline)));
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(file.write(QJsonDocument(json).toJson()) > 0);
    }
};

/// A node of @p kind about element @p link, as a map has it
MindMapNode nodeOf(const QString& kind, const QString& link) {
    MindMapNode node;
    node.id = QStringLiteral("n2");
    node.kind = kind;
    node.link = link;
    return node;
}

/// The row @p id of @p content; nullopt: it does not show it
std::optional<mindmap::NodeRow> rowOf(const NodeContent& content, const QString& id) {
    const auto row = std::ranges::find_if(
        content.rows, [&id](const mindmap::NodeRow& each) { return each.id == id; });
    if (row == content.rows.cend()) {
        return std::nullopt;
    }
    return *row;
}

/// The value of row @p id of @p content; empty: none
QString valueOf(const NodeContent& content, const char* id) {
    const std::optional<mindmap::NodeRow> row = rowOf(content, QString::fromLatin1(id));
    return row ? row->value : QString();
}

/// The entry of @p catalog titled @p title
CatalogEntry entryOf(const QList<CatalogEntry>& catalog, const QString& title) {
    const auto entry = std::ranges::find_if(
        catalog, [&title](const CatalogEntry& each) { return each.title == title; });
    REQUIRE(entry != catalog.cend());
    return *entry;
}

/// Answer the next window shown with @p answer
void whenShown(const std::function<void(QDialog&)>& answer) {
    auto* timer = new QTimer();
    timer->setInterval(10);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, answer]() {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            timer->stop();
            timer->deleteLater();
            answer(*dialog);
        }
    });
    timer->start();
}

/// Choose relation @p relationId in the window Relation and press its button
void chooseRelation(QDialog& dialog, const QString& relationId) {
    auto* window = qobject_cast<kalahari::gui::dialogs::RelationDialog*>(&dialog);
    REQUIRE(window != nullptr);
    window->setCurrentRelation(relationId);
    REQUIRE(window->acceptButton()->isEnabled());
    window->acceptButton()->click();
}

/// A drag of the left button from @p from to @p to over @p widget
void drag(QWidget* widget, const QPointF& from, const QPointF& to) {
    const auto send = [widget](QEvent::Type type, const QPointF& at, Qt::MouseButton button,
                               Qt::MouseButtons buttons) {
        QMouseEvent event(type, at, widget->mapToGlobal(at), button, buttons, Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    const QPointF step(QApplication::startDragDistance() + 2.0, 0.0);
    send(QEvent::MouseMove, from + step, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
}

/// A map of the book open in a view, its messages kept
struct BookMap {
    QTemporaryDir dir;
    MindMapDocument document{dir.filePath(QStringLiteral("map.kmap"))};
    MindMapContent content;
    MindMapView view;
    QStringList told;

    explicit BookMap(core::ProjectManager& book)
        : content(&book), view(document, content, &book) {
        document.load();
        view.setMapTitle(QStringLiteral("Karawana"));
        view.resize(1400, 900);
        view.show();
        QApplication::processEvents();
        QObject::connect(&view, &MindMapView::told,
                         [this](const QString& message, bool) { told.append(message); });
    }

    /// The node of card @p card, added at @p offset from the main topic
    QString addCard(const core::ProjectManager& book, const QString& card, const QPointF& offset) {
        const core::ProjectElement* element = book.findElement(card);
        REQUIRE(element != nullptr);
        CatalogEntry entry;
        entry.kind = QString::fromLatin1(MindMapNode::ELEMENT_KIND);
        entry.elementId = card;
        entry.title = element->title;
        entry.color = content.colorOf(*element);
        const QPointF origin = document.map().node(document.map().root())->place.value();
        const QString id = document.addEntry(entry, origin + offset);
        REQUIRE_FALSE(id.isEmpty());
        return id;
    }

    /// The socket of node @p node for the links of @p kind with the cards of kind @p otherKind
    [[nodiscard]] mindmap::SocketBox socketOf(const QString& node, SocketKind kind,
                                              const QString& otherKind) const {
        const mindmap::NodeBox* box = view.scene()->box(node);
        REQUIRE(box != nullptr);
        const auto socket =
            std::ranges::find_if(box->sockets, [kind, &otherKind](const mindmap::SocketBox& each) {
                return each.kind == kind && each.otherKind == otherKind;
            });
        REQUIRE(socket != box->sockets.cend());
        return *socket;
    }

    /// The point of the view of socket @p socket
    [[nodiscard]] QPointF at(const mindmap::SocketBox& socket) const {
        return view.toView(socket.centre);
    }

    /// The line of the relation drawn between nodes @p from and @p to
    [[nodiscard]] std::optional<LinkLine> relationLine(const QString& from,
                                                       const QString& to) const {
        const QList<LinkLine>& links = view.scene()->links();
        const auto line = std::ranges::find_if(links, [&from, &to](const LinkLine& each) {
            return each.type == LinkLine::Type::Relation &&
                   ((each.from == from && each.to == to) || (each.from == to && each.to == from));
        });
        if (line == links.cend()) {
            return std::nullopt;
        }
        return *line;
    }

    /// The window over the map that picks
    [[nodiscard]] mindmap::MindMapPicker* picker() const {
        // The newest of those shown: the children come in the order they were made
        const QList<mindmap::MindMapPicker*> pickers = view.findChildren<mindmap::MindMapPicker*>();
        const auto newestFirst = pickers | std::views::reverse;
        const auto shown = std::ranges::find_if(
            newestFirst, [](const mindmap::MindMapPicker* each) { return each->isVisible(); });
        return shown != newestFirst.end() ? *shown : nullptr;
    }

    /// The texts of the items of the window over the map
    [[nodiscard]] QStringList pickerTexts() const {
        QStringList texts;
        const mindmap::MindMapPicker* shown = picker();
        REQUIRE(shown != nullptr);
        for (int row = 0; row < shown->list()->count(); ++row) {
            texts.append(shown->list()->item(row)->text());
        }
        return texts;
    }

    /// Pick the item @p text of the window over the map
    void pick(const QString& text) const {
        mindmap::MindMapPicker* shown = picker();
        REQUIRE(shown != nullptr);
        const QList<QListWidgetItem*> items = shown->list()->findItems(text, Qt::MatchExactly);
        REQUIRE(items.size() == 1);
        shown->pickRow(shown->list()->row(items.first()));
    }

    /// Trigger the action with text @p text of the menu the view fills now
    void trigger(const QString& text) {
        QMenu menu;
        view.fillMenu(menu);
        const QList<QAction*> actions = menu.findChildren<QAction*>();
        const auto action = std::ranges::find_if(
            actions, [&text](const QAction* each) { return each->text() == text; });
        REQUIRE(action != actions.cend());
        (*action)->trigger();
    }

    /// The last message under the map
    [[nodiscard]] QString last() const { return told.isEmpty() ? QString() : told.last(); }
};

/// A key press sent to the view
void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &event);
}

}  // namespace

TEST_CASE("Mind map content: what the nodes of the cards, the texts, the scenes and the threads "
          "show",
          "[mindmap][content][gui]") {
    const test::RegisteredMindMaps mindMaps;
    const test::RegisteredTimelines timelines;
    CaravanBook caravan;
    core::ProjectManager& book = caravan.book;
    const QString chapter = caravan.novel.chapterId;
    const MindMapContent content(&book);
    const mindmap::MindMapLook look;
    const mindmap::MindMap map;

    // The kinds of the cards
    CHECK(content.cardKindOf(caravan.amara) == CHARACTER);
    CHECK(content.cardKindOf(chapter).isEmpty());
    CHECK(content.cardKinds().contains(LOCATION));

    // A card: the field in its subtitle and the rows of its relations with each kind
    const MindMapNode card = nodeOf(QString::fromLatin1(MindMapNode::ELEMENT_KIND), caravan.amara);
    const NodeContent amara = content.contentOf(map, card, QString(), look);
    CHECK(amara.title == QStringLiteral("Amara"));
    CHECK(amara.cardKind == CHARACTER);
    CHECK(amara.color == mindmap::NodeColor::Character);
    CHECK(amara.elementId == caravan.amara);
    CHECK(rowOf(amara, NodeRows::relationsRow(CHARACTER, LOCATION, QString())).has_value());
    CHECK(rowOf(amara, NodeRows::relationsRow(CHARACTER, ITEM, QString())).has_value());
    const QList<mindmap::RowChoice> cardChoices = content.rowChoices(card);
    CHECK(std::ranges::any_of(cardChoices, [](const mindmap::RowChoice& choice) {
        return choice.id == QLatin1String(NodeRows::DESCRIPTION);
    }));
    // Her main portrait, put together from parts, is her picture
    CHECK_FALSE(amara.image.isNull());
    MindMapNode withoutPicture = card;
    withoutPicture.image = QString::fromLatin1(MindMapNode::NO_IMAGE);
    CHECK(content.contentOf(map, withoutPicture, QString(), look).image.isNull());
    // Her short description, when the writer chose that row
    REQUIRE(book.setDescription(caravan.amara, QStringLiteral("Córka przewodnika.")));
    MindMapNode described = card;
    described.rows = QStringList{QString::fromLatin1(NodeRows::DESCRIPTION)};
    CHECK(valueOf(content.contentOf(map, described, QString(), look), NodeRows::DESCRIPTION) ==
          QStringLiteral("Córka przewodnika."));

    // A text: its state and its words; its other rows when the writer chose them
    const MindMapNode text = nodeOf(QString::fromLatin1(MindMapNode::ELEMENT_KIND), chapter);
    const NodeContent storm = content.contentOf(map, text, QString(), look);
    CHECK(storm.color == mindmap::NodeColor::Text);
    CHECK(valueOf(storm, NodeRows::STATUS) == QStringLiteral("Draft"));
    CHECK(valueOf(storm, NodeRows::WORDS) == QString::number(book.wordCount(chapter)));
    CHECK(content.defaultRows(text) ==
          (QStringList{QString::fromLatin1(NodeRows::STATUS), QString::fromLatin1(NodeRows::WORDS)}));
    CHECK(content.rowChoices(text).size() == 6);
    MindMapNode allRows = text;
    allRows.rows = QStringList{QString::fromLatin1(NodeRows::POV), QString::fromLatin1(NodeRows::PLACE),
                               QString::fromLatin1(NodeRows::TIME),
                               QString::fromLatin1(NodeRows::DESCRIPTION),
                               QStringLiteral("unknown")};
    const NodeContent fullText = content.contentOf(map, allRows, QString(), look);
    CHECK(valueOf(fullText, NodeRows::POV) == QStringLiteral("Selim"));
    CHECK(valueOf(fullText, NodeRows::DESCRIPTION) == QStringLiteral("Burza nadchodzi."));
    CHECK(fullText.rows.size() == 4);  // The time says nothing, but shows; the unknown row not

    // A scene: its title, its description, its point of view and place; its state and words
    MindMapNode scene = nodeOf(QString::fromLatin1(MindMapNode::SCENE_KIND), chapter);
    scene.scene = 0;
    const NodeContent evening = content.contentOf(map, scene, QString(), look);
    CHECK(evening.title == QStringLiteral("Wieczór"));
    CHECK(evening.kindName == QStringLiteral("Scene"));
    CHECK(evening.color == mindmap::NodeColor::Scene);
    CHECK(valueOf(evening, NodeRows::DESCRIPTION) == QStringLiteral("Karawana staje przy studni."));
    CHECK(valueOf(evening, NodeRows::POV) == QStringLiteral("Amara"));
    CHECK(valueOf(evening, NodeRows::PLACE) == QStringLiteral("Pustynia"));
    scene.rows = QStringList{QString::fromLatin1(NodeRows::TIME),
                             QString::fromLatin1(NodeRows::STATUS),
                             QString::fromLatin1(NodeRows::WORDS), QStringLiteral("unknown")};
    const NodeContent eveningMore = content.contentOf(map, scene, QString(), look);
    CHECK(valueOf(eveningMore, NodeRows::TIME) == QStringLiteral("Dzień 1"));
    CHECK(valueOf(eveningMore, NodeRows::STATUS) == QStringLiteral("Draft"));
    CHECK(valueOf(eveningMore, NodeRows::WORDS) == QStringLiteral("2"));
    scene.scene = 1;
    CHECK(content.contentOf(map, scene, QString(), look).title == QStringLiteral("Noc"));
    CHECK(valueOf(content.contentOf(map, scene, QString(), look), NodeRows::STATUS) ==
          QStringLiteral("Revision"));
    scene.scene = 2;
    scene.rows.reset();
    const NodeContent dawn = content.contentOf(map, scene, QString(), look);
    CHECK(dawn.title == QStringLiteral("Scene 3"));
    CHECK_FALSE(rowOf(dawn, QString::fromLatin1(NodeRows::DESCRIPTION)).has_value());
    // A scene of the plan: in the plan, with no title of its own
    MindMapNode planned = nodeOf(QString::fromLatin1(MindMapNode::SCENE_KIND), chapter);
    planned.scene = 0;
    planned.planned = true;
    planned.rows = QStringList{QString::fromLatin1(NodeRows::STATUS),
                               QString::fromLatin1(NodeRows::DESCRIPTION)};
    const NodeContent back = content.contentOf(map, planned, QString(), look);
    CHECK(back.title == QStringLiteral("Planned scene 1"));
    CHECK(valueOf(back, NodeRows::STATUS) == QStringLiteral("In the plan"));
    CHECK(valueOf(back, NodeRows::DESCRIPTION) == QStringLiteral("Powrót do Kairu."));
    // A scene the text has not any more
    scene.scene = 7;
    CHECK(content.contentOf(map, scene, QString(), look).missing);
    planned.scene = 4;
    CHECK(content.contentOf(map, planned, QString(), look).missing);
    CHECK(content.rowChoices(scene).size() == 6);
    CHECK(content.defaultRows(scene).size() == 3);

    // A thread of a timeline: its events; a thread the timeline has not any more
    MindMapNode thread = nodeOf(QString::fromLatin1(MindMapNode::THREAD_KIND), caravan.timeline);
    thread.thread = QStringLiteral("t1");
    const NodeContent journey = content.contentOf(map, thread, QString(), look);
    CHECK(journey.title == QStringLiteral("Wyprawa"));
    CHECK(journey.kindName == QStringLiteral("Thread"));
    CHECK(valueOf(journey, NodeRows::EVENTS) == QStringLiteral("2"));
    CHECK(content.rowChoices(thread).size() == 1);
    CHECK(content.defaultRows(thread) == QStringList{QString::fromLatin1(NodeRows::EVENTS)});
    thread.thread = QStringLiteral("t9");
    const NodeContent lost = content.contentOf(map, thread, QString(), look);
    CHECK(lost.title == QStringLiteral("(deleted thread)"));
    CHECK(lost.missing);

    // A node of the writer about an element; an element the book has not any more
    MindMapNode idea = nodeOf(QString::fromLatin1(MindMapNode::IDEA_KIND), caravan.well);
    CHECK(valueOf(content.contentOf(map, idea, QString(), look), NodeRows::LINK) ==
          QStringLiteral("Studnia"));
    idea.link = QStringLiteral("gone");
    CHECK(valueOf(content.contentOf(map, idea, QString(), look), NodeRows::LINK) ==
          QStringLiteral("(deleted element)"));
    const MindMapNode gone = nodeOf(QString::fromLatin1(MindMapNode::ELEMENT_KIND),
                                    QStringLiteral("gone"));
    const NodeContent missing = content.contentOf(map, gone, QString(), look);
    CHECK(missing.missing);
    CHECK(missing.title == QStringLiteral("(deleted element)"));
    CHECK(content.rowChoices(gone).isEmpty());
    CHECK(content.defaultRows(gone).isEmpty());

    // The relations two cards can have: those of the family and the others apart
    const QList<core::RelationInfo> family =
        content.relationChoices(caravan.amara, caravan.selim, SocketKind::Family);
    const QList<core::RelationInfo> others =
        content.relationChoices(caravan.amara, caravan.selim, SocketKind::Relations);
    CHECK(std::ranges::any_of(family, [](const core::RelationInfo& info) {
        return info.id == QLatin1String("parent");
    }));
    CHECK(std::ranges::none_of(family, [](const core::RelationInfo& info) {
        return info.id == QLatin1String("friend");
    }));
    CHECK(std::ranges::any_of(others, [](const core::RelationInfo& info) {
        return info.id == QLatin1String("friend");
    }));
    CHECK(content.relationChoices(caravan.amara, QStringLiteral("gone"), SocketKind::Family)
              .isEmpty());

    // What the book offers to Add Node: the cards by kind, the texts, the scenes written and
    // planned, the threads
    const QList<CatalogEntry> catalog = content.catalog();
    CHECK(entryOf(catalog, QStringLiteral("Amara")).color == mindmap::NodeColor::Character);
    CHECK(entryOf(catalog, QStringLiteral("Studnia")).color == mindmap::NodeColor::Place);
    CHECK(entryOf(catalog, QStringLiteral("Kompas")).color == mindmap::NodeColor::Item);
    const CatalogEntry chapterEntry = entryOf(catalog, QStringLiteral("The Storm"));
    CHECK(chapterEntry.group == QStringLiteral("Texts"));
    const CatalogEntry night = entryOf(catalog, QStringLiteral("The Storm › Noc"));
    CHECK(night.kind == QLatin1String(MindMapNode::SCENE_KIND));
    CHECK(night.scene == 1);
    CHECK(night.group == QStringLiteral("Scenes"));
    CHECK(entryOf(catalog, QStringLiteral("The Storm › Scene 3")).scene == 2);
    CHECK(entryOf(catalog, QStringLiteral("The Storm › Planned scene 1")).planned);
    const CatalogEntry journeyEntry = entryOf(catalog, QStringLiteral("Czas akcji › Wyprawa"));
    CHECK(journeyEntry.kind == QLatin1String(MindMapNode::THREAD_KIND));
    CHECK(journeyEntry.thread == QStringLiteral("t1"));
    CHECK(journeyEntry.group == QStringLiteral("Threads"));
    CHECK(entryOf(catalog, QStringLiteral("Czas akcji › Studnia")).thread == QStringLiteral("t2"));
}

TEST_CASE("Mind map view: the relations of two cards joined on the map, changed and deleted",
          "[mindmap][view][gui]") {
    const test::RegisteredMindMaps mindMaps;
    const test::RegisteredTimelines timelines;
    CaravanBook caravan;
    core::ProjectManager& book = caravan.book;
    BookMap shown(book);
    MindMapView& view = shown.view;
    MindMapDocument& document = shown.document;
    const QString amara = shown.addCard(book, caravan.amara, QPointF(0, 260));
    const QString selim = shown.addCard(book, caravan.selim, QPointF(520, 260));
    const QString well = shown.addCard(book, caravan.well, QPointF(0, 640));
    view.resetZoom();
    view.finishAnimations();
    view.showAll(false);
    // Amara visits the well: the relation is drawn between their nodes
    CHECK(shown.relationLine(amara, well).has_value());

    // A card node selected: the line under the map says what it is
    document.select(amara);
    CHECK(view.hint().startsWith(QStringLiteral("Amara: a node of a Workshop card")));
    // Ctrl+Enter opens the card
    QStringList opened;
    QObject::connect(&view, &MindMapView::openElementRequested,
                     [&opened](const QString& id) { opened.append(id); });
    press(&view, Qt::Key_Return, Qt::ControlModifier);
    CHECK(opened == QStringList{caravan.amara});
    {
        QMenu menu;
        view.fillMenu(menu);
        const QList<QAction*> actions = menu.findChildren<QAction*>();
        CHECK(std::ranges::any_of(actions, [](const QAction* action) {
            return action->text() == QStringLiteral("Open the Element");
        }));
    }

    // From the socket of Amara's family to Selim's: the relations of a family to pick
    const qsizetype before = relationsBetween(book, caravan.amara, caravan.selim);
    drag(&view, shown.at(shown.socketOf(amara, SocketKind::Family, CHARACTER)),
         shown.at(shown.socketOf(selim, SocketKind::Family, CHARACTER)));
    REQUIRE(shown.picker() != nullptr);
    const QStringList choices = shown.pickerTexts();
    CHECK(choices.first() == QStringLiteral("Family"));
    CHECK(choices.last() == QStringLiteral("Other relation…"));
    mindmap::MindMapPicker* picker = shown.picker();
    picker->pickRow(picker->list()->currentRow());
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);
    CHECK(shown.last() == QStringLiteral("The relation is saved on the cards: Amara and Selim."));
    REQUIRE(shown.relationLine(amara, selim).has_value());
    // Undo takes it from the cards, Redo gives it back
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before);
    press(&view, Qt::Key_Y, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);

    // The relation selected by a click on its line: what the line under the map says, its menu
    const std::optional<LinkLine> line = shown.relationLine(amara, selim);
    REQUIRE(line.has_value());
    const QPointF middle = view.toView(line->path.pointAtPercent(0.5));
    QMouseEvent down(QEvent::MouseButtonPress, middle, view.mapToGlobal(middle), Qt::LeftButton,
                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &down);
    QMouseEvent up(QEvent::MouseButtonRelease, middle, view.mapToGlobal(middle), Qt::LeftButton,
                   Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &up);
    REQUIRE(view.selectedLink().has_value());
    CHECK(view.selectedLink()->type == LinkLine::Type::Relation);
    CHECK(view.hint().startsWith(QStringLiteral("Link: family")));

    // Change: the window Relation, another relation chosen; Undo brings back the first one
    whenShown([](QDialog& dialog) { chooseRelation(dialog, QStringLiteral("spouse")); });
    shown.trigger(QStringLiteral("Change the relation…"));
    CHECK(shown.last() == QStringLiteral("The relation is changed on both cards."));
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);
    press(&view, Qt::Key_Y, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);

    // A double click on the line changes it too; the window closed changes nothing
    const std::optional<LinkLine> changed = shown.relationLine(amara, selim);
    REQUIRE(changed.has_value());
    whenShown([](QDialog& dialog) { dialog.reject(); });
    const QPointF onLine = view.toView(changed->path.pointAtPercent(0.5));
    QMouseEvent twice(QEvent::MouseButtonDblClick, onLine, view.mapToGlobal(onLine),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &twice);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);

    // Delete: the relation goes from both cards, Undo brings it back
    view.selectLink(MindMapView::LinkRef{.type = LinkLine::Type::Relation,
                                         .from = changed->from,
                                         .to = changed->to,
                                         .connection = -1,
                                         .relation = shown.view.scene()
                                                         ->relations()
                                                         .at(changed->index)
                                                         .relation});
    shown.trigger(QStringLiteral("Delete the relation from the cards"));
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before);
    CHECK(shown.last() == QStringLiteral("The relation is deleted from both cards."));
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);

    // Other relation…: the window Relation for any relation of the two cards
    drag(&view, shown.at(shown.socketOf(amara, SocketKind::Relations, CHARACTER)),
         shown.at(shown.socketOf(selim, SocketKind::Relations, CHARACTER)));
    REQUIRE(shown.picker() != nullptr);
    CHECK(shown.pickerTexts().first() == QStringLiteral("Relations"));
    whenShown([](QDialog& dialog) { chooseRelation(dialog, QStringLiteral("friend")); });
    shown.pick(QStringLiteral("Other relation…"));
    CHECK(shown.last() == QStringLiteral("The relation is saved on both cards."));
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 2);
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 1);
    press(&view, Qt::Key_Y, Qt::ControlModifier);
    CHECK(relationsBetween(book, caravan.amara, caravan.selim) == before + 2);

    // A link of places dropped on a character: no socket there joins with it
    const mindmap::SocketBox places = shown.socketOf(amara, SocketKind::Places, LOCATION);
    drag(&view, shown.at(places), shown.at(shown.socketOf(selim, SocketKind::Family, CHARACTER)));
    CHECK(shown.last() == QStringLiteral("These sockets do not join: places and family. Sockets "
                                         "of the same color join."));
    drag(&view, shown.at(shown.socketOf(amara, SocketKind::Items, ITEM)),
         shown.at(shown.socketOf(selim, SocketKind::Relations, CHARACTER)));
    CHECK(shown.last() == QStringLiteral("These sockets do not join: items and relations. "
                                         "Sockets of the same color join."));
    const mindmap::NodeBox* selimBox = view.scene()->box(selim);
    REQUIRE(selimBox != nullptr);
    drag(&view, shown.at(places), view.toView(selimBox->title.center()));
    CHECK(shown.last() == QStringLiteral("This node has no socket that joins with this link."));

    // Family in Generations: offered with two characters on the map
    {
        QMenu menu;
        document.clearSelection();
        view.selectLink(std::nullopt);
        view.fillMenu(menu);
        const QList<QAction*> actions = menu.findChildren<QAction*>();
        CHECK(std::ranges::any_of(actions, [](const QAction* action) {
            return action->text() == QStringLiteral("Family in Generations");
        }));
    }
    // Hassan, Amara's father, a generation before her and Selim, her husband
    const QString hassanCard = addCard(book, "character", QStringLiteral("Hassan"),
                                       QStringLiteral("man"));
    REQUIRE(book.addRelation(caravan.amara, hassanCard, QStringLiteral("parent"), QString()));
    const QString hassan = shown.addCard(book, hassanCard, QPointF(520, 640));
    document.clearSelection();
    shown.trigger(QStringLiteral("Family in Generations"));
    view.finishAnimations();
    CHECK(document.undoText() == QStringLiteral("arranging the map"));
    const double father = view.scene()->box(hassan)->rect.left();
    CHECK(father < view.scene()->box(amara)->rect.left());
    CHECK(view.scene()->box(amara)->rect.left() == view.scene()->box(selim)->rect.left());

    // A card deleted from the map stays in the Workshop
    document.select(selim);
    view.removeSelected();
    CHECK(shown.last() == QStringLiteral("Deleted “Selim” from the map; the card stays in the "
                                         "Workshop."));
    CHECK(book.findElement(caravan.selim) != nullptr);
}

TEST_CASE("Mind map view: what the book offers to Add Node, and the cards from the Navigator",
          "[mindmap][view][gui]") {
    const test::RegisteredMindMaps mindMaps;
    const test::RegisteredTimelines timelines;
    CaravanBook caravan;
    core::ProjectManager& book = caravan.book;
    BookMap shown(book);
    MindMapView& view = shown.view;
    MindMapDocument& document = shown.document;
    const QString amara = shown.addCard(book, caravan.amara, QPointF(0, 300));

    // Add Node: the kinds of the writer's nodes, then the cards, the texts, the scenes and the
    // threads of the book
    document.clearSelection();
    view.openAddNode(QPointF(400, 400));
    REQUIRE(shown.picker() != nullptr);
    const QStringList items = shown.pickerTexts();
    for (const QString& group : {QStringLiteral("New"), QStringLiteral("Texts"),
                                 QStringLiteral("Scenes"), QStringLiteral("Threads")}) {
        CHECK(items.contains(group));
    }
    CHECK(items.contains(QStringLiteral("Czas akcji › Wyprawa")));
    // A card already on the map: selected, not added again
    shown.pick(QStringLiteral("Amara"));
    CHECK(document.selected() == amara);
    CHECK(shown.last() == QStringLiteral("“Amara” is already on the map."));
    // The well comes with its relation to Amara's card
    document.clearSelection();
    view.openAddNode(QPointF(-400, 400));
    shown.pick(QStringLiteral("Studnia"));
    const QString well = document.map().nodeOfElement(caravan.well);
    REQUIRE_FALSE(well.isEmpty());
    CHECK(shown.last() ==
          QStringLiteral("Added “Studnia” with its relations to the cards on the map: 1."));
    // A thread, without relations
    view.openAddNode(QPointF(-400, -400));
    shown.pick(QStringLiteral("Czas akcji › Studnia"));
    CHECK(shown.last() == QStringLiteral("Added “Czas akcji › Studnia”."));
    const MindMapNode* thread = document.map().node(document.selected());
    REQUIRE(thread != nullptr);
    CHECK(thread->kind == QLatin1String(MindMapNode::THREAD_KIND));
    CHECK(thread->thread == QStringLiteral("t2"));

    // The cards dragged from the Navigator: those not on the map yet, one below the other
    QMimeData data;
    data.setData(QString::fromLatin1(kalahari::gui::NavigatorPanel::LINKS_MIME_TYPE),
                 QStringList{caravan.selim, caravan.compass, caravan.amara, QStringLiteral("gone")}
                     .join(QLatin1Char('\n'))
                     .toUtf8());
    const QPointF place(200, 120);
    QDragEnterEvent enter(place.toPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &enter);
    CHECK(enter.isAccepted());
    QDragMoveEvent move(place.toPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &move);
    CHECK(move.isAccepted());
    QDropEvent drop(place, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &drop);
    const QString selim = document.map().nodeOfElement(caravan.selim);
    const QString compass = document.map().nodeOfElement(caravan.compass);
    REQUIRE_FALSE(selim.isEmpty());
    REQUIRE_FALSE(compass.isEmpty());
    CHECK(shown.last() == QStringLiteral("Added elements: 2."));
    CHECK(view.scene()->box(compass)->rect.top() > view.scene()->box(selim)->rect.top());
    // Only a card on the map already: it is selected
    QMimeData again;
    again.setData(QString::fromLatin1(kalahari::gui::NavigatorPanel::LINKS_MIME_TYPE),
                  caravan.selim.toUtf8());
    QDragEnterEvent enterAgain(place.toPoint(), Qt::CopyAction, &again, Qt::LeftButton,
                               Qt::NoModifier);
    QApplication::sendEvent(&view, &enterAgain);
    QDropEvent dropAgain(place, Qt::CopyAction, &again, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &dropAgain);
    CHECK(document.selected() == selim);
    CHECK(shown.last() == QStringLiteral("“Selim” is already on the map."));
    // Data that names nothing of the book: no drop
    QMimeData other;
    other.setText(QStringLiteral("Selim"));
    QDragEnterEvent enterOther(place.toPoint(), Qt::CopyAction, &other, Qt::LeftButton,
                               Qt::NoModifier);
    QApplication::sendEvent(&view, &enterOther);
    CHECK_FALSE(enterOther.isAccepted());
    // A drag that leaves the map: the place where the card would land is no longer shown
    const QImage before = view.grab().toImage();
    QDragEnterEvent enterLeaving(place.toPoint(), Qt::CopyAction, &again, Qt::LeftButton,
                                 Qt::NoModifier);
    QApplication::sendEvent(&view, &enterLeaving);
    REQUIRE(enterLeaving.isAccepted());
    CHECK(view.grab().toImage() != before);
    QDragLeaveEvent leave;
    QApplication::sendEvent(&view, &leave);
    CHECK(view.grab().toImage() == before);
}
