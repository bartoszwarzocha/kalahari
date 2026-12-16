// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_publishing_card_commands.cpp
/// @brief The card For Publishers: its command bar, the menu and the keys of the versions, the
///        texts written elsewhere, the preview of the set and the fields of a sentence

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/context_menu_reader.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/gui/publishing_test_utils.h"
#include "kalahari_tests/test_support/window_parts.h"

#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/cover_material.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/publishing_texts.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/clipboard_handler.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/panels/publishing_card_panel.h"
#include "kalahari/gui/widgets/publishing_set_view.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QPointF>
#include <QPushButton>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QToolButton>
#include <QWidget>

#include <string>

namespace core = kalahari::core;
namespace editor = kalahari::editor;
namespace gui = kalahari::gui;
namespace test = kalahari::test;

using core::CoverMaterial;
using core::PublishingTexts;
using gui::PublishingCardPanel;
using gui::dialogs::MessageDialog;

namespace {

/// Press and release @p key with @p modifiers on @p widget
void press(QWidget* widget, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    REQUIRE(widget != nullptr);
    QKeyEvent down(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &down);
    QKeyEvent up(QEvent::KeyRelease, key, modifiers);
    QApplication::sendEvent(widget, &up);
}

/// Type @p text in @p field as the writer does: the field gets it and says it was edited
void type(QLineEdit* field, const QString& text) {
    REQUIRE(field != nullptr);
    field->setText(text);
    emit field->textEdited(text);
}

/// The text of the version shown on @p card
std::string textOf(const PublishingCardPanel& card) {
    return card.getBookEditor()->plainText().trimmed().toStdString();
}

/// The version of @p versions shown as @p text; nullptr: none
const QListWidgetItem* itemShown(const QListWidget& versions, const QString& text) {
    const QList<QListWidgetItem*> found = versions.findItems(text, Qt::MatchExactly);
    return found.size() == 1 ? found.constFirst() : nullptr;
}

/// The texts of the items of a menu, "-" for a separator
QStringList textsOf(const QList<test::MenuItem>& items) {
    QStringList texts;
    for (const test::MenuItem& item : items) {
        texts << (item.separator ? QStringLiteral("-") : item.text);
    }
    return texts;
}

/// What the card says on the page of a part without versions
QString emptyTextOf(const PublishingCardPanel& card) {
    const auto* label = card.findChild<QLabel*>(QStringLiteral("publishingEmpty"));
    REQUIRE(label != nullptr);
    return label->text();
}

/// The button under a text written elsewhere: Show in the Cover, Open
QPushButton* outsideButtonOf(const PublishingCardPanel& card) {
    auto* button = card.findChild<QPushButton*>(QStringLiteral("publishingOutsideOpen"));
    REQUIRE(button != nullptr);
    return button;
}

/// What the card asks of its window (the test target does not link Qt6::Test, QSignalSpy)
struct Asked {
    int print = 0;
    int exportSet = 0;
    int settings = 0;
    QStringList cover;  ///< The versions to show in the Cover

    explicit Asked(const PublishingCardPanel& card) {
        QObject::connect(&card, &PublishingCardPanel::requestPrintSet, [this]() { ++print; });
        QObject::connect(&card, &PublishingCardPanel::requestExportSet,
                         [this]() { ++exportSet; });
        QObject::connect(&card, &PublishingCardPanel::settingsRequested,
                         [this]() { ++settings; });
        QObject::connect(&card, &PublishingCardPanel::requestShowInCover,
                         [this](const QString& id) { cover << id; });
    }
};

/// Two synopses of a new novel, the first chosen for the set with its text, the card open on it
/// in a window shown
struct ShownCard {
    const test::PublishingSettings kept;
    test::OpenNovel novel{QStringLiteral("Sand")};
    core::ProjectManager& pm = novel.pm;
    const QString chosen =
        test::addPublishingText(PublishingTexts::SYNOPSIS, QStringLiteral("Synopsis – short"),
                                QStringLiteral("Leila crosses the desert."));
    const QString other =
        test::addPublishingText(PublishingTexts::SYNOPSIS, QStringLiteral("Synopsis – long"),
                                QStringLiteral("Leila crosses the desert and the sea."));
    test::Window window;
    PublishingCardPanel* card = nullptr;

    ShownCard() {
        REQUIRE(pm.setPublishingState(chosen, QString::fromLatin1(PublishingTexts::CHOSEN)));
        window.window.resize(1200, 800);
        window.window.show();
        window.tabs->setGeometry(0, 0, 1200, 800);
        card = window.navigator.openPublishingCard(chosen, false);
        REQUIRE(card != nullptr);
        REQUIRE(card->versionId() == chosen);
    }

    /// Click the command @p name of the bar of the card
    void click(const char* name) const {
        QToolButton* button = card->commandButton(QString::fromLatin1(name));
        REQUIRE(button != nullptr);
        REQUIRE(button->isEnabled());
        button->click();
    }

    /// What the status bar says
    [[nodiscard]] QString said() const { return window.statusBar.currentMessage(); }

    /// The state of version @p id
    [[nodiscard]] QString stateOf(const QString& id) const {
        const core::ProjectElement* version = pm.findElement(id);
        REQUIRE(version != nullptr);
        return version->publishing.state;
    }

    /// The title of version @p id
    [[nodiscard]] QString titleOf(const QString& id) const {
        const core::ProjectElement* version = pm.findElement(id);
        REQUIRE(version != nullptr);
        return version->title;
    }
};

}  // namespace

TEST_CASE("For Publishers: the command bar adds, copies, rejects and chooses the versions",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    const ShownCard shown;
    PublishingCardPanel* card = shown.card;
    const core::ProjectManager& pm = shown.pm;
    const QListWidget& versions = *card->versionList();
    REQUIRE(versions.count() == 2);

    // New Version: an empty one, numbered after the others
    shown.click("new");
    CHECK(versions.count() == 3);
    CHECK(shown.titleOf(card->versionId()) == QStringLiteral("Synopsis – version 3"));
    CHECK(textOf(*card).empty());

    // Copy of the Version: the text of the version shown, as a draft
    REQUIRE(card->showVersion(shown.chosen, false));
    shown.click("copy");
    const QString copy = card->versionId();
    CHECK(shown.titleOf(copy) == QStringLiteral("Synopsis – short – copy"));
    CHECK(shown.stateOf(copy).isEmpty());
    CHECK(textOf(*card) == "Leila crosses the desert.");

    // Reject: the version struck through; again: a draft
    shown.click("reject");
    CHECK(shown.stateOf(copy) == QLatin1String(PublishingTexts::REJECTED));
    const QListWidgetItem* rejected = itemShown(versions, QStringLiteral("Synopsis – short – copy"));
    REQUIRE(rejected != nullptr);
    CHECK(rejected->font().strikeOut());
    CHECK(rejected->data(Qt::AccessibleDescriptionRole).toString() == QStringLiteral("rejected"));
    CHECK(card->commandButton(QStringLiteral("reject"))->toolTip() ==
          QStringLiteral("Restore as a Draft"));
    shown.click("reject");
    CHECK(shown.stateOf(copy).isEmpty());
    const QListWidgetItem* draft = itemShown(versions, QStringLiteral("Synopsis – short – copy"));
    REQUIRE(draft != nullptr);
    CHECK_FALSE(draft->font().strikeOut());
    CHECK(card->commandButton(QStringLiteral("reject"))->toolTip() == QStringLiteral("Reject"));

    // Choose for the Set: in the set in place of the version chosen before; again: a draft
    shown.click("choose");
    CHECK(shown.stateOf(copy) == QLatin1String(PublishingTexts::CHOSEN));
    CHECK(shown.stateOf(shown.chosen).isEmpty());
    CHECK(itemShown(versions, QStringLiteral("Synopsis – short – copy ★")) != nullptr);
    shown.click("choose");
    CHECK(shown.stateOf(copy).isEmpty());
    CHECK(itemShown(versions, QStringLiteral("Synopsis – short – copy")) != nullptr);

    // Copy the Text: the clipboard has it, the status bar says so
    QApplication::clipboard()->clear();
    shown.click("copyText");
    CHECK(QApplication::clipboard()->text() == QStringLiteral("Leila crosses the desert."));
    CHECK(shown.said() == QStringLiteral("The text is copied to the clipboard"));

    // Undo and Redo of the text written in the card
    test::write(*card, QStringLiteral("Leila crosses the sea."));
    shown.click("undo");
    CHECK(textOf(*card) == "Leila crosses the desert.");
    shown.click("redo");
    CHECK(textOf(*card) == "Leila crosses the sea.");

    // Earlier and Later move the part in the set, its tile with it
    const QString synopsis = QString::fromLatin1(PublishingTexts::SYNOPSIS);
    const qsizetype place = pm.publishingSet().parts().indexOf(synopsis);
    REQUIRE(place > 0);
    shown.click("earlier");
    CHECK(pm.publishingSet().parts().indexOf(synopsis) == place - 1);
    CHECK(card->tileParts() == pm.publishingSet().parts());
    shown.click("later");
    CHECK(pm.publishingSet().parts().indexOf(synopsis) == place);

    // Print Set, Export Set and the gear are the window's
    const Asked asked(*card);
    shown.click("print");
    shown.click("export");
    shown.click("settings");
    CHECK(asked.print == 1);
    CHECK(asked.exportSet == 1);
    CHECK(asked.settings == 1);
}

TEST_CASE("For Publishers: Copy All and Export Set ask about the points with no fragment",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    const ShownCard shown;
    PublishingCardPanel* card = shown.card;
    core::SettingsManager::getInstance().set<bool>(PublishingTexts::POINT_WARNINGS_SETTING, true);
    // A synopsis of five steps in the set, none of them linked to its text
    const QString steps = test::addPublishingText(
        PublishingTexts::SYNOPSIS, QStringLiteral("Synopsis – five steps"),
        QStringLiteral("Leila crosses the desert."), QStringLiteral("kalahari.novel:one_page"));
    REQUIRE(shown.pm.setPublishingState(steps, QString::fromLatin1(PublishingTexts::CHOSEN)));
    REQUIRE(card->showVersion(shown.other, false));
    const Asked asked(*card);
    const auto clickOn = [card](const char* name) {
        return [card, name]() { card->commandButton(QString::fromLatin1(name))->click(); };
    };
    QStringList said;

    // Back to the Synopsis: nothing is copied, the card shows the synopsis of the set
    QApplication::clipboard()->clear();
    CHECK(test::answering(clickOn("copyAll"), MessageDialog::Answer::Cancel, said) == 1);
    REQUIRE(said.size() == 1);
    CHECK(said.constFirst().startsWith(QStringLiteral("Points with No Fragment in the Text")));
    CHECK(said.constFirst().contains(QStringLiteral("– Hero and world")));
    CHECK(card->versionId() == steps);
    CHECK(QApplication::clipboard()->text().isEmpty());

    // Copy Anyway: the whole set in the clipboard, the status bar says so
    REQUIRE(card->showVersion(shown.other, false));
    CHECK(test::answering(clickOn("copyAll"), MessageDialog::Answer::Accept, said) == 1);
    CHECK(QApplication::clipboard()->text().startsWith(QStringLiteral("Sand")));
    CHECK(QApplication::clipboard()->text().contains(QStringLiteral("Leila crosses the desert.")));
    CHECK(shown.said() == QStringLiteral("Copied the set for the publisher"));

    // Export Set: back to the synopsis, or exported anyway
    REQUIRE(card->showVersion(shown.other, false));
    CHECK(test::answering(clickOn("export"), MessageDialog::Answer::Cancel, said) == 1);
    CHECK(asked.exportSet == 0);
    CHECK(card->versionId() == steps);
    CHECK(test::answering(clickOn("export"), MessageDialog::Answer::Accept, said) == 1);
    CHECK(asked.exportSet == 1);

    // Without the warnings the set goes out at once
    core::SettingsManager::getInstance().set<bool>(PublishingTexts::POINT_WARNINGS_SETTING, false);
    CHECK(test::answering(clickOn("export"), MessageDialog::Answer::Cancel, said) == 0);
    CHECK(asked.exportSet == 2);
}

TEST_CASE("For Publishers: the menu of a version and the keys of the versions and the tiles",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    ShownCard shown;
    PublishingCardPanel* card = shown.card;
    QListWidget* versions = card->versionList();
    test::ContextMenuReader reader(card);

    // The menu key: the commands of a version written in the card
    press(versions, Qt::Key_Menu);
    REQUIRE(reader.menusRead() == 1);
    CHECK(textsOf(reader.items()) ==
          (QStringList{QStringLiteral("Choose for the &Set"), QStringLiteral("&Reject"),
                       QStringLiteral("Re&name (F2)"), QStringLiteral("Cop&y of the Version"),
                       QStringLiteral("Copy the &Text"), QStringLiteral("-"),
                       QStringLiteral("&Delete (Delete)")}));

    // Reject from the menu, Restore as a Draft from the menu of Shift+F10
    reader.chooseItem(QStringLiteral("&Reject"));
    press(versions, Qt::Key_Menu);
    CHECK(shown.stateOf(shown.chosen) == QLatin1String(PublishingTexts::REJECTED));
    reader.chooseItem(QStringLiteral("Restore as a &Draft"));
    press(versions, Qt::Key_F10, Qt::ShiftModifier);
    CHECK(reader.menusRead() == 3);
    CHECK(shown.stateOf(shown.chosen).isEmpty());

    // Copy of the Version, Copy the Text and Choose for the Set from the menu
    reader.chooseItem(QStringLiteral("Cop&y of the Version"));
    press(versions, Qt::Key_Menu);
    const QString copy = card->versionId();
    CHECK(shown.titleOf(copy) == QStringLiteral("Synopsis – short – copy"));
    QApplication::clipboard()->clear();
    reader.chooseItem(QStringLiteral("Copy the &Text"));
    press(versions, Qt::Key_Menu);
    CHECK(QApplication::clipboard()->text() == QStringLiteral("Leila crosses the desert."));
    reader.chooseItem(QStringLiteral("Choose for the &Set"));
    press(versions, Qt::Key_Menu);
    CHECK(shown.stateOf(copy) == QLatin1String(PublishingTexts::CHOSEN));

    // Rename (F2) from the menu: the title typed in the list
    reader.chooseItem(QStringLiteral("Re&name (F2)"));
    press(versions, Qt::Key_Menu);
    auto* title = versions->findChild<QLineEdit*>();
    REQUIRE(title != nullptr);
    title->setText(QStringLiteral("Synopsis – final"));
    press(title, Qt::Key_Return);
    // The list closes the field after Enter, then the book takes the title
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    CHECK(shown.titleOf(copy) == QStringLiteral("Synopsis – final"));
    CHECK(itemShown(*versions, QStringLiteral("Synopsis – final ★")) != nullptr);

    // Delete from the menu and with the key: the window of the Navigator asks first
    reader.chooseItem(QStringLiteral("&Delete (Delete)"));
    CHECK(test::accepting([versions]() { press(versions, Qt::Key_Menu); }) == 1);
    CHECK(shown.pm.findElement(copy) == nullptr);
    CHECK(versions->count() == 2);
    const QString shownNow = card->versionId();
    REQUIRE_FALSE(shownNow.isEmpty());
    CHECK(test::accepting([versions]() { press(versions, Qt::Key_Delete); }) == 1);
    CHECK(shown.pm.findElement(shownNow) == nullptr);
    CHECK(versions->count() == 1);

    // Enter goes to the text, Esc to the tile of the part
    shown.window.window.activateWindow();
    const QString synopsis = QString::fromLatin1(PublishingTexts::SYNOPSIS);
    press(versions, Qt::Key_Return);
    CHECK(test::waitUntil([card]() { return card->getBookEditor()->hasFocus(); }));
    press(versions, Qt::Key_Escape);
    CHECK(test::waitUntil([card, &synopsis]() { return card->tile(synopsis)->hasFocus(); }));

    // Home and End choose the first and the last part, Enter goes to the versions of a part
    press(card->tile(synopsis), Qt::Key_Home);
    CHECK(card->part() == card->tileParts().constFirst());
    press(card->tile(card->part()), Qt::Key_End);
    CHECK(card->part() == card->tileParts().constLast());
    press(card->tile(synopsis), Qt::Key_Return);
    CHECK(card->part() == synopsis);
    CHECK(test::waitUntil([versions]() { return versions->hasFocus(); }));

    // The mouse on a tile chooses its part
    const QString pitch = QString::fromLatin1(PublishingTexts::PITCH);
    QFrame* tile = card->tile(pitch);
    REQUIRE(tile != nullptr);
    QMouseEvent down(QEvent::MouseButtonPress, QPointF(4, 4), tile->mapToGlobal(QPointF(4, 4)),
                     Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(tile, &down);
    CHECK(card->part() == pitch);
    CHECK(emptyTextOf(*card) ==
          QStringLiteral("This part has no version yet. Insert or New Version adds the first."));
}

TEST_CASE("For Publishers: a tagline, a description and the note about the author come from "
          "elsewhere",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    ShownCard shown;
    core::ProjectManager& pm = shown.pm;
    PublishingCardPanel* card = shown.card;
    QListWidget* versions = card->versionList();
    const QString taglinePart = QString::fromLatin1(PublishingTexts::TAGLINE);
    const QString tagline = test::addCoverText(QStringLiteral("Tagline 1"), CoverMaterial::TAGLINE,
                                               QStringLiteral("Water is life."));
    const QString rejected = test::addCoverText(
        QStringLiteral("Tagline 2"), CoverMaterial::TAGLINE, QStringLiteral("Sand is death."));
    REQUIRE(pm.setCoverState(rejected, QString::fromLatin1(CoverMaterial::REJECTED)));
    const Asked asked(*card);

    // A tagline: its text, where it comes from and the way there
    REQUIRE(card->showVersion(tagline, true));
    CHECK(card->part() == taglinePart);
    CHECK(card->outsideText()->text() == QStringLiteral("Water is life."));
    CHECK(card->outsideText()->isVisibleTo(card));
    QPushButton* open = outsideButtonOf(*card);
    CHECK(open->text() == QStringLiteral("Show in the &Cover"));
    open->click();
    CHECK(asked.cover == QStringList{tagline});
    // The tagline rejected in the Cover is struck through
    const QListWidgetItem* struck = itemShown(*versions, QStringLiteral("Tagline 2"));
    REQUIRE(struck != nullptr);
    CHECK(struck->font().strikeOut());

    // Insert adds no tagline: it is written in the Cover
    press(versions, Qt::Key_Insert);
    CHECK(shown.said() == QStringLiteral("A tagline and a description are written in the Cover."));
    CHECK(versions->count() == 2);

    // Its menu has no commands of a version written in the card, and Show in the Cover
    test::ContextMenuReader reader(card);
    reader.chooseItem(QStringLiteral("Show in the &Cover"));
    press(versions, Qt::Key_Menu);
    CHECK(textsOf(reader.items()) ==
          (QStringList{QStringLiteral("Choose for the &Set"), QStringLiteral("Copy the &Text"),
                       QStringLiteral("-"), QStringLiteral("Show in the &Cover")}));
    CHECK(asked.cover == (QStringList{tagline, tagline}));
    QApplication::clipboard()->clear();
    shown.click("copyText");
    CHECK(QApplication::clipboard()->text() == QStringLiteral("Water is life."));

    // Space picks it for the set; again: the set no longer picks it
    press(versions, Qt::Key_Space);
    CHECK(pm.publishingSet().picks.value(taglinePart) == tagline);
    CHECK(itemShown(*versions, QStringLiteral("Tagline 1 ★")) != nullptr);
    press(versions, Qt::Key_Space);
    CHECK_FALSE(pm.publishingSet().picks.contains(taglinePart));
    CHECK(itemShown(*versions, QStringLiteral("Tagline 1")) != nullptr);

    // A description without versions has no text yet
    card->showPart(QString::fromLatin1(PublishingTexts::BLURB), false);
    CHECK(versions->count() == 0);
    CHECK(emptyTextOf(*card) == QStringLiteral("This part has no text yet."));

    // The note about the author of the back part: its one version, opened in a tab of its own
    const core::KindRef about = core::ProjectManager::installedBookTypes().findKind(
        QStringLiteral("kalahari.base"), QStringLiteral("about_author"));
    const QString note =
        pm.addElement(about, QStringLiteral("About the Author"), core::BookPlace::Back);
    REQUIRE_FALSE(note.isEmpty());
    pm.setChapterContent(note, QStringLiteral("<kml><p>She lives by the sea.</p></kml>"));
    REQUIRE(pm.saveChapterContent(note));
    REQUIRE(card->showVersion(note, false));
    CHECK(card->part() == QLatin1String(PublishingTexts::ABOUT_AUTHOR));
    REQUIRE(versions->count() == 1);
    CHECK(versions->item(0)->text() == QStringLiteral("About the Author ★"));
    CHECK(card->outsideText()->text() == QStringLiteral("She lives by the sea."));
    CHECK(open->text() == QStringLiteral("&Open"));
    open->click();
    CHECK(shown.window.tabs->currentWidget()->property("elementId").toString() == note);

    // A chapter and an element the book does not have are no versions
    CHECK_FALSE(card->showVersion(shown.novel.chapterId, false));
    CHECK_FALSE(card->showVersion(QStringLiteral("nothing"), false));
}

TEST_CASE("For Publishers: the preview of the set in place of the versions",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    const ShownCard shown;
    const PublishingCardPanel* card = shown.card;
    const gui::PublishingSetView* preview = card->preview();
    const QString pitch = QString::fromLatin1(PublishingTexts::PITCH);

    // The preview of the whole set in place of the versions and the text
    shown.click("preview");
    CHECK(preview->isVisibleTo(card));
    CHECK_FALSE(card->versionList()->isVisibleTo(card));
    CHECK(preview->parts() == card->tileParts());
    CHECK(preview->current() == QLatin1String(PublishingTexts::SYNOPSIS));
    REQUIRE(preview->card(pitch) != nullptr);
    CHECK(preview->card(pitch)->textLabel()->text() ==
          QStringLiteral("The book has no such text yet."));

    // A sentence chosen meanwhile is in the preview at once
    const QString sentence = test::addPublishingText(
        PublishingTexts::PITCH, QStringLiteral("Sentence – version 1"),
        QStringLiteral("When the well runs dry, Leila must go."));
    REQUIRE(shown.pm.setPublishingState(sentence, QString::fromLatin1(PublishingTexts::CHOSEN)));
    REQUIRE(preview->card(pitch) != nullptr);
    CHECK(preview->card(pitch)->textLabel()->text() ==
          QStringLiteral("When the well runs dry, Leila must go."));

    // Enter on a part of the preview: back to its versions
    press(preview->card(pitch), Qt::Key_Return);
    CHECK_FALSE(preview->isVisibleTo(card));
    CHECK_FALSE(card->commandButton(QStringLiteral("preview"))->isChecked());
    CHECK(card->part() == pitch);
    CHECK(card->versionList()->count() == 1);
}

TEST_CASE("For Publishers: the fields of a sentence are saved when the writer leaves them",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    ShownCard shown;
    core::ProjectManager& pm = shown.pm;
    PublishingCardPanel* card = shown.card;
    const QString pitch = pm.addPublishingText(QString::fromLatin1(PublishingTexts::PITCH),
                                               QStringLiteral("kalahari.novel:when_must"),
                                               QStringLiteral("Sentence – version 1"));
    REQUIRE_FALSE(pitch.isEmpty());
    REQUIRE(card->showVersion(pitch, false));
    const auto fieldOf = [&pm, &pitch](const char* field) {
        const core::ProjectElement* sentence = pm.findElement(pitch);
        REQUIRE(sentence != nullptr);
        return sentence->publishing.fields.value(QString::fromLatin1(field));
    };

    // Typed, not saved yet; a change of the book meanwhile keeps what was typed
    type(card->field(QStringLiteral("hero")), QStringLiteral("Leila"));
    CHECK(fieldOf("hero").isEmpty());
    REQUIRE(pm.renameElement(shown.other, QStringLiteral("Synopsis – longer")));
    REQUIRE(card->field(QStringLiteral("hero")) != nullptr);
    CHECK(card->field(QStringLiteral("hero"))->text() == QStringLiteral("Leila"));
    // Enter in the field saves it
    press(card->field(QStringLiteral("hero")), Qt::Key_Return);
    CHECK(fieldOf("hero") == QStringLiteral("Leila"));
    // So does the card saved before the moment passes
    type(card->field(QStringLiteral("goal")), QStringLiteral("find water"));
    CHECK(card->saveNow());
    CHECK(fieldOf("goal") == QStringLiteral("find water"));

    // The versions keep the keys while the book changes
    shown.window.window.activateWindow();
    QListWidget* versions = card->versionList();
    versions->setFocus();
    REQUIRE(test::waitUntil([versions]() { return versions->hasFocus(); }));
    REQUIRE(pm.renameElement(pitch, QStringLiteral("Sentence – final")));
    CHECK(versions->hasFocus());
    CHECK(itemShown(*versions, QStringLiteral("Sentence – final")) != nullptr);
}

TEST_CASE("For Publishers: a text changed elsewhere and not saved yet is shown and saved",
          "[gui][publishing][publishingcard]") {
    gui::registerAllIcons();
    const ShownCard shown;
    core::ProjectManager& pm = shown.pm;
    const PublishingCardPanel* card = shown.card;
    // Replace All in Book changed a version not open: the card shows the change and saves it
    pm.setChapterContent(shown.other, editor::ClipboardHandler::textToKml(
                                          QStringLiteral("Leila finds the sea.")));
    REQUIRE(pm.hasUnsavedText(shown.other));
    REQUIRE(shown.card->showVersion(shown.other, false));
    CHECK(textOf(*card) == "Leila finds the sea.");
    CHECK_FALSE(pm.hasUnsavedText(shown.other));
    CHECK(pm.savedChapterText(shown.other).contains(QStringLiteral("Leila finds the sea.")));
}
