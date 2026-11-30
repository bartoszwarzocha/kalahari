// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file python_bindings.cpp
/// @brief The kalahari_api extension module, for Python scripts outside the program
///
/// The program's own interpreter has the same module built in (plugin_api_embedded.cpp); both
/// are filled by core::definePluginApi().

#include <kalahari/core/event_bus.h>
#include <kalahari/core/logger.h>
#include <kalahari/core/plugin_api.h>

#include <pybind11/functional.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

PYBIND11_MODULE(kalahari_api, m) {
    kalahari::core::definePluginApi(m.ptr());
}
