// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file association_stand_in.h
/// @brief A stand-in for the system's programs of the files, which the program asks and
///        changes in place of the real one until the test ends

#ifndef KALAHARI_TESTS_GUI_ASSOCIATION_STAND_IN_H
#define KALAHARI_TESTS_GUI_ASSOCIATION_STAND_IN_H

#include <kalahari/gui/utils/file_associations.h>

#include <QString>

#include <functional>
#include <map>
#include <memory>
#include <utility>

namespace kalahari::test {

/// @brief A system the program talks to instead of the real one: it keeps what the program
///        made of the files and counts what the program asked of it
class AssociationStandIn final : public gui::FileAssociationSystem {
public:
    std::map<QString, gui::FileAssociation> states;  ///< By extension
    bool settingsWindow = false;                     ///< The system has a window of its settings
    bool settingsOpen = true;                        ///< What openSettingsWindow() gives
    int settingsOpened = 0;                          ///< How many times that window was opened
    int associations = 0;                            ///< How many times associate() was called
    QString problem;                                 ///< What associate() reports
    bool later = false;                              ///< associate() keeps done in pending
    std::function<void(const QString&)> pending;     ///< The kept done, for the test to call

    [[nodiscard]] gui::FileAssociation current(const gui::KalahariFileType& type) const override {
        const auto found = states.find(type.extension);
        return found == states.end()
                   ? gui::FileAssociation{.state = gui::FileAssociation::State::NoProgram,
                                          .program = {}}
                   : found->second;
    }

    void associate(std::function<void(const QString&)> done) override {
        ++associations;
        if (problem.isEmpty() && !settingsWindow) {
            for (const auto& type : gui::kalahariFileTypes()) {
                states[type.extension] = {.state = gui::FileAssociation::State::Kalahari,
                                          .program = {}};
            }
        }
        if (later) {
            pending = std::move(done);
        } else {
            done(problem);
        }
    }

    [[nodiscard]] bool hasSettingsWindow() const override { return settingsWindow; }

    bool openSettingsWindow() override {
        ++settingsOpened;
        return settingsOpen;
    }
};

/// @brief The stand-in in place of the system until the test ends; the real one comes back
///        after it
struct AssociationStandInGuard {
    AssociationStandIn* system;  ///< The stand-in the program talks to
    /// @param settingsWindow Whether the stand-in has the window of the system's settings
    explicit AssociationStandInGuard(bool settingsWindow = false) {
        auto standIn = std::make_unique<AssociationStandIn>();
        standIn->settingsWindow = settingsWindow;
        system = standIn.get();
        gui::setFileAssociationSystemForTests(std::move(standIn));
    }
    /// @brief Bring the real system back
    ~AssociationStandInGuard() { gui::setFileAssociationSystemForTests(nullptr); }

    AssociationStandInGuard(const AssociationStandInGuard&) = delete;
    AssociationStandInGuard& operator=(const AssociationStandInGuard&) = delete;
    AssociationStandInGuard(AssociationStandInGuard&&) = delete;
    AssociationStandInGuard& operator=(AssociationStandInGuard&&) = delete;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_GUI_ASSOCIATION_STAND_IN_H
