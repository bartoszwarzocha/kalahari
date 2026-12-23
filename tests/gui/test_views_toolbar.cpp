// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_views_toolbar.cpp
/// @brief The Views toolbar: the view modes, the switches, the paper, the text frame border,
///        the formatting marks, the margin numbering and the zoom of the View menu

#include "kalahari/core/art_provider.h"
#include "kalahari/core/icon_registry.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/command.h"
#include "kalahari/gui/command_registrar.h"
#include "kalahari/gui/command_registry.h"
#include "kalahari/gui/dialogs/kalahari_dialog.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/dialogs/toolbar_manager_dialog.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/menu_builder.h"
#include "kalahari/gui/toolbar_manager.h"
#include "kalahari/gui/utils/access_keys.h"
#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/test_support/window_parts.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QList>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPoint>
#include <QPushButton>
#include <QRect>
#include <QSize>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QSvgRenderer>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

using namespace kalahari::gui;

namespace {

/// The toolbar of @p window named @p id
QToolBar* toolbarOf(const QMainWindow& window, const QString& id) {
    return window.findChild<QToolBar*>(id);
}

const QColor PRIMARY(QStringLiteral("#333333"));
const QColor SECONDARY(QStringLiteral("#999999"));

/// The icon @p name of the icon theme @p theme drawn at its size, in the colors above
QImage renderIcon(const char* theme, const char* name) {
    QFile file(QStringLiteral(KALAHARI_SOURCE_DIR "/resources/icons/%1/%2.svg")
                   .arg(QLatin1String(theme), QLatin1String(name)));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QString svg = QString::fromUtf8(file.readAll());
    svg.replace(QStringLiteral("{COLOR_PRIMARY}"), PRIMARY.name());
    svg.replace(QStringLiteral("{COLOR_SECONDARY}"), SECONDARY.name());
    QSvgRenderer renderer(svg.toUtf8());
    if (!renderer.isValid()) {
        return {};
    }
    QImage image(24, 24, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    painter.end();
    return image;
}

/// The layout of the toolbars that a window saved before the Views toolbar existed
QByteArray layoutWithoutViewsToolbar() {
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    const auto add = [&window](const char* id, bool visible) {
        auto* toolbar = new QToolBar(QString::fromLatin1(id), &window);
        toolbar->setObjectName(QString::fromLatin1(id));
        toolbar->addAction(QString::fromLatin1(id));
        window.addToolBar(Qt::TopToolBarArea, toolbar);
        toolbar->setVisible(visible);
    };
    for (const char* id : {"quickActions", "edit", "format", "insert"}) {
        add(id, true);
    }
    window.addToolBarBreak(Qt::TopToolBarArea);
    for (const char* id : {"book", "styles", "tools", "help"}) {
        add(id, true);
    }
    add("file", false);
    add("view", false);
    return window.saveState();
}

}  // namespace

TEST_CASE("Views toolbar: the view modes, switches, paper, text frame border, formatting marks, "
          "repetitions and zoom of the View menu",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();

    QToolBar* toolbar = manager.getToolbar("views");
    REQUIRE(toolbar != nullptr);
    CHECK(window.toolBarArea(toolbar) == Qt::TopToolBarArea);
    CHECK_FALSE(toolbar->isHidden());

    // The very actions of the View menu, so a button is checked with its menu item
    const QList<QAction*> actions = toolbar->actions();
    REQUIRE(actions.size() == 18);
    CHECK(actions[0] == registry.getAction(std::string("view.mode.continuous")));
    CHECK(actions[1] == registry.getAction(std::string("view.mode.page")));
    CHECK(actions[2]->isSeparator());
    CHECK(actions[3] == registry.getAction(std::string("view.mode.distraction-free")));
    CHECK(actions[4] == registry.getAction(std::string("view.focus")));
    CHECK(actions[5] == registry.getAction(std::string("view.typewriter")));
    CHECK(actions[6] == registry.getAction(std::string("view.darkPaper")));
    CHECK(actions[7] == registry.getAction(std::string("view.textFrameBorder")));
    CHECK(actions[8] == registry.getAction(std::string("view.showFormattingMarks")));
    CHECK(actions[9] == registry.getAction(std::string("view.repetitionMarks")));
    CHECK(actions[10] == registry.getAction(std::string("view.marginNumbers.lines")));
    CHECK(actions[11] == registry.getAction(std::string("view.marginNumbers.paragraphs")));
    CHECK(actions[12]->isSeparator());
    CHECK(actions[13] == registry.getAction(std::string("view.zoomOut")));
    CHECK(actions[14] == registry.getAction(std::string("view.zoomIn")));
    CHECK(actions[15] == registry.getAction(std::string("view.resetZoom")));
    CHECK(actions[16] == registry.getAction(std::string("view.zoomPageWidth")));
    CHECK(actions[17] == registry.getAction(std::string("view.zoomWholePage")));

    // In the View menu the text frame border follows the paper and the margin numbering
    // follows it, in a submenu, before the separator
    const Command* paper = registry.getCommand("view.darkPaper");
    const Command* frame = registry.getCommand("view.textFrameBorder");
    const Command* noNumbers = registry.getCommand("view.marginNumbers.none");
    const Command* numbersSettings = registry.getCommand("view.marginNumbers.settings");
    REQUIRE(paper != nullptr);
    REQUIRE(frame != nullptr);
    REQUIRE(noNumbers != nullptr);
    REQUIRE(numbersSettings != nullptr);
    CHECK(frame->menuPath == "VIEW/Text Frame Border");
    CHECK(frame->menuOrder == paper->menuOrder + 1);
    CHECK(noNumbers->menuPath == "VIEW/Margin Numbering/No Numbering");
    CHECK(noNumbers->menuOrder == frame->menuOrder + 1);
    CHECK_FALSE(paper->addSeparatorAfter);
    CHECK_FALSE(frame->addSeparatorAfter);
    CHECK(numbersSettings->addSeparatorAfter);

    // Every button has an icon of the icon theme
    auto& icons = kalahari::core::IconRegistry::getInstance();
    for (const char* id : {"view.mode.continuous", "view.mode.page", "view.mode.distraction-free",
                           "view.focus", "view.typewriter", "view.darkPaper",
                           "view.textFrameBorder", "view.showFormattingMarks",
                           "view.repetitionMarks", "view.marginNumbers.none",
                           "view.marginNumbers.lines", "view.marginNumbers.paragraphs",
                           "view.marginNumbers.settings", "view.zoomOut", "view.zoomIn",
                           "view.resetZoom", "view.zoomPageWidth", "view.zoomWholePage"}) {
        INFO(id);
        CHECK(icons.hasIcon(QString::fromLatin1(id)));
    }
}

TEST_CASE("Views toolbar: the paper icon is a square halved corner to corner in every icon theme",
          "[gui][toolbar]") {
    for (const char* theme : {"twotone", "filled", "outlined", "rounded"}) {
        INFO(theme);
        const QImage image = renderIcon(theme, "contrast_square");
        REQUIRE_FALSE(image.isNull());

        // A frame, the lower right half filled and the upper left half empty (in two tones:
        // the second color)
        CHECK(image.pixelColor(4, 12) == PRIMARY);
        CHECK(image.pixelColor(12, 4) == PRIMARY);
        CHECK(image.pixelColor(16, 16) == PRIMARY);
        if (QLatin1String(theme) == QLatin1String("twotone")) {
            CHECK(image.pixelColor(8, 8) == SECONDARY);
        } else {
            CHECK(image.pixelColor(8, 8).alpha() == 0);
        }
    }
}

TEST_CASE("Views toolbar: the text frame border icon is a page with lines of text in a frame in "
          "every icon theme",
          "[gui][toolbar]") {
    for (const char* theme : {"twotone", "filled", "outlined", "rounded"}) {
        INFO(theme);
        const QImage image = renderIcon(theme, "text_frame");
        REQUIRE_FALSE(image.isNull());

        // The left side of the page and of the frame, with room between them, and a line of
        // the text
        CHECK(image.pixelColor(5, 12) == PRIMARY);
        CHECK(image.pixelColor(8, 12).alpha() == 0);
        CHECK(image.pixelColor(9, 12) == PRIMARY);
        CHECK(image.pixelColor(12, 10) == PRIMARY);

        // Between the lines, inside the frame: empty (in two tones: the second color)
        if (QLatin1String(theme) == QLatin1String("twotone")) {
            CHECK(image.pixelColor(12, 11) == SECONDARY);
        } else {
            CHECK(image.pixelColor(12, 11).alpha() == 0);
        }
    }
}

TEST_CASE("Views toolbar: the Page Width and Whole Page icons are a page with a double arrow "
          "across or down it in every icon theme",
          "[gui][toolbar]") {
    for (const char* theme : {"twotone", "filled", "outlined", "rounded"}) {
        INFO(theme);
        const QImage width = renderIcon(theme, "fit_page_width");
        const QImage whole = renderIcon(theme, "fit_page");
        REQUIRE_FALSE(width.isNull());
        REQUIRE_FALSE(whole.isNull());

        // The left side of the page, and the middle of the arrow
        for (const QImage& image : {width, whole}) {
            CHECK(image.pixelColor(5, 12) == PRIMARY);
            CHECK(image.pixelColor(12, 12) == PRIMARY);
        }
        // Page Width: the arrow goes to the sides; Whole Page: to the top and bottom
        CHECK(width.pixelColor(14, 12) == PRIMARY);
        CHECK(width.pixelColor(12, 15) != PRIMARY);
        CHECK(whole.pixelColor(12, 15) == PRIMARY);
        CHECK(whole.pixelColor(14, 12) != PRIMARY);

        // Inside the page, away from the arrow (above it, beside its shaft): empty (in two
        // tones: the second color)
        if (QLatin1String(theme) == QLatin1String("twotone")) {
            CHECK(width.pixelColor(8, 6) == SECONDARY);
            CHECK(whole.pixelColor(8, 11) == SECONDARY);
        } else {
            CHECK(width.pixelColor(8, 6).alpha() == 0);
            CHECK(whole.pixelColor(8, 11).alpha() == 0);
        }
    }
}

TEST_CASE("Views toolbar: the formatting marks icon is a pilcrow in every icon theme",
          "[gui][toolbar]") {
    for (const char* theme : {"twotone", "filled", "outlined", "rounded"}) {
        INFO(theme);
        const QImage image = renderIcon(theme, "format_paragraph");
        REQUIRE_FALSE(image.isNull());

        // The bar on top, the two stems with room between them and the edge of the bowl
        CHECK(image.pixelColor(16, 5) == PRIMARY);
        CHECK(image.pixelColor(11, 16) == PRIMARY);
        CHECK(image.pixelColor(15, 16) == PRIMARY);
        CHECK(image.pixelColor(13, 16).alpha() == 0);
        CHECK(image.pixelColor(7, 6) == PRIMARY);

        // The middle of the bowl: full, empty in outline, the second color in two tones
        const QLatin1String name(theme);
        if (name == QLatin1String("twotone")) {
            CHECK(image.pixelColor(9, 8) == SECONDARY);
        } else if (name == QLatin1String("outlined")) {
            CHECK(image.pixelColor(9, 8).alpha() == 0);
        } else {
            CHECK(image.pixelColor(9, 8) == PRIMARY);
        }
    }
}

TEST_CASE("Views toolbar: one customized before gets the formatting marks after the text frame "
          "border, once",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString views = QStringLiteral("views");

    // Customized before the button came: the paper moved to the end
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"views":["view.mode.continuous","view.mode.page","view.textFrameBorder",)"
        R"("view.zoomIn","view.darkPaper"]}})");
    settings.set<int>("toolbars.addedCommands", 2);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        // (and the repetitions and the numbering buttons after them, which came later)
        CHECK(manager.getToolbarCommands(views).join(QStringLiteral(" | ")).toStdString() ==
              "view.mode.continuous | view.mode.page | view.textFrameBorder | "
              "view.showFormattingMarks | view.repetitionMarks | view.marginNumbers.lines | "
              "view.marginNumbers.paragraphs | view.zoomIn | view.darkPaper");

        // Taken away by the writer after that, it stays away
        QStringList without = manager.getToolbarCommands(views);
        without.removeAll(QStringLiteral("view.showFormattingMarks"));
        manager.setToolbarCommands(views, without);
    }
    ToolbarManager next(kalahari::test::commands(), &window);
    CHECK_FALSE(
        next.getToolbarCommands(views).contains(QStringLiteral("view.showFormattingMarks")));

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Views toolbar: one customized before gets the numbering buttons after the formatting "
          "marks, once",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString views = QStringLiteral("views");

    // Customized before the buttons came: the formatting marks moved to the front
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"views":["view.showFormattingMarks","view.mode.continuous",)"
        R"("view.mode.page","view.zoomIn"]}})");
    settings.set<int>("toolbars.addedCommands", 5);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        // (and the repetitions between them, which came later)
        CHECK(manager.getToolbarCommands(views).join(QStringLiteral(" | ")).toStdString() ==
              "view.showFormattingMarks | view.repetitionMarks | view.marginNumbers.lines | "
              "view.marginNumbers.paragraphs | view.mode.continuous | view.mode.page | "
              "view.zoomIn");

        // Taken away by the writer after that, they stay away
        QStringList without = manager.getToolbarCommands(views);
        without.removeAll(QStringLiteral("view.marginNumbers.lines"));
        without.removeAll(QStringLiteral("view.marginNumbers.paragraphs"));
        manager.setToolbarCommands(views, without);
    }
    ToolbarManager next(kalahari::test::commands(), &window);
    CHECK(next.getToolbarCommands(views).join(QStringLiteral(" | ")).toStdString() ==
          "view.showFormattingMarks | view.repetitionMarks | view.mode.continuous | "
          "view.mode.page | view.zoomIn");

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Views toolbar: one customized before gets the repetitions after the formatting "
          "marks, once",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString views = QStringLiteral("views");

    // Customized with the numbering buttons, before the repetitions came: the line numbers
    // taken away, the formatting marks moved to the end
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"views":["view.mode.continuous","view.mode.page",)"
        R"("view.marginNumbers.paragraphs","view.zoomIn","view.showFormattingMarks"]}})");
    settings.set<int>("toolbars.addedCommands", 7);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(views).join(QStringLiteral(" | ")).toStdString() ==
              "view.mode.continuous | view.mode.page | view.marginNumbers.paragraphs | "
              "view.zoomIn | view.showFormattingMarks | view.repetitionMarks");
        CHECK(settings.get<int>("toolbars.addedCommands", 0) >= 8);

        // Taken away by the writer after that, it stays away
        QStringList without = manager.getToolbarCommands(views);
        without.removeAll(QStringLiteral("view.repetitionMarks"));
        manager.setToolbarCommands(views, without);
    }
    ToolbarManager next(kalahari::test::commands(), &window);
    CHECK(next.getToolbarCommands(views).join(QStringLiteral(" | ")).toStdString() ==
          "view.mode.continuous | view.mode.page | view.marginNumbers.paragraphs | "
          "view.zoomIn | view.showFormattingMarks");

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Insert toolbar: Special Character comes to a toolbar customized before it, once",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString insert = QStringLiteral("insert");

    // Customized before it came: Table taken away; the commands of the Insert menu that
    // came after it come too, Table stays away
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"insert":["insert.image","insert.link","insert.footnote"]}})");
    settings.set<int>("toolbars.addedCommands", 8);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        const QStringList commands = manager.getToolbarCommands(insert);
        CHECK_FALSE(commands.contains(QStringLiteral("insert.table")));
        CHECK(commands.indexOf(QStringLiteral("insert.specialChar")) ==
              commands.indexOf(QStringLiteral("insert.note")) + 1);
        CHECK(settings.get<int>("toolbars.addedCommands", 0) >= 9);

        // Taken away by the writer after that, it stays away
        QStringList without = commands;
        without.removeAll(QStringLiteral("insert.specialChar"));
        manager.setToolbarCommands(insert, without);
    }
    const ToolbarManager next(kalahari::test::commands(), &window);
    CHECK_FALSE(next.getToolbarCommands(insert).contains(QStringLiteral("insert.specialChar")));
    CHECK(next.getToolbarCommands(insert).contains(QStringLiteral("insert.clipping")));

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Insert toolbar: every command of the Insert menu, in its groups",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString insert = QStringLiteral("insert");
    const QString panels = QStringLiteral("view");

    // A new toolbar: the groups of the menu, the Footnotes panel after Annotations
    {
        settings.set<std::string>("toolbars.configurations", "");
        QMainWindow window;
        const ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(insert).join(QStringLiteral(" | ")).toStdString() ==
              "insert.image | insert.table | insert.link | _SEPARATOR_ | insert.caption | "
              "insert.crossReference | insert.figureList | _SEPARATOR_ | insert.footnote | "
              "insert.endnote | _SEPARATOR_ | insert.annotation | insert.comment | "
              "insert.todo | insert.note | _SEPARATOR_ | insert.specialChar | "
              "insert.quickCharacter | insert.noBreakSpace | insert.nonBreakingHyphen | "
              "insert.optionalHyphen | insert.enDash | insert.emDash | insert.quickInsert | "
              "insert.clipping | _SEPARATOR_ | insert.dateTime | insert.field | _SEPARATOR_ | "
              "insert.horizontalLine | insert.sceneBreak | insert.pageBreak");
        const QStringList view = manager.getToolbarCommands(panels);
        CHECK(view.indexOf(QStringLiteral("view.footnotes")) ==
              view.indexOf(QStringLiteral("view.annotations")) + 1);
        CHECK(view.indexOf(QStringLiteral("view.figures")) ==
              view.indexOf(QStringLiteral("view.footnotes")) + 1);
    }

    // Customized before them: the writer's order kept, the new commands where the default
    // has them, once; Footnotes on the Panels toolbar too
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"insert":["insert.footnote","insert.image","insert.specialChar"],)"
        R"("view":["view.navigator","view.annotations","view.log"]}})");
    settings.set<int>("toolbars.addedCommands", 9);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(insert).join(QStringLiteral(" | ")).toStdString() ==
              "insert.footnote | insert.endnote | insert.annotation | insert.comment | "
              "insert.todo | insert.note | insert.image | insert.caption | "
              "insert.crossReference | insert.figureList | insert.specialChar | "
              "insert.quickCharacter | insert.noBreakSpace | insert.nonBreakingHyphen | "
              "insert.optionalHyphen | insert.enDash | insert.emDash | insert.quickInsert | "
              "insert.clipping | insert.dateTime | insert.field | insert.horizontalLine | "
              "insert.sceneBreak | insert.pageBreak");
        CHECK(manager.getToolbarCommands(panels).join(QStringLiteral(" | ")).toStdString() ==
              "view.navigator | view.annotations | view.footnotes | view.figures | view.log");
        CHECK(settings.get<int>("toolbars.addedCommands", 0) == 13);

        // Taken away by the writer after that, they stay away
        QStringList without = manager.getToolbarCommands(insert);
        without.removeAll(QStringLiteral("insert.pageBreak"));
        manager.setToolbarCommands(insert, without);
        manager.setToolbarCommands(panels, {QStringLiteral("view.navigator")});
    }
    const ToolbarManager next(kalahari::test::commands(), &window);
    CHECK_FALSE(next.getToolbarCommands(insert).contains(QStringLiteral("insert.pageBreak")));
    CHECK(next.getToolbarCommands(panels) == QStringList{QStringLiteral("view.navigator")});

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Book toolbar: Plot Board before Book Properties, also on a toolbar saved before it",
          "[gui][toolbar][plotboard]") {
    // Test of 22.11: where to open the plot board from
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString book = QStringLiteral("book");

    // A new toolbar
    {
        settings.set<std::string>("toolbars.configurations", "");
        QMainWindow window;
        const ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(book).join(QStringLiteral(" | ")).toStdString() ==
              "book.newChapter | book.newCharacter | book.newLocation | view.plotBoard | "
              "book.properties");
    }

    // Customized before it: the writer's order kept, Plot Board after the command it follows
    // in the default toolbar, or the nearest one before that the toolbar has
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"book":["book.properties","book.newChapter"]}})");
    settings.set<int>("toolbars.addedCommands", 10);
    {
        QMainWindow window;
        const ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(book).join(QStringLiteral(" | ")).toStdString() ==
              "book.properties | book.newChapter | view.plotBoard");
        CHECK(settings.get<int>("toolbars.addedCommands", 0) == 13);
    }

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Statistics toolbar: Writing Schedule comes to a toolbar customized before it, once",
          "[gui][toolbar][statistics]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto savedToolbars = settings.get<std::string>("toolbars.configurations", "");
    const int savedVersion = settings.get<int>("toolbars.addedCommands", 0);
    const QString stats = QStringLiteral("stats");

    // Customized before it came: Add Challenge taken away; it comes after Writing Goals
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"stats":["view.showStatsBar","tools.writingGoals","tools.challenges"]}})");
    settings.set<int>("toolbars.addedCommands", 12);
    QMainWindow window;
    {
        ToolbarManager manager(kalahari::test::commands(), &window);
        CHECK(manager.getToolbarCommands(stats).join(QStringLiteral(" | ")).toStdString() ==
              "view.showStatsBar | tools.writingGoals | tools.writingSchedule | "
              "tools.challenges");

        // Taken away by the writer after that, it stays away
        QStringList without = manager.getToolbarCommands(stats);
        without.removeAll(QStringLiteral("tools.writingSchedule"));
        manager.setToolbarCommands(stats, without);
    }
    const ToolbarManager next(kalahari::test::commands(), &window);
    CHECK(next.getToolbarCommands(stats).join(QStringLiteral(" | ")).toStdString() ==
          "view.showStatsBar | tools.writingGoals | tools.challenges");

    settings.set<std::string>("toolbars.configurations", savedToolbars);
    settings.set<int>("toolbars.addedCommands", savedVersion);
}

TEST_CASE("Views toolbar: shown in the second row of a layout saved before it existed",
          "[gui][toolbar]") {
    // A window keeps its toolbar layout between sessions; the layout saved by an earlier
    // version has no Views toolbar, which still has to show, next to the other toolbars
    // of its row, without the layout being reset
    const QByteArray savedLayout = layoutWithoutViewsToolbar();

    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    REQUIRE(window.restoreState(savedLayout));

    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();

    QToolBar* views = toolbarOf(window, QStringLiteral("views"));
    QToolBar* book = toolbarOf(window, QStringLiteral("book"));
    QToolBar* edit = toolbarOf(window, QStringLiteral("edit"));
    REQUIRE(views != nullptr);
    REQUIRE(book != nullptr);
    REQUIRE(edit != nullptr);
    CHECK(window.toolBarArea(views) == Qt::TopToolBarArea);
    CHECK(views->isVisible());
    CHECK(views->y() == book->y());
    CHECK(views->y() > edit->y());
}

namespace {

/// The buttons of the versions and Backup Now
const std::array<const char*, 3> VERSION_BUTTONS{"file.saveVersion", "file.versionHistory",
                                                 "tools.backupNow"};

/// Whether @p toolbar has the buttons of the versions and Backup Now
bool hasVersionButtons(const QToolBar& toolbar) {
    const QList<QAction*> actions = toolbar.actions();
    return std::all_of(VERSION_BUTTONS.begin(), VERSION_BUTTONS.end(), [&actions](const char* id) {
        return actions.contains(kalahari::test::commands().getAction(std::string(id)));
    });
}

/// Whether @p toolbar has none of the buttons of the versions and Backup Now
bool hasNoVersionButtons(const QToolBar& toolbar) {
    const QList<QAction*> actions = toolbar.actions();
    return std::none_of(VERSION_BUTTONS.begin(), VERSION_BUTTONS.end(),
                        [&actions](const char* id) {
                            return actions.contains(
                                kalahari::test::commands().getAction(std::string(id)));
                        });
}

/// Whether @p toolbar has a separator only between two buttons
bool separatesOnlyButtons(const QToolBar& toolbar) {
    const QList<QAction*> actions = toolbar.actions();
    for (qsizetype i = 0; i < actions.size(); ++i) {
        if (actions.at(i)->isSeparator() &&
            (i == 0 || i == actions.size() - 1 || actions.at(i - 1)->isSeparator())) {
            return false;
        }
    }
    return true;
}

/// The item of @p toolbarId in View > Toolbars @p menu
QAction* menuItemOf(const QMenu& menu, const QString& toolbarId) {
    for (QAction* action : menu.findChildren<QAction*>()) {
        if (action->data().toString() == toolbarId) {
            return action;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Versions and Backups toolbar: in the first row after Quick Actions",
          "[gui][toolbar][versions]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();

    QToolBar* versions = manager.getToolbar(ToolbarManager::VERSIONS_TOOLBAR_ID);
    QToolBar* quickActions = manager.getToolbar("quickActions");
    QToolBar* edit = manager.getToolbar("edit");
    REQUIRE(versions != nullptr);
    REQUIRE(quickActions != nullptr);
    REQUIRE(edit != nullptr);
    CHECK(versions->isVisible());
    CHECK(versions->windowTitle() == QStringLiteral("Versions and Backups Toolbar"));
    CHECK(versions->y() == quickActions->y());
    CHECK(versions->x() > quickActions->x());
    CHECK(versions->x() < edit->x());

    // Save Version, Version History, then Backup Now
    const QList<QAction*> actions = versions->actions();
    REQUIRE(actions.size() == 4);
    CHECK(actions.at(0) == registry.getAction(std::string("file.saveVersion")));
    CHECK(actions.at(1) == registry.getAction(std::string("file.versionHistory")));
    CHECK(actions.at(2)->isSeparator());
    CHECK(actions.at(3) == registry.getAction(std::string("tools.backupNow")));

    // Not on Quick Actions as well, whose list keeps them for Customize Toolbars
    CHECK(hasNoVersionButtons(*quickActions));
    CHECK(separatesOnlyButtons(*quickActions));
    const QStringList quickList = manager.getToolbarCommands(QStringLiteral("quickActions"));
    CHECK(quickList.indexOf(QStringLiteral("file.saveVersion")) ==
          quickList.indexOf(QStringLiteral("tools.backupNow")) + 1);
    CHECK(quickList.indexOf(QStringLiteral("file.versionHistory")) ==
          quickList.indexOf(QStringLiteral("tools.backupNow")) + 2);
}

TEST_CASE("Versions and Backups toolbar: its buttons on Quick Actions, as the settings say",
          "[gui][toolbar][versions]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<std::string>(ToolbarManager::VERSION_BUTTONS_KEY,
                              ToolbarManager::VERSION_BUTTONS_QUICK_ACTIONS);
    CommandRegistry& registry = kalahari::test::commands();
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    auto* viewMenu = new QMenu(&window);
    manager.createViewMenuActions(viewMenu);
    window.show();
    QApplication::processEvents();
    QToolBar* versions = manager.getToolbar(ToolbarManager::VERSIONS_TOOLBAR_ID);
    QToolBar* quickActions = manager.getToolbar("quickActions");
    REQUIRE(versions != nullptr);
    REQUIRE(quickActions != nullptr);
    QAction* item = menuItemOf(*viewMenu, QString::fromLatin1(ToolbarManager::VERSIONS_TOOLBAR_ID));
    REQUIRE(item != nullptr);

    // Next to Backup Now on Quick Actions; the toolbar of their own is hidden, in the menus too
    const auto onQuickActions = [&]() {
        CHECK(hasVersionButtons(*quickActions));
        CHECK(separatesOnlyButtons(*quickActions));
        const QList<QAction*> actions = quickActions->actions();
        const qsizetype backup = actions.indexOf(registry.getAction(std::string("tools.backupNow")));
        CHECK(actions.indexOf(registry.getAction(std::string("file.saveVersion"))) == backup + 1);
        CHECK(actions.indexOf(registry.getAction(std::string("file.versionHistory"))) ==
              backup + 2);
        CHECK_FALSE(versions->isVisible());
        CHECK_FALSE(item->isVisible());
        CHECK_FALSE(versions->toggleViewAction()->isVisible());
        QMenu contextMenu;
        manager.fillContextMenu(&contextMenu);
        for (const QAction* action : contextMenu.actions()) {
            CHECK(withoutAccessKey(action->text()) != versions->windowTitle());
        }
    };
    onQuickActions();

    // On a toolbar of their own: it shows, with the buttons, after a change in the settings
    settings.set<std::string>(ToolbarManager::VERSION_BUTTONS_KEY,
                              ToolbarManager::VERSION_BUTTONS_OWN_TOOLBAR);
    QApplication::processEvents();
    CHECK(versions->isVisible());
    CHECK(item->isVisible());
    CHECK(item->isChecked());
    CHECK(versions->toggleViewAction()->isVisible());
    CHECK(hasVersionButtons(*versions));
    CHECK(hasNoVersionButtons(*quickActions));
    CHECK(separatesOnlyButtons(*quickActions));

    settings.set<std::string>(ToolbarManager::VERSION_BUTTONS_KEY,
                              ToolbarManager::VERSION_BUTTONS_QUICK_ACTIONS);
    QApplication::processEvents();
    onQuickActions();
}

TEST_CASE("Versions and Backups toolbar: after Quick Actions in a layout saved before it",
          "[gui][toolbar][versions]") {
    // The layout of an earlier version has no Versions and Backups: Qt would leave it at the
    // end of the second row
    const QByteArray savedLayout = layoutWithoutViewsToolbar();
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<bool>("toolbars.visible.quickActions", true);

    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    REQUIRE(window.restoreState(savedLayout));
    manager.restoreState();
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();

    QToolBar* versions = manager.getToolbar(ToolbarManager::VERSIONS_TOOLBAR_ID);
    QToolBar* quickActions = manager.getToolbar("quickActions");
    QToolBar* edit = manager.getToolbar("edit");
    REQUIRE(versions != nullptr);
    REQUIRE(quickActions != nullptr);
    REQUIRE(edit != nullptr);
    CHECK(versions->isVisible());
    CHECK(quickActions->isVisible());
    CHECK(versions->y() == quickActions->y());
    CHECK(versions->x() > quickActions->x());
    CHECK(versions->x() < edit->x());

    // Once: a layout that has it keeps its place, wherever the writer moved it
    manager.saveState();
    const QToolBar* book = manager.getToolbar("book");
    REQUIRE(book != nullptr);
    window.addToolBar(Qt::TopToolBarArea, versions);  // the end of the last row
    QApplication::processEvents();
    REQUIRE(versions->y() == book->y());
    const QByteArray moved = window.saveState();
    QMainWindow next;
    next.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager nextManager(kalahari::test::commands(), &next);
    nextManager.createToolbars();
    REQUIRE(next.restoreState(moved));
    nextManager.restoreState();
    next.resize(1600, 900);
    next.show();
    QApplication::processEvents();
    CHECK(nextManager.getToolbar(ToolbarManager::VERSIONS_TOOLBAR_ID)->y() ==
          nextManager.getToolbar("book")->y());
}

TEST_CASE("Panels toolbar: by the right edge, shown, in a layout saved while it was hidden at "
          "the top",
          "[gui][toolbar]") {
    // The layout of an earlier version has the Panels toolbar hidden at the top, as its
    // default was then
    const QByteArray savedLayout = layoutWithoutViewsToolbar();
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<bool>("toolbars.visible.quickActions", true);
    settings.set<bool>("toolbars.visible.view", false);
    settings.removeKey("toolbars.panelsByRightEdge");

    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    REQUIRE(window.restoreState(savedLayout));
    manager.restoreState();
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();

    QToolBar* panels = manager.getToolbar("view");
    REQUIRE(panels != nullptr);
    CHECK(window.toolBarArea(panels) == Qt::RightToolBarArea);
    CHECK(panels->orientation() == Qt::Vertical);
    CHECK(panels->isVisible());
    // The other toolbars keep their places
    CHECK(window.toolBarArea(manager.getToolbar("edit")) == Qt::TopToolBarArea);
    CHECK(manager.getToolbar("book")->y() > manager.getToolbar("edit")->y());

    // Once: the writer's own choice is kept after, a hidden toolbar at the top too
    window.addToolBar(Qt::TopToolBarArea, panels);
    panels->hide();
    manager.saveState();
    const QByteArray moved = window.saveState();
    QMainWindow next;
    next.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager nextManager(kalahari::test::commands(), &next);
    nextManager.createToolbars();
    REQUIRE(next.restoreState(moved));
    nextManager.restoreState();
    next.resize(1600, 900);
    next.show();
    QApplication::processEvents();
    CHECK(next.toolBarArea(nextManager.getToolbar("view")) == Qt::TopToolBarArea);
    CHECK(nextManager.getToolbar("view")->isHidden());
}

TEST_CASE("Versions and Backups toolbar: Quick Actions customized before gets the buttons of "
          "the versions after Backup Now",
          "[gui][toolbar][versions]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<std::string>(
        "toolbars.configurations",
        R"({"builtIn":{"quickActions":["file.new","file.save","_SEPARATOR_","tools.backupNow",)"
        R"("_SEPARATOR_","edit.settings"]}})");
    settings.set<int>("toolbars.addedCommands", 4);
    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    CHECK(manager.getToolbarCommands(QStringLiteral("quickActions"))
              .join(QStringLiteral(" | "))
              .toStdString() ==
          "file.new | file.save | _SEPARATOR_ | tools.backupNow | file.saveVersion | "
          "file.versionHistory | _SEPARATOR_ | edit.settings");
}

TEST_CASE("Toolbar manager: the View menu items follow the toolbars and outlive no menu",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    QToolBar* toolbar = manager.getToolbar("views");
    REQUIRE(toolbar != nullptr);

    auto* viewMenu = new QMenu(&window);
    manager.createViewMenuActions(viewMenu);
    QAction* item = nullptr;
    for (QAction* action : viewMenu->findChildren<QAction*>()) {
        if (action->data().toString() == QStringLiteral("views")) {
            item = action;
        }
    }
    REQUIRE(item != nullptr);

    window.show();
    toolbar->setVisible(false);
    CHECK_FALSE(item->isChecked());
    toolbar->setVisible(true);
    CHECK(item->isChecked());

    // A toolbar shown or hidden after its menu is gone no longer reaches the deleted item
    delete viewMenu;
    toolbar->setVisible(false);
    toolbar->setVisible(true);
    CHECK(toolbar->isVisible());
}

TEST_CASE("Panels toolbar: a button for each panel, the Annotations panel too, by the right edge",
          "[gui][toolbar]") {
    // The user's test: the Annotations panel (F9) had no button on the Panels toolbar
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    QToolBar* toolbar = manager.getToolbar("view");
    REQUIRE(toolbar != nullptr);

    // The very actions of View > Panels, so a button is checked with its menu item (the Log
    // button only with its setting, below)
    const QList<QAction*> actions = toolbar->actions();
    for (const char* id : {"view.navigator", "view.properties", "view.paragraph", "view.search",
                           "view.assistant", "view.annotations"}) {
        INFO(id);
        CHECK(actions.contains(registry.getAction(std::string(id))));
        CHECK(kalahari::core::IconRegistry::getInstance().hasIcon(QString::fromLatin1(id)));
    }
    // Next to the Assistant panel, with which it shares the tabs on the right
    CHECK(actions.indexOf(registry.getAction(std::string("view.annotations"))) ==
          actions.indexOf(registry.getAction(std::string("view.assistant"))) + 1);
    // Paragraph and Styles next to Properties, as their tabs
    CHECK(actions.indexOf(registry.getAction(std::string("view.paragraph"))) ==
          actions.indexOf(registry.getAction(std::string("view.properties"))) + 1);

    // Standing by the right edge of the window, shown
    CHECK(window.toolBarArea(toolbar) == Qt::RightToolBarArea);
    CHECK(toolbar->orientation() == Qt::Vertical);
    CHECK_FALSE(toolbar->isHidden());
}

TEST_CASE("Panels toolbar: the Log button only with its setting", "[gui][toolbar]") {
    // The user's test: the Log button is for those who read the log, not for every writer;
    // View > Panels > Log (F4) opens the panel anyway
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();
    auto& settings = kalahari::core::SettingsManager::getInstance();
    struct Back {
        bool shown;
        ~Back() {
            try {
                kalahari::core::SettingsManager::getInstance().set<bool>(
                    ToolbarManager::LOG_BUTTON_KEY, shown);
            } catch (...) {
                std::fputs("The setting of the Log button could not be given back\n", stderr);
            }
        }
    } back{settings.get<bool>(ToolbarManager::LOG_BUTTON_KEY, false)};
    settings.set<bool>(ToolbarManager::LOG_BUTTON_KEY, false);

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    QToolBar* toolbar = manager.getToolbar("view");
    REQUIRE(toolbar != nullptr);
    QAction* log = registry.getAction(std::string("view.log"));
    REQUIRE(log != nullptr);

    // Hidden by default; the list of the toolbar keeps it, for Customize Toolbars
    CHECK_FALSE(toolbar->actions().contains(log));
    CHECK(manager.getToolbarCommands(QStringLiteral("view")).contains(QStringLiteral("view.log")));

    // Settings > Advanced > Log: at its place, the last button
    settings.set<bool>(ToolbarManager::LOG_BUTTON_KEY, true);
    QApplication::processEvents();
    REQUIRE_FALSE(toolbar->actions().isEmpty());
    CHECK(toolbar->actions().last() == log);

    settings.set<bool>(ToolbarManager::LOG_BUTTON_KEY, false);
    QApplication::processEvents();
    CHECK_FALSE(toolbar->actions().contains(log));
    CHECK(toolbar->actions().contains(registry.getAction(std::string("view.annotations"))));
}

TEST_CASE("Toolbar manager: a renamed toolbar stays selected", "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    const QString id = manager.createUserToolbar(QStringLiteral("Mine"));

    dialogs::ToolbarManagerDialog dialog(&manager, &window);
    // The list of toolbars is the one that holds the new toolbar
    QListWidget* list = nullptr;
    for (QListWidget* candidate : dialog.findChildren<QListWidget*>()) {
        for (int i = 0; i < candidate->count(); ++i) {
            if (candidate->item(i)->data(Qt::UserRole).toString() == id) {
                list = candidate;
                list->setCurrentRow(i);
            }
        }
    }
    REQUIRE(list != nullptr);
    QPushButton* rename = nullptr;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("Rename...")) {
            rename = button;
        }
    }
    REQUIRE(rename != nullptr);
    REQUIRE(rename->isEnabled());

    QTimer::singleShot(0, []() {
        auto* input = qobject_cast<dialogs::TextInputDialog*>(QApplication::activeModalWidget());
        REQUIRE(input != nullptr);
        input->findChild<QLineEdit*>()->setText(QStringLiteral("Second"));
        input->accept();
    });
    rename->click();

    REQUIRE(list->currentItem() != nullptr);
    CHECK(list->currentItem()->data(Qt::UserRole).toString() == id);
    CHECK(list->currentItem()->text().endsWith(QStringLiteral("Second")));
    CHECK(rename->isEnabled());

    manager.deleteUserToolbar(id);
}

TEST_CASE("Toolbar manager: Apply and OK save a changed toolbar, Reset to Defaults stands apart",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    const QString id = manager.createUserToolbar(QStringLiteral("Mine"));

    dialogs::ToolbarManagerDialog dialog(&manager, &window);
    dialog.show();
    QApplication::processEvents();
    CHECK(dialog.windowTitle() == QStringLiteral("Customize Toolbars"));
    CHECK(dialog.acceptButton()->text() == QStringLiteral("OK"));
    REQUIRE(dialog.applyButton()->isVisibleTo(&dialog));
    CHECK_FALSE(dialog.applyButton()->isEnabled());

    // Reset to Defaults is no button that closes the dialog
    QPushButton* reset = nullptr;
    QPushButton* add = nullptr;
    for (QPushButton* button : dialog.findChildren<QPushButton*>()) {
        if (button->text() == QStringLiteral("Reset to Defaults")) {
            reset = button;
        } else if (button->text() == QStringLiteral("Add to Toolbar >>")) {
            add = button;
        }
    }
    REQUIRE(reset != nullptr);
    REQUIRE(add != nullptr);
    CHECK(qobject_cast<QDialogButtonBox*>(reset->parentWidget()) == nullptr);
    CHECK(reset->mapTo(&dialog, QPoint(0, 0)).x() <
          dialog.acceptButton()->mapTo(&dialog, QPoint(0, 0)).x());

    // The new toolbar, and the first command of the first category on it
    for (QListWidget* list : dialog.findChildren<QListWidget*>()) {
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->data(Qt::UserRole).toString() == id) {
                list->setCurrentRow(i);
            }
        }
    }
    auto* commands = dialog.findChild<QTreeWidget*>();
    REQUIRE(commands != nullptr);
    REQUIRE(commands->topLevelItemCount() > 0);
    QTreeWidgetItem* command = commands->topLevelItem(0)->child(0);
    REQUIRE(command != nullptr);
    commands->setCurrentItem(command);
    REQUIRE(add->isEnabled());
    add->click();
    const QString commandId = command->data(0, Qt::UserRole).toString();
    CHECK(dialog.applyButton()->isEnabled());
    CHECK(dialog.windowTitle() == QStringLiteral("Customize Toolbars *"));
    CHECK(manager.getToolbarCommands(id).isEmpty());

    SECTION("Apply saves the toolbar and keeps the dialog open") {
        dialog.applyButton()->click();
        CHECK(manager.getToolbarCommands(id) == QStringList{commandId});
        CHECK_FALSE(dialog.applyButton()->isEnabled());
        CHECK(dialog.isVisible());
    }

    SECTION("OK saves the toolbar and closes the dialog") {
        dialog.acceptButton()->click();
        CHECK(manager.getToolbarCommands(id) == QStringList{commandId});
        CHECK(dialog.result() == QDialog::Accepted);
        CHECK_FALSE(dialog.isVisible());
    }

    SECTION("Cancel leaves the toolbar as it was") {
        dialog.cancelButton()->click();
        CHECK(manager.getToolbarCommands(id).isEmpty());
        CHECK(dialog.result() == QDialog::Rejected);
    }

    manager.deleteUserToolbar(id);
}

TEST_CASE("Toolbar manager: the toolbars' own menu locks them, customizes them and resets them",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    const QStringList defaultEdit = manager.getToolbarCommands(QStringLiteral("edit"));
    manager.setToolbarCommands(QStringLiteral("edit"), {QStringLiteral("edit.undo")});
    const QString mine = manager.createUserToolbar(QStringLiteral("Mine"));
    window.show();
    QApplication::processEvents();

    QMenu menu;
    manager.fillContextMenu(&menu);
    const auto item = [&menu](const QString& text) {
        for (QAction* action : menu.actions()) {
            if (withoutAccessKey(action->text()) == text) {
                return action;
            }
        }
        return static_cast<QAction*>(nullptr);
    };
    // Answers the window that the item opens with its button that does its job
    const auto answerWithAccept = []() {
        QTimer::singleShot(0, []() {
            auto* shown = qobject_cast<dialogs::KalahariDialog*>(QApplication::activeModalWidget());
            REQUIRE(shown != nullptr);
            shown->acceptButton()->click();
        });
    };

    SECTION("Lock Toolbar Positions keeps every toolbar in its place, as the settings keep it") {
        const kalahari::test::KeptSetting<bool> locked("toolbars.locked", false);
        const auto& settings = kalahari::core::SettingsManager::getInstance();
        QAction* lock = item(QStringLiteral("Lock Toolbar Positions"));
        REQUIRE(lock != nullptr);
        lock->setChecked(true);
        CHECK_FALSE(manager.getToolbar("edit")->isMovable());
        CHECK(settings.get<bool>("toolbars.locked", false));
        lock->setChecked(false);
        CHECK(manager.getToolbar("edit")->isMovable());
        CHECK_FALSE(settings.get<bool>("toolbars.locked", true));
    }

    SECTION("Customize opens the window of the toolbars, whose OK says the toolbars are saved") {
        QAction* customize = item(QStringLiteral("Customize..."));
        REQUIRE(customize != nullptr);
        answerWithAccept();
        customize->trigger();
        CHECK(window.statusBar()->currentMessage() ==
              QStringLiteral("Toolbar configuration saved"));
    }

    SECTION("Reset to Default, as the writer confirms, brings back the built-in toolbars only") {
        QAction* reset = item(QStringLiteral("Reset to Default"));
        REQUIRE(reset != nullptr);
        answerWithAccept();
        reset->trigger();
        CHECK(manager.getToolbarCommands(QStringLiteral("edit")) == defaultEdit);
        CHECK_FALSE(manager.getToolbarIds().contains(mine));
        CHECK(manager.getToolbar(mine.toStdString()) == nullptr);
    }

    manager.deleteUserToolbar(mine);
    manager.setToolbarCommands(QStringLiteral("edit"), defaultEdit);
}

TEST_CASE("Toolbar manager: a built-in or unknown toolbar is neither renamed nor deleted, and two "
          "toolbars of one name have ids of their own",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();

    CHECK_FALSE(manager.renameUserToolbar(QStringLiteral("edit"), QStringLiteral("Mine")));
    CHECK_FALSE(manager.deleteUserToolbar(QStringLiteral("edit")));
    CHECK_FALSE(manager.renameUserToolbar(QStringLiteral("user_none"), QStringLiteral("Mine")));
    CHECK_FALSE(manager.deleteUserToolbar(QStringLiteral("user_none")));
    CHECK(manager.getToolbarName(QStringLiteral("edit")) == QStringLiteral("Edit Toolbar"));
    CHECK(manager.getToolbarName(QStringLiteral("none")) == QStringLiteral("none"));

    // A toolbar that the manager does not have gets no commands
    manager.setToolbarCommands(QStringLiteral("none"), {QStringLiteral("edit.undo")});
    CHECK_FALSE(manager.getToolbarIds().contains(QStringLiteral("none")));

    const QString first = manager.createUserToolbar(QStringLiteral("Notes"));
    const QString second = manager.createUserToolbar(QStringLiteral("Notes"));
    CHECK(first == QStringLiteral("user_notes"));
    CHECK(second == QStringLiteral("user_notes_1"));
    CHECK(manager.getToolbarName(second) == QStringLiteral("Notes"));
    CHECK(manager.deleteUserToolbar(first));
    CHECK(manager.deleteUserToolbar(second));
}

TEST_CASE("Toolbar manager: the next window has the writer's toolbars, a right click gives their "
          "menu, and the icons take the size of the settings",
          "[gui][toolbar]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    const QString edit = QStringLiteral("edit");
    QString mine;
    {
        QMainWindow window;
        ToolbarManager manager(kalahari::test::commands(), &window);
        manager.createToolbars();
        mine = manager.createUserToolbar(QStringLiteral("Mine"), {QStringLiteral("edit.undo")});
        // A command that the program no longer has, as in a toolbar saved by an older version
        manager.setToolbarCommands(
            edit, {QStringLiteral("edit.undo"), QStringLiteral("no.such.command")});
    }

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    const auto toolbarOf = [&manager](const QString& id) {
        return manager.getToolbar(id.toStdString());
    };
    REQUIRE(toolbarOf(mine) != nullptr);
    CHECK(toolbarOf(mine)->windowTitle() == QStringLiteral("Mine"));
    CHECK(toolbarOf(mine)->actions().size() == 1);
    // The unknown command keeps its place in the toolbar, without a button
    CHECK(manager.getToolbarCommands(edit).size() == 2);
    CHECK(toolbarOf(edit)->actions().size() == 1);

    window.show();
    QApplication::processEvents();
    QStringList items;
    QTimer::singleShot(0, [&items]() {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        REQUIRE(menu != nullptr);
        for (const QAction* action : menu->actions()) {
            items << withoutAccessKey(action->text());
        }
        menu->close();
    });
    emit toolbarOf(edit)->customContextMenuRequested(QPoint(1, 1));
    CHECK(items.contains(QStringLiteral("Lock Toolbar Positions")));
    CHECK(items.contains(QStringLiteral("Mine")));

    auto& art = kalahari::core::ArtProvider::getInstance();
    const int size = art.getIconSize(kalahari::core::IconContext::Toolbar);
    const int larger = size + 8;
    art.setIconSize(kalahari::core::IconContext::Toolbar, larger);
    manager.updateIconSizes();
    for (const QString& id : manager.getToolbarIds()) {
        INFO(id.toStdString());
        CHECK(toolbarOf(id)->iconSize() == QSize(larger, larger));
    }
    art.setIconSize(kalahari::core::IconContext::Toolbar, size);
    CHECK(manager.deleteUserToolbar(mine));
}

namespace {

/// A window as narrow as on a small screen: its toolbars do not fit in their rows (px)
constexpr int NARROW_WINDOW = 720;
/// The height of that window (px)
constexpr int WINDOW_HEIGHT = 400;

/// The size of the toolbar icons for the time of a test, the size before back at its end
class ToolbarIcons {
public:
    explicit ToolbarIcons(int size) { art().setIconSize(kalahari::core::IconContext::Toolbar, size); }
    ~ToolbarIcons() { art().setIconSize(kalahari::core::IconContext::Toolbar, m_before); }
    ToolbarIcons(const ToolbarIcons&) = delete;
    ToolbarIcons& operator=(const ToolbarIcons&) = delete;
    ToolbarIcons(ToolbarIcons&&) = delete;
    ToolbarIcons& operator=(ToolbarIcons&&) = delete;

    /// The size before the test
    [[nodiscard]] static int now() {
        return art().getIconSize(kalahari::core::IconContext::Toolbar);
    }

private:
    static kalahari::core::ArtProvider& art() { return kalahari::core::ArtProvider::getInstance(); }

    int m_before = now();
};

/// Where the arrow of the rest of bar @p bar is, an empty place when it is hidden
QRect arrowOf(const QToolBar& bar) {
    const auto* arrow = bar.findChild<QWidget*>(QStringLiteral("qt_toolbar_ext_button"));
    REQUIRE(arrow != nullptr);
    return arrow->isVisible() ? arrow->geometry() : QRect();
}

}  // namespace

TEST_CASE("Toolbars: after a new size of the icons each bar is laid out for its own width",
          "[gui][toolbar]") {
    // Regression: a bar that laid out its buttons before the window laid out the bars showed
    // a button, Qt then laid out the window at once (QWidgetPrivate::setVisible activates the
    // layouts of the parents) and gave the bar its new width, and the bar ended laying out
    // for its old width: buttons cut off, the arrow of the rest in the middle of the bar
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    QMainWindow listed;
    const QStringList ids = ToolbarManager(kalahari::test::commands(), &listed).getToolbarIds();
    REQUIRE_FALSE(ids.isEmpty());
    for (const QString& id : ids) {
        INFO("The bar laid out first: " << id.toStdString());
        QMainWindow window;
        window.resize(NARROW_WINDOW, WINDOW_HEIGHT);
        ToolbarManager manager(kalahari::test::commands(), &window);
        manager.createToolbars();
        window.show();
        // The window laid out, as before the writer changes the size of the icons
        window.layout()->activate();
        QApplication::processEvents();

        const ToolbarIcons smaller(ToolbarIcons::now() / 2);
        manager.updateIconSizes();
        QToolBar* first = manager.getToolbar(id.toStdString());
        REQUIRE(first != nullptr);
        QCoreApplication::sendPostedEvents(first, QEvent::LayoutRequest);
        QApplication::processEvents();

        for (QToolBar* bar :
             window.findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly)) {
            INFO(bar->objectName().toStdString());
            const QRect arrow = arrowOf(*bar);
            bar->layout()->invalidate();
            bar->layout()->activate();
            CHECK(arrowOf(*bar) == arrow);
        }
    }
}

TEST_CASE("Statistics toolbar: the statistics of writing in one place, shown at the start",
          "[gui][toolbar][statistics]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();

    QMainWindow window;
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();

    QToolBar* toolbar = manager.getToolbar("stats");
    REQUIRE(toolbar != nullptr);
    CHECK(window.toolBarArea(toolbar) == Qt::TopToolBarArea);
    CHECK_FALSE(toolbar->isHidden());
    CHECK(withoutAccessKey(toolbar->windowTitle()) == QStringLiteral("Writing Statistics Toolbar"));

    // The very actions of the menus: the statistics bar and the panel are checked with them
    const QList<QAction*> actions = toolbar->actions();
    REQUIRE(actions.size() == 9);
    CHECK(actions[0] == registry.getAction(std::string("view.showStatsBar")));
    CHECK(actions[1] == registry.getAction(std::string("view.statistics")));
    CHECK(actions[2]->isSeparator());
    CHECK(actions[3] == registry.getAction(std::string("tools.writingGoals")));
    CHECK(actions[4] == registry.getAction(std::string("tools.writingSchedule")));
    CHECK(actions[5] == registry.getAction(std::string("tools.challenges")));
    CHECK(actions[6] == registry.getAction(std::string("tools.addChallenge")));
    CHECK(actions[7]->isSeparator());
    CHECK(actions[8] == registry.getAction(std::string("tools.statsSettings")));

    // The panel keeps its button on the Panels toolbar too; the Views toolbar has none of them
    CHECK(manager.getToolbarCommands(QStringLiteral("view"))
              .contains(QStringLiteral("view.statistics")));
    CHECK_FALSE(manager.getToolbarCommands(QStringLiteral("views"))
                    .contains(QStringLiteral("view.showStatsBar")));
}

TEST_CASE("Statistics toolbar: before Help in a layout saved before it",
          "[gui][toolbar][statistics]") {
    // The layout of an earlier version has no Writing Statistics: Qt would put it after Help
    const QByteArray savedLayout = layoutWithoutViewsToolbar();
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<bool>("toolbars.visible.quickActions", true);
    settings.removeKey("toolbars.visible.stats");

    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    QMainWindow window;
    window.setCentralWidget(new QLabel(QStringLiteral("text")));
    ToolbarManager manager(kalahari::test::commands(), &window);
    manager.createToolbars();
    REQUIRE(window.restoreState(savedLayout));
    manager.restoreState();
    window.resize(1600, 900);
    window.show();
    QApplication::processEvents();

    QToolBar* stats = manager.getToolbar("stats");
    QToolBar* tools = manager.getToolbar("tools");
    QToolBar* help = manager.getToolbar("help");
    REQUIRE(stats != nullptr);
    REQUIRE(tools != nullptr);
    REQUIRE(help != nullptr);
    CHECK(stats->isVisible());
    CHECK(stats->y() == help->y());
    CHECK(stats->x() > tools->x());
    CHECK(stats->x() < help->x());

    // Once: the layout saved now knows it
    manager.saveState();
    CHECK(settings.hasKey("toolbars.visible.stats"));
}

TEST_CASE("View menu: Margin Numbering, a submenu after the text frame border, with the "
          "separator after it",
          "[gui][menu]") {
    registerAllCommands(kalahari::test::commands(), CommandCallbacks{});
    registerAllIcons();
    CommandRegistry& registry = kalahari::test::commands();
    QMainWindow window;
    MenuBuilder builder;
    builder.buildMenuBar(registry, &window);
    QMenu* view = builder.getMenu("VIEW");
    REQUIRE(view != nullptr);

    const QList<QAction*> items = view->actions();
    const qsizetype frame = items.indexOf(registry.getAction(std::string("view.textFrameBorder")));
    REQUIRE(frame >= 0);
    REQUIRE(frame + 2 < items.size());
    QMenu* numbering = items.at(frame + 1)->menu();
    REQUIRE(numbering != nullptr);
    CHECK(numbering->title() == QStringLiteral("Margin &Numbering"));
    CHECK_FALSE(numbering->icon().isNull());
    CHECK(items.at(frame + 2)->isSeparator());

    // The three choices, a separator and the settings
    const QList<QAction*> inside = numbering->actions();
    REQUIRE(inside.size() == 5);
    CHECK(inside[0] == registry.getAction(std::string("view.marginNumbers.none")));
    CHECK(inside[1] == registry.getAction(std::string("view.marginNumbers.lines")));
    CHECK(inside[2] == registry.getAction(std::string("view.marginNumbers.paragraphs")));
    CHECK(inside[3]->isSeparator());
    CHECK(inside[4] == registry.getAction(std::string("view.marginNumbers.settings")));

    // A separator after the last command of a submenu follows the submenu: no menu starts or
    // ends with one, or has two in a row
    std::vector<QMenu*> menus;
    for (QAction* top : window.menuBar()->actions()) {
        if (top->menu() != nullptr) {
            menus.push_back(top->menu());
        }
    }
    for (std::size_t i = 0; i < menus.size(); ++i) {
        const QList<QAction*> actions = menus[i]->actions();
        INFO(menus[i]->title().toStdString());
        REQUIRE_FALSE(actions.isEmpty());
        CHECK_FALSE(actions.first()->isSeparator());
        CHECK_FALSE(actions.last()->isSeparator());
        for (qsizetype j = 0; j < actions.size(); ++j) {
            if (j > 0) {
                CHECK_FALSE((actions[j]->isSeparator() && actions[j - 1]->isSeparator()));
            }
            if (actions[j]->menu() != nullptr) {
                menus.push_back(actions[j]->menu());
            }
        }
    }
}
