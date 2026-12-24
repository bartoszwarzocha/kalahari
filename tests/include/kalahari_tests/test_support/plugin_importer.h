// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_importer.h
/// @brief An importer of a plugin the tests register: screenplays, File > Import > Other
///        Formats

#ifndef KALAHARI_TESTS_TEST_SUPPORT_PLUGIN_IMPORTER_H
#define KALAHARI_TESTS_TEST_SUPPORT_PLUGIN_IMPORTER_H

#include <kalahari/core/extension_points.h>

#include <memory>
#include <string>
#include <vector>

class QCheckBox;
class QWidget;

namespace kalahari::test {

/// @brief An importer of a plugin: screenplays (Fountain) with a tab of options, each scene a
///        text, and formats the program leaves out (one of its own, one without an
///        extension, one without an id). A file whose name ends with "broken.fountain" cannot
///        be read.
class ScreenplayImporter : public core::IImporter {
public:
    [[nodiscard]] std::string getPluginId() const override;
    [[nodiscard]] std::string getVersion() const override;
    void onInit() override {
        // Nothing to start: the importer keeps no state of the program
    }
    void onActivate() override {
        // Nothing to start: the importer keeps no state of the program
    }
    [[nodiscard]] std::vector<core::ImportFormatInfo> getFormats() const override;
    /// @brief The tab of the options of the screenplays: "Each scene as a text", on
    QWidget* createOptionsPage(const std::string& format, QWidget* parent) override;
    /// @brief The title of the screenplay and a text of each scene, or one text of all of
    ///        them with the option off
    std::vector<core::ImportTextInfo> importDocument(const std::string& format,
                                                     const std::string& filepath) override;

    /// @brief The files read
    [[nodiscard]] int reads() const { return m_reads; }

private:
    QCheckBox* m_scenes = nullptr;
    int m_reads = 0;
};

/// @brief The importer of a plugin registered while it lives
class RegisteredImporter {
public:
    /// @brief Register the importer as a plugin's
    RegisteredImporter();
    /// @brief Take it off the plugins again
    ~RegisteredImporter();
    RegisteredImporter(const RegisteredImporter&) = delete;
    RegisteredImporter& operator=(const RegisteredImporter&) = delete;
    RegisteredImporter(RegisteredImporter&&) = delete;
    RegisteredImporter& operator=(RegisteredImporter&&) = delete;

    std::shared_ptr<ScreenplayImporter> importer;  ///< The importer registered
};

}  // namespace kalahari::test

#endif  // KALAHARI_TESTS_TEST_SUPPORT_PLUGIN_IMPORTER_H
