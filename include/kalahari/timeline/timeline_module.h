// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file timeline_module.h
/// @brief The module of the timelines: what the program knows of it

#ifndef KALAHARI_TIMELINE_TIMELINE_MODULE_H
#define KALAHARI_TIMELINE_TIMELINE_MODULE_H

#include <kalahari/core/window_editor_provider.h>
#include <kalahari/gui/plan_chronology.h>

namespace kalahari::timeline {

/// @brief The editor "timeline" of the window kinds: the files of new timelines, their tabs
/// and Settings > Timelines
class TimelineModule : public core::IWindowEditorProvider {
public:
    /// @brief Its id among the editors of the window kinds
    static constexpr const char* EDITOR_ID = "timeline";
    /// @brief The extension of the files of the timelines
    static constexpr const char* FILE_SUFFIX = "ktl";

    [[nodiscard]] std::string getPluginId() const override;
    [[nodiscard]] std::string getVersion() const override;
    void onInit() override;
    void onActivate() override;

    [[nodiscard]] QString editorId() const override;
    [[nodiscard]] QString fileSuffix() const override;
    [[nodiscard]] QByteArray newFile() const override;
    [[nodiscard]] QWidget* createEditor(const core::WindowEditorContext& context,
                                        QWidget* parent) override;
    [[nodiscard]] QString settingsTitle() const override;
    [[nodiscard]] QWidget* createSettingsPage() override;
};

/// @brief The chronology of the Book Plan: its view, which the board knows as
/// gui::PlanChronology, and the plan of the time of a new book
class PlanChronologyModule : public core::IPlugin, public gui::IPlanChronologyProvider {
public:
    [[nodiscard]] std::string getPluginId() const override;
    [[nodiscard]] std::string getVersion() const override;
    void onInit() override;
    void onActivate() override;
    [[nodiscard]] gui::PlanChronology* createChronology(QWidget* parent) override;
    [[nodiscard]] QJsonObject newPlan() const override;
    [[nodiscard]] gui::PlanTimelineTimes timelineTimes(
        const core::ProjectManager& book) const override;
};

/// @brief Register the module of the timelines: its providers (the editor of the timelines, the
/// chronology of the Book Plan) and the defaults of its settings
///
/// The program calls it once, before its first window; nothing else of the program names the
/// classes of the module.
void registerTimelineModule();

}  // namespace kalahari::timeline

#endif  // KALAHARI_TIMELINE_TIMELINE_MODULE_H
