// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file window_picture.h
/// @brief What the writer sees of a window, part by part, to tell which parts a change of the
///        program changed, for the tests of the whole program

#ifndef KALAHARI_TESTS_PROGRAM_WINDOW_PICTURE_H
#define KALAHARI_TESTS_PROGRAM_WINDOW_PICTURE_H

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

class QWidget;

namespace kalahari::test {

/// @brief Each menu of @p window as when the writer opens it: a menu may make its items anew
///        as it shows (the recent colors of Format > Font Color, the sets of Format > Lists,
///        the windows of the program in the Window menu, the one in front marked), and its
///        items get their access keys as it shows (WidgetKeys); a picture of the window then
///        has the items the writer sees
void openMenusOf(const QWidget& window);

/// @brief A picture of a window as it shows now, part by part: its menus, each of its bars of
///        tools, each panel, its middle, its status bar, its commands and its focus (where
///        the keys of the writer go)
///
/// A part is the same in two pictures when it looks the same (its pixels) and the elements
/// that show in it are the same (their texts, fonts, colors and places, and whether they
/// work). An element out of sight, as a panel behind another, is not in the picture: a panel
/// shows what is new when it comes into view.
class WindowPicture {
public:
    /// @brief The picture of @p window now
    explicit WindowPicture(QWidget& window);

    /// @brief The parts that are not the same in @p other: "panel navigatorDock", "menus"...
    [[nodiscard]] QStringList partsChangedIn(const WindowPicture& other) const;

    /// @brief What is not the same in @p other, by the parts that are not ("status bar",
    ///        "toolbar edit"): "its pixels", or each element where it is in the window and
    ///        what of it changed ("QToolBar#edit/QToolButton (works: yes > no)"), at most
    ///        @p most of each part
    [[nodiscard]] QMap<QString, QStringList> changesIn(const WindowPicture& other,
                                                       qsizetype most) const;

private:
    /// What the writer sees of an element: each of its traits ("text", "works"...) by name
    using Element = QMap<QString, QString>;

    /// What a part shows: its pixels, and each element by where it is in the window
    struct Part {
        QByteArray pixels;
        QMap<QString, Element> elements;
        bool operator==(const Part&) const = default;
    };

    /// What is not the same in @p other of element @p mine: "works: yes > no"
    [[nodiscard]] static QStringList traitsChangedIn(const Element& mine, const Element& other);

    QMap<QString, Part> m_parts;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_WINDOW_PICTURE_H
