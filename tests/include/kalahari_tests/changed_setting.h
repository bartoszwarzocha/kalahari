// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file changed_setting.h
/// @brief A setting kept or changed for one test, and set back when the test ends; settings
///        of a kind kept so

#ifndef KALAHARI_TESTS_CHANGED_SETTING_H
#define KALAHARI_TESTS_CHANGED_SETTING_H

#include "kalahari/core/settings_manager.h"
#include "kalahari/core/settings_schema.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kalahari::test {

/// @brief A setting the test may change; the value it had comes back when the test ends
template <typename T>
class KeptSetting {
public:
    /// @brief Keep the value of setting @p key (@p fallback when it has none)
    explicit KeptSetting(std::string key, const T& fallback = T())
        : m_key(std::move(key)),
          m_saved(core::SettingsManager::getInstance().get<T>(m_key, fallback)) {}
    /// @brief Give the setting the value kept
    ~KeptSetting() {
        try {
            core::SettingsManager::getInstance().set<T>(m_key, m_saved);
        } catch (...) {
            // A destructor may not throw: the later tests then find the setting of this one
            static_cast<void>(
                std::fputs("KeptSetting: the setting of the test stays\n", stderr));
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
    T m_saved;
};

/// @brief A setting with a value of the test; the value it had comes back when the test ends
template <typename T>
class ChangedSetting : public KeptSetting<T> {
public:
    /// @brief Give setting @p key the value @p value
    ChangedSetting(std::string key, const T& value) : KeptSetting<T>(std::move(key), value) {
        this->set(value);
    }
};

/// @brief The settings of the schema whose keys start with one of some prefixes ("export."),
///        which the test may change; the values they had come back when the test ends
class KeptSettings {
public:
    /// @brief Keep the values of the settings whose keys start with one of @p prefixes
    KeptSettings(std::initializer_list<std::string_view> prefixes) {
        const core::SettingsManager& settings = core::SettingsManager::getInstance();
        for (const auto& [key, fallback] : core::settings_schema::defaults()) {
            for (const std::string_view prefix : prefixes) {
                if (key.starts_with(prefix)) {
                    m_saved.emplace_back(key, settings.get<nlohmann::json>(key, fallback));
                    break;
                }
            }
        }
    }
    /// @brief Give the settings the values kept
    ~KeptSettings() {
        try {
            core::SettingsManager& settings = core::SettingsManager::getInstance();
            for (const auto& [key, value] : m_saved) {
                settings.set<nlohmann::json>(key, value);
            }
        } catch (...) {
            // A destructor may not throw: the later tests then find the settings of this one
            static_cast<void>(
                std::fputs("KeptSettings: the settings of the test stay\n", stderr));
        }
    }
    KeptSettings(const KeptSettings&) = delete;
    KeptSettings& operator=(const KeptSettings&) = delete;
    KeptSettings(KeptSettings&&) = delete;
    KeptSettings& operator=(KeptSettings&&) = delete;

private:
    std::vector<std::pair<std::string, nlohmann::json>> m_saved;
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_CHANGED_SETTING_H
