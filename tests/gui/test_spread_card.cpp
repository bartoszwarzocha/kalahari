// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_spread_card.cpp
/// @brief The card of a spread: its settings saved, its picture and its quality for print, its
///        keys, its place among the pages of the book, and the Properties panel of it

#include <catch2/catch_test_macros.hpp>

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/material_kinds.h"
#include "kalahari/core/page_start.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/spread.h"
#include "kalahari/editor/spread_look.h"
#include "kalahari/editor/text_captions.h"
#include "kalahari/gui/book_page_numbers.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/panels/spread_card.h"
#include "kalahari/gui/widgets/length_spin_box.h"
#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/own_file_dialogs.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointF>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QToolButton>

#include <optional>
#include <string>
#include <vector>

namespace core = kalahari::core;
namespace editor = kalahari::editor;
namespace gui = kalahari::gui;
namespace test = kalahari::test;
using core::SpreadData;
using gui::SpreadCard;
using test::OpenNovel;
using test::Window;

namespace {

/// The settings a new spread and the pages take, as the test gives them, and back afterwards
struct SpreadSettings {
    test::ChangedSetting<std::string> area{SpreadData::AREA_KEY, SpreadData::MARGINS};
    test::ChangedSetting<std::string> fit{SpreadData::FIT_KEY, SpreadData::WHOLE};
    test::ChangedSetting<double> gutter{SpreadData::GUTTER_KEY, 0.0};
    test::ChangedSetting<bool> caption{SpreadData::CAPTION_KEY, false};
    test::ChangedSetting<bool> numbers{SpreadData::PAGE_NUMBERS_KEY, false};
    test::ChangedSetting<bool> contents{SpreadData::IN_CONTENTS_KEY, true};
    test::ChangedSetting<bool> mirror{"editor.margins.mirrorEnabled", false};
    test::ChangedSetting<std::string> numbering{gui::BookPageNumbers::NUMBERING_KEY,
                                                gui::BookPageNumbers::NUMBERING_BOOK};
    test::ChangedSetting<std::string> start{core::TEXTS_START_KEY, core::PAGE_START_RIGHT};
};

/// The book of the test only: its own chapter, with a short text; the texts the book type
/// adds taken out
void keepOnly(OpenNovel& novel) {
    core::ProjectManager& pm = novel.pm;
    const core::ProjectBook* book = pm.book();
    REQUIRE(book != nullptr);
    QStringList others;
    for (const QList<core::ProjectElement>* list :
         {&book->frontElements, &book->mainElements, &book->backElements}) {
        for (const core::ProjectElement& element : *list) {
            if (element.id != novel.chapterId) {
                others << element.id;
            }
        }
    }
    for (const QString& id : others) {
        const std::optional<core::ProjectElement> removed = pm.removeElement(id);
        REQUIRE(removed.has_value());
        for (const QString& file : pm.filesOf(*removed)) {
            QFile::remove(file);
        }
    }
    pm.setChapterContent(novel.chapterId, QStringLiteral("<kml><p>A short storm.</p></kml>"));
    REQUIRE(pm.saveChapterContent(novel.chapterId));
}

/// The kind of the pictures of the Workshop
core::KindRef pictureKindOf(const core::ProjectManager& pm) {
    const core::BookProject* project = pm.project();
    REQUIRE(project != nullptr);
    std::optional<core::KindRef> found;
    for (const core::KindRef& kind :
         project->kindsIn(core::ProjectManager::installedBookTypes(), core::BookPlace::Workshop)) {
        if (kind.kind->isMaterial() &&
            kind.kind->id == QLatin1String(core::MaterialKinds::PICTURE)) {
            found = kind;
            break;
        }
    }
    if (!found.has_value()) {
        FAIL("The Workshop has no pictures");
    }
    return *found;
}

/// The settings of spread @p id, as the book has them
SpreadData spreadIn(const core::ProjectManager& pm, const QString& id) {
    const core::ProjectElement* element = pm.findElement(id);
    REQUIRE(element != nullptr);
    return core::ProjectManager::spreadOf(*element);
}

/// Press and release @p key with @p modifiers on @p widget
void press(QWidget* widget, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    REQUIRE(widget != nullptr);
    QKeyEvent down(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &down);
    QKeyEvent up(QEvent::KeyRelease, key, modifiers);
    QApplication::sendEvent(widget, &up);
}

/// Write @p text in @p field, as the writer does
void type(QLineEdit* field, const QString& text) {
    REQUIRE(field != nullptr);
    field->setText(text);
    emit field->textEdited(text);
}

/// The mouse at @p at of @p widget: @p type with the left button
void mouse(QWidget* widget, QEvent::Type type, const QPointF& at) {
    QMouseEvent event(type, at, widget->mapToGlobal(at), Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}

/// A picture of @p width × @p height pixels in @p folder, as a file of name @p name
QString pictureFile(const QTemporaryDir& folder, const QString& name, int width, int height) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(Qt::darkGreen);
    const QString path = QDir(folder.path()).filePath(name);
    REQUIRE(image.save(path));
    return path;
}

/// A spread "The Route" after the chapter of a novel of its own, open on its card
struct SpreadOnCard {
    SpreadSettings settings;
    OpenNovel novel{QStringLiteral("Spreads")};
    core::ProjectManager& pm = novel.pm;
    QString id;
    Window window;
    SpreadCard* card = nullptr;

    SpreadOnCard() {
        gui::registerAllIcons();
        keepOnly(novel);
        const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
            QString::fromLatin1(core::ProjectManager::BASE_PACKAGE),
            QString::fromLatin1(SpreadData::KIND));
        REQUIRE(kind);
        id = pm.addElement(kind, QStringLiteral("The Route"), core::BookPlace::Main);
        REQUIRE_FALSE(id.isEmpty());
        window.navigator.onElementSelected(id, QStringLiteral("The Route"));
        card = qobject_cast<SpreadCard*>(window.tabs->currentWidget());
        REQUIRE(card != nullptr);
    }

    /// Picture @p path added to the Workshop and chosen on the card
    QString choose(const QString& path, const QString& title) {
        const QString material = pm.addMaterial(path, pictureKindOf(pm), title);
        REQUIRE_FALSE(material.isEmpty());
        card->refresh();
        const int index = card->pictureBox()->findData(material);
        REQUIRE(index > 0);
        card->pictureBox()->setCurrentIndex(index);
        return material;
    }
};

}  // namespace

TEST_CASE("Spread card: its settings saved, its picture, its keys and its place in the book",
          "[gui][spread]") {
    gui::registerAllIcons();
    const SpreadSettings settings;
    QApplication::processEvents();

    OpenNovel novel(QStringLiteral("Spreads"));
    keepOnly(novel);
    core::ProjectManager& pm = novel.pm;
    const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
        QString::fromLatin1(core::ProjectManager::BASE_PACKAGE), QString::fromLatin1(SpreadData::KIND));
    REQUIRE(kind);
    const QString id = pm.addElement(kind, QStringLiteral("The Route"), core::BookPlace::Main);
    REQUIRE_FALSE(id.isEmpty());

    Window window;
    window.navigator.onElementSelected(id, QStringLiteral("The Route"));
    auto* card = qobject_cast<SpreadCard*>(window.tabs->currentWidget());
    REQUIRE(card != nullptr);
    CHECK(card->elementId() == id);
    CHECK(card->marginsButton()->isChecked());
    CHECK(card->wholeButton()->isChecked());
    CHECK(card->qualityText().isEmpty());

    SECTION("Each field saves its setting; the gutter and the caption once they are done") {
        card->edgeButton()->setChecked(true);
        CHECK(spreadIn(pm, id).toEdges());
        card->fillButton()->setChecked(true);
        CHECK(spreadIn(pm, id).fills());
        card->gutterBox()->setStoredValue(5.0);
        CHECK(spreadIn(pm, id).gutter == 0.0);
        card->saveNow();
        CHECK(spreadIn(pm, id).gutter == 5.0);
        card->captionBox()->setChecked(true);
        type(card->captionField(), QStringLiteral("Through the dunes"));
        card->saveNow();
        card->numbersBox()->setChecked(true);
        card->contentsBox()->setChecked(false);

        const SpreadData saved = spreadIn(pm, id);
        CHECK(saved.caption);
        CHECK(saved.captionText == QStringLiteral("Through the dunes"));
        CHECK(saved.pageNumbers);
        CHECK_FALSE(saved.inContents);

        // The Properties panel shows them in short
        window.properties->showChapterProperties(id);
        auto* group = window.properties->findChild<QGroupBox*>(QStringLiteral("spreadGroup"));
        REQUIRE(group != nullptr);
        CHECK_FALSE(group->isHidden());
        auto* firstPage = window.properties->findChild<QComboBox*>(QStringLiteral("spreadFirstPage"));
        REQUIRE(firstPage != nullptr);
        CHECK_FALSE(firstPage->isHidden());
        CHECK_FALSE(firstPage->isEnabled());
        auto* picture = window.properties->findChild<QLabel*>(QStringLiteral("spreadPictureLabel"));
        REQUIRE(picture != nullptr);
        CHECK(picture->text() == QStringLiteral("none"));
    }

    SECTION("A picture of the Workshop: its quality for print; the keys move it and zoom it") {
        const QTemporaryDir files;
        REQUIRE(files.isValid());
        QImage image(600, 200, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        const QString source = QDir(files.path()).filePath(QStringLiteral("route.png"));
        REQUIRE(image.save(source));
        const QString material = pm.addMaterial(source, pictureKindOf(pm), QStringLiteral("Route"));
        REQUIRE_FALSE(material.isEmpty());
        card->refresh();

        const int index = card->pictureBox()->findData(material);
        REQUIRE(index > 0);
        card->pictureBox()->setCurrentIndex(index);
        CHECK(spreadIn(pm, id).picture == material);
        // 600 pixels over two pages: too few
        CHECK(card->qualityText().contains(QStringLiteral(" dpi – too little for print")));
        CHECK(card->qualityText().contains(QStringLiteral("blurred")));

        // The whole picture does not move; filling the pages it does
        press(card->view(), Qt::Key_Right);
        card->saveNow();
        CHECK(spreadIn(pm, id).cropX == 0.0);
        card->edgeButton()->setChecked(true);
        card->fillButton()->setChecked(true);
        press(card->view(), Qt::Key_Right);
        CHECK(spreadIn(pm, id).cropX == 0.0);  // saved once the moves stop
        card->saveNow();
        CHECK(spreadIn(pm, id).cropX < 0.0);
        press(card->view(), Qt::Key_BracketRight, Qt::ControlModifier);
        card->saveNow();
        CHECK(spreadIn(pm, id).zoom == SpreadData::MIN_ZOOM + SpreadCard::ZOOM_STEP);
        press(card->view(), Qt::Key_Home);
        CHECK(spreadIn(pm, id).cropX == 0.0);
        CHECK(spreadIn(pm, id).zoom == SpreadData::MIN_ZOOM);

        window.properties->showChapterProperties(id);
        auto* picture = window.properties->findChild<QLabel*>(QStringLiteral("spreadPictureLabel"));
        REQUIRE(picture != nullptr);
        CHECK(picture->text() == QStringLiteral("Route"));

        // A move still waiting is saved before the book closes
        press(card->view(), Qt::Key_Left);
        const QString manifest =
            QDir(pm.getProjectPath()).filePath(QStringLiteral("Spreads.klh"));
        pm.closeProject(false);
        REQUIRE(pm.openProject(manifest));
        CHECK(spreadIn(pm, id).cropX > 0.0);
    }

    SECTION("Its place among the pages: a left page and the right one, moved as in the Navigator") {
        gui::BookPageNumbers& numbers = window.navigator.pageNumbers();
        numbers.countNow();
        // The Storm on page 1, the spread on pages 2 and 3
        const std::optional<gui::TextFirstPage> first = numbers.firstPageOf(id);
        REQUIRE(first.has_value());
        CHECK(first->index == 1);
        CHECK(card->headText() == QStringLiteral("The Route · spread · pages 2–3"));
        CHECK(card->placeText().startsWith(QStringLiteral("pages 2–3")));
        CHECK(card->placeText().contains(QStringLiteral("no empty pages beside it")));

        window.properties->showChapterProperties(id);
        auto* pages = window.properties->findChild<QLabel*>(QStringLiteral("chapterPagesLabel"));
        REQUIRE(pages != nullptr);
        CHECK(pages->text() == QStringLiteral("2–3"));

        // Earlier: before The Storm, the first page of the book left empty before it
        REQUIRE(card->earlierButton()->isEnabled());
        CHECK_FALSE(card->laterButton()->isEnabled());
        card->earlierButton()->click();
        REQUIRE(pm.book() != nullptr);
        CHECK(pm.book()->mainElements.front().id == id);
        CHECK_FALSE(card->earlierButton()->isEnabled());
        CHECK(card->laterButton()->isEnabled());
        numbers.countNow();
        CHECK(numbers.firstPageOf(id)->index == 1);
        CHECK(card->placeText().contains(QStringLiteral("before it the empty page 1")));
    }
}

TEST_CASE("Spread pages: painted, the picture moved with the keys and the mouse, at 100%",
          "[gui][spread]") {
    gui::SpreadPagesView view;
    view.resize(640, 460);
    view.show();
    // Before the page is known: half as high as wide, nothing to paint
    editor::SpreadLook look;
    editor::SpreadPage none;
    none.size = QSizeF();
    view.setLook(look, none);
    CHECK(view.heightForWidth(400) == 200);
    CHECK(view.pagesRect().isEmpty());
    CHECK_FALSE(view.grab().isNull());

    // Two pages of A5 without a picture: what to do is painted over them
    const editor::SpreadPage page;
    view.setLook(look, page);
    CHECK(view.heightForWidth(400) > 200);
    REQUIRE_FALSE(view.pagesRect().isEmpty());
    gui::SpreadPagesView::Colors colors;
    colors.fold = Qt::lightGray;
    colors.guide = Qt::blue;
    view.setColors(colors);
    view.setTextFont(QApplication::font());
    CHECK_FALSE(view.movable());
    CHECK(view.accessibleName() == QStringLiteral("Pages of the spread"));
    CHECK_FALSE(view.grab().isNull());
    view.setFirstPage(4);
    CHECK(view.accessibleName() == QStringLiteral("Pages of the spread 4 and 5"));
    view.setFoldShown(false);
    view.setGuidesShown(false);
    CHECK_FALSE(view.foldShown());
    CHECK_FALSE(view.guidesShown());
    CHECK_FALSE(view.grab().isNull());

    // A wide picture filling the pages to their edges: the keys move it sideways
    QImage picture(1200, 400, QImage::Format_RGB32);
    picture.fill(Qt::darkGreen);
    look.toEdges = true;
    look.fills = true;
    look.pageNumbers = true;
    look.caption = QStringLiteral("Map 1. The route");
    view.setLook(look, page);
    view.setPicture(picture);
    REQUIRE(view.movable());
    CHECK(view.accessibleName().contains(QStringLiteral("the arrows move the picture")));
    CHECK(view.cursor().shape() == Qt::OpenHandCursor);
    CHECK_FALSE(view.grab().isNull());
    QList<QPointF> crops;
    QObject::connect(&view, &gui::SpreadPagesView::cropMoved,
                     [&crops](double x, double y) { crops << QPointF(x, y); });
    QList<int> zooms;
    QObject::connect(&view, &gui::SpreadPagesView::zoomStepped,
                     [&zooms](int step) { zooms << step; });
    int centered = 0;
    QObject::connect(&view, &gui::SpreadPagesView::centerAsked, [&centered]() { ++centered; });
    // Its keys before the shortcuts of the window
    QKeyEvent override(QEvent::ShortcutOverride, Qt::Key_Left, Qt::NoModifier);
    override.ignore();
    QApplication::sendEvent(&view, &override);
    CHECK(override.isAccepted());
    press(&view, Qt::Key_Right);
    REQUIRE(crops.size() == 1);
    CHECK(crops.last().x() != 0.0);
    press(&view, Qt::Key_Left, Qt::ShiftModifier);
    CHECK(crops.size() == 2);
    // No room up and down; other keys are not the picture's
    press(&view, Qt::Key_Up);
    press(&view, Qt::Key_Down);
    press(&view, Qt::Key_Left, Qt::AltModifier);
    press(&view, Qt::Key_A);
    CHECK(crops.size() == 2);
    press(&view, Qt::Key_BracketRight, Qt::ControlModifier);
    press(&view, Qt::Key_BracketLeft, Qt::ControlModifier);
    CHECK(zooms == QList<int>{1, -1});
    press(&view, Qt::Key_Home);
    CHECK(centered == 1);

    // The mouse drags it; its new place is told when the button is let go
    const double before = view.look().cropX;
    const QPointF middle = view.pagesRect().center();
    mouse(&view, QEvent::MouseButtonPress, middle);
    CHECK(view.cursor().shape() == Qt::ClosedHandCursor);
    mouse(&view, QEvent::MouseMove, middle + QPointF(60, 0));
    CHECK(view.look().cropX != before);
    CHECK(crops.size() == 2);
    mouse(&view, QEvent::MouseButtonRelease, middle + QPointF(60, 0));
    CHECK(crops.size() == 3);
    CHECK(view.cursor().shape() == Qt::OpenHandCursor);
    // Beside the pages the mouse does nothing
    const QPointF beside(1, 1);
    mouse(&view, QEvent::MouseButtonPress, beside);
    mouse(&view, QEvent::MouseMove, beside + QPointF(60, 0));
    mouse(&view, QEvent::MouseButtonRelease, beside + QPointF(60, 0));
    CHECK(crops.size() == 3);

    // 100%: the pages as large as on paper, the view as large as they are
    view.setActualSize(true);
    CHECK(view.actualSize());
    CHECK_FALSE(view.hasHeightForWidth());
    CHECK(view.size() == view.sizeHint());
    CHECK(view.pagesRect().width() > view.pagesRect().height());
    CHECK_FALSE(view.grab().isNull());
    view.setActualSize(false);
    CHECK(view.hasHeightForWidth());

    // The pages with the keys: a frame around them
    view.activateWindow();
    view.setFocus(Qt::OtherFocusReason);
    CHECK(test::waitUntil([&view]() { return view.hasFocus(); }));
    CHECK_FALSE(view.grab().isNull());
}

TEST_CASE("Spread strip: the small pages beside a spread", "[gui][spread]") {
    using Page = gui::SpreadStrip::Page;
    gui::SpreadStrip strip;
    // Page 3 alone at the right, the spread on 4 and 5, an empty page 6, another spread on 7
    // and 8
    const std::vector<Page> pages{
        Page{.number = 3, .title = QStringLiteral("The Storm"), .own = false, .spread = false,
             .right = false},
        Page{.number = 4, .title = QStringLiteral("The Route"), .own = true, .spread = true,
             .right = false},
        Page{.number = 5, .title = QStringLiteral("The Route"), .own = true, .spread = true,
             .right = true},
        Page{.number = 6, .title = QString(), .own = false, .spread = false, .right = false},
        Page{.number = 7, .title = QStringLiteral("The Sea"), .own = false, .spread = true,
             .right = false},
        Page{.number = 8, .title = QStringLiteral("The Sea"), .own = false, .spread = true,
             .right = true},
    };
    strip.setPages(pages);
    CHECK(strip.pages().size() == pages.size());
    CHECK(strip.accessibleDescription() ==
          QStringLiteral("3 – The Storm; 4 – this spread; 5 – this spread; 6 – empty; "
                         "7 – The Sea; 8 – The Sea"));
    const QSize wide = strip.sizeHint();
    CHECK(strip.minimumSizeHint() == wide);
    // Higher pages make it higher; a ratio of none is not taken
    strip.setPageRatio(2.0);
    CHECK(strip.sizeHint().height() > wide.height());
    strip.setPageRatio(0.0);
    CHECK(strip.sizeHint().height() > wide.height());
    strip.setColors(Qt::white, Qt::black, QColor());
    QImage picture(400, 140, QImage::Format_RGB32);
    picture.fill(Qt::darkGreen);
    strip.setPicture(picture);
    strip.show();
    CHECK_FALSE(strip.grab().isNull());
    strip.setColors(Qt::white, Qt::black, Qt::blue);
    CHECK_FALSE(strip.grab().isNull());
}

TEST_CASE("Spread card: the view of its pages, its caption label and its pictures",
          "[gui][spread]") {
    SpreadOnCard shown;
    SpreadCard* card = shown.card;
    core::ProjectManager& pm = shown.pm;
    const QString& id = shown.id;
    shown.window.navigator.pageNumbers().countNow();
    shown.window.window.resize(1200, 900);
    shown.window.window.show();
    shown.window.tabs->setGeometry(0, 0, 1200, 900);
    REQUIRE(card->isVisible());
    CHECK_FALSE(card->grab().isNull());

    // The bar: 100%, the spine band and the frame of the area
    card->actualSizeButton()->click();
    CHECK(card->view()->actualSize());
    card->wholeSpreadButton()->click();
    CHECK_FALSE(card->view()->actualSize());
    card->foldButton()->toggle();
    CHECK(card->view()->foldShown() == card->foldButton()->isChecked());
    card->guidesButton()->toggle();
    CHECK(card->view()->guidesShown() == card->guidesButton()->isChecked());

    // Its caption: a label of the book with its number, or a label it has of its own
    card->setCaptions(SpreadCard::Captions{
        .context = [](const QString& /*id*/) { return editor::CaptionContext{}; },
        .labels = []() { return QStringList{QStringLiteral("Map"), QStringLiteral("Plate")}; }});
    card->captionBox()->setChecked(true);
    REQUIRE(card->labelBox()->count() == 3);
    card->labelBox()->setCurrentIndex(2);
    CHECK(spreadIn(pm, id).captionLabel == QStringLiteral("Plate"));
    SpreadData own = spreadIn(pm, id);
    own.captionLabel = QStringLiteral("Chart");
    own.captionText = QStringLiteral("The coast");
    REQUIRE(pm.setSpread(id, own));
    CHECK(card->labelBox()->findData(QStringLiteral("Chart")) > 0);
    CHECK(card->captionField()->text() == QStringLiteral("The coast"));
    // Back to the area in the margins and the whole picture
    card->edgeButton()->setChecked(true);
    card->marginsButton()->setChecked(true);
    CHECK_FALSE(spreadIn(pm, id).toEdges());
    card->fillButton()->setChecked(true);
    card->wholeButton()->setChecked(true);
    CHECK_FALSE(spreadIn(pm, id).fills());

    // Pictures: enough for print, enough at home, a file that cannot be read, none
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    shown.choose(pictureFile(files, QStringLiteral("large.png"), 4400, 3200),
                 QStringLiteral("Large"));
    CHECK(card->qualityText().endsWith(QStringLiteral(" dpi – enough for print")));
    CHECK_FALSE(card->grab().isNull());
    shown.choose(pictureFile(files, QStringLiteral("middle.png"), 3200, 2300),
                 QStringLiteral("Middle"));
    CHECK(card->qualityText().contains(QStringLiteral("enough for printing at home")));
    const QString broken = QDir(files.path()).filePath(QStringLiteral("broken.png"));
    {
        QFile file(broken);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("not a picture") > 0);
    }
    shown.choose(broken, QStringLiteral("Broken"));
    auto* info = card->findChild<QLabel*>(QStringLiteral("spreadFileInfo"));
    REQUIRE(info != nullptr);
    CHECK(info->text() == QStringLiteral("The file \"broken.png\" cannot be read."));
    CHECK(card->qualityText().isEmpty());
    card->pictureBox()->setCurrentIndex(0);
    CHECK(spreadIn(pm, id).picture.isEmpty());
    CHECK(info->isHidden());

    // A move waiting to be saved is saved before the card shows the book again
    card->fillButton()->setChecked(true);
    card->gutterBox()->setStoredValue(4.0);
    card->refresh();
    CHECK(spreadIn(pm, id).gutter == 4.0);
    // The keys to the list of the pictures
    shown.window.window.activateWindow();
    card->focusPicture();
    CHECK(test::waitUntil([card]() { return card->pictureBox()->hasFocus(); }));
}

TEST_CASE("Spread card: Picture from disk... adds the picture to the Workshop",
          "[gui][spread]") {
    SpreadOnCard shown;
    const SpreadCard* card = shown.card;
    const test::OwnFileDialogs ownDialogs;
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    auto* disk = card->findChild<QPushButton*>(QStringLiteral("spreadDisk"));
    REQUIRE(disk != nullptr);
    REQUIRE(disk->isEnabled());
    QStringList added;
    QObject::connect(card, &SpreadCard::materialAdded,
                     [&added](const QString& material) { added << material; });

    // A file that is no picture: the window says so
    const QString text = QDir(files.path()).filePath(QStringLiteral("notes.txt"));
    {
        QFile file(text);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("notes") > 0);
    }
    QStringList said;
    CHECK(test::answering([disk]() { disk->click(); },
                          gui::dialogs::MessageDialog::Answer::Accept, said, text) == 2);
    REQUIRE(said.size() == 2);
    CHECK(said.at(1).contains(QStringLiteral("is not a picture Kalahari can show")));
    CHECK(added.isEmpty());

    // A picture: in the Workshop, the picture of the spread
    const QString source = pictureFile(files, QStringLiteral("dunes.png"), 900, 300);
    said.clear();
    CHECK(test::answering([disk]() { disk->click(); },
                          gui::dialogs::MessageDialog::Answer::Accept, said, source) == 1);
    REQUIRE(added.size() == 1);
    CHECK(spreadIn(shown.pm, shown.id).picture == added.at(0));
    const core::ProjectElement* material = shown.pm.findElement(added.at(0));
    REQUIRE(material != nullptr);
    CHECK(material->title == QStringLiteral("dunes"));
}
