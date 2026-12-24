// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_windows_look.cpp
/// @brief Every window of the program as the writer sees it, in each theme and language:
///        whether it reads whole and clearly, fits a small screen, and works from the keyboard
///        and with a screen reader

#include "kalahari/gui/command_registry.h"
#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/program/book_window.h"
#include "kalahari_tests/program/findings.h"
#include "kalahari_tests/program/keyboard.h"
#include "kalahari_tests/program/look.h"
#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/program/program.h"
#include "kalahari_tests/program/program_tour.h"
#include "kalahari_tests/program/qt_messages.h"
#include "kalahari_tests/program/sample_book.h"
#include "kalahari_tests/program/sealed_system.h"
#include "kalahari_tests/program/test_data.h"
#include "kalahari_tests/program/window_checks.h"
#include "kalahari_tests/program/window_elements.h"
#include "kalahari_tests/program/window_openers.h"
#include "kalahari_tests/program/window_views.h"
#include "kalahari_tests/program/window_watch.h"
#include "kalahari_tests/program/writers_folder.h"
#include "kalahari_tests/test_support/plugin_importer.h"
#include "kalahari_tests/test_support/program_sources.h"

#include <kalahari/core/book_project.h>
#include <kalahari/core/book_type_registry.h>
#include <kalahari/core/material_kinds.h>
#include <kalahari/core/project_manager.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/gui/command.h>
#include <kalahari/gui/diagnostic_menus.h>
#include <kalahari/gui/dialogs/new_item_dialog.h>
#include <kalahari/gui/kind_names.h>
#include <kalahari/gui/main_window.h>
#include <kalahari/gui/panels/navigator_panel.h>
#include <kalahari/gui/panels/pdf_pages_view.h>
#include <kalahari/gui/widgets/schedule_view.h>

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <QAbstractButton>
#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLatin1StringView>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMenu>
#include <QMetaObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kalahari::test::BookWindow;
using kalahari::test::Finding;
using kalahari::test::Look;
using kalahari::test::Opener;
using kalahari::test::Place;
using kalahari::test::ProgramTour;
using kalahari::test::SampleBook;
using kalahari::test::write;

namespace {

/// The steps of the way to a window after which the tour opens no more windows from its
/// buttons: the command, then a window and its button, twice
constexpr qsizetype DEEPEST_WAY = 5;

/// The windows of the program that the tour does not reach yet, by their class, each with
/// why (tests/data/program/windows_not_reached.txt)
QHash<QString, QString> windowsNotReached() {
    QHash<QString, QString> windows;
    const QString list = QStringLiteral("windows_not_reached.txt");
    for (const QStringList& row : kalahari::test::rowsOf(list, 2)) {
        windows.insert(row.at(0), row.at(1));
    }
    return windows;
}

/// The way to the windows of a setting that is the book window, as runBookWindow() tours it
constexpr QLatin1StringView BOOK_WINDOW_WAY("the book window");

/// A setting that makes the program open a window of its own, and the way to that window
struct WindowSetting {
    std::string key;        ///< The setting: "editor.clippings.cut"
    nlohmann::json value;   ///< Its value that opens the window
    QString way;            ///< A command, or BOOK_WINDOW_WAY
    QStringList buttons;    ///< The buttons on the way, by their object names, that open the
                            ///< window without an ellipsis
};

/// The settings that make the program open windows of their own
/// (tests/data/program/window_settings.txt)
std::vector<WindowSetting> windowSettings() {
    std::vector<WindowSetting> settings;
    const QString list = QStringLiteral("window_settings.txt");
    for (const QStringList& row : kalahari::test::rowsOf(list, 3)) {
        const nlohmann::json value =
            nlohmann::json::parse(row.at(1).toStdString(), nullptr, false);
        INFO("The value " << row.at(1).toStdString() << " of " << row.at(0).toStdString());
        REQUIRE_FALSE(value.is_discarded());
        QStringList way = row.at(2).split(QStringLiteral(" > "));
        settings.push_back({.key = row.at(0).toStdString(),
                            .value = value,
                            .way = way.takeFirst(),
                            .buttons = way});
    }
    return settings;
}

/// The ids of the commands of a book window, in the order of the registry
std::vector<std::string> commandIds() {
    const BookWindow window;
    std::vector<std::string> ids;
    for (const kalahari::gui::Command& command : window.window().commands().getAllCommands()) {
        ids.push_back(command.id);
    }
    return ids;
}

// ============================================================================
// The ways of the writer to the windows that no button or menu of the tour opens
// ============================================================================

/// What the writer does in a window on a way (ProgramTour::Preparing)
using Preparing = ProgramTour::Preparing;

/// What the writer does in the book window on a way
using Act = std::function<void(const BookWindow& book)>;

/// A step of the writer on a way to a window: something done in the book window, then
/// something in each window that it shows, in turn
struct WayStep {
    Act act;
    QList<Preparing> inWindows{};  ///< None: the windows it shows are toured as any other
};

/// A way of the writer to a window that no command, button or menu of the tour opens by
/// itself, as the design of the program describes it
struct WindowWay {
    QLatin1StringView window;  ///< The window at its end, by its class: "TextPlanDialog"
    QLatin1StringView source;  ///< Where the design of the program describes it
    std::vector<WayStep> steps;
};

/// A way of the writer to where a command works that works in no place of the sample book
/// as it opens, as the design of the program describes it: after its steps the tour runs the
/// command there
struct CommandWay {
    std::string_view command;  ///< Its id: "edit.redo"
    QLatin1StringView source;  ///< Where the design of the program describes it
    std::vector<WayStep> steps;
};

/// A command that the tour cannot run, as what it works on does not stay for it, and why: the
/// suite that does it as the writer does
struct CommandDoneElsewhere {
    std::string_view command;  ///< Its id
    QLatin1StringView why;
};

/// The commands that the tour cannot run
constexpr std::array<CommandDoneElsewhere, 1> COMMANDS_DONE_ELSEWHERE{
    {{.command = "window.returnTab",
      .why = QLatin1StringView("it works only in the window of a text moved out of the book "
                               "window, which the tour closes once it has looked at it; "
                               "test_author_tools.cpp does it")}}};

/// The classes of the program whose texts the ways choose and press (their contexts of
/// translation)
constexpr const char* NAVIGATOR_PANEL = "kalahari::gui::NavigatorPanel";
constexpr const char* PDF_PREVIEW = "kalahari::gui::PdfPreviewPanel";
constexpr const char* FIELD_WINDOW = "kalahari::gui::dialogs::FieldDialog";
constexpr const char* DIAGNOSTICS = "kalahari::gui::DiagnosticController";
constexpr const char* NEW_ITEM_WINDOW = "kalahari::gui::dialogs::NewItemDialog";
constexpr const char* CARD_PAGE = "kalahari::gui::CardPage";
constexpr const char* CARD_FIELDS_WINDOW = "kalahari::gui::dialogs::CardFieldsDialog";

/// The timeline of the sample book, and the title of a volume or a book that the writer adds
constexpr QLatin1StringView TIMELINE("Events");
constexpr QLatin1StringView NEW_VOLUME("The Salt Sea");

/// Text @p source of the program in @p context as the writer reads it in the language of
/// the program, with the "&" of its access key
QString programText(const char* context, const char* source) {
    return QCoreApplication::translate(context, source);
}

/// Menu item @p source of the program in @p context, as ProgramTour::choosing() takes it
QStringList item(const char* context, const char* source) {
    return {kalahari::test::withoutAccessKey(programText(context, source))};
}

/// Command @p id run as its menu item does
Act running(const char* id) {
    return [id](const BookWindow& book) { book.run(id); };
}

/// The keys in the widget of class @p View that shows in the book window
/// @return The widget
template <typename View>
View& keysOn(const BookWindow& book) {
    View* view = kalahari::test::shownChild<View>(book.window());
    REQUIRE(view != nullptr);
    kalahari::test::focus(*view);
    return *view;
}

/// Element @p title of the Workshop opened from the Navigator by Enter, as the writer opens
/// it, then @p keys
Act inWorkshop(QLatin1StringView title, QLatin1StringView keys) {
    return [title, keys](const BookWindow& book) {
        book.chooseInNavigator(title);
        write(QStringLiteral("{Return}"));
        write(keys);
    };
}

/// The button @p text of the book window pressed as the writer presses it: Tab to it, Space
void pressButton(const BookWindow& book, const QString& text) {
    const QList<QAbstractButton*> buttons = book.window().findChildren<QAbstractButton*>();
    const auto button = std::ranges::find_if(buttons, [&text](const QAbstractButton* each) {
        return each->isVisible() &&
               kalahari::test::withoutAccessKey(kalahari::test::shownText(*each)) == text;
    });
    INFO("The button " << text.toStdString());
    REQUIRE(button != buttons.cend());
    kalahari::test::focus(**button);
    kalahari::test::press(Qt::Key_Space);
}

/// The PDF document of the sample book in its preview, as the writer opens it: the list of the
/// documents by Enter in the Navigator, Enter on the document in it, then Preview on its card
void openDocument(const BookWindow& book) {
    const kalahari::core::KindRef documents =
        kalahari::core::ProjectManager::installedBookTypes().findKind(
            QStringLiteral("kalahari.base"),
            QString::fromLatin1(kalahari::core::MaterialKinds::DOCUMENT));
    REQUIRE(documents);
    book.chooseInNavigator(documents.kind->plural.text(kalahari::gui::programLanguage()));
    write(QStringLiteral("{Return}"));
    const QList<Opener> materials = book.materialOpeners();
    const auto document = std::ranges::find_if(materials, [](const Opener& material) {
        return material.name.contains(SampleBook::DOCUMENT_TITLE);
    });
    REQUIRE(document != materials.cend());
    document->open();
    pressButton(book, programText("kalahari::gui::MaterialPage", "Preview"));
}

/// The menu of the page in front of the PDF document of the sample book, as the menu key
/// opens it there
void pdfMenu(const BookWindow& book) {
    keysOn<kalahari::gui::PdfPagesView>(book);
    write(QStringLiteral("{Menu}"));
}

/// The node of the last volume of the series of the book window in the Navigator
QString lastVolume(const BookWindow& book) {
    const QList<kalahari::core::ProjectBook>& volumes = book.window().book().project()->books;
    REQUIRE_FALSE(volumes.isEmpty());
    return kalahari::gui::NavigatorPanel::volumeName(volumes.constLast(), volumes.size() - 1);
}

/// In the New Book window, the title of a book typed and the user project chosen among the
/// types of books, as the writer comes to them with the keys, then the button of the window
/// (Next)
void nextWithUserProject(QWidget& window) {
    const QList<QLineEdit*> fields = window.findChildren<QLineEdit*>();
    const QString hint = programText(NEW_ITEM_WINDOW, "Enter book title...");
    const auto title = std::ranges::find_if(
        fields, [&hint](const QLineEdit* field) { return field->placeholderText() == hint; });
    REQUIRE(title != fields.cend());
    kalahari::test::focus(**title);
    kalahari::test::type(QString(NEW_VOLUME));
    bool chosen = false;
    for (QListWidget* types : window.findChildren<QListWidget*>()) {
        for (int row = 0; row < types->count(); ++row) {
            const QString type = types->item(row)->data(Qt::UserRole).toString();
            if (kalahari::gui::dialogs::NewItemDialog::isUserProject(type)) {
                kalahari::test::focus(*types);
                types->setCurrentRow(row);
                chosen = true;
            }
        }
    }
    REQUIRE(chosen);
    ProgramTour::accepting()(window);
}

/// In the window Insert > Field..., the tab of the own fields, its first field chosen with
/// the keys, then its button Delete
void deleteFirstOwnField(QWidget& window) {
    ProgramTour::pressing({programText(FIELD_WINDOW, "O&wn")})(window);
    auto* fields = kalahari::test::shownChild<QTreeWidget>(window);
    REQUIRE(fields != nullptr);
    kalahari::test::focus(*fields);
    write(QStringLiteral("{Home}"));
    ProgramTour::pressing({programText(FIELD_WINDOW, "De&lete")})(window);
}

/// In the window Card Fields of the full card of the character, its own field Role (a list
/// of values, the last of its fields) chosen with the keys, then its button List Values
void editRoleValues(QWidget& window) {
    auto* fields = kalahari::test::shownChild<QTableWidget>(window);
    REQUIRE(fields != nullptr);
    kalahari::test::focus(*fields);
    write(QStringLiteral("{Ctrl+End}"));
    ProgramTour::pressing({programText(CARD_FIELDS_WINDOW, "List &Values...")})(window);
}

/// The ways to the windows of the tools of the writer and of the texts
std::vector<WindowWay> waysOfTools() {
    std::vector<WindowWay> ways;
    ways.push_back(
        {.window = QLatin1StringView("TextPlanDialog"),
         .source = QLatin1StringView("mock-up harmonogram-gantt-makieta.html: the window over "
                                     "the schedule, Text Plan (Enter)"),
         .steps = {{.act = [](const BookWindow& book) {
                        book.run("tools.writingSchedule");
                        // The writer reads the texts of the schedule, which fills its rows
                        // as it shows, then presses the keys
                        const auto& schedule = keysOn<kalahari::gui::ScheduleView>(book);
                        REQUIRE(kalahari::test::waitUntil(
                            [&schedule] { return !schedule.rows().isEmpty(); }));
                        write(QStringLiteral("{End}{Return}"));
                    }}}});
    ways.push_back(
        {.window = QLatin1StringView("TimelineEventDialog"),
         .source = QLatin1StringView("mock-up mapy-mysli-i-osie-czasu.html: Insert makes an "
                                     "event, its title written in place, Enter ends it; Enter "
                                     "opens the window Event"),
         .steps = {{.act = inWorkshop(TIMELINE,
                                      QLatin1StringView("{Insert}The storm comes{Return}"
                                                        "{Return}"))}}});
    ways.push_back(
        {.window = QLatin1StringView("NewQuoteDialog"),
         .source = QLatin1StringView("mock-up materialy-zrodlowe.html: the text of a page of "
                                     "a PDF selected, a quote of the selection"),
         .steps = {{.act = openDocument},
                   {.act = pdfMenu,
                    .inWindows = {ProgramTour::choosing(
                        item(PDF_PREVIEW, "Select All Text of the Page"))}},
                   {.act = pdfMenu,
                    .inWindows = {ProgramTour::choosing(item(PDF_PREVIEW, "Create Quote..."))}}}});
    ways.push_back(
        {.window = QLatin1StringView("CardChoicesDialog"),
         .source = QLatin1StringView("mock-up karty-postaci-miejsc-przedmiotow.html: \"Fields...\" "
                                     "of a full card opens the window Card Fields, where the "
                                     "values of a list are set (\"List Values...\")"),
         .steps = {{.act =
                        [](const BookWindow& book) {
                            book.chooseInNavigator(SampleBook::CHARACTER);
                            write(QStringLiteral("{Return}"));
                            pressButton(book, programText(CARD_PAGE, "Fields..."));
                        },
                    .inWindows = {editRoleValues}}}});
    ways.push_back(
        {.window = QLatin1StringView("DeleteOwnFieldDialog"),
         .source = QLatin1StringView("mock-up listy-pola-przypisy-wstawianie.html: Delete of "
                                     "an own field that the texts have asks what becomes of "
                                     "its places in them"),
         .steps = {{.act =
                        [](const BookWindow& book) {
                            book.goOnWriting();
                            book.run("insert.field");
                        },
                    .inWindows = {deleteFirstOwnField}}}});
    return ways;
}

/// The ways to the windows of books: another book, a new book of the writer's own type, a
/// volume taken out of a series, the end of a session of writing
std::vector<WindowWay> waysOfBooks(const QString& otherBook) {
    std::vector<WindowWay> ways;
    ways.push_back(
        {.window = QLatin1StringView("OpenBookDialog"),
         .source = QLatin1StringView("mock-up wiele-okien.html: a second book, the program "
                                     "asks where it opens (Ask)"),
         .steps = {{.act = running("file.open"),
                    .inWindows = {ProgramTour::choosingFile(otherBook)}}}});
    ways.push_back(
        {.window = QLatin1StringView("UserProjectDialog"),
         .source = QLatin1StringView("mock-up typy-ksiazek-etap4.html: for the User Project "
                                     "the button of the New Book window is Next and opens the "
                                     "window of the kinds"),
         .steps = {{.act = running("file.new.project"), .inWindows = {nextWithUserProject}}}});
    ways.push_back(
        {.window = QLatin1StringView("TakeOutVolumeDialog"),
         .source = QLatin1StringView("przeglad/seria/seria-propozycja.md: Book > New "
                                     "Volume..., then a volume taken out as a book of its own "
                                     "(D2)"),
         .steps = {{.act = running("book.newVolume"),
                    .inWindows = {[](QWidget& window) {
                        ProgramTour::typing(QStringLiteral("{Ctrl+A}") + NEW_VOLUME)(window);
                        ProgramTour::accepting()(window);
                    }}},
                   {.act =
                        [](const BookWindow& book) {
                            book.chooseInNavigator(lastVolume(book));
                            write(QStringLiteral("{Menu}"));
                        },
                    .inWindows = {ProgramTour::choosing(
                        item(NAVIGATOR_PANEL, "Take &Out as a Book..."))}}}});
    ways.push_back(
        {.window = QLatin1StringView("SessionSummaryDialog"),
         .source = QLatin1StringView("mock-up statystyki-i-cele.html: the summary of the "
                                     "session shows as the book or the program closes"),
         .steps = {{.act =
                        [](const BookWindow& book) {
                            const kalahari::test::ChangedSetting<bool> summary(
                                "stats.sessionSummary", true);
                            book.goOnWriting();
                            write(QStringLiteral(" The wind rose."));
                            book.run("file.close");
                        },
                    // The question about the changes of the text: Save
                    .inWindows = {ProgramTour::accepting()}}}});
    return ways;
}

/// The ways to the tools of the developers of the program: the program started with --dev
/// (main.cpp, enableToolModes()), and the diagnostic menu that Settings > Advanced > General
/// adds for the session
std::vector<WindowWay> waysOfDevelopers() {
    std::vector<WindowWay> ways;
    ways.push_back(
        {.window = QLatin1StringView("IconDownloaderDialog"),
         .source = QLatin1StringView("main.cpp: --dev adds the menu Dev Tools"),
         .steps = {{.act =
                        [](const BookWindow& book) {
                            book.window().enableDevMode();
                            ProgramTour::pressing({kalahari::gui::devToolsMenuTitle()})(
                                book.window());
                        },
                    .inWindows = {ProgramTour::choosing(item(DIAGNOSTICS, "&Icon Downloader"))}},
                   {.act = [](const BookWindow& book) { book.window().disableDevMode(); }}}});
    ways.push_back(
        {.window = QLatin1StringView("ProgressDialog"),
         .source = QLatin1StringView("Settings > Advanced > General: the diagnostic menu, its "
                                     "Performance Benchmark asked to run"),
         .steps = {{.act =
                        [](const BookWindow& book) {
                            book.window().enableDiagnosticMode();
                            book.goOnWriting();
                            ProgramTour::pressing({kalahari::gui::diagnosticsMenuTitle()})(
                                book.window());
                        },
                    .inWindows = {ProgramTour::choosing(
                                      item(DIAGNOSTICS, "Performance Be&nchmark")),
                                  ProgramTour::accepting()}},
                   {.act =
                        [](const BookWindow& book) { book.window().disableDiagnosticMode(); }}}});
    return ways;
}

/// Every way to a window that no button or menu of the tour opens; @p otherBook is another
/// book of the writer, closed
std::vector<WindowWay> windowWays(const QString& otherBook) {
    std::vector<WindowWay> ways = waysOfTools();
    std::ranges::move(waysOfBooks(otherBook), std::back_inserter(ways));
    std::ranges::move(waysOfDevelopers(), std::back_inserter(ways));
    return ways;
}

/// In the text where the writer goes on writing, the name of the character of the sample book
/// typed, the cursor in it
void inNameOfCard(const BookWindow& book) {
    book.goOnWriting();
    write(QStringLiteral(" ") + SampleBook::CHARACTER + QStringLiteral("{Left}{Left}"));
}

/// The ways to where the commands work that work in no place of the sample book as it opens;
/// @p ownFile is a file of text of the writer's own, outside the book
std::vector<CommandWay> commandWays(const QString& ownFile) {
    std::vector<CommandWay> ways;
    ways.push_back({.command = "edit.redo",
                    .source = QLatin1StringView("design: Edit > Redo does again what Undo "
                                                "undid (Ctrl+Z, then Ctrl+Y)"),
                    .steps = {{.act = [](const BookWindow& book) {
                        book.goOnWriting();
                        write(QStringLiteral(" The wind rose.{Ctrl+Z}"));
                    }}}});
    ways.push_back({.command = "file.saveAs",
                    .source = QLatin1StringView("design: File > Save As..., a file of the "
                                                "writer's own open (File > Open > Open File...)"),
                    .steps = {{.act = running("file.open.file"),
                               .inWindows = {ProgramTour::choosingFile(ownFile)}}}});
    ways.push_back({.command = "format.style.delete",
                    .source = QLatin1StringView("mock-up style-tekstu.html: New Style... makes a "
                                                "style of the paragraph at the cursor, which "
                                                "Delete Style deletes"),
                    .steps = {{.act =
                                   [](const BookWindow& book) {
                                       book.goOnWriting();
                                       book.run("format.style.new");
                                   },
                               .inWindows = {ProgramTour::accepting()}}}});
    ways.push_back({.command = "book.openCardAtCursor",
                    .source = QLatin1StringView("mock-up karty-postaci-miejsc-przedmiotow.html: "
                                                "Open Card at Cursor with the cursor in a name "
                                                "of a card"),
                    .steps = {{.act = inNameOfCard}}});
    return ways;
}

/// A tour of every window of the program in a look of the program: the windows of each
/// command, run in a book window of its own in the first place of the text where it works,
/// and the book window itself with each element and each material of the book open; in each
/// window each view is checked, and the windows and the menus it opens are toured in turn
class WindowTour {
public:
    WindowTour(const Look& look, std::vector<CommandWay> commandWays)
        : m_look(look),
          m_commandWays(std::move(commandWays)),
          m_findings(QStringLiteral("windows"), look.name()),
          m_watch([this](QWidget& window, const QStringList& way) { visit(window, way); }) {}

    /// Run command @p id as the writer does, in the first place where it works, or after its
    /// way (commandWays())
    void runCommand(const std::string& id) {
        const BookWindow book;
        m_written = book.book().written();
        // The window and the book, as the writer makes a book and opens it
        noteMessages(QStringLiteral("a new book in a book window"), QString());
        const std::optional<QString> where = whereWorks(book, id);
        if (!where) {
            noteNowhere(id);
            return;
        }
        const QString step = QString::fromStdString(id) + QLatin1Char('@') + *where;
        const QWidget* front = book.frontTab();
        kalahari::gui::CommandExecutionResult result{};
        runOpener({.name = step,
                   .key = QStringLiteral("command/") + step,
                   .from = QStringLiteral("command/") + step,
                   .open = [&book, &id, &result]() { result = book.run(id); }});
        if (result == kalahari::gui::CommandExecutionResult::NoExecuteCallback) {
            m_notMade << QString::fromStdString(id);
        }
        noteMessages(QStringLiteral("command ") + step, QString());
        // A command that shows a tab of its own (the goals, the schedule): the book window
        // is looked at with it in front
        if (book.frontTab() != front) {
            m_watch.look(step, book.window());
        }
    }

    /// Tour the book window as the writer works in it: the menus of the text at each place,
    /// then each element of the book opened from the Navigator, then each material on its
    /// card from its list, then the window with all of them open
    void runBookWindow() {
        const BookWindow book;
        m_written = book.book().written();
        noteMessages(QStringLiteral("a new book in a book window"), QString());
        for (const Opener& menu : book.textMenus()) {
            runOpener(menu);
        }
        for (const Opener& element : book.elementOpeners()) {
            runOpener(element);
        }
        for (const Opener& material : book.materialOpeners()) {
            runOpener(material);
        }
        noteMessages(QStringLiteral("opening the elements of the book"), QString());
        m_watch.look(QStringLiteral("the book window"), book.window());
    }

    /// The way of @p setting again with the setting so, as the program has it when the
    /// writer chose it earlier, and the buttons it names that open a window; then the setting
    /// as it was
    void runWith(const WindowSetting& setting) {
        auto& settings = kalahari::core::SettingsManager::getInstance();
        const auto was = settings.get<nlohmann::json>(setting.key);
        settings.set(setting.key, setting.value);
        m_alsoOpening = setting.buttons;
        if (setting.way == BOOK_WINDOW_WAY) {
            runBookWindow();
        } else {
            runCommand(setting.way.toStdString());
        }
        m_alsoOpening.clear();
        settings.set(setting.key, was);
    }

    /// Way @p way to a window, in a book window of its own: each step of the writer
    /// (walk())
    void runWay(const WindowWay& way) {
        INFO("The way to " << way.window.data() << ": " << way.source.data());
        const BookWindow book;
        m_written = book.book().written();
        noteMessages(QStringLiteral("a new book in a book window"), QString());
        walk(book, way.window, way.steps);
        noteMessages(QStringLiteral("the way to ") + way.window, QString());
    }

    /// Report what the tour found
    void report() {
        const QString comma = QStringLiteral(", ");
        WARN(m_look.name().toStdString()
             << ": " << m_shown << " windows, " << m_views
             << " views; the commands not made yet: " << m_notMade.join(comma).toStdString()
             << "; the commands done elsewhere: " << m_elsewhere.join(comma).toStdString());
        for (const QString& command : std::as_const(m_nowhere)) {
            FAIL_CHECK("The command " << command.toStdString()
                                      << " works in no place of the sample book: its way is to "
                                         "go to commandWays(), from its source in the design");
        }
        m_findings.add(m_started.untranslatedTexts(), QString());
        m_findings.report();
        reportReach();
    }

private:
    /// Where command @p id works in @p book, the cursor there: the first place of the text
    /// where it works, or the end of its way (commandWays()); none: nowhere
    std::optional<QString> whereWorks(const BookWindow& book, const std::string& id) {
        if (const std::optional<Place> place = book.placeFor(id)) {
            return nameOf(*place);
        }
        const auto way = std::ranges::find(m_commandWays, std::string_view(id),
                                           &CommandWay::command);
        if (way == m_commandWays.cend()) {
            return std::nullopt;
        }
        INFO("The way to " << id << ": " << way->source.data());
        const QString command = QString::fromStdString(id);
        walk(book, command, way->steps);
        CHECK(book.enabled(id));
        return QStringLiteral("its way");
    }

    /// Command @p id works in no place of the sample book and has no way there: done by
    /// another suite, or a failure
    void noteNowhere(const std::string& id) {
        // An iterator of std::array, which is not a pointer with every compiler
        // NOLINTNEXTLINE(readability-qualified-auto)
        const auto elsewhere = std::ranges::find(COMMANDS_DONE_ELSEWHERE, std::string_view(id),
                                                 &CommandDoneElsewhere::command);
        if (elsewhere == COMMANDS_DONE_ELSEWHERE.cend()) {
            m_nowhere << QString::fromStdString(id);
        } else {
            m_elsewhere << QString::fromStdString(id) + QStringLiteral(" (") + elsewhere->why +
                               QLatin1Char(')');
        }
    }

    /// The steps @p steps of the writer on the way to @p to in @p book, each as an opener of
    /// the tour: each window that a step shows looked at as the tour looks at a window, then
    /// done as the step says
    void walk(const BookWindow& book, const QString& to, const std::vector<WayStep>& steps) {
        for (std::size_t at = 0; at < steps.size(); ++at) {
            const WayStep& step = steps.at(at);
            m_wayWindows = step.inWindows;
            const QString name = QStringLiteral("the way to %1, step %2").arg(to).arg(at + 1);
            runOpener({.name = name,
                       .key = name,
                       .from = name,
                       .open = [&step, &book]() { step.act(book); }});
            if (!m_wayWindows.isEmpty()) {
                FAIL_CHECK(name.toStdString() << ": " << m_wayWindows.size()
                                              << " of its windows did not show");
                m_wayWindows.clear();
            }
        }
    }

    /// Whether the tour reached each window of the program (each class derived from
    /// KalahariDialog), but those it does not reach yet for a reason the list gives
    void reportReach() const {
        const QHash<QString, QString> notReached = windowsNotReached();
        for (const QString& window :
             kalahari::test::classesDerivedFrom(QStringLiteral("KalahariDialog"))) {
            if (!m_reached.contains(window) && !notReached.contains(window)) {
                FAIL_CHECK("The tour does not reach the window "
                           << window.toStdString()
                           << ": a command, a button or a menu of the tour is to open it, or "
                              "windows_not_reached.txt is to say why not");
            } else if (m_reached.contains(window) && notReached.contains(window)) {
                FAIL_CHECK("The tour reaches the window " << window.toStdString()
                                                          << " now: off windows_not_reached.txt");
            }
        }
    }

    /// @p window reached: its class and the classes it is made of
    void noteReached(const QWidget& window) {
        for (const QMetaObject* meta = window.metaObject(); meta != nullptr;
             meta = meta->superClass()) {
            m_reached.insert(kalahari::test::bareName(meta->className()));
        }
    }

    /// The checks of each view of @p window, the windows and menus each view opens (the
    /// window as it opened, then each of its tabs and pages once in the tour), and the items
    /// of a menu that open more; or the items to choose in a menu
    void visit(QWidget& window, const QStringList& way) {
        if (!m_wayWindows.isEmpty()) {
            onWay(window, way);
            return;
        }
        auto* menu = qobject_cast<QMenu*>(&window);
        if (menu != nullptr && !m_choice.isEmpty()) {
            choose(*menu, way);
            return;
        }
        noteReached(window);
        const QString where = way.join(QStringLiteral(" > "));
        noteMessages(QStringLiteral("opening ") + kalahari::test::classOf(window), where);
        kalahari::test::forEachView(window, [this, &window, &way, &where](const QString& view) {
            const QString checked = kalahari::test::classOf(window) + QLatin1Char('/') + view;
            if (view.isEmpty()) {
                check(window, where);
            } else if (!m_checkedViews.contains(checked)) {
                m_checkedViews.insert(checked);
                check(window, where + QStringLiteral(" > ") + view);
            }
            if (way.size() < DEEPEST_WAY) {
                runOpeners(window);
            }
        });
        if (menu != nullptr && !m_menuItems) {
            m_menuItems = kalahari::test::openingItemsOf(*menu);
        }
    }

    /// @p window, which a step of a way of the writer showed (the tour came to it by @p way),
    /// looked at, then done as the step says
    void onWay(QWidget& window, const QStringList& way) {
        const Preparing step = m_wayWindows.takeFirst();
        noteReached(window);
        check(window, way.join(QStringLiteral(" > ")));
        step(window);
    }

    /// The items of m_choice chosen in @p menu, which the tour came to by @p way; a submenu
    /// they end in is checked, and its items that open more are noted
    void choose(QMenu& menu, const QStringList& way) {
        const QStringList path = std::exchange(m_choice, {});
        const std::optional<QMenu*> chosen = kalahari::test::chooseIn(menu, path);
        if (!chosen) {
            // An item chosen before in the menu changed the book, and with it the menu: Create
            // Card adds the card of the word at once, and the word is a name then
            WARN("Gone from its menu after an earlier step: "
                 << path.join(QStringLiteral(" > ")).toStdString());
        } else if (QMenu* submenu = *chosen) {
            check(*submenu, (way + QStringList{submenu->title()}).join(QStringLiteral(" > ")));
            m_menuItems = kalahari::test::openingItemsOf(*submenu);
        }
    }

    /// The checks of @p window as it shows now, which the tour came to by @p where
    void check(QWidget& window, const QString& where) {
        m_findings.add(kalahari::test::cutTexts(window), where);
        m_findings.add(kalahari::test::cutOffElements(window), where);
        m_findings.add(kalahari::test::coveredElements(window), where);
        m_findings.add(kalahari::test::contrastProblems(window), where);
        m_findings.add(kalahari::test::accessKeyProblems(window), where);
        m_findings.add(kalahari::test::unnamedControls(window), where);
        m_findings.add(kalahari::test::smallScreenProblems(window), where);
        if (const QString language = QString::fromLatin1(m_look.language);
            language != QStringLiteral("en")) {
            m_findings.add(kalahari::test::englishTexts(window, language, m_written), where);
        }
        noteMessages(kalahari::test::classOf(window), where);
        keepShot(window, where);
        ++m_views;
    }

    /// The windows and menus that @p window opens as it shows now, each way once in the tour
    void runOpeners(QWidget& window) {
        const QPointer<QWidget> still(&window);
        for (const Opener& opener : kalahari::test::openersOf(window, m_alsoOpening)) {
            if (still.isNull() || !still->isVisible()) {
                return;  // An opener closed the window
            }
            if (!m_pressed.contains(opener.key)) {
                m_pressed.insert(opener.key);
                runOpener(opener);
            }
        }
    }

    /// Run @p opener, which the tour takes to the items @p choice of the menu it opens; then
    /// each item of that menu that opens more, in the menu opened again (a menu closes when
    /// its item is chosen), each item of the same menu once in the tour
    void runOpener(const Opener& opener, const QStringList& choice = {}) {
        // The items still to choose, each with the key that marks it chosen; the next one last
        std::vector<std::pair<QString, QStringList>> waiting;
        const auto runTo = [this, &opener, &waiting](const QStringList& path) {
            const QStringList items = itemsOpenedBy(opener, path);
            const QString menu =
                opener.from + QStringLiteral("/menu ") + items.join(QLatin1Char('|'));
            for (const QString& item : std::views::reverse(items)) {
                QStringList longer = path + QStringList{item};
                waiting.emplace_back(menu + QLatin1Char('/') + longer.join(QLatin1Char('/')),
                                     std::move(longer));
            }
        };
        runTo(choice);
        while (!waiting.empty()) {
            auto [key, path] = std::move(waiting.back());
            waiting.pop_back();
            if (!m_pressed.contains(key)) {
                m_pressed.insert(key);
                runTo(path);
            }
        }
    }

    /// The items that open more of the menu that @p opener opens, after the tour ran
    /// @p opener to the items @p choice of that menu
    QStringList itemsOpenedBy(const Opener& opener, const QStringList& choice) {
        const QStringList keptChoice = std::exchange(m_choice, choice);
        const std::optional<QStringList> keptItems = std::exchange(m_menuItems, std::nullopt);
        const QString step = (QStringList{opener.name} + choice).join(QStringLiteral(" > "));
        INFO("The tour runs " << step.toStdString());
        const QList<kalahari::test::ShownWindow> shown = m_watch.run(step, opener.open);
        note(shown);
        m_choice = keptChoice;
        return std::exchange(m_menuItems, keptItems).value_or(QStringList());
    }

    /// A picture of @p window, which the tour came to by @p way, in the folder of the
    /// pictures of the windows when the environment names one (KALAHARI_WINDOW_SHOTS), and
    /// a line about it in windows.txt there: to look at the windows the tour saw
    void keepShot(QWidget& window, const QString& way) {
        const QString folder = qEnvironmentVariable("KALAHARI_WINDOW_SHOTS");
        if (folder.isEmpty()) {
            return;
        }
        QDir().mkpath(folder);
        const QString name = QStringLiteral("%1 %2 %3.png")
                                 .arg(m_look.name())
                                 .arg(++m_shots, 3, 10, QLatin1Char('0'))
                                 .arg(kalahari::test::bareName(window.metaObject()->className()));
        CHECK(window.grab().save(QDir(folder).filePath(name)));
        QFile list(QDir(folder).filePath(QStringLiteral("windows.txt")));
        REQUIRE(list.open(QIODevice::Append | QIODevice::Text));
        list.write((name + QStringLiteral(" | ") + way + QLatin1Char('\n')).toUtf8());
    }

    /// The windows @p shown: a widget that the program showed before it put it in its
    /// window shows as a window of its own for a moment, a flash on the screen
    void note(const QList<kalahari::test::ShownWindow>& shown) {
        m_shown += shown.size();
        for (const kalahari::test::ShownWindow& window : shown) {
            if (window.fate == kalahari::test::ShownWindow::Fate::Widget) {
                m_findings.add({Finding{.check = QStringLiteral("window for a moment"),
                                        .window = window.className,
                                        .element = QString(),
                                        .detail = QString()}},
                               window.way.join(QStringLiteral(" > ")));
            }
        }
    }

    /// The warnings of Qt since the last note, at step @p step, in @p where
    void noteMessages(const QString& step, const QString& where) {
        m_findings.add(m_messages.take(step), where);
    }

    Look m_look;
    std::vector<CommandWay> m_commandWays;
    kalahari::test::Program m_program;
    kalahari::test::StartedLook m_started{m_look};
    kalahari::test::SealedSystem m_system;
    kalahari::test::QtMessages m_messages;
    kalahari::test::Findings m_findings;
    kalahari::test::WindowWatch m_watch;
    QSet<QString> m_pressed;       ///< The openers run and the menu items chosen (their keys)
    QSet<QString> m_checkedViews;  ///< The tabs and pages checked: "<window class>/<view>"
    QSet<QString> m_reached;       ///< The classes of the windows checked, and their bases
    QStringList m_choice;          ///< The items to choose in the menu that shows next
    QList<Preparing> m_wayWindows;  ///< What a way of the writer does in its next windows
    QStringList m_alsoOpening;     ///< The buttons, by object name, that open a window without
                                   ///< an ellipsis
    QStringList m_written;  ///< What the writer wrote in the sample book (SampleBook::written())
    /// The items that open more of the first menu that the opener running now opened
    std::optional<QStringList> m_menuItems;
    QStringList m_nowhere;     ///< The commands that work nowhere, without a way to them
    QStringList m_elsewhere;   ///< The commands other suites do, each with why
    QStringList m_notMade;     ///< The commands without an action yet
    qsizetype m_shown = 0;     ///< The windows shown
    int m_shots = 0;           ///< The pictures of the windows kept
    int m_views = 0;           ///< The views of the windows checked: their tabs and pages
};

/// The tour of @p look, in a process of its own
void tour(const Look& look) {
    if (kalahari::test::ranInOwnProcess()) {
        return;
    }
    // A file of text of the writer's own, which the writer opens as a file outside the book
    const QTemporaryDir folder;
    REQUIRE(folder.isValid());
    const QString ownFile = folder.filePath(QStringLiteral("notes.txt"));
    kalahari::test::writeFile(ownFile, QByteArrayLiteral("Notes on the road.\n"));
    WindowTour windows(look, commandWays(ownFile));
    // A plugin of the writer that imports a format of its own: File > Import > Other Formats
    const kalahari::test::RegisteredImporter importer;
    for (const std::string& id : commandIds()) {
        INFO("Command " << id);
        windows.runCommand(id);
    }
    windows.runBookWindow();
    for (const WindowSetting& setting : windowSettings()) {
        INFO("With the setting " << setting.key);
        windows.runWith(setting);
    }
    // Another book of the writer, closed, on the disk: the book the writer opens on a way
    kalahari::core::ProjectManager shelf;
    const SampleBook other(shelf);
    REQUIRE(shelf.closeProject(false));
    for (const WindowWay& way : windowWays(other.file())) {
        windows.runWay(way);
    }
    windows.report();
}

}  // namespace

TEST_CASE("Every window of the program: light theme, English", "[program][windows]") {
    tour({.theme = "Light", .language = "en"});
}

TEST_CASE("Every window of the program: dark theme, English", "[program][windows]") {
    tour({.theme = "Dark", .language = "en"});
}

TEST_CASE("Every window of the program: light theme, Polish", "[program][windows]") {
    tour({.theme = "Light", .language = "pl"});
}

TEST_CASE("Every window of the program: dark theme, Polish", "[program][windows]") {
    tour({.theme = "Dark", .language = "pl"});
}
