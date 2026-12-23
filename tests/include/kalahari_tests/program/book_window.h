// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file book_window.h
/// @brief The book window of the tests of the whole program: the sample book open in it, the
///        chapter with every kind of element in front, the keys in its text

#ifndef KALAHARI_TESTS_PROGRAM_BOOK_WINDOW_H
#define KALAHARI_TESTS_PROGRAM_BOOK_WINDOW_H

#include "kalahari_tests/changed_setting.h"
#include "kalahari_tests/program/window_openers.h"

#include <kalahari/gui/command_registry.h>

#include <QList>
#include <QMap>
#include <QString>

#include <array>
#include <memory>
#include <optional>
#include <string>

namespace kalahari::editor {
class BookEditor;
}  // namespace kalahari::editor

namespace kalahari::gui {
class MainWindow;
}  // namespace kalahari::gui

namespace kalahari::test {

class SampleBook;

/// @brief A place of the cursor in the text, where the commands of that place work
enum class Place {
    Text,        ///< The start of the first paragraph
    Word,        ///< The first word, selected
    Heading,     ///< The first heading
    Note,        ///< The first footnote
    Image,       ///< The first image, selected
    Table,       ///< The first cell of the first table
    Row,         ///< The first row of the first table, selected
    List,        ///< The first item of the first list
    Annotation,  ///< The first annotation
    Typed,       ///< After a word typed at the start and copied (Undo and Paste work)
};

/// @brief All the places, in the order a command is tried in them
inline constexpr std::array<Place, 10> PLACES = {
    Place::Text, Place::Word, Place::Heading, Place::Note,       Place::Image,
    Place::Table, Place::Row, Place::List,    Place::Annotation, Place::Typed};

/// @brief The name of @p place: "text", "word"...
[[nodiscard]] QString nameOf(Place place);

/// @brief A book window of its own, shown and active, with the sample book (sample_book.h)
///        open and its chapter with every kind of element in front, the keys in its text;
///        the clock of its statistics of writing stands, at the same moment in every window
class BookWindow {
public:
    BookWindow();
    ~BookWindow();
    BookWindow(const BookWindow&) = delete;
    BookWindow& operator=(const BookWindow&) = delete;
    BookWindow(BookWindow&&) = delete;
    BookWindow& operator=(BookWindow&&) = delete;

    [[nodiscard]] gui::MainWindow& window() const { return *m_window; }
    [[nodiscard]] const SampleBook& book() const { return *m_book; }

    /// @brief The text of the chapter in front
    [[nodiscard]] editor::BookEditor& text() const;

    /// @brief The cursor at @p place of the text of the chapter with every kind of element,
    ///        the chapter in front and the keys in its text
    /// @return Whether the text has such a place
    bool putCursor(Place place) const;

    /// @brief Whether command @p id works now
    [[nodiscard]] bool enabled(const std::string& id) const;

    /// @brief The cursor at the first place of PLACES where command @p id works
    /// @return The place; none when the command works nowhere in the text
    std::optional<Place> placeFor(const std::string& id) const;

    /// @brief Run command @p id as its menu item does
    gui::CommandExecutionResult run(const std::string& id) const;

    /// @brief The texts of the book as the editor shows them, by their titles: each opened in
    ///        front in turn, then the chapter with every kind of element in front again
    [[nodiscard]] QMap<QString, QString> texts() const;

    /// @brief Open the book again from File > Recent Books, as the writer does after closing
    ///        it, the chapter with every kind of element in front
    void openAgain() const;

    /// @brief The tab in front among the tabs of the texts and the tools of the window
    [[nodiscard]] const QWidget* frontTab() const;

    /// @brief The context menu of the text at each place, as the menu key opens it there
    [[nodiscard]] QList<Opener> textMenus() const;

    /// @brief Each element of the book opened from the Navigator as the writer opens it, by
    ///        Enter or a double click
    [[nodiscard]] QList<Opener> elementOpeners() const;

    /// @brief Each material of the book opened on its card from its list as the writer opens
    ///        it, by Enter: the materials of the lists open in the window (elementOpeners()
    ///        opens them), each once
    [[nodiscard]] QList<Opener> materialOpeners() const;

private:
    // The summary of the writing session would ask when the book closes
    ChangedSetting<bool> m_noSummary{"stats.sessionSummary", false};
    std::unique_ptr<gui::MainWindow> m_window;
    std::unique_ptr<SampleBook> m_book;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_BOOK_WINDOW_H
