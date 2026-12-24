// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_spelling.cpp
/// @brief Spelling as you type in the editor: waves under the misspelled words, checked in
///        short turns from the paragraphs in view, kept through the edits that leave their
///        words as they were, none under the word being typed

#include "kalahari_tests/benchmarks/test_document_generator.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include <kalahari/core/book_type_package.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/paragraph_styles.h>
#include <kalahari/editor/spell_check_service.h>
#include <kalahari/editor/text_highlight.h>
#include <kalahari/editor/text_keys.h>
#include <kalahari/editor/text_source_adapter.h>
#include <kalahari/gui/utils/access_keys.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QTextBlock>
#include <QMenu>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <vector>

namespace kalahari::editor {

using test::DICTIONARY_WAIT_MS;
using test::isFindingWords;
using test::kmlOf;
using test::OffScreenPopups;
using test::PopupMenuKey;
using test::runEventLoop;
using test::runPopupMenu;
using test::waitUntil;

namespace {

/// A service checking with the shipped English dictionary
std::unique_ptr<SpellCheckService> englishService() {
    auto service = std::make_unique<SpellCheckService>();
    REQUIRE(service->loadDictionary(QStringLiteral("en_US")));
    return service;
}

/// The words with a spelling wave in a paragraph, in their order
QStringList wavyWords(const BookEditor& editor, int paragraph) {
    const QString text = editor.textDocument()->findBlockByNumber(paragraph).text();
    QStringList words;
    for (const TextHighlight& highlight :
         QTextDocumentSource(editor.textDocument()).paragraphHighlights(paragraph)) {
        if (highlight.kind == HighlightKind::Spelling) {
            words.append(text.mid(highlight.start, highlight.length));
        }
    }
    return words;
}

/// An editor with the paragraphs, checked with @p spelling, shown like a small window
std::unique_ptr<BookEditor> shownEditor(const QStringList& paragraphs,
                                        SpellCheckService* spelling) {
    auto editor = std::make_unique<BookEditor>();
    editor->resize(600, 400);
    editor->fromKml(kmlOf(paragraphs));
    editor->setSpellCheckService(spelling);
    editor->show();
    return editor;
}

/// Run the event loop until the editor has checked what it has to
bool checked(const BookEditor& editor) {
    return waitUntil([&editor]() { return !editor.isSpellCheckPending(); }, DICTIONARY_WAIT_MS);
}

/// Type text as the keyboard does, a key at a time
void type(BookEditor& editor, const QString& text) {
    for (const QChar c : text) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(c));
        QCoreApplication::sendEvent(&editor, &press);
    }
}

void pressKey(BookEditor& editor, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QCoreApplication::sendEvent(&editor, &press);
}

/// Press the key the text has for a move on the program's system: the start of the line is
/// Home on Windows and Linux, Cmd+Left on macOS, where Home moves only the view
void pressTextKey(BookEditor& editor, TextKeyAction action) {
    const std::vector<TextKey>& keys = textKeys(isMacOS());
    const auto key = std::ranges::find_if(keys, [action](const TextKey& textKey) {
        return textKey.action == action && !textKey.extendSelection;
    });
    REQUIRE(key != keys.end());
    QKeyEvent press(QEvent::KeyPress, key->keys.key(), key->keys.keyboardModifiers());
    QCoreApplication::sendEvent(&editor, &press);
}

/// The first popup menu that shows while it lives, as it shows: its items, and those of its
/// first submenu
class MenuAtShow : public QObject {
public:
    MenuAtShow() { QCoreApplication::instance()->installEventFilter(this); }
    ~MenuAtShow() override { QCoreApplication::instance()->removeEventFilter(this); }
    MenuAtShow(const MenuAtShow&) = delete;
    MenuAtShow& operator=(const MenuAtShow&) = delete;
    MenuAtShow(MenuAtShow&&) = delete;
    MenuAtShow& operator=(MenuAtShow&&) = delete;

    QStringList texts;
    QList<const QAction*> actions;
    QStringList submenuTexts;
    QList<bool> submenuEnabled;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        const auto* menu = qobject_cast<QMenu*>(watched);
        if (menu != nullptr && event->type() == QEvent::Show && texts.isEmpty()) {
            const QMenu* submenu = nullptr;
            for (const QAction* action : menu->actions()) {
                texts << action->text();
                actions << action;
                if (submenu == nullptr) {
                    submenu = action->menu();
                }
            }
            if (submenu != nullptr) {
                for (const QAction* action : submenu->actions()) {
                    submenuTexts << action->text();
                    submenuEnabled << action->isEnabled();
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

/// The menu key: the context menu from the keyboard, at the cursor
void pressMenuKey(BookEditor& editor) {
    QContextMenuEvent event(QContextMenuEvent::Keyboard, QPoint(), QPoint());
    QCoreApplication::sendEvent(&editor, &event);
}

/// Shift+F10, the second key of the context menu on Windows and Linux; macOS has the keys of
/// its own text fields, without it, so there the menu key opens the menu
void pressShiftF10(BookEditor& editor) {
    if constexpr (isMacOS()) {
        pressMenuKey(editor);
    } else {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
        QCoreApplication::sendEvent(&editor, &press);
    }
}

}  // namespace

TEST_CASE("Spelling: the misspelled words of a shown editor get waves", "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("The speling is bad."),
                               QStringLiteral("Another mistakke here, and NATO is fine.")},
                              spelling.get());
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList{"speling"});
    CHECK(wavyWords(*editor, 1) == QStringList{"mistakke"});

    SECTION("a document loaded later is checked too") {
        editor->fromKml(kmlOf({QStringLiteral("Fresh txet")}));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList{"txet"});
    }
}

TEST_CASE("Spelling: a paragraph in Code is not checked", "[editor][spelling][styles]") {
    auto spelling = englishService();
    auto editor = std::make_unique<BookEditor>();
    editor->resize(600, 400);
    kalahari::core::PackageParagraphStyle normal;
    normal.id = QStringLiteral("normal");
    kalahari::core::PackageParagraphStyle code;
    code.id = QStringLiteral("code");
    code.properties.insert(QStringLiteral("spellCheck"), false);
    editor->setParagraphStyles(ParagraphStyleSet::fromPackage({normal, code}, QStringLiteral("en")));
    editor->fromKml(QStringLiteral(
        "<kml><p style=\"code\">int speling = 0;</p><p>The speling is bad.</p></kml>"));
    editor->setSpellCheckService(spelling.get());
    editor->show();
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0).isEmpty());
    CHECK(wavyWords(*editor, 1) == QStringList{"speling"});

    SECTION("put in Normal, it gets its waves; in Code again, they go") {
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        editor->applyParagraphStyle(QStringLiteral("normal"));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList{"speling"});
        editor->applyParagraphStyle(QStringLiteral("code"));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0).isEmpty());
    }
}

TEST_CASE("Spelling: a hidden editor is checked when it is shown", "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = std::make_unique<BookEditor>();
    editor->resize(600, 400);
    editor->setSpellCheckService(spelling.get());
    editor->fromKml(kmlOf({QStringLiteral("One mistakke.")}));
    runEventLoop(50);
    CHECK(wavyWords(*editor, 0).isEmpty());
    CHECK_FALSE(editor->isSpellCheckPending());

    editor->show();
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
}

TEST_CASE("Spelling: the word being typed gets its wave when the cursor leaves it",
          "[editor][spelling]") {
    auto spelling = englishService();
    // A comma before the word: autocorrect gives it no capital, as it would after a period
    auto editor = shownEditor({QStringLiteral("The end,")}, spelling.get());
    REQUIRE(checked(*editor));
    editor->setCursorPosition({.paragraph = 0, .offset = 8});

    type(*editor, QStringLiteral(" mistakke"));
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0).isEmpty());

    // A space after it: the cursor left it
    type(*editor, QStringLiteral(" and"));
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});

    // The cursor moved away from the word being typed
    type(*editor, QStringLiteral("zz"));
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
    pressTextKey(*editor, TextKeyAction::LineStart);
    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "andzz"}));
}

TEST_CASE("Spelling: the waves of the words an edit leaves as they were stay",
          "[editor][spelling]") {
    auto spelling = englishService();
    // "mistakke" from 4, "anothr" from 17
    auto editor = shownEditor({QStringLiteral("One mistakke and anothr one.")}, spelling.get());
    REQUIRE(checked(*editor));
    REQUIRE(wavyWords(*editor, 0) == QStringList({"mistakke", "anothr"}));

    // Each time at once, before the paragraphs are checked again, and after it
    SECTION("text put in before them") {
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        editor->insertText(QStringLiteral("Now "));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "anothr"}));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "anothr"}));
    }

    SECTION("text put in between them") {
        editor->setCursorPosition({.paragraph = 0, .offset = 13});
        editor->insertText(QStringLiteral("big "));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "anothr"}));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "anothr"}));
    }

    SECTION("a new paragraph between them") {
        editor->setCursorPosition({.paragraph = 0, .offset = 13});
        pressKey(*editor, Qt::Key_Return);
        CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
        CHECK(wavyWords(*editor, 1) == QStringList{"anothr"});
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
        CHECK(wavyWords(*editor, 1) == QStringList{"anothr"});
    }

    SECTION("a new paragraph before them") {
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        pressKey(*editor, Qt::Key_Return);
        CHECK(wavyWords(*editor, 0).isEmpty());
        CHECK(wavyWords(*editor, 1) == QStringList({"mistakke", "anothr"}));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 1) == QStringList({"mistakke", "anothr"}));
    }

    SECTION("an edit in a misspelled word takes its wave off until it is checked") {
        editor->setCursorPosition({.paragraph = 0, .offset = 8});
        editor->insertText(QStringLiteral("x"));
        CHECK(wavyWords(*editor, 0) == QStringList{"anothr"});
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistxakke", "anothr"}));

        // A word made right loses its wave
        editor->undo();
        editor->setCursorPosition({.paragraph = 0, .offset = 22});
        editor->insertText(QStringLiteral("e"));
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
    }

    SECTION("joined to a letter, a word is another word") {
        editor->setCursorPosition({.paragraph = 0, .offset = 23});
        editor->insertText(QStringLiteral("s"));
        CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList({"mistakke", "anothrs"}));
    }
}

TEST_CASE("Spelling: the writer's own words lose their waves in every editor",
          "[editor][spelling]") {
    auto spelling = englishService();
    auto first = shownEditor({QStringLiteral("One mistakke here.")}, spelling.get());
    auto second = shownEditor({QStringLiteral("Another mistakke and anothr.")}, spelling.get());
    REQUIRE(checked(*first));
    REQUIRE(checked(*second));

    // Add to Your Words
    spelling->addToUserDictionary(QStringLiteral("mistakke"));
    REQUIRE(checked(*first));
    REQUIRE(checked(*second));
    CHECK(wavyWords(*first, 0).isEmpty());
    CHECK(wavyWords(*second, 0) == QStringList{"anothr"});

    // Ignore All
    spelling->ignoreWord(QStringLiteral("anothr"));
    REQUIRE(checked(*second));
    CHECK(wavyWords(*second, 0).isEmpty());

    // Taken out of the dictionary again
    spelling->removeFromUserDictionary(QStringLiteral("mistakke"));
    REQUIRE(checked(*first));
    CHECK(wavyWords(*first, 0) == QStringList{"mistakke"});
}

TEST_CASE("Spelling: turned off, the waves go at once", "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("One mistakke.")}, spelling.get());
    REQUIRE(checked(*editor));
    REQUIRE(wavyWords(*editor, 0) == QStringList{"mistakke"});

    SECTION("the checking off and on") {
        spelling->setEnabled(false);
        CHECK(wavyWords(*editor, 0).isEmpty());
        CHECK_FALSE(editor->isSpellCheckPending());
        spelling->setEnabled(true);
        REQUIRE(checked(*editor));
        CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
    }

    SECTION("a language without a dictionary") {
        spelling->unloadDictionary();
        CHECK(wavyWords(*editor, 0).isEmpty());
    }

    SECTION("the editor without a dictionary") {
        editor->setSpellCheckService(nullptr);
        CHECK(wavyWords(*editor, 0).isEmpty());
        CHECK(editor->spellCheckService() == nullptr);
    }

    SECTION("the dictionary gone") {
        spelling.reset();
        CHECK(wavyWords(*editor, 0).isEmpty());
        CHECK(editor->spellCheckService() == nullptr);
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        editor->insertText(QStringLiteral("Still "));
        runEventLoop(50);
        CHECK(wavyWords(*editor, 0).isEmpty());
    }
}

TEST_CASE("Spelling: the paragraphs in view are checked first", "[editor][spelling]") {
    auto spelling = englishService();
    QStringList paragraphs;
    for (int i = 0; i < 6000; ++i) {
        paragraphs << QStringLiteral("Paragraph %1 has one mistakke and nothing more to say.")
                          .arg(i);
    }
    auto editor = shownEditor(paragraphs, nullptr);
    editor->setCursorPosition({.paragraph = 5000, .offset = 0});
    editor->ensureCursorVisible();
    runEventLoop(20);

    // Checked in short turns: the view first, then the text from its start
    editor->setSpellCheckService(spelling.get());
    REQUIRE(waitUntil([&editor]() { return !wavyWords(*editor, 5000).isEmpty(); },
                      DICTIONARY_WAIT_MS));
    CHECK(wavyWords(*editor, 4000).isEmpty());
    CHECK(editor->isSpellCheckPending());

    REQUIRE(checked(*editor));
    CHECK(wavyWords(*editor, 0) == QStringList{"mistakke"});
    CHECK(wavyWords(*editor, 4000) == QStringList{"mistakke"});
    CHECK(wavyWords(*editor, 5999) == QStringList{"mistakke"});
}

// =============================================================================
// From the keyboard
// =============================================================================

TEST_CASE("Spelling: Next Spelling or Grammar Issue selects the misspelled words in turn, "
          "round the text",
          "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("The speling is bad."),
                               QStringLiteral("All good here."),
                               QStringLiteral("Another mistakke, and anothr.")},
                              spelling.get());

    SECTION("in turn, the paragraphs not checked yet checked on the way") {
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("speling"));
        CHECK(editor->cursorPosition() == CursorPosition{0, 11});
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("anothr"));

        // After the last one, from the start of the text
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("speling"));
    }

    SECTION("the word the cursor is in comes first") {
        editor->setCursorPosition({.paragraph = 2, .offset = 10});
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
    }

    SECTION("before the cursor in its paragraph when back at it") {
        editor->setCursorPosition({.paragraph = 2, .offset = 18});
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("anothr"));
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("speling"));
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
    }

    SECTION("the word just typed counts") {
        editor->setCursorPosition({.paragraph = 1, .offset = 14});
        type(*editor, QStringLiteral(" Erorr"));
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("Erorr"));
        CHECK(wavyWords(*editor, 1) == QStringList{"Erorr"});
    }

    SECTION("a word put right is passed over") {
        editor->setCursorPosition({.paragraph = 0, .offset = 0});
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        editor->insertText(QStringLiteral("spelling"));
        REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
    }

    SECTION("none in a text without misspelled words, or while the spelling is off") {
        editor->fromKml(kmlOf({QStringLiteral("All good here.")}));
        CHECK(editor->goToNextIssue() == BookEditor::IssueSearch::NotFound);
        CHECK_FALSE(editor->hasSelection());

        editor->fromKml(kmlOf({QStringLiteral("One mistakke.")}));
        spelling->setEnabled(false);
        CHECK(editor->goToNextIssue() == BookEditor::IssueSearch::NotFound);
        CHECK_FALSE(editor->hasSelection());
    }
}

TEST_CASE("Spelling: the menu key and Shift+F10 offer what to put in place of the word at "
          "the cursor",
          "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("The speling is bad.")}, spelling.get());
    REQUIRE(checked(*editor));
    editor->setCursorPosition({.paragraph = 0, .offset = 11});  // right after the word

    // The items' words, without their access keys
    const auto offered = [](const QStringList& texts) {
        QStringList words;
        for (const QString& text : texts) {
            words << kalahari::gui::withoutAccessKey(text);
        }
        return words.contains(QStringLiteral("spelling")) &&
               words.contains(QStringLiteral("Ignore All")) &&
               words.contains(QStringLiteral("Add to Your Words (All Books)")) &&
               words.contains(QStringLiteral("Paste"));
    };

    SECTION("the menu key") {
        const QStringList texts = runPopupMenu([&editor]() { pressMenuKey(*editor); });
        CHECK(offered(texts));
    }

    SECTION("Shift+F10, choosing a word") {
        const QStringList texts =
            runPopupMenu([&editor]() { pressShiftF10(*editor); }, QStringLiteral("spelling"));
        CHECK(offered(texts));
        CHECK(editor->textDocument()->findBlockByNumber(0).text() ==
              QStringLiteral("The spelling is bad."));
    }

    SECTION("the word just typed, before its wave") {
        editor->setCursorPosition({.paragraph = 0, .offset = 19});
        type(*editor, QStringLiteral(" Erorr"));
        const QStringList texts =
            runPopupMenu([&editor]() { pressShiftF10(*editor); }, QStringLiteral("Error"));
        CHECK(texts.contains(QStringLiteral("Add to Your &Words (All Books)")));
        CHECK(editor->textDocument()->findBlockByNumber(0).text() ==
              QStringLiteral("The speling is bad. Error"));
    }

    SECTION("F10 alone opens no menu") {
        const QStringList texts = runPopupMenu([&editor]() { pressKey(*editor, Qt::Key_F10); });
        CHECK(texts.isEmpty());
    }
}

TEST_CASE("Spelling: the words for a misspelled one in the submenu Suggestions, Loading... "
          "until they are found; the menu stays as it opened",
          "[editor][spelling][menu]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("The wrod is bad.")}, spelling.get());
    REQUIRE(checked(*editor));
    REQUIRE_FALSE(spelling->knownSuggestions(QStringLiteral("wrod")).has_value());
    editor->setCursorPosition({.paragraph=0, .offset=6});

    // The menu as it shows, and once the words are found
    const OffScreenPopups offScreen;
    const MenuAtShow shownMenu;
    QStringList afterwards;
    QStringList wordsAfterwards;
    QList<bool> boldAfterwards;
    QList<const QAction*> itemsAfterwards;
    bool stillLoading = true;
    int ticks = 0;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&]() {
        QMenu* menu = offScreen.shown();
        if (menu == nullptr) {
            return;
        }
        if (isFindingWords(menu) && ++ticks * 5 < DICTIONARY_WAIT_MS) {
            return;
        }
        poll.stop();
        stillLoading = isFindingWords(menu);
        for (const QAction* action : menu->actions()) {
            afterwards << action->text();
            itemsAfterwards << action;
            if (const QMenu* words = action->menu()) {
                for (const QAction* word : words->actions()) {
                    wordsAfterwards << word->text();
                    boldAfterwards << word->font().bold();
                }
            }
        }
        menu->close();
    });
    poll.start(5);
    pressMenuKey(*editor);

    // On top the submenu, with Loading... only, which cannot be chosen
    REQUIRE_FALSE(shownMenu.texts.isEmpty());
    CHECK(shownMenu.texts.first() == QStringLiteral("&Suggestions"));
    CHECK(shownMenu.submenuTexts == QStringList{QStringLiteral("Loading...")});
    CHECK(shownMenu.submenuEnabled == QList<bool>{false});

    // The words take its place in the submenu, in bold; the menu has the same items
    CHECK_FALSE(stillLoading);
    CHECK(afterwards == shownMenu.texts);
    CHECK(itemsAfterwards == shownMenu.actions);
    CHECK(wordsAfterwards.contains(QStringLiteral("word")));
    CHECK_FALSE(wordsAfterwards.contains(QStringLiteral("Loading...")));
    CHECK(std::ranges::all_of(boldAfterwards, [](bool bold) { return bold; }));

    // Found once, the words are in the submenu as it opens
    const QStringList texts = runPopupMenu([&editor]() { pressMenuKey(*editor); }, QStringLiteral("word"));
    CHECK_FALSE(texts.contains(QStringLiteral("Loading...")));
    CHECK(editor->textDocument()->findBlockByNumber(0).text() == QStringLiteral("The word is bad."));
}

TEST_CASE("Spelling: the keys of Next Spelling or Grammar Issue go on to the next issue from "
          "the menu",
          "[editor][spelling]") {
    auto spelling = englishService();
    auto editor = shownEditor({QStringLiteral("The speling is bad."),
                               QStringLiteral("Another mistakke.")},
                              spelling.get());
    REQUIRE(checked(*editor));

    // The application's command with F7, going to the next issue
    QAction next(QStringLiteral("Next Spelling or Grammar Issue"));
    next.setShortcut(QKeySequence(Qt::Key_F7));
    int runs = 0;
    QObject::connect(&next, &QAction::triggered, [&runs, &editor]() {
        ++runs;
        editor->goToNextIssue();
    });
    editor->setNextIssueAction(&next);
    editor->setCursorPosition({.paragraph = 0, .offset = 0});
    REQUIRE(editor->goToNextIssue() == BookEditor::IssueSearch::Found);
    REQUIRE(editor->selectedText() == QStringLiteral("speling"));

    SECTION("F7 in the menu of a word: the menu closes and the next word is selected") {
        const PopupMenuKey f7(Qt::Key_F7);
        pressMenuKey(*editor);
        REQUIRE(f7.menusShown() == 1);
        CHECK(f7.keyTaken());
        CHECK_FALSE(f7.stayedOpen());
        REQUIRE(waitUntil([&runs]() { return runs > 0; }));
        CHECK(runs == 1);
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
    }

    SECTION("the keys the writer gave the command instead") {
        next.setShortcut(QKeySequence(Qt::Key_F8));
        {
            const PopupMenuKey f7(Qt::Key_F7);
            pressMenuKey(*editor);
            CHECK(f7.stayedOpen());
        }
        CHECK_FALSE(waitUntil([&runs]() { return runs > 0; }, 100));
        const PopupMenuKey f8(Qt::Key_F8);
        pressMenuKey(*editor);
        CHECK_FALSE(f8.stayedOpen());
        REQUIRE(waitUntil([&runs]() { return runs > 0; }));
        CHECK(editor->selectedText() == QStringLiteral("mistakke"));
    }

    SECTION("another key leaves the menu open") {
        const PopupMenuKey f6(Qt::Key_F6);
        pressMenuKey(*editor);
        REQUIRE(f6.menusShown() == 1);
        CHECK_FALSE(f6.keyTaken());
        CHECK(f6.stayedOpen());
        CHECK_FALSE(waitUntil([&runs]() { return runs > 0; }, 100));
        CHECK(editor->selectedText() == QStringLiteral("speling"));
    }
}

// =============================================================================
// Benchmark (hidden): run with "[benchmark][spelling]"
// =============================================================================

TEST_CASE("Spelling benchmark: a 150k-word chapter", "[.][benchmark][spelling]") {
    QStringList lines;

    QElapsedTimer clock;
    SpellCheckService spelling;
    clock.start();
    REQUIRE(spelling.loadDictionary(QStringLiteral("pl_PL")));
    lines << QStringLiteral("pl_PL loaded now: %1 ms").arg(clock.elapsed());
    clock.restart();
    REQUIRE(spelling.loadDictionary(QStringLiteral("en_US")));
    lines << QStringLiteral("en_US loaded now: %1 ms").arg(clock.elapsed());

    kalahari::benchmarks::TestDocumentGenerator::Config config;
    config.targetWordCount = 150000;
    kalahari::benchmarks::TestDocumentGenerator generator(config);
    QString kml = generator.generateKml();

    // A misspelled word now and then: every twentieth "and" (the generator's words are right)
    int found = 0;
    for (qsizetype at = kml.indexOf(QStringLiteral(" and ")); at >= 0;
         at = kml.indexOf(QStringLiteral(" and "), at + 5)) {
        if (++found % 20 == 0) {
            kml.replace(at, 5, QStringLiteral(" adn "));
        }
    }
    auto editor = std::make_unique<BookEditor>();
    editor->resize(1000, 800);
    editor->fromKml(kml);
    editor->show();
    runEventLoop(50);

    // The longest time the event loop waits, without the check and while the text is checked
    QElapsedTimer sinceTick;
    qint64 longestGap = 0;
    QTimer ticker;
    QObject::connect(&ticker, &QTimer::timeout, [&sinceTick, &longestGap]() {
        longestGap = std::max(longestGap, sinceTick.restart());
    });
    ticker.start(1);
    sinceTick.start();
    runEventLoop(1000);
    lines << QStringLiteral("longest wait of the event loop without the check: %1 ms")
                 .arg(longestGap);

    longestGap = 0;
    sinceTick.restart();
    clock.restart();
    editor->setSpellCheckService(&spelling);
    REQUIRE(checked(*editor));
    const qint64 whole = clock.elapsed();
    ticker.stop();
    const int paragraphs = static_cast<int>(editor->paragraphCount());
    int waves = 0;
    for (int i = 0; i < paragraphs; ++i) {
        waves += static_cast<int>(wavyWords(*editor, i).size());
    }
    lines << QStringLiteral("whole chapter checked: %1 ms (%2 words, %3 paragraphs, %4 waves); "
                            "longest wait of the event loop %5 ms")
                 .arg(whole)
                 .arg(generator.lastWordCount())
                 .arg(paragraphs)
                 .arg(waves)
                 .arg(longestGap);

    // Typing: a key at a time, the spelling checked after it
    editor->setCursorPosition({.paragraph = paragraphs / 2, .offset = 0});
    editor->ensureCursorVisible();
    REQUIRE(checked(*editor));
    qint64 longestKey = 0;
    for (const QChar c : QStringLiteral("Some new words typd in the middle of the chapter. ")) {
        clock.restart();
        type(*editor, QString(c));
        longestKey = std::max(longestKey, clock.nsecsElapsed() / 1000);
        QCoreApplication::processEvents();
    }
    REQUIRE(checked(*editor));
    lines << QStringLiteral("longest key press while typing: %1 us").arg(longestKey);

    WARN(lines.join(QLatin1Char('\n')).toStdString());
}

}  // namespace kalahari::editor
