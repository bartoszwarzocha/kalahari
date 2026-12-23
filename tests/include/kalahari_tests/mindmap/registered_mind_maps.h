// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file registered_mind_maps.h
/// @brief The module of the mind maps registered for one test, and gone when the test ends

#ifndef KALAHARI_TESTS_MINDMAP_REGISTERED_MIND_MAPS_H
#define KALAHARI_TESTS_MINDMAP_REGISTERED_MIND_MAPS_H

#include <kalahari/core/extension_points.h>
#include <kalahari/mindmap/mind_map_module.h>

namespace kalahari::test {

/// @brief The module of the mind maps (its editor, New Relation Map... and its settings) until
///        the test ends; the tests after it find the program without it
class RegisteredMindMaps {
public:
    /// @brief Register the module
    RegisteredMindMaps() { mindmap::registerMindMapModule(); }
    /// @brief Take it off again
    ~RegisteredMindMaps() {
        core::ExtensionPointRegistry::getInstance().unregisterPlugin("kalahari.mindmaps");
    }
    RegisteredMindMaps(const RegisteredMindMaps&) = delete;
    RegisteredMindMaps& operator=(const RegisteredMindMaps&) = delete;
    RegisteredMindMaps(RegisteredMindMaps&&) = delete;
    RegisteredMindMaps& operator=(RegisteredMindMaps&&) = delete;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_MINDMAP_REGISTERED_MIND_MAPS_H
