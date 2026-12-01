// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_own_field_windows.cpp
/// @brief The writer's own fields in their windows: the tab Own of Insert > Field... with New
///        Field..., Change... and Delete, the window of a field of a series, and the window that
///        asks how to delete a field the texts have

#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/text_fields.h>
#include <kalahari/gui/dialogs/field_dialogs.h>
#include <kalahari/gui/field_coordinator.h>
#include <kalahari/gui/own_fields.h>
#include <kalahari/gui/panels/editor_panel.h>

#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPushButton>
#include <QRadioButton>
#include <QString>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVariant>

#include <functional>
#include <optional>

namespace core = kalahari::core;
namespace editor = kalahari::editor;
namespace gui = kalahari::gui;
namespace test = kalahari::test;
namespace own_fields = kalahari::gui::own_fields;
using gui::FieldCoordinator;
using gui::OwnField;
using gui::dialogs::DeleteOwnFieldDialog;
using gui::dialogs::FieldDialog;
using gui::dialogs::OwnFieldDialog;

namespace {

/// A field of the book
OwnField bookField(const QString& name, const QString& value,
                   const QString& description = QString()) {
    OwnField field;
    field.id = own_fields::newId();
    field.name = name;
    field.value = value;
    field.description = description;
    return field;
}

/// Run @p command; the window of type @p Dialog it shows is answered by @p answer (which
/// chooses in it and accepts or rejects it); a window it opens is answered in the same way
/// @return Whether the window showed
template <typename Dialog>
bool answering(const std::function<void()>& command, const std::function<void(Dialog&)>& answer) {
    bool shown = false;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown, &answer]() {
        auto* dialog = qobject_cast<Dialog*>(test::shownDialog());
        if (dialog == nullptr || dialog->property("handled").toBool()) {
            return;
        }
        dialog->setProperty("handled", true);
        shown = true;
        answer(*dialog);
    });
    timer.start();
    command();
    return shown;
}

/// The texts of row @p row of the own fields of @p dialog: name, value, where it is saved
QStringList rowOf(const FieldDialog& dialog, int row) {
    const QTreeWidgetItem* item = dialog.ownList()->topLevelItem(row);
    REQUIRE(item != nullptr);
    return {item->text(0), item->text(1), item->text(2)};
}

/// The shown note under the list of the tab Own of @p dialog; empty: none
QString ownNoteOf(const FieldDialog& dialog) {
    const QWidget* page = dialog.ownList()->parentWidget();
    for (const QLabel* label : page->findChildren<QLabel*>(Qt::FindDirectChildrenOnly)) {
        if (!label->isHidden() && !label->text().isEmpty()) {
            return label->text();
        }
    }
    return {};
}

/// The buttons of the tab Own of @p dialog: New Field..., Change..., Delete
QList<QPushButton*> ownButtonsOf(const FieldDialog& dialog) {
    return dialog.ownList()->parentWidget()->findChildren<QPushButton*>();
}

}  // namespace

TEST_CASE("Own fields: the tab Own of Insert > Field... makes, changes and deletes them",
          "[gui][fields][own]") {
    const test::OpenNovel book(QStringLiteral("Sand"));
    core::ProjectManager& pm = book.pm;
    const OwnField narrator =
        bookField(QStringLiteral("Narrator"), QStringLiteral("Ilias"),
                  QStringLiteral("Who tells the story"));
    REQUIRE(own_fields::add(pm, narrator));
    const OwnField publisher = bookField(QStringLiteral("Publisher"), QString());
    REQUIRE(own_fields::add(pm, publisher));

    test::Window window;
    editor::BookEditor* text = nullptr;
    FieldCoordinator fields(test::book(), test::commands(), window.tabs,
                            [&text]() { return text; }, &window.window);
    fields.connectCommands();
    QString notice;
    fields.setNoticeShower([&notice](gui::EditorPanel* /*editor*/, const QString& message,
                                     const QString& /*actionText*/,
                                     const QString& /*actionToolTip*/,
                                     const std::function<void()>& /*action*/) {
        notice = message;
    });
    window.writeChapter(book.chapterId, QStringLiteral("By "));
    text = window.editor(window.tabs->currentIndex())->getBookEditor();
    text->setCursorPosition(editor::CursorPosition{.paragraph = 0, .offset = 3});
    REQUIRE(text->insertField({.type = editor::FieldType::Custom,
                               .format = QString(),
                               .key = narrator.id,
                               .name = narrator.name}));
    CHECK_FALSE(fields.insertOwnField(nullptr));

    bool inserted = false;
    CHECK(answering<FieldDialog>(
        [&fields, &text, &inserted, &narrator]() {
            inserted = fields.insertOwnField(text, narrator.id);
        },
        [&pm, &narrator, &publisher, &notice](FieldDialog& dialog) {
            // The tab Own, the field asked for chosen; a field without a value shows its name
            auto* tabs = dialog.findChild<QTabWidget*>();
            REQUIRE(tabs != nullptr);
            CHECK(tabs->currentIndex() == dialog.ownTab());
            const QTreeWidget* list = dialog.ownList();
            REQUIRE(list->topLevelItemCount() == 2);
            CHECK(dialog.chosenOwnField() == narrator.id);
            CHECK(rowOf(dialog, 0) == QStringList{QStringLiteral("Narrator"),
                                                  QStringLiteral("Ilias"), QStringLiteral("book")});
            CHECK(list->topLevelItem(0)->toolTip(1) == QStringLiteral("Who tells the story"));
            CHECK(rowOf(dialog, 1).at(1) == QStringLiteral("no value – in the text [Publisher]"));
            CHECK(ownNoteOf(dialog).isEmpty());
            // Another tab and back: the field chosen stays
            tabs->setCurrentIndex(0);
            CHECK(dialog.field().type == editor::FieldType::BookTitle);
            tabs->setCurrentIndex(dialog.ownTab());
            CHECK(dialog.field().key == narrator.id);

            // New Field...: a name it needs, not that of another field
            CHECK(answering<OwnFieldDialog>([&dialog]() { dialog.newOwnField(); },
                                            [](OwnFieldDialog& own) {
                CHECK(own.acceptButton()->text() == QStringLiteral("Add"));
                CHECK(own.seriesChoice() == nullptr);
                own.acceptButton()->click();
                CHECK(own.isVisible());
                CHECK(test::textsOf(own).contains(QStringLiteral("The field needs a name.")));
                own.nameField()->setText(QStringLiteral(" narrator "));
                own.acceptButton()->click();
                CHECK(own.isVisible());
                CHECK(test::textsOf(own).contains(
                    QStringLiteral("The book already has a field of this name.")));
                own.nameField()->setText(QStringLiteral("City"));
                own.valueField()->setText(QStringLiteral("Cairo"));
                own.acceptButton()->click();
            }));
            REQUIRE(list->topLevelItemCount() == 3);
            const QString city = dialog.chosenOwnField();
            REQUIRE(own_fields::find(pm, city));
            CHECK(own_fields::find(pm, city)->value == QStringLiteral("Cairo"));
            // A new field not made: the list stays
            CHECK(answering<OwnFieldDialog>([&dialog]() { dialog.newOwnField(); },
                                            [](OwnFieldDialog& own) { own.reject(); }));
            CHECK(list->topLevelItemCount() == 3);

            // Change...: the field chosen; closed or saved without a change, it stays
            CHECK(answering<OwnFieldDialog>([&dialog]() { dialog.changeOwnField(); },
                                            [](OwnFieldDialog& own) {
                CHECK(own.nameField()->text() == QStringLiteral("City"));
                own.valueField()->setText(QStringLiteral("Siwa"));
                own.acceptButton()->click();
            }));
            CHECK(own_fields::find(pm, city)->value == QStringLiteral("Siwa"));
            CHECK(dialog.chosenOwnField() == city);
            CHECK(answering<OwnFieldDialog>(
                [&dialog]() { dialog.changeOwnField(); },
                [](OwnFieldDialog& own) { own.acceptButton()->click(); }));

            // Delete: a field the texts do not have goes at once, the one after it chosen
            REQUIRE(list->currentItem() == list->topLevelItem(0));
            dialog.deleteOwnField();
            CHECK_FALSE(own_fields::find(pm, city));
            CHECK(list->topLevelItemCount() == 2);
            // A field the text has: the window asks what its places become
            CHECK(dialog.chosenOwnField() == narrator.id);
            CHECK(answering<DeleteOwnFieldDialog>([&dialog]() { dialog.deleteOwnField(); },
                                                  [](DeleteOwnFieldDialog& asked) {
                CHECK(asked.message().startsWith(
                    QStringLiteral("Delete the field “Narrator”?\nThe field is in the text")));
                CHECK(asked.asText());
                asked.reject();
            }));
            CHECK(own_fields::find(pm, narrator.id));
            CHECK(answering<DeleteOwnFieldDialog>([&dialog]() { dialog.deleteOwnField(); },
                                                  [](DeleteOwnFieldDialog& asked) {
                asked.emptyChoice()->click();
                CHECK_FALSE(asked.asText());
                asked.acceptButton()->click();
            }));
            CHECK_FALSE(own_fields::find(pm, narrator.id));
            CHECK(notice.contains(QStringLiteral("Narrator")));
            CHECK(list->topLevelItemCount() == 1);

            // Insert: the own field chosen
            CHECK(dialog.chosenOwnField() == publisher.id);
            dialog.acceptButton()->click();
        }));
    CHECK(inserted);
    CHECK(editor::customFieldCount(*text->textDocument(), publisher.id) == 1);
    CHECK(editor::customFieldCount(*text->textDocument(), narrator.id) == 1);
}

TEST_CASE("Own fields: the tab Own of a text outside a book, of a book without them, of a book "
          "open to read",
          "[gui][fields][own]") {
    FieldDialog::Data data;
    data.field.type = editor::FieldType::Custom;

    SECTION("a text outside a book has none") {
        const FieldDialog dialog(data);
        CHECK(ownNoteOf(dialog) == QStringLiteral("A text outside a book has no own fields."));
        for (const QPushButton* button : ownButtonsOf(dialog)) {
            CHECK_FALSE(button->isEnabled());
        }
        CHECK_FALSE(dialog.acceptButton()->isEnabled());
    }

    SECTION("a book without them: New Field... makes one") {
        QList<OwnField> made;
        data.ownFields = [&made]() { return made; };
        data.newOwnField = [&made]() {
            made.append(bookField(QStringLiteral("Weather"), QStringLiteral("rain")));
            return made.constLast().id;
        };
        data.changeOwnField = [](const QString& /*id*/) { return false; };
        data.deleteOwnField = [](const QString& /*id*/) { return false; };
        FieldDialog dialog(data);
        CHECK(ownNoteOf(dialog).startsWith(QStringLiteral("The book has no own fields yet.")));
        CHECK_FALSE(dialog.acceptButton()->isEnabled());
        dialog.newOwnField();
        CHECK(dialog.chosenOwnField() == made.constFirst().id);
        CHECK(ownNoteOf(dialog).isEmpty());
        CHECK(dialog.acceptButton()->isEnabled());
        // Nothing changed nor deleted: the list stays
        dialog.changeOwnField();
        dialog.deleteOwnField();
        CHECK(dialog.ownList()->topLevelItemCount() == 1);
        // A double click on a field inserts it
        Q_EMIT dialog.ownList()->itemActivated(dialog.ownList()->topLevelItem(0), 0);
        CHECK(dialog.result() == QDialog::Accepted);
    }

    SECTION("a book open to read: its fields, not to change") {
        const OwnField weather = bookField(QStringLiteral("Weather"), QStringLiteral("rain"));
        data.ownFields = [&weather]() { return QList<OwnField>{weather}; };
        int asked = 0;
        data.newOwnField = [&asked]() {
            ++asked;
            return QString();
        };
        data.whyOwnFieldsFixed = QStringLiteral("The book is open to read.");
        FieldDialog dialog(data);
        CHECK(ownNoteOf(dialog) == QStringLiteral("The book is open to read."));
        for (const QPushButton* button : ownButtonsOf(dialog)) {
            CHECK_FALSE(button->isEnabled());
            CHECK(button->toolTip() == QStringLiteral("The book is open to read."));
        }
        dialog.newOwnField();
        dialog.changeOwnField();
        dialog.deleteOwnField();
        CHECK(asked == 0);  // New Field... of a book open to read asks for nothing
        CHECK(dialog.acceptButton()->isEnabled());
    }
}

TEST_CASE("Own fields: the window of a field of a series and the window of a deletion",
          "[gui][fields][own]") {
    // A new field of a volume of a series: of the book, or of all the volumes with another
    // value in this one
    const OwnFieldDialog made(OwnField{}, true, {});
    REQUIRE(made.seriesChoice() != nullptr);
    CHECK(made.seriesChoice()->isEnabled());
    CHECK_FALSE(made.seriesChoice()->isChecked());
    made.nameField()->setText(QStringLiteral("  Publisher  of  the series "));
    made.valueField()->setText(QStringLiteral("Sahara Books"));
    CHECK(made.field().name == QStringLiteral("Publisher of the series"));
    CHECK_FALSE(made.field().series);
    CHECK(made.field().value == QStringLiteral("Sahara Books"));
    made.seriesChoice()->setChecked(true);
    CHECK_FALSE(made.volumeValueField()->isEnabled());
    made.ownValueChoice()->setChecked(true);
    CHECK(made.volumeValueField()->isEnabled());
    made.volumeValueField()->setText(QStringLiteral("Oasis Press"));
    const OwnField series = made.field();
    CHECK(series.series);
    CHECK(series.seriesValue == QStringLiteral("Sahara Books"));
    CHECK(series.ownValue);
    CHECK(series.value == QStringLiteral("Oasis Press"));
    made.ownValueChoice()->setChecked(false);
    CHECK(made.field().value == QStringLiteral("Sahara Books"));

    // A field made stays where it is
    OwnField kept = series;
    kept.id = own_fields::newId();
    const OwnFieldDialog changed(kept, true, {});
    CHECK_FALSE(changed.seriesChoice()->isEnabled());
    CHECK(changed.seriesChoice()->isChecked());
    CHECK(changed.valueField()->text() == QStringLiteral("Sahara Books"));
    CHECK(changed.volumeValueField()->text() == QStringLiteral("Oasis Press"));
    CHECK(changed.acceptButton()->text() != QStringLiteral("Add"));

    // Delete of a field without a value: its places can only stay empty fields; Copy gives
    // what the window says
    const OwnField empty = bookField(QStringLiteral("Teller"), QStringLiteral("  "));
    const DeleteOwnFieldDialog asked(empty, 3, 2, QStringLiteral("Ctrl+Z"));
    CHECK_FALSE(asked.textChoice()->isEnabled());
    CHECK(asked.emptyChoice()->isChecked());
    CHECK_FALSE(asked.asText());
    CHECK(asked.emptyChoice()->text() ==
          QStringLiteral("&Leave them as the empty field “[Teller]”, to fix"));
    CHECK(test::textsOf(asked).contains(QStringLiteral("Ctrl+Z in an open text")));
    QPushButton* copy = nullptr;
    for (QPushButton* button : asked.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("&Copy")) {
            copy = button;
        }
    }
    REQUIRE(copy != nullptr);
    copy->click();
    CHECK(QGuiApplication::clipboard()->text() == asked.message());
    // Without the keys of Undo: its name
    const DeleteOwnFieldDialog plain(empty, 1, 1, QString());
    CHECK(test::textsOf(plain).contains(QStringLiteral("Undo in an open text")));
}
