// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file registered_timelines.h
/// @brief The module of the timelines registered for one test, and gone when the test ends

#ifndef KALAHARI_TESTS_TIMELINE_REGISTERED_TIMELINES_H
#define KALAHARI_TESTS_TIMELINE_REGISTERED_TIMELINES_H

#include <kalahari/core/extension_points.h>
#include <kalahari/timeline/timeline_module.h>

namespace kalahari::test {

/// @brief The module of the timelines (its editor, the chronology of the Book Plan and its
///        settings) until the test ends; the tests after it find the program without it
class RegisteredTimelines {
public:
    /// @brief Register the module
    RegisteredTimelines() { timeline::registerTimelineModule(); }
    /// @brief Take it off again
    ~RegisteredTimelines() {
        auto& registry = core::ExtensionPointRegistry::getInstance();
        registry.unregisterPlugin("kalahari.timelines");
        registry.unregisterPlugin("kalahari.timelines.plan");
    }
    RegisteredTimelines(const RegisteredTimelines&) = delete;
    RegisteredTimelines& operator=(const RegisteredTimelines&) = delete;
    RegisteredTimelines(RegisteredTimelines&&) = delete;
    RegisteredTimelines& operator=(RegisteredTimelines&&) = delete;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TIMELINE_REGISTERED_TIMELINES_H
