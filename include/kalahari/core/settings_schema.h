// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_schema.h
/// @brief The one list of application settings and their default values
///
/// Every setting stored in settings.json has its default value here and nowhere
/// else. SettingsManager::get() falls back to this list when a key is missing, so
/// callers do not repeat defaults. Per-theme colors (themes.<name>.*,
/// icons.themes.<name>.*) are not listed: their defaults come from the theme files.

#ifndef KALAHARI_CORE_SETTINGS_SCHEMA_H
#define KALAHARI_CORE_SETTINGS_SCHEMA_H

#include <nlohmann/json.hpp>

#include <map>
#include <string>

namespace kalahari::core::settings_schema {

/// @brief The port LanguageTool usually listens on: the default of editor.grammarCheck.port, and
///        the port of the server on this computer until the settings give one
inline constexpr int LANGUAGE_TOOL_PORT = 8081;

/// @brief Default value of a setting
/// @param key Setting key; '.' and '/' both separate levels ("icons.sizes.menu")
/// @return Pointer to the default value, or nullptr if the key is not listed
const nlohmann::json* defaultValue(const std::string& key);

/// @brief All listed settings (key with '.' separators -> default value)
const std::map<std::string, nlohmann::json>& defaults();

/// @brief List the settings of a module of the program (mind maps, timelines) with their
/// default values, so that the module keeps its settings itself; a key listed already keeps
/// its value. A module adds them once, when it is registered, before any window reads them.
void addDefaults(const std::map<std::string, nlohmann::json>& moduleDefaults);

/// @brief Whether a changed setting takes effect only after restarting Kalahari
/// @param key Setting key; '.' and '/' both separate levels
bool requiresRestart(const std::string& key);

} // namespace kalahari::core::settings_schema

#endif  // KALAHARI_CORE_SETTINGS_SCHEMA_H
