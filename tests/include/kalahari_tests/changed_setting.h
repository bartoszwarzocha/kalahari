// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file changed_setting.h
/// @brief A setting kept or changed for one test, and as it was again when the test ends;
///        several settings kept so

#ifndef KALAHARI_TESTS_CHANGED_SETTING_H
#define KALAHARI_TESTS_CHANGED_SETTING_H

#include "kalahari/core/settings_manager.h"
#include "kalahari/core/settings_schema.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kalahari::test {

/// @brief A setting the test may change; when the test ends it is as it was: its value comes
///        back, or it has none again
template <typename T>
class KeptSetting {
public:
 /// @brief Keep setting @p key as it is
 explicit KeptSetting(std::string key) : m_key(std::move(key)) {
     const core::SettingsManager& settings = core::SettingsManager::getInstance();
     if (settings.hasKey(m_key)) {
         m_saved = settings.get<T>(m_key);
     }
 }
 /// @brief Give the setting the value kept, or take away the one of the test
 ~KeptSetting() {
     try {
         core::SettingsManager& settings = core::SettingsManager::getInstance();
         if (m_saved.has_value()) {
             settings.set<T>(m_key, *m_saved);
         } else {
             settings.removeKey(m_key);
         }
     } catch (...) {
         // A destructor may not throw: the later tests then find the setting of this one
         static_cast<void>(std::fputs("KeptSetting: the setting of the test stays\n", stderr));
     }
    }
    KeptSetting(const KeptSetting&) = delete;
    KeptSetting& operator=(const KeptSetting&) = delete;
    KeptSetting(KeptSetting&&) = delete;
    KeptSetting& operator=(KeptSetting&&) = delete;

    /// @brief The key of the setting
    [[nodiscard]] const std::string& key() const { return m_key; }

    /// @brief Give the setting the value @p value for the rest of the test
    void set(const T& value) const { core::SettingsManager::getInstance().set<T>(m_key, value); }

private:
    std::string m_key;
    std::optional<T> m_saved;  ///< Its value, or none when it had none
};

/// @brief A setting with a value of the test; when the test ends it is as it was
template <typename T>
class ChangedSetting : public KeptSetting<T> {
public:
    /// @brief Give setting @p key the value @p value
 ChangedSetting(std::string key, const T& value) : KeptSetting<T>(std::move(key)) {
     this->set(value);
 }
};

/// @brief The keys of the settings of the schema that start with one of @p prefixes ("export.")
[[nodiscard]] inline std::vector<std::string> settingsStartingWith(
    std::initializer_list<std::string_view> prefixes) {
    std::vector<std::string> keys;
    for (const auto& [key, fallback] : core::settings_schema::defaults()) {
        const auto startsKey = [&key](std::string_view prefix) {
            return key.starts_with(prefix);
        };
        if (std::ranges::any_of(prefixes, startsKey)) {
            keys.push_back(key);
        }
    }
    return keys;
}

/// @brief Some settings the test may change; when the test ends each is as it was: its value
///        comes back, or it has none again
class KeptSettings {
public:
 /// @brief Keep the settings @p keys as they are
 explicit KeptSettings(const std::vector<std::string>& keys) {
     const core::SettingsManager& settings = core::SettingsManager::getInstance();
     for (const std::string& key : keys) {
         std::optional<nlohmann::json> value;
         if (settings.hasKey(key)) {
             value = settings.get<nlohmann::json>(key);
         }
         m_saved.emplace_back(key, std::move(value));
     }
 }
 /// @brief Give the settings the values kept, or take away the ones of the test
 ~KeptSettings() {
     try {
         core::SettingsManager& settings = core::SettingsManager::getInstance();
         for (const auto& [key, value] : m_saved) {
             if (value.has_value()) {
                 settings.set<nlohmann::json>(key, *value);
             } else {
                 settings.removeKey(key);
             }
         }
     } catch (...) {
         // A destructor may not throw: the later tests then find the settings of this one
         static_cast<void>(std::fputs("KeptSettings: the settings of the test stay\n", stderr));
     }
    }
    KeptSettings(const KeptSettings&) = delete;
    KeptSettings& operator=(const KeptSettings&) = delete;
    KeptSettings(KeptSettings&&) = delete;
    KeptSettings& operator=(KeptSettings&&) = delete;

private:
 std::vector<std::pair<std::string, std::optional<nlohmann::json>>> m_saved;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_CHANGED_SETTING_H
