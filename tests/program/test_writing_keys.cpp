// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_writing_keys.cpp
/// @brief The writer writes with the keyboard alone: each key of the text, of its formatting
///        and of the commands of writing does what the plan of the program says
///
/// The sources of the tasks: "plan" – an item done in the detailed plan of the phases with
/// its change; "full editor plan" – the plan of the full editor accepted on 12.10; "spec" – a
/// section of the functional specification of the editor
/// (project_docs/19_text_editor_functional_spec_pl.md); "design" – Keyboard Shortcuts of the
/// design of the window (project_docs/08_gui_design.md); "decision" – a decision of the writer.
/// Each task starts in a book window of its own, at the end of the plain chapter of the sample
/// book (BookWindow::goOnWriting()).

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/system_keys.h"
#include "kalahari_tests/program/writer_task.h"

#include <kalahari/editor/annotation.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/editor_types.h>
#include <kalahari/editor/find_replace_bar.h>
#include <kalahari/editor/quick_insert.h>
#include <kalahari/editor/quick_insert_controller.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/gui/command_registry.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/quick_insert_items.h>
#include <kalahari_tests/program/window_watch.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>  // IWYU pragma: keep (json made by value)
#include <nlohmann/json_fwd.hpp>

#include <QAbstractItemView>
#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QKeySequence>
#include <QLabel>
#include <QLatin1StringView>
#include <QLineEdit>
#include <QList>
#include <QMenu>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QStringView>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace {

using kalahari::editor::AnnotationKind;
using kalahari::editor::AnnotationPlace;
using kalahari::editor::BookEditor;
using kalahari::editor::CursorPosition;
using kalahari::editor::FindReplaceBar;
using kalahari::editor::NoteKind;
using kalahari::test::BOOK_WINDOW;
using kalahari::test::BookWindow;
using kalahari::test::keysPlace;
using kalahari::test::keysWidget;
using kalahari::test::paragraphsOf;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::showed;
using kalahari::test::ShownWindow;
using kalahari::test::TaskCheck;
using kalahari::test::BySystem;
using kalahari::test::onThisSystem;
using kalahari::test::TEXT_WINDOW;
using kalahari::test::titlesOf;
using kalahari::test::WriterTask;

/// The paragraphs of the plain chapter (SampleBook::plainChapterTitle())
constexpr std::array<QLatin1StringView, 3> PLAIN = kalahari::test::SampleBook::PLAIN_PARAGRAPHS;

/// The words of the plain chapter
constexpr int PLAIN_WORDS = 19;

/// The end of the plain chapter: its last paragraph, after its last character
constexpr CursorPosition PLAIN_END{.paragraph = 2, .offset = 13};

/// The end of the first paragraph of the plain chapter, after its last character
constexpr CursorPosition FIRST_END{.paragraph = 0, .offset = static_cast<int>(PLAIN[0].size())};

/// The keys of Insert > Footnote: Alt+Shift+F; on macOS Option+Shift+Cmd+F
constexpr QLatin1StringView FOOTNOTE_KEYS =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Alt+Shift+F}"),
                                             .macOS = QLatin1StringView("{Ctrl+Alt+Shift+F}")});

/// The keys of Insert > Endnote: Alt+Shift+E; on macOS Option+Shift+Cmd+E
constexpr QLatin1StringView ENDNOTE_KEYS =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Alt+Shift+E}"),
                                             .macOS = QLatin1StringView("{Ctrl+Alt+Shift+E}")});

/// The keys that go to the start of the text: Ctrl+Home; on macOS Cmd+Up
constexpr QLatin1StringView TEXT_START =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Ctrl+Home}"),
                                             .macOS = QLatin1StringView("{Ctrl+Up}")});

/// The keys that go to the end of the text: Ctrl+End; on macOS Cmd+Down
constexpr QLatin1StringView TEXT_END =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Ctrl+End}"),
                                             .macOS = QLatin1StringView("{Ctrl+Down}")});

/// The keys that go to the start of the line: Home; on macOS Cmd+Left
constexpr QLatin1StringView LINE_START =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Home}"),
                                             .macOS = QLatin1StringView("{Ctrl+Left}")});

/// The keys that go to the start of the paragraph: Ctrl+Up; on macOS Option+Up
constexpr QLatin1StringView PARAGRAPH_START =
    onThisSystem(BySystem<QLatin1StringView>{.windowsAndLinux = QLatin1StringView("{Ctrl+Up}"),
                                             .macOS = QLatin1StringView("{Alt+Up}")});

/// The find bar, as a finding names it
constexpr QLatin1StringView FIND_BAR("kalahari::editor::FindReplaceBar");

/// The keys that select the last word of the plain chapter, "spoke.", from its end
constexpr QLatin1StringView SELECT_SPOKE(
    "{Shift+Left}{Shift+Left}{Shift+Left}{Shift+Left}{Shift+Left}{Shift+Left}");

/// What a task finds in the text after its keys: the book window, its text and the windows
/// that the keys showed
using Result = std::function<void(const BookWindow&, BookEditor&, const QList<ShownWindow>&)>;

/// The plain chapter with @p last in place of its last paragraph, and the paragraphs @p more
/// after it, as paragraphsOf() gives them
QString plainWith(const QString& last, const QStringList& more = {}) {
    QStringList paragraphs{QString(PLAIN[0]), QString(PLAIN[1]), last};
    paragraphs << more;
    return paragraphs.join(QStringLiteral(" | "));
}

/// The plain chapter as paragraphsOf() gives it
QString plain() {
    return plainWith(QString(PLAIN[2]));
}

/// "paragraph 2, character 13"
QString placeOf(const CursorPosition& at) {
    return QStringLiteral("paragraph %1, character %2").arg(at.paragraph).arg(at.offset);
}

/// The last @p count characters of the last paragraph of @p text selected
void selectEnd(BookEditor& text, int count) {
    const auto last = static_cast<int>(text.paragraphCount()) - 1;
    const auto end = static_cast<int>(text.paragraphPlainText(text.paragraphCount() - 1).size());
    text.setSelection({.start = {.paragraph = last, .offset = end - count},
                       .end = {.paragraph = last, .offset = end}});
}

/// Whether the switch @p id of the View menu is on in @p book: its item checked
bool switchedOn(const BookWindow& book, const std::string& id) {
    const QAction* item = book.window().commands().getAction(id);
    REQUIRE(item != nullptr);
    return item->isChecked();
}

/// The texts of the status bar of @p book, one after another
QString statusOf(const BookWindow& book) {
    QStringList texts;
    for (const QLabel* label : book.window().statusBar()->findChildren<QLabel*>()) {
        if (label->isVisible() && !label->text().isEmpty()) {
            texts << label->text();
        }
    }
    return texts.join(QStringLiteral(" | "));
}

/// @p keys written at the end of the plain chapter of a book window of its own, as one step
/// of the tour of @p check; then @p result looks at what came of them
void writeAtEnd(TaskCheck& check, const QString& keys, const Result& result) {
    const BookWindow book;
    BookEditor& text = book.goOnWriting();
    const QList<ShownWindow> shown = check.write(keys);
    result(book, text, shown);
}

/// What a task finds after its keys, with the checks of the task
using TaskResult = std::function<void(TaskCheck& check, const BookWindow& book, BookEditor& text,
                                      const QList<ShownWindow>& shown)>;

/// The task @p name, of @p source: @p keys written at the end of the plain chapter, then
/// @p result looks at what came of them
WriterTask afterKeys(const QString& name, const QString& source, const QString& keys,
                     const TaskResult& result, const QString& notOnMacOS = {}) {
    return {.name = name,
            .source = source,
            .run =
                [keys, result](TaskCheck& check) {
                    writeAtEnd(check, keys,
                               [&check, &result](const BookWindow& book, BookEditor& text,
                                                 const QList<ShownWindow>& shown) {
                                   result(check, book, text, shown);
                               });
                },
            .notOnMacOS = notOnMacOS};
}

/// The task @p name, of @p source: after @p keys the paragraphs of the plain chapter are
/// @p expected (paragraphsOf())
WriterTask textAfter(const QString& name, const QString& source, const QString& keys,
                     const QString& expected, const QString& notOnMacOS = {}) {
    return afterKeys(name, source, keys,
                     [expected](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                                const QList<ShownWindow>& /*shown*/) {
                         check.compare(TEXT_WINDOW, QStringLiteral("the paragraphs"), expected,
                                       paragraphsOf(text));
                     },
                     notOnMacOS);
}

/// The task @p name, of @p source: after @p keys the cursor is at @p expected
WriterTask cursorAfter(const QString& name, const QString& source, const QString& keys,
                       const CursorPosition& expected, const QString& notOnMacOS = {}) {
    return afterKeys(name, source, keys,
                     [expected](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                                const QList<ShownWindow>& /*shown*/) {
                         check.compare(TEXT_WINDOW, QStringLiteral("the cursor"),
                                       placeOf(expected), placeOf(text.cursorPosition()));
                     },
                     notOnMacOS);
}

/// The task @p name, of @p source: after @p keys the selection is @p expected
WriterTask selectedAfter(const QString& name, const QString& source, const QString& keys,
                         const QString& expected, const QString& notOnMacOS = {}) {
    return afterKeys(name, source, keys,
                     [expected](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                                const QList<ShownWindow>& /*shown*/) {
                         check.compare(TEXT_WINDOW, QStringLiteral("the selection"), expected,
                                       text.selectedText());
                     },
                     notOnMacOS);
}

/// A state of the characters of the selection the editor tells: BookEditor::isBold,
/// BookEditor::isItalic...
using CharacterState = bool (BookEditor::*)() const;

/// The task @p name, of @p source: after @p keys the last @p count characters of the text
/// have @p state, and the first word of the chapter, "Morning", has it not
WriterTask formatAfter(const QString& name, const QString& source, const QString& keys,
                       int count, CharacterState state) {
    return afterKeys(name, source, keys,
                     [count, state](TaskCheck& check, const BookWindow& /*book*/,
                                    BookEditor& text, const QList<ShownWindow>& /*shown*/) {
                         selectEnd(text, count);
                         check.expect((text.*state)(), TEXT_WINDOW,
                                      QStringLiteral("the characters"),
                                      text.selectedText() + QStringLiteral(" without it"));
                         text.setSelection({.start = {.paragraph = 0, .offset = 0},
                                            .end = {.paragraph = 0, .offset = 7}});
                         check.expect(!(text.*state)(), TEXT_WINDOW,
                                      QStringLiteral("the text before"),
                                      text.selectedText() + QStringLiteral(" with it too"));
                     });
}

/// The task @p name, of @p source: after @p keys the paragraph of the cursor is aligned
/// @p alignment
WriterTask alignedAfter(const QString& name, const QString& source, const QString& keys,
                        Qt::Alignment alignment) {
    return afterKeys(name, source, keys,
                     [alignment](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                                 const QList<ShownWindow>& /*shown*/) {
                         const Qt::Alignment now =
                             text.currentAlignment() & Qt::AlignHorizontal_Mask;
                         check.expect(now == alignment, TEXT_WINDOW,
                                      QStringLiteral("the alignment"),
                                      QStringLiteral("0x%1").arg(now.toInt(), 0, 16));
                     });
}

/// The task @p name, of @p source: after @p keys the KML of the chapter has @p element
WriterTask kmlAfter(const QString& name, const QString& source, const QString& keys,
                    const QString& element) {
    return afterKeys(name, source, keys,
                     [element](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                               const QList<ShownWindow>& /*shown*/) {
                         check.expect(text.toKml().contains(element), TEXT_WINDOW,
                                      QStringLiteral("the KML"), text.toKml());
                     });
}

/// The task @p name, of @p source: @p keys show a window whose title has @p title
WriterTask windowAfter(const QString& name, const QString& source, const QString& keys,
                       const QString& title) {
    return afterKeys(name, source, keys,
                     [title](TaskCheck& check, const BookWindow& /*book*/, BookEditor& /*text*/,
                             const QList<ShownWindow>& shown) {
                         check.expect(showed(shown, title), BOOK_WINDOW,
                                      QStringLiteral("the window ") + title, titlesOf(shown));
                     });
}

/// Shift+Enter: a new line in the same paragraph, the paragraphs as many as before
void newLine(TaskCheck& check) {
    writeAtEnd(check, QStringLiteral(" It rained.{Shift+Return}Then the wind."),
               [&check](const BookWindow& /*book*/, BookEditor& text,
                        const QList<ShownWindow>& /*shown*/) {
                   check.compare(TEXT_WINDOW, QStringLiteral("the number of paragraphs"),
                                 QString::number(PLAIN.size()),
                                 QString::number(text.paragraphCount()));
                   check.expect(text.toKml().contains(QStringLiteral("<br/>")), TEXT_WINDOW,
                                QStringLiteral("the line break"), text.toKml());
               });
}

/// A letter typed and deleted: the text not changed, and its tab without the star a moment
/// later, as the writer sees it
void typedAndDeleted(TaskCheck& check) {
    writeAtEnd(check, QStringLiteral("x{Backspace}"),
               [&check](const BookWindow& book, BookEditor& text,
                        const QList<ShownWindow>& /*shown*/) {
                   check.expect(!text.isModified(), TEXT_WINDOW, QStringLiteral("the text"),
                                QStringLiteral("changed"));
                   const bool noStar = kalahari::test::waitUntil([&book] {
                       return !book.frontTabTitle().contains(QLatin1Char('*'));
                   });
                   check.expect(noStar, BOOK_WINDOW, QStringLiteral("the tab of the text"),
                                book.frontTabTitle());
               });
}

/// Ctrl+S after typing: the star on the tab of the text after typing, gone after saving
void saving(TaskCheck& check) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    check.write(QStringLiteral(" Then the wind."));
    const QString typed = book.frontTabTitle();
    check.expect(typed.contains(QLatin1Char('*')), BOOK_WINDOW,
                 QStringLiteral("the tab of the text typed in"), typed);
    check.write(QStringLiteral("{Ctrl+S}"));
    const QString saved = book.frontTabTitle();
    check.expect(!saved.contains(QLatin1Char('*')) && !text.isModified(), BOOK_WINDOW,
                 QStringLiteral("the tab of the text saved"), saved);
}

/// Ctrl+Shift+V of a bold word at the start of the text: the word there, not bold
void pasteTextOnly(TaskCheck& check) {
    const QString keys = QString(SELECT_SPOKE) + QStringLiteral("{Ctrl+B}{Ctrl+C}") + TEXT_START +
                         QStringLiteral("{Ctrl+Shift+V}");
    writeAtEnd(check, keys,
               [&check](const BookWindow& /*book*/, BookEditor& text,
                        const QList<ShownWindow>& /*shown*/) {
                   check.compare(TEXT_WINDOW, QStringLiteral("the first paragraph"),
                                 QStringLiteral("spoke.") + QString(PLAIN[0]),
                                 text.paragraphPlainText(0));
                   text.setSelection({.start = {.paragraph = 0, .offset = 0},
                                      .end = {.paragraph = 0, .offset = 6}});
                   check.expect(!text.isBold(), TEXT_WINDOW, QStringLiteral("the word pasted"),
                                QStringLiteral("bold"));
               });
}

/// Alt+1 (macOS: Option+Cmd+1): the paragraph Heading 1; Alt+0 (Option+Cmd+0): Normal again
void headings(TaskCheck& check) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    check.write(onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Alt+1}"),
                                               .macOS = QStringLiteral("{Ctrl+Alt+1}")}));
    check.compare(TEXT_WINDOW, QStringLiteral("the style after the key of Heading 1"),
                  QStringLiteral("heading_1"), text.currentParagraphStyle());
    check.write(onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Alt+0}"),
                                               .macOS = QStringLiteral("{Ctrl+Alt+0}")}));
    check.compare(TEXT_WINDOW, QStringLiteral("the style after the key of Normal"),
                  QStringLiteral("normal"), text.currentParagraphStyle());
}

/// The find bar of @p book; null without one
const FindReplaceBar* findBarOf(const BookWindow& book) {
    return book.window().findChild<const FindReplaceBar*>();
}

/// Ctrl+F: the keys in the field of the find bar
void findBar(TaskCheck& check) {
    writeAtEnd(check, QStringLiteral("{Ctrl+F}"),
               [&check](const BookWindow& book, BookEditor& /*text*/,
                        const QList<ShownWindow>& /*shown*/) {
                   const FindReplaceBar* bar = findBarOf(book);
                   const QWidget* keys = keysWidget();
                   const bool inField = bar != nullptr && keys != nullptr &&
                                        bar->isAncestorOf(keys) &&
                                        qobject_cast<const QLineEdit*>(keys) != nullptr;
                   check.expect(inField, FIND_BAR, QStringLiteral("the keys"), keysPlace());
               });
}

/// Ctrl+H (macOS: Option+Cmd+F): the find bar with the field of the replacement
void replaceBar(TaskCheck& check) {
    writeAtEnd(check,
               onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Ctrl+H}"),
                                              .macOS = QStringLiteral("{Ctrl+Alt+F}")}),
               [&check](const BookWindow& book, BookEditor& /*text*/,
                        const QList<ShownWindow>& /*shown*/) {
                   const FindReplaceBar* bar = findBarOf(book);
                   check.expect(bar != nullptr && bar->isVisible() && bar->isReplaceMode(),
                                FIND_BAR, QStringLiteral("the field of the replacement"),
                                QStringLiteral("not shown"));
               });
}

/// Whether @p after is further in the text than @p before
bool further(const CursorPosition& after, const CursorPosition& before) {
    return after.paragraph > before.paragraph ||
           (after.paragraph == before.paragraph && after.offset > before.offset);
}

/// F3 right after Esc closed the find bar: the next match selected, the keys in the text
void findAgain(TaskCheck& check) {
    const BookWindow book;
    BookEditor& text = book.goOnWriting();
    check.write(QStringLiteral("{Ctrl+Home}{Ctrl+F}the{Return}{Esc}"));
    const CursorPosition before = text.selection().start;
    check.write(QStringLiteral("{F3}"));
    const CursorPosition after = text.selection().start;
    const bool next = further(after, before) &&
                      text.selectedText().compare(QStringLiteral("the"), Qt::CaseInsensitive) == 0;
    check.expect(next, TEXT_WINDOW, QStringLiteral("the match after F3"),
                 QStringLiteral("%1 after %2: %3")
                     .arg(placeOf(after), placeOf(before), text.selectedText()));
    check.expect(keysWidget() == &text, TEXT_WINDOW, QStringLiteral("the keys after F3"),
                 keysPlace());
}

/// An annotation of the selection: Ctrl+Shift+M, in its small menu at the cursor N (Note, the
/// same letter in English and in Polish), its text, then @p end; @p kept: whether the
/// annotation stays
void annotation(TaskCheck& check, const QString& end, bool kept) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    const std::size_t before = text.annotations().size();
    const QList<ShownWindow> shown =
        check.write(QString(SELECT_SPOKE) + QStringLiteral("{Ctrl+Shift+M}"),
                    ProgramTour::typing(QStringLiteral("n")));
    check.write(QStringLiteral("A thought.") + end);
    const std::vector<AnnotationPlace> after = text.annotations();
    check.expect(
        after.size() == before + (kept ? 1 : 0), TEXT_WINDOW, QStringLiteral("the annotations"),
        QStringLiteral("%1 after %2; %3").arg(after.size()).arg(before).arg(titlesOf(shown)));
    if (kept) {
        const bool written = std::ranges::any_of(after, [](const AnnotationPlace& each) {
            return each.annotation.kind == AnnotationKind::Note &&
                   each.annotation.text == QStringLiteral("A thought.");
        });
        check.expect(written, TEXT_WINDOW, QStringLiteral("the note written"), text.toKml());
    }
}

/// A note of @p kind by @p key, its text, then @p end; @p kept: whether the note stays
void note(TaskCheck& check, NoteKind kind, const QString& key, const QString& end, bool kept) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    const auto before = text.noteList().size();
    check.write(key + QStringLiteral("Salt is old.") + end);
    const auto notes = text.noteList();
    check.compare(TEXT_WINDOW, QStringLiteral("the notes"),
                  QString::number(before + (kept ? 1 : 0)), QString::number(notes.size()));
    if (kept && notes.size() > before) {
        const auto added = std::ranges::find_if(notes, [](const auto& each) {
            return each.content.contains(QStringLiteral("Salt is old."));
        });
        check.expect(added != notes.end() && added->kind == kind, TEXT_WINDOW,
                     QStringLiteral("the note written"),
                     added == notes.end() ? QStringLiteral("without its text")
                                          : QStringLiteral("of another kind"));
    }
}

/// The rows of the first list of @p window, or -1 without a list
int rowsOf(const QWidget& window) {
    const auto* list = window.findChild<QAbstractItemView*>();
    return list == nullptr || list->model() == nullptr ? -1 : list->model()->rowCount();
}

/// Save Version, then Version History (SAVE_VERSION_KEYS, VERSION_HISTORY_KEYS): the history
/// has one version more than before
void versions(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    const auto history = [&check] {
        int rows = -1;
        check.write(QString(kalahari::test::VERSION_HISTORY_KEYS),
                    [&rows](QWidget& window) { rows = rowsOf(window); });
        return rows;
    };
    const int before = history();
    const QList<ShownWindow> saved = check.write(QString(kalahari::test::SAVE_VERSION_KEYS));
    const int after = history();
    check.expect(!saved.isEmpty(), BOOK_WINDOW, QStringLiteral("the window of a new version"),
                 titlesOf(saved));
    check.expect(before >= 0 && after == before + 1, BOOK_WINDOW,
                 QStringLiteral("the versions in the history"),
                 QStringLiteral("%1, then %2").arg(before).arg(after));
}

/// Whether the list of quick insert shows in @p text
bool quickListShows(const BookEditor& text) {
    const auto* list = text.findChild<kalahari::editor::QuickInsertList*>();
    return list != nullptr && list->isVisible();
}

/// Ctrl+Shift+W: the list of quick insert at the cursor; Esc closes it, the text as it was
void quickInsert(TaskCheck& check) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    check.write(QStringLiteral("{Ctrl+Shift+W}"));
    check.expect(quickListShows(text), TEXT_WINDOW, QStringLiteral("the list of quick insert"),
                 QStringLiteral("not shown"));
    check.write(QStringLiteral("{Esc}"));
    check.expect(!quickListShows(text), TEXT_WINDOW,
                 QStringLiteral("the list of quick insert after Esc"), QStringLiteral("shown"));
    check.compare(TEXT_WINDOW, QStringLiteral("the paragraphs"), plain(), paragraphsOf(text));
}

/// The task @p name, of @p source: after @p keys the list of quick insert is not shown, and
/// the paragraphs of the plain chapter are @p expected
WriterTask listClosedAfter(const QString& name, const QString& source, const QString& keys,
                           const QString& expected) {
    return afterKeys(name, source, keys,
                     [expected](TaskCheck& check, const BookWindow& /*book*/, BookEditor& text,
                                const QList<ShownWindow>& /*shown*/) {
                         check.expect(!quickListShows(text), TEXT_WINDOW,
                                      QStringLiteral("the list of quick insert"),
                                      QStringLiteral("shown"));
                         check.compare(TEXT_WINDOW, QStringLiteral("the paragraphs"), expected,
                                       paragraphsOf(text));
                     });
}

/// The fragment of quick insert that the writer keeps in place of those the program has
/// (Settings > Editor > Quick Insert): a name with the marks of Polish letters, and its text
constexpr QStringView FRAGMENT_NAME(u"Żoliborz");
constexpr QStringView FRAGMENT_TEXT(u"ul. Mickiewicza 27, Żoliborz");

/// Task @p task with the fragment FRAGMENT_NAME of quick insert, the only one the writer keeps
WriterTask withFragment(WriterTask task) {
    task.run = [run = std::move(task.run)](TaskCheck& check) {
        using kalahari::gui::fragmentItem;
        const kalahari::test::ChangedSetting<nlohmann::json> fragments(
            kalahari::gui::quick_insert_keys::ITEMS,
            kalahari::gui::quickInsertFragmentsValue(
                {fragmentItem(kalahari::editor::QuickInsertSource::Fragment,
                              FRAGMENT_NAME.toString(), FRAGMENT_TEXT.toString())}));
        run(check);
    };
    return task;
}

/// The menu of the text that @p key opens, looked at by @p look
void textMenu(TaskCheck& check, const QString& key,
              const std::function<void(const QMenu&)>& look) {
    const BookWindow book;
    book.goOnWriting();
    bool shown = false;
    check.write(key, [&shown, &look](QWidget& window) {
        if (const auto* menu = qobject_cast<QMenu*>(&window)) {
            shown = true;
            look(*menu);
        }
    });
    check.expect(shown, TEXT_WINDOW, QStringLiteral("the menu of the text"),
                 QStringLiteral("not shown"));
}

/// The item of @p menu with the text @p text, without "&" and the key after a tab
const QAction* itemOf(const QMenu& menu, const QString& text) {
    const QList<QAction*> items = menu.actions();
    const auto item = std::ranges::find_if(items, [&text](const QAction* each) {
        return each->text().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0) == text;
    });
    return item == items.end() ? nullptr : *item;
}

/// The items of the menu of the text with the keys of the Edit menu
constexpr std::array<std::pair<const char*, const char*>, 4> EDIT_ITEMS = {
    {{"Cut", "Ctrl+X"}, {"Copy", "Ctrl+C"}, {"Paste", "Ctrl+V"}, {"Select All", "Ctrl+A"}}};

/// The Menu key on a selection, as the writer cuts or copies: Cut, Copy, Paste and Select All
/// with the keys of the Edit menu
void menuOfText(TaskCheck& check) {
    const QString keys = QString(SELECT_SPOKE) + QStringLiteral("{Menu}");
    textMenu(check, keys, [&check](const QMenu& menu) {
        for (const auto& [text, key] : EDIT_ITEMS) {
            const QAction* item = itemOf(menu, QString::fromLatin1(text));
            check.compare(TEXT_WINDOW, QStringLiteral("the key of ") + QString::fromLatin1(text),
                          QString::fromLatin1(key),
                          item == nullptr
                              ? QStringLiteral("no item")
                              : item->shortcut().toString(QKeySequence::PortableText));
        }
    });
}

/// The Menu key with nothing to paste: Paste grey
void nothingToPaste(TaskCheck& check) {
    QGuiApplication::clipboard()->clear();
    textMenu(check, QStringLiteral("{Menu}"), [&check](const QMenu& menu) {
        const QAction* paste = itemOf(menu, QStringLiteral("Paste"));
        check.expect(paste != nullptr && !paste->isEnabled(), TEXT_WINDOW,
                     QStringLiteral("Paste with nothing to paste"),
                     paste == nullptr ? QStringLiteral("no item") : QStringLiteral("works"));
    });
}

/// Shift+F10 on a selection: the menu of the text, with Copy
void shiftF10(TaskCheck& check) {
    const QString keys = QString(SELECT_SPOKE) + QStringLiteral("{Shift+F10}");
    textMenu(check, keys, [&check](const QMenu& menu) {
        QStringList items;
        for (const QAction* item : menu.actions()) {
            items << item->text();
        }
        check.expect(itemOf(menu, QStringLiteral("Copy")) != nullptr, TEXT_WINDOW,
                     QStringLiteral("Copy in the menu"), items.join(QStringLiteral(", ")));
    });
}

/// The words of a selection in the status bar: "Words: 1 of 19"
void selectionWords(TaskCheck& check) {
    writeAtEnd(check, QString(SELECT_SPOKE),
               [&check](const BookWindow& book, BookEditor& /*text*/,
                        const QList<ShownWindow>& /*shown*/) {
                   const QString words = QStringLiteral("Words: 1 of %1").arg(PLAIN_WORDS);
                   // The status bar counts a moment after the change, as the writer sees it
                   const bool counted = kalahari::test::waitUntil(
                       [&book, &words] { return statusOf(book).contains(words); });
                   check.expect(counted, BOOK_WINDOW, QStringLiteral("the words of the selection"),
                                statusOf(book));
               });
}

/// Ctrl+4 twice: Focus on, then off
void focusMode(TaskCheck& check) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    check.write(QStringLiteral("{Ctrl+4}"));
    const bool on = text.isFocusModeEnabled() && switchedOn(book, "view.focus");
    check.write(QStringLiteral("{Ctrl+4}"));
    const bool off = !text.isFocusModeEnabled() && !switchedOn(book, "view.focus");
    check.expect(on && off, BOOK_WINDOW, QStringLiteral("Focus"),
                 QStringLiteral("on: %1, then off: %2").arg(on).arg(off));
}

/// Shift+F11 (macOS: Control+Shift+Cmd+F), then Esc: the window full screen, then as before
void distractionFree(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    check.write(onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Shift+F11}"),
                                               .macOS = QStringLiteral("{Ctrl+Meta+Shift+F}")}));
    const bool full = book.window().isFullScreen();
    check.write(QStringLiteral("{Esc}"));
    const bool left =
        !book.window().isFullScreen() && !switchedOn(book, "view.mode.distraction-free");
    check.expect(full && left, BOOK_WINDOW, QStringLiteral("Distraction-Free"),
                 QStringLiteral("full screen: %1, then left: %2").arg(full).arg(left));
}

/// F11 (macOS: Control+Cmd+F): the window full screen
void fullScreen(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    check.write(onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{F11}"),
                                               .macOS = QStringLiteral("{Ctrl+Meta+F}")}));
    check.expect(book.window().isFullScreen(), BOOK_WINDOW, QStringLiteral("full screen"),
                 QStringLiteral("not"));
}

/// A chapter of the sample book other than the plain one
constexpr QLatin1StringView OTHER_CHAPTER("Chapter Two: The Well");

/// Enter on a chapter in the Navigator: the chapter in front, the keys in its text
void openFromNavigator(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    book.chooseInNavigator(QString(OTHER_CHAPTER));
    check.write(QStringLiteral("{Return}"));
    check.compare(BOOK_WINDOW, QStringLiteral("the tab in front"), QString(OTHER_CHAPTER),
                  book.frontTabTitle().remove(QLatin1Char('*')).trimmed());
    check.expect(keysWidget() == &book.text(), TEXT_WINDOW,
                 QStringLiteral("the keys after Enter"), keysPlace());
}

/// The cursor put in the plain chapter, another one opened from the Navigator, then the plain
/// one again: the cursor where it was
void cursorKept(TaskCheck& check) {
    const BookWindow book;
    const BookEditor& text = book.goOnWriting();
    check.write(QString(PARAGRAPH_START) + PARAGRAPH_START);
    const CursorPosition put = text.cursorPosition();
    book.chooseInNavigator(QString(OTHER_CHAPTER));
    check.write(QStringLiteral("{Return}"));
    book.chooseInNavigator(kalahari::test::SampleBook::plainChapterTitle());
    check.write(QStringLiteral("{Return}"));
    check.compare(TEXT_WINDOW, QStringLiteral("the cursor"), placeOf(put),
                  placeOf(book.text().cursorPosition()));
}

/// Ctrl+Tab (macOS: Control+Tab): the next tab of the texts in front
void nextTab(TaskCheck& check) {
    const BookWindow book;
    book.goOnWriting();
    const QWidget* before = book.frontTab();
    check.write(onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{Ctrl+Tab}"),
                                               .macOS = QStringLiteral("{Meta+Tab}")}));
    check.expect(book.frontTab() != before, BOOK_WINDOW, QStringLiteral("the tab in front"),
                 book.frontTabTitle());
}

/// The tasks of the keys that write and delete
QList<WriterTask> typingTasks() {
    const QString spoke(SELECT_SPOKE);
    return {
        textAfter(QStringLiteral("Letters typed go into the text at the cursor"),
                  QStringLiteral("spec 6.1"), QStringLiteral(" It rained."),
                  plainWith(QStringLiteral("Nobody spoke. It rained."))),
        textAfter(QStringLiteral("Enter starts a new paragraph"),
                  QStringLiteral("design: Keys Outside the Menus (Text)"),
                  QStringLiteral("{Return}It rained."),
                  plainWith(QString(PLAIN[2]), {QStringLiteral("It rained.")})),
        {.name = QStringLiteral("Shift+Enter starts a new line in the same paragraph"),
         .source = QStringLiteral("plan: PR #73; design: Keys Outside the Menus (Text)"),
         .run = newLine},
        kmlAfter(QStringLiteral("Ctrl+Enter inserts a page break"),
                 QStringLiteral("full editor plan: keys; design: Keys Outside the Menus (Text)"),
                 QStringLiteral("{Ctrl+Return}"), QStringLiteral("<page-break/>")),
        textAfter(QStringLiteral("Backspace deletes the character before the cursor"),
                  QStringLiteral("design: Keys Outside the Menus (Text)"),
                  QStringLiteral("{Backspace}"), plainWith(QStringLiteral("Nobody spoke"))),
        textAfter(QStringLiteral("Shift+Backspace deletes the character before the cursor too"),
                  QStringLiteral("design: Keys Outside the Menus (Text)"),
                  QStringLiteral("{Shift+Backspace}"), plainWith(QStringLiteral("Nobody spoke"))),
        textAfter(QStringLiteral("Delete (macOS: Fn+Delete) deletes the character after the "
                                 "cursor"),
                  QStringLiteral("design: Keys Outside the Menus (Text)"),
                  QString(LINE_START) + QStringLiteral("{Delete}"),
                  plainWith(QStringLiteral("obody spoke."))),
        textAfter(QStringLiteral("Ctrl+Backspace (macOS: Option+Backspace) deletes the word "
                                 "before the cursor"),
                  QStringLiteral("plan: PR #65; design: Keyboard Shortcuts (macOS)"),
                  onThisSystem(BySystem<QString>{
                      .windowsAndLinux = QStringLiteral(" Then{Ctrl+Backspace}"),
                      .macOS = QStringLiteral(" Then{Alt+Backspace}")}),
                  plainWith(QStringLiteral("Nobody spoke. "))),
        textAfter(QStringLiteral("Ctrl+Delete deletes the word after the cursor (macOS: "
                                 "Option+Fn+Delete, to the end of the word)"),
                  QStringLiteral("plan: PR #65; design: Keyboard Shortcuts (macOS)"),
                  QString(LINE_START) + onThisSystem(BySystem<QString>{
                                            .windowsAndLinux = QStringLiteral("{Ctrl+Delete}"),
                                            .macOS = QStringLiteral("{Alt+Delete}")}),
                  plainWith(onThisSystem(BySystem<QString>{
                      .windowsAndLinux = QStringLiteral("spoke."),
                      .macOS = QStringLiteral(" spoke.")}))),
        textAfter(QStringLiteral("A key that deletes takes the selection whole"),
                  QStringLiteral("design: Keys Outside the Menus (Text)"),
                  spoke + QStringLiteral("{Delete}"), plainWith(QStringLiteral("Nobody "))),
        textAfter(QStringLiteral("Ctrl+A selects the whole text, and the text typed takes its "
                                 "place"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Select All)"),
                  QStringLiteral("{Ctrl+A}Rain."), QStringLiteral("Rain.")),
        {.name = QStringLiteral("A letter typed and deleted is no change: its tab has no star"),
         .source = QStringLiteral("plan: PR #61"),
         .run = typedAndDeleted},
        {.name = QStringLiteral("Ctrl+S saves the text: the star goes from its tab"),
         .source = QStringLiteral("design: Keyboard Shortcuts (File > Save); plan: PR #61"),
         .run = saving},
    };
}

/// The tasks of the keys that move the cursor and select
QList<WriterTask> cursorTasks() {
    const QString text = QStringLiteral("design: Keys Outside the Menus (Text)");
    const QString macOS = QStringLiteral("design: Keyboard Shortcuts (macOS)");
    // Qt: QKeySequence::MoveToEndOfBlock, Option+Down on macOS, to the end of the paragraph
    const QString endOfBlock = QStringLiteral("; Qt: QKeySequence::MoveToEndOfBlock");
    // Apple: "Option-Right Arrow: Move the insertion point to the end of the next word"
    const QString endOfWord = QStringLiteral("; Apple: Mac keyboard shortcuts (Option-Right "
                                             "Arrow)");
    return {
        cursorAfter(QStringLiteral("Ctrl+Up (macOS: Option+Up) goes to the start of the "
                                   "paragraph"),
                    QStringLiteral("plan: PR #65; ") + text, QString(PARAGRAPH_START),
                    {.paragraph = 2, .offset = 0}),
        cursorAfter(QStringLiteral("Ctrl+Up (macOS: Option+Up) at the start of a paragraph goes "
                                   "to the one before"),
                    text, QString(PARAGRAPH_START) + PARAGRAPH_START,
                    {.paragraph = 1, .offset = 0}),
        cursorAfter(QStringLiteral("Ctrl+Down goes to the start of the next paragraph (macOS: "
                                   "Option+Down to the end of the paragraph)"),
                    QStringLiteral("plan: PR #65; ") + text + endOfBlock,
                    QString(TEXT_START) + onThisSystem(BySystem<QString>{
                                              .windowsAndLinux = QStringLiteral("{Ctrl+Down}"),
                                              .macOS = QStringLiteral("{Alt+Down}")}),
                    onThisSystem(BySystem<CursorPosition>{
                        .windowsAndLinux = {.paragraph = 1, .offset = 0}, .macOS = FIRST_END})),
        cursorAfter(QStringLiteral("Home (macOS: Cmd+Left) goes to the start of the line"),
                    QStringLiteral("plan: PR #65; ") + text, QString(LINE_START),
                    {.paragraph = 2, .offset = 0}),
        cursorAfter(QStringLiteral("End (macOS: Cmd+Right) goes to the end of the line"),
                    QStringLiteral("plan: PR #65; ") + text,
                    QString(LINE_START) +
                        onThisSystem(BySystem<QString>{.windowsAndLinux = QStringLiteral("{End}"),
                                                       .macOS = QStringLiteral("{Ctrl+Right}")}),
                    PLAIN_END),
        cursorAfter(QStringLiteral("Ctrl+Home (macOS: Cmd+Up) goes to the start of the text"),
                    text + QStringLiteral("; ") + macOS, QString(TEXT_START),
                    {.paragraph = 0, .offset = 0}),
        cursorAfter(QStringLiteral("Ctrl+End (macOS: Cmd+Down) goes to the end of the text"),
                    text + QStringLiteral("; ") + macOS, QString(TEXT_START) + TEXT_END,
                    PLAIN_END),
        cursorAfter(QStringLiteral("Ctrl+Right goes to the next word (macOS: Option+Right to the "
                                   "end of the word)"),
                    text + endOfWord,
                    QString(TEXT_START) + onThisSystem(BySystem<QString>{
                                              .windowsAndLinux = QStringLiteral("{Ctrl+Right}"),
                                              .macOS = QStringLiteral("{Alt+Right}")}),
                    onThisSystem(BySystem<CursorPosition>{
                        .windowsAndLinux = {.paragraph = 0, .offset = 8},
                        .macOS = {.paragraph = 0, .offset = 7}})),
        selectedAfter(QStringLiteral("Shift and an arrow select"), text, QString(SELECT_SPOKE),
                      QStringLiteral("spoke.")),
        selectedAfter(QStringLiteral("Shift+Home (macOS: Shift+Cmd+Left) selects to the start of "
                                     "the line"),
                      text,
                      onThisSystem(BySystem<QString>{
                          .windowsAndLinux = QStringLiteral("{Shift+Home}"),
                          .macOS = QStringLiteral("{Shift+Ctrl+Left}")}),
                      QString(PLAIN[2])),
    };
}

/// The tasks of undoing and of the clipboard
QList<WriterTask> undoAndClipboardTasks() {
    const QString spoke(SELECT_SPOKE);
    const QString text = QStringLiteral("design: Keys Outside the Menus (Text)");
    const QString twice = plainWith(QStringLiteral("Nobody spoke. spoke."));
    const QString moved = plainWith(QStringLiteral("spoke.Nobody "));
    const QString typedX = plainWith(QStringLiteral("Nobody spoke.x"));
    return {
        textAfter(QStringLiteral("Ctrl+Z undoes the typing"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Undo)"),
                  QStringLiteral("x{Ctrl+Z}"), plain()),
        textAfter(QStringLiteral("Ctrl+Y does again what Ctrl+Z undid"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Redo)"),
                  QStringLiteral("x{Ctrl+Z}{Ctrl+Y}"), typedX),
        textAfter(QStringLiteral("Ctrl+Shift+Z does again in the text what Ctrl+Z undid"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Redo)"),
                  QStringLiteral("x{Ctrl+Z}{Ctrl+Shift+Z}"), typedX),
        textAfter(QStringLiteral("Alt+Backspace undoes the typing"), text,
                  QStringLiteral("x{Alt+Backspace}"), plain(),
                  QStringLiteral("on macOS Option+Backspace deletes the word before the cursor "
                                 "(design: Keyboard Shortcuts, macOS); Cmd+Z undoes, its own "
                                 "task")),
        textAfter(QStringLiteral("Alt+Shift+Backspace does again what Alt+Backspace undid"), text,
                  QStringLiteral("x{Alt+Backspace}{Alt+Shift+Backspace}"), typedX,
                  QStringLiteral("the second keys of Windows; on macOS Cmd+Shift+Z does again "
                                 "what Cmd+Z undid (Qt: QKeySequence::Redo), its own task")),
        textAfter(QStringLiteral("Ctrl+C and Ctrl+V copy the selection"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Copy, Paste)"),
                  spoke + QStringLiteral("{Ctrl+C}") + TEXT_END + QStringLiteral(" {Ctrl+V}"),
                  twice),
        textAfter(QStringLiteral("Ctrl+X cuts the selection"),
                  QStringLiteral("design: Keyboard Shortcuts (Edit > Cut, Paste)"),
                  spoke + QStringLiteral("{Ctrl+X}") + LINE_START + QStringLiteral("{Ctrl+V}"),
                  moved),
        textAfter(QStringLiteral("Ctrl+Insert copies and Shift+Insert pastes"), text,
                  spoke + QStringLiteral("{Ctrl+Ins}{Ctrl+End} {Shift+Ins}"), twice,
                  QStringLiteral("the second keys of Windows; macOS has no Insert, Cmd+C and "
                                 "Cmd+V copy and paste there (Qt: QKeySequence::Copy, Paste), "
                                 "their own task")),
        textAfter(QStringLiteral("Shift+Delete cuts the selection"), text,
                  spoke + QStringLiteral("{Shift+Del}{Home}{Ctrl+V}"), moved,
                  QStringLiteral("the second key of Windows; on macOS Cmd+X cuts (Qt: "
                                 "QKeySequence::Cut), its own task")),
        {.name = QStringLiteral("Ctrl+Shift+V pastes the text without its formatting"),
         .source = QStringLiteral("design: Keyboard Shortcuts (Edit > Paste Text Only)"),
         .run = pasteTextOnly},
    };
}

/// The tasks of the formatting of characters and paragraphs
QList<WriterTask> formattingTasks() {
    const QString align = QStringLiteral("plan: PR #8; design: Keyboard Shortcuts (Format > %1)");
    return {
        formatAfter(QStringLiteral("Ctrl+B with nothing selected makes the text typed next bold"),
                    QStringLiteral("plan: PR #65"), QStringLiteral(" {Ctrl+B}Rain"), 4,
                    &BookEditor::isBold),
        formatAfter(
            QStringLiteral("Ctrl+I with nothing selected makes the text typed next italic"),
            QStringLiteral("plan: PR #65"), QStringLiteral(" {Ctrl+I}Rain"), 4,
            &BookEditor::isItalic),
        formatAfter(
            QStringLiteral("Ctrl+U with nothing selected makes the text typed next underlined"),
            QStringLiteral("plan: PR #65"), QStringLiteral(" {Ctrl+U}Rain"), 4,
            &BookEditor::isUnderline),
        formatAfter(QStringLiteral("Ctrl+B makes the selection bold"),
                    QStringLiteral("design: Keyboard Shortcuts (Format > Bold)"),
                    QString(SELECT_SPOKE) + QStringLiteral("{Ctrl+B}"), 6, &BookEditor::isBold),
        formatAfter(QStringLiteral("Ctrl+Shift+P makes the text typed next superscript"),
                    QStringLiteral("plan: PR #103; full editor plan: keys"),
                    QStringLiteral(" {Ctrl+Shift+P}2"), 1, &BookEditor::isSuperscript),
        alignedAfter(QStringLiteral("Ctrl+E centres the paragraph"),
                     align.arg(QStringLiteral("Align Center")), QStringLiteral("{Ctrl+E}"),
                     Qt::AlignHCenter),
        alignedAfter(QStringLiteral("Ctrl+R aligns the paragraph right"),
                     align.arg(QStringLiteral("Align Right")), QStringLiteral("{Ctrl+R}"),
                     Qt::AlignRight),
        alignedAfter(QStringLiteral("Ctrl+L aligns the paragraph left"),
                     align.arg(QStringLiteral("Align Left")), QStringLiteral("{Ctrl+E}{Ctrl+L}"),
                     Qt::AlignLeft),
        alignedAfter(QStringLiteral("Ctrl+J justifies the paragraph"),
                     align.arg(QStringLiteral("Justify")), QStringLiteral("{Ctrl+E}{Ctrl+J}"),
                     Qt::AlignJustify),
        {.name = QStringLiteral("Alt+1 (macOS: Option+Cmd+1) makes the paragraph Heading 1, "
                                "Alt+0 Normal again"),
         .source = QStringLiteral("plan: PR #93; full editor plan: keys; design: Paragraph "
                                  "Styles (macOS)"),
         .run = headings},
        kmlAfter(QStringLiteral("F12 numbers the paragraph"),
                 QStringLiteral("plan: PR #103; full editor plan: lists"), QStringLiteral("{F12}"),
                 QStringLiteral("<ol")),
        kmlAfter(QStringLiteral("Shift+F12 puts a bullet before the paragraph"),
                 QStringLiteral("plan: PR #103; full editor plan: lists"),
                 QStringLiteral("{Shift+F12}"), QStringLiteral("<ul")),
        windowAfter(QStringLiteral("Ctrl+D opens the Font window"),
                    QStringLiteral("plan: PR #103; full editor plan: keys"),
                    QStringLiteral("{Ctrl+D}"), QStringLiteral("Font")),
        windowAfter(QStringLiteral("Ctrl+K opens the window of a link"),
                    QStringLiteral("plan: PR #106"), QStringLiteral("{Ctrl+K}"),
                    QStringLiteral("Link")),
    };
}

/// The tasks of the characters that the keys and autocorrect type
QList<WriterTask> characterTasks() {
    const QString autocorrect = QStringLiteral("plan: PR #83; full editor plan: autocorrect");
    const QString further = QStringLiteral("plan: PR #97; full editor plan: autocorrect");
    const QString characters = QStringLiteral("plan: PR #97; full editor plan: keys");
    const QString nobody = QStringLiteral("Nobody spoke. ");
    return {
        textAfter(QStringLiteral("Alt+- types an en dash (macOS: Option+-, the keyboard layout "
                                 "types it)"),
                  characters + QStringLiteral("; design: Keyboard Shortcuts (macOS)"),
                  onThisSystem(BySystem<QString>{
                      .windowsAndLinux = QStringLiteral(" Rain{Alt+-}wind"),
                      .macOS = QStringLiteral(" Rain{Alt+-=\u2013}wind")}),
                  plainWith(nobody + QStringLiteral("Rain\u2013wind"))),
        textAfter(QStringLiteral("Ctrl+Shift+Space types a non-breaking space"), characters,
                  QStringLiteral(" Mr{Ctrl+Shift+Space}Haddad"),
                  plainWith(nobody + QStringLiteral("Mr\u00A0Haddad"))),
        textAfter(QStringLiteral("Straight quotes become the quotes of the language of the book"),
                  autocorrect, QStringLiteral(" \"Rain,\" she said."),
                  plainWith(nobody + QStringLiteral("\u201CRain,\u201D she said."))),
        textAfter(QStringLiteral("An apostrophe typed is the typographic one"), autocorrect,
                  QStringLiteral(" Don't."), plainWith(nobody + QStringLiteral("Don\u2019t."))),
        textAfter(QStringLiteral("Three dots become an ellipsis"), autocorrect,
                  QStringLiteral(" Then..."), plainWith(nobody + QStringLiteral("Then\u2026"))),
        textAfter(QStringLiteral("A hyphen and a space at the start of a paragraph become the "
                                 "dialogue dash"),
                  autocorrect, QStringLiteral("{Return}- Rain."),
                  plainWith(QString(PLAIN[2]), {QStringLiteral("\u2014 Rain.")})),
        textAfter(QStringLiteral("A hyphen between words becomes an en dash"), further,
                  QStringLiteral(" Rain - wind"),
                  plainWith(nobody + QStringLiteral("Rain \u2013 wind"))),
        textAfter(QStringLiteral("(c) becomes the copyright sign"), further,
                  QStringLiteral(" (c) 1998"), plainWith(nobody + QStringLiteral("\u00A9 1998"))),
        textAfter(QStringLiteral("Ctrl+Z right after a change of autocorrect brings back what "
                                 "was typed"),
                  autocorrect, QStringLiteral(" Then...{Ctrl+Z}"),
                  plainWith(nobody + QStringLiteral("Then..."))),
    };
}

/// The tasks of finding and of the windows and frames of writing
QList<WriterTask> writingToolTasks() {
    const QString quick = QStringLiteral("plan: PR #107; design: Keys Outside the Menus");
    const QString frames = QStringLiteral("design: Keys Outside the Menus (frames)");
    const QString leila = plainWith(QStringLiteral("Nobody spoke. ") + SampleBook::CHARACTER);
    return {
        {.name = QStringLiteral("Ctrl+F puts the keys in the field of the find bar"),
         .source = QStringLiteral("design: Keyboard Shortcuts (Edit > Find...)"),
         .run = findBar},
        {.name = QStringLiteral("Ctrl+H (macOS: Option+Cmd+F) opens the find bar with the field "
                                "of the replacement"),
         .source = QStringLiteral("design: Keyboard Shortcuts (Edit > Find & Replace...; "
                                  "macOS)"),
         .run = replaceBar},
        {.name = QStringLiteral("F3 right after Esc closed the find bar goes to the next match"),
         .source = QStringLiteral("plan: PR #65"),
         .run = findAgain},
        {.name = QStringLiteral("Ctrl+Shift+M opens the small menu of annotations, N the frame of "
                                "a note, Ctrl+Enter keeps its text"),
         .source = QStringLiteral("plan: PR #46 and PR #62; concept of annotations, point 7; ") +
                   frames,
         .run = [](TaskCheck& check) { annotation(check, QStringLiteral("{Ctrl+Return}"), true); }},
        {.name = QStringLiteral("Esc takes back a new annotation"),
         .source = QStringLiteral("plan: PR #62; concept of annotations, point 7; ") + frames,
         .run = [](TaskCheck& check) { annotation(check, QStringLiteral("{Esc}"), false); }},
        {.name = QStringLiteral("Alt+Shift+F (macOS: Option+Shift+Cmd+F) inserts a footnote, "
                                "Ctrl+Enter keeps its text"),
         .source = QStringLiteral("plan: PR #124; design: Keyboard Shortcuts (macOS); ") + frames,
         .run =
             [](TaskCheck& check) {
                 note(check, NoteKind::Footnote, QString(FOOTNOTE_KEYS),
                      QStringLiteral("{Ctrl+Return}"), true);
             }},
        {.name = QStringLiteral("Alt+Shift+E (macOS: Option+Shift+Cmd+E) inserts an endnote, "
                                "Ctrl+Enter keeps its text"),
         .source = QStringLiteral("plan: PR #124; design: Keyboard Shortcuts (macOS); ") + frames,
         .run =
             [](TaskCheck& check) {
                 note(check, NoteKind::Endnote, QString(ENDNOTE_KEYS),
                      QStringLiteral("{Ctrl+Return}"), true);
             }},
        {.name = QStringLiteral("Esc takes back a new footnote"),
         .source = frames,
         .run =
             [](TaskCheck& check) {
                 note(check, NoteKind::Footnote, QString(FOOTNOTE_KEYS),
                      QStringLiteral("{Esc}"), false);
             }},
        {.name = QStringLiteral("Alt+Shift+S (macOS: Option+Shift+Cmd+S) saves a version, "
                                "Alt+Shift+H shows it in the history"),
         .source = QStringLiteral("plan: PR #98; design: Keyboard Shortcuts (macOS)"),
         .run = versions},
        {.name = QStringLiteral("Ctrl+Shift+W opens the list of quick insert, Esc closes it"),
         .source = quick,
         .run = quickInsert},
        textAfter(QStringLiteral("@ and the start of a name list the names of the cards, Enter "
                                 "puts the name in"),
                  quick, QStringLiteral(" @Lei{Return}"), leila),
    };
}

/// The tasks of quick insert after @ and #, as its mock-up has them, and of the Polish letters
/// of AltGr
QList<WriterTask> quickInsertTasks() {
    const QString mockUp = QStringLiteral("mock-up: Quick Insert and Repetitions, point ");
    const QString nobody = QStringLiteral("Nobody spoke. ");
    const QString leila = plainWith(nobody + SampleBook::CHARACTER);
    const QString typed = plainWith(nobody + QStringLiteral("@Lei"));
    const QString altGr = QStringLiteral("decision: no keys of Ctrl+Alt and a letter, as AltGr "
                                         "and a letter give the Polish letters; the Polish "
                                         "(programmer) layout of Windows");
    return {
        textAfter(QStringLiteral("Tab puts the name in, as Enter does"), mockUp + u'4',
                  QStringLiteral(" @Lei{Tab}"), leila),
        textAfter(QStringLiteral("One Ctrl+Z right after a name put in brings back what was "
                                 "typed"),
                  mockUp + u'4', QStringLiteral(" @Lei{Return}{Ctrl+Z}"), typed),
        listClosedAfter(QStringLiteral("Esc closes the list and leaves the text as typed"),
                        mockUp + u'5', QStringLiteral(" @Lei{Esc}"), typed),
        listClosedAfter(QStringLiteral("A space closes the list and leaves the text as typed"),
                        mockUp + u'5', QStringLiteral(" @Lei went"),
                        plainWith(nobody + QStringLiteral("@Lei went"))),
        listClosedAfter(QStringLiteral("A punctuation mark closes the list and leaves the text "
                                       "as typed"),
                        mockUp + u'5', QStringLiteral(" @Lei,"),
                        plainWith(nobody + QStringLiteral("@Lei,"))),
        textAfter(QStringLiteral("The letters after @ find a name by the start of any of its "
                                 "words, in any case"),
                  mockUp + u'3', QStringLiteral(" @old{Return}"),
                  plainWith(nobody + SampleBook::PLACE)),
        listClosedAfter(QStringLiteral("@ in the middle of a word opens no list"), mockUp + u'1',
                        QStringLiteral(" jan@po"),
                        plainWith(nobody + QStringLiteral("jan@po"))),
        textAfter(QStringLiteral("@ right after a quotation mark opens the list"), mockUp + u'1',
                  QStringLiteral(" \"@Lei{Return}"),
                  plainWith(nobody + QStringLiteral("\u201C") + SampleBook::CHARACTER)),
        textAfter(QStringLiteral("# and the start of a name list the typographic characters, "
                                 "Enter puts the character in"),
                  mockUp + u'2', QStringLiteral(" Then #ell{Return}"),
                  plainWith(nobody + QStringLiteral("Then \u2026"))),
        withFragment(textAfter(QStringLiteral("The letters after # find a fragment of the "
                                              "writer without the marks of its letters"),
                               mockUp + u'3', QStringLiteral(" #zol{Return}"),
                               plainWith(nobody + FRAGMENT_TEXT.toString()))),
        textAfter(QStringLiteral("AltGr and a letter type the Polish letters, as Windows gives "
                                 "them (Ctrl+Alt and the letter; macOS: Option and the letter "
                                 "of the layout Polish Pro)"),
                  altGr,
                  onThisSystem(BySystem<QString>{
                      .windowsAndLinux = QStringLiteral(
                          " {Ctrl+Alt+A=ą}{Ctrl+Alt+C=ć}{Ctrl+Alt+E=ę}{Ctrl+Alt+L=ł}"
                          "{Ctrl+Alt+N=ń}{Ctrl+Alt+O=ó}{Ctrl+Alt+S=ś}{Ctrl+Alt+X=ź}"
                          "{Ctrl+Alt+Z=ż}"),
                      .macOS = QStringLiteral(" {Alt+A=ą}{Alt+C=ć}{Alt+E=ę}{Alt+L=ł}{Alt+N=ń}"
                                              "{Alt+O=ó}{Alt+S=ś}{Alt+X=ź}{Alt+Z=ż}")}),
                  plainWith(nobody + QStringLiteral("ąćęłńóśźż"))),
        textAfter(QStringLiteral("AltGr, Shift and a letter type the capital Polish letters "
                                 "(macOS: Option, Shift and the letter)"),
                  altGr,
                  onThisSystem(BySystem<QString>{
                      .windowsAndLinux = QStringLiteral(
                          " {Ctrl+Alt+Shift+A=Ą}{Ctrl+Alt+Shift+C=Ć}{Ctrl+Alt+Shift+E=Ę}"
                          "{Ctrl+Alt+Shift+L=Ł}{Ctrl+Alt+Shift+N=Ń}{Ctrl+Alt+Shift+O=Ó}"
                          "{Ctrl+Alt+Shift+S=Ś}{Ctrl+Alt+Shift+X=Ź}{Ctrl+Alt+Shift+Z=Ż}"),
                      .macOS = QStringLiteral(
                          " {Alt+Shift+A=Ą}{Alt+Shift+C=Ć}{Alt+Shift+E=Ę}{Alt+Shift+L=Ł}"
                          "{Alt+Shift+N=Ń}{Alt+Shift+O=Ó}{Alt+Shift+S=Ś}{Alt+Shift+X=Ź}"
                          "{Alt+Shift+Z=Ż}")}),
                  plainWith(nobody + QStringLiteral("ĄĆĘŁŃÓŚŹŻ"))),
    };
}

/// The tasks of the menu of the text, the status bar and the views
QList<WriterTask> windowTasks() {
    // The Menu key of Qt is the contextual menu key of Apple's keyboards too (Qt:
    // qapplekeymapper.mm, NSMenuFunctionKey)
    const QString menuKey = QStringLiteral("plan: PR #65; design: Keyboard Shortcuts (macOS)");
    return {
        {.name = QStringLiteral("The Menu key on a selection opens the menu of the text, with the "
                                "keys of the Edit menu"),
         .source = menuKey,
         .run = menuOfText},
        {.name = QStringLiteral("Paste is grey in the menu of the text with nothing to paste"),
         .source = menuKey,
         .run = nothingToPaste},
        {.name = QStringLiteral("Shift+F10 on a selection opens the menu of the text"),
         .source = QStringLiteral("design: Keys Outside the Menus (Text)"),
         .run = shiftF10,
         .notOnMacOS = QStringLiteral("the second key of Windows; Apple gives F10 no menu (Mac "
                                      "keyboard shortcuts), the menu of the text comes with its "
                                      "contextual menu key, the task of the Menu key")},
        {.name = QStringLiteral("The status bar counts the words of the selection"),
         .source = QStringLiteral("plan: PR #68"),
         .run = selectionWords},
        {.name = QStringLiteral("Ctrl+4 turns Focus on, and again off"),
         .source = QStringLiteral("plan: PR #21; decision: Focus is Ctrl+4"),
         .run = focusMode},
        {.name = QStringLiteral("Shift+F11 (macOS: Control+Shift+Cmd+F) turns Distraction-Free "
                                "on, full screen; Esc leaves it"),
         .source = QStringLiteral("plan: PR #28; decision: full screen, Esc leaves it; design: "
                                  "Keyboard Shortcuts (macOS)"),
         .run = distractionFree},
        {.name = QStringLiteral("F11 (macOS: Control+Cmd+F) makes the window full screen"),
         .source = QStringLiteral("design: Keyboard Shortcuts (View > Full Screen; macOS)"),
         .run = fullScreen},
        {.name = QStringLiteral("Enter on a chapter in the Navigator opens it, the keys in its "
                                "text"),
         .source = QStringLiteral("plan: PR #70; design: Keys Outside the Menus (Navigator)"),
         .run = openFromNavigator},
        {.name = QStringLiteral("Each chapter keeps the place of its cursor"),
         .source = QStringLiteral("plan: PR #70"),
         .run = cursorKept},
        {.name = QStringLiteral("Ctrl+Tab (macOS: Control+Tab) puts the next tab of the texts in "
                                "front"),
         .source = QStringLiteral("design: Keys Outside the Menus (Tabs of the texts); design: "
                                  "Keyboard Shortcuts (macOS)"),
         .run = nextTab},
    };
}

}  // namespace

TEST_CASE("The writer writes with the keyboard alone", "[program][writing][clipboard]") {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    ProgramTour tour(QStringLiteral("writing"));
    QList<WriterTask> tasks = typingTasks();
    tasks << cursorTasks() << undoAndClipboardTasks() << formattingTasks() << characterTasks()
          << writingToolTasks() << quickInsertTasks() << windowTasks();
    kalahari::test::doTasks(tour, tasks);
    tour.report();
}
