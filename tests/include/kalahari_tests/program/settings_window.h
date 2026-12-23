// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_window.h
/// @brief The Settings window of a book window as the writer uses it, and the settings the
///        program keeps, for the tests of the whole program

#ifndef KALAHARI_TESTS_PROGRAM_SETTINGS_WINDOW_H
#define KALAHARI_TESTS_PROGRAM_SETTINGS_WINDOW_H

#include <nlohmann/json.hpp>

#include <QPointer>
#include <QString>
#include <QStringList>

#include <map>
#include <string>

class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;

namespace kalahari::gui {
class SettingsDialog;
}  // namespace kalahari::gui

namespace kalahari::test {

/// @brief The settings of the program, each by its key ("editor.fontSize"): the default of a
///        listed setting that has no value of its own
class StoredSettings {
public:
    /// @brief The settings the program has now
    [[nodiscard]] static StoredSettings inProgram();

    /// @brief The settings in the file of the settings now, which the program reads when it
    ///        starts
    [[nodiscard]] static StoredSettings inFile();

    /// @brief The settings written in their file, as the program writes them when it closes,
    ///        and read from it, as the program reads them when it starts again
    static void readAgain();

    /// @brief The keys whose value is not the same in @p other
    [[nodiscard]] QStringList changedIn(const StoredSettings& other) const;

    /// @brief Whether setting @p key has a value, its own or its default
    [[nodiscard]] bool has(const QString& key) const;

    /// @brief The value of setting @p key, as JSON writes it ("12", "\"Light\""); empty
    ///        without a value
    [[nodiscard]] QString valueOf(const QString& key) const;

private:
    std::map<std::string, nlohmann::json> m_values;
};

/// @brief The Settings window of a book window, as the writer uses it: the tree of its pages,
///        the page shown, Apply
class SettingsWindow {
public:
    /// @brief The window @p window, which shows
    explicit SettingsWindow(gui::SettingsDialog& window);

    /// @brief The pages, as the tree names them: "Editor / Colors"
    [[nodiscard]] QStringList pages() const;

    /// @brief Show page @p page, as the writer chooses it in the tree, with its advanced
    ///        settings shown (the button "Advanced Settings" pressed)
    void showPage(const QString& page);

    /// @brief The contents of the page shown
    [[nodiscard]] QWidget& page() const;

    /// @brief The focus in the tree of the pages, as after a page chosen: not in an option,
    ///        whose text the commands of the book window (Copy, Cut) would follow
    void focusPages();

    /// @brief Whether the window has changes it has not applied
    [[nodiscard]] bool changed() const;

    /// @brief Press Apply, as the writer does
    /// @return The keys of the settings the window told the program it wrote
    QStringList apply();

private:
    /// The item of the tree of page @p page
    [[nodiscard]] QTreeWidgetItem* itemOf(const QString& page) const;

    QPointer<gui::SettingsDialog> m_window;
    QPointer<QTreeWidget> m_tree;      ///< The tree of the pages
    QPointer<QStackedWidget> m_pages;  ///< The pages, the one chosen in the tree shown
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_PROGRAM_SETTINGS_WINDOW_H
