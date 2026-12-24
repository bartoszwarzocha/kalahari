// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_menu_access_keys.cpp
/// @brief The access keys of the menus, in English and in Polish
///
/// On Windows and Linux Alt with the underlined letter of a menu's name opens the menu, and
/// in an open menu the letter of an item chooses it. Every item of every menu of the program
/// has one: a letter or a digit of the Latin alphabet (Polish letters are typed with AltGr),
/// which no other item of the same menu has, in English and in the Polish translation the
/// program ships (embedded under :/i18n, as in the program). So do the context menus: of the
/// text (with the words for a misspelled word and for a grammar issue), of the Navigator, of
/// Qt's fields and of the panels' titles. A line that only tells something has none. Book > New
/// Chapter..., named after the texts of the open book ("New Story..."), keeps its key with the
/// name of each kind of the installed book types.

#include "kalahari/core/book_dictionary.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/book_type_registry.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/recent_books_manager.h"
#include "kalahari/editor/annotation.h"
#include "kalahari/editor/annotation_cards.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/editor_appearance.h"
#include "kalahari/editor/editor_types.h"
#include "kalahari/editor/grammar_check_service.h"
#include "kalahari/editor/spell_check_service.h"
#include "kalahari/editor/text_footnotes.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/diagnostic_menus.h"
#include "kalahari/gui/dialogs/edit_dialogs.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/document_windows.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/annotation_card.h"
#include "kalahari/gui/panels/annotation_entry.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/recent_books_menu.h"
#include "kalahari/gui/shortcut_rules.h"
#include "kalahari/gui/toolbar_manager.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari/gui/widget_keys.h"
#include "kalahari/gui/widgets/color_menu.h"
#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/context_menu_reader.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QHBoxLayout>
#include <QHash>
#include <QHostAddress>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QNetworkProxy>
#include <QPair>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRectF>
#include <QSet>
#include <QSpinBox>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTranslator>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>

namespace kalahari::gui {

namespace {

/// The menus in Polish while it lives: the translation the program ships, with the names of
/// the kinds of elements in Polish
class Polish {
public:
    Polish() : m_language(programLanguage()) {
        m_loaded = m_translator.load(QStringLiteral(":/i18n/kalahari_pl.qm"));
        if (m_loaded) {
            QCoreApplication::installTranslator(&m_translator);
        }
        setProgramLanguage(QStringLiteral("pl"));
    }
    ~Polish() {
        QCoreApplication::removeTranslator(&m_translator);
        setProgramLanguage(m_language);
    }
    Polish(const Polish&) = delete;
    Polish& operator=(const Polish&) = delete;
    Polish(Polish&&) = delete;
    Polish& operator=(Polish&&) = delete;

    [[nodiscard]] bool loaded() const { return m_loaded; }

private:
    QTranslator m_translator;
    QString m_language;  ///< The program's language before
    bool m_loaded = false;
};

/// Keeps the recent books of the test run as they were
class RecentBooksGuard {
public:
    RecentBooksGuard() : m_saved(core::RecentBooksManager::getInstance().getRecentFiles()) {
        core::RecentBooksManager::getInstance().clearRecentFiles();
    }
    ~RecentBooksGuard() {
        auto& recent = core::RecentBooksManager::getInstance();
        recent.clearRecentFiles();
        for (const QString& path : std::views::reverse(std::as_const(m_saved))) {
            recent.addRecentFile(path);
        }
    }
    RecentBooksGuard(const RecentBooksGuard&) = delete;
    RecentBooksGuard& operator=(const RecentBooksGuard&) = delete;
    RecentBooksGuard(RecentBooksGuard&&) = delete;
    RecentBooksGuard& operator=(RecentBooksGuard&&) = delete;

private:
    QStringList m_saved;
};

/// The access keys a text marks: an '&' before a character ("&&" is an ampersand)
int accessKeyMarks(const QString& text) {
    int marks = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != QLatin1Char('&')) {
            continue;
        }
        if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
            ++i;
        } else {
            ++marks;
        }
    }
    return marks;
}

/// What is wrong with the access key of an item of a menu with the text @p text: an empty text
/// when nothing. @p keylessLabels: the labels of the items without one; @p owners: the access
/// keys of the items of the menu so far, each with its item, which gets the item's
QString accessKeyProblem(const QString& text, const QStringList& keylessLabels,
                         QHash<QChar, QString>& owners) {
    const QChar key = accessKeyOf(text);
    if (keylessLabels.contains(withoutAccessKey(text.section(QLatin1Char('\t'), 0, 0)))) {
        return accessKeyMarks(text) != 0
                   ? QStringLiteral("an access key it should not have (") + text + QLatin1Char(')')
                   : QString();
    }
    if (accessKeyMarks(text) != 1 || key.isNull()) {
        return QStringLiteral("not one access key (") + text + QLatin1Char(')');
    }
    if (key.unicode() >= 0x80 || !key.isLetterOrNumber()) {
        return QStringLiteral("not a Latin letter or digit (") + text + QLatin1Char(')');
    }
    if (owners.contains(key)) {
        return QString(key) + QStringLiteral(" also in ") + owners.value(key);
    }
    owners.insert(key, withoutAccessKey(text));
    return {};
}

/// What is wrong with the access keys of the items of a menu, and of its submenus: an item
/// without one or with more than one, a key that is no Latin letter or digit, a key another
/// item of the menu has. The items @p keyless (their menu texts) have none, with a key or
/// without: the lines that only tell something, and the words of a dictionary or of a grammar
/// server where the menu shows them as they are
void collectProblems(const QList<test::MenuItem>& items, const QString& where,
                     const QStringList& keyless, QStringList& problems) {
    QStringList keylessLabels;
    for (const QString& text : keyless) {
        keylessLabels << withoutAccessKey(text);
    }
    // The menus still to look at, each with where it is: the menu, then its submenus
    QList<QPair<QString, const QList<test::MenuItem>*>> menus{{where, &items}};
    while (!menus.isEmpty()) {
        const auto [menuWhere, menu] = menus.takeLast();
        QHash<QChar, QString> owners;
        for (const test::MenuItem& item : *menu) {
            if (item.separator || item.widget) {
                continue;
            }
            const QString name = menuWhere + QStringLiteral(" › ") + withoutAccessKey(item.text);
            if (const QString problem = accessKeyProblem(item.text, keylessLabels, owners);
                !problem.isEmpty()) {
                problems << name + QStringLiteral(": ") + problem;
            }
            menus.append({name, &item.items});
        }
    }
}

/// Paste Special under Paste, with its five forms (test of 22.11)
constexpr int PASTE_SPECIAL = 1 + 5;

/// The items of a menu and of its submenus
int itemCount(const QList<test::MenuItem>& items) {
    int count = 0;
    // The menus still to count
    QList<const QList<test::MenuItem>*> menus{&items};
    while (!menus.isEmpty()) {
        for (const test::MenuItem& item : *menus.takeLast()) {
            if (!item.separator) {
                ++count;
                menus.append(&item.items);
            }
        }
    }
    return count;
}

/// The texts of the items of a menu
QStringList textsOf(const QMenu& menu) {
    QStringList texts;
    for (const QAction* item : menu.actions()) {
        if (!item->isSeparator()) {
            texts << item->text();
        }
    }
    return texts;
}

/// The labels of the items of a menu: their texts without the keys after a tab
QStringList labelsOf(const QList<test::MenuItem>& items) {
    QStringList labels;
    for (const test::MenuItem& item : items) {
        if (!item.separator) {
            labels << item.text.section(QLatin1Char('\t'), 0, 0);
        }
    }
    return labels;
}

/// The labels of the submenu Suggestions of the menu of a misspelled word (empty: none)
QStringList suggestionsOf(const QList<test::MenuItem>& items) {
    const QString title = withoutAccessKey(
        QCoreApplication::translate("kalahari::editor::BookEditor", "&Suggestions"));
    for (const test::MenuItem& item : items) {
        if (withoutAccessKey(item.text) == title) {
            return labelsOf(item.items);
        }
    }
    return {};
}

/// A file of a recent book, by its name
QString bookPath(const QString& name) {
    return QDir::temp().absoluteFilePath(name + QStringLiteral(".klh"));
}

/// The main window's menus, as MainWindow makes them, with every item they can have: the
/// recent books, a user's toolbar and the menus of the diagnostic and the dev modes
class Menus {
public:
    Menus() {
        auto& recent = core::RecentBooksManager::getInstance();
        for (int i = 0; i < 9; ++i) {
            recent.addRecentFile(bookPath(QStringLiteral("Book %1").arg(i)));
        }
        recent.addRecentFile(bookPath(QStringLiteral("Tom & Jerry")));

        registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
        CommandRegistry& registry = kalahari::test::commands();
        // Window, as MainWindow registers it
        DocumentWindows::registerCommands(registry, []() -> DocumentWindows* { return nullptr; });
        m_builder.buildMenuBar(registry, &m_window);
        QMenu* fileMenu = m_builder.getMenu("FILE");
        auto* recentBooks = new RecentBooksMenu(kalahari::test::commands(), fileMenu);
        recentBooks->insertInto(fileMenu);

        // Format > Font Color and Highlight Color, with their submenus as the window gives
        // them
        for (const auto& [id, kind] :
             {std::pair{"format.fontColor", ColorMenu::Kind::Text},
              std::pair{"format.highlightColor", ColorMenu::Kind::Highlight}}) {
            registry.getAction(QString::fromLatin1(id))
                ->setMenu(new ColorMenu(kind, {}, &m_window));
        }

        m_toolbars = std::make_unique<ToolbarManager>(kalahari::test::commands(), &m_window);
        m_toolbars->createToolbars();
        m_toolbars->createViewMenuActions(m_builder.getMenu("VIEW"));
        m_userToolbar = m_toolbars->createUserToolbar(QStringLiteral("Tom & Jerry"));

        const auto noTool = [](DiagnosticTool) {};
        fillDiagnosticsMenu(m_window.menuBar()->addMenu(diagnosticsMenuTitle()), true, &m_window,
                            noTool);
        fillDevToolsMenu(m_window.menuBar()->addMenu(devToolsMenuTitle()), &m_window, noTool);
    }

    // The toolbar of the user is kept in the configuration: the next menus would have two
    ~Menus() { m_toolbars->deleteUserToolbar(m_userToolbar); }

    Menus(const Menus&) = delete;
    Menus& operator=(const Menus&) = delete;
    Menus(Menus&&) = delete;
    Menus& operator=(Menus&&) = delete;

    [[nodiscard]] QMenuBar* menuBar() { return m_window.menuBar(); }
    [[nodiscard]] QMenu* menu(const std::string& path) const { return m_builder.getMenu(path); }
    [[nodiscard]] ToolbarManager& toolbars() { return *m_toolbars; }
    [[nodiscard]] const QString& userToolbar() const { return m_userToolbar; }

    /// View > Toolbars
    [[nodiscard]] QMenu* toolbarsMenu() const {
        for (const QAction* item : m_builder.getMenu("VIEW")->actions()) {
            if (item->menu() != nullptr &&
                item->text() == MenuBuilder::menuText("Toolbars")) {
                return item->menu();
            }
        }
        return nullptr;
    }

private:
    QMainWindow m_window;
    MenuBuilder m_builder;
    std::unique_ptr<ToolbarManager> m_toolbars;
    QString m_userToolbar;
};

/// Check every menu of the program in the language installed now
void checkEveryMenu() {
    const RecentBooksGuard guard;
    Menus menus;

    QStringList problems;
    const QList<test::MenuItem> menuBar = test::menuItems(menus.menuBar()->actions());
    collectProblems(menuBar, QStringLiteral("Menu bar"), {}, problems);
    CHECK(itemCount(menuBar) > 150);

    // Book > New Chapter... and Chapter Break as MainWindow names them after the texts of the
    // open book ("&New Story...", "Story Brea&k"): with the name of each kind of the installed
    // types, they keep their keys
    QMenu* bookMenu = menus.menu("BOOK");
    QAction* newText = kalahari::test::commands().getAction(QStringLiteral("book.newChapter"));
    QAction* textBreak =
        kalahari::test::commands().getAction(QStringLiteral("book.chapterBreak"));
    REQUIRE(bookMenu != nullptr);
    REQUIRE(newText != nullptr);
    REQUIRE(textBreak != nullptr);
    const QString commandText = newText->text();
    const QString breakText = textBreak->text();
    CHECK(newTextMenuText({}) == commandText);
    CHECK(textBreakMenuText({}) == breakText);
    core::BookTypeRegistry types;
    types.load({QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    const QList<core::KindRef> kinds = types.allKinds();
    CHECK(kinds.size() > 20);
    for (const core::KindRef& kind : kinds) {
        newText->setText(newTextMenuText(kind));
        textBreak->setText(textBreakMenuText(kind));
        INFO(newText->text().toStdString() + " / " + textBreak->text().toStdString());
        CHECK(accessKeyOf(newText->text()) == accessKeyOf(commandText));
        CHECK(accessKeyOf(textBreak->text()) == accessKeyOf(breakText));
        collectProblems(test::menuItems(bookMenu->actions()),
                        QStringLiteral("Book with ") + kind.reference(), {}, problems);
    }
    newText->setText(commandText);
    textBreak->setText(breakText);

    // Alt with a letter opens a menu: Settings > Keyboard Shortcuts keeps those for them
    for (const QAction* menu : menus.menuBar()->actions()) {
        INFO(menu->text().toStdString());
        CHECK(accessKeyOf(menu->text()).isLetter());
    }

    // The context menu of the toolbars
    QMenu toolbarMenu;
    menus.toolbars().fillContextMenu(&toolbarMenu);
    const QList<test::MenuItem> toolbarItems = test::menuItems(toolbarMenu.actions());
    collectProblems(toolbarItems, QStringLiteral("Toolbars' context menu"), {}, problems);
    CHECK(itemCount(toolbarItems) > 10);

    // The menu of the kinds of annotations, and the menus of the cards of each kind
    QMenu addMenu;
    AnnotationsCoordinator::fillAddMenu(&addMenu);
    const QList<test::MenuItem> addItems = test::menuItems(addMenu.actions());
    collectProblems(addItems, QStringLiteral("Add Annotation"), {}, problems);
    CHECK(itemCount(addItems) == 3);
    for (const editor::AnnotationKind kind : {editor::AnnotationKind::Comment,
                                              editor::AnnotationKind::Todo,
                                              editor::AnnotationKind::Note}) {
        for (const bool done : {false, true}) {
            AnnotationEntry entry;
            entry.annotation.id = QStringLiteral("a");
            entry.annotation.kind = kind;
            entry.annotation.done = done;
            entry.annotation.text = QStringLiteral("Text");
            AnnotationCard card;
            card.setEntry(entry);
            QMenu cardMenu;
            card.fillMenu(&cardMenu);
            const QList<test::MenuItem> cardItems = test::menuItems(cardMenu.actions());
            collectProblems(cardItems, QStringLiteral("Annotation card"), {}, problems);
            CHECK(itemCount(cardItems) >= 2);
        }
    }

    for (const QString& problem : problems) {
        FAIL_CHECK(problem.toStdString());
    }
}

// -----------------------------------------------------------------------------
// Context menus
// -----------------------------------------------------------------------------

/// The context of the book editor's words in the translations
constexpr const char* BOOK_EDITOR = "kalahari::editor::BookEditor";

/// The menus as Windows and Linux show them while it lives: with the filter the program gives
/// the application there (WidgetKeys). It gives the items of Qt's fields the access keys of
/// Windows, and an item of a menu's own without one a free one as the menu shows
class ShownMenus {
public:
    ShownMenus() { QCoreApplication::instance()->installEventFilter(&m_keys); }
    ~ShownMenus() { QCoreApplication::instance()->removeEventFilter(&m_keys); }
    ShownMenus(const ShownMenus&) = delete;
    ShownMenus& operator=(const ShownMenus&) = delete;
    ShownMenus(ShownMenus&&) = delete;
    ShownMenus& operator=(ShownMenus&&) = delete;

private:
    WidgetKeys m_keys{ShortcutPlatform::Windows};
};

/// The context menu a widget opens for an event at a place of it, read as it is about to
/// show; the menu belongs to @p owner, the parent Qt or the program gives it
QList<test::MenuItem> contextMenu(QWidget* widget, QWidget* owner, const QPoint& place,
                                  QContextMenuEvent::Reason reason = QContextMenuEvent::Mouse) {
    INFO("The context menu of a " << widget->metaObject()->className());
    const test::ContextMenuReader reader(owner);
    QContextMenuEvent event(reason, place, widget->mapToGlobal(place));
    QCoreApplication::sendEvent(widget, &event);
    // A menu Qt opens with popup() is open until the events run
    CHECK(test::waitUntil([] { return QApplication::activePopupWidget() == nullptr; }));
    REQUIRE(reader.menusRead() == 1);
    return reader.items();
}

/// The context menu of a field as the menu key opens it
QList<test::MenuItem> fieldMenu(QWidget* field, QWidget* owner) {
    return contextMenu(field, owner, QPoint(5, 5), QContextMenuEvent::Keyboard);
}

/// The kinds of cards of Create Card as the texts of a book offer them (CardNamesCoordinator):
/// their names, with keys free among them
QList<editor::BookEditor::CardKindChoice> cardKindChoices() {
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    QStringList kindNames;
    for (const char* id : {"character", "location", "item"}) {
        const core::KindRef kind = core::ProjectManager::installedBookTypes().findKind(
            QStringLiteral("kalahari.base"), QLatin1String(id));
        REQUIRE(kind);
        kindNames << kind.kind->name.text(programLanguage());
    }
    QSet<QChar> usedKeys;
    QList<editor::BookEditor::CardKindChoice> choices;
    for (const QString& kindText : withFreeAccessKeys(kindNames, usedKeys)) {
        choices.append(
            {.kind = QString(), .text = kindText + QStringLiteral("..."), .icon = QIcon()});
    }
    return choices;
}

/// A sentence with a misspelled word ("chaptre", 4 to 11) and a grammar issue ("cta", 24 to 27)
QString sentence() {
    return QStringLiteral("The chaptre one and the cta sat.");
}

/// The place of a character of the editor's paragraph, for a click
QPoint placeOf(editor::BookEditor& editor, int offset) {
    editor.setCursorPosition({.paragraph = 0, .offset = offset});
    return editor.inputMethodQuery(Qt::ImCursorRectangle).toRect().center();
}

/// Talks to localhost directly, whatever proxy the environment sets (asking for the current
/// one would start libproxy, which leaks a few bytes the leak sanitizer reports)
struct NoProxy {
    NoProxy() { QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy); }
    ~NoProxy() { QNetworkProxy::setApplicationProxy(QNetworkProxy()); }
    NoProxy(const NoProxy&) = delete;
    NoProxy& operator=(const NoProxy&) = delete;
    NoProxy(NoProxy&&) = delete;
    NoProxy& operator=(NoProxy&&) = delete;
};

/// A LanguageTool server on localhost that finds one issue in the sentence: "cta", with two
/// words to put in its place and an explanation besides its short message
class FakeLanguageTool {
public:
    FakeLanguageTool() {
        REQUIRE(m_server.listen(QHostAddress::LocalHost));
        QObject::connect(&m_server, &QTcpServer::newConnection, [this]() {
            while (QTcpSocket* socket = m_server.nextPendingConnection()) {
                auto request = std::make_shared<QByteArray>();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, request]() {
                    *request += socket->readAll();
                    if (cameWhole(*request)) {
                        answer(socket);
                    }
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket,
                                 &QObject::deleteLater);
            }
        });
    }

    [[nodiscard]] QString url() const {
        return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
    }

private:
    /// Whether a request came whole: its headers and the form of the length they give
    static bool cameWhole(const QByteArray& request) {
        const qsizetype headerEnd = request.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            return false;
        }
        const QByteArray headers = request.left(headerEnd).toLower();
        const QByteArray lengthKey = "content-length:";
        const qsizetype keyAt = headers.indexOf(lengthKey);
        if (keyAt < 0) {
            return true;
        }
        const qsizetype valueAt = keyAt + lengthKey.size();
        const qsizetype lineEnd = headers.indexOf("\r\n", valueAt);
        const int length =
            headers.mid(valueAt, lineEnd < 0 ? -1 : lineEnd - valueAt).trimmed().toInt();
        return request.size() >= headerEnd + 4 + length;
    }

    static void answer(QTcpSocket* socket) {
        const QByteArray json =
            R"({"matches":[{"message":"The letters seem to be in the wrong order.",)"
            R"("shortMessage":"Typo","offset":24,"length":3,)"
            R"("replacements":[{"value":"cat"},{"value":"act"}],)"
            R"("context":{"text":"The chaptre one and the cta sat.","offset":24,"length":3},)"
            R"("rule":{"id":"TEST_RULE","category":{"id":"GRAMMAR","name":"Grammar"}}}]})";
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " +
                      QByteArray::number(json.size()) + "\r\nConnection: close\r\n\r\n" + json);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
};

/// The context menu of a selection in a paragraph linked with materials and with a card, with
/// the commands of the cards (CardsInTextCoordinator): each item has its own key, the commands
/// keep theirs. @p booked: a text with the kinds of cards and a selection. @p shown: as Windows
/// and Linux show them
void checkCardMenus(editor::BookEditor& booked, bool shown, QStringList& problems) {
    auto& registry = kalahari::test::commands();
    QAction* open = registry.getAction(QStringLiteral("book.openCardAtCursor"));
    REQUIRE(open != nullptr);
    const bool openEnabled = open->isEnabled();
    open->setEnabled(true);
    booked.setContextMenuCardActions(
        {.link = registry.getAction(QStringLiteral("book.linkParagraphCard")), .open = open});
    booked.setParagraphMarks({editor::ParagraphMark{.paragraph = 0,
                                                    .ids = {QStringLiteral("m1")},
                                                    .titles = {QStringLiteral("Map")}},
                              editor::ParagraphMark{.paragraph = 0,
                                                    .ids = {QStringLiteral("c1")},
                                                    .titles = {QStringLiteral("Anna")},
                                                    .icon = QStringLiteral("character")}},
                             QIcon(), editor::ParagraphMarkKind::Materials,
                             {{QStringLiteral("character"), QIcon()}});
    const QList<test::MenuItem> items =
        contextMenu(&booked, &booked, QPoint(5, 5), QContextMenuEvent::Keyboard);
    // The titles of a material and of a card are names the menu shows as they are: as Windows
    // and Linux show them, with a free key
    const QStringList keyless =
        shown ? QStringList() : QStringList{QStringLiteral("Map"), QStringLiteral("Anna")};
    collectProblems(items, QStringLiteral("Selection in a paragraph with linked cards"), keyless,
                    problems);
    // and Link Paragraph with Card..., Open Card at Cursor, Linked Materials > Map and
    // Linked Cards > Anna
    CHECK(itemCount(items) == 1 + 3 + 8 + 2 + 2 + 2 + PASTE_SPECIAL);
    CHECK(labelsOf(items).contains(registry.getAction(
              QStringLiteral("book.linkParagraphCard"))->text()));
    CHECK(labelsOf(items).contains(open->text()));
    // Paste Special takes its key: the program gives it another one
    const QString linkedCards = QCoreApplication::translate(BOOK_EDITOR, "Linked Card&s");
    CHECK(std::ranges::any_of(labelsOf(items), [&linkedCards](const QString& label) {
        return QString(label).remove(QLatin1Char('&')) == QString(linkedCards).remove(QLatin1Char('&'));
    }));
    booked.setContextMenuCardActions({});
    booked.setParagraphMarks({}, QIcon());
    open->setEnabled(openEnabled);
}

/// The commands of the Edit menu that the editor panel gives the text's menu, with the
/// submenu Paste Special
editor::BookEditor::ContextMenuEditActions editActions(gui::CommandRegistry& registry) {
    return {.cut = registry.getAction(QStringLiteral("edit.cut")),
            .copy = registry.getAction(QStringLiteral("edit.copy")),
            .paste = registry.getAction(QStringLiteral("edit.paste")),
            .selectAll = registry.getAction(QStringLiteral("edit.selectAll")),
            .link = nullptr,
            .cutToClippings = nullptr,
            .insertClipping = nullptr,
            .pasteSpecial = [](QMenu& submenu, editor::BookEditor& text) {
                gui::dialogs::PasteSpecialDialog::fillMenu(submenu, text);
            }};
}

/// The context menus of a book's text: the usual one, without a selection and with one, in
/// both color modes; that of a misspelled word, with the words of the dictionary and without
/// a dictionary, and with the book's dictionary; that of a departure from a rule of the book;
/// that of a grammar issue. @p shown: as Windows and Linux show them, where the words have
/// keys too
void checkTextMenus(bool shown, QStringList& problems) {
    auto& registry = kalahari::test::commands();
    editor::BookEditor editor;
    test::resizeWidget(editor, QSize(600, 400));
    editor.fromKml(test::kmlOf({sentence()}));
    // The commands the program gives the text's menu: those of the Edit menu (EditorPanel)
    // and the annotations (AnnotationsCoordinator)
    editor.setContextMenuEditActions(editActions(registry));
    editor.setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                  registry.getAction(QStringLiteral("insert.todo")),
                                  registry.getAction(QStringLiteral("insert.note"))});

    for (const editor::EditorColorMode mode :
         {editor::EditorColorMode::Light, editor::EditorColorMode::Dark}) {
        editor.setEditorColorMode(mode);
        editor.clearSelection();
        const QPoint inText = placeOf(editor, 1);
        QList<test::MenuItem> items = contextMenu(&editor, &editor, inText);
        collectProblems(items, QStringLiteral("Text"), {}, problems);
        // Paste, Select All, the three annotations, the color mode
        CHECK(itemCount(items) == 6 + PASTE_SPECIAL);

        // A click in the selection keeps it
        editor.selectAll();
        items = contextMenu(&editor, &editor, inText);
        collectProblems(items, QStringLiteral("Selected text"), {}, problems);
        CHECK(itemCount(items) == 8 + PASTE_SPECIAL);  // also Cut and Copy
    }
    editor.clearSelection();

    // A list item: its numbering, its level and Bullets and Numbering on top of the usual menu
    editor.fromKml(QStringLiteral("<kml><ol><li>") + sentence() + QStringLiteral("</li></ol></kml>"));
    const QList<test::MenuItem> listMenu = contextMenu(&editor, &editor, placeOf(editor, 1));
    collectProblems(listMenu, QStringLiteral("List item"), {}, problems);
    CHECK(itemCount(listMenu) == 6 + 6 + PASTE_SPECIAL);

    // A link: Edit, Open, Copy and Remove Hyperlink on top of the usual menu
    editor.fromKml(QStringLiteral("<kml><p><a href=\"https://example.com\">") + sentence() +
                   QStringLiteral("</a></p></kml>"));
    const QList<test::MenuItem> linkMenu = contextMenu(&editor, &editor, placeOf(editor, 1));
    collectProblems(linkMenu, QStringLiteral("Link"), {}, problems);
    CHECK(itemCount(linkMenu) == 6 + 4 + PASTE_SPECIAL);

    // A note's number: Edit, Convert and Delete on top of the usual menu
    for (const QString& kind : {QStringLiteral("footnote"), QStringLiteral("endnote")}) {
        editor.fromKml(QStringLiteral("<kml><p>The<%1 id=\"f1\">A note</%1> ").arg(kind) +
                       sentence() + QStringLiteral("</p></kml>"));
        const QRectF after = editor.placeRect(4, true);  // the number is the fourth character
        const QList<test::MenuItem> noteMenu = contextMenu(
            &editor, &editor, QPoint(qRound(after.left()) - 2, qRound(after.center().y())));
        collectProblems(noteMenu, QStringLiteral("Note"), {}, problems);
        CHECK(itemCount(noteMenu) == 6 + 3 + PASTE_SPECIAL);
    }

    // A field: Edit Field... and Convert to Text on top of the usual menu
    editor.fromKml(QStringLiteral("<kml><p>The<field type=\"page\"/> ") + sentence() +
                   QStringLiteral("</p></kml>"));
    const QRectF afterField = editor.placeRect(4, true);  // the field is the fourth character
    const QList<test::MenuItem> fieldMenu = contextMenu(
        &editor, &editor, QPoint(qRound(afterField.left()) - 2, qRound(afterField.center().y())));
    collectProblems(fieldMenu, QStringLiteral("Field"), {}, problems);
    CHECK(itemCount(fieldMenu) == 6 + 2 + PASTE_SPECIAL);

    // An image, selected by the click: Image Properties..., Add Caption, Change Image...,
    // Original Size and Save as Image... (the windows the editor panel gives) on top of the
    // menu of selected text
    {
        editor::BookEditor pictured;
        test::resizeWidget(pictured, QSize(600, 400));
        pictured.fromKml(QStringLiteral("<kml><p>One <img src=\"images/map.png\" width=\"3cm\"/> "
                                        "two</p></kml>"));
        pictured.setContextMenuEditActions(editActions(registry));
        pictured.setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                        registry.getAction(QStringLiteral("insert.todo")),
                                        registry.getAction(QStringLiteral("insert.note"))});
        QObject::connect(&pictured, &editor::BookEditor::imagePropertiesAsked, [](int, int) {});
        QObject::connect(&pictured, &editor::BookEditor::imageFileAsked, [](int) {});
        QObject::connect(&pictured, &editor::BookEditor::imageSaveAsked, [](int) {});
        const std::optional<QRectF> image = pictured.imageRect(4);
        REQUIRE(image);
        const QList<test::MenuItem> imageMenu =
            contextMenu(&pictured, &pictured, image->center().toPoint());
        collectProblems(imageMenu, QStringLiteral("Image"), {}, problems);
        CHECK(itemCount(imageMenu) == 8 + 5 + PASTE_SPECIAL);

        // With the commands of the Image menu, as the editor panel gives them: Image
        // Properties..., Insert Caption..., Alternative Text..., Wrap Text, Rotate and Filter
        // with their items, Crop, Original Size, Change Image..., Save as Image...
        const auto actions = [&registry](std::initializer_list<const char*> ids) {
            QList<QAction*> list;
            for (const char* id : ids) {
                QAction* action = id != nullptr ? registry.getAction(QString::fromLatin1(id)) : nullptr;
                CHECK((action != nullptr || id == nullptr));
                list << action;
            }
            return list;
        };
        pictured.setContextMenuImageActions(
            {.top = actions({"image.properties", "image.addCaption", "image.altText"}),
             .rotate = actions({"image.rotateRight", "image.rotateLeft", "image.flipHorizontal",
                                "image.flipVertical", nullptr, "image.rotateOptions"}),
             .filter = actions({"image.filterNone", "image.filterGrayscale", "image.filterSepia",
                                "image.filterBlackWhite", "image.filterWash", nullptr,
                                "image.filterAll", "image.colorOptions"}),
             .bottom = actions(
                 {"image.crop", "image.originalSize", nullptr, "image.change", "image.saveAs"}),
             .wrap = actions({"image.wrapInline", nullptr, "image.wrapSquareLeft",
                              "image.wrapSquareRight", "image.wrapTopBottom"})});
        const QList<test::MenuItem> commandsMenu =
            contextMenu(&pictured, &pictured, image->center().toPoint());
        collectProblems(commandsMenu, QStringLiteral("Image with commands"), {}, problems);
        CHECK(itemCount(commandsMenu) == 8 + (3 + (1 + 4) + (1 + 5) + (1 + 7) + 4) + PASTE_SPECIAL);
    }

    // A cell of a table: Insert, Delete and Select, and the commands of the Table menu the
    // editor panel gives, on top of the usual menu
    const auto actions = [&registry](std::initializer_list<const char*> ids) {
        QList<QAction*> list;
        for (const char* id : ids) {
            list << (id != nullptr ? registry.getAction(QString::fromLatin1(id)) : nullptr);
        }
        return list;
    };
    editor::BookEditor::ContextMenuTableActions tableActions;
    tableActions.insert = actions({"table.insertRowsAbove", "table.insertRowsBelow",
                                   "table.insertColumnsLeft", "table.insertColumnsRight"});
    tableActions.remove = actions({"table.deleteRows", "table.deleteColumns", "table.deleteTable"});
    tableActions.select = actions({"table.selectCell", "table.selectRow", "table.selectColumn",
                                   "table.selectTable"});
    tableActions.commands = actions({"table.mergeCells", "table.splitCells", nullptr,
                                     "table.distributeRows", "table.distributeColumns", nullptr,
                                     "table.sort", "table.properties"});
    for (const QList<QAction*>* list : {&tableActions.insert, &tableActions.remove,
                                        &tableActions.select, &tableActions.commands}) {
        for (const QAction* action : *list) {
            CHECK((action != nullptr || list == &tableActions.commands));
        }
    }
    editor.setContextMenuTableActions(tableActions);
    editor.fromKml(QStringLiteral("<kml><table><tr><td><p>") + sentence() +
                   QStringLiteral("</p></td><td><p>Two</p></td></tr></table></kml>"));
    editor.setCursorPosition({.paragraph = 1, .offset = 1});
    REQUIRE(editor.isInTable());
    const QList<test::MenuItem> cellMenu = contextMenu(
        &editor, &editor, editor.inputMethodQuery(Qt::ImCursorRectangle).toRect().center());
    collectProblems(cellMenu, QStringLiteral("Table cell"), {}, problems);
    CHECK(itemCount(cellMenu) == 6 + (3 + 4 + 3 + 4) + 6 + PASTE_SPECIAL);
    editor.setContextMenuTableActions({});
    editor.fromKml(test::kmlOf({sentence()}));

    // The annotation at the click on top of the usual menu: a line with its kind and the start
    // of its text, without a key, then its commands; with the cards under the paragraphs also
    // Collapse, and the menu of its card
    for (const bool cards : {false, true}) {
        editor::BookEditor annotated;
        test::resizeWidget(annotated, QSize(600, 400));
        annotated.fromKml(QStringLiteral(
            "<kml><annotations><annotation id=\"a1\" kind=\"todo\">Check the date</annotation>"
            "</annotations><p>One <anchor ref=\"a1\">two</anchor> three</p></kml>"));
        annotated.setContextMenuEditActions(editActions(registry));
        annotated.setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                         registry.getAction(QStringLiteral("insert.todo")),
                                         registry.getAction(QStringLiteral("insert.note"))});
        editor::EditorAppearance appearance = annotated.appearance();
        appearance.annotationCards.show = cards;
        annotated.setAppearance(appearance);
        const QString label =
            editor::AnnotationCards::kindTitle(editor::AnnotationKind::Todo) +
            QStringLiteral(": ") + QLocale().quoteString(QStringLiteral("Check the date"));
        const QString where = cards ? QStringLiteral("Annotation in the text, with cards")
                                    : QStringLiteral("Annotation in the text");
        QList<test::MenuItem> items = contextMenu(&annotated, &annotated, placeOf(annotated, 5));
        collectProblems(items, where, {label}, problems);
        CHECK(labelsOf(items).contains(label));
        // Edit, (Collapse,) Mark as Done, Remove, then the usual menu
        CHECK(itemCount(items) == (cards ? 5 : 4) + 6 + PASTE_SPECIAL);

        if (cards) {
            const QRectF card = annotated.annotationCardRect(QStringLiteral("a1"));
            REQUIRE_FALSE(card.isEmpty());
            items = contextMenu(&annotated, &annotated,
                                QPointF(card.center().x(), card.bottom() - 4.0).toPoint());
            collectProblems(items, QStringLiteral("Annotation card under a paragraph"), {},
                            problems);
            CHECK(itemCount(items) == 5);  // and Card Appearance and Colors
        }

        // A comment in a paragraph with linked materials (Mark as Resolved and Linked
        // Materials have the same key) and a clipping cut from it: each item has its own key,
        // the commands of the window keep theirs
        annotated.fromKml(QStringLiteral(
            "<kml><annotations><annotation id=\"c1\" kind=\"comment\">Check it</annotation>"
            "</annotations><p>One <anchor ref=\"c1\">two</anchor> three</p></kml>"));
        annotated.setParagraphMarks({editor::ParagraphMark{.paragraph = 0,
                                                           .ids = {QStringLiteral("m1")},
                                                           .titles = {QStringLiteral("Map")}}},
                                    QIcon());
        annotated.setParagraphMarks(
            {editor::ParagraphMark{.paragraph = 0,
                                   .ids = {QStringLiteral("k1")},
                                   .titles = {QStringLiteral("\"Two\" (1 word, today, 7:42)")},
                                   .kind = editor::ParagraphMarkKind::Clippings}},
            QIcon(), editor::ParagraphMarkKind::Clippings);
        const QString comment =
            editor::AnnotationCards::kindTitle(editor::AnnotationKind::Comment) +
            QStringLiteral(": ") + QLocale().quoteString(QStringLiteral("Check it"));
        items = contextMenu(&annotated, &annotated, placeOf(annotated, 5));
        // The title of a material is a name the menu shows as it is: as Windows and Linux
        // show it, with a free key
        const QStringList keyless = shown ? QStringList{comment}
                                          : QStringList{comment, QStringLiteral("Map")};
        collectProblems(items, where + QStringLiteral(", with linked materials"), keyless,
                        problems);
        // and Linked Materials > Map, Clippings From Here > Show Clipping, Restore Here
        CHECK(itemCount(items) == (cards ? 5 : 4) + 6 + 2 + 3 + PASTE_SPECIAL);
        const QString paste = registry.getAction(QStringLiteral("edit.paste"))->text();
        CHECK(std::ranges::any_of(items, [&paste](const test::MenuItem& item) {
            return item.text == paste;
        }));
    }

    // The words for a misspelled one, from the dictionary, on top of the usual menu; the
    // editor checks its text as it shows
    editor::SpellCheckService spelling;
    REQUIRE(spelling.loadDictionary(QStringLiteral("en_US")));
    const auto checked = [](const editor::BookEditor& checkedEditor) {
        return test::waitUntil([&checkedEditor] { return !checkedEditor.isSpellCheckPending(); },
                               test::DICTIONARY_WAIT_MS);
    };
    editor.setSpellCheckService(&spelling);
    editor.show();
    REQUIRE(checked(editor));
    const QStringList words = spelling.suggestions(QStringLiteral("chaptre"), 5);
    REQUIRE(words.contains(QStringLiteral("chapter")));
    QStringList wordTexts;
    for (const QString& word : words) {
        wordTexts << literalMenuText(word);
    }
    QList<test::MenuItem> items = contextMenu(&editor, &editor, placeOf(editor, 6));
    collectProblems(items, QStringLiteral("Misspelled word"), shown ? QStringList() : wordTexts,
                    problems);
    // Suggestions with the words, Ignore All, Add to Your Words, then the usual menu
    CHECK(itemCount(items) == 1 + words.size() + 2 + 6 + PASTE_SPECIAL);

    // A word the dictionary has nothing like: the menu says there are none
    editor::BookEditor unknownWord;
    test::resizeWidget(unknownWord, QSize(600, 400));
    unknownWord.fromKml(test::kmlOf({QStringLiteral("The qxzvwk one.")}));
    unknownWord.setSpellCheckService(&spelling);
    unknownWord.show();
    REQUIRE(checked(unknownWord));
    REQUIRE(spelling.suggestions(QStringLiteral("qxzvwk"), 5).isEmpty());
    const QString none = QCoreApplication::translate(BOOK_EDITOR, "(No suggestions)");
    items = contextMenu(&unknownWord, &unknownWord, placeOf(unknownWord, 6));
    collectProblems(items, QStringLiteral("Misspelled word without suggestions"), {none},
                    problems);
    CHECK(suggestionsOf(items) == QStringList{none});

    // With the book's dictionary: the word can go to it as well; a word that departs from a
    // rule of the book has the rule's menu, whose rule and note are lines that only tell
    {
        core::BookDictionary dictionary;
        core::SpellingRule rule;
        rule.right = QStringLiteral("e-mail");
        rule.wrong = {QStringLiteral("email")};
        rule.allForms = false;
        rule.note = QStringLiteral("As the publisher writes it.");
        REQUIRE_FALSE(dictionary.putRule(rule).isEmpty());
        editor::BookEditor booked;
        test::resizeWidget(booked, QSize(600, 400));
        booked.fromKml(test::kmlOf({QStringLiteral("The chaptre of an email.")}));
        booked.setContextMenuEditActions(editActions(registry));
        booked.setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                      registry.getAction(QStringLiteral("insert.todo")),
                                      registry.getAction(QStringLiteral("insert.note"))});
        booked.setSpellCheckService(&spelling);
        booked.setBookDictionary(&dictionary, true);
        booked.setCardKinds(cardKindChoices());
        booked.show();
        REQUIRE(checked(booked));
        items = contextMenu(&booked, &booked, placeOf(booked, 6));
        collectProblems(items, QStringLiteral("Misspelled word, with the book's dictionary"),
                        shown ? QStringList() : wordTexts, problems);
        // Suggestions with the words, Ignore All, Add to Book Dictionary, Add to Your Words,
        // Add Name..., Create Card with its kinds, then the usual menu
        CHECK(itemCount(items) == 1 + words.size() + 4 + 1 + 3 + 6 + PASTE_SPECIAL);

        // A selection of right words: Create Card on top of the usual menu
        booked.setCursorPosition({.paragraph = 0, .offset = 17});
        booked.setSelection({.start = {.paragraph = 0, .offset = 12},
                             .end = {.paragraph = 0, .offset = 17}});  // "of an"
        items = contextMenu(&booked, &booked, QPoint(5, 5), QContextMenuEvent::Keyboard);
        collectProblems(items, QStringLiteral("Selection, with the kinds of cards"), {},
                        problems);
        // and the usual menu of a selection, with Switch to Light Mode or Dark Mode
        CHECK(itemCount(items) == 1 + 3 + 8 + PASTE_SPECIAL);
        CHECK(labelsOf(items).first() ==
              QCoreApplication::translate(BOOK_EDITOR, "C&reate Card"));

        checkCardMenus(booked, shown, problems);

        QStringList told = {QCoreApplication::translate(BOOK_EDITOR, "Book rule: write %1")
                                .arg(QLocale().quoteString(rule.right)),
                            rule.note};
        if (!shown) {
            told << rule.right;
        }
        items = contextMenu(&booked, &booked, placeOf(booked, 20));  // in "email"
        collectProblems(items, QStringLiteral("Departure from a rule of the book"), told,
                        problems);
        CHECK(labelsOf(items).contains(told.first()));
        // the rule's form and its two lines, Ignore All, Edit Rule..., Remove Rule, then the
        // usual menu
        CHECK(itemCount(items) == 3 + 3 + 6 + PASTE_SPECIAL);
    }

    // A misspelled word of a note's text: its words and the note's items on top of the usual
    // menu
    for (const QString& kind : {QStringLiteral("footnote"), QStringLiteral("endnote")}) {
        editor::BookEditor noted;
        test::resizeWidget(noted, QSize(600, 400));
        noted.fromKml(QStringLiteral("<kml><p>The<%1 id=\"f1\">A chaptre note</%1> one.</p>"
                                     "</kml>")
                          .arg(kind));
        noted.setSpellCheckService(&spelling);
        noted.show();
        REQUIRE(checked(noted));
        std::optional<QPoint> word;  // over "chaptre" (2 to 9 in the note's text)
        const QRect note = noted.noteRect(QStringLiteral("f1")).toAlignedRect();
        for (int y = note.top(); y <= note.bottom() && !word; y += 2) {
            for (int x = note.left(); x <= note.right() && !word; x += 2) {
                const std::optional<editor::NoteRange> place = noted.notePlaceAt(QPointF(x, y));
                if (place && place->start > 2 && place->start < 9) {
                    word = QPoint(x, y);
                }
            }
        }
        REQUIRE(word.has_value());
        items = contextMenu(&noted, &noted, *word);
        collectProblems(items, QStringLiteral("Misspelled word of a ") + kind,
                        shown ? QStringList() : wordTexts, problems);
        const QStringList labels = labelsOf(items);
        CHECK(std::ranges::any_of(labels, [](const QString& label) {
            return withoutAccessKey(label) == QStringLiteral("Add to Your Words (All Books)") ||
                   withoutAccessKey(label) == QStringLiteral("Dodaj do Twoich słów (wszystkie "
                                                             "książki)");
        }));
        CHECK(itemCount(items) >= words.size() + 2 + 3);  // and the note's three
    }

    // Every part at once: a misspelled word with an annotation, in a list item with linked
    // materials. Each item has a key of its own, the commands of the window keep theirs. The
    // word is one the dictionary has nothing like. (A link too would make 18 items of the
    // menu's own for the 17 letters they can have in English: the link has its own case above)
    {
        editor::BookEditor all;
        test::resizeWidget(all, QSize(600, 400));
        all.fromKml(QStringLiteral(
            "<kml><annotations><annotation id=\"c1\" kind=\"comment\">Check it</annotation>"
            "</annotations><ol><li>The <anchor ref=\"c1\">qxzvwk</anchor> one</li></ol>"
            "</kml>"));
        all.setContextMenuEditActions(editActions(registry));
        all.setContextMenuActions({registry.getAction(QStringLiteral("insert.comment")),
                                   registry.getAction(QStringLiteral("insert.todo")),
                                   registry.getAction(QStringLiteral("insert.note"))});
        all.setParagraphMarks({editor::ParagraphMark{.paragraph = 0, .ids = {QStringLiteral("m1")},
                                                     .titles = {QStringLiteral("Map")}}},
                              QIcon());
        all.setSpellCheckService(&spelling);
        all.show();
        REQUIRE(checked(all));
        const QString comment =
            editor::AnnotationCards::kindTitle(editor::AnnotationKind::Comment) +
            QStringLiteral(": ") + QLocale().quoteString(QStringLiteral("Check it"));
        QStringList keyless{comment, none};
        if (!shown) {
            keyless << QStringLiteral("Map");
        }
        items = contextMenu(&all, &all, placeOf(all, 6));
        collectProblems(items, QStringLiteral("Every part"), keyless, problems);
        // Suggestions > (No suggestions), Ignore All, Add to Your Words; the annotation's line
        // and its three; the list's six; the usual menu; Linked Materials > Map
        CHECK(suggestionsOf(items) == QStringList{none});
        CHECK(itemCount(items) == 4 + 4 + 6 + 6 + 2 + PASTE_SPECIAL);
        const QString paste = registry.getAction(QStringLiteral("edit.paste"))->text();
        CHECK(std::ranges::any_of(items, [&paste](const test::MenuItem& item) {
            return item.text == paste;
        }));
    }

    // Spelling goes before grammar: the issue below is a misspelling too
    editor.setSpellCheckService(nullptr);

    // The words for a grammar issue, from the writer's LanguageTool server, on top of the
    // usual menu; the line that tells what is wrong has no key
    const NoProxy noProxy;
    const FakeLanguageTool server;
    editor::GrammarCheckService grammar;
    grammar.setServer(server.url());
    editor.setGrammarCheckService(&grammar);  // checks the text, as in the program
    REQUIRE(test::waitUntil([&editor] { return !editor.isGrammarCheckPending(); }, 20000));
    QStringList told = {QStringLiteral("The letters seem to be in the wrong order.")};
    if (!shown) {
        told << QStringLiteral("cat") << QStringLiteral("act");
    }
    items = contextMenu(&editor, &editor, placeOf(editor, 25));
    collectProblems(items, QStringLiteral("Grammar issue"), told, problems);
    CHECK(labelsOf(items).contains(told.first()));
    // and the two words, Ignore This Rule, then the usual menu
    CHECK(itemCount(items) == 1 + 2 + 1 + 6 + PASTE_SPECIAL);
}

/// The context menus of the Navigator, for every kind of its items: a novel with a part, an
/// element of the back matter, an element that opens in a window of its own and a chapter file
/// that no element has, with its sections shown and hidden, and a file outside the book
void checkNavigatorMenus(QStringList& problems) {
    const QTemporaryDir dir;
    REQUIRE(dir.isValid());
    core::ProjectManager& pm = test::book();
    core::ProjectManager::loadBookTypes(
        {QStringLiteral(KALAHARI_SOURCE_DIR "/resources/booktypes")});
    // A novel starts with a title page and Chapter 1
    REQUIRE(pm.createProject({.parentDir = dir.path(), .title = QStringLiteral("Book"),
                              .author = QStringLiteral("Author"), .language = QStringLiteral("en"),
                              .createSubfolder = false,
                              .typeId = QStringLiteral("kalahari.novel")}));
    const QString part =
        pm.addElement(pm.partKind(), QStringLiteral("Part One"), core::BookPlace::Main);
    REQUIRE_FALSE(part.isEmpty());
    REQUIRE_FALSE(pm.addElement(pm.chapterKindFor(core::BookPlace::Main, part),
                                QStringLiteral("Chapter 2"), core::BookPlace::Main, part)
                      .isEmpty());
    const QString kept = pm.addElement(pm.chapterKindFor(core::BookPlace::Main, part),
                                       QStringLiteral("Chapter 3"), core::BookPlace::Main, part);
    REQUIRE_FALSE(kept.isEmpty());
    REQUIRE(pm.removeElement(kept).has_value());  // its file stays: "Unassigned Files"
    const QList<core::KindRef> backKinds = pm.textKindsFor(core::BookPlace::Back);
    REQUIRE_FALSE(backKinds.isEmpty());
    REQUIRE_FALSE(
        pm.addElement(backKinds.first(), QStringLiteral("Afterword"), core::BookPlace::Back)
            .isEmpty());
    // The program makes no element that opens in a window yet: the book has one, as a book of
    // a later version can
    core::ProjectElement contents;
    contents.id = QStringLiteral("contents");
    contents.kind = *core::KindReference::parse(QStringLiteral("kalahari.base:toc"));
    contents.title = QStringLiteral("Contents");
    REQUIRE(pm.book() != nullptr);
    pm.book()->frontElements.append(contents);
    // The Workshop with a working note and a material, grouped: the groups of their kinds in
    // Materials
    const core::BookTypeRegistry& types = core::ProjectManager::installedBookTypes();
    REQUIRE_FALSE(pm.addElement(types.findKind(QStringLiteral("kalahari.base"),
                                               QStringLiteral("work_note")),
                                QStringLiteral("Ideas"), core::BookPlace::Workshop)
                      .isEmpty());
    const QTemporaryDir files;
    REQUIRE(files.isValid());
    const QString picture = QDir(files.path()).filePath(QStringLiteral("map.png"));
    {
        QFile file(picture);
        REQUIRE(file.open(QIODevice::WriteOnly));
        REQUIRE(file.write("PNG") == 3);
    }
    REQUIRE_FALSE(pm.addMaterial(picture,
                                 types.findKind(QStringLiteral("kalahari.base"),
                                                QStringLiteral("picture")),
                                 QStringLiteral("Map"))
                      .isEmpty());
    REQUIRE(pm.setWorkshopGrouped(true));

    QWidget window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    auto* panel = new NavigatorPanel(kalahari::test::book(), &window);
    NavigatorCoordinator coordinator{kalahari::test::book(),
                                     kalahari::test::commands(),
                                     panel,
                                     new PropertiesPanel(kalahari::test::book(), &window),
                                     new QTabWidget(&window),
                                     new QStatusBar(&window),
                                     &window};
    panel->resize(400, 900);
    window.resize(400, 900);
    window.show();
    coordinator.refreshNavigator();
    panel->addStandaloneFile(QDir::temp().absoluteFilePath(QStringLiteral("notes.txt")));
    auto* tree = panel->findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);

    const auto readMenus = [&](const QString& where) {
        tree->expandAll();
        QSet<QString> kinds;
        for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
            QTreeWidgetItem* item = *it;
            tree->scrollToItem(item);
            const test::ContextMenuReader reader(panel);
            emit tree->customContextMenuRequested(tree->visualItemRect(item).center());
            if (reader.menusRead() == 1) {
                kinds.insert(item->data(0, Qt::UserRole + 1).toString());
                collectProblems(reader.items(), where + item->text(0), {}, problems);
            }
        }
        return kinds;
    };
    CHECK(readMenus(QStringLiteral("Navigator › ")) ==
          QSet<QString>{QStringLiteral("document"), QStringLiteral("book"),
                        QStringLiteral("section_frontmatter"), QStringLiteral("section_body"),
                        QStringLiteral("section_backmatter"), QStringLiteral("text_element"),
                        QStringLiteral("group_element"), QStringLiteral("window_element"),
                        QStringLiteral("workshop"), QStringLiteral("workshop_group"),
                        QStringLiteral("workshop_shelf"), QStringLiteral("workshop_view"),
                        QStringLiteral("unassigned_files"), QStringLiteral("unassigned_file"),
                        QStringLiteral("other_files"), QStringLiteral("standalone_file")});

    // Without sections the book's item adds the elements, also of the front and back matter
    REQUIRE(pm.setSections({false, QString(), {}}));
    coordinator.refreshNavigator();
    const QSet<QString> withoutSections =
        readMenus(QStringLiteral("Navigator without sections › "));
    CHECK(withoutSections.contains(QStringLiteral("book")));
    CHECK(withoutSections.contains(QStringLiteral("window_element")));

    // A series: the menus of its node and of its volumes
    REQUIRE(pm.setSections({true, QString(), {}}));
    core::NewBook volume;
    volume.title = QStringLiteral("Dunes");
    REQUIRE_FALSE(pm.addBook(volume).isEmpty());
    coordinator.refreshNavigator();
    CHECK(readMenus(QStringLiteral("Navigator of a series › ")).contains(QStringLiteral("book")));
    pm.closeProject(false);
}

/// A main window with the program's panels and toolbars, and a toolbar the user made (the
/// commands registered); the user's toolbar goes with the window, so the next window does not
/// read it from the settings and have it twice
struct WindowPanels {
    QMainWindow window;
    DockCoordinator* docks = nullptr;  // owned by the window, as in MainWindow
    std::unique_ptr<ToolbarManager> toolbars;
    QString userToolbar;

    WindowPanels() {
        window.setAttribute(Qt::WA_DontShowOnScreen);
        docks = new DockCoordinator(kalahari::test::book(), kalahari::test::commands(), &window,
                                    &window);
        docks->createDocks();
        toolbars = std::make_unique<ToolbarManager>(kalahari::test::commands(), &window);
        toolbars->createToolbars();
        userToolbar = toolbars->createUserToolbar(QStringLiteral("Tom & Jerry"));
        window.resize(1200, 800);
        window.show();
        QCoreApplication::processEvents();
    }

    // The toolbar of the user is kept in the configuration: the next window would have two
    ~WindowPanels() { toolbars->deleteUserToolbar(userToolbar); }
    WindowPanels(const WindowPanels&) = delete;
    WindowPanels& operator=(const WindowPanels&) = delete;
    WindowPanels(WindowPanels&&) = delete;
    WindowPanels& operator=(WindowPanels&&) = delete;
};

/// The menu of the menu bar and of the panels' titles: Qt's, as MainWindow gives it the keys
void checkPanelsMenu(QStringList& problems) {
    WindowPanels panels;
    const std::unique_ptr<QMenu> qtMenu(panels.window.createPopupMenu());
    REQUIRE(qtMenu != nullptr);
    const std::unique_ptr<QMenu> menu(menuWithAccessKeys(*qtMenu, &panels.window));
    const QList<test::MenuItem> items = test::menuItems(menu->actions());
    collectProblems(items, QStringLiteral("Panels and toolbars"), {}, problems);
    CHECK(itemCount(items) == itemCount(test::menuItems(qtMenu->actions())));
    CHECK(itemCount(items) > 10);
}

/// The context menus of Qt's fields as the menu key opens them: editable and read-only lines
/// and texts, a number, and the link of a label
void checkFieldMenus(QStringList& problems) {
    QLineEdit line(QStringLiteral("Some words"));
    line.setSelection(0, 4);
    collectProblems(fieldMenu(&line, &line), QStringLiteral("Line"), {}, problems);

    QLineEdit emptyLine;
    collectProblems(fieldMenu(&emptyLine, &emptyLine), QStringLiteral("Empty line"), {},
                    problems);

    QLineEdit readOnlyLine(QStringLiteral("Some words"));
    readOnlyLine.setReadOnly(true);
    collectProblems(fieldMenu(&readOnlyLine, &readOnlyLine), QStringLiteral("Read-only line"),
                    {}, problems);

    QSpinBox number;
    auto* numberLine = number.findChild<QLineEdit*>();
    REQUIRE(numberLine != nullptr);
    collectProblems(fieldMenu(&number, numberLine), QStringLiteral("Number"), {}, problems);

    // Qt gives the menu of a text to its viewport
    QTextEdit text(QStringLiteral("Some words"));
    collectProblems(fieldMenu(&text, text.viewport()), QStringLiteral("Text"), {}, problems);

    QPlainTextEdit plainText(QStringLiteral("Some words"));
    collectProblems(fieldMenu(&plainText, plainText.viewport()), QStringLiteral("Plain text"), {},
                    problems);

    QPlainTextEdit readOnlyText(QStringLiteral("Some words"));
    readOnlyText.setReadOnly(true);
    collectProblems(fieldMenu(&readOnlyText, readOnlyText.viewport()),
                    QStringLiteral("Read-only text"), {}, problems);

    // A label has its menu over a link
    QLabel label(QStringLiteral("<a href=\"https://example.com\">The page of the book</a>"));
    label.setTextInteractionFlags(Qt::TextBrowserInteraction);
    label.resize(300, 40);
    collectProblems(contextMenu(&label, &label, QPoint(10, 20)), QStringLiteral("Link"), {},
                    problems);
}

/// Check the context menus in the language installed now: as the program makes them (each
/// item of its own with its key; the words of a dictionary and of a grammar server as they
/// are) or, @p shown, as Windows and Linux show them (every item with a key: those words too,
/// and the items of Qt's fields)
void checkContextMenus(bool shown) {
    std::optional<ShownMenus> filter;
    if (shown) {
        filter.emplace();
    }
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});

    QStringList problems;
    checkTextMenus(shown, problems);
    checkNavigatorMenus(problems);
    checkPanelsMenu(problems);
    if (shown) {
        checkFieldMenus(problems);
    }
    for (const QString& problem : problems) {
        FAIL_CHECK(problem.toStdString());
    }
}

/// The labels of the context menus of a line and of a number, as the menu key opens them
QStringList lineLabels() {
    QLineEdit line(QStringLiteral("Some words"));
    return labelsOf(fieldMenu(&line, &line));
}

QStringList numberLabels() {
    QSpinBox number;
    return labelsOf(fieldMenu(&number, number.findChild<QLineEdit*>()));
}

}  // namespace

TEST_CASE("Menu access keys: one in every item, unique in its menu, in English",
          "[gui][menus][keys]") {
    checkEveryMenu();
}

TEST_CASE("Menu access keys: one in every item, unique in its menu, in Polish",
          "[gui][menus][keys]") {
    const Polish polish;
    REQUIRE(polish.loaded());
    CHECK(MenuBuilder::menuText("FILE") == QStringLiteral("&Plik"));
    checkEveryMenu();
}

TEST_CASE("Menu access keys: one in every item of the context menus, in English",
          "[gui][menus][keys]") {
    SECTION("As the program makes them") {
        checkContextMenus(false);
    }
    SECTION("As Windows and Linux show them") {
        checkContextMenus(true);
    }
}

TEST_CASE("Menu access keys: one in every item of the context menus, in Polish",
          "[gui][menus][keys]") {
    const Polish polish;
    REQUIRE(polish.loaded());
    SECTION("As the program makes them") {
        checkContextMenus(false);
    }
    SECTION("As Windows and Linux show them") {
        checkContextMenus(true);
    }
}

TEST_CASE("Menu access keys: the fields have those of Windows", "[gui][menus][keys]") {
    const ShownMenus shown;

    SECTION("In English, also where Qt's words have none or share one") {
        CHECK(lineLabels() == QStringList{QStringLiteral("&Undo"), QStringLiteral("&Redo"),
                                          QStringLiteral("Cu&t"), QStringLiteral("&Copy"),
                                          QStringLiteral("&Paste"), QStringLiteral("&Delete"),
                                          QStringLiteral("Select &All")});
        CHECK(numberLabels() ==
              QStringList{QStringLiteral("&Undo"), QStringLiteral("&Redo"),
                          QStringLiteral("Cu&t"), QStringLiteral("&Copy"),
                          QStringLiteral("&Paste"), QStringLiteral("&Delete"),
                          QStringLiteral("Select &All"), QStringLiteral("&Step up"),
                          QStringLiteral("Step d&own")});
    }

    SECTION("In Polish") {
        const Polish polish;
        REQUIRE(polish.loaded());
        CHECK(lineLabels() == QStringList{QStringLiteral("&Cofnij"), QStringLiteral("&Ponów"),
                                          QStringLiteral("Wy&tnij"), QStringLiteral("&Kopiuj"),
                                          QStringLiteral("Wk&lej"), QStringLiteral("&Usuń"),
                                          QStringLiteral("Zaznacz &wszystko")});
        CHECK(numberLabels() ==
              QStringList{QStringLiteral("&Cofnij"), QStringLiteral("&Ponów"),
                          QStringLiteral("Wy&tnij"), QStringLiteral("&Kopiuj"),
                          QStringLiteral("Wk&lej"), QStringLiteral("&Usuń"),
                          QStringLiteral("Zaznacz &wszystko"), QStringLiteral("Zwięk&sz"),
                          QStringLiteral("Z&mniejsz")});
    }
}

TEST_CASE("Menu access keys: the menu of the panels' titles names them with keys",
          "[gui][menus][keys]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    WindowPanels panels;
    const std::unique_ptr<QMenu> qtMenu(panels.window.createPopupMenu());
    REQUIRE(qtMenu != nullptr);
    const std::unique_ptr<QMenu> menu(menuWithAccessKeys(*qtMenu, &panels.window));

    // Qt's items, as they are, with keys; the panels and the toolbars keep their names
    const QList<QAction*> qtItems = qtMenu->actions();
    const QList<QAction*> items = menu->actions();
    REQUIRE(items.size() == qtItems.size());
    for (qsizetype i = 0; i < items.size(); ++i) {
        CAPTURE(qtItems.at(i)->text().toStdString());
        CHECK(items.at(i)->isSeparator() == qtItems.at(i)->isSeparator());
        if (!items.at(i)->isSeparator()) {
            // A name whose letters the others took gets a free key after it, as Windows
            // shows one: "Panels Toolbar (Z)"
            const QString shown = withoutAccessKey(items.at(i)->text());
            const QString& name = qtItems.at(i)->text();
            CHECK((shown == name || (shown.startsWith(name + QStringLiteral(" (")) &&
                                     shown.size() == name.size() + 4)));
            CHECK(items.at(i)->isCheckable() == qtItems.at(i)->isCheckable());
            CHECK(items.at(i)->isChecked() == qtItems.at(i)->isChecked());
            CHECK(items.at(i)->isEnabled() == qtItems.at(i)->isEnabled());
        }
    }

    // An item hides its panel and shows it again
    QDockWidget* navigator = panels.docks->navigatorDock();
    QAction* navigatorItem = nullptr;
    for (QAction* item : items) {
        if (withoutAccessKey(item->text()) == navigator->windowTitle()) {
            navigatorItem = item;
        }
    }
    REQUIRE(navigatorItem != nullptr);
    const bool hidden = navigator->isHidden();
    navigatorItem->trigger();
    CHECK(navigator->isHidden() != hidden);
    navigatorItem->trigger();
    CHECK(navigator->isHidden() == hidden);
}

TEST_CASE("Menu access keys: the copy of a menu leaves its hidden items out",
          "[gui][menus][keys]") {
    // Qt's menu of the window lists every toolbar; one not in use is hidden there
    QMenu qtMenu;
    qtMenu.addAction(QStringLiteral("Quick Actions"));
    qtMenu.addAction(QStringLiteral("Versions and Backups"))->setVisible(false);
    qtMenu.addAction(QStringLiteral("Edit"));
    const std::unique_ptr<QMenu> menu(menuWithAccessKeys(qtMenu, nullptr));
    QStringList names;
    for (const QAction* item : menu->actions()) {
        names << withoutAccessKey(item->text());
    }
    CHECK(names == QStringList{QStringLiteral("Quick Actions"), QStringLiteral("Edit")});
}

TEST_CASE("Access keys: a label names its field, also a field in a row that hands it the keys",
          "[gui][keys]") {
    QWidget window;
    auto* layout = new QVBoxLayout(&window);
    auto* titleLabel = new QLabel(QStringLiteral("&Title:"));
    auto* title = new QLineEdit();
    layout->addWidget(titleLabel);
    layout->addWidget(title);
    kalahari::gui::setLabelOf(titleLabel, title);
    CHECK(titleLabel->buddy() == title);
    CHECK(title->accessibleName() == QStringLiteral("Title:"));

    // A field with a name of its own keeps it
    auto* namedLabel = new QLabel(QStringLiteral("&Author:"));
    auto* named = new QLineEdit();
    named->setAccessibleName(QStringLiteral("Author of the book"));
    kalahari::gui::setLabelOf(namedLabel, named);
    CHECK(named->accessibleName() == QStringLiteral("Author of the book"));

    // A row of a field and its button: the key and the name go to the field
    auto* folderLabel = new QLabel(QStringLiteral("&Folder:"));
    auto* row = new QWidget();
    auto* rowLayout = new QHBoxLayout(row);
    auto* folder = new QLineEdit();
    rowLayout->addWidget(folder);
    rowLayout->addWidget(new QPushButton(QStringLiteral("Choose...")));
    row->setFocusProxy(folder);
    layout->addWidget(folderLabel);
    layout->addWidget(row);
    kalahari::gui::setLabelOf(folderLabel, row);
    CHECK(folderLabel->buddy() == folder);
    CHECK(folder->accessibleName() == QStringLiteral("Folder:"));
    CHECK(row->accessibleName().isEmpty());
}

TEST_CASE("Menu access keys: lists and toolbar buttons show the names without them",
          "[gui][menus][keys]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    const Command* saveAs = kalahari::test::commands().getCommand("file.saveAs");
    REQUIRE(saveAs != nullptr);
    CHECK(saveAs->actionText() == QStringLiteral("Save &As..."));
    CHECK(saveAs->label == "Save As...");
    CHECK(saveAs->tooltip == "Save As...");

    // An ampersand of the name stays one
    const Command* replace = kalahari::test::commands().getCommand("edit.findReplace");
    REQUIRE(replace != nullptr);
    CHECK(replace->actionText() == QStringLiteral("Find && Rep&lace..."));
    CHECK(replace->label == "Find & Replace...");

    CHECK(MenuBuilder::menuText("FORMAT") == QStringLiteral("F&ormat"));
    CHECK(MenuBuilder::menuTitle("FORMAT") == QStringLiteral("Format"));
}

TEST_CASE("Menu access keys: a name the user gave gets a key no other item has",
          "[gui][menus][keys]") {
    const RecentBooksGuard guard;
    Menus menus;
    QMenu* toolbarsMenu = menus.toolbarsMenu();
    REQUIRE(toolbarsMenu != nullptr);

    // "Tom & Jerry": T is the Tools Toolbar's, so J; the ampersand is shown as it is
    CHECK(textsOf(*toolbarsMenu).contains(QStringLiteral("Tom && &Jerry")));

    // Renamed, it gets the first free letter of the new name, not its own old one
    REQUIRE(menus.toolbars().renameUserToolbar(menus.userToolbar(), QStringLiteral("Notes")));
    CHECK(textsOf(*toolbarsMenu).contains(QStringLiteral("&Notes")));
    REQUIRE(menus.toolbars().renameUserToolbar(menus.userToolbar(), QStringLiteral("Journal")));
    CHECK(textsOf(*toolbarsMenu).contains(QStringLiteral("&Journal")));

    // The recent books: numbered, a name with an ampersand shown as it is
    QMenu* fileMenu = nullptr;
    for (const QAction* menu : menus.menuBar()->actions()) {
        if (menu->text() == MenuBuilder::menuText("FILE")) {
            fileMenu = menu->menu();
        }
    }
    REQUIRE(fileMenu != nullptr);
    QMenu* recentBooks = nullptr;
    for (const QAction* item : fileMenu->actions()) {
        if (item->text() == MenuBuilder::menuText("Recent Books")) {
            recentBooks = item->menu();
        }
    }
    REQUIRE(recentBooks != nullptr);
    CHECK(textsOf(*recentBooks).first() == QStringLiteral("&1. Tom && Jerry"));
    CHECK(textsOf(*recentBooks).contains(QStringLiteral("1&0. Book 0")));

    // None: a line that only tells so, disabled and without a key
    core::RecentBooksManager::getInstance().clearRecentFiles();
    REQUIRE(recentBooks->actions().size() == 1);
    const QAction* none = recentBooks->actions().constFirst();
    CHECK(none->text() == QStringLiteral("No Recent Books"));
    CHECK_FALSE(none->isEnabled());
}

TEST_CASE("Menu access keys: the names of the user's toolbars share the free keys",
          "[gui][menus][keys]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    QMainWindow window;
    ToolbarManager toolbars(kalahari::test::commands(), &window);
    toolbars.createToolbars();

    // "Big X-ray" comes first and wants X, the only free key of "Boxes": it takes another one
    toolbars.createUserToolbar(QStringLiteral("Big X-ray"));
    toolbars.createUserToolbar(QStringLiteral("Boxes"));

    // View > Toolbars, made with them: R is free there
    {
        QMenu viewMenu;
        toolbars.createViewMenuActions(&viewMenu);
        REQUIRE(viewMenu.actions().size() == 1);
        const QMenu* toolbarsMenu = viewMenu.actions().constFirst()->menu();
        REQUIRE(toolbarsMenu != nullptr);
        CHECK(textsOf(*toolbarsMenu).contains(QStringLiteral("Big X-&ray")));
        CHECK(textsOf(*toolbarsMenu).contains(QStringLiteral("Bo&xes")));
    }

    // The toolbars' context menu: R is Reset to Default's there
    QMenu contextMenu;
    toolbars.fillContextMenu(&contextMenu);
    CHECK(textsOf(contextMenu).contains(QStringLiteral("Bi&g X-ray")));
    CHECK(textsOf(contextMenu).contains(QStringLiteral("Bo&xes")));

    // With View > Toolbars gone, a new toolbar does without an item there
    CHECK_FALSE(toolbars.createUserToolbar(QStringLiteral("Later")).isEmpty());
}

TEST_CASE("Menu access keys: the words a menu shows as they are get free ones",
          "[gui][menus][keys]") {
    QObject window;  // the owner of the window's commands
    QMenu menu;
    menu.addAction(QStringLiteral("&Copy"));
    QAction* word = menu.addAction(QStringLiteral("chapter"));
    QAction* told = menu.addAction(QStringLiteral("Typo"));
    told->setEnabled(false);
    auto* command = new QAction(QStringLiteral("Shared"), &window);
    menu.addAction(command);
    QAction* withKeys = menu.addAction(QStringLiteral("R&&D\tCtrl+R"));
    QMenu* more = menu.addMenu(QStringLiteral("More"));
    QMenu other(QStringLiteral("Other"));
    menu.addMenu(&other);

    giveFreeAccessKeys(&menu);
    CHECK(word->text() == QStringLiteral("c&hapter"));        // C is Copy's
    CHECK(told->text() == QStringLiteral("Typo"));            // a line that only tells
    CHECK(command->text() == QStringLiteral("Shared"));       // a command of the window
    CHECK(withKeys->text() == QStringLiteral("&R&&D\tCtrl+R"));  // the keys stay
    CHECK(more->menuAction()->text() == QStringLiteral("&More"));  // its own submenu
    CHECK(other.menuAction()->text() == QStringLiteral("Other"));  // a menu of the window

    // Shown again, the menu keeps its texts
    const QStringList texts = textsOf(menu);
    giveFreeAccessKeys(&menu);
    CHECK(textsOf(menu) == texts);
}

TEST_CASE("Menu access keys: the texts of menus", "[gui][menus][keys]") {
    CHECK(withoutAccessKey(QStringLiteral("Save &As...")) == QStringLiteral("Save As..."));
    CHECK(withoutAccessKey(QStringLiteral("Find && Rep&lace...")) ==
          QStringLiteral("Find & Replace..."));
    CHECK(withoutAccessKey(QStringLiteral("&&")) == QStringLiteral("&"));
    CHECK(withoutAccessKey(QStringLiteral("Plain")) == QStringLiteral("Plain"));
    CHECK(withoutAccessKey(QStringLiteral("End &")) == QStringLiteral("End "));

    CHECK(literalMenuText(QStringLiteral("Tom & Jerry")) == QStringLiteral("Tom && Jerry"));
    CHECK(withoutAccessKey(literalMenuText(QStringLiteral("A && B &"))) ==
          QStringLiteral("A && B &"));

    CHECK(accessKeyOf(QStringLiteral("Save &As...")) == QLatin1Char('A'));
    CHECK(accessKeyOf(QStringLiteral("Find && Rep&lace...")) == QLatin1Char('L'));
    CHECK(accessKeyOf(QStringLiteral("1&0. Book")) == QLatin1Char('0'));
    CHECK(accessKeyOf(QStringLiteral("Tom && Jerry")).isNull());
    CHECK(accessKeyOf(QStringLiteral("Plain")).isNull());
    CHECK(accessKeyOf(QStringLiteral("End &")).isNull());

    QMenu menu;
    menu.addAction(QStringLiteral("&Open"));
    QAction* save = menu.addAction(QStringLiteral("&Save"));
    menu.addSeparator();
    menu.addAction(QStringLiteral("Plain"));
    CHECK(accessKeysIn(&menu) == QSet<QChar>{QLatin1Char('O'), QLatin1Char('S')});
    CHECK(accessKeysIn(&menu, save) == QSet<QChar>{QLatin1Char('O')});
}

TEST_CASE("Menu access keys: a free key for a name the user gave", "[gui][menus][keys]") {
    // The first letter of a word that is free, then any free letter or digit
    QSet<QChar> used = {QLatin1Char('T')};
    CHECK(withFreeAccessKey(QStringLiteral("Tom & Jerry"), used) ==
          QStringLiteral("Tom && &Jerry"));
    CHECK(used.contains(QLatin1Char('J')));

    used = {QLatin1Char('T'), QLatin1Char('J')};
    CHECK(withFreeAccessKey(QStringLiteral("Tom & Jerry"), used) ==
          QStringLiteral("T&om && Jerry"));

    // Polish letters are typed with AltGr: never an access key
    used = {};
    CHECK(withFreeAccessKey(QStringLiteral("Łódź 2"), used) == QStringLiteral("Łódź &2"));
    used = {QLatin1Char('2')};
    CHECK(withFreeAccessKey(QStringLiteral("Łódź 2"), used) == QStringLiteral("Łó&dź 2"));

    // Every letter taken: a free one after it rather than one another item has
    used = {QLatin1Char('A'), QLatin1Char('B')};
    CHECK(withFreeAccessKey(QStringLiteral("Ab & ba"), used) == QStringLiteral("Ab && ba (&C)"));
    CHECK(used.size() == 3);

    // Every letter and digit taken: none
    used.clear();
    for (const char key : std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")) {
        used.insert(QLatin1Char(key));
    }
    CHECK(withFreeAccessKey(QStringLiteral("Ab"), used) == QStringLiteral("Ab"));
}

TEST_CASE("Menu access keys: free keys for names that share letters", "[gui][menus][keys]") {
    // Each keeps the first free one it wants where the names after it have free ones too
    QSet<QChar> used = {QLatin1Char('C')};
    CHECK(withFreeAccessKeys({QStringLiteral("Ab"), QStringLiteral("Ad"), QStringLiteral("cat")},
                             used) ==
          QStringList{QStringLiteral("&Ab"), QStringLiteral("A&d"), QStringLiteral("ca&t")});
    CHECK(used == QSet<QChar>{QLatin1Char('A'), QLatin1Char('C'), QLatin1Char('D'),
                              QLatin1Char('T')});

    // A name whose letters are all taken gets one a name before it leaves for another of its
    // own: Ab leaves A for A and takes B, which Bc leaves for C
    used = {};
    CHECK(withFreeAccessKeys({QStringLiteral("Ab"), QStringLiteral("Bc"), QStringLiteral("A")},
                             used) ==
          QStringList{QStringLiteral("A&b"), QStringLiteral("B&c"), QStringLiteral("&A")});

    // None of its own left: a free one after it rather than one another item has
    used = {QLatin1Char('X')};
    CHECK(withFreeAccessKeys({QStringLiteral("X"), QStringLiteral("Y")}, used) ==
          QStringList{QStringLiteral("X (&A)"), QStringLiteral("&Y")});
}

}  // namespace kalahari::gui
