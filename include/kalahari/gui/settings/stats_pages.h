// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file stats_pages.h
/// @brief Settings > Statistics and Goals: Bar and Panel, Counting, Notifications and Colors
///
/// Four short pages instead of one long one. Each has a few groups with headings; an option is
/// one row with a short note under it in plain words; the settings that are seldom changed are
/// under the button "Advanced Settings", as on the Grammar page. The goals and the deadlines
/// themselves are not here: they are on the tab Writing Goals and Deadlines.

#ifndef KALAHARI_GUI_SETTINGS_STATS_PAGES_H
#define KALAHARI_GUI_SETTINGS_STATS_PAGES_H

#include "kalahari/gui/settings/settings_page.h"

#include <string>
#include <vector>

class QCheckBox;
class QColor;
class QComboBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLayout;
class QSpinBox;
class QToolButton;

namespace kalahari::gui {

class ColorConfigWidget;

/// @brief What the pages of the statistics share: options with notes and the advanced settings
class StatsSettingsPage : public SettingsPage {
    Q_OBJECT

public:
    /// @brief An empty page: the page that derives from it adds the controls
    explicit StatsSettingsPage(QWidget* parent = nullptr);

    /// @brief The button that shows the advanced settings; nullptr on a page without them
    [[nodiscard]] QToolButton* advancedToggle() const { return advancedSettingsButton(); }

    /// @brief The group of the advanced settings; nullptr on a page without them
    [[nodiscard]] QGroupBox* advancedGroup() const { return m_advancedGroup; }

protected:
    /// @brief A check box bound to @p key in @p layout, with a note under it in line with its
    /// text
    QCheckBox* addOption(QLayout* layout, const QString& text, const std::string& key,
                         const QString& note = QString());

    /// @brief A short text on top of the page: what it is about
    QLabel* addIntro(const QString& text);

    /// @brief The button "Advanced Settings" and the group it shows, hidden at first
    ///        (addAdvancedGroup())
    /// @param title The heading of the group
    QFormLayout* addAdvanced(const QString& title);

private:
    QGroupBox* m_advancedGroup{nullptr};
};

/// @brief Settings > Statistics and Goals > Bar and Panel
class StatsBarPage : public StatsSettingsPage {
    Q_OBJECT
public:
    /// @brief The page Statistics and Goals > Bar and Panel, its controls bound to the settings
    explicit StatsBarPage(QWidget* parent = nullptr);
};

/// @brief Settings > Statistics and Goals > Counting
class StatsCountingPage : public StatsSettingsPage {
    Q_OBJECT
public:
    /// @brief The page Statistics and Goals > Counting, its controls bound to the settings
    explicit StatsCountingPage(QWidget* parent = nullptr);

private:
    /// @brief "Cutting to the clippings is not deleting" (the words of the day stay as they
    ///        were) in @p counting, under @p goal, the list of what counts toward the goal: only
    ///        for the words added
    void addClippingsOption(QFormLayout* counting, const QComboBox* goal);
};

/// @brief Settings > Statistics and Goals > Notifications
class StatsNotificationsPage : public StatsSettingsPage {
    Q_OBJECT
public:
    /// @brief The page Statistics and Goals > Notifications, its controls bound to the settings
    explicit StatsNotificationsPage(QWidget* parent = nullptr);
};

/// @brief Settings > Statistics and Goals > Colors: the colors of the graphs, of the bar of the
/// daily goal and of the pace of work, of each theme of the program, with a preview
class StatsColorsPage : public StatsSettingsPage {
    Q_OBJECT
public:
    /// @brief The page Statistics and Goals > Colors, its controls bound to the settings
    explicit StatsColorsPage(QWidget* parent = nullptr);

private:
    /// @brief The group of the colors of one theme
    void addTheme(const QString& themeName);

    /// @brief The title of the group of the theme @p themeName
    [[nodiscard]] static QString themeTitle(const QString& themeName);

    /// @brief The labels of the colors, in the order of StatsColors::keys()
    [[nodiscard]] static std::vector<QString> colorLabels();

    /// @brief Add the field of the color @p key of the theme @p name to @p form, bound to its
    ///        setting; the theme's own color @p themeColor is not kept
    ColorConfigWidget* addColor(QFormLayout* form, const QString& label, const std::string& name,
                                const std::string& key, const QColor& themeColor);

    /// @brief Add the field of the fill under the lines of the theme @p name to @p form, bound
    ///        to its setting; @p defaultFill is not kept
    QSpinBox* addFill(QFormLayout* form, const std::string& name, int defaultFill);
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_SETTINGS_STATS_PAGES_H
