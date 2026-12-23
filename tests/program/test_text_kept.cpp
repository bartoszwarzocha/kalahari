// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_text_kept.cpp
/// @brief The writer's text is never lost: each command that changes it is undone by Undo
///        and done again by Redo, the book keeps it as the writer saved it, and its words go
///        to each format of the export and come back with the import

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/look.h"
#include "kalahari_tests/program/program.h"
#include "kalahari_tests/program/qt_messages.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/sealed_system.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/test_support/export_samples.h"

#include <kalahari/core/chapter_document.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/editor/book_editor.h>
#include <kalahari/editor/text_footnotes.h>
#include <kalahari/gui/command.h>
#include <kalahari/gui/dialogs/archive_dialogs.h>
#include <kalahari/gui/dialogs/export_book_dialog.h>
#include <kalahari/gui/dialogs/import_book_dialog.h>
#include <kalahari/gui/dialogs/kalahari_dialog.h>
#include <kalahari/gui/dialogs/message_dialog.h>
#include <kalahari/gui/document_coordinator.h>
#include <kalahari/gui/main_window.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QByteArray>
#include <QChar>
#include <QFileInfo>
#include <QLatin1StringView>
#include <QList>
#include <QMap>
#include <QPushButton>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QWidget>
#include <QXmlStreamReader>

#ifdef KALAHARI_HAS_PDF
#include <kalahari/gui/pdf_document.h>
#endif

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace {

using kalahari::gui::dialogs::ExportArchiveDialog;
using kalahari::gui::dialogs::ExportBookDialog;
using kalahari::gui::dialogs::ImportArchiveDialog;
using kalahari::gui::dialogs::ImportBookDialog;
using kalahari::gui::dialogs::KalahariDialog;
using kalahari::gui::dialogs::MessageDialog;
using kalahari::test::BookWindow;
using kalahari::test::Finding;
using kalahari::test::Place;
using kalahari::test::ShownWindow;

/// The menus of the commands that work on the text, as the menu paths of the commands
/// begin
constexpr std::array<QLatin1StringView, 5> TEXT_MENUS = {
    QLatin1StringView("EDIT/"), QLatin1StringView("INSERT/"), QLatin1StringView("FORMAT/"),
    QLatin1StringView("TABLE/"), QLatin1StringView("IMAGE/")};

/// The commands Undo and Redo
constexpr const char* UNDO = "edit.undo";
constexpr const char* REDO = "edit.redo";

/// The commands of the book's file
constexpr const char* SAVE = "file.save";
constexpr const char* SAVE_ALL = "file.saveAll";
constexpr const char* CLOSE_BOOK = "file.close";

/// The places of the text where the writer types before saving: the cursor in the text,
/// nothing selected
constexpr std::array<Place, 6> TYPING_PLACES = {Place::Text,  Place::Heading, Place::Note,
                                                Place::Table, Place::List,    Place::Annotation};

/// What the writer types at each place
constexpr QLatin1StringView TYPED("salt ");

/// The characters of each text shown around the place where two texts part
constexpr qsizetype AROUND = 40;

/// The editor of the texts, as a finding names it
constexpr QLatin1StringView TEXT_WINDOW("kalahari::editor::BookEditor");

/// The book window, as a finding names it
constexpr QLatin1StringView BOOK_WINDOW("kalahari::gui::MainWindow");

/// The end of the class of a window in which the program asks a question
constexpr QLatin1StringView QUESTION_WINDOW("MessageDialog");

/// The commands of the project archive
constexpr const char* EXPORT_ARCHIVE = "file.export.archive";
constexpr const char* IMPORT_ARCHIVE = "file.import.archive";

/// The words of a finding named at most
constexpr qsizetype MOST_WORDS = 20;

/// Where text @p actual parts from text @p expected, with the text of each around it
QString partingOf(const QString& expected, const QString& actual) {
    const qsizetype at = std::ranges::mismatch(expected, actual).in1 - expected.cbegin();
    const qsizetype from = std::max<qsizetype>(0, at - AROUND);
    return QStringLiteral("at %1: %2 | against | %3")
        .arg(at)
        .arg(expected.mid(from, 2 * AROUND), actual.mid(from, 2 * AROUND));
}

/// The ids of the commands of the menus of the text, in the order of the registry, but Undo
/// and Redo
std::vector<std::string> textCommands() {
    const BookWindow window;
    std::vector<std::string> ids;
    for (const kalahari::gui::Command& command : window.window().commands().getAllCommands()) {
        const QString menu = QString::fromStdString(command.menuPath);
        const bool ofText = std::ranges::any_of(
            TEXT_MENUS, [&menu](QLatin1StringView text) { return menu.startsWith(text); });
        if (ofText && command.id != UNDO && command.id != REDO) {
            ids.push_back(command.id);
        }
    }
    return ids;
}

/// How the writer answers a question of the program (MessageDialog)
enum class Answer {
    Accept,       ///< With the button that does the job: Save, Change...
    Alternative,  ///< The other way: Don't Save
};

/// The program as the writer starts it, in the light theme and in English, its windows
/// watched: each window the program shows is done with the button that does its job, a
/// question answered as the tour says; another window (one that chooses a file) the watch
/// closes with Cancel. What the tour finds is checked against the known defects of a suite.
class TextTour {
public:
    /// @brief The tour of the known defects of @p suite
    explicit TextTour(const QString& suite)
        : m_findings(suite, m_look.name()),
          m_watch([this](QWidget& window, const QStringList& /*way*/) { answer(window); }) {}

    /// @brief What the writer does in a window before its button: chooses the files in it
    using Preparing = std::function<void(QWidget& window)>;

    /// @brief The questions of the program answered with @p answer from now on
    void answerWith(Answer answer) { m_answer = answer; }

    /// @brief Do @p action, step @p step of the writer, each window it shows prepared with
    ///        @p prepare before its button
    /// @return The windows it showed
    QList<ShownWindow> run(const QString& step, const std::function<void()>& action,
                           const Preparing& prepare = {}) {
        m_prepare = prepare;
        const QList<ShownWindow> shown = m_watch.run(step, action);
        m_prepare = nullptr;
        m_findings.add(m_messages.take(step), step);
        return shown;
    }

    /// @brief A finding @p check in @p window of @p element when the text, @p actual, is not
    ///        @p expected
    void compare(const QString& check, QLatin1StringView window, const QString& element,
                 const QString& expected, const QString& actual) {
        if (actual != expected) {
            note(check, window, element, partingOf(expected, actual));
        }
    }

    /// @brief A finding @p check in @p window of @p element: @p detail
    void note(const QString& check, QLatin1StringView window, const QString& element,
              const QString& detail) {
        m_findings.add({Finding{.check = check,
                                .window = QString(window),
                                .element = element,
                                .detail = detail}},
                       element);
    }

    /// @brief Report what the tour found
    void report() const { m_findings.report(); }

private:
    /// The window @p window done as the writer does it
    void answer(QWidget& window) const {
        if (m_prepare) {
            m_prepare(window);
        }
        const auto* question = qobject_cast<MessageDialog*>(&window);
        if (question != nullptr && m_answer == Answer::Alternative) {
            click(question->alternativeButton());
            return;
        }
        if (const auto* own = qobject_cast<KalahariDialog*>(&window)) {
            click(own->acceptButton());
        }
    }

    /// Button @p button clicked, when it is there and works
    static void click(QPushButton* button) {
        if (button != nullptr && button->isEnabled()) {
            button->click();
        }
    }

    kalahari::test::Look m_look{.theme = "Light", .language = "en"};
    kalahari::test::Program m_program;
    kalahari::test::StartedLook m_started{m_look};
    kalahari::test::SealedSystem m_system;
    kalahari::test::QtMessages m_messages;
    kalahari::test::Findings m_findings;
    kalahari::test::WindowWatch m_watch;
    Answer m_answer = Answer::Accept;
    Preparing m_prepare;
};

/// Command @p id run at the first place of the text where it works, in a book window of its
/// own: when it changed the text in front, Undo brings back the text as it was and Redo the
/// text as the command made it
/// @return Whether the command changed the text
bool tryUndo(TextTour& tour, const std::string& id) {
    const BookWindow book;
    const std::optional<Place> place = book.placeFor(id);
    if (!place) {
        return false;
    }
    const QString step = QString::fromStdString(id) + QLatin1Char('@') + nameOf(*place);
    const QWidget* front = book.frontTab();
    const QString before = book.text().toKml();
    tour.run(step, [&book, &id]() { book.run(id); });
    // A command that shows another tab works outside the text
    const QString after = book.frontTab() == front ? book.text().toKml() : before;
    if (after == before) {
        return false;
    }
    tour.run(step + QStringLiteral(" > Undo"), [&book]() { book.run(UNDO); });
    tour.compare(QStringLiteral("not undone"), TEXT_WINDOW, step, before, book.text().toKml());
    tour.run(step + QStringLiteral(" > Redo"), [&book]() { book.run(REDO); });
    tour.compare(QStringLiteral("not redone"), TEXT_WINDOW, step, after, book.text().toKml());
    return true;
}

/// A way of the writer to keep the text, or to leave its changes: the commands before
/// closing the book, and the answer to the question whether to save it
struct Saving {
    QString name;                 ///< "Save", "Close Book > Don't Save"...
    QList<const char*> commands;  ///< Run before Close Book
    std::optional<Answer> asked;  ///< The answer; none: the book closes without a question
};

/// The ways of the writer to keep the text, or to leave its changes
const QList<Saving>& savings() {
    static const QList<Saving> ways = {
        {.name = QStringLiteral("Save"), .commands = {SAVE}, .asked = std::nullopt},
        {.name = QStringLiteral("Save All"), .commands = {SAVE_ALL}, .asked = std::nullopt},
        {.name = QStringLiteral("Close Book > Save"), .commands = {}, .asked = Answer::Accept},
        {.name = QStringLiteral("Close Book > Don't Save"),
         .commands = {},
         .asked = Answer::Alternative}};
    return ways;
}

/// The writer types at each place of TYPING_PLACES in the sample book, keeps the text in way
/// @p saving, closes the book and opens it again from the recent books: each text is as it
/// was saved, or as before the typing when it was not saved
void trySaving(TextTour& tour, const Saving& saving) {
    INFO("The text kept by " << saving.name.toStdString());
    const BookWindow book;
    const QMap<QString, QString> before = book.texts();
    for (const Place place : TYPING_PLACES) {
        REQUIRE(book.putCursor(place));
        kalahari::test::type(book.text(), QString(TYPED));
    }
    const QMap<QString, QString> typed = book.texts();
    REQUIRE(typed != before);
    for (const char* command : saving.commands) {
        tour.run(saving.name, [&book, command]() { book.run(command); });
    }
    // A question that should not come is answered without saving
    tour.answerWith(saving.asked.value_or(Answer::Alternative));
    const QList<ShownWindow> closing =
        tour.run(saving.name, [&book]() { book.run(CLOSE_BOOK); });
    const bool asked = std::ranges::any_of(closing, [](const ShownWindow& window) {
        return window.className.endsWith(QUESTION_WINDOW);
    });
    if (asked != saving.asked.has_value()) {
        tour.note(asked ? QStringLiteral("asked") : QStringLiteral("not asked"), BOOK_WINDOW,
                  saving.name, QStringLiteral("whether to save the book as it closes"));
    }
    book.openAgain();
    const QMap<QString, QString> kept = saving.asked == Answer::Alternative ? before : typed;
    const QMap<QString, QString> opened = book.texts();
    for (auto text = kept.cbegin(); text != kept.cend(); ++text) {
        tour.compare(QStringLiteral("not kept"), BOOK_WINDOW,
                     saving.name + QStringLiteral(" > ") + text.key(), text.value(),
                     opened.value(text.key()));
    }
}

/// The words of @p text: its runs of letters and digits
QStringList wordsOf(const QString& text) {
    static const QRegularExpression word(QStringLiteral("[\\p{L}\\p{N}]+"));
    QStringList words;
    for (const QRegularExpressionMatch& match : word.globalMatch(text)) {
        words << match.captured();
    }
    return words;
}

/// The text of @p kml whose words the program counts (ChapterDocument::kmlWordTally()): of
/// its paragraphs, then of each of its notes
QStringList partsOf(const QString& kml) {
    QStringList parts{kalahari::core::ChapterDocument::kmlToPlainText(kml)};
    for (const kalahari::editor::Footnote& note : kalahari::editor::notesOfKml(kml)) {
        parts << kalahari::editor::notePlainText(note.content);
    }
    return parts;
}

/// The words of a text of the book: of its paragraphs and of its notes, each in their order
struct TextWords {
    QStringList paragraphs;
    QStringList notes;
};

/// The words of the texts of the sample book in window @p book, in the order of the book
QList<TextWords> wordsOfBook(const BookWindow& book) {
    QList<TextWords> texts;
    for (const kalahari::test::SampleBook::Text& text : book.book().texts()) {
        const QStringList parts = partsOf(book.window().book().chapterText(text.id));
        texts << TextWords{.paragraphs = wordsOf(parts.front()),
                           .notes = wordsOf(parts.mid(1).join(QLatin1Char('\n')))};
    }
    return texts;
}

/// The text of the book open in window @p book: of each of its texts in the order of the book
/// the title, the paragraphs and the notes
QString textOfBook(const BookWindow& book) {
    const kalahari::core::ProjectManager& project = book.window().book();
    QStringList text;
    for (const QString& id : project.textElementIds()) {
        text << project.titlesOf({id}) << partsOf(project.chapterText(id));
    }
    return text.join(QLatin1Char('\n'));
}

/// The text of the e-book @p path: of its pages in the order of its spine
QString textOfEbook(const QString& path) {
    QString text;
    for (const QByteArray& page : kalahari::test::ebookPages(kalahari::test::zipEntries(path))) {
        QXmlStreamReader reader(page);
        while (!reader.atEnd()) {
            if (reader.readNext() == QXmlStreamReader::Characters) {
                text += reader.text();
            }
        }
        REQUIRE_FALSE(reader.hasError());
    }
    return text;
}

#ifdef KALAHARI_HAS_PDF
/// The text of the PDF document @p path, read by PDFium as a reader of PDF reads it
QString textOfPdf(const QString& path) {
    kalahari::gui::PdfDocument document(nullptr);
    REQUIRE(document.load(path) == kalahari::gui::PdfDocument::Error::None);
    QStringList pages;
    for (int page = 0; page < document.pageCount(); ++page) {
        pages << document.getAllText(page).text();
    }
    return pages.join(QLatin1Char('\n'));
}
#endif

/// The letters and digits of @p text in their order, of one case and without ligatures: a
/// reader who searches a file finds a word so, whatever spaces, marks and capitals its pages
/// give the word (small capitals spaced out, the mark of a note or a superscript beside it)
QString lettersOf(const QString& text) {
    QString letters;
    for (const QChar each : text.normalized(QString::NormalizationForm_KC).toCaseFolded()) {
        if (each.isLetterOrNumber()) {
            letters += each;
        }
    }
    return letters;
}

/// The words of @p words that @p letters (lettersOf()) lacks in their order from @p from,
/// which moves past the last word found
QStringList missingIn(const QString& letters, const QStringList& words, qsizetype& from) {
    QStringList missing;
    for (const QString& word : words) {
        const QString wanted = lettersOf(word);
        if (const qsizetype at = letters.indexOf(wanted, from); at >= 0) {
            from = at + wanted.size();
        } else {
            missing << word;
        }
    }
    return missing;
}

/// The words of @p texts (wordsOfBook()) that @p text lacks: the words of the paragraphs of
/// each text in their order after those of the text before it, the words of its notes after
/// its start (a footnote goes to the foot of its page, an endnote to the end of the chapter
/// or of the book)
QStringList lostFrom(const QString& text, const QList<TextWords>& texts) {
    const QString letters = lettersOf(text);
    QStringList lost;
    qsizetype from = 0;
    for (const TextWords& words : texts) {
        qsizetype notesFrom = from;
        lost << missingIn(letters, words.paragraphs, from)
             << missingIn(letters, words.notes, notesFrom);
    }
    return lost;
}

/// A format of the export of the book, and the import of the program that reads it back
struct Format {
    QString name;                ///< "DOCX"
    const char* exportCommand;   ///< "file.export.docx"
    const char* importCommand;   ///< "file.import.docx"; nullptr: the file is read by the test
    QString (*read)(const QString& path);  ///< The text of a file the program does not read
};

/// The formats of the export of the program; PDF in a program that reads it (PDFium)
const QList<Format>& formats() {
    static const QList<Format> all = {
        {.name = QStringLiteral("DOCX"),
         .exportCommand = "file.export.docx",
         .importCommand = "file.import.docx",
         .read = nullptr},
        {.name = QStringLiteral("Markdown"),
         .exportCommand = "file.export.markdown",
         .importCommand = "file.import.markdown",
         .read = nullptr},
        {.name = QStringLiteral("EPUB"),
         .exportCommand = "file.export.epub",
         .importCommand = nullptr,
         .read = textOfEbook},
#ifdef KALAHARI_HAS_PDF
        {.name = QStringLiteral("PDF"),
         .exportCommand = "file.export.pdf",
         .importCommand = nullptr,
         .read = textOfPdf},
#endif
    };
    return all;
}

/// The writer's folder of the files of the book: each window of the export and of the import
/// takes it, or the file the last export wrote there, as Browse... does; the books the
/// imports make go to its folder of books
class WritersFolder {
public:
    WritersFolder() { REQUIRE(m_folder.isValid()); }

    /// @brief The file the last export wrote; empty before it
    [[nodiscard]] const QString& file() const { return m_file; }

    /// @brief Window @p window given the folder, or the file
    void prepare(QWidget& window) {
        const QString books = m_folder.filePath(QStringLiteral("books"));
        if (auto* exporting = qobject_cast<ExportBookDialog*>(&window)) {
            exporting->setFolder(m_folder.path());
            m_file = exporting->filePath();
        } else if (auto* importing = qobject_cast<ImportBookDialog*>(&window)) {
            importing->addFiles({m_file});
            importing->setTarget(ImportBookDialog::Target::NewBook);
            importing->setNewBookFolder(books);
        } else if (auto* archiving = qobject_cast<ExportArchiveDialog*>(&window)) {
            archiving->setFolder(m_folder.path());
            m_file = archiving->archivePath();
        } else if (auto* unpacking = qobject_cast<ImportArchiveDialog*>(&window)) {
            unpacking->setArchive(m_file);
            unpacking->setFolder(books);
        }
    }

private:
    QTemporaryDir m_folder;
    QString m_file;
};

/// Run @p command of the export in window @p book as step @p step, @p folder taking its
/// windows: whether it wrote its file, noted when not
bool exported(TextTour& tour, const BookWindow& book, const QString& step,
              const char* command, WritersFolder& folder) {
    tour.run(step, [&book, command]() { book.run(command); },
             [&folder](QWidget& window) { folder.prepare(window); });
    if (folder.file().isEmpty() || !QFileInfo::exists(folder.file())) {
        tour.note(QStringLiteral("not exported"), BOOK_WINDOW, step, folder.file());
        return false;
    }
    return true;
}

/// Run @p command of the import in window @p book as step @p step, @p folder taking its
/// windows: whether the book it made opened in the place of the book of the window, noted
/// when not
bool imported(TextTour& tour, const BookWindow& book, const QString& step,
              const char* command, WritersFolder& folder) {
    const QFileInfo file(book.window().book().getManifestPath());
    tour.run(step, [&book, command]() { book.run(command); },
             [&folder](QWidget& window) { folder.prepare(window); });
    const QString opened = book.window().book().getManifestPath();
    if (opened.isEmpty() || QFileInfo(opened) == file) {
        tour.note(QStringLiteral("not opened"), BOOK_WINDOW, step, opened);
        return false;
    }
    return true;
}

/// The sample book exported to @p format as the writer exports it, in a book window of its
/// own, and read back: imported into a new book when the program reads the format, else
/// read by the test; each word of its texts comes back
void tryFormat(TextTour& tour, const Format& format) {
    INFO("The book exported to " << format.name.toStdString());
    WritersFolder folder;
    const BookWindow book;
    const QList<TextWords> written = wordsOfBook(book);
    if (!exported(tour, book, format.name, format.exportCommand, folder)) {
        return;
    }
    QString text;
    if (format.importCommand == nullptr) {
        text = format.read(folder.file());
    } else if (imported(tour, book, format.name, format.importCommand, folder)) {
        text = textOfBook(book);
    } else {
        return;
    }
    if (const QStringList lost = lostFrom(text, written); !lost.isEmpty()) {
        tour.note(QStringLiteral("words lost"), BOOK_WINDOW, format.name,
                  QStringLiteral("%1: %2").arg(lost.size()).arg(
                      lost.mid(0, MOST_WORDS).join(QLatin1Char(' '))));
    }
}

/// The sample book exported to a project archive and imported from it, in the place of the
/// book, as the writer moves a book to another computer: each text as it was
void tryArchive(TextTour& tour) {
    const QString step = QStringLiteral("Project Archive");
    INFO("The book exported to a " << step.toStdString());
    WritersFolder folder;
    const BookWindow book;
    const QMap<QString, QString> before = book.texts();
    if (!exported(tour, book, step, EXPORT_ARCHIVE, folder) ||
        !imported(tour, book, step, IMPORT_ARCHIVE, folder)) {
        return;
    }
    const QMap<QString, QString> after = book.texts();
    for (auto text = before.cbegin(); text != before.cend(); ++text) {
        tour.compare(QStringLiteral("not kept"), BOOK_WINDOW,
                     step + QStringLiteral(" > ") + text.key(), text.value(),
                     after.value(text.key()));
    }
}

}  // namespace

TEST_CASE("Each command that changes the text is undone and done again",
          "[program][text]") {
    TextTour tour(QStringLiteral("undo"));
    int changing = 0;
    for (const std::string& id : textCommands()) {
        INFO("Command " << id);
        if (tryUndo(tour, id)) {
            ++changing;
        }
    }
    WARN(changing << " commands changed the text and were undone");
    CHECK(changing > 0);
    tour.report();
}

TEST_CASE("The book keeps the text as the writer saved it", "[program][text]") {
    TextTour tour(QStringLiteral("saving"));
    for (const Saving& saving : savings()) {
        trySaving(tour, saving);
    }
    tour.report();
}

TEST_CASE("The words of the book go to each format of the export and come back",
          "[program][text]") {
    TextTour tour(QStringLiteral("exchange"));
    // Each book an import makes opens in the window of the sample book, as the writer can
    // set it: the test reads it there
    const kalahari::test::ChangedSetting<std::string> sameWindow(
        kalahari::gui::DocumentCoordinator::OTHER_BOOK_KEY, "this");
    for (const Format& format : formats()) {
        tryFormat(tour, format);
    }
    tryArchive(tour);
    tour.report();
}
