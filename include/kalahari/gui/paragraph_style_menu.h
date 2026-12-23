// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file paragraph_style_menu.h
/// @brief Format > Text Style: the paragraph styles of the text in front

#ifndef KALAHARI_GUI_PARAGRAPH_STYLE_MENU_H
#define KALAHARI_GUI_PARAGRAPH_STYLE_MENU_H

#include <QList>
#include <QObject>
#include <QString>

#include <array>
#include <cstddef>
#include <functional>

class QAction;
class QActionGroup;
class QMenu;

namespace kalahari::gui {
class CommandRegistry;
}  // namespace kalahari::gui

namespace kalahari::editor {
class BookEditor;
} // namespace kalahari::editor

namespace kalahari::gui {

/// @brief A fixed command of Format > Text Style and the style it puts paragraphs in
struct StyleCommand {
    const char* commandId;  ///< In the registry: "format.style.heading1"
    const char* styleId;    ///< Of editor/paragraph_styles.h: "heading_1"
};

/// @brief The number of the fixed commands of Format > Text Style
inline constexpr std::size_t FIXED_STYLE_COMMANDS = 7;

/// @brief The fixed commands of Format > Text Style, in the order of the menu: the styles
///        every book has (the package "Base")
const std::array<StyleCommand, FIXED_STYLE_COMMANDS>& styleCommands();

/// @brief Format > Text Style shows the paragraph styles of the text in front
///
/// The fixed commands have the styles every book has; after Code the menu adds the other
/// styles of the text (Caption, Footnote, those of the book's type), as their package names
/// them, each time it opens. The style of the paragraph at the cursor is checked, one at a
/// time, as on the Styles toolbar; none on a line or a break.
class ParagraphStyleMenu : public QObject {
public:
    /// @brief The text in front (nullptr: none)
    using EditorInFront = std::function<editor::BookEditor*()>;

    /// @param commands The commands of its window
    /// @param menu The Text Style submenu, with the fixed commands
    /// @param editorInFront The text whose styles the menu shows and changes
    /// @param parent Owner
    ParagraphStyleMenu(CommandRegistry& commands, QMenu* menu, EditorInFront editorInFront,
                       QObject* parent);

    /// @brief The items of the text's other styles, as the menu shows them now
    [[nodiscard]] const QList<QAction*>& bookStyleActions() const { return m_bookStyles; }

    /// @brief Put the items of the text's other styles in the menu again (as it opens)
    void rebuild();

private:
    /// @brief The editor in front; none without one
    [[nodiscard]] editor::BookEditor* editorInFront() const;

    /// @brief The items of the text's other styles out of the menu
    void removeBookStyles();

    /// @brief Where the items of the text's other styles go: after Code, before the line
    ///        above Manage Styles...; none for the end of the menu
    [[nodiscard]] QAction* bookStylesPlace() const;

    /// @brief An item of a style of the text: it gives the paragraph the style; greyed out in
    ///        a chapter of a book open read-only, saying why
    QAction* newStyleAction(const QString& styleId, const QString& text, bool checked,
                            bool readOnly);

    QMenu* m_menu;
    EditorInFront m_editorInFront;
    QActionGroup* m_group;          ///< The fixed commands and the other styles: one checked
    QList<QAction*> m_bookStyles;   ///< The items of the text's other styles
    CommandRegistry& m_commands;  ///< The commands of its window
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_PARAGRAPH_STYLE_MENU_H
