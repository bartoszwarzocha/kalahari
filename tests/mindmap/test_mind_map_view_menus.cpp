// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_mind_map_view_menus.cpp
/// @brief The map of nodes of a mind map: the menus of the map, of a node, of a frame and of a
///        link, the line under the map, its keys and its mouse

#include <kalahari/mindmap/mind_map.h>
#include <kalahari/mindmap/mind_map_content.h>
#include <kalahari/mindmap/mind_map_document.h>
#include <kalahari/mindmap/mind_map_look.h>
#include <kalahari/mindmap/mind_map_picker.h>
#include <kalahari/mindmap/mind_map_scene.h>
#include <kalahari/mindmap/mind_map_view.h>

#include "kalahari_tests/changed_setting.h"

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDragEnterEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <optional>
#include <ranges>

namespace mindmap = kalahari::mindmap;
using mindmap::LinkLine;
using mindmap::MindMapDocument;
using mindmap::MindMapNode;
using mindmap::MindMapView;

namespace {

/// A key press sent to a widget
void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &event);
}

/// A mouse event of @p button at @p at of @p widget
void mouse(QWidget* widget, QEvent::Type type, const QPointF& at, Qt::MouseButton button,
           Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton
                                                                        : Qt::MouseButtons(button);
    QMouseEvent event(type, at, widget->mapToGlobal(at), button, buttons, modifiers);
    QApplication::sendEvent(widget, &event);
}

/// A click of @p button at @p at, without moving
void click(QWidget* widget, const QPointF& at, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    mouse(widget, QEvent::MouseButtonPress, at, Qt::LeftButton, modifiers);
    mouse(widget, QEvent::MouseButtonRelease, at, Qt::LeftButton, modifiers);
}

/// A drag of @p button from @p from to @p to, over the start distance of a drag
void drag(QWidget* widget, const QPointF& from, const QPointF& to,
          Qt::MouseButton button = Qt::LeftButton,
          Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    mouse(widget, QEvent::MouseButtonPress, from, button, modifiers);
    const QPointF step(QApplication::startDragDistance() + 2.0, 0.0);
    QMouseEvent move(QEvent::MouseMove, from + step, widget->mapToGlobal(from + step),
                     Qt::NoButton, button, modifiers);
    QApplication::sendEvent(widget, &move);
    QMouseEvent there(QEvent::MouseMove, to, widget->mapToGlobal(to), Qt::NoButton, button,
                      modifiers);
    QApplication::sendEvent(widget, &there);
    mouse(widget, QEvent::MouseButtonRelease, to, button, modifiers);
}

/// A double click of the left button at @p at
void doubleClick(QWidget* widget, const QPointF& at) {
    QMouseEvent event(QEvent::MouseButtonDblClick, at, widget->mapToGlobal(at), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

/// The texts of the actions of @p menu, without its separators
QStringList textsOf(const QMenu& menu) {
    QStringList texts;
    for (const QAction* action : menu.actions()) {
        if (!action->isSeparator()) {
            texts.append(action->text());
        }
    }
    return texts;
}

/// The action of @p menu or of one of its submenus with text @p text; nullptr: none
QAction* actionOf(const QMenu& menu, const QString& text) {
    // The items of the menu, then of its submenus, each added once its item is passed
    QList<QAction*> items = menu.actions();
    for (qsizetype i = 0; i < items.size(); ++i) {
        if (items.at(i)->text() == text) {
            return items.at(i);
        }
        if (const QMenu* inner = items.at(i)->menu(); inner != nullptr) {
            items.append(inner->actions());
        }
    }
    return nullptr;
}

/// Trigger the action with text @p text of the menu the view fills now
void trigger(MindMapView& view, const QString& text) {
    QMenu menu;
    view.fillMenu(menu);
    QAction* action = actionOf(menu, text);
    REQUIRE(action != nullptr);
    REQUIRE(action->isEnabled());
    action->trigger();
}

/// The texts of the menu the view fills now
QStringList menuOf(MindMapView& view) {
    QMenu menu;
    view.fillMenu(menu);
    return textsOf(menu);
}

/// The texts of submenu @p title of the menu the view fills now
QStringList submenuOf(MindMapView& view, const QString& title) {
    QMenu menu;
    view.fillMenu(menu);
    const QAction* action = actionOf(menu, title);
    REQUIRE(action != nullptr);
    REQUIRE(action->menu() != nullptr);
    return textsOf(*action->menu());
}

/// A map open in a folder of its own, its main topic titled "Wyprawa"
struct OpenMap {
    QTemporaryDir dir;
    MindMapDocument document{dir.filePath(QStringLiteral("map.kmap"))};

    OpenMap() {
        document.setShownText([this](const MindMapNode& node) {
            if (node.text.isEmpty() && node.id == document.map().root()) {
                return QStringLiteral("Wyprawa");
            }
            return node.text;
        });
        document.load();
    }

    /// Node @p text inside @p parent
    QString add(const QString& parent, const QString& text) {
        const QString id = document.addChild(parent);
        document.setText(id, text);
        return id;
    }

    /// The node @p id
    [[nodiscard]] const MindMapNode& node(const QString& id) const {
        const MindMapNode* found = document.map().node(id);
        REQUIRE(found != nullptr);
        return *found;
    }
};

/// A view of the map of @p open, its size given, its messages kept
struct ShownMap {
    mindmap::MindMapContent content{nullptr};
    MindMapView view;
    QStringList told;

    explicit ShownMap(OpenMap& open) : view(open.document, content, nullptr) {
        view.setMapTitle(QStringLiteral("Wyprawa"));
        view.resize(1000, 700);
        view.show();
        QApplication::processEvents();
        QObject::connect(&view, &MindMapView::told,
                         [this](const QString& message, bool) { told.append(message); });
    }

    /// The last message under the map
    [[nodiscard]] QString last() const { return told.isEmpty() ? QString() : told.last(); }

    /// The field of the name, of the label or of the title being changed
    [[nodiscard]] QLineEdit* field() const {
        auto* edit = view.findChild<QLineEdit*>();
        REQUIRE(edit != nullptr);
        return edit;
    }

    /// Write @p text in the field being changed and press Enter
    void write(const QString& text) const {
        REQUIRE(view.isEditing());
        field()->setText(text);
        press(field(), Qt::Key_Return);
        CHECK_FALSE(view.isEditing());
    }

    /// The point of the view in the middle of the box of node @p id
    [[nodiscard]] QPointF middleOf(const QString& id) const {
        const mindmap::NodeBox* box = view.scene()->box(id);
        REQUIRE(box != nullptr);
        return view.toView(box->rect.center());
    }

    /// The point of the view in the middle of the header of node @p id
    [[nodiscard]] QPointF headerOf(const QString& id) const {
        const mindmap::NodeBox* box = view.scene()->box(id);
        REQUIRE(box != nullptr);
        return view.toView(box->title.center());
    }

    /// The point of the view in the middle of the line of link @p type ending at node @p to
    [[nodiscard]] QPointF linkTo(LinkLine::Type type, const QString& to) const {
        const QList<LinkLine>& links = view.scene()->links();
        const auto line = std::ranges::find_if(links, [type, &to](const LinkLine& each) {
            return each.type == type && each.to == to;
        });
        REQUIRE(line != links.cend());
        return view.toView(line->path.pointAtPercent(0.5));
    }

    /// The point of the view in the middle of the title of frame @p id
    [[nodiscard]] QPointF frameTitleOf(const QString& id) const {
        const QList<mindmap::FrameBox>& frames = view.scene()->frames();
        const auto frame = std::ranges::find_if(
            frames, [&id](const mindmap::FrameBox& each) { return each.id == id; });
        REQUIRE(frame != frames.cend());
        return view.toView(frame->title.center());
    }

    /// The window over the map that picks a node or a kind
    [[nodiscard]] mindmap::MindMapPicker* picker() const {
        // The newest of those shown: the children come in the order they were made
        const QList<mindmap::MindMapPicker*> pickers = view.findChildren<mindmap::MindMapPicker*>();
        const auto newestFirst = pickers | std::views::reverse;
        const auto shown = std::ranges::find_if(
            newestFirst, [](const mindmap::MindMapPicker* each) { return each->isVisible(); });
        return shown != newestFirst.end() ? *shown : nullptr;
    }

    /// Pick the item @p text of the window over the map
    void pick(const QString& text) const {
        mindmap::MindMapPicker* shown = picker();
        REQUIRE(shown != nullptr);
        const QList<QListWidgetItem*> items = shown->list()->findItems(text, Qt::MatchExactly);
        REQUIRE(items.size() == 1);
        shown->pickRow(shown->list()->row(items.first()));
    }
};

/// The selection the view leaves after the menu opened by the mouse at @p at of the view, with
/// the texts of the menu in @p texts
void openMenuAt(MindMapView& view, const QPoint& at, QContextMenuEvent::Reason reason,
                QStringList& texts) {
    QTimer::singleShot(0, &view, [&texts]() {
        if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
            texts = textsOf(*menu);
            menu->close();
        }
    });
    QContextMenuEvent event(reason, at, view.mapToGlobal(at));
    QApplication::sendEvent(&view, &event);
}

}  // namespace

TEST_CASE("Mind map view: the menu of the map arranges, zooms and adds a node",
          "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    open.add(root, QStringLiteral("Studnia"));
    open.add(compass, QStringLiteral("Igła"));
    ShownMap shown(open);
    MindMapView& view = shown.view;
    document.clearSelection();
    QApplication::clipboard()->clear();

    // Nothing selected: the menu of the map; nothing to paste
    CHECK(menuOf(view) == (QStringList{QStringLiteral("Add Node…"), QStringLiteral("Paste"),
                                       QStringLiteral("Arrange"), QStringLiteral("Whole Map"),
                                       QStringLiteral("Zoom 100%")}));
    {
        QMenu menu;
        view.fillMenu(menu);
        const QAction* paste = actionOf(menu, QStringLiteral("Paste"));
        REQUIRE(paste != nullptr);
        CHECK_FALSE(paste->isEnabled());
    }
    // Without the cards of a family, three layouts
    CHECK(submenuOf(view, QStringLiteral("Arrange")) ==
          (QStringList{QStringLiteral("On Both Sides"), QStringLiteral("To the Right"),
                       QStringLiteral("Down")}));
    CHECK(view.hint().startsWith(QStringLiteral("Drag from socket to socket")));

    // Arrange: the layout of the map, one step of Undo each
    trigger(view, QStringLiteral("Down"));
    view.finishAnimations();
    CHECK(document.map().layout() == mindmap::MindMapLayout::Down);
    CHECK(document.undoText() == QStringLiteral("arranging the map"));
    const QRectF rootBox = view.scene()->box(root)->rect;
    CHECK(view.scene()->box(compass)->rect.top() > rootBox.bottom());
    trigger(view, QStringLiteral("To the Right"));
    view.finishAnimations();
    CHECK(document.map().layout() == mindmap::MindMapLayout::Right);
    CHECK(view.scene()->box(compass)->rect.left() > view.scene()->box(root)->rect.right());
    trigger(view, QStringLiteral("On Both Sides"));
    view.finishAnimations();
    CHECK(document.map().layout() == mindmap::MindMapLayout::BothSides);
    // The free layout keeps the layout the map had
    view.arrange(mindmap::MindMapLayout::Free);
    view.finishAnimations();
    CHECK(document.map().layout() == mindmap::MindMapLayout::BothSides);

    // The zoom back to 100%, and the whole map in the view
    view.zoomBy(3);
    view.finishAnimations();
    CHECK(view.zoom() > 1.0);
    trigger(view, QStringLiteral("Zoom 100%"));
    view.finishAnimations();
    CHECK(view.zoom() == 1.0);
    view.zoomBy(6);
    view.finishAnimations();
    trigger(view, QStringLiteral("Whole Map"));
    view.finishAnimations();
    const QRectF seen(view.rect());
    for (const mindmap::NodeBox& box : view.scene()->nodes()) {
        const QRectF drawn(view.toView(box.rect.topLeft()), view.toView(box.rect.bottomRight()));
        CHECK(seen.contains(drawn));
    }

    // Add Node: the kinds of the writer's nodes; a question added loose, its name changed
    const qsizetype nodes = document.map().size();
    trigger(view, QStringLiteral("Add Node…"));
    REQUIRE(shown.picker() != nullptr);
    CHECK_FALSE(shown.picker()->list()->findItems(QStringLiteral("Question"), Qt::MatchExactly)
                    .isEmpty());
    shown.pick(QStringLiteral("Question"));
    CHECK(document.map().size() == nodes + 1);
    const QString question = document.selected();
    CHECK(open.node(question).kindOrIdea(false) == QLatin1String(MindMapNode::QUESTION_KIND));
    CHECK(document.map().parentOf(question).isEmpty());
    CHECK(shown.last() == QStringLiteral("Added a node."));
    shown.write(QStringLiteral("Czy kompas kłamie?"));
    CHECK(open.node(question).text == QStringLiteral("Czy kompas kłamie?"));

    // Text in the clipboard: Paste is there to choose
    QApplication::clipboard()->setText(QStringLiteral("Mapa"));
    document.clearSelection();
    {
        QMenu menu;
        view.fillMenu(menu);
        const QAction* paste = actionOf(menu, QStringLiteral("Paste"));
        REQUIRE(paste != nullptr);
        CHECK(paste->isEnabled());
    }
}

TEST_CASE("Mind map view: the menu of a node adds, folds, marks, colors, copies and deletes",
          "[mindmap][view][gui][clipboard]") {
    const kalahari::test::ChangedSetting<bool> tree(mindmap::MindMapSettings::PASTE_TREE, true);
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString well = open.add(root, QStringLiteral("Studnia"));
    ShownMap shown(open);
    MindMapView& view = shown.view;
    QStringList windows;
    QStringList links;
    QObject::connect(&view, &MindMapView::nodeWindowRequested,
                     [&windows](const QString& id) { windows.append(id); });
    QObject::connect(&view, &MindMapView::linkRequested,
                     [&links](const QString& id) { links.append(id); });

    // A node of the writer: its own commands, the markers and the colors of its branch
    document.select(compass);
    CHECK(menuOf(view) ==
          (QStringList{QStringLiteral("Add Branch"), QStringLiteral("Add Below"),
                       QStringLiteral("Add Above"), QStringLiteral("Add Node…"),
                       QStringLiteral("Edit Name"), QStringLiteral("Node Properties…"),
                       QStringLiteral("Connect To…"), QStringLiteral("Element of the book…"),
                       QStringLiteral("Fold"), QStringLiteral("Frame"), QStringLiteral("Markers"),
                       QStringLiteral("Color of the branch"), QStringLiteral("Copy as text"),
                       QStringLiteral("Paste"), QStringLiteral("Delete")}));
    CHECK(view.hint() ==
          QStringLiteral("Kompas: idea. Tab adds a branch on the right, Enter – a node below."));

    // Add Below and Add Above: nodes of the same branch, their names changed at once
    trigger(view, QStringLiteral("Add Below"));
    const QString below = document.selected();
    CHECK(document.map().parentOf(below) == root);
    CHECK(shown.last() == QStringLiteral("Added a node below, of the same branch."));
    shown.write(QStringLiteral("Piasek"));
    document.select(compass);
    trigger(view, QStringLiteral("Add Above"));
    const QString above = document.selected();
    CHECK(document.map().parentOf(above) == root);
    CHECK(shown.last() == QStringLiteral("Added a node above, of the same branch."));
    CHECK(view.scene()->box(above)->rect.top() < view.scene()->box(compass)->rect.top());
    press(shown.field(), Qt::Key_Escape);

    // The window of the node and the element of the book are asked for
    document.select(compass);
    trigger(view, QStringLiteral("Node Properties…"));
    trigger(view, QStringLiteral("Element of the book…"));
    CHECK(windows == QStringList{compass});
    CHECK(links == QStringList{compass});
    trigger(view, QStringLiteral("Edit Name"));
    shown.write(QStringLiteral("Stary kompas"));
    CHECK(open.node(compass).text == QStringLiteral("Stary kompas"));

    // Fold, then Unfold
    trigger(view, QStringLiteral("Fold"));
    CHECK(open.node(compass).folded);
    CHECK(menuOf(view).contains(QStringLiteral("Unfold")));
    trigger(view, QStringLiteral("Unfold"));
    CHECK_FALSE(open.node(compass).folded);

    // A marker and the color of the branch, and back to the color of its branch
    trigger(view, QStringLiteral("Important"));
    CHECK(open.node(compass).markers == QStringList{QString::fromLatin1(MindMapNode::IMPORTANT)});
    trigger(view, QStringLiteral("Color 3"));
    CHECK(open.node(compass).color == QStringLiteral("3"));
    trigger(view, QStringLiteral("From its branch"));
    CHECK(open.node(compass).color.isEmpty());

    // Connect To: the other nodes to pick; the connection made
    trigger(view, QStringLiteral("Connect To…"));
    shown.pick(QStringLiteral("Studnia"));
    REQUIRE(document.map().connections().size() == 1);
    CHECK(document.map().connections().constFirst().from == compass);
    CHECK(document.map().connections().constFirst().to == well);
    CHECK(shown.last() == QStringLiteral("Connected “Stary kompas” with “Studnia”."));

    // Copy as text, then Paste: the lines of the clipboard as nodes inside the node selected
    trigger(view, QStringLiteral("Copy as text"));
    CHECK(QApplication::clipboard()->text() == QStringLiteral("Stary kompas"));
    CHECK(shown.last().startsWith(QStringLiteral("Copied “Stary kompas”")));
    QApplication::clipboard()->setText(QStringLiteral("Igła\nRóża wiatrów"));
    trigger(view, QStringLiteral("Paste"));
    CHECK(open.node(compass).children.size() == 2);

    // Frame: a frame around the node, its title changed at once
    trigger(view, QStringLiteral("Frame"));
    REQUIRE(document.map().frames().size() == 1);
    shown.write(QStringLiteral("Wyprawa 1931"));
    CHECK(document.map().frames().constFirst().title == QStringLiteral("Wyprawa 1931"));

    // Two nodes: no commands of one node; Delete takes both, the nodes of their branches stay
    view.selectFrame(QString());
    document.setSelection({below, above});
    CHECK_FALSE(menuOf(view).contains(QStringLiteral("Edit Name")));
    CHECK(view.hint().startsWith(QStringLiteral("Selected nodes: 2.")));
    trigger(view, QStringLiteral("Delete"));
    CHECK(document.map().node(below) == nullptr);
    CHECK(document.map().node(above) == nullptr);
    CHECK(shown.last() == QStringLiteral("Deleted nodes from the map: 2."));
    // One node with its branch: it goes, its nodes stay loose
    document.select(compass);
    trigger(view, QStringLiteral("Delete"));
    CHECK(document.map().node(compass) == nullptr);
    CHECK(shown.last() ==
          QStringLiteral("Deleted “Stary kompas” from the map. The nodes of its branches stay."));

    // The main topic: no Add Below, its Delete off
    document.select(root);
    {
        QMenu menu;
        view.fillMenu(menu);
        CHECK(actionOf(menu, QStringLiteral("Add Below")) == nullptr);
        const QAction* remove = actionOf(menu, QStringLiteral("Delete"));
        REQUIRE(remove != nullptr);
        CHECK_FALSE(remove->isEnabled());
    }
    view.removeSelected();
    CHECK(shown.last().startsWith(QStringLiteral("The main topic stays")));
    CHECK(view.hint().startsWith(QStringLiteral("Wyprawa: the main topic.")));
}

TEST_CASE("Mind map view: the menus of a frame, of a connection and of a branch",
          "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString well = open.add(root, QStringLiteral("Studnia"));
    REQUIRE(document.connectNodes(compass, well));
    const QString frame = document.addFrame({compass, well}, QStringLiteral("Oaza"));
    REQUIRE_FALSE(frame.isEmpty());
    ShownMap shown(open);
    MindMapView& view = shown.view;

    // A frame: its title, its color and Delete
    view.selectFrame(frame);
    CHECK(menuOf(view) == (QStringList{QStringLiteral("Change the title"), QStringLiteral("Color"),
                                       QStringLiteral("Delete the frame")}));
    CHECK(view.hint().startsWith(QStringLiteral("A frame.")));
    QStringList colors = submenuOf(view, QStringLiteral("Color"));
    CHECK(colors.size() == 7);  // Plain and the six of the palette
    CHECK(colors.first() == QStringLiteral("Plain"));
    trigger(view, QStringLiteral("Color 2"));
    CHECK(document.map().frame(frame)->color == QStringLiteral("2"));
    trigger(view, QStringLiteral("Plain"));
    CHECK(document.map().frame(frame)->color.isEmpty());
    trigger(view, QStringLiteral("Change the title"));
    CHECK(shown.field()->text() == QStringLiteral("Oaza"));
    shown.write(QStringLiteral("Oaza Trzech Palm"));
    CHECK(document.map().frame(frame)->title == QStringLiteral("Oaza Trzech Palm"));
    // F2 changes the title of the frame selected
    view.selectFrame(frame);
    press(&view, Qt::Key_F2);
    REQUIRE(view.isEditing());
    press(shown.field(), Qt::Key_Escape);
    view.selectFrame(frame);
    trigger(view, QStringLiteral("Delete the frame"));
    CHECK(document.map().frames().isEmpty());
    CHECK(shown.last() == QStringLiteral("The frame is deleted; its nodes stay."));
    CHECK(document.map().node(compass) != nullptr);

    // A connection: its label, its direction and Delete
    const MindMapView::LinkRef connection{.type = LinkLine::Type::Connection,
                                          .from = compass,
                                          .to = well,
                                          .connection = 0,
                                          .relation = {}};
    view.selectLink(connection);
    CHECK(menuOf(view) == (QStringList{QStringLiteral("Label…"),
                                       QStringLiteral("Reverse the direction"),
                                       QStringLiteral("Delete the connection")}));
    CHECK(view.hint() == QStringLiteral("Link: a connection. Delete removes it."));
    trigger(view, QStringLiteral("Label…"));
    shown.write(QStringLiteral("ta sama wyprawa"));
    CHECK(document.map().connections().constFirst().label == QStringLiteral("ta sama wyprawa"));
    view.selectLink(connection);
    CHECK(view.hint() ==
          QStringLiteral("Link: a connection, “ta sama wyprawa”. Delete removes it."));
    // F2 changes the label of the connection selected
    press(&view, Qt::Key_F2);
    REQUIRE(view.isEditing());
    CHECK(shown.field()->text() == QStringLiteral("ta sama wyprawa"));
    press(shown.field(), Qt::Key_Escape);
    view.selectLink(connection);
    trigger(view, QStringLiteral("Reverse the direction"));
    CHECK(document.map().connections().constFirst().from == well);
    CHECK(document.map().connections().constFirst().to == compass);
    CHECK_FALSE(view.selectedLink().has_value());
    view.selectLink(MindMapView::LinkRef{.type = LinkLine::Type::Connection,
                                         .from = well,
                                         .to = compass,
                                         .connection = 0,
                                         .relation = {}});
    trigger(view, QStringLiteral("Delete the connection"));
    CHECK(document.map().connections().isEmpty());
    CHECK(shown.last() == QStringLiteral("The connection is deleted."));

    // A branch: Detach, the node stays loose where it is
    view.selectLink(MindMapView::LinkRef{.type = LinkLine::Type::Branch,
                                         .from = root,
                                         .to = well,
                                         .connection = -1,
                                         .relation = {}});
    CHECK(menuOf(view) == QStringList{QStringLiteral("Detach the branch")});
    CHECK(view.hint().startsWith(QStringLiteral("A branch.")));
    trigger(view, QStringLiteral("Detach the branch"));
    CHECK(document.map().parentOf(well).isEmpty());
    CHECK(shown.last() == QStringLiteral("The branch is detached; “Studnia” stays on the map."));
    // Ctrl+Z and Ctrl+Y: the branch back and detached again, said under the map
    press(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(document.map().parentOf(well) == root);
    CHECK(shown.last() == QStringLiteral("Undone: detaching a node."));
    press(&view, Qt::Key_Y, Qt::ControlModifier);
    CHECK(document.map().parentOf(well).isEmpty());
    CHECK(shown.last() == QStringLiteral("Redone: detaching a node."));
    press(&view, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(shown.last() == QStringLiteral("Redone: detaching a node."));
}

TEST_CASE("Mind map view: the keys select, move, zoom and open", "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString needle = open.add(compass, QStringLiteral("Igła"));
    ShownMap shown(open);
    MindMapView& view = shown.view;
    view.arrange(mindmap::MindMapLayout::Right);
    view.finishAnimations();
    QStringList windows;
    QObject::connect(&view, &MindMapView::nodeWindowRequested,
                     [&windows](const QString& id) { windows.append(id); });

    // The arrows: nothing selected, the main topic; then the nodes toward them
    document.clearSelection();
    press(&view, Qt::Key_Right);
    CHECK(document.selected() == root);
    press(&view, Qt::Key_Right);
    CHECK(document.selected() == compass);
    press(&view, Qt::Key_Right);
    CHECK(document.selected() == needle);
    press(&view, Qt::Key_Left);
    CHECK(document.selected() == compass);
    press(&view, Qt::Key_Down);
    press(&view, Qt::Key_Up);
    CHECK_FALSE(document.selected().isEmpty());
    // Shift+Tab: the node it leaves
    document.select(needle);
    press(&view, Qt::Key_Backtab, Qt::ShiftModifier);
    CHECK(document.selected() == compass);

    // Ctrl and the arrows move the nodes selected by a square of the grid
    const QPointF before = open.node(compass).place.value();
    press(&view, Qt::Key_Right, Qt::ControlModifier);
    press(&view, Qt::Key_Down, Qt::ControlModifier);
    CHECK(open.node(compass).place.value() ==
          before + QPointF(mindmap::NodeMetrics::GRID, mindmap::NodeMetrics::GRID));
    press(&view, Qt::Key_Left, Qt::ControlModifier);
    press(&view, Qt::Key_Up, Qt::ControlModifier);
    CHECK(open.node(compass).place.value() == before);

    // Ctrl+A selects every node; Esc nothing
    press(&view, Qt::Key_A, Qt::ControlModifier);
    CHECK(document.selection().size() == document.map().size());
    press(&view, Qt::Key_Escape);
    CHECK(document.selection().isEmpty());

    // The zoom: Ctrl+Plus, Ctrl+=, Ctrl+Minus
    view.resetZoom();
    view.finishAnimations();
    press(&view, Qt::Key_Plus, Qt::ControlModifier);
    view.finishAnimations();
    const double larger = view.zoom();
    CHECK(larger > 1.0);
    press(&view, Qt::Key_Equal, Qt::ControlModifier);
    view.finishAnimations();
    CHECK(view.zoom() > larger);
    press(&view, Qt::Key_Minus, Qt::ControlModifier);
    press(&view, Qt::Key_Minus, Qt::ControlModifier);
    press(&view, Qt::Key_Minus, Qt::ControlModifier);
    view.finishAnimations();
    CHECK(view.zoom() < 1.0);
    press(&view, Qt::Key_Home);
    view.finishAnimations();
    CHECK(view.zoom() > 0.0);

    // Alt+Enter: the window of the node; Ctrl+Enter: no element to open
    document.select(compass);
    press(&view, Qt::Key_Return, Qt::AltModifier);
    CHECK(windows == QStringList{compass});
    press(&view, Qt::Key_Return, Qt::ControlModifier);
    CHECK(shown.last() == QStringLiteral("This node is not about an element of the book."));
    // F2: the name of the node selected
    press(&view, Qt::Key_F2);
    REQUIRE(view.isEditing());
    CHECK(shown.field()->text() == QStringLiteral("Kompas"));
    press(shown.field(), Qt::Key_Escape);

    // Insert: a branch; Shift+Enter: a node above; Backspace deletes it
    document.select(needle);
    press(&view, Qt::Key_Insert);
    const QString branch = document.selected();
    CHECK(document.map().parentOf(branch) == needle);
    press(shown.field(), Qt::Key_Escape);
    press(&view, Qt::Key_Return, Qt::ShiftModifier);
    const QString above = document.selected();
    CHECK(document.map().parentOf(above) == needle);
    CHECK(shown.last() == QStringLiteral("Added a node above, of the same branch."));
    press(shown.field(), Qt::Key_Escape);
    press(&view, Qt::Key_Backspace);
    CHECK(document.map().node(above) == nullptr);
    // Shift+A: Add Node, joined with the node selected
    document.select(compass);
    press(&view, Qt::Key_A, Qt::ShiftModifier);
    REQUIRE(shown.picker() != nullptr);
    shown.pick(QStringLiteral("Note"));
    CHECK(open.node(document.selected()).kindOrIdea(false) ==
          QLatin1String(MindMapNode::NOTE_KIND));
    CHECK(shown.last() == QStringLiteral("Added a node joined with “Kompas”."));
    press(shown.field(), Qt::Key_Escape);

    // A key that is not the map's goes on
    CHECK_FALSE(document.selected().isEmpty());
    press(&view, Qt::Key_K);
    CHECK_FALSE(document.selected().isEmpty());
}

TEST_CASE("Mind map view: the mouse selects, pans, zooms and opens the menus",
          "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString well = open.add(root, QStringLiteral("Studnia"));
    REQUIRE(document.setNote(well, QStringLiteral("Woda tylko o świcie.")));
    REQUIRE(document.connectNodes(compass, well));
    ShownMap shown(open);
    MindMapView& view = shown.view;
    view.arrange(mindmap::MindMapLayout::Right);
    view.finishAnimations();
    view.resetZoom();
    view.finishAnimations();
    QStringList windows;
    QObject::connect(&view, &MindMapView::nodeWindowRequested,
                     [&windows](const QString& id) { windows.append(id); });
    // A point of the empty map, on a whole pixel: the drags of the map follow the pixels
    const QPointF empty(
        (view.toView(view.scene()->bounds().bottomRight()) + QPointF(40, 40)).toPoint());
    REQUIRE(view.scene()->nodeAt(view.toMap(empty)).isEmpty());

    // A click on a node selects it, Ctrl adds the next; a click on one of them selects it alone
    click(&view, shown.middleOf(compass));
    CHECK(document.selection() == QStringList{compass});
    click(&view, shown.middleOf(well), Qt::ControlModifier);
    CHECK(document.selection().size() == 2);
    click(&view, shown.middleOf(well));
    CHECK(document.selection() == QStringList{well});
    // A click on the empty map selects nothing
    click(&view, empty);
    CHECK(document.selection().isEmpty());

    // The middle button drags the map
    const QPointF place = shown.middleOf(compass);
    drag(&view, empty, empty + QPointF(-60, -30), Qt::MiddleButton);
    CHECK(shown.middleOf(compass) == place + QPointF(-60, -30));
    // The left button on the empty map drags it too
    drag(&view, empty, empty + QPointF(30, 20));
    CHECK(shown.middleOf(compass) == place + QPointF(-30, -10));

    // With Ctrl, the left button on the empty map draws a band: the nodes in it are selected
    const QPointF corner = view.toView(view.scene()->bounds().topLeft()) - QPointF(10, 10);
    const QPointF far = view.toView(view.scene()->bounds().bottomRight()) + QPointF(10, 10);
    drag(&view, corner, far, Qt::LeftButton, Qt::ControlModifier);
    CHECK(document.selection().size() == document.map().size());
    // A band over nothing selects nothing
    drag(&view, far, far + QPointF(20, 20), Qt::LeftButton, Qt::ControlModifier);
    CHECK(document.selection().size() == document.map().size());
    drag(&view, far, far + QPointF(20, 20), Qt::LeftButton, Qt::ShiftModifier);
    CHECK(document.selection().size() == document.map().size());

    // The wheel with Ctrl zooms
    view.resetZoom();
    view.finishAnimations();
    QWheelEvent wheel(shown.middleOf(root), view.mapToGlobal(shown.middleOf(root)), QPoint(),
                      QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase,
                      false);
    QApplication::sendEvent(&view, &wheel);
    view.finishAnimations();
    CHECK(view.zoom() > 1.0);
    view.resetZoom();
    view.finishAnimations();
    // With Shift, the wheel moves the map across
    const QPointF beforeWheel = shown.middleOf(root);
    QWheelEvent across(shown.middleOf(root), view.mapToGlobal(shown.middleOf(root)), QPoint(),
                       QPoint(0, 120), Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase,
                       false);
    QApplication::sendEvent(&view, &across);
    CHECK(shown.middleOf(root) == beforeWheel + QPointF(60, 0));
    CHECK(view.zoom() == 1.0);

    // A double click: on the title, the name; on the body, the window of the node
    doubleClick(&view, shown.headerOf(compass));
    REQUIRE(view.isEditing());
    press(shown.field(), Qt::Key_Escape);
    const mindmap::NodeBox* body = view.scene()->box(well);
    REQUIRE(body != nullptr);
    REQUIRE_FALSE(body->rows.isEmpty());
    doubleClick(&view, view.toView(body->rows.constFirst().rect.center()));
    CHECK(windows == QStringList{well});
    // On a connection, its label
    doubleClick(&view, shown.linkTo(LinkLine::Type::Connection, well));
    REQUIRE(view.isEditing());
    shown.write(QStringLiteral("woda"));
    CHECK(document.map().connections().constFirst().label == QStringLiteral("woda"));
    // On the empty map, Add Node there
    doubleClick(&view, empty);
    REQUIRE(shown.picker() != nullptr);
    shown.pick(QStringLiteral("Idea"));
    CHECK(document.map().parentOf(document.selected()).isEmpty());
    press(shown.field(), Qt::Key_Escape);

    // A click on a link selects it
    click(&view, shown.linkTo(LinkLine::Type::Branch, compass));
    REQUIRE(view.selectedLink().has_value());
    CHECK(view.selectedLink()->type == LinkLine::Type::Branch);
    CHECK(view.selectedLink()->to == compass);

    // The menu by the mouse: on a node it selects the node, on the empty map it selects
    // nothing; by the keys it is the menu of what is selected
    QStringList texts;
    openMenuAt(view, shown.middleOf(compass).toPoint(), QContextMenuEvent::Mouse, texts);
    CHECK(document.selection() == QStringList{compass});
    CHECK(texts.contains(QStringLiteral("Edit Name")));
    const QPoint free = (view.toView(view.scene()->bounds().bottomRight()) + QPointF(40, 40))
                            .toPoint();
    openMenuAt(view, free, QContextMenuEvent::Mouse, texts);
    CHECK(document.selection().isEmpty());
    CHECK(texts.contains(QStringLiteral("Arrange")));
    openMenuAt(view, shown.linkTo(LinkLine::Type::Branch, well).toPoint(),
               QContextMenuEvent::Mouse, texts);
    CHECK(texts == QStringList{QStringLiteral("Detach the branch")});
    document.select(well);
    openMenuAt(view, QPoint(), QContextMenuEvent::Keyboard, texts);
    CHECK(texts.contains(QStringLiteral("Node Properties…")));
}

TEST_CASE("Mind map view: a frame dragged by its title, a link dropped where it does not join",
          "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString well = open.add(root, QStringLiteral("Studnia"));
    const QString frame = document.addFrame({compass, well}, QStringLiteral("Oaza"));
    REQUIRE_FALSE(frame.isEmpty());
    ShownMap shown(open);
    MindMapView& view = shown.view;
    view.arrange(mindmap::MindMapLayout::Right);
    view.finishAnimations();

    // The title of a frame: a click selects it, a drag moves it with its nodes, one step of
    // Undo; a double click changes its title
    click(&view, shown.frameTitleOf(frame));
    CHECK(view.selectedFrame() == frame);
    const QPointF compassAt = open.node(compass).place.value();
    const QPointF wellAt = open.node(well).place.value();
    drag(&view, shown.frameTitleOf(frame), shown.frameTitleOf(frame) + QPointF(80, 40));
    const QPointF moved = open.node(compass).place.value() - compassAt;
    CHECK(moved.x() > 0.0);
    CHECK(moved.y() > 0.0);
    CHECK(open.node(well).place.value() - wellAt == moved);
    doubleClick(&view, shown.frameTitleOf(frame));
    REQUIRE(view.isEditing());
    shown.write(QStringLiteral("Oaza Trzech Palm"));
    CHECK(document.map().frame(frame)->title == QStringLiteral("Oaza Trzech Palm"));

    // The input socket of a node dragged to the empty map: no node there, a word on how
    const mindmap::NodeBox* box = view.scene()->box(well);
    REQUIRE(box != nullptr);
    const auto input = std::ranges::find_if(box->sockets, [](const mindmap::SocketBox& socket) {
        return socket.row.isEmpty() && !socket.right;
    });
    REQUIRE(input != box->sockets.cend());
    const qsizetype nodes = document.map().size();
    const QPointF empty = view.toView(view.scene()->bounds().bottomRight()) + QPointF(60, 60);
    drag(&view, view.toView(input->centre), empty);
    CHECK(document.map().size() == nodes);
    CHECK(shown.last().startsWith(QStringLiteral("Drop the link on a socket of the same color.")));
    // A click on a socket selects its node
    document.clearSelection();
    click(&view, view.toView(input->centre));
    CHECK(document.selected() == well);
    // Esc during a drag of a link stops it
    mouse(&view, QEvent::MouseButtonPress, view.toView(input->centre), Qt::LeftButton);
    QMouseEvent moving(QEvent::MouseMove, empty, view.mapToGlobal(empty), Qt::NoButton,
                       Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &moving);
    press(&view, Qt::Key_Escape);
    mouse(&view, QEvent::MouseButtonRelease, empty, Qt::LeftButton);
    CHECK(document.map().size() == nodes);
}

TEST_CASE("Mind map view: the arrow of a header, a socket under the mouse, the other buttons and "
          "a drag without a book",
          "[mindmap][view][gui]") {
    OpenMap open;
    MindMapDocument& document = open.document;
    const QString root = document.map().root();
    const QString compass = open.add(root, QStringLiteral("Kompas"));
    const QString well = open.add(compass, QStringLiteral("Studnia"));
    const QString frame = document.addFrame({well}, QStringLiteral("Oaza"));
    REQUIRE_FALSE(frame.isEmpty());
    ShownMap shown(open);
    MindMapView& view = shown.view;
    view.arrange(mindmap::MindMapLayout::Right);
    view.finishAnimations();
    view.resetZoom();
    view.finishAnimations();
    const mindmap::NodeBox* box = view.scene()->box(compass);
    REQUIRE(box != nullptr);
    const QPointF arrow = view.toView(box->fold.center());
    const QPointF empty(
        (view.toView(view.scene()->bounds().bottomRight()) + QPointF(40, 40)).toPoint());

    // A click on the arrow of the header folds the node and selects it; a double click there
    // does not edit its name
    click(&view, arrow);
    CHECK(document.selected() == compass);
    CHECK(open.node(compass).folded);
    doubleClick(&view, arrow);
    CHECK_FALSE(view.isEditing());
    click(&view, arrow);
    CHECK_FALSE(open.node(compass).folded);

    // A press of the mouse ends the change of a name, and keeps it
    document.select(compass);
    press(&view, Qt::Key_F2);
    REQUIRE(view.isEditing());
    shown.field()->setText(QStringLiteral("Kompas Selima"));
    click(&view, empty);
    CHECK_FALSE(view.isEditing());
    CHECK(open.node(compass).text == QStringLiteral("Kompas Selima"));

    // The right button pressed and double clicked selects nothing and opens nothing
    document.select(well);
    mouse(&view, QEvent::MouseButtonPress, shown.middleOf(compass), Qt::RightButton);
    mouse(&view, QEvent::MouseButtonRelease, shown.middleOf(compass), Qt::RightButton);
    QMouseEvent right(QEvent::MouseButtonDblClick, shown.middleOf(compass),
                      view.mapToGlobal(shown.middleOf(compass)), Qt::RightButton,
                      Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &right);
    CHECK(document.selection() == QStringList{well});
    CHECK_FALSE(view.isEditing());

    // A socket under the mouse: the cross, and the arrow again away from it; a double click on
    // the socket changes nothing
    const auto output = std::ranges::find_if(box->sockets, [](const mindmap::SocketBox& socket) {
        return socket.row.isEmpty() && socket.right;
    });
    REQUIRE(output != box->sockets.cend());
    const QPointF socket = view.toView(output->centre);
    QMouseEvent over(QEvent::MouseMove, socket, view.mapToGlobal(socket), Qt::NoButton,
                     Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &over);
    CHECK(view.cursor().shape() == Qt::CrossCursor);
    QMouseEvent away(QEvent::MouseMove, empty, view.mapToGlobal(empty), Qt::NoButton,
                     Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &away);
    CHECK(view.cursor().shape() == Qt::ArrowCursor);
    const qsizetype nodes = document.map().size();
    doubleClick(&view, socket);
    CHECK(document.map().size() == nodes);
    CHECK(shown.picker() == nullptr);

    // A press moved less than the start of a drag is a click: the node stays where it is
    const QPointF place = open.node(well).place.value();
    mouse(&view, QEvent::MouseButtonPress, shown.headerOf(well), Qt::LeftButton);
    const QPointF little = shown.headerOf(well) + QPointF(1, 0);
    QMouseEvent nudge(QEvent::MouseMove, little, view.mapToGlobal(little), Qt::NoButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &nudge);
    mouse(&view, QEvent::MouseButtonRelease, little, Qt::LeftButton);
    CHECK(open.node(well).place.value() == place);
    CHECK(document.selected() == well);

    // With Ctrl, a band over nothing, with nothing selected: still nothing
    document.clearSelection();
    drag(&view, empty, empty + QPointF(20, 20), Qt::LeftButton, Qt::ControlModifier);
    CHECK(document.selection().isEmpty());

    // Ctrl+C and Ctrl+V: a copy of the node selected, inside it
    document.select(well);
    press(&view, Qt::Key_C, Qt::ControlModifier);
    press(&view, Qt::Key_V, Qt::ControlModifier);
    CHECK(document.map().size() == nodes + 1);

    // The menu: by the mouse on a frame, it selects the frame; by the keys with nothing
    // selected, the menu of the map; none while a name changes
    QStringList texts;
    openMenuAt(view, shown.frameTitleOf(frame).toPoint(), QContextMenuEvent::Mouse, texts);
    CHECK(view.selectedFrame() == frame);
    view.selectFrame(QString());
    document.clearSelection();
    openMenuAt(view, QPoint(), QContextMenuEvent::Keyboard, texts);
    CHECK(texts.contains(QStringLiteral("Arrange")));
    document.select(compass);
    press(&view, Qt::Key_F2);
    REQUIRE(view.isEditing());
    texts.clear();
    openMenuAt(view, shown.middleOf(compass).toPoint(), QContextMenuEvent::Mouse, texts);
    CHECK(texts.isEmpty());
    press(shown.field(), Qt::Key_Escape);

    // A map without a book takes nothing dragged to it
    QMimeData data;
    data.setText(QStringLiteral("Kompas"));
    QDragEnterEvent entering(empty.toPoint(), Qt::CopyAction, &data, Qt::LeftButton,
                             Qt::NoModifier);
    QApplication::sendEvent(&view, &entering);
    CHECK_FALSE(entering.isAccepted());
}
