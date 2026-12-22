// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_endpaper_spreads.cpp
/// @brief The spreads of the endpapers on the plan of the cover: painted with their fills,
///        chosen with the keys and the mouse, their pictures and colors chosen beside them;
///        the keys of the cards and of the designs on the plan

#include "kalahari_tests/editor/editor_test_utils.h"
#include "kalahari_tests/gui/document_window.h"

#include "kalahari/core/cover_material.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/gui/dialogs/color_dialog.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/widgets/cover_plan.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QImage>
#include <QKeyEvent>
#include <QLatin1String>
#include <QList>
#include <QMouseEvent>
#include <QPalette>
#include <QPoint>
#include <QPointF>
#include <QPushButton>
#include <QSet>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVariant>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace core = kalahari::core;
namespace gui = kalahari::gui;
namespace test = kalahari::test;

using core::Endpaper;
using core::CoverMaterial;
using gui::CoverPlan;
using gui::CoverPlanCard;
using gui::CoverPlanItem;
using gui::CoverPlanPicture;
using gui::EndpaperSpread;

namespace {

/// The front endpaper
QString front() {
    return QString::fromLatin1(CoverPlan::FRONT_ENDPAPER);
}

/// The back endpaper
QString back() {
    return QString::fromLatin1(CoverPlan::BACK_ENDPAPER);
}

/// Press and release @p key, with @p modifiers, on @p widget
void press(QWidget* widget, Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    REQUIRE(widget != nullptr);
    QKeyEvent down(QEvent::KeyPress, key, modifiers);
    QApplication::sendEvent(widget, &down);
    QKeyEvent up(QEvent::KeyRelease, key, modifiers);
    QApplication::sendEvent(widget, &up);
}

/// A material of the cover on the plan: @p part at @p place, titled @p id
CoverPlanItem coverItem(const QString& id, const char* part, const char* place) {
    CoverPlanItem item;
    item.id = id;
    item.part = QString::fromLatin1(part);
    item.place = QString::fromLatin1(place);
    item.title = id;
    if (item.part != QLatin1String(CoverMaterial::DESIGN)) {
        item.text = QStringLiteral("Text of ") + id;
    }
    return item;
}

/// The card of material @p id on @p plan; nullptr: none
CoverPlanCard* cardOf(const CoverPlan& plan, const QString& id) {
    for (CoverPlanCard* card : plan.findChildren<CoverPlanCard*>()) {
        if (card->id() == id) {
            return card;
        }
    }
    return nullptr;
}

/// @p spread as it is painted
QImage paintedOf(EndpaperSpread* spread) {
    REQUIRE(spread != nullptr);
    const QImage image = spread->grab().toImage();
    REQUIRE_FALSE(image.isNull());
    return image;
}

/// The color painted on @p spread at the parts @p x and @p y of its width and height
QColor colorAt(EndpaperSpread* spread, double x, double y) {
    const QImage image = paintedOf(spread);
    return image.pixelColor(static_cast<int>(image.width() * x),
                            static_cast<int>(image.height() * y));
}

/// The colors painted on the line through the middle of the left page of @p spread
QSet<QRgb> colorsAcross(EndpaperSpread* spread) {
    const QImage image = paintedOf(spread);
    QSet<QRgb> colors;
    const int y = image.height() / 2;
    for (int x = image.width() / 8; x < image.width() * 3 / 8; ++x) {
        colors.insert(image.pixel(x, y) | 0xff000000U);
    }
    return colors;
}

/// A picture of one color, @p color, in the file @p name of @p folder
QString pictureFile(const QTemporaryDir& folder, const QString& name, Qt::GlobalColor color) {
    QImage image(40, 30, QImage::Format_RGB32);
    image.fill(color);
    const QString path = QDir(folder.path()).filePath(name);
    REQUIRE(image.save(path));
    return path;
}

/// Choose the item with @p data of @p box as the writer does
void chooseData(QComboBox* box, const QString& data) {
    REQUIRE(box != nullptr);
    const int index = box->findData(data);
    REQUIRE(index >= 0);
    box->setCurrentIndex(index);
    emit box->activated(index);
}

/// Run @p command; in each color window it opens @p color is chosen, or the window is
/// closed when @p color is not valid
/// @return The number of color windows
int choosing(const std::function<void()>& command, const QColor& color) {
    int shown = 0;
    QTimer timer;
    timer.setInterval(10);
    QObject::connect(&timer, &QTimer::timeout, [&shown, &color]() {
        auto* dialog = qobject_cast<gui::dialogs::ColorDialog*>(test::shownDialog());
        if (dialog == nullptr || dialog->property("handled").toBool()) {
            return;
        }
        dialog->setProperty("handled", true);
        ++shown;
        if (color.isValid()) {
            dialog->setColor(color);
            dialog->accept();
        } else {
            dialog->reject();
        }
    });
    timer.start();
    command();
    return shown;
}

/// The recent colors of the color window, as they were before the test
class RecentColors {
public:
    RecentColors() : m_colors(settings().get<std::vector<std::string>>(KEY, {})) {}
    ~RecentColors() {
        try {
            settings().set<std::vector<std::string>>(KEY, m_colors);
        } catch (...) {
            (void)std::fputs("RecentColors: the recent colors of the test stay\n", stderr);
        }
    }
    RecentColors(const RecentColors&) = delete;
    RecentColors& operator=(const RecentColors&) = delete;
    RecentColors(RecentColors&&) = delete;
    RecentColors& operator=(RecentColors&&) = delete;

private:
    static constexpr const char* KEY = "ui.recentColors";
    static core::SettingsManager& settings() { return core::SettingsManager::getInstance(); }
    std::vector<std::string> m_colors;
};

/// The parts of a cover with the endpapers on: the front one of one color, the back one of a
/// picture
core::CoverParts endpapers() {
    core::CoverParts parts;
    parts.endpapers = true;
    parts.front.fill = QString::fromLatin1(Endpaper::COLOR);
    parts.front.color = QStringLiteral("#336699");
    parts.back.fill = QString::fromLatin1(Endpaper::PICTURE);
    parts.back.picture = QStringLiteral("red");
    return parts;
}

/// The plan of a cover with two pictures, a red one and a blue one, on the sheet of its
/// endpapers, shown
struct ShownPlan {
    QTemporaryDir folder;
    CoverPlan plan;
    QList<core::CoverParts> changes;  ///< What the plan changed, in turn
    QStringList pictures;             ///< The pictures from the disk asked for

    explicit ShownPlan(const core::CoverParts& parts) {
        REQUIRE(folder.isValid());
        plan.setPictures(
            {CoverPlanPicture{.id = QStringLiteral("red"),
                              .title = QStringLiteral("Red sky"),
                              .group = QStringLiteral("Cover"),
                              .picture = pictureFile(folder, QStringLiteral("red.png"), Qt::red),
                              .rotation = 0},
             CoverPlanPicture{.id = QStringLiteral("blue"),
                              .title = QStringLiteral("Blue sea"),
                              .group = QStringLiteral("Cover"),
                              .picture = pictureFile(folder, QStringLiteral("blue.png"), Qt::blue),
                              .rotation = 0}});
        plan.setParts(parts);
        plan.resize(1000, 720);
        plan.show();
        REQUIRE(plan.showSheet(QString::fromLatin1(CoverPlan::ENDPAPERS_SHEET)));
        QObject::connect(&plan, &CoverPlan::partsChanged,
                         [this](const core::CoverParts& changed) { changes << changed; });
        QObject::connect(&plan, &CoverPlan::endpaperPictureRequested,
                         [this](const QString& side) { pictures << side; });
    }

    /// The button of the plan named @p name
    template <typename Button>
    [[nodiscard]] Button* button(const QString& name) const {
        auto* found = plan.findChild<Button*>(name);
        REQUIRE(found != nullptr);
        return found;
    }
};

}  // namespace

TEST_CASE("Cover plan: the spreads of the endpapers are painted with their fills",
          "[gui][cover][endpapers]") {
    gui::registerAllIcons();
    core::CoverParts parts = endpapers();
    ShownPlan shown(parts);
    CoverPlan& plan = shown.plan;

    // One color; one picture over both pages
    CHECK(colorAt(plan.spread(front()), 0.25, 0.5) == QColor(QStringLiteral("#336699")));
    CHECK(colorAt(plan.spread(back()), 0.25, 0.5) == QColor(Qt::red));
    CHECK(colorAt(plan.spread(back()), 0.75, 0.5) == QColor(Qt::red));

    // A picture repeated, at a quarter of the width of a page
    parts.back.fill = QString::fromLatin1(Endpaper::TILE);
    parts.back.picture = QStringLiteral("blue");
    parts.back.scale = 25;
    plan.setParts(parts);
    CHECK(colorAt(plan.spread(back()), 0.25, 0.5) == QColor(Qt::blue));
    CHECK(plan.scaleBox(back())->value() == 25);

    // A pattern: its color over the color of the paper
    parts.front.fill = QString::fromLatin1(Endpaper::PATTERN);
    parts.front.pattern = QStringLiteral("stripes");
    parts.front.patternColor = QStringLiteral("#000000");
    parts.front.paperColor = QStringLiteral("#ffffff");
    plan.setParts(parts);
    const QSet<QRgb> pattern = colorsAcross(plan.spread(front()));
    CHECK(pattern.contains(qRgb(0, 0, 0)));
    CHECK(pattern.contains(qRgb(255, 255, 255)));

    // A picture gone from the materials: the color of a page without a fill, "No picture"
    parts.back.fill = QString::fromLatin1(Endpaper::PICTURE);
    parts.back.picture = QStringLiteral("gone");
    plan.setParts(parts);
    CHECK(colorAt(plan.spread(back()), 0.05, 0.05) == CoverPlan::blankColor());
    const QImage noPicture = paintedOf(plan.spread(back()));
    CHECK(plan.pictureBox(back())->currentText() ==
          QStringLiteral("Picture removed from the materials"));

    // No fill, and a fill of a later version, which the box keeps as it is
    parts.front.fill.clear();
    parts.back.fill = QStringLiteral("mosaic");
    plan.setParts(parts);
    CHECK(colorAt(plan.spread(front()), 0.25, 0.5) == CoverPlan::blankColor());
    CHECK(colorAt(plan.spread(back()), 0.25, 0.5) == CoverPlan::blankColor());
    CHECK(plan.fillBox(back())->currentData().toString() == QStringLiteral("mosaic"));
    // Without the words "No picture"
    CHECK(paintedOf(plan.spread(back())) != noPicture);

    // The spread chosen has a frame in the color of the selection
    plan.spread(front())->setCurrent(true);
    const QImage chosen = paintedOf(plan.spread(front()));
    CHECK(chosen.pixelColor(1, chosen.height() / 2) ==
          plan.spread(front())->palette().color(QPalette::Highlight));
    plan.spread(front())->setCurrent(false);
    const QImage plain = paintedOf(plan.spread(front()));
    CHECK(plain.pixelColor(0, plain.height() / 2) ==
          plan.spread(front())->palette().color(QPalette::Mid));

    // Another palette paints them again
    QPalette dark = plan.palette();
    dark.setColor(QPalette::Mid, QColor(QStringLiteral("#123456")));
    plan.setPalette(dark);
    const QImage repainted = paintedOf(plan.spread(front()));
    CHECK(repainted.pixelColor(0, repainted.height() / 2) == QColor(QStringLiteral("#123456")));
}

TEST_CASE("Cover plan: the keys and the mouse go between the spreads and to their fills",
          "[gui][cover][endpapers]") {
    gui::registerAllIcons();
    core::CoverParts parts = endpapers();
    parts.back.sameAsFront = true;
    ShownPlan shown(parts);
    CoverPlan& plan = shown.plan;
    plan.activateWindow();
    QStringList chosen;
    QObject::connect(&plan, &CoverPlan::endpaperChosen,
                     [&chosen](const QString& side) { chosen << side; });

    // The keys of the sheet: the front spread first
    plan.focusCurrent();
    CHECK(plan.currentEndpaper() == front());
    CHECK(plan.spread(front())->isCurrent());
    CHECK(test::waitUntil([&plan]() { return plan.spread(front())->hasFocus(); }));

    // The arrows go between the two spreads
    press(plan.spread(front()), Qt::Key_Right);
    CHECK(plan.currentEndpaper() == back());
    CHECK(test::waitUntil([&plan]() { return plan.spread(back())->hasFocus(); }));
    press(plan.spread(back()), Qt::Key_Up);
    CHECK(plan.currentEndpaper() == front());
    press(plan.spread(front()), Qt::Key_Down);
    CHECK(plan.currentEndpaper() == back());

    // Enter goes to the fill; of the back one as the front one, to "Same as the front one"
    press(plan.spread(back()), Qt::Key_Return);
    CHECK(test::waitUntil([&plan]() { return plan.sameAsFrontBox()->hasFocus(); }));
    press(plan.spread(front()), Qt::Key_Enter);
    CHECK(plan.currentEndpaper() == front());
    CHECK(test::waitUntil([&plan]() { return plan.fillBox(front())->hasFocus(); }));
    // Other keys are the spread's own
    press(plan.spread(front()), Qt::Key_A);
    CHECK(plan.currentEndpaper() == front());

    // The mouse on a spread chooses it
    EndpaperSpread* spread = plan.spread(back());
    QMouseEvent down(QEvent::MouseButtonPress, QPointF(10, 10), spread->mapToGlobal(QPointF(10, 10)),
                     Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(spread, &down);
    CHECK(plan.currentEndpaper() == back());
    CHECK(chosen.constLast() == back());

    // A material chosen: no spread is
    plan.setCurrent(QStringLiteral("title"));
    CHECK(plan.currentEndpaper().isEmpty());
    CHECK_FALSE(plan.spread(back())->isCurrent());

    // The sheet of the cover without materials: the keys go to its tabs
    REQUIRE(plan.showSheet(QString::fromLatin1(CoverPlan::COVER_SHEET)));
    plan.setCurrent(QString());
    plan.focusCurrent();
    CHECK(test::waitUntil([&plan]() { return plan.sheetTabs()->hasFocus(); }));
}

TEST_CASE("Cover plan: the pictures and the colors of an endpaper are chosen beside it",
          "[gui][cover][endpapers]") {
    gui::registerAllIcons();
    const RecentColors recent;
    core::CoverParts parts = endpapers();
    ShownPlan shown(parts);
    CoverPlan& plan = shown.plan;

    // The one color in the color window; closed, nothing changes
    const auto click = [&shown](const QString& name) {
        return [&shown, name]() { shown.button<QToolButton>(name)->click(); };
    };
    CHECK(choosing(click(QStringLiteral("coverPlanColor_front")), QColor()) == 1);
    CHECK(shown.changes.isEmpty());
    CHECK(choosing(click(QStringLiteral("coverPlanColor_front")),
                   QColor(QStringLiteral("#aa5500"))) == 1);
    REQUIRE(shown.changes.size() == 1);
    CHECK(shown.changes.constLast().front.color == QStringLiteral("#aa5500"));
    CHECK(colorAt(plan.spread(front()), 0.25, 0.5) == QColor(QStringLiteral("#aa5500")));

    // The colors of a pattern, each in the color window
    chooseData(plan.fillBox(front()), QString::fromLatin1(Endpaper::PATTERN));
    CHECK(choosing(click(QStringLiteral("coverPlanPatternColor_front")),
                   QColor(QStringLiteral("#102030"))) == 1);
    CHECK(plan.parts().front.patternColor == QStringLiteral("#102030"));
    CHECK(choosing(click(QStringLiteral("coverPlanPaperColor_front")),
                   QColor(QStringLiteral("#f0e0d0"))) == 1);
    CHECK(plan.parts().front.paperColor == QStringLiteral("#f0e0d0"));
    // One color again: the color chosen before stays
    chooseData(plan.fillBox(front()), QString::fromLatin1(Endpaper::COLOR));
    CHECK(plan.parts().front.color == QStringLiteral("#aa5500"));

    // Another picture of the materials; a picture from the disk is the window's
    chooseData(plan.pictureBox(back()), QStringLiteral("blue"));
    CHECK(plan.parts().back.picture == QStringLiteral("blue"));
    CHECK(colorAt(plan.spread(back()), 0.25, 0.5) == QColor(Qt::blue));
    shown.button<QPushButton>(QStringLiteral("coverPlanFromDisk_back"))->click();
    CHECK(shown.pictures == QStringList{back()});

    // A new color fill on a page without one takes the color of the theme
    parts.front.fill.clear();
    parts.front.color.clear();
    plan.setParts(parts);
    chooseData(plan.fillBox(front()), QString::fromLatin1(Endpaper::COLOR));
    CHECK(QColor(plan.parts().front.color) == CoverPlan::colorOf(Endpaper{}));
}

TEST_CASE("Cover plan: the arrows go between the cards, Enter and the menu key act on them",
          "[gui][cover]") {
    gui::registerAllIcons();
    CoverPlan plan;
    plan.setItems({coverItem(QStringLiteral("first"), CoverMaterial::BLURB, CoverMaterial::BACK),
                   coverItem(QStringLiteral("second"), CoverMaterial::BLURB, CoverMaterial::BACK),
                   coverItem(QStringLiteral("tagline"), CoverMaterial::TAGLINE,
                             CoverMaterial::FRONT),
                   coverItem(QStringLiteral("design"), CoverMaterial::DESIGN,
                             CoverMaterial::WHOLE)});
    plan.resize(1000, 720);
    plan.show();
    QStringList activated;
    QStringList menus;
    QObject::connect(&plan, &CoverPlan::activated,
                     [&activated](const QString& id) { activated << id; });
    QObject::connect(&plan, &CoverPlan::menuRequested,
                     [&menus](const QString& id, const QPoint&) { menus << id; });
    CoverPlanCard* first = cardOf(plan, QStringLiteral("first"));
    CoverPlanCard* second = cardOf(plan, QStringLiteral("second"));
    CoverPlanCard* tagline = cardOf(plan, QStringLiteral("tagline"));
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    REQUIRE(tagline != nullptr);
    CHECK(cardOf(plan, QStringLiteral("design")) == nullptr);

    // Up and Down in the column; at its end the card stays chosen
    press(first, Qt::Key_Down);
    CHECK(plan.current() == QStringLiteral("second"));
    press(second, Qt::Key_Down);
    CHECK(plan.current() == QStringLiteral("second"));
    press(second, Qt::Key_Up);
    CHECK(plan.current() == QStringLiteral("first"));
    press(first, Qt::Key_Up);
    CHECK(plan.current() == QStringLiteral("first"));

    // Left and Right: the nearest column with cards (over the empty spine), its card in the
    // same row or its last one; none beyond the empty flaps
    press(second, Qt::Key_Right);
    CHECK(plan.current() == QStringLiteral("tagline"));
    press(tagline, Qt::Key_Right);
    CHECK(plan.current() == QStringLiteral("tagline"));
    press(tagline, Qt::Key_Left);
    CHECK(plan.current() == QStringLiteral("first"));
    press(first, Qt::Key_Left);
    CHECK(plan.current() == QStringLiteral("first"));
    // With a modifier the arrows are not the plan's
    press(first, Qt::Key_Down, Qt::ControlModifier);
    CHECK(plan.current() == QStringLiteral("first"));

    // Enter opens the material, the menu key and Shift+F10 its menu
    press(first, Qt::Key_Return);
    press(first, Qt::Key_Return, Qt::ControlModifier);
    CHECK(activated == QStringList{QStringLiteral("first")});
    press(first, Qt::Key_Menu);
    press(first, Qt::Key_F10, Qt::ShiftModifier);
    CHECK(menus == QStringList{QStringLiteral("first"), QStringLiteral("first")});

    // The button of a design above the plan: the same keys
    QToolButton* design = nullptr;
    for (QToolButton* button : plan.findChildren<QToolButton*>()) {
        if (button->property("materialId").toString() == QStringLiteral("design")) {
            design = button;
        }
    }
    REQUIRE(design != nullptr);
    press(design, Qt::Key_Enter);
    CHECK(activated == QStringList{QStringLiteral("first"), QStringLiteral("design")});
    press(design, Qt::Key_Menu);
    CHECK(menus.size() == 3);
    CHECK(menus.last() == QStringLiteral("design"));
    CHECK(plan.current() == QStringLiteral("design"));
    press(design, Qt::Key_A);
    CHECK(activated.size() == 2);
    CHECK(menus.size() == 3);
}
