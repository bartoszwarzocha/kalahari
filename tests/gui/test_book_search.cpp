// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_book_search.cpp
/// @brief Find in Book: the texts of the book searched as the editor would search them, open
///        or not, with the texts of their notes; the matches in the Search panel, going to them,
///        their following the changes, and Replace All in Book with its versions and Undo

#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/card_names.h"
#include "kalahari/core/chapter_versions.h"
#include "kalahari/core/name_declension.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/editor/find_replace_bar.h"
#include "kalahari/editor/search_engine.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/gui/book_search_coordinator.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/edit_coordinator.h"
#include "kalahari/gui/panels/search_panel.h"
#include "kalahari/gui/widgets/wrapping_button.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPushButton>
#include <QStringList>
#include <QTextDocument>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <optional>
#include <vector>

namespace kalahari {

using editor::SearchMatch;
using editor::SearchOptions;
using gui::BookSearchCoordinator;
using gui::SearchPanel;
using test::OpenNovel;
using test::Window;

namespace {

const QChar ELLIPSIS(0x2026);

/// Save a text of the book in its file
void save(OpenNovel& book, const QString& id, const QString& kml) {
    book.pm.setChapterContent(id, kml);
    REQUIRE(book.pm.saveChapterContent(id));
}

/// The text of a chapter as its file on the disk has it
QString fileOf(const OpenNovel& book, const QString& id) {
    const core::ProjectElement* element = book.pm.findElement(id);
    REQUIRE(element != nullptr);
    QFile file(book.pm.filePathOf(*element));
    REQUIRE(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll())
        .object()
        .value(QStringLiteral("content"))
        .toObject()
        .value(QStringLiteral("kml"))
        .toString();
}

/// The places of matches: "paragraph:offset", "paragraph:offset@note:offset" in a note
QStringList placesOf(const std::vector<SearchMatch>& matches) {
    QStringList places;
    for (const SearchMatch& match : matches) {
        QString place = QStringLiteral("%1:%2").arg(match.paragraph).arg(match.paragraphOffset);
        if (match.inNote()) {
            place += QStringLiteral("@%1:%2").arg(match.noteId).arg(match.noteOffset);
        }
        places << place;
    }
    return places;
}

/// A text with notes, an image, a table and a line: everything that makes the paragraphs of
/// the editor's document differ from those of the KML
const QString NOTED_TEXT = QStringLiteral(
    "<kml><p>Burza nad miastem<footnote id=\"f1\"><b>Burza</b> z roku 1931. Wielka burza."
    "</footnote> i burza.</p><p>Koniec<endnote id=\"e1\"><p>Pierwszy</p><p>Burza</p>"
    "</endnote> burzy <img src=\"images/a.png\"/> burza.</p><hr/>"
    "<table><tr><td><p>burza w tabeli</p></td><td><p>cisza</p></td></tr></table>"
    "<p>Po burzy.</p></kml>");

/// Keeps the settings of the versions as they were when a test ends
struct VersionSettings {
    core::SettingsManager& settings = core::SettingsManager::getInstance();
    bool onSave = settings.get<bool>(core::ChapterVersions::ON_SAVE_SETTING);
    bool enabled = settings.get<bool>(core::ChapterVersions::ENABLED_SETTING);
    bool beforeReplace = settings.get<bool>(core::ChapterVersions::BEFORE_REPLACE_ALL_SETTING);

    VersionSettings() {
        // Not on each save of a test's text, only before Replace All
        settings.set<bool>(core::ChapterVersions::ON_SAVE_SETTING, false);
        settings.set<bool>(core::ChapterVersions::ENABLED_SETTING, true);
        settings.set<bool>(core::ChapterVersions::BEFORE_REPLACE_ALL_SETTING, true);
    }
    ~VersionSettings() {
        try {
            settings.set<bool>(core::ChapterVersions::ON_SAVE_SETTING, onSave);
            settings.set<bool>(core::ChapterVersions::ENABLED_SETTING, enabled);
            settings.set<bool>(core::ChapterVersions::BEFORE_REPLACE_ALL_SETTING, beforeReplace);
        } catch (...) {
            std::fputs("VersionSettings: the settings of the versions stay\n", stderr);
        }
    }
    VersionSettings(const VersionSettings&) = delete;
    VersionSettings& operator=(const VersionSettings&) = delete;
    VersionSettings(VersionSettings&&) = delete;
    VersionSettings& operator=(VersionSettings&&) = delete;
};

/// A book of four texts: a foreword, two chapters and notes in the back part
struct SearchedBook {
    OpenNovel book{QStringLiteral("Search")};
    QString foreword;
    QString storm;
    QString calm;
    QString notes;

    static inline const QString FOREWORD_TEXT = QStringLiteral("<kml><p>A storm is coming.</p></kml>");
    static inline const QString STORM_TEXT = QStringLiteral(
        "<kml><p>The storm came at night.</p><p>No Storm<footnote id=\"f1\">The <b>storm</b> "
        "of 1931.</footnote> then.</p></kml>");
    static inline const QString CALM_TEXT = QStringLiteral("<kml><p>Calm after the storm.</p></kml>");
    static inline const QString NOTES_SAVED = QStringLiteral("<kml><p>Nothing.</p></kml>");
    static inline const QString NOTES_TEXT = QStringLiteral("<kml><p>Stormy notes.</p></kml>");

    SearchedBook() {
        storm = book.chapterId;
        foreword = book.pm.addElement(book.pm.chapterKindFor(core::BookPlace::Front),
                                      QStringLiteral("Foreword"), core::BookPlace::Front);
        calm = book.pm.addElement(book.pm.chapterKindFor(core::BookPlace::Main),
                                  QStringLiteral("The Calm"), core::BookPlace::Main);
        notes = book.pm.addElement(book.pm.chapterKindFor(core::BookPlace::Back),
                                   QStringLiteral("Notes"), core::BookPlace::Back);
        REQUIRE_FALSE(foreword.isEmpty());
        REQUIRE_FALSE(calm.isEmpty());
        REQUIRE_FALSE(notes.isEmpty());
        save(book, foreword, FOREWORD_TEXT);
        save(book, storm, STORM_TEXT);
        save(book, calm, CALM_TEXT);
        // The notes have changes not saved yet: the program keeps them
        save(book, notes, NOTES_SAVED);
        book.pm.setChapterContent(notes, NOTES_TEXT);
    }
};

/// Find in Book over the tabs of a window, as the main window has it; the notices under the
/// text, with their buttons, and the questions it asks are kept; the Navigator shows the texts
/// not open that it changed
struct Search {
    SearchPanel panel;
    editor::BookEditor* keys = nullptr;  ///< The text with the keys
    QStringList notices;
    QList<std::function<void()>> undoButtons;
    QStringList secondButtons;  ///< The texts of the second buttons of the notices
    bool barOfWindow = false;   ///< The notices go to the bar of the window too
    QStringList asked;
    bool answer = true;
    editor::FootnoteContext noteContext;  ///< The numbering of the notes of every text
    BookSearchCoordinator coordinator;

    explicit Search(Window& window)
        : coordinator(
              test::book(), test::commands(),
              {.centralTabs = window.tabs,
               .panel = &panel,
               .statusBar = &window.statusBar,
               .window = &window.window},
              []() {},
              {.withKeys = [this]() { return keys; },
               .open =
                   [&window](const QString& id) {
                       const core::ProjectElement* element = test::book().findElement(id);
                       window.navigator.onElementSelected(id, element != nullptr ? element->title
                                                                                 : QString());
                   },
               .noteContexts = [this](const QString&) { return noteContext; }},
              [this, &window](gui::EditorPanel* editor, const QString& message,
                              const gui::DocumentCoordinator::NoticeAction& first,
                              const gui::DocumentCoordinator::NoticeAction& second) {
                  notices.append(message);
                  undoButtons.append(first.action);
                  secondButtons.append(second.text);
                  if (barOfWindow) {
                      window.documents.showNotice(editor, message, first, second);
                  }
              }) {
        coordinator.setConfirmer([this](int matches, int texts) {
            asked << QStringLiteral("%1 in %2").arg(matches).arg(texts);
            return answer;
        });
        QObject::connect(&coordinator, &BookSearchCoordinator::unsavedTextChanged,
                         &window.navigator, &gui::NavigatorCoordinator::showUnsavedText);
    }

    /// Search the whole book
    void find(const QString& text, const SearchOptions& options = {}) {
        panel.setOptions(options);
        panel.setSearchText(text);
        coordinator.search();
        coordinator.finishSearch();
    }

    /// The texts found: "Title 3"
    [[nodiscard]] QStringList foundTexts() const {
        QStringList texts;
        for (const BookSearchCoordinator::TextMatches& text : coordinator.found()) {
            texts << QStringLiteral("%1 %2").arg(text.title).arg(text.matches.size());
        }
        return texts;
    }

    /// The index in found() of a text
    [[nodiscard]] int indexOf(const QString& id) const {
        const auto& found = coordinator.found();
        const auto it = std::ranges::find_if(found, [&id](const auto& text) {
            return text.elementId == id;
        });
        REQUIRE(it != found.cend());
        return static_cast<int>(it - found.cbegin());
    }
};

/// The editor of a text open in a window
editor::BookEditor* openText(Window& window, const QString& id) {
    for (int i = 0; i < window.tabs->count(); ++i) {
        if (window.tabs->widget(i)->property("elementId").toString() == id) {
            return window.editor(i)->getBookEditor();
        }
    }
    return nullptr;
}

/// Press a key on a widget, as the system sends it: a shortcut override first
void press(QWidget* widget, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    QKeyEvent override(QEvent::ShortcutOverride, key, modifiers);
    QApplication::sendEvent(widget, &override);
    QKeyEvent down(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &down);
    QKeyEvent up(QEvent::KeyRelease, key, modifiers);
    QApplication::sendEvent(widget, &up);
}

/// A widget of the panel by its accessible name or text
template <typename Widget>
Widget* widgetNamed(const SearchPanel& panel, const QString& name) {
    for (Widget* widget : panel.findChildren<Widget*>()) {
        if (widget->accessibleName() == name || widget->property("text").toString() == name) {
            return widget;
        }
    }
    return nullptr;
}

}  // namespace

// =============================================================================
// The text searched without its editor
// =============================================================================

TEST_CASE("Find in Book: a text's KML is searched as the editor searches its document",
          "[editor][search][book]") {
    editor::BookEditor text;
    REQUIRE(text.fromKml(NOTED_TEXT));
    const QTextDocument& document = *text.textDocument();

    // The same paragraphs, numbers and positions as in the editor, the notes' texts with them
    const std::vector<editor::SearchableParagraph> paragraphs =
        editor::searchableParagraphsOfKml(NOTED_TEXT);
    CHECK(paragraphs == editor::searchableParagraphs(document));
    REQUIRE(paragraphs.size() == static_cast<size_t>(document.blockCount()));
    CHECK(paragraphs.front().notes.size() == 1);
    CHECK(paragraphs.front().notes.front().kind == editor::NoteKind::Footnote);
    CHECK(paragraphs.at(1).notes.front().kind == editor::NoteKind::Endnote);
    CHECK(paragraphs.at(1).notes.front().text == QStringLiteral("Pierwszy\nBurza"));

    // findIn() finds what findAll() finds in the document, with the options
    for (const SearchOptions& options :
         {SearchOptions{}, SearchOptions{.caseSensitive = true}, SearchOptions{.wholeWord = true},
          SearchOptions{.useRegex = true}}) {
        editor::SearchEngine inDocument;
        inDocument.setDocument(text.textDocument());
        inDocument.setSearchText(options.useRegex ? QStringLiteral("bur[zy]+") : QStringLiteral("burza"));
        inDocument.setOptions(options);
        editor::SearchEngine apart;
        apart.setSearchText(inDocument.searchText());
        apart.setOptions(options);
        const std::vector<SearchMatch> all = inDocument.findAll();
        CHECK(apart.findIn(paragraphs) == all);
        CHECK(placesOf(apart.findIn(paragraphs)) == placesOf(all));
    }
    editor::SearchEngine burza;
    burza.setSearchText(QStringLiteral("burza"));
    CHECK(placesOf(burza.findIn(paragraphs)) ==
          QStringList{QStringLiteral("0:0"), QStringLiteral("0:17@f1:0"),
                      QStringLiteral("0:17@f1:26"), QStringLiteral("0:21"),
                      QStringLiteral("1:6@e1:9"), QStringLiteral("1:16"),
                      QStringLiteral("3:0")});

    // What can be searched for
    editor::SearchEngine engine;
    CHECK_FALSE(engine.canSearch());
    engine.setSearchText(QStringLiteral("(burza"));
    CHECK(engine.canSearch());
    engine.setOptions({.useRegex = true});
    CHECK_FALSE(engine.canSearch());
    CHECK(engine.findIn(paragraphs).empty());
}

TEST_CASE("Find in Book: Replace All in a text's KML, as the editor replaces in its document",
          "[editor][search][book]") {
    const QString wichura = QStringLiteral("wichura");
    for (const SearchOptions& options :
         {SearchOptions{}, SearchOptions{.caseSensitive = true}, SearchOptions{.wholeWord = true}}) {
        editor::BookEditor text;
        REQUIRE(text.fromKml(NOTED_TEXT));
        int count = -1;
        const QString replaced =
            editor::replacedInKml(NOTED_TEXT, QStringLiteral("burza"), wichura, options, &count);
        int aboutToReplace = -1;
        QObject::connect(&text, &editor::BookEditor::aboutToReplaceAll,
                         [&aboutToReplace](const QString&, const QString&, int matches) {
                             aboutToReplace = matches;
                         });
        CHECK(text.replaceAllInText(QStringLiteral("burza"), wichura, options) == count);
        CHECK(aboutToReplace == count);
        CHECK(text.toKml() == replaced);

        // One step of the editor's undo history
        text.undo();
        CHECK(text.toKml() == NOTED_TEXT);
    }

    // The formatting of a match stays; nothing to replace: the KML as it is
    int count = -1;
    const QString replaced = editor::replacedInKml(NOTED_TEXT, QStringLiteral("Burza"), wichura,
                                                   {.caseSensitive = true}, &count);
    CHECK(count == 3);
    CHECK(replaced.contains(QStringLiteral("<b>wichura</b> z roku 1931")));
    CHECK(replaced.contains(QStringLiteral("<p>wichura</p></endnote>")));
    CHECK(editor::replacedInKml(NOTED_TEXT, QStringLiteral("grad"), wichura, {}, &count) ==
          NOTED_TEXT);
    CHECK(count == 0);

    // A read-only text replaces nothing
    editor::BookEditor readOnly;
    REQUIRE(readOnly.fromKml(NOTED_TEXT));
    readOnly.setReadOnly(true);
    CHECK(readOnly.replaceAllInText(QStringLiteral("burza"), wichura, {}) == 0);
    CHECK(readOnly.toKml() == NOTED_TEXT);
}

TEST_CASE("Find in Book: a match goes to its place in the text, in a note's text too",
          "[editor][search][book]") {
    editor::BookEditor text;
    REQUIRE(text.fromKml(NOTED_TEXT));
    editor::SearchEngine engine;
    engine.setSearchText(QStringLiteral("burza"));
    const std::vector<SearchMatch> matches =
        engine.findIn(editor::searchableParagraphs(*text.textDocument()));
    REQUIRE(matches.size() == 7);

    // In the text: the match selected
    CHECK(text.goToSearchMatch(matches.at(3)));
    CHECK(text.selectedText() == QStringLiteral("burza"));
    CHECK(text.selection().normalized().start == editor::CursorPosition{0, 21});

    // In a note: its number selected, the range of its text with it
    CHECK(text.goToSearchMatch(matches.at(4)));
    REQUIRE(text.noteSelection().has_value());
    CHECK(*text.noteSelection() == editor::NoteRange{QStringLiteral("e1"), 9, 5});
    CHECK(text.searchTextFromSelection() == QStringLiteral("Burza"));

    // The text changed since: not there
    text.clearSelection();
    text.setCursorPosition({.paragraph = 0, .offset = 0});
    text.insertText(QStringLiteral("Wielka "));
    CHECK_FALSE(text.goToSearchMatch(matches.at(0)));
    CHECK_FALSE(text.goToSearchMatch(SearchMatch{}));
}

// =============================================================================
// The line around a match
// =============================================================================

TEST_CASE("Find in Book: the line around a match in the Search panel", "[gui][search][book]") {
    // A short line: all of it
    gui::SearchPanelHit hit = gui::shownSearchHit(QStringLiteral("The storm came."), 4, 5);
    CHECK(hit.context == QStringLiteral("The storm came."));
    CHECK(hit.start == 4);
    CHECK(hit.length == 5);
    CHECK(hit.note.isEmpty());

    // Long before the match: from a word, after "…"
    const QString before = QStringLiteral("word ").repeated(20);
    hit = gui::shownSearchHit(before + QStringLiteral("storm came."), static_cast<int>(before.size()),
                              5);
    CHECK(hit.context.startsWith(ELLIPSIS + QStringLiteral("word ")));
    CHECK(hit.context.mid(hit.start, hit.length) == QStringLiteral("storm"));
    CHECK(hit.start <= 31);

    // Long after it: cut with "…"
    const QString after = QStringLiteral(" and the rain").repeated(20);
    hit = gui::shownSearchHit(QStringLiteral("storm") + after, 0, 5,
                              QStringLiteral("footnote 2"));
    CHECK(hit.context.endsWith(ELLIPSIS));
    CHECK(hit.context.size() == 5 + 80 + 1);
    CHECK(hit.note == QStringLiteral("footnote 2"));

    // On one line: the line breaks and the objects as spaces, without the spaces before
    hit = gui::shownSearchHit(QStringLiteral("  a") + QChar::LineSeparator + QStringLiteral("b") +
                                  QChar::ObjectReplacementCharacter + QStringLiteral("storm"),
                              6, 5);
    CHECK(hit.context == QStringLiteral("a b storm"));
    CHECK(hit.start == 4);
}

// =============================================================================
// The book
// =============================================================================

TEST_CASE("Find in Book: the name of a card, as whole words in any letters",
          "[gui][search][book]") {
    const SearchedBook book;
    Window window;
    Search search(window);
    search.panel.setOptions({.caseSensitive = true, .useRegex = true});

    search.coordinator.findInBook(QStringLiteral(" Storm "));
    search.coordinator.finishSearch();
    CHECK(search.panel.searchText() == QStringLiteral("Storm"));
    CHECK(search.panel.options().wholeWord);
    CHECK_FALSE(search.panel.options().caseSensitive);
    CHECK_FALSE(search.panel.options().useRegex);
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 3"),
                                             QStringLiteral("The Calm 1")});

    // No name, no search
    search.coordinator.findInBook(QStringLiteral("  "));
    CHECK(search.panel.searchText() == QStringLiteral("Storm"));
}

TEST_CASE("Find in Book of a card: its name in all its forms and by its other names",
          "[gui][search][book][cards]") {
    const SearchedBook book;
    Window window;
    Search search(window);
    auto& pm = test::book();
    const core::KindRef item = core::ProjectManager::installedBookTypes().findKind(
        QStringLiteral("kalahari.base"), QStringLiteral("item"));
    REQUIRE(item);
    const QString card = pm.addElement(item, QStringLiteral("Storm"), core::BookPlace::Workshop);
    REQUIRE_FALSE(card.isEmpty());

    // The book's dictionary without its name: the name itself, as whole words
    search.coordinator.findCardInBook(card);
    search.coordinator.finishSearch();
    CHECK(search.panel.searchText() == QStringLiteral("Storm"));
    CHECK(search.panel.options().wholeWord);
    CHECK_FALSE(search.panel.options().allForms);
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 3"),
                                             QStringLiteral("The Calm 1")});

    // With its name: every form of it and of its other names ("Odm")
    const core::NameDeclension english(QStringLiteral("en"));
    core::DictionaryName name = core::nameOfCard(pm.bookDictionary(), card, QStringLiteral("Storm"),
                                                 core::NameKind::Item, english);
    core::NameVariant calm;
    calm.text = QStringLiteral("Calm");
    core::refreshForms(calm, core::NameKind::Item, english);
    name.variants.append(calm);
    REQUIRE(pm.changeBookDictionary(
        [&name](core::BookDictionary& dictionary) { dictionary.putName(name); }));
    search.coordinator.findCardInBook(card);
    search.coordinator.finishSearch();
    CHECK(search.panel.options().wholeWord);
    CHECK(search.panel.options().allForms);
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 3"),
                                             QStringLiteral("The Calm 2")});

    // Another text: the forms the option finds for it, not those of the card
    search.panel.setSearchText(QStringLiteral("Calm"));
    search.coordinator.search();
    search.coordinator.finishSearch();
    CHECK(search.foundTexts() == QStringList{QStringLiteral("The Calm 1")});

    // Find in Book of a name: no forms of the card for it
    search.coordinator.findInBook(QStringLiteral("Storm"));
    search.coordinator.finishSearch();
    CHECK_FALSE(search.panel.options().allForms);
    CHECK(search.foundTexts().last() == QStringLiteral("The Calm 1"));

    // A card that is not there: nothing changes
    search.coordinator.findCardInBook(QStringLiteral("missing"));
    CHECK(search.panel.searchText() == QStringLiteral("Storm"));
}

TEST_CASE("Find in Book: all the texts of the book, open or not, in the order of the book",
          "[gui][search][book]") {
    const SearchedBook book;
    Window window;
    Search search(window);

    // The chapter open with a change not saved yet: as the editor has it
    window.navigator.onElementSelected(book.storm, QStringLiteral("The Storm"));
    editor::BookEditor* storm = openText(window, book.storm);
    REQUIRE(storm != nullptr);
    storm->setCursorPosition({.paragraph = 0, .offset = 0});
    storm->insertText(QStringLiteral("Storm! "));

    search.find(QStringLiteral("storm"));
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 4"),
                                             QStringLiteral("The Calm 1"), QStringLiteral("Notes 1")});
    CHECK(search.panel.status() == QStringLiteral("7 matches in 4 texts."));

    // The panel lists them: each text with its count, its matches with the line around them
    REQUIRE(search.panel.texts().size() == 4);
    CHECK(search.panel.texts().at(1).title == QStringLiteral("The Storm"));
    CHECK(search.panel.texts().at(1).count == 4);
    QTreeWidget* tree = search.panel.tree();
    REQUIRE(tree->topLevelItemCount() == 4);
    CHECK(tree->topLevelItem(1)->text(0) == QStringLiteral("The Storm (4)"));
    CHECK(tree->topLevelItem(1)->childCount() == 4);
    const QList<gui::SearchPanelHit>& hits = search.panel.texts().at(1).hits;
    CHECK(hits.at(0).context == QStringLiteral("Storm! The storm came at night."));
    CHECK(hits.at(1).start == 11);
    // A match in a note: the line of its text, with the note's number
    CHECK(hits.at(3).note == QStringLiteral("footnote 1"));
    CHECK(hits.at(3).context == QStringLiteral("The storm of 1931."));
    CHECK(hits.at(3).start == 4);
    CHECK(tree->topLevelItem(1)->child(3)->text(0) ==
          QStringLiteral("footnote 1: The storm of 1931."));
    // The text with changes not saved yet: as the program keeps it
    CHECK(search.panel.texts().at(3).hits.at(0).context == QStringLiteral("Stormy notes."));

    // The options
    search.find(QStringLiteral("storm"), {.wholeWord = true});
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 4"),
                                             QStringLiteral("The Calm 1")});
    search.find(QStringLiteral("storm"), {.caseSensitive = true});
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 2"),
                                             QStringLiteral("The Calm 1")});
    search.find(QStringLiteral("storm\\w"), {.useRegex = true});
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Notes 1")});
    CHECK(search.panel.status() == QStringLiteral("1 matches in 1 texts."));

    // Nothing, an expression that is not one, nothing to find
    search.find(QStringLiteral("hail"));
    CHECK(search.foundTexts().isEmpty());
    CHECK(search.panel.status() == QStringLiteral("No matches in the book."));
    CHECK(search.coordinator.whyNotReplace() == QStringLiteral("Nothing was found to replace"));
    search.find(QStringLiteral("(storm"), {.useRegex = true});
    CHECK(search.panel.status() == QStringLiteral("The regular expression is not valid."));
    search.find(QString());
    CHECK(search.panel.status() == QStringLiteral("Type what to find in all the texts of the book."));
    CHECK(tree->topLevelItemCount() == 0);
}

TEST_CASE("Find in Book: going to a match, and the matches following the changes",
          "[gui][search][book]") {
    SearchedBook book;
    Window window;
    Search search(window);
    search.find(QStringLiteral("storm"));
    REQUIRE(window.tabs->count() == 0);

    // A text not open opens, with the match selected
    const int calm = search.indexOf(book.calm);
    CHECK(search.coordinator.goToMatch(calm, 0, true));
    editor::BookEditor* calmText = openText(window, book.calm);
    REQUIRE(calmText != nullptr);
    CHECK(calmText->selectedText() == QStringLiteral("storm"));
    CHECK(calmText->selection().normalized().start == editor::CursorPosition{0, 15});

    // A match in a note: its number selected, the match in its text
    const int storm = search.indexOf(book.storm);
    CHECK(search.coordinator.goToMatch(storm, 2, true));
    editor::BookEditor* stormText = openText(window, book.storm);
    REQUIRE(stormText != nullptr);
    REQUIRE(stormText->noteSelection().has_value());
    CHECK(*stormText->noteSelection() == editor::NoteRange{QStringLiteral("f1"), 4, 5});
    CHECK(window.tabs->currentWidget()->property("elementId").toString() == book.storm);

    // Not a match
    CHECK_FALSE(search.coordinator.goToMatch(storm, 7, true));
    CHECK_FALSE(search.coordinator.goToMatch(9, 0, true));

    // An open text changed: its matches a moment later, the others as they were
    stormText->clearSelection();
    stormText->setCursorPosition({.paragraph = 0, .offset = 0});
    stormText->insertText(QStringLiteral("Storm, storm! "));
    CHECK(test::waitUntil([&search]() {
        return search.foundTexts().contains(QStringLiteral("The Storm 5"));
    }));
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 5"),
                                             QStringLiteral("The Calm 1"), QStringLiteral("Notes 1")});
    CHECK(search.panel.status() == QStringLiteral("8 matches in 4 texts."));

    // Changed again, and a match chosen before its matches follow: they follow at once, the
    // match with the same index chosen
    stormText->setCursorPosition({.paragraph = 0, .offset = 0});
    stormText->insertText(QStringLiteral("Calm. "));
    CHECK(search.coordinator.goToMatch(search.indexOf(book.storm), 1, true));
    CHECK(stormText->selectedText() == QStringLiteral("storm"));
    CHECK(stormText->selection().normalized().start == editor::CursorPosition{0, 13});
    CHECK(search.panel.currentHit() == SearchPanel::HitIndex{search.indexOf(book.storm), 1});

    // A text without its matches any more leaves the list
    stormText->selectAll();
    stormText->insertText(QStringLiteral("Quiet."));
    CHECK(test::waitUntil([&search]() { return search.foundTexts().size() == 3; }));
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Calm 1"), QStringLiteral("Notes 1")});
}

TEST_CASE("Find in Book: the numbers of the notes the matches are in follow the book's",
          "[gui][search][book]") {
    SearchedBook book;
    Window window;
    Search search(window);
    const auto noteOfStorm = [&search, &book]() {
        const auto& texts = search.panel.texts();
        const auto it = std::ranges::find_if(texts, [&book](const auto& text) {
            return text.key == book.storm;
        });
        REQUIRE(it != texts.cend());
        REQUIRE(it->hits.size() == 1);
        return it->hits.first().note;
    };

    // The chapter not open: its notes numbered as the book numbers them
    search.noteContext.footnoteFormat = editor::NoteNumberFormat::LowerAlpha;
    search.noteContext.footnotesBefore = 2;
    search.find(QStringLiteral("1931"));
    CHECK(noteOfStorm() == QStringLiteral("footnote c"));

    // Format > Footnote Layout...: the numbers as they are now
    search.noteContext = {};
    core::BookFootnotes footnotes = book.book.pm.bookFootnotes().value_or(core::BookFootnotes{});
    footnotes.footnotes.perChapter = !footnotes.footnotes.perChapter;
    REQUIRE(book.book.pm.setBookFootnotes(footnotes));
    search.coordinator.finishSearch();
    CHECK(noteOfStorm() == QStringLiteral("footnote 1"));

    // Another text changed (a note before it, through the book): the numbers follow too
    window.navigator.onElementSelected(book.foreword, QStringLiteral("Foreword"));
    editor::BookEditor* foreword = openText(window, book.foreword);
    REQUIRE(foreword != nullptr);
    search.noteContext.footnotesBefore = 1;
    foreword->setCursorPosition({.paragraph = 0, .offset = 0});
    foreword->insertText(QStringLiteral("Calm. "));
    CHECK(test::waitUntil([&]() { return noteOfStorm() == QStringLiteral("footnote 2"); }));

    // A text closed without its change: its matches as the book keeps it
    foreword->insertText(QStringLiteral("In 1931. "));
    CHECK(test::waitUntil([&search]() { return search.foundTexts().size() == 2; }));
    delete window.editor(window.tabs->currentIndex());
    REQUIRE(book.book.pm.chapterText(book.foreword) == SearchedBook::FOREWORD_TEXT);
    CHECK(test::waitUntil([&search]() {
        return search.foundTexts() == QStringList{QStringLiteral("The Storm 1")};
    }));
}

TEST_CASE("Find in Book: Edit > Find in Book takes the selection, else the find bar's search",
          "[gui][search][book]") {
    const SearchedBook book;
    Window window;
    Search search(window);
    window.navigator.onElementSelected(book.storm, QStringLiteral("The Storm"));
    editor::BookEditor* storm = openText(window, book.storm);
    REQUIRE(storm != nullptr);
    search.keys = storm;

    // The text selected
    storm->setSelection(
        {.start = {.paragraph = 0, .offset = 4}, .end = {.paragraph = 0, .offset = 9}});
    search.coordinator.findInBook();
    search.coordinator.finishSearch();
    CHECK(search.panel.searchText() == QStringLiteral("storm"));
    CHECK(search.foundTexts().size() == 4);

    // Without a selection: what the find bar searches for, with its options
    storm->clearSelection();
    storm->showFind();
    auto* bar = storm->findChild<editor::FindReplaceBar*>();
    REQUIRE(bar != nullptr);
    bar->setSearchText(QStringLiteral("night"));
    storm->searchEngine()->setOptions({.caseSensitive = true});
    search.coordinator.findInBook();
    search.coordinator.finishSearch();
    CHECK(search.panel.searchText() == QStringLiteral("night"));
    CHECK(search.panel.options().caseSensitive);
    CHECK(search.foundTexts() == QStringList{QStringLiteral("The Storm 1")});

    // The keys elsewhere: the panel's own search
    search.keys = nullptr;
    search.panel.setSearchText(QStringLiteral("calm"));
    search.panel.setOptions({});
    search.coordinator.findInBook();
    search.coordinator.finishSearch();
    CHECK(search.foundTexts() == QStringList{QStringLiteral("The Calm 1")});
}

TEST_CASE("Find in Book: Replace All in Book, with a version of each text and Undo",
          "[gui][search][book][versions]") {
    const VersionSettings versionSettings;
    SearchedBook book;
    Window window;
    Search search(window);
    window.navigator.onElementSelected(book.storm, QStringLiteral("The Storm"));
    editor::BookEditor* storm = openText(window, book.storm);
    REQUIRE(storm != nullptr);
    const QString stormBefore = storm->toKml();
    search.find(QStringLiteral("storm"));
    REQUIRE(search.foundTexts().size() == 4);
    CHECK(search.coordinator.whyNotReplace().isEmpty());
    QLineEdit* replacement = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    replacement->setText(QStringLiteral("gale"));

    // The writer says no: nothing changes
    search.answer = false;
    CHECK(search.coordinator.replaceAllInBook() == 0);
    CHECK(search.asked == QStringList{QStringLiteral("6 in 4")});
    CHECK(storm->toKml() == stormBefore);
    CHECK(book.book.pm.chapterText(book.calm) == SearchedBook::CALM_TEXT);
    CHECK_FALSE(search.coordinator.canUndo());

    // Yes: the open text in its editor, the others in the program, none saved: each to save,
    // with its "*" in the Navigator (test of 22.11); each kept as a version first; the notice,
    // with Undo and Save All
    search.answer = true;
    CHECK(search.coordinator.replaceAllInBook() == 6);
    CHECK(storm->toKml() ==
          QStringLiteral("<kml><p>The gale came at night.</p><p>No gale<footnote id=\"f1\">The "
                         "<b>gale</b> of 1931.</footnote> then.</p></kml>"));
    const QString calmGale = QStringLiteral("<kml><p>Calm after the gale.</p></kml>");
    const QString forewordGale = QStringLiteral("<kml><p>A gale is coming.</p></kml>");
    CHECK(book.book.pm.chapterText(book.calm) == calmGale);
    CHECK(book.book.pm.chapterText(book.foreword) == forewordGale);
    CHECK(book.book.pm.chapterText(book.notes) == QStringLiteral("<kml><p>galey notes.</p></kml>"));
    CHECK(fileOf(book.book, book.calm) == SearchedBook::CALM_TEXT);
    CHECK(fileOf(book.book, book.foreword) == SearchedBook::FOREWORD_TEXT);
    CHECK(fileOf(book.book, book.notes) == SearchedBook::NOTES_SAVED);
    for (const QString& id : {book.calm, book.foreword, book.notes}) {
        CHECK(book.book.pm.hasUnsavedText(id));
        CHECK(window.navigator.isChapterDirty(id));
    }
    CHECK(window.navigator.isChapterDirty(book.storm));
    CHECK(window.documents.unsavedDocumentNames() == QStringList{book.book.pm.book()->title});
    CHECK(search.notices ==
          QStringList{QStringLiteral("6 matches replaced in the book. The changed texts are not "
                                     "saved yet – they have a \"*\" in the Navigator.")});
    CHECK(search.secondButtons == QStringList{QStringLiteral("&Save All")});
    for (const QString& id : {book.storm, book.calm, book.notes}) {
        const std::optional<core::ChapterVersions> versions = book.book.pm.versionsOf(id);
        REQUIRE(versions.has_value());
        REQUIRE(versions->count() == 1);
        const core::ChapterVersion version = *versions->newest();
        CHECK(version.origin == core::VersionOrigin::ReplaceAll);
        CHECK(version.found == QStringLiteral("storm"));
        CHECK(version.replacement == QStringLiteral("gale"));
    }
    CHECK(book.book.pm.versionsOf(book.calm)->newest()->replaced == 1);
    CHECK(book.book.pm.versionsOf(book.storm)->newest()->replaced == 3);
    // The matches as they are now: none
    search.coordinator.finishSearch();
    CHECK(search.foundTexts().isEmpty());

    // Undo of the notice: every text as it was
    REQUIRE(search.coordinator.canUndo());
    REQUIRE(search.undoButtons.size() == 1);
    search.undoButtons.first()();
    CHECK(storm->toKml() == stormBefore);
    CHECK(book.book.pm.chapterText(book.calm) == SearchedBook::CALM_TEXT);
    CHECK(book.book.pm.chapterText(book.foreword) == SearchedBook::FOREWORD_TEXT);
    CHECK(book.book.pm.chapterText(book.notes) == SearchedBook::NOTES_TEXT);
    // The texts of their files again have nothing to save; the notes keep their own changes
    for (const QString& id : {book.calm, book.foreword}) {
        CHECK_FALSE(book.book.pm.hasUnsavedText(id));
        CHECK_FALSE(window.navigator.isChapterDirty(id));
    }
    CHECK(book.book.pm.hasUnsavedText(book.notes));
    CHECK(window.navigator.isChapterDirty(book.notes));
    CHECK(window.statusBar.currentMessage() ==
          QStringLiteral("The texts are as they were before the replacement."));
    CHECK_FALSE(search.coordinator.canUndo());
    search.coordinator.finishSearch();
    CHECK(search.foundTexts().size() == 4);

    // Again, and the open text written in: the change is final
    CHECK(search.coordinator.replaceAllInBook() == 6);
    REQUIRE(search.coordinator.canUndo());
    storm->setCursorPosition({.paragraph = 0, .offset = 0});
    storm->insertText(QStringLiteral("x"));
    CHECK_FALSE(search.coordinator.canUndo());
    CHECK_FALSE(search.coordinator.undo());
    CHECK(window.statusBar.currentMessage() ==
          QStringLiteral("This can no longer be undone: the texts changed since."));
    CHECK(book.book.pm.chapterText(book.calm) == calmGale);

    // Saved with the book: every text in its file, without its "*"
    window.documents.onSaveAll();
    CHECK(fileOf(book.book, book.calm) == calmGale);
    CHECK(fileOf(book.book, book.foreword) == forewordGale);
    CHECK(fileOf(book.book, book.notes) == QStringLiteral("<kml><p>galey notes.</p></kml>"));
    for (const QString& id : {book.calm, book.foreword, book.notes, book.storm}) {
        CHECK_FALSE(book.book.pm.hasUnsavedText(id));
        CHECK_FALSE(window.navigator.isChapterDirty(id));
    }
    CHECK(window.documents.unsavedDocumentNames().isEmpty());

    // Nothing to replace
    search.find(QStringLiteral("hail"));
    CHECK(search.coordinator.replaceAllInBook() == 0);
}

TEST_CASE("Find in Book: Replace All in Book asks in the program's own window first",
          "[gui][search][book]") {
    const SearchedBook book;
    Window window;
    Search search(window);
    search.coordinator.setConfirmer(nullptr);  // the window itself
    search.find(QStringLiteral("storm"));
    REQUIRE(search.foundTexts().size() == 4);
    auto* replacement = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    using gui::dialogs::MessageDialog;

    // What changes to what, in how many texts, and the keys of Undo; Cancel: nothing changes
    replacement->setText(QStringLiteral("gale"));
    QStringList said;
    int replaced = -1;
    CHECK(test::answering([&]() { replaced = search.coordinator.replaceAllInBook(); },
                          MessageDialog::Answer::Cancel, said) == 1);
    CHECK(replaced == 0);
    REQUIRE(said.size() == 1);
    CHECK(said.first().contains(QStringLiteral("Replace All in Book")));
    CHECK(said.first().contains(QStringLiteral("6 matches of \"storm\" will change to \"gale\".")));
    CHECK(said.first().contains(QStringLiteral("Texts with matches: 4.")));
    CHECK(book.book.pm.chapterText(book.calm) == SearchedBook::CALM_TEXT);

    // Without a replacement the matches go
    replacement->clear();
    said.clear();
    CHECK(test::answering([&]() { replaced = search.coordinator.replaceAllInBook(); },
                          MessageDialog::Answer::Cancel, said) == 1);
    REQUIRE(said.size() == 1);
    CHECK(said.first().contains(QStringLiteral("6 matches of \"storm\" will be deleted.")));
    CHECK_FALSE(search.coordinator.canUndo());
}

TEST_CASE("Find in Book: the writer's Undo in a text undoes Replace All in Book in every text; "
          "Redo does it again",
          "[gui][search][book]") {
    const VersionSettings versionSettings;
    SearchedBook book;
    const QString quiet =
        book.book.pm.addElement(book.book.pm.chapterKindFor(core::BookPlace::Main),
                                QStringLiteral("Quiet"), core::BookPlace::Main);
    save(book.book, quiet, QStringLiteral("<kml><p>Quiet.</p></kml>"));
    Window window;
    Search search(window);
    window.navigator.onElementSelected(quiet, QStringLiteral("Quiet"));
    editor::BookEditor* still = openText(window, quiet);
    window.navigator.onElementSelected(book.storm, QStringLiteral("The Storm"));
    editor::BookEditor* storm = openText(window, book.storm);
    REQUIRE(still != nullptr);
    REQUIRE(storm != nullptr);
    const QString stormBefore = storm->toKml();
    search.find(QStringLiteral("storm"));
    QLineEdit* replacement = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    replacement->setText(QStringLiteral("gale"));
    REQUIRE(search.coordinator.replaceAllInBook() == 6);
    const QString stormAfter = storm->toKml();
    const QString calmAfter = QStringLiteral("<kml><p>Calm after the gale.</p></kml>");

    SECTION("in a text it changed") {
        REQUIRE(storm->canUndoCommand());
        storm->undoCommand();
    }
    SECTION("in an open text it did not change") {
        CHECK_FALSE(still->canUndo());
        REQUIRE(still->canUndoCommand());
        still->undoCommand();
    }
    SECTION("in the Search panel, outside its fields: the text in front") {
        gui::EditCoordinator edits(test::commands(), [storm]() { return storm; });
        REQUIRE(edits.canDo(gui::EditCoordinator::Edit::Undo, &search.panel));
        REQUIRE(edits.execute(gui::EditCoordinator::Edit::Undo, &search.panel));
    }

    // Every text as it was, in one step
    CHECK(storm->toKml() == stormBefore);
    CHECK(book.book.pm.chapterText(book.calm) == SearchedBook::CALM_TEXT);
    CHECK(book.book.pm.chapterText(book.foreword) == SearchedBook::FOREWORD_TEXT);
    CHECK(book.book.pm.chapterText(book.notes) == SearchedBook::NOTES_TEXT);
    CHECK_FALSE(search.coordinator.canUndo());
    CHECK_FALSE(storm->canUndoCommand());

    // Redo: the replacement again, in every text
    REQUIRE(search.coordinator.canRedo());
    CHECK(still->canRedoCommand());
    REQUIRE(storm->canRedoCommand());
    storm->redoCommand();
    CHECK(storm->toKml() == stormAfter);
    CHECK(book.book.pm.chapterText(book.calm) == calmAfter);
    CHECK(fileOf(book.book, book.calm) == SearchedBook::CALM_TEXT);
    CHECK(book.book.pm.chapterText(book.notes) == QStringLiteral("<kml><p>galey notes.</p></kml>"));
    CHECK(fileOf(book.book, book.notes) == SearchedBook::NOTES_SAVED);
    CHECK_FALSE(search.coordinator.canRedo());
    REQUIRE(search.coordinator.canUndo());

    // The text it did not change, written in: its Undo is its own again
    still->setCursorPosition({.paragraph = 0, .offset = 0});
    still->insertText(QStringLiteral("x"));
    CHECK_FALSE(search.coordinator.undoesFor(*still));
    still->undoCommand();
    CHECK(still->textDocument()->toPlainText() == QStringLiteral("Quiet."));
    CHECK(book.book.pm.chapterText(book.calm) == calmAfter);
    CHECK(search.coordinator.undoesFor(*storm));

    // A text it changed, written in: the change is final, its Undo is its own
    storm->setCursorPosition({.paragraph = 0, .offset = 0});
    storm->insertText(QStringLiteral("y"));
    CHECK_FALSE(search.coordinator.canUndo());
    CHECK_FALSE(search.coordinator.undoesFor(*storm));
    storm->undoCommand();
    CHECK(storm->toKml() == stormAfter);
    CHECK(book.book.pm.chapterText(book.calm) == calmAfter);
}

namespace {

/// File > Save All of the window for the time of a test, as the main window has it
class SaveAllCommand {
public:
    explicit SaveAllCommand(Window& window) {
        if (const gui::Command* command = test::commands().getCommand(ID)) {
            m_previous = *command;
        }
        gui::Command saveAll;
        saveAll.id = ID;
        saveAll.execute = [&window]() { window.documents.onSaveAll(); };
        test::commands().registerCommand(saveAll);
    }
    ~SaveAllCommand() {
        test::commands().unregisterCommand(ID);
        if (m_previous) {
            test::commands().registerCommand(*m_previous);
        }
    }

    SaveAllCommand(const SaveAllCommand&) = delete;
    SaveAllCommand& operator=(const SaveAllCommand&) = delete;
    SaveAllCommand(SaveAllCommand&&) = delete;
    SaveAllCommand& operator=(SaveAllCommand&&) = delete;

private:
    static constexpr const char* ID = "file.saveAll";
    std::optional<gui::Command> m_previous;
};

/// The visible button of @p bar with @p text
QPushButton* barButton(const QWidget& bar, const QString& text) {
    for (QPushButton* button : bar.findChildren<QPushButton*>()) {
        if (!button->isHidden() && button->text() == text) {
            return button;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Find in Book: Replace All in Book saves nothing; the bar says so, with Save All, and "
          "a text not open opens with the change to save",
          "[gui][search][book]") {
    const VersionSettings versionSettings;
    SearchedBook book;
    Window window;
    const SaveAllCommand saveAll(window);
    Search search(window);
    search.barOfWindow = true;
    search.find(QStringLiteral("storm"));
    auto* replacement = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    replacement->setText(QStringLiteral("gale"));

    // No text open: the bar under any tab, with Undo and Save All (test of 22.11)
    REQUIRE(window.tabs->count() == 0);
    REQUIRE(search.coordinator.replaceAllInBook() == 6);
    CHECK_FALSE(window.infoBar->isHidden());
    CHECK(window.infoBar->showsNotice());
    CHECK(window.infoBar->message() == search.notices.value(0));
    REQUIRE(barButton(*window.infoBar, QStringLiteral("&Undo")) != nullptr);
    QPushButton* saveButton = barButton(*window.infoBar, QStringLiteral("&Save All"));
    REQUIRE(saveButton != nullptr);
    CHECK(saveButton->toolTip() == QStringLiteral("Save all the changed texts and data of the book"));
    CHECK(fileOf(book.book, book.storm) == SearchedBook::STORM_TEXT);
    CHECK(window.navigator.isChapterDirty(book.storm));

    SECTION("Save All on the bar saves every text") {
        saveButton->click();
        CHECK(window.infoBar->isHidden());
        CHECK(fileOf(book.book, book.storm).contains(QStringLiteral("The gale came at night.")));
        CHECK(fileOf(book.book, book.calm) ==
              QStringLiteral("<kml><p>Calm after the gale.</p></kml>"));
        CHECK_FALSE(window.navigator.isChapterDirty(book.storm));
        CHECK_FALSE(window.navigator.isChapterDirty(book.calm));
        CHECK(window.documents.unsavedDocumentNames().isEmpty());
    }

    SECTION("a text opened: the change as an edit of its tab, its file the saved text") {
        window.navigator.onElementSelected(book.storm, QStringLiteral("The Storm"));
        editor::BookEditor* storm = openText(window, book.storm);
        REQUIRE(storm != nullptr);
        CHECK(storm->textDocument()->toPlainText().startsWith(
            QStringLiteral("The gale came at night.")));
        CHECK(storm->isModified());
        CHECK(window.tabs->tabText(window.tabs->currentIndex()).startsWith(QLatin1Char('*')));
        CHECK(window.navigator.isChapterDirty(book.storm));
        CHECK(fileOf(book.book, book.storm) == SearchedBook::STORM_TEXT);

        // Its Undo gives the text of its file back: nothing to save
        REQUIRE(storm->canUndo());
        storm->undo();
        CHECK(storm->textDocument()->toPlainText().startsWith(
            QStringLiteral("The storm came at night.")));
        CHECK(test::waitUntil([&]() { return !window.navigator.isChapterDirty(book.storm); }));
        CHECK_FALSE(window.tabs->tabText(window.tabs->currentIndex()).startsWith(QLatin1Char('*')));
        CHECK(window.navigator.isChapterDirty(book.calm));
    }
}

// =============================================================================
// The panel
// =============================================================================

TEST_CASE("Search panel: the keys, the options, and the tree kept as it was",
          "[gui][search][book]") {
    SearchPanel panel;
    int searches = 0;
    QStringList activated;
    int chosen = 0;
    int back = 0;
    int replace = 0;
    QObject::connect(&panel, &SearchPanel::searchRequested, [&searches]() { ++searches; });
    QObject::connect(&panel, &SearchPanel::hitActivated, [&activated](int text, int hit, bool keys) {
        activated << QStringLiteral("%1 %2 %3")
                         .arg(text)
                         .arg(hit)
                         .arg(keys ? QStringLiteral("true") : QStringLiteral("false"));
    });
    QObject::connect(&panel, &SearchPanel::hitChosen, [&chosen]() { ++chosen; });
    QObject::connect(&panel, &SearchPanel::editorFocusRequested, [&back]() { ++back; });
    QObject::connect(&panel, &SearchPanel::replaceAllRequested, [&replace]() { ++replace; });
    QLineEdit* field = widgetNamed<QLineEdit>(panel, QStringLiteral("Find in Book"));
    REQUIRE(field != nullptr);

    // Typing asks for the search a moment later, Enter at once
    field->setText(QStringLiteral("storm"));
    CHECK(searches == 0);
    CHECK(test::waitUntil([&searches]() { return searches == 1; }));
    press(field, Qt::Key_Return);
    CHECK(searches == 2);

    // The options' keys, as on the find bar; each asks for the search
    const QList<QKeyCombination> keys = editor::FindReplaceBar::optionKeys();
    press(field, keys.at(0).key(), keys.at(0).keyboardModifiers());
    CHECK(panel.options().caseSensitive);
    press(field, keys.at(1).key(), keys.at(1).keyboardModifiers());
    CHECK(panel.options().wholeWord);
    press(field, keys.at(2).key(), keys.at(2).keyboardModifiers());
    CHECK(panel.options().useRegex);
    CHECK(searches == 5);
    // Set by the program: no search
    panel.setOptions({});
    panel.setSearchText(QStringLiteral("rain"));
    CHECK_FALSE(test::waitUntil([&searches]() { return searches > 5; }, 500));

    // The texts: chosen and folded as they were after a refresh
    const gui::SearchPanelHit hit{
        .context = QStringLiteral("The storm came."), .start = 4, .length = 5, .note = QString()};
    panel.setTexts(
        {{.key = QStringLiteral("a"), .title = QStringLiteral("One"), .count = 2, .hits = {hit, hit}},
         {.key = QStringLiteral("b"), .title = QStringLiteral("Two"), .count = 1, .hits = {hit}}});
    QTreeWidget* tree = panel.tree();
    REQUIRE(tree->topLevelItemCount() == 2);
    CHECK(tree->topLevelItem(0)->isExpanded());
    panel.setCurrentHit({.text = 0, .hit = 1});
    CHECK(chosen == 0);
    tree->topLevelItem(1)->setExpanded(false);
    panel.setTexts(
        {{.key = QStringLiteral("c"), .title = QStringLiteral("New"), .count = 1, .hits = {hit}},
         {.key = QStringLiteral("a"), .title = QStringLiteral("One"), .count = 2, .hits = {hit, hit}},
         {.key = QStringLiteral("b"), .title = QStringLiteral("Two"), .count = 1, .hits = {hit}}});
    CHECK(panel.currentHit() == SearchPanel::HitIndex{1, 1});
    CHECK(tree->topLevelItem(0)->isExpanded());
    CHECK_FALSE(tree->topLevelItem(2)->isExpanded());
    CHECK(chosen == 0);

    // Down from the field to the first match; Enter goes to it with the keys; Esc back
    press(field, Qt::Key_Down);
    CHECK(panel.currentHit() == SearchPanel::HitIndex{0, 0});
    CHECK(chosen == 1);
    press(tree, Qt::Key_Return);
    CHECK(activated == QStringList{QStringLiteral("0 0 true")});
    press(tree, Qt::Key_Escape);
    CHECK(back == 1);

    // Replace All in Book: as it is allowed, Enter in the field of the replacement presses it
    QLineEdit* replacement = widgetNamed<QLineEdit>(panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    panel.setReplaceEnabled(false, QStringLiteral("No book is open"));
    press(replacement, Qt::Key_Return);
    CHECK(replace == 0);
    panel.setReplaceEnabled(true);
    press(replacement, Qt::Key_Return);
    CHECK(replace == 1);
}

TEST_CASE("Find in Book: all forms (Alt+M), without Replace All in Book",
          "[gui][search][book][forms]") {
    const SearchedBook book;
    Window window;
    Search search(window);
    QStringList asked;
    search.coordinator.setFormsOf([&asked](const QString& text) {
        asked << text;
        return QStringList{QStringLiteral("storm"), QStringLiteral("storms")};
    });

    // The forms as whole words: "Stormy" is not one of them
    SearchOptions options;
    options.allForms = true;
    search.find(QStringLiteral("storm"), options);
    CHECK(asked == QStringList{QStringLiteral("storm")});
    CHECK(search.foundTexts() == QStringList{QStringLiteral("Foreword 1"),
                                             QStringLiteral("The Storm 3"),
                                             QStringLiteral("The Calm 1")});

    // Replace All in Book is off, and says why
    CHECK(search.coordinator.whyNotReplace().contains(QStringLiteral("all forms")));
    auto* replace = widgetNamed<QPushButton>(search.panel, QStringLiteral("Replace All in Book"));
    REQUIRE(replace != nullptr);
    CHECK_FALSE(replace->isEnabled());
    CHECK(search.coordinator.replaceAllInBook() == -1);
    CHECK(search.asked.isEmpty());

    // Without the option: the text itself, and Replace All in Book again
    search.find(QStringLiteral("storm"));
    CHECK(asked.size() == 1);
    CHECK(search.foundTexts().size() == 4);
    CHECK(search.coordinator.whyNotReplace().isEmpty());

    // Alt+M turns it on in the panel, as on the find bar
    auto* field = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Find in Book"));
    REQUIRE(field != nullptr);
    const QKeyCombination formsKey = editor::FindReplaceBar::optionKeys().at(3);
    press(field, formsKey.key(), formsKey.keyboardModifiers());
    CHECK(search.panel.options().allForms);
    press(field, formsKey.key(), formsKey.keyboardModifiers());
    CHECK_FALSE(search.panel.options().allForms);
}

// =============================================================================
// A series
// =============================================================================

TEST_CASE("Find in Book: a series, in the current volume or in the whole series",
          "[gui][search][book][series]") {
    const VersionSettings versionSettings;
    SearchedBook book;
    Window window;
    Search search(window);
    auto* series = search.panel.findChild<QToolButton*>(QStringLiteral("searchWholeSeries"));
    REQUIRE(series != nullptr);
    const auto replaceText = [&search]() {
        // A WrappingButton has no Q_OBJECT, so it is found among the push buttons
        QStringList texts;
        for (const QPushButton* button : search.panel.findChildren<QPushButton*>()) {
            if (const auto* wrapping = dynamic_cast<const gui::WrappingButton*>(button)) {
                texts << wrapping->fullText();
            }
        }
        REQUIRE(texts.size() == 1);
        return texts.constFirst();
    };
    // One book: no option Whole Series
    CHECK_FALSE(series->isVisibleTo(&search.panel));
    CHECK_FALSE(search.panel.wholeSeries());

    // A second volume, with a storm of its own; the first one stays current
    core::NewBook request;
    request.title = QStringLiteral("Dunes");
    const QString dunes = book.book.pm.addBook(request);
    REQUIRE_FALSE(dunes.isEmpty());
    CHECK(series->isVisibleTo(&search.panel));
    const core::ProjectBook& second = book.book.pm.project()->books.at(1);
    REQUIRE_FALSE(second.mainElements.isEmpty());
    const QString sandstorm = second.mainElements.constFirst().id;
    const QString title = second.mainElements.constFirst().title;
    save(book.book, sandstorm, QStringLiteral("<kml><p>A sandstorm and a storm.</p></kml>"));

    // The current volume: only its texts
    search.find(QStringLiteral("storm"));
    CHECK(search.foundTexts() ==
          QStringList{QStringLiteral("Foreword 1"), QStringLiteral("The Storm 3"),
                      QStringLiteral("The Calm 1"), QStringLiteral("Notes 1")});
    CHECK(replaceText() == QStringLiteral("Replace All in Book"));

    // The whole series: the texts of both volumes in their order, each with its volume
    series->click();
    search.coordinator.finishSearch();
    CHECK(search.panel.wholeSeries());
    CHECK(search.foundTexts() ==
          QStringList{QStringLiteral("Foreword, volume 1 1"),
                      QStringLiteral("The Storm, volume 1 3"),
                      QStringLiteral("The Calm, volume 1 1"), QStringLiteral("Notes, volume 1 1"),
                      QStringLiteral("%1, volume 2 2").arg(title)});
    CHECK(replaceText() == QStringLiteral("Replace All in Series"));

    // Without it, another current volume: its matches
    series->click();
    search.coordinator.finishSearch();
    REQUIRE(book.book.pm.setCurrentBook(dunes));
    search.coordinator.finishSearch();
    CHECK(search.foundTexts() == QStringList{QStringLiteral("%1 2").arg(title)});
    CHECK(replaceText() == QStringLiteral("Replace All in Book"));

    // Replace All in Series: every text of the series
    series->click();
    search.coordinator.finishSearch();
    auto* replacement = widgetNamed<QLineEdit>(search.panel, QStringLiteral("Replace With"));
    REQUIRE(replacement != nullptr);
    replacement->setText(QStringLiteral("gale"));
    CHECK(search.coordinator.replaceAllInBook() == 8);
    CHECK(search.asked == QStringList{QStringLiteral("8 in 5")});
    CHECK(book.book.pm.chapterText(sandstorm) ==
          QStringLiteral("<kml><p>A sandgale and a gale.</p></kml>"));
    CHECK(book.book.pm.chapterText(book.calm) ==
          QStringLiteral("<kml><p>Calm after the gale.</p></kml>"));

    // One book again: the option goes, off
    search.panel.setSeries(false);
    CHECK_FALSE(series->isVisibleTo(&search.panel));
    CHECK_FALSE(series->isChecked());
    CHECK_FALSE(search.panel.wholeSeries());
}

}  // namespace kalahari
