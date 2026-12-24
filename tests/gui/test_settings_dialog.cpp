// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_settings_dialog.cpp
/// @brief The settings dialog: lazily built pages, their layout and what Apply writes

#include "kalahari/core/link_roles.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/editor/text_images.h"
#include "kalahari/gui/add_target.h"
#include "kalahari/gui/annotations_coordinator.h"
#include "kalahari/gui/caption_settings.h"
#include "kalahari/gui/material_downloader.h"
#include "kalahari/gui/material_list.h"
#include "kalahari/gui/panels/annotation_colors.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/pdf_files.h"
#include "kalahari/gui/settings/settings_page.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/utils/layout_utils.h"
#include "kalahari/gui/widgets/color_config_widget.h"
#include "kalahari/gui/widgets/length_spin_box.h"
#include "kalahari_tests/mindmap/registered_mind_maps.h"
#include "kalahari_tests/test_support/window_parts.h"
#include "kalahari_tests/timeline/registered_timelines.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json_fwd.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QToolButton>
#include <QTranslator>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kalahari::gui {

namespace {

/// Brings back the theme the test started with
class ThemeRestorer {
public:
    ThemeRestorer()
        : m_name(QString::fromStdString(
              kalahari::core::ThemeManager::getInstance().getCurrentTheme().name))
    {
    }
    ~ThemeRestorer() { kalahari::core::ThemeManager::getInstance().reloadTheme(m_name); }
    ThemeRestorer(const ThemeRestorer&) = delete;
    ThemeRestorer& operator=(const ThemeRestorer&) = delete;
    ThemeRestorer(ThemeRestorer&&) = delete;
    ThemeRestorer& operator=(ThemeRestorer&&) = delete;

private:
    QString m_name;
};

/// The color a label's text is drawn in (its style sheet's, or the palette's)
QColor textColorOf(QLabel* label) {
    label->ensurePolished();
    return label->palette().color(label->foregroundRole());
}

/// The color inside a group box on the window, as it is drawn
QColor groupFillOn(const QColor& window) {
    QGroupBox group;
    QPalette palette = group.palette();
    palette.setColor(QPalette::Window, window);
    group.setPalette(palette);
    group.setAutoFillBackground(true);
    group.resize(80, 80);
    return group.grab().toImage().pixelColor(40, 60);
}

/// Open every page of the dialog (pages are built when first opened)
void openAllPages(SettingsDialog& dialog) {
    auto* tree = dialog.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
        tree->setCurrentItem(*it);
    }
}

/// Open the page with a title under a category ("" for a top-level page)
void openPage(SettingsDialog& dialog, const QString& category, const QString& title) {
    auto* tree = dialog.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);
    for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
        QTreeWidgetItem* parent = (*it)->parent();
        if ((*it)->text(0) == title &&
            (parent != nullptr ? parent->text(0) : QString()) == category) {
            tree->setCurrentItem(*it);
            return;
        }
    }
    FAIL("No page " << title.toStdString());
}

QPushButton* applyButton(SettingsDialog& dialog) {
    REQUIRE(dialog.applyButton()->isVisibleTo(&dialog));
    return dialog.applyButton();
}

ColorConfigWidget* colorWidget(SettingsDialog& dialog, const QString& toolTip) {
    for (ColorConfigWidget* widget : dialog.findChildren<ColorConfigWidget*>()) {
        if (widget->toolTip() == toolTip) {
            return widget;
        }
    }
    return nullptr;
}

/// The layouts of a shown window settle
void settle() {
    for (int pass = 0; pass < 3; ++pass) {
        QApplication::processEvents();
    }
}

/// The list of choices named @p name in @p dialog
QComboBox* choiceList(const QWidget& dialog, const char* name) {
    auto* list = dialog.findChild<QComboBox*>(QLatin1String(name));
    REQUIRE(list != nullptr);
    return list;
}

/// Choose the item of @p list with value @p value, as the writer does
void choose(QComboBox* list, const char* value) {
    const int index = list->findData(QLatin1String(value));
    REQUIRE(index >= 0);
    list->setCurrentIndex(index);
}

/// The program in Polish while it lives: the translation it ships
class Polish {
public:
    Polish() {
        m_loaded = m_translator.load(QStringLiteral(":/i18n/kalahari_pl.qm"));
        if (m_loaded) {
            QCoreApplication::installTranslator(&m_translator);
        }
    }
    ~Polish() { QCoreApplication::removeTranslator(&m_translator); }
    Polish(const Polish&) = delete;
    Polish& operator=(const Polish&) = delete;
    Polish(Polish&&) = delete;
    Polish& operator=(Polish&&) = delete;

    [[nodiscard]] bool loaded() const { return m_loaded; }

private:
    QTranslator m_translator;
    bool m_loaded = false;
};

/// The program's style (Fusion, on every system) while it lives, then the system's style again
class ProgramStyle {
public:
    ProgramStyle()
        : m_systemStyle(QApplication::style()->name()) {
        QApplication::setStyle(QStringLiteral("Fusion"));
    }
    ~ProgramStyle() { QApplication::setStyle(m_systemStyle); }
    ProgramStyle(const ProgramStyle&) = delete;
    ProgramStyle& operator=(const ProgramStyle&) = delete;
    ProgramStyle(ProgramStyle&&) = delete;
    ProgramStyle& operator=(ProgramStyle&&) = delete;

private:
    QString m_systemStyle;
};

void clearThemeColors(const std::string& theme) {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.clearCustomPaletteColorsForTheme(theme);
    settings.clearCustomLogColorsForTheme(theme);
    settings.clearCustomUiColorsForTheme(theme);
    settings.clearCustomIconColorsForTheme(theme);
}

}  // anonymous namespace

TEST_CASE("Settings dialog: pages are built when first opened", "[gui][settings]") {
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    auto* stack = dialog.findChild<QStackedWidget*>();
    REQUIRE(stack != nullptr);
    CHECK(stack->count() == 1);  // The page shown first

    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("Cursor"));
    CHECK(stack->count() == 2);
    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("Cursor"));
    CHECK(stack->count() == 2);
}

TEST_CASE("Settings dialog: the gears of the panels open it at their pages", "[gui][settings]") {
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    auto* tree = dialog.findChild<QTreeWidget*>();
    REQUIRE(tree != nullptr);

    // The gear of the Spelling and Grammar panel: Editor > Spelling
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::SPELLING_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Spelling"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Editor"));

    // The gear of the Repetitions panel: Editor > Repetitions
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::REPETITIONS_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Repetitions"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Editor"));

    // The gear of the Annotations panel: Annotations > General
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::ANNOTATIONS_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("General"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Annotations"));

    // The gear of a list of materials and Kind Settings... of the Navigator: Navigator >
    // Material Kinds; the Add Element window: Navigator > Adding
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::NAVIGATOR_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Material Kinds"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Navigator"));
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::NAVIGATOR_ADDING_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Adding"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Navigator"));

    // The gears of the Link dialog and of the find bar: Editor > Colors, with the colors of
    // links and of the hits
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::EDITOR_COLORS_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Colors"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Editor"));

    // The gear of the group of the versions in the Properties panel: Editor > Versions
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::VERSIONS_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Versions"));
    REQUIRE(tree->currentItem()->parent() != nullptr);
    CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Editor"));

    // The gear of a window of its own of a tab, and Window > Window Settings...: General
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::GENERAL_PAGE)));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("General"));
    CHECK(tree->currentItem()->parent() == nullptr);
    CHECK(dialog.openPage(QString::fromLatin1(SettingsDialog::VERSIONS_PAGE)));

    // A page the dialog does not have leaves the page shown
    CHECK_FALSE(dialog.openPage(QStringLiteral("nowhere")));
    CHECK(tree->currentItem()->text(0) == QStringLiteral("Versions"));
}

TEST_CASE("Settings dialog: no page squeezes its groups", "[gui][settings]") {
    // Regression: the dialog kept its size whatever a page needed, so the groups of
    // Editor > Pages and Margins were squeezed until their fields overlapped, and the
    // description of Editor > General > Typewriter Scrolling was cut off. In the program's
    // style (Fusion) on every system: in the macOS style a group whose fields go under their
    // labels in a narrow window measures a height that depends on the widths measured before
    const ProgramStyle programStyle;
    // With the pages of the modules, Mind Maps and Timelines, as in the program
    const kalahari::test::RegisteredMindMaps mindMaps;
    const kalahari::test::RegisteredTimelines timelines;
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    dialog.resize(dialog.minimumSize());
    dialog.show();
    openAllPages(dialog);
    QApplication::processEvents();

    auto* stack = dialog.findChild<QStackedWidget*>();
    REQUIRE(stack != nullptr);
    REQUIRE(stack->count() > 10);

    for (int index = 0; index < stack->count(); ++index) {
        stack->setCurrentIndex(index);
        dialog.layout()->activate();
        QApplication::processEvents();

        QWidget* page = stack->widget(index);
        if (auto* scrollArea = qobject_cast<QScrollArea*>(page)) {
            page = scrollArea->widget();
        }
        REQUIRE(page != nullptr);
        REQUIRE(page->layout() != nullptr);

        // The page is as tall as its contents need at its width (a word-wrapped label
        // needs more height in a narrower page)
        const int needed = page->hasHeightForWidth()
            ? page->heightForWidth(page->width())
            : page->minimumSizeHint().height();
        INFO("page " << index << ": " << page->height() << " px high, needs " << needed);
        CHECK(page->height() >= needed);
        CHECK(page->width() >= page->minimumSizeHint().width());
    }
}

TEST_CASE("Settings dialog: every page fits the narrowest window, in English and in Polish",
          "[gui][settings]") {
    // The dialog narrowed as far as it goes, as on a small screen (1366x768 at 125% or 150%):
    // a page may scroll down, never sideways. Regression: Editor > General, Pages and Margins
    // and Keyboard Shortcuts were wider than the window in Polish, Keyboard Shortcuts also in
    // English; Mind Maps, the page of a module, in both (407 px), unseen while the test had no
    // modules. In the program's style (Fusion) on every system
    const ProgramStyle programStyle;
    // With the pages of the modules, Mind Maps and Timelines, as in the program
    const kalahari::test::RegisteredMindMaps mindMaps;
    const kalahari::test::RegisteredTimelines timelines;
    // With every row shown: the inner and the outer margin with their preview too
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const bool mirrored = settings.get<bool>("editor.margins.mirrorEnabled");
    settings.set<bool>("editor.margins.mirrorEnabled", true);

    for (const bool inPolish : {false, true}) {
        INFO((inPolish ? "in Polish" : "in English"));
        std::optional<Polish> polish;
        if (inPolish) {
            polish.emplace();
            REQUIRE(polish->loaded());
        }
        SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
        dialog.resize(dialog.minimumSize());
        dialog.show();
        auto* tree = dialog.findChild<QTreeWidget*>();
        auto* stack = dialog.findChild<QStackedWidget*>();
        REQUIRE(tree != nullptr);
        REQUIRE(stack != nullptr);

        int pages = 0;
        for (QTreeWidgetItemIterator it(tree); *it != nullptr; ++it) {
            INFO("page " << (*it)->text(0).toStdString());
            tree->setCurrentItem(*it);
            settle();
            const auto* scrollArea = qobject_cast<QScrollArea*>(stack->currentWidget());
            REQUIRE(scrollArea != nullptr);
            REQUIRE(scrollArea->widget() != nullptr);
            // The advanced settings shown too
            for (auto* advanced : scrollArea->widget()->findChildren<QToolButton*>(
                     QStringLiteral("advancedSettings"))) {
                advanced->setChecked(true);
            }
            settle();
            CHECK(scrollArea->widget()->minimumSizeHint().width() <=
                  scrollArea->viewport()->width());
            CHECK_FALSE(scrollArea->horizontalScrollBar()->isVisible());
            ++pages;
        }
        CHECK(pages > 20);
    }
    settings.set<bool>("editor.margins.mirrorEnabled", mirrored);
}

TEST_CASE("Settings dialog: the settings changed seldom wait under Advanced Settings",
          "[gui][settings]") {
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    dialog.show();
    const auto advancedOf = [&dialog]() {
        auto* stack = dialog.findChild<QStackedWidget*>();
        REQUIRE(stack != nullptr);
        auto* button = stack->currentWidget()->findChild<QToolButton*>(
            QStringLiteral("advancedSettings"));
        REQUIRE(button != nullptr);
        return button;
    };

    // Appearance > Theme: the colors of the parts of the program; the icon colors in view
    openPage(dialog, QStringLiteral("Appearance"), QStringLiteral("Theme"));
    settle();
    ColorConfigWidget* window =
        colorWidget(dialog, QStringLiteral("General background color for windows and panels"));
    ColorConfigWidget* primary =
        colorWidget(dialog, QStringLiteral("Primary icon color used for main icon elements"));
    REQUIRE(window != nullptr);
    REQUIRE(primary != nullptr);
    QToolButton* advanced = advancedOf();
    CHECK(advanced->isVisible());
    CHECK(advanced->focusPolicy() == Qt::StrongFocus);
    CHECK(primary->isVisible());
    CHECK_FALSE(window->isVisible());
    advanced->click();
    CHECK(window->isVisible());
    advanced->click();
    CHECK_FALSE(window->isVisible());

    // Editor > Pages and Margins: the border of the text frame
    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("Pages and Margins"));
    settle();
    QCheckBox* frame = nullptr;
    for (QCheckBox* box : dialog.findChildren<QCheckBox*>()) {
        if (box->text() == QStringLiteral("Show text frame border")) {
            frame = box;
        }
    }
    REQUIRE(frame != nullptr);
    CHECK_FALSE(frame->isVisible());
    advancedOf()->click();
    CHECK(frame->isVisible());
}

TEST_CASE("Settings dialog: Apply writes only the changed options", "[gui][settings]") {
    // Regression: Apply wrote every option, including all theme colors, so the theme's
    // own colors were frozen into the settings file and later theme fixes never showed
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string theme = settings.getTheme();
    clearThemeColors(theme);
    settings.setLanguage("en");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openAllPages(dialog);
    CHECK_FALSE(dialog.hasChanges());

    QStringList applied;
    int appliedCount = 0;
    QObject::connect(&dialog, &SettingsDialog::settingsApplied, [&](const QStringList& keys) {
        applied = keys;
        ++appliedCount;
    });

    // Change only the language
    QComboBox* language = nullptr;
    for (QComboBox* combo : dialog.findChildren<QComboBox*>()) {
        if (combo->findData("pl") >= 0) {
            language = combo;
        }
    }
    REQUIRE(language != nullptr);
    language->setCurrentIndex(language->findData("pl"));
    CHECK(dialog.hasChanges());
    applyButton(dialog)->click();

    CHECK(appliedCount == 1);
    CHECK(applied == QStringList{QStringLiteral("ui.language")});
    CHECK(settings.getLanguage() == "pl");
    CHECK_FALSE(settings.hasCustomPaletteColorsForTheme(theme));
    CHECK_FALSE(settings.hasCustomLogColorsForTheme(theme));
    CHECK_FALSE(settings.hasCustomUiColorsForTheme(theme));
    CHECK_FALSE(settings.hasCustomIconColorsForTheme(theme));

    // Nothing changed since the last Apply: nothing is applied again
    CHECK_FALSE(dialog.hasChanges());
    applyButton(dialog)->click();
    CHECK(appliedCount == 1);

    settings.setLanguage("en");
}

TEST_CASE("Settings dialog: OK writes the changes and closes, Apply keeps it open", "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.setLanguage("en");
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    CHECK(dialog.windowTitle() == QStringLiteral("Settings"));
    openAllPages(dialog);

    QStringList applied;
    QObject::connect(&dialog, &SettingsDialog::settingsApplied,
                     [&applied](const QStringList& keys) { applied += keys; });
    QComboBox* language = nullptr;
    for (QComboBox* combo : dialog.findChildren<QComboBox*>()) {
        if (combo->findData("pl") >= 0) {
            language = combo;
        }
    }
    REQUIRE(language != nullptr);

    dialog.show();
    language->setCurrentIndex(language->findData("pl"));
    applyButton(dialog)->click();
    CHECK(dialog.isVisible());
    CHECK(applied == QStringList{QStringLiteral("ui.language")});

    language->setCurrentIndex(language->findData("en"));
    dialog.acceptButton()->click();
    CHECK_FALSE(dialog.isVisible());
    CHECK(dialog.result() == QDialog::Accepted);
    CHECK(applied == (QStringList{QStringLiteral("ui.language"), QStringLiteral("ui.language")}));
    CHECK(settings.getLanguage() == "en");
}

TEST_CASE("Settings dialog: the Annotations page has the author and the size of the marks",
          "[gui][settings]") {
    // The user's test: the size of the marks was lost in Editor > General. The annotations
    // have a page of their own, with the author of new ones as well.
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<std::string>("annotations.author", "");
    settings.set<int>("editor.annotationMarkSize", 100);

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Annotations"), QStringLiteral("General"));
    auto* author = dialog.findChild<QLineEdit*>(QStringLiteral("annotationsAuthor"));
    auto* markSize = dialog.findChild<QSpinBox*>(QStringLiteral("annotationsMarkSize"));
    REQUIRE(author != nullptr);
    REQUIRE(markSize != nullptr);
    CHECK(author->text().isEmpty());
    // An empty field says what goes in it: no one is put in its place
    CHECK(author->placeholderText() == QStringLiteral("Your name or pen name"));
    CHECK(markSize->value() == 100);
    CHECK_FALSE(dialog.hasChanges());

    QStringList applied;
    QObject::connect(&dialog, &SettingsDialog::settingsApplied,
                     [&applied](const QStringList& keys) { applied = keys; });
    author->setText(QStringLiteral("Anna Nowak"));
    markSize->setValue(150);
    CHECK(dialog.hasChanges());
    applyButton(dialog)->click();
    CHECK(applied.contains(QStringLiteral("annotations.author")));
    CHECK(applied.contains(QStringLiteral("editor.annotationMarkSize")));
    CHECK(settings.get<std::string>("annotations.author") == "Anna Nowak");
    CHECK(settings.get<int>("editor.annotationMarkSize") == 150);
    CHECK(AnnotationsCoordinator::author() == QStringLiteral("Anna Nowak"));

    // The size of the marks is no longer in Editor > General
    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("General"));
    auto* stack = dialog.findChild<QStackedWidget*>();
    REQUIRE(stack != nullptr);
    for (const QSpinBox* spin : stack->currentWidget()->findChildren<QSpinBox*>()) {
        CHECK(spin->suffix() != QStringLiteral(" %"));
    }
}

TEST_CASE("Settings dialog: the Plot Board page chooses the scenes of the board",
          "[gui][settings][plotboard]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto before = settings.get<std::string>("plotBoard.scenes", "both");
    settings.set<std::string>("plotBoard.scenes", "both");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Book Plan"));
    auto* scenes = dialog.findChild<QComboBox*>(QStringLiteral("plotBoardScenes"));
    REQUIRE(scenes != nullptr);
    CHECK(scenes->currentData().toString() == QStringLiteral("both"));
    CHECK(scenes->count() == 3);
    CHECK_FALSE(dialog.hasChanges());

    scenes->setCurrentIndex(scenes->findData(QStringLiteral("plan")));
    CHECK(dialog.hasChanges());
    CHECK(dialog.applyChanges() == QStringList{QStringLiteral("plotBoard.scenes")});
    CHECK(settings.get<std::string>("plotBoard.scenes") == "plan");
    // The colors of the cards and the backgrounds of the board are those of the theme
    auto* stack = dialog.findChild<QStackedWidget*>();
    REQUIRE(stack != nullptr);
    CHECK(stack->currentWidget()->findChildren<kalahari::gui::ColorConfigWidget*>().size() == 12);

    settings.set<std::string>("plotBoard.scenes", before);
}

TEST_CASE("Settings dialog: the Plot Board page chooses the view, the cards and the outline",
          "[gui][settings][plotboard]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto startView = settings.get<std::string>("plotBoard.startView", "last");
    const auto backgroundBefore = settings.get<std::string>("plotBoard.background", "theme");
    const bool time = settings.get<bool>("plotBoard.fields.time", false);
    const bool words = settings.get<bool>("plotBoard.outline.words", true);
    settings.set<std::string>("plotBoard.startView", "last");
    settings.set<std::string>("plotBoard.background", "parquet");  // unknown: the theme's
    settings.set<bool>("plotBoard.fields.time", false);
    settings.set<bool>("plotBoard.outline.words", true);

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Book Plan"));
    QComboBox* view = choiceList(dialog, "plotBoard.startView");
    QComboBox* background = choiceList(dialog, "plotBoard.background");
    auto* timeField = dialog.findChild<QCheckBox*>(QStringLiteral("plotBoard.fields.time"));
    auto* wordsColumn = dialog.findChild<QCheckBox*>(QStringLiteral("plotBoard.outline.words"));
    REQUIRE(timeField != nullptr);
    REQUIRE(wordsColumn != nullptr);
    CHECK(view->currentData().toString() == QStringLiteral("last"));
    CHECK(background->currentData().toString() == QStringLiteral("theme"));
    CHECK_FALSE(timeField->isChecked());
    CHECK(wordsColumn->isChecked());
    // Seven fields of the cards, seven columns of the outline besides the title
    CHECK(dialog.findChildren<QCheckBox*>(QRegularExpression(
                                              QStringLiteral("^plotBoard\\.fields\\.")))
              .size() == 7);
    CHECK(dialog.findChildren<QCheckBox*>(QRegularExpression(
                                              QStringLiteral("^plotBoard\\.outline\\.")))
              .size() == 7);
    CHECK_FALSE(dialog.hasChanges());

    choose(view, "outline");
    choose(background, "cork");
    timeField->click();
    wordsColumn->click();
    CHECK(dialog.hasChanges());
    const QStringList applied = dialog.applyChanges();
    CHECK(applied.contains(QStringLiteral("plotBoard.startView")));
    CHECK(applied.contains(QStringLiteral("plotBoard.background")));
    CHECK(applied.contains(QStringLiteral("plotBoard.fields.time")));
    CHECK(applied.contains(QStringLiteral("plotBoard.outline.words")));
    CHECK(settings.get<std::string>("plotBoard.startView") == "outline");
    CHECK(settings.get<std::string>("plotBoard.background") == "cork");
    CHECK(settings.get<bool>("plotBoard.fields.time"));
    CHECK_FALSE(settings.get<bool>("plotBoard.outline.words"));

    settings.set<std::string>("plotBoard.startView", startView);
    settings.set<std::string>("plotBoard.background", backgroundBefore);
    settings.set<bool>("plotBoard.fields.time", time);
    settings.set<bool>("plotBoard.outline.words", words);
}

TEST_CASE("Settings dialog: the Plot Board page shows the sections and renumbers the titles",
          "[gui][settings][plotboard]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const bool sections = settings.get<bool>("plotBoard.showSections", false);
    const auto renumber = settings.get<std::string>("plotBoard.renumber", "ask");
    settings.set<bool>("plotBoard.showSections", false);
    settings.set<std::string>("plotBoard.renumber", "sometimes");  // unknown: offered on the bar

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Book Plan"));
    auto* shown = dialog.findChild<QCheckBox*>(QStringLiteral("plotBoard.showSections"));
    QComboBox* renumberList = choiceList(dialog, "plotBoard.renumber");
    REQUIRE(shown != nullptr);
    CHECK(renumberList->count() == 3);
    CHECK_FALSE(shown->isChecked());
    CHECK(renumberList->currentData().toString() == QStringLiteral("ask"));
    CHECK_FALSE(dialog.hasChanges());

    shown->click();
    choose(renumberList, "auto");
    const QStringList applied = dialog.applyChanges();
    CHECK(applied.contains(QStringLiteral("plotBoard.showSections")));
    CHECK(applied.contains(QStringLiteral("plotBoard.renumber")));
    CHECK(settings.get<bool>("plotBoard.showSections"));
    CHECK(settings.get<std::string>("plotBoard.renumber") == "auto");

    settings.set<bool>("plotBoard.showSections", sections);
    settings.set<std::string>("plotBoard.renumber", renumber);
}

TEST_CASE("Settings dialog: the Navigator page chooses the commands that add in the menus",
          "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string before =
        settings.get<std::string>(NavigatorPanel::ADD_COMMANDS_SETTING, "named");
    settings.set<std::string>(NavigatorPanel::ADD_COMMANDS_SETTING, "named");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    QComboBox* commands = choiceList(dialog, "navigatorAddCommands");
    CHECK(commands->currentData().toString() == QStringLiteral("named"));
    CHECK_FALSE(dialog.hasChanges());

    choose(commands, "single");
    CHECK(dialog.hasChanges());
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::ADD_COMMANDS_SETTING)});
    CHECK(settings.get<std::string>(NavigatorPanel::ADD_COMMANDS_SETTING) == "single");

    // Opened again, the page shows the stored choice
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    CHECK(choiceList(again, "navigatorAddCommands")->currentData().toString() ==
          QStringLiteral("single"));

    settings.set<std::string>(NavigatorPanel::ADD_COMMANDS_SETTING, before);
}

TEST_CASE("Settings dialog: the Navigator page chooses the top of the Add Element window",
          "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string before =
        settings.get<std::string>(NavigatorPanel::ADD_WINDOW_SETTING, "sections");
    settings.set<std::string>(NavigatorPanel::ADD_WINDOW_SETTING, "sections");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    QComboBox* window = choiceList(dialog, "navigatorAddWindow");
    CHECK(window->currentData().toString() == QStringLiteral("sections"));
    CHECK(NavigatorPanel::addChooser() == kalahari::gui::AddChooser::Sections);

    // A choice of its own, apart from the commands of the menus
    QComboBox* commands = choiceList(dialog, "navigatorAddCommands");
    const QString commandsBefore = commands->currentData().toString();
    choose(window, "place");
    CHECK(commands->currentData().toString() == commandsBefore);
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::ADD_WINDOW_SETTING)});
    CHECK(settings.get<std::string>(NavigatorPanel::ADD_WINDOW_SETTING) == "place");
    CHECK(NavigatorPanel::addChooser() == kalahari::gui::AddChooser::None);
    choose(window, "book");
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::ADD_WINDOW_SETTING)});
    CHECK(NavigatorPanel::addChooser() == kalahari::gui::AddChooser::Book);

    // Opened again, the page shows the stored choice
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    CHECK(choiceList(again, "navigatorAddWindow")->currentData().toString() ==
          QStringLiteral("book"));

    settings.set<std::string>(NavigatorPanel::ADD_WINDOW_SETTING, before);
}

TEST_CASE("Settings dialog: the Materials page chooses how a material opens",
          "[gui][settings][materials]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string before =
        settings.get<std::string>(NavigatorPanel::OPEN_MATERIALS_SETTING, "card");
    settings.set<std::string>(NavigatorPanel::OPEN_MATERIALS_SETTING, "card");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Materials"));
    QComboBox* open = choiceList(dialog, "materialsOpenPictures");
    CHECK(open->currentData().toString() == QStringLiteral("card"));

    // A choice of its own, apart from those of the pages and of the PDF files
    QComboBox* pages = choiceList(dialog, "materialsOpenPages");
    QComboBox* pdf = choiceList(dialog, "materialsOpenPdf");
    const QString pagesBefore = pages->currentData().toString();
    const QString pdfBefore = pdf->currentData().toString();
    choose(open, "system");
    CHECK(pages->currentData().toString() == pagesBefore);
    CHECK(pdf->currentData().toString() == pdfBefore);
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::OPEN_MATERIALS_SETTING)});
    CHECK(settings.get<std::string>(NavigatorPanel::OPEN_MATERIALS_SETTING) == "system");

    // Opened again, the page shows the stored choice
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QString(), QStringLiteral("Materials"));
    CHECK(choiceList(again, "materialsOpenPictures")->currentData().toString() ==
          QStringLiteral("system"));

    // The pages of the Navigator have them no more
    openAllPages(again);
    CHECK(again.findChild<QComboBox*>(QStringLiteral("navigatorOpenMaterials")) == nullptr);
    CHECK(again.findChild<QComboBox*>(QStringLiteral("navigatorOpenPages")) == nullptr);

    settings.set<std::string>(NavigatorPanel::OPEN_MATERIALS_SETTING, before);
}

TEST_CASE("Settings dialog: the Navigator page says whether links name paragraphs",
          "[gui][settings][links]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const bool before = settings.get<bool>(kalahari::core::LinkRoles::PARAGRAPHS_SETTING, true);
    settings.set<bool>(kalahari::core::LinkRoles::PARAGRAPHS_SETTING, true);

    // They do, as usual
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Material Lists"));
    auto* paragraphs = dialog.findChild<QCheckBox*>(QStringLiteral("navigatorLinkParagraphs"));
    REQUIRE(paragraphs != nullptr);
    CHECK(paragraphs->isChecked());

    // Turned off, the links name none
    paragraphs->click();
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(kalahari::core::LinkRoles::PARAGRAPHS_SETTING)});
    CHECK_FALSE(kalahari::core::LinkRoles::paragraphsShown());

    // Opened again, the page shows it
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Navigator"), QStringLiteral("Material Lists"));
    auto* paragraphsAgain =
        again.findChild<QCheckBox*>(QStringLiteral("navigatorLinkParagraphs"));
    REQUIRE(paragraphsAgain != nullptr);
    CHECK_FALSE(paragraphsAgain->isChecked());

    settings.set<bool>(kalahari::core::LinkRoles::PARAGRAPHS_SETTING, before);
}

TEST_CASE("Settings dialog: the Navigator page chooses what the Materials show and where a "
          "list of materials opens", "[gui][settings][materials]") {
    using kalahari::gui::MaterialList;
    auto& settings = kalahari::core::SettingsManager::getInstance();

    // The usual ones: the kinds with their numbers, each on a tab of its own
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Material Lists"));
    QComboBox* tree = choiceList(dialog, "navigatorMaterialsTree");
    QComboBox* tabs = choiceList(dialog, "navigatorMaterialsTabs");
    CHECK(tree->currentData().toString() == QStringLiteral("types"));
    CHECK(tabs->currentData().toString() == QStringLiteral("own"));
    CHECK_FALSE(NavigatorPanel::materialsExpandable());
    CHECK(MaterialList::ownTabs());

    // Each list is a choice of its own
    choose(tree, "expand");
    CHECK(tabs->currentData().toString() == QStringLiteral("own"));
    choose(tabs, "one");
    CHECK(tree->currentData().toString() == QStringLiteral("expand"));
    const QStringList written = dialog.applyChanges();
    CHECK(written.size() == 2);
    CHECK(written.contains(QString::fromLatin1(NavigatorPanel::MATERIALS_TREE_SETTING)));
    CHECK(written.contains(QString::fromLatin1(MaterialList::TABS_SETTING)));
    CHECK(settings.get<std::string>(NavigatorPanel::MATERIALS_TREE_SETTING) == "expand");
    CHECK(settings.get<std::string>(MaterialList::TABS_SETTING) == "one");
    CHECK(NavigatorPanel::materialsExpandable());
    CHECK_FALSE(MaterialList::ownTabs());

    // Opened again, the page shows the stored choices
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Navigator"), QStringLiteral("Material Lists"));
    CHECK(choiceList(again, "navigatorMaterialsTree")->currentData().toString() ==
          QStringLiteral("expand"));
    CHECK(choiceList(again, "navigatorMaterialsTabs")->currentData().toString() ==
          QStringLiteral("one"));
}

TEST_CASE("Settings dialog: a choice is a list with the note of the chosen item under it, and "
          "no page has radio buttons", "[gui][settings]") {
    // Regression: the columns of radio buttons with a note under each ran into one another
    const ProgramStyle programStyle;
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    dialog.resize(900, 700);
    dialog.show();
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Material Lists"));
    settle();

    // The note under the list, in line with it, says what the chosen item means
    QComboBox* tree = choiceList(dialog, "navigatorMaterialsTree");
    choose(tree, "types");
    auto* group = qobject_cast<QGroupBox*>(tree->parentWidget());
    REQUIRE(group != nullptr);
    auto* form = qobject_cast<QFormLayout*>(group->layout());
    REQUIRE(form != nullptr);
    int row = -1;
    QFormLayout::ItemRole role = QFormLayout::FieldRole;
    form->getWidgetPosition(tree, &row, &role);
    REQUIRE(row >= 0);
    QLayoutItem* under = form->itemAt(row + 1, QFormLayout::FieldRole);
    REQUIRE(under != nullptr);
    auto* note = qobject_cast<QLabel*>(under->widget());
    REQUIRE(note != nullptr);
    CHECK(note->text().startsWith(QStringLiteral("The list of a kind opens on a tab")));
    CHECK(tree->accessibleDescription() == note->text());
    settle();
    CHECK(note->mapTo(group, QPoint()).x() == tree->mapTo(group, QPoint()).x());
    CHECK(note->mapTo(group, QPoint()).y() >= tree->mapTo(group, QPoint(0, tree->height())).y());
    choose(tree, "expand");
    CHECK(note->text().startsWith(QStringLiteral("Each kind also has its materials under it")));
    CHECK(tree->accessibleDescription() == note->text());

    // Every page: lists, no radio buttons
    QTreeWidget* pages = dialog.findChild<QTreeWidget*>();
    REQUIRE(pages != nullptr);
    for (QTreeWidgetItemIterator item(pages); *item != nullptr; ++item) {
        pages->setCurrentItem(*item);
    }
    settle();
    const QList<QRadioButton*> radios = dialog.findChildren<QRadioButton*>();
    for (const QRadioButton* radio : radios) {
        INFO("a radio button: " << radio->text().toStdString());
    }
    CHECK(radios.isEmpty());
}

TEST_CASE("Settings dialog: the Materials page chooses how pages and PDF files open",
          "[gui][settings][materials]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string pagesBefore =
        settings.get<std::string>(NavigatorPanel::OPEN_PAGES_SETTING, "browser");
    const auto pdfBefore = settings.get<std::string>(PdfFiles::OPEN_SETTING, "preview");
    settings.set<std::string>(NavigatorPanel::OPEN_PAGES_SETTING, "browser");
    settings.set<std::string>(PdfFiles::OPEN_SETTING, "preview");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Materials"));
    QComboBox* pages = choiceList(dialog, "materialsOpenPages");
    QComboBox* pdf = choiceList(dialog, "materialsOpenPdf");
    // The usual ones: the browser, and the preview of the program
    CHECK(pages->currentData().toString() == QStringLiteral("browser"));
    CHECK(pdf->currentData().toString() == QLatin1String(PdfFiles::PREVIEW));
    // Without the preview of PDF files it cannot be chosen
    auto* pdfItems = qobject_cast<QStandardItemModel*>(pdf->model());
    REQUIRE(pdfItems != nullptr);
    CHECK(pdfItems->item(0)->isEnabled() == PdfFiles::previewAvailable());

    choose(pages, "card");
    choose(pdf, PdfFiles::SYSTEM);
    const QStringList written = dialog.applyChanges();
    CHECK(written.size() == 2);
    CHECK(written.contains(QString::fromLatin1(NavigatorPanel::OPEN_PAGES_SETTING)));
    CHECK(written.contains(QString::fromLatin1(PdfFiles::OPEN_SETTING)));
    CHECK(settings.get<std::string>(NavigatorPanel::OPEN_PAGES_SETTING) == "card");
    CHECK(settings.get<std::string>(PdfFiles::OPEN_SETTING) == "system");
    CHECK_FALSE(PdfFiles::opensInPreview());

    // Opened again, the page shows the stored choices
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QString(), QStringLiteral("Materials"));
    CHECK(choiceList(again, "materialsOpenPages")->currentData().toString() ==
          QStringLiteral("card"));
    CHECK(choiceList(again, "materialsOpenPdf")->currentData().toString() ==
          QLatin1String(PdfFiles::SYSTEM));

    settings.set<std::string>(NavigatorPanel::OPEN_PAGES_SETTING, pagesBefore);
    settings.set<std::string>(PdfFiles::OPEN_SETTING, pdfBefore);
}

TEST_CASE("Settings dialog: the Materials page allows the highlights of PDF files, on at "
          "first",
          "[gui][settings][materials][highlights]") {
    // Test of 22.11: nothing keeps them off at first (the PDF file stays as it is)
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const bool before = settings.get<bool>(PdfFiles::HIGHLIGHTS_SETTING, true);
    settings.removeKey(PdfFiles::HIGHLIGHTS_SETTING);  // the default
    CHECK(PdfFiles::highlightsOn());
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Materials"));
    auto* highlights = dialog.findChild<QCheckBox*>(QStringLiteral("materialsPdfHighlights"));
    REQUIRE(highlights != nullptr);
    CHECK(highlights->isChecked());
    CHECK(highlights->isEnabled() == PdfFiles::previewAvailable());
    if (PdfFiles::previewAvailable()) {
        highlights->click();
        CHECK(dialog.applyChanges().size() == 1);
        CHECK_FALSE(PdfFiles::highlightsOn());
    }
    settings.set<bool>(PdfFiles::HIGHLIGHTS_SETTING, before);
}

TEST_CASE("Settings dialog: the Materials page sets the preview of PDF files",
          "[gui][settings][materials]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::map<std::string, std::string> keys{
        {PdfFiles::LAYOUT_SETTING, "continuous"}, {PdfFiles::DARK_SETTING, "file"},
        {PdfFiles::ZOOM_SETTING, "pageWidth"}, {PdfFiles::SIDE_SETTING, "bookmarks"}};
    std::map<std::string, std::string> before;
    for (const auto& [key, value] : keys) {
        before[key] = settings.get<std::string>(key, value);
        settings.set<std::string>(key, value);
    }
    const bool lastPageBefore = settings.get<bool>(PdfFiles::LAST_PAGE_SETTING, true);
    settings.set<bool>(PdfFiles::LAST_PAGE_SETTING, true);

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QString(), QStringLiteral("Materials"));
    QComboBox* layout = choiceList(dialog, "materialsPdfLayout");
    QComboBox* dark = choiceList(dialog, "materialsPdfDark");
    auto* zoom = dialog.findChild<QComboBox*>(QStringLiteral("materialsPdfZoom"));
    auto* side = dialog.findChild<QComboBox*>(QStringLiteral("materialsPdfSide"));
    auto* lastPage = dialog.findChild<QCheckBox*>(QStringLiteral("materialsPdfLastPage"));
    REQUIRE(zoom != nullptr);
    REQUIRE(side != nullptr);
    REQUIRE(lastPage != nullptr);
    // The usual ones: one under another, as in the file, the width of the page, the bookmarks
    CHECK(layout->currentData().toString() == QLatin1String(PdfFiles::CONTINUOUS));
    CHECK(dark->currentData().toString() == QLatin1String(PdfFiles::AS_FILE));
    CHECK(zoom->currentData().toString() == QLatin1String(PdfFiles::PAGE_WIDTH));
    CHECK(side->currentData().toString() == QLatin1String(PdfFiles::BOOKMARKS));
    CHECK(lastPage->isChecked());
    auto* showColors = dialog.findChild<QPushButton*>(QStringLiteral("materialsShowEditorColors"));
    REQUIRE(showColors != nullptr);

    if (!PdfFiles::previewAvailable()) {
        // Without the preview of PDF files its settings wait, dimmed
        CHECK_FALSE(layout->isEnabled());
        CHECK_FALSE(zoom->isEnabled());
        CHECK_FALSE(lastPage->isEnabled());
        CHECK_FALSE(showColors->isEnabled());
        CHECK(dialog.applyChanges().isEmpty());
    } else {
        choose(layout, PdfFiles::TWO);
        choose(dark, PdfFiles::INVERTED);
        zoom->setCurrentIndex(zoom->findData(QString::fromLatin1(PdfFiles::LAST)));
        side->setCurrentIndex(side->findData(QString::fromLatin1(PdfFiles::HIDDEN)));
        lastPage->click();
        const QStringList written = dialog.applyChanges();
        CHECK(written.size() == 5);
        CHECK(settings.get<std::string>(PdfFiles::LAYOUT_SETTING) == "two");
        CHECK(settings.get<std::string>(PdfFiles::DARK_SETTING) == "invert");
        CHECK(settings.get<std::string>(PdfFiles::ZOOM_SETTING) == "last");
        CHECK(settings.get<std::string>(PdfFiles::SIDE_SETTING) == "hidden");
        CHECK_FALSE(settings.get<bool>(PdfFiles::LAST_PAGE_SETTING));

        // The colors are those of the editor: its page opens
        auto* tree = dialog.findChild<QTreeWidget*>();
        REQUIRE(tree != nullptr);
        showColors->click();
        REQUIRE(tree->currentItem() != nullptr);
        CHECK(tree->currentItem()->text(0) == QStringLiteral("Colors"));
        REQUIRE(tree->currentItem()->parent() != nullptr);
        CHECK(tree->currentItem()->parent()->text(0) == QStringLiteral("Editor"));
    }

    for (const auto& [key, value] : before) {
        settings.set<std::string>(key, value);
    }
    settings.set<bool>(PdfFiles::LAST_PAGE_SETTING, lastPageBefore);
}

TEST_CASE("Settings dialog: the Navigator page chooses what a drop gives", "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string quickBefore =
        settings.get<std::string>(NavigatorPanel::QUICK_MATERIALS_SETTING, "link");
    settings.set<std::string>(NavigatorPanel::QUICK_MATERIALS_SETTING, "link");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    QComboBox* quick = choiceList(dialog, "navigatorQuickMaterials");
    QComboBox* window = choiceList(dialog, "navigatorAddWindow");
    // The usual one: at once with the link
    CHECK(quick->currentData().toString() == QStringLiteral("link"));

    // A choice of its own, apart from that of the Add Element window
    const QString windowBefore = window->currentData().toString();
    choose(quick, "window");
    CHECK(window->currentData().toString() == windowBefore);
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::QUICK_MATERIALS_SETTING)});
    CHECK(settings.get<std::string>(NavigatorPanel::QUICK_MATERIALS_SETTING) == "window");
    CHECK(NavigatorPanel::quickMaterials() == QStringLiteral("window"));

    choose(quick, "add");
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromLatin1(NavigatorPanel::QUICK_MATERIALS_SETTING)});
    CHECK(settings.get<std::string>(NavigatorPanel::QUICK_MATERIALS_SETTING) == "add");

    // Opened again, the page shows the stored choice
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Navigator"), QStringLiteral("Adding"));
    CHECK(choiceList(again, "navigatorQuickMaterials")->currentData().toString() ==
          QStringLiteral("add"));

    settings.set<std::string>(NavigatorPanel::QUICK_MATERIALS_SETTING, quickBefore);
}

TEST_CASE("Settings dialog: Network > Materials chooses the downloads of the materials",
          "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string before = settings.get<std::string>(MaterialDownloader::SETTING, "ask");
    settings.set<std::string>(MaterialDownloader::SETTING, "ask");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Network"), QStringLiteral("Materials"));
    QComboBox* downloads = choiceList(dialog, "networkDownloads");
    CHECK(downloads->currentData().toString() == QStringLiteral("ask"));
    CHECK(MaterialDownloader::policy() == MaterialDownloader::Policy::Ask);

    choose(downloads, "never");
    CHECK(dialog.applyChanges() == QStringList{QString::fromLatin1(MaterialDownloader::SETTING)});
    CHECK(settings.get<std::string>(MaterialDownloader::SETTING) == "never");
    CHECK(MaterialDownloader::policy() == MaterialDownloader::Policy::Never);

    choose(downloads, "always");
    CHECK(dialog.applyChanges() == QStringList{QString::fromLatin1(MaterialDownloader::SETTING)});
    CHECK(MaterialDownloader::policy() == MaterialDownloader::Policy::Always);

    // Opened again, the page shows the stored choice
    SettingsDialog again(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(again, QStringLiteral("Network"), QStringLiteral("Materials"));
    CHECK(choiceList(again, "networkDownloads")->currentData().toString() ==
          QStringLiteral("always"));

    settings.set<std::string>(MaterialDownloader::SETTING, before);
}

TEST_CASE("Settings dialog: Editor > Images sets new images, their copies and the captions of "
          "new books",
          "[gui][settings][images]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<bool>(IMAGE_DOWNSCALE_KEY, false);
    settings.set<int>(IMAGE_MAX_DPI_KEY, 300);
    settings.set<int>(IMAGE_WIDTH_KEY, 0);
    CHECK(settingsNewImageOptions().maxDpi == 0);

    // The texts of the fields with access keys of a page: each key once, in English and in
    // Polish
    const auto sameKeys = [](const QWidget& page) {
        std::map<QChar, QStringList> texts;
        const auto add = [&texts](const QString& text) {
            for (qsizetype i = 0; i + 1 < text.size(); ++i) {
                if (text.at(i) == QLatin1Char('&') && text.at(i + 1) != QLatin1Char('&')) {
                    texts[text.at(i + 1).toLower()] << text;
                    return;
                }
                if (text.at(i) == QLatin1Char('&')) {
                    ++i;
                }
            }
        };
        for (const QWidget* widget : page.findChildren<QWidget*>()) {
            if (const auto* label = qobject_cast<const QLabel*>(widget); label && label->buddy()) {
                add(label->text());
            } else if (const auto* button = qobject_cast<const QAbstractButton*>(widget)) {
                add(button->text());
            }
        }
        QStringList same;
        for (const auto& [key, each] : texts) {
            if (each.size() > 1) {
                same << each.join(QStringLiteral(" / "));
            }
        }
        return same.join(QStringLiteral("; "));
    };
    {
        const Polish polish;
        REQUIRE(polish.loaded());
        SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
        openPage(dialog, QStringLiteral("Edytor"), QStringLiteral("Obrazy"));
        auto* stack = dialog.findChild<QStackedWidget*>();
        REQUIRE(stack != nullptr);
        CHECK(sameKeys(*stack->currentWidget()).isEmpty());
    }

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("Images"));
    auto* stack = dialog.findChild<QStackedWidget*>();
    REQUIRE(stack != nullptr);
    CHECK(sameKeys(*stack->currentWidget()).isEmpty());

    // How the text flows around a new image: the four ways of Image > Wrap Text
    auto* layout = dialog.findChild<QComboBox*>(QStringLiteral("imageLayout"));
    REQUIRE(layout != nullptr);
    CHECK(layout->isEnabled());
    CHECK(layout->count() == 4);
    layout->setCurrentIndex(layout->findData(QStringLiteral("right")));
    applyButton(dialog)->click();
    CHECK(settingsNewImageOptions().wrap == kalahari::editor::ImageWrap::SquareRight);
    layout->setCurrentIndex(layout->findData(QStringLiteral("topBottom")));
    applyButton(dialog)->click();
    CHECK(settingsNewImageOptions().wrap == kalahari::editor::ImageWrap::TopBottom);
    layout->setCurrentIndex(layout->findData(QStringLiteral("inline")));
    applyButton(dialog)->click();
    CHECK(settingsNewImageOptions().wrap == kalahari::editor::ImageWrap::Inline);

    // A smaller copy above the resolution chosen: the resolution only with it
    auto* downscale = dialog.findChild<QCheckBox*>(QStringLiteral("imageDownscale"));
    auto* maxDpi = dialog.findChild<QSpinBox*>(QStringLiteral("imageMaxDpi"));
    auto* width = dialog.findChild<QComboBox*>(QStringLiteral("imageWidth"));
    REQUIRE(downscale != nullptr);
    REQUIRE(maxDpi != nullptr);
    REQUIRE(width != nullptr);
    CHECK_FALSE(downscale->isChecked());
    CHECK_FALSE(maxDpi->isEnabled());
    downscale->setChecked(true);
    CHECK(maxDpi->isEnabled());
    maxDpi->setValue(200);
    width->setCurrentIndex(width->findData(50));
    applyButton(dialog)->click();
    const kalahari::editor::BookEditor::NewImageOptions options = settingsNewImageOptions();
    CHECK(options.maxDpi == 200);
    CHECK(options.widthPercent == 50);
    downscale->setChecked(false);
    applyButton(dialog)->click();
    CHECK(settingsNewImageOptions().maxDpi == 0);

    // The room around a new image, in points: above, below and beside the text
    auto* above = dialog.findChild<LengthSpinBox*>(QStringLiteral("imageSpaceAbove"));
    auto* below = dialog.findChild<LengthSpinBox*>(QStringLiteral("imageSpaceBelow"));
    auto* beside = dialog.findChild<LengthSpinBox*>(QStringLiteral("imageSpaceBeside"));
    REQUIRE(above != nullptr);
    REQUIRE(below != nullptr);
    REQUIRE(beside != nullptr);
    CHECK(above->storedValue() == Catch::Approx(kalahari::editor::DEFAULT_IMAGE_SPACE_ABOVE));
    CHECK(below->storedValue() == Catch::Approx(kalahari::editor::DEFAULT_IMAGE_SPACE_BELOW));
    CHECK(beside->storedValue() == Catch::Approx(kalahari::editor::DEFAULT_IMAGE_SPACE_BESIDE));
    above->setStoredValue(12.0);
    below->setStoredValue(0.0);
    beside->setStoredValue(20.0);
    applyButton(dialog)->click();
    const kalahari::editor::BookEditor::NewImageOptions spaced = settingsNewImageOptions();
    CHECK(spaced.spaceAbove == Catch::Approx(12.0));
    CHECK(spaced.spaceBelow == Catch::Approx(0.0));
    CHECK(spaced.spaceBeside == Catch::Approx(20.0));

    settings.set<int>(IMAGE_WIDTH_KEY, 0);
    settings.set<int>(IMAGE_MAX_DPI_KEY, 300);
    settings.set<double>(IMAGE_SPACE_ABOVE_KEY, kalahari::editor::DEFAULT_IMAGE_SPACE_ABOVE);
    settings.set<double>(IMAGE_SPACE_BELOW_KEY, kalahari::editor::DEFAULT_IMAGE_SPACE_BELOW);
    settings.set<double>(IMAGE_SPACE_BESIDE_KEY, kalahari::editor::DEFAULT_IMAGE_SPACE_BESIDE);
}

TEST_CASE("Settings dialog: the default labels of captions are in the program's language",
          "[gui][settings][images]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const auto labelsBefore =
        settings.get<nlohmann::json>(CAPTION_LABELS_KEY, nlohmann::json::array());
    const auto labelBefore = settings.get<std::string>(IMAGE_CAPTION_LABEL_KEY, "");
    settings.set<nlohmann::json>(CAPTION_LABELS_KEY, nlohmann::json::array());
    settings.set<std::string>(IMAGE_CAPTION_LABEL_KEY, "");

    const QStringList english{QStringLiteral("Figure"), QStringLiteral("Photo"),
                              QStringLiteral("Illustration"), QStringLiteral("Map"),
                              QStringLiteral("Diagram"), QStringLiteral("Table")};
    CHECK(defaultCaptionLabels() == english);
    {
        const Polish polish;
        REQUIRE(polish.loaded());
        const QStringList polishLabels{QStringLiteral("Rysunek"), QStringLiteral("Fotografia"),
                                       QStringLiteral("Ilustracja"), QStringLiteral("Mapa"),
                                       QStringLiteral("Schemat"), QStringLiteral("Tabela")};
        CHECK(defaultCaptionLabels() == polishLabels);
        // Nothing stored: the settings and a new book have the labels in Polish
        CHECK(settingsCaptionLabels() == polishLabels);
        CHECK(settingsBookCaptions().labels == polishLabels);

        // Settings > Editor > Images shows them, and its example of a cross-reference too
        SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
        openPage(dialog, QStringLiteral("Edytor"), QStringLiteral("Obrazy"));
        auto* labels = dialog.findChild<QListWidget*>(QStringLiteral("captionLabels"));
        auto* captionLabel = dialog.findChild<QComboBox*>(QStringLiteral("imageCaptionLabel"));
        auto* reference = dialog.findChild<QComboBox*>(QStringLiteral("captionReference"));
        REQUIRE(labels != nullptr);
        REQUIRE(captionLabel != nullptr);
        REQUIRE(reference != nullptr);
        QStringList listed;
        for (int row = 0; row < labels->count(); ++row) {
            listed << labels->item(row)->text();
        }
        CHECK(listed == polishLabels);
        CHECK(captionLabel->currentText() == QStringLiteral("Rysunek"));
        CHECK(reference->findText(QStringLiteral("Etykietę i numer – „Rysunek 2”")) >= 0);
    }
    CHECK(settingsCaptionLabels() == english);

    settings.set<nlohmann::json>(CAPTION_LABELS_KEY, labelsBefore);
    settings.set<std::string>(IMAGE_CAPTION_LABEL_KEY, labelBefore);
}

TEST_CASE("Settings dialog: theme colors come from the theme file", "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string theme = settings.getTheme();
    clearThemeColors(theme);
    const kalahari::core::Theme themeFile =
        kalahari::core::ThemeManager::getInstance().loadTheme(QString::fromStdString(theme));

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Appearance"), QStringLiteral("Theme"));
    ColorConfigWidget* window = colorWidget(dialog, QStringLiteral("General background color for windows and panels"));
    ColorConfigWidget* logInfo = colorWidget(dialog, QStringLiteral("Color for INFO level log messages"));
    REQUIRE(window != nullptr);
    REQUIRE(logInfo != nullptr);
    CHECK(window->color() == themeFile.palette.window);
    CHECK(logInfo->color() == themeFile.log.info);

    // An edited color is stored for this theme only, the others still follow the file
    const QColor edited(QStringLiteral("#123456"));
    window->setColor(edited);
    CHECK(dialog.applyChanges() ==
          QStringList{QString::fromStdString("themes." + theme + ".palette.window")});
    CHECK(settings.getPaletteColorForTheme(theme, "window", "") == "#123456");
    CHECK_FALSE(settings.hasKey("themes." + theme + ".log.info"));

    clearThemeColors(theme);
    kalahari::core::ThemeManager::getInstance().reloadTheme(QString::fromStdString(theme));
}

TEST_CASE("Settings dialog: options that need a restart are marked", "[gui][settings]") {
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Appearance"), QStringLiteral("General"));

    QComboBox* language = nullptr;
    for (QComboBox* combo : dialog.findChildren<QComboBox*>()) {
        if (combo->findData("pl") >= 0) {
            language = combo;
        }
    }
    REQUIRE(language != nullptr);
    CHECK(language->toolTip().contains(QStringLiteral("restarting")));

    bool noteShown = false;
    for (const QLabel* label : dialog.findChildren<QLabel*>()) {
        noteShown = noteShown || label->text() == QStringLiteral("Takes effect after restarting Kalahari.");
    }
    CHECK(noteShown);
}

TEST_CASE("Settings dialog: the notes can be read in every theme", "[gui][settings]") {
    // Regression: the notes had the theme's placeholder color, 2.3:1 with the window in the
    // light theme and 3.6:1 in the dark one, where normal text needs 4.5:1 (WCAG AA). So had
    // the descriptions of the planned pages, whose titles kept the color of the theme they
    // were opened in.
    auto& themes = kalahari::core::ThemeManager::getInstance();
    const ThemeRestorer restorer;
    REQUIRE(themes.reloadTheme(QStringLiteral("Light")));
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    dialog.show();  // Open while the theme changes
    openAllPages(dialog);

    std::vector<QLabel*> notes;
    for (const SettingsPage* page : dialog.findChildren<SettingsPage*>()) {
        notes.insert(notes.end(), page->notes().begin(), page->notes().end());
    }
    const QString planned = QStringLiteral("These settings will be available in a future version.");
    std::vector<QLabel*> plannedTitles;
    for (QLabel* label : dialog.findChildren<QLabel*>()) {
        if (label->text().startsWith(planned)) {
            notes.push_back(label);
            // The title is the first text of the planned page
            plannedTitles.push_back(
                label->parentWidget()->findChildren<QLabel*>(Qt::FindDirectChildrenOnly).front());
        }
    }
    REQUIRE(notes.size() > plannedTitles.size());
    REQUIRE_FALSE(plannedTitles.empty());

    for (const QString& theme : {QStringLiteral("Dark"), QStringLiteral("Light")}) {
        INFO(theme.toStdString());
        REQUIRE(themes.reloadTheme(theme));
        QApplication::processEvents();  // The windows get the palette of the theme
        // A note lies on the window or in a group, which Fusion fills a shade darker
        const QColor window = themes.getCurrentTheme().palette.window;
        const QColor group = groupFillOn(window);
        for (QLabel* note : notes) {
            INFO(note->text().left(60).toStdString());
            CHECK(contrastRatio(textColorOf(note), window) >= MIN_TEXT_CONTRAST);
            CHECK(contrastRatio(textColorOf(note), group) >= MIN_TEXT_CONTRAST);
        }
        for (QLabel* title : plannedTitles) {
            INFO(title->text().toStdString());
            CHECK(textColorOf(title) == themes.getCurrentTheme().palette.windowText);
        }
    }
}

TEST_CASE("Settings dialog: a missing editor font keeps its name", "[gui][settings]") {
    // Regression: a font missing on this system was shown as its substitute, and the
    // substitute's name was saved on the next Apply as if the user had chosen it
    auto& settings = kalahari::core::SettingsManager::getInstance();
    const std::string family = settings.get<std::string>("editor.fontFamily");
    const int size = settings.get<int>("editor.fontSize");
    settings.set<std::string>("editor.fontFamily", "Kalahari Missing Font");

    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openPage(dialog, QStringLiteral("Editor"), QStringLiteral("General"));
    CHECK_FALSE(dialog.hasChanges());

    // Another option of the page changes: the font name stays
    QSpinBox* fontSize = nullptr;
    for (QSpinBox* spin : dialog.findChildren<QSpinBox*>()) {
        if (spin->suffix() == QStringLiteral(" pt") && spin->isEnabled()) {
            fontSize = spin;
        }
    }
    REQUIRE(fontSize != nullptr);
    fontSize->setValue(size == 20 ? 21 : 20);
    CHECK(dialog.applyChanges() == QStringList{QStringLiteral("editor.fontSize")});
    CHECK(settings.get<std::string>("editor.fontFamily") == "Kalahari Missing Font");

    settings.set<std::string>("editor.fontFamily", family);
    settings.set<int>("editor.fontSize", size);
}

TEST_CASE("Settings dialog: the diagnostic menu is not stored", "[gui][settings]") {
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr, true);
    openPage(dialog, QStringLiteral("Advanced"), QStringLiteral("General"));

    QCheckBox* diagnostic = nullptr;
    for (QCheckBox* box : dialog.findChildren<QCheckBox*>()) {
        if (box->text() == QStringLiteral("Enable Diagnostic Menu")) {
            diagnostic = box;
        }
    }
    REQUIRE(diagnostic != nullptr);
    CHECK(diagnostic->isChecked());

    int turnedOff = 0;
    QObject::connect(&dialog, &SettingsDialog::diagnosticModeChanged,
                     [&turnedOff](bool enabled) { turnedOff += enabled ? 0 : 1; });
    diagnostic->setChecked(false);
    CHECK(dialog.applyChanges().isEmpty());
    CHECK(turnedOff == 1);
}

TEST_CASE("Lengths convert between units", "[gui][settings]") {
    using kalahari::gui::LengthUnit;
    using kalahari::gui::convertLength;
    using Catch::Approx;
    CHECK(convertLength(25.4, LengthUnit::Millimeters, LengthUnit::Inches) == Approx(1.0));
    CHECK(convertLength(1.0, LengthUnit::Inches, LengthUnit::Pixels) == Approx(96.0));
    CHECK(convertLength(1.0, LengthUnit::Inches, LengthUnit::Points) == Approx(72.0));
    CHECK(convertLength(2.5, LengthUnit::Centimeters, LengthUnit::Millimeters) == Approx(25.0));
    CHECK(kalahari::gui::lengthUnitFromName(QStringLiteral("cm")) == LengthUnit::Centimeters);
    CHECK(kalahari::gui::lengthUnitFromName(QStringLiteral("unknown")) == LengthUnit::Millimeters);
}

TEST_CASE("A length field keeps its stored value in any unit", "[gui][settings]") {
    using kalahari::gui::LengthUnit;
    kalahari::gui::LengthSpinBox field(LengthUnit::Millimeters, 0.0, 100.0);
    field.setDisplayUnit(LengthUnit::Millimeters);
    field.setStoredValue(25.0);
    CHECK(field.value() == Catch::Approx(25.0));

    // Shown rounded, stored as it was
    field.setDisplayUnit(LengthUnit::Pixels);
    CHECK(field.value() == Catch::Approx(94.0));
    field.setDisplayUnit(LengthUnit::Inches);
    CHECK(field.value() == Catch::Approx(0.98));
    field.setDisplayUnit(LengthUnit::Millimeters);
    CHECK(field.storedValue() == Catch::Approx(25.0));

    // An edit in another unit is stored in the field's own unit
    field.setDisplayUnit(LengthUnit::Centimeters);
    field.setValue(3.0);
    CHECK(field.storedValue() == Catch::Approx(30.0));

    // A length typed back as the field showed it is the length it was: 24 px shows as 6.3 mm
    kalahari::gui::LengthSpinBox pixels(LengthUnit::Pixels, 0.0, 500.0);
    pixels.setDisplayUnit(LengthUnit::Millimeters);
    pixels.setStoredValue(24.0);
    CHECK(pixels.value() == Catch::Approx(6.3));
    pixels.setValue(6.4);
    CHECK(pixels.storedValue() == Catch::Approx(24.2));
    pixels.setValue(6.3);
    CHECK(pixels.storedValue() == 24.0);
}

TEST_CASE("Settings dialog: the length unit changes the fields, not the lengths", "[gui][settings]") {
    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.set<std::string>("ui.lengthUnit", "mm");
    SettingsDialog dialog(kalahari::test::book(), kalahari::test::commands(), nullptr);
    openAllPages(dialog);
    REQUIRE_FALSE(dialog.hasChanges());

    QComboBox* unit = nullptr;
    for (QComboBox* combo : dialog.findChildren<QComboBox*>()) {
        if (combo->findData("in") >= 0) {
            unit = combo;
        }
    }
    REQUIRE(unit != nullptr);
    const auto lengths = dialog.findChildren<kalahari::gui::LengthSpinBox*>();
    REQUIRE_FALSE(lengths.isEmpty());

    QStringList applied;
    QObject::connect(&dialog, &SettingsDialog::settingsApplied,
                     [&applied](const QStringList& keys) { applied = keys; });
    unit->setCurrentIndex(unit->findData("in"));
    for (const auto* length : lengths) {
        CHECK(length->displayUnit() == kalahari::gui::LengthUnit::Inches);
    }
    dialog.applyChanges();
    CHECK(applied == QStringList{QStringLiteral("ui.lengthUnit")});
    CHECK(settings.get<std::string>("ui.lengthUnit", "") == "in");

    settings.set<std::string>("ui.lengthUnit", "mm");
}

TEST_CASE("clearLayout hides the widgets it removes", "[gui][settings]") {
    // Regression: the Settings icon preview is rebuilt with clearLayout while the modal
    // dialog runs, where deleteLater waits until the dialog closes; the removed icons
    // stayed visible and were drawn over the preview's top-left corner
    QWidget preview;
    auto* layout = new QHBoxLayout(&preview);
    auto* icon = new QLabel(QStringLiteral("icon"));
    layout->addWidget(icon);
    preview.show();
    QApplication::processEvents();
    REQUIRE(icon->isVisible());

    kalahari::gui::utils::clearLayout(layout);

    CHECK(layout->count() == 0);
    CHECK(icon->isHidden());
}

}  // namespace kalahari::gui
