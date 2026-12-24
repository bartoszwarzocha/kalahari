// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_properties_panel.cpp
/// @brief The Properties panel: the counts of the editor in front, the fields of the book and of
///        a text, the counts of a section and of a part

#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/page_start.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/text_statistics.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/utils/reading_time.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFocusEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QLocale>
#include <QObject>
#include <QStringList>
#include <QTextEdit>

#include <algorithm>

namespace kalahari {

namespace {

/// The text of the panel's label @p name
QString labelText(const gui::PropertiesPanel& panel, const char* name) {
    const auto* label = panel.findChild<QLabel*>(QLatin1String(name));
    REQUIRE(label != nullptr);
    return label->text();
}

/// Whether the panel shows its label @p name, that is the label is on the page in front
bool showsLabel(const gui::PropertiesPanel& panel, const char* name) {
    const auto* label = panel.findChild<QLabel*>(QLatin1String(name));
    REQUIRE(label != nullptr);
    return label->isVisibleTo(&panel);
}

/// Run the event loop past the panel's wait after an edit or a new selection
void waitForPanel() {
    test::runEventLoop(300);
}

/// The panel's child @p name of type @p T
template <class T>
T* child(const gui::PropertiesPanel& panel, const char* name) {
    auto* widget = panel.findChild<T*>(QLatin1String(name));
    REQUIRE(widget != nullptr);
    return widget;
}

/// The writer types @p text into the panel's field @p name and leaves it
void enter(const gui::PropertiesPanel& panel, const char* name, const QString& text) {
    auto* edit = child<QLineEdit>(panel, name);
    edit->setText(text);
    emit edit->editingFinished();
}

/// The writer chooses the item of the panel's list @p name with the data @p data
void choose(const gui::PropertiesPanel& panel, const char* name, const QString& data) {
    auto* list = child<QComboBox>(panel, name);
    const int index = list->findData(data);
    REQUIRE(index >= 0);
    list->setCurrentIndex(index);
}

/// The text of the count the panel shows with the tooltip @p toolTip, on the page in front
QString count(const gui::PropertiesPanel& panel, const QString& toolTip) {
    const QList<QLabel*> labels = panel.findChildren<QLabel*>();
    const auto shown = std::ranges::find_if(labels, [&panel, &toolTip](const QLabel* label) {
        return label->isVisibleTo(&panel) && label->toolTip() == toolTip;
    });
    INFO("The count with the tooltip " << toolTip.toStdString());
    REQUIRE(shown != labels.end());
    return (*shown)->text();
}

/// Whether the page in front shows a label with the text @p text
bool shows(const gui::PropertiesPanel& panel, const QString& text) {
    for (const QLabel* label : panel.findChildren<QLabel*>()) {
        if (label->isVisibleTo(&panel) && label->text() == text) {
            return true;
        }
    }
    return false;
}

/// The .klh file of the book is a folder until the object goes: no change of the book can be
/// saved
class UnsavableBook {
public:
    explicit UnsavableBook(const core::ProjectManager& book) : m_manifest(book.getManifestPath()) {
        REQUIRE(QFile::remove(m_manifest));
        REQUIRE(QDir().mkdir(m_manifest));
    }
    ~UnsavableBook() { QDir().rmdir(m_manifest); }
    UnsavableBook(const UnsavableBook&) = delete;
    UnsavableBook& operator=(const UnsavableBook&) = delete;
    UnsavableBook(UnsavableBook&&) = delete;
    UnsavableBook& operator=(UnsavableBook&&) = delete;

private:
    QString m_manifest;
};

}  // anonymous namespace

TEST_CASE("Properties panel: the counts of the editor in front, as the status bar gives them",
          "[gui][statistics]") {
    // The editor first: the panel goes before it
    gui::EditorPanel editorPanel(kalahari::test::book(), kalahari::test::commands());
    editor::BookEditor* bookEditor = editorPanel.getBookEditor();
    // An empty paragraph in the middle and one at the end, as a text file's last line end
    // leaves it
    bookEditor->fromKml(test::kmlOf({QStringLiteral("One two three"), QString(),
                                     QStringLiteral("Four"), QString()}));
    REQUIRE(bookEditor->paragraphCount() == 4);

    gui::PropertiesPanel panel(kalahari::test::book());
    panel.setActiveEditor(&editorPanel);
    REQUIRE(showsLabel(panel, "editorWordCount"));
    CHECK(labelText(panel, "editorWordCount") == QStringLiteral("4"));
    CHECK(labelText(panel, "editorCharCount") == QStringLiteral("17"));
    CHECK(labelText(panel, "editorCharNoSpace") == QStringLiteral("15"));
    // Only the paragraphs with text, as in Word and LibreOffice
    CHECK(labelText(panel, "editorParagraphCount") == QStringLiteral("2"));
    CHECK(labelText(panel, "editorReadingTime") == QStringLiteral("1 min"));

    SECTION("a selection: its counts") {
        bookEditor->setSelection(
            {.start = {.paragraph = 0, .offset = 4},
             .end = {.paragraph = 2, .offset = 2}});  // "two three", the empty paragraph, "Fo"
        waitForPanel();
        CHECK(labelText(panel, "editorWordCount") == QStringLiteral("3"));
        CHECK(labelText(panel, "editorCharCount") == QStringLiteral("11"));
        CHECK(labelText(panel, "editorParagraphCount") == QStringLiteral("2"));
    }

    SECTION("large numbers in the system's way, an hour of reading in hours and minutes") {
        const int words = (core::READING_WORDS_PER_MINUTE * 60) + 1;
        QStringList text;
        for (int i = 0; i < words; ++i) {
            text << QStringLiteral("word");
        }
        bookEditor->fromKml(test::kmlOf({text.join(QLatin1Char(' '))}));
        waitForPanel();
        CHECK(labelText(panel, "editorWordCount") == QLocale().toString(words));
        CHECK(labelText(panel, "editorCharCount") == QLocale().toString((words * 5) - 1));
        CHECK(labelText(panel, "editorReadingTime") == QStringLiteral("1 h 1 min"));
        // As the status bar writes it
        CHECK(labelText(panel, "editorReadingTime") == gui::utils::readingTimeText(words));
    }

    SECTION("new rules of counting: the numbers follow at once, without an edit") {
        bookEditor->fromKml(test::kmlOf({QStringLiteral("– Yes – he said.")}));
        waitForPanel();
        REQUIRE(labelText(panel, "editorWordCount") == QStringLiteral("3"));
        core::WordCountRules dashesAsWords;
        dashesAsWords.dashesAreWords = true;
        bookEditor->setWordCountRules(dashesAsWords);
        waitForPanel();
        CHECK(labelText(panel, "editorWordCount") == QStringLiteral("5"));
    }

    SECTION("no editor in front (the Dashboard): no counts of a document not in front") {
        panel.setActiveEditor(nullptr);
        CHECK_FALSE(showsLabel(panel, "editorWordCount"));
        CHECK_FALSE(showsLabel(panel, "editorReadingTime"));
        // Back with the editor in front
        panel.setActiveEditor(&editorPanel);
        CHECK(showsLabel(panel, "editorWordCount"));
        CHECK(labelText(panel, "editorWordCount") == QStringLiteral("4"));
    }
}

TEST_CASE("Properties panel: the page of the editor without an editor shows no counts",
          "[gui][statistics]") {
    gui::PropertiesPanel panel(kalahari::test::book());
    panel.showEditorProperties();
    CHECK(panel.currentPage() == gui::PropertiesPanel::Page::Editor);
    CHECK(shows(panel, QStringLiteral("No Editor")));
    CHECK(labelText(panel, "editorWordCount") == QStringLiteral("0"));
    CHECK(labelText(panel, "editorReadingTime") == gui::utils::readingTimeText(0));
}

TEST_CASE("Properties panel: the fields of the book change it when the writer leaves them",
          "[gui][properties]") {
    const test::OpenNovel novel(QStringLiteral("Rain"));
    core::ProjectManager& pm = novel.pm;
    gui::PropertiesPanel panel(pm);
    panel.showProjectProperties();
    REQUIRE(panel.currentPage() == gui::PropertiesPanel::Page::Project);
    int changed = 0;
    QObject::connect(&panel, &gui::PropertiesPanel::bookChanged, [&changed]() { ++changed; });

    enter(panel, "projectTitleEdit", QStringLiteral(" Storm "));
    CHECK(pm.book()->title == QStringLiteral("Storm"));
    CHECK(pm.isDirty());
    // A book has a title: an empty field shows it again
    enter(panel, "projectTitleEdit", QStringLiteral("  "));
    CHECK(pm.book()->title == QStringLiteral("Storm"));
    CHECK(child<QLineEdit>(panel, "projectTitleEdit")->text() == QStringLiteral("Storm"));

    enter(panel, "projectAuthorEdit", QStringLiteral("Anna Nowak"));
    CHECK(pm.book()->author == QStringLiteral("Anna Nowak"));
    enter(panel, "projectGenreEdit", QStringLiteral("Thriller"));
    CHECK(pm.book()->genre == QStringLiteral("Thriller"));
    // The title and the author change what the Navigator and the fields of the texts show
    CHECK(changed == 2);

    // The same text again changes nothing
    enter(panel, "projectAuthorEdit", QStringLiteral("Anna Nowak "));
    CHECK(changed == 2);

    // The style of the bibliography is saved at once
    auto* style = child<QComboBox>(panel, "projectBibliographyCombo");
    REQUIRE(style->count() > 1);
    const int other = style->currentIndex() == 0 ? 1 : 0;
    style->setCurrentIndex(other);
    emit style->activated(other);
    CHECK(pm.bookBibliographyStyle() == style->itemData(other).toString());

    SECTION("a style that cannot be saved: a message, and the field shows the book's style") {
        const QString before = pm.bookBibliographyStyle();
        const int next = other == 0 ? 1 : 0;
        const UnsavableBook unsavable(pm);
        QStringList said;
        CHECK(test::answering(
                  [&]() {
                      style->setCurrentIndex(next);
                      emit style->activated(next);
                  },
                  gui::dialogs::MessageDialog::Answer::Accept, said) == 1);
        CHECK(pm.bookBibliographyStyle() == before);
        CHECK(style->currentData().toString() == before);
    }
}

TEST_CASE("Properties panel: the title, the status and the notes of a text, saved at once",
          "[gui][properties]") {
    const test::OpenNovel novel(QStringLiteral("Rain"));
    core::ProjectManager& pm = novel.pm;
    const QString id = novel.chapterId;
    gui::PropertiesPanel panel(pm);
    panel.showChapterProperties(id);
    REQUIRE(panel.currentPage() == gui::PropertiesPanel::Page::Chapter);
    QStringList changed;
    QObject::connect(&panel, &gui::PropertiesPanel::chapterStatusChanged,
                     [&changed](const QString& elementId) { changed << elementId; });

    enter(panel, "chapterTitleEdit", QStringLiteral(" The Calm "));
    CHECK(pm.findElement(id)->title == QStringLiteral("The Calm"));
    CHECK(changed == QStringList{id});
    // A text has a title: an empty field shows it again
    enter(panel, "chapterTitleEdit", QString());
    CHECK(child<QLineEdit>(panel, "chapterTitleEdit")->text() == QStringLiteral("The Calm"));
    CHECK(changed.size() == 1);

    choose(panel, "chapterStatusCombo", QStringLiteral("final"));
    CHECK(core::ProjectManager::statusOf(*pm.findElement(id)) == QStringLiteral("final"));
    CHECK(changed == QStringList{id, id});

    // The notes are saved when the writer leaves the field
    auto* notes = child<QTextEdit>(panel, "chapterNotesEdit");
    notes->setPlainText(QStringLiteral("Rain all night"));
    QFocusEvent leave(QEvent::FocusOut);
    QCoreApplication::sendEvent(notes, &leave);
    CHECK(pm.notes(id) == QStringLiteral("Rain all night"));

    SECTION("changes that cannot be saved: a message, and the fields show the text as it is") {
        const UnsavableBook unsavable(pm);
        QStringList said;
        CHECK(test::answering([&]() { enter(panel, "chapterTitleEdit", QStringLiteral("Lost")); },
                              gui::dialogs::MessageDialog::Answer::Accept, said) == 1);
        CHECK(pm.findElement(id)->title == QStringLiteral("The Calm"));
        CHECK(child<QLineEdit>(panel, "chapterTitleEdit")->text() == QStringLiteral("The Calm"));

        CHECK(test::answering(
                  [&]() { choose(panel, "chapterStatusCombo", QStringLiteral("revision")); },
                  gui::dialogs::MessageDialog::Answer::Accept, said) == 1);
        CHECK(core::ProjectManager::statusOf(*pm.findElement(id)) == QStringLiteral("final"));
        CHECK(child<QComboBox>(panel, "chapterStatusCombo")->currentData().toString() ==
              QStringLiteral("final"));

        CHECK(test::answering([&]() { choose(panel, "chapterFirstPage", QStringLiteral("left")); },
                              gui::dialogs::MessageDialog::Answer::Accept, said) == 1);
        CHECK(pm.findElement(id)->firstPage == core::PageStart::Auto);
        CHECK(child<QComboBox>(panel, "chapterFirstPage")->currentIndex() == 0);
        CHECK(changed == QStringList{id, id});
    }
}

TEST_CASE("Properties panel: the counts of a section and of a part by the status of the texts",
          "[gui][properties]") {
    const test::OpenNovel novel(QStringLiteral("Rain"));
    core::ProjectManager& pm = novel.pm;
    // A part with the chapter "The Storm", and two chapters more in it, one in revision and one
    // final; Chapter 1, which the novel starts with, stays before the part
    const QString part = pm.addElement(pm.partKind(), QStringLiteral("Part One"),
                                       core::BookPlace::Main, QString(), -1,
                                       {.takeInside = {novel.chapterId}});
    REQUIRE_FALSE(part.isEmpty());
    const core::KindRef chapter = pm.chapterKindFor(core::BookPlace::Main);
    REQUIRE_FALSE(pm.addElement(chapter, QStringLiteral("Calm"), core::BookPlace::Main, part, -1,
                                {.status = QStringLiteral("revision")})
                      .isEmpty());
    REQUIRE_FALSE(pm.addElement(chapter, QStringLiteral("Dawn"), core::BookPlace::Main, part, -1,
                                {.status = QStringLiteral("final")})
                      .isEmpty());
    gui::PropertiesPanel panel(pm);
    const auto checkStatuses = [&panel](const QString& drafts) {
        CHECK(count(panel, QStringLiteral("Number of elements with Draft status")) == drafts);
        CHECK(count(panel, QStringLiteral("Number of elements with Revision status")) ==
              QStringLiteral("1"));
        CHECK(count(panel, QStringLiteral("Number of elements with Final status")) ==
              QStringLiteral("1"));
    };

    panel.showPartProperties(part);
    REQUIRE(panel.currentPage() == gui::PropertiesPanel::Page::Part);
    CHECK(shows(panel, QStringLiteral("Part One")));
    checkStatuses(QStringLiteral("1"));
    // The counts again, and the materials: the same page
    panel.updateWordCounts();
    panel.refreshMaterial(novel.chapterId);
    panel.focusFirstField();
    CHECK(panel.currentPage() == gui::PropertiesPanel::Page::Part);
    checkStatuses(QStringLiteral("1"));

    panel.showSectionProperties(core::BookPlace::Main);
    REQUIRE(panel.currentPage() == gui::PropertiesPanel::Page::Section);
    // With Chapter 1
    checkStatuses(QStringLiteral("2"));
    panel.updateWordCounts();
    panel.refreshMaterial(novel.chapterId);
    panel.focusFirstField();
    CHECK(panel.currentPage() == gui::PropertiesPanel::Page::Section);
    checkStatuses(QStringLiteral("2"));

    // The front section counts its elements, not chapters
    panel.showSectionProperties(core::BookPlace::Front);
    CHECK(shows(panel, QStringLiteral("Elements:")));
    CHECK_FALSE(shows(panel, QStringLiteral("Chapters:")));
}

}  // namespace kalahari
