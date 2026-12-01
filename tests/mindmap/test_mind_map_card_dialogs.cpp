// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_mind_map_card_dialogs.cpp
/// @brief The windows of the cards on a mind map: a new map of relations with its choices, the
///        offer of one, and the properties of a card node with its rows and its picture

#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/window_parts.h"

#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/window_editor_provider.h"
#include "kalahari/mindmap/mind_map.h"
#include "kalahari/mindmap/mind_map_content.h"
#include "kalahari/mindmap/mind_map_look.h"
#include "kalahari/mindmap/mind_map_module.h"
#include "kalahari/mindmap/mind_map_node_dialog.h"
#include "kalahari/mindmap/mind_map_relation_map.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QPointF>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <cstdio>
#include <functional>
#include <optional>

namespace core = kalahari::core;
namespace mindmap = kalahari::mindmap;
namespace test = kalahari::test;

using core::ProjectManager;
using mindmap::MindMap;
using mindmap::MindMapNode;
using mindmap::MindMapNodeDialog;
using mindmap::RelationMapDialog;
using mindmap::RelationMapOffer;
using mindmap::RelationMapOptions;

namespace {

constexpr QLatin1StringView CHARACTER{"kalahari.base:character"};
constexpr QLatin1StringView LOCATION{"kalahari.base:location"};
constexpr QLatin1StringView ITEM{"kalahari.base:item"};

/// A card of kind @p kindId titled @p title in the Workshop of @p book
QString addCard(ProjectManager& book, const char* kindId, const QString& title) {
    const core::KindRef kind = book.bookTypes().findKind(QStringLiteral("kalahari.base"),
                                                         QString::fromLatin1(kindId));
    REQUIRE(kind);
    const QString id = book.addElement(kind, title, core::BookPlace::Workshop);
    REQUIRE_FALSE(id.isEmpty());
    return id;
}

/// The child of @p parent of type @p Widget with the text @p text
template <typename Widget>
Widget* childWith(const QWidget& parent, const QString& text) {
    for (Widget* child : parent.findChildren<Widget*>()) {
        if (child->text() == text) {
            return child;
        }
    }
    FAIL("No such child: " << text.toStdString());
    return nullptr;
}

/// Run @p command; @p answer answers each window of a new map of relations it opens and says
/// whether to create the map
/// @return The number of such windows
int answering(const std::function<void()>& command,
              const std::function<bool(RelationMapDialog&)>& answer) {
    int shown = 0;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown, &answer]() {
        auto* dialog = qobject_cast<RelationMapDialog*>(test::shownDialog());
        if (dialog == nullptr || dialog->property("handled").toBool()) {
            return;
        }
        dialog->setProperty("handled", true);
        ++shown;
        if (answer(*dialog)) {
            dialog->acceptButton()->click();
        } else {
            dialog->reject();
        }
    });
    timer.start();
    command();
    return shown;
}

/// The map of relations @p id of @p book, as its file has it
MindMap mapOf(const ProjectManager& book, const QString& id) {
    const core::ProjectElement* element = book.findElement(id);
    REQUIRE(element != nullptr);
    MindMap map;
    REQUIRE(map.load(book.filePathOf(*element)));
    return map;
}

/// A new caravan open until the test ends: Amara, her father Selim, the well and the compass
struct Caravan {
    QTemporaryDir dir;
    ProjectManager& book = test::book();
    QString amara;
    QString selim;
    QString well;
    QString compass;

    Caravan() {
        mindmap::registerMindMapModule();
        ProjectManager::loadBookTypes({QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
        REQUIRE(dir.isValid());
        REQUIRE(book.createProject(dir.path(), QStringLiteral("Karawana"), QStringLiteral("Anna"),
                                   QStringLiteral("pl"), true, QStringLiteral("kalahari.novel")));
        amara = addCard(book, "character", QStringLiteral("Amara"));
        selim = addCard(book, "character", QStringLiteral("Selim"));
        well = addCard(book, "location", QStringLiteral("Studnia"));
        compass = addCard(book, "item", QStringLiteral("Kompas"));
        REQUIRE(book.addRelation(selim, amara, QStringLiteral("parent"), QString()));
        REQUIRE(book.addRelation(amara, well, QStringLiteral("visits"), QString()));
    }
    ~Caravan() {
        try {
            book.closeProject(false);
        } catch (...) {
            (void)std::fputs("Caravan: the book of the test is still open\n", stderr);
        }
    }
    Caravan(const Caravan&) = delete;
    Caravan& operator=(const Caravan&) = delete;
    Caravan(Caravan&&) = delete;
    Caravan& operator=(Caravan&&) = delete;
};

/// The setting of the offer of a map of relations, as it was before a test
class OfferSetting {
public:
    OfferSetting() : m_ask(settings().get<bool>(mindmap::MindMapSettings::ASK_RELATION_MAP, true)) {}
    ~OfferSetting() {
        try {
            settings().set<bool>(mindmap::MindMapSettings::ASK_RELATION_MAP, m_ask);
        } catch (...) {
            (void)std::fputs("OfferSetting: the setting of the test stays\n", stderr);
        }
    }
    OfferSetting(const OfferSetting&) = delete;
    OfferSetting& operator=(const OfferSetting&) = delete;
    OfferSetting(OfferSetting&&) = delete;
    OfferSetting& operator=(OfferSetting&&) = delete;

private:
    static core::SettingsManager& settings() { return core::SettingsManager::getInstance(); }
    bool m_ask;
};

/// Delete what waits to be deleted later
void deleteLater() {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

}  // namespace

TEST_CASE("Mind map of relations: the window of a new map, its choices and the map it makes",
          "[mindmap][relations][dialog][gui]") {
    const Caravan caravan;
    QStringList opened;
    const core::WindowEditorContext context{
        .book = caravan.book,
        .commands = test::commands(),
        .elementId = {},
        .openSettings = {},
        .openElement = [&opened](const QString& id) { opened << id; }};
    QWidget parent;

    // Closed: no map; the characters chosen at first, all the relations, in generations
    CHECK(answering([&context, &parent]() { mindmap::askNewRelationMap(context, {}, &parent); },
                    [](RelationMapDialog& dialog) {
                        CHECK(dialog.title() == QStringLiteral("Relations of the characters"));
                        const RelationMapOptions first = dialog.options();
                        CHECK(first.kinds == QStringList{CHARACTER});
                        CHECK(first.family);
                        CHECK(first.others);
                        CHECK(first.across);
                        CHECK(first.generations);
                        CHECK(dialog.acceptButton()->text() == QStringLiteral("Create"));
                        return false;
                    }) == 1);
    CHECK(opened.isEmpty());

    // Create only with a name, a kind of cards and some relations
    CHECK(answering(
              [&context, &parent]() { mindmap::askNewRelationMap(context, {}, &parent); },
              [](RelationMapDialog& dialog) {
                  const QPushButton* create = dialog.acceptButton();
                  dialog.nameEdit()->setText(QStringLiteral("   "));
                  CHECK_FALSE(create->isEnabled());
                  dialog.nameEdit()->setText(QStringLiteral("Karawana i studnie"));
                  CHECK(create->isEnabled());
                  for (QCheckBox* kind : dialog.kindBoxes()) {
                      kind->setChecked(false);
                  }
                  CHECK_FALSE(create->isEnabled());
                  for (QCheckBox* kind : dialog.kindBoxes()) {
                      kind->setChecked(true);
                  }
                  for (const char* group :
                       {"Family", "Other relations", "Places and items of the characters"}) {
                      childWith<QCheckBox>(dialog, QString::fromLatin1(group))->setChecked(false);
                  }
                  CHECK_FALSE(create->isEnabled());
                  childWith<QCheckBox>(dialog, QStringLiteral("Places and items of the characters"))
                      ->setChecked(true);
                  childWith<QRadioButton>(dialog, QStringLiteral("free"))->setChecked(true);
                  CHECK(create->isEnabled());
                  return true;
              }) == 1);

    // The map made in the Workshop, opened
    REQUIRE(opened.size() == 1);
    const core::ProjectElement* element = caravan.book.findElement(opened.constFirst());
    REQUIRE(element != nullptr);
    CHECK(element->title == QStringLiteral("Karawana i studnie"));
    const MindMap made = mapOf(caravan.book, opened.constFirst());
    REQUIRE(made.relationMap().has_value());
    CHECK(made.relationMap()->kinds.contains(LOCATION));
    CHECK_FALSE(made.relationMap()->family);
    CHECK_FALSE(made.relationMap()->others);
    CHECK(made.relationMap()->across);
    CHECK_FALSE(made.relationMap()->generations);
    CHECK_FALSE(made.nodeOfElement(caravan.well).isEmpty());

    // The kinds given are those chosen at first
    CHECK(answering(
              [&context, &parent]() {
                  mindmap::askNewRelationMap(context, {QString(LOCATION)}, &parent);
              },
              [](const RelationMapDialog& dialog) {
                  CHECK(dialog.options().kinds == QStringList{LOCATION});
                  return false;
              }) == 1);
    CHECK(opened.size() == 1);
}

TEST_CASE("Mind map of relations: cards without the relations of the map come all",
          "[mindmap][relations][gui]") {
    const Caravan caravan;
    // The compass has no relations: a map of the items takes it all the same
    RelationMapOptions items;
    items.kinds = {QString(ITEM)};
    CHECK(mindmap::relationMapCards(caravan.book, items).isEmpty());
    const QString id = mindmap::createRelationMap(caravan.book, QStringLiteral("Przedmioty"), items);
    REQUIRE_FALSE(id.isEmpty());
    const MindMap made = mapOf(caravan.book, id);
    CHECK(made.size() == 2);  // The main topic and the compass
    CHECK_FALSE(made.nodeOfElement(caravan.compass).isEmpty());
}

TEST_CASE("Mind map of relations: the buttons of the offer", "[mindmap][relations][gui]") {
    const OfferSetting kept;
    QWidget parent;

    // Create: the caller makes the map; the offer goes
    QPointer<RelationMapOffer> offer = new RelationMapOffer(QStringLiteral("Amara has a father."),
                                                            &parent);
    int create = 0;
    QObject::connect(offer.data(), &RelationMapOffer::createRequested, [&create]() { ++create; });
    offer->createButton()->click();
    CHECK(create == 1);
    deleteLater();
    CHECK(offer.isNull());

    // Not Now: the offer goes, the program asks again later
    core::SettingsManager::getInstance().set<bool>(mindmap::MindMapSettings::ASK_RELATION_MAP,
                                                   true);
    offer = new RelationMapOffer(QStringLiteral("Amara has a father."), &parent);
    offer->laterButton()->click();
    deleteLater();
    CHECK(offer.isNull());
    CHECK(core::SettingsManager::getInstance().get<bool>(
        mindmap::MindMapSettings::ASK_RELATION_MAP, false));

    // Do Not Ask Again: the setting says so
    offer = new RelationMapOffer(QStringLiteral("Amara has a father."), &parent);
    offer->neverButton()->click();
    deleteLater();
    CHECK(offer.isNull());
    CHECK_FALSE(core::SettingsManager::getInstance().get<bool>(
        mindmap::MindMapSettings::ASK_RELATION_MAP, true));
}

TEST_CASE("Mind map node properties: a card node with the rows of the book and a picture",
          "[mindmap][dialog][gui]") {
    const Caravan caravan;
    ProjectManager& book = caravan.book;
    // A picture in the Workshop
    QImage image(20, 20, QImage::Format_RGB32);
    image.fill(Qt::darkYellow);
    const QString file = QDir(caravan.dir.path()).filePath(QStringLiteral("pustynia.png"));
    REQUIRE(image.save(file));
    core::NewMaterial picture;
    picture.title = QStringLiteral("Mapa pustyni");
    picture.filePath = file;
    const QString pictureId = book.addMaterial(
        picture, book.bookTypes().findKind(QStringLiteral("kalahari.base"), QStringLiteral("picture")));
    REQUIRE_FALSE(pictureId.isEmpty());

    MindMap map;
    const QString amara = map.addNode(QString::fromLatin1(MindMapNode::ELEMENT_KIND), QString(),
                                      QPointF(260.0, 0.0), map.root());
    MindMapNode node = *map.node(amara);
    node.link = caravan.amara;
    REQUIRE(map.setNode(node));
    const mindmap::MindMapContent content(&book);
    MindMapNodeDialog dialog(map, *map.node(amara), content, QStringLiteral("Relacje"), &book);
    CHECK(dialog.nameEdit()->text() == QStringLiteral("Amara"));
    CHECK(dialog.kindCombo() == nullptr);  // A card is no node of the writer's own

    // The rows of the card: those shown at first checked and on top
    QListWidget* rows = dialog.rowList();
    REQUIRE(rows != nullptr);
    REQUIRE(rows->count() > 2);
    const QStringList first = content.defaultRows(*map.node(amara));
    REQUIRE_FALSE(first.isEmpty());
    CHECK(rows->item(0)->checkState() == Qt::Checked);
    CHECK(rows->item(rows->count() - 1)->checkState() == Qt::Unchecked);
    CHECK_FALSE(dialog.node().rows.has_value());

    // Up and Down move the row chosen; not past the ends
    const QString top = rows->item(0)->text();
    rows->setCurrentRow(0);
    childWith<QPushButton>(dialog, QStringLiteral("Up"))->click();
    CHECK(rows->item(0)->text() == top);
    childWith<QPushButton>(dialog, QStringLiteral("Down"))->click();
    CHECK(rows->item(1)->text() == top);
    CHECK(rows->currentRow() == 1);
    // A row unchecked: the node shows its own rows
    rows->item(1)->setCheckState(Qt::Unchecked);
    const std::optional<QStringList> own = dialog.node().rows;
    REQUIRE(own.has_value());
    CHECK(own->size() == first.size() - 1);
    // As at First: the rows the node shows without a choice
    childWith<QPushButton>(dialog, QStringLiteral("As at First"))->click();
    CHECK(rows->item(0)->text() == top);
    CHECK_FALSE(dialog.node().rows.has_value());

    // The picture: the main portrait of the card, a picture of the Workshop
    QComboBox* pictures = dialog.imageCombo();
    REQUIRE(pictures != nullptr);
    CHECK(pictures->findData(QString::fromLatin1(MindMapNode::PORTRAIT)) >= 0);
    CHECK(pictures->findData(QString::fromLatin1(MindMapNode::NO_IMAGE)) >= 0);
    const int workshop = pictures->findData(pictureId);
    REQUIRE(workshop >= 0);
    CHECK(pictures->itemText(workshop) == QStringLiteral("Mapa pustyni"));
    pictures->setCurrentIndex(workshop);
    CHECK(dialog.node().image == pictureId);

    // An attribute deleted with its button
    dialog.addAttribute(QStringLiteral("Motyw"), QStringLiteral("woda"));
    REQUIRE(dialog.attributes().size() == 1);
    QToolButton* remove = nullptr;
    for (QToolButton* button : dialog.findChildren<QToolButton*>()) {
        if (button->toolTip() == QStringLiteral("Delete the Attribute")) {
            remove = button;
        }
    }
    REQUIRE(remove != nullptr);
    remove->click();
    CHECK(dialog.attributes().isEmpty());
}
