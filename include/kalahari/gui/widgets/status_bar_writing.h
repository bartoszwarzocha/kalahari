// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file status_bar_writing.h
/// @brief The time of writing today and the days in a row, in the status bar

#ifndef KALAHARI_GUI_WIDGETS_STATUS_BAR_WRITING_H
#define KALAHARI_GUI_WIDGETS_STATUS_BAR_WRITING_H

#include <QObject>

class QLabel;
class QStatusBar;

namespace kalahari::gui {

class WritingStatsModel;

/// @brief Two labels on the right of the status bar, after the reading time: a clock with the
/// time of writing today and a flame with the days in a row
///
/// They follow the statistics, and show as the setting stats.statusBar says.
class StatusBarWriting : public QObject {
    Q_OBJECT

public:
    /// @brief The setting that shows them
    static constexpr const char* SETTING = "stats.statusBar";

    /// @brief Add the labels to the right of @p statusBar
    StatusBarWriting(QStatusBar* statusBar, WritingStatsModel* model, QObject* parent = nullptr);
    ~StatusBarWriting() override;

    StatusBarWriting(const StatusBarWriting&) = delete;
    StatusBarWriting& operator=(const StatusBarWriting&) = delete;
    StatusBarWriting(StatusBarWriting&&) = delete;
    StatusBarWriting& operator=(StatusBarWriting&&) = delete;

    /// @brief The label of the time of writing
    [[nodiscard]] QLabel* timeLabel() const { return m_time; }

    /// @brief The label of the days in a row
    [[nodiscard]] QLabel* streakLabel() const { return m_streak; }

public slots:
    /// @brief Show what the statistics have now, as the setting says
    void update();

private:
    // Plain, cleared when the statistics go: clang-tidy's analyzer reports a QPointer as a use
    // of freed memory
    WritingStatsModel* m_model{nullptr};
    QLabel* m_time = nullptr;
    QLabel* m_streak = nullptr;
    int m_settingsListener = -1;
};

}  // namespace kalahari::gui

#endif  // KALAHARI_GUI_WIDGETS_STATUS_BAR_WRITING_H
