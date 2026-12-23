// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_archive.h
/// @brief ZIP plugin archive extraction and management
///
/// This file provides the PluginArchive class, a RAII wrapper for extracting
/// .kplugin ZIP archives to a temporary directory. The archive is automatically
/// cleaned up when the object is destroyed.
///
/// Example usage:
/// @code
/// PluginArchive archive("/path/to/plugin.kplugin");
/// if (archive.isValid()) {
///     auto extracted_path = archive.getExtractedPath();
///     // Work with extracted files...
/// }
/// // Automatic cleanup on destruction
/// @endcode

#ifndef KALAHARI_CORE_PLUGIN_ARCHIVE_H
#define KALAHARI_CORE_PLUGIN_ARCHIVE_H

#include <filesystem>
#include <string>

namespace kalahari::core {

/// @brief RAII wrapper for ZIP plugin archive extraction
///
/// Extracts .kplugin files to a temporary directory and ensures automatic
/// cleanup on destruction. Thread-safe for individual instances (not shared).
///
/// The files of the archive are written only in its own folder: an archive with a file named
/// to go elsewhere ("../x", "/x", "\\x", "C:x") or without a name is not unpacked at all. An
/// archive that is not unpacked leaves nothing behind, and errorMessage() says why; nothing
/// throws.
class PluginArchive {
public:
    /// @brief Extract .kplugin file to temporary directory
    /// @param plugin_path Path to .kplugin file
    ///
    /// Extracts the ZIP archive to ~/.local/share/Kalahari/plugins/temp/<unique_id>/
    /// The extraction happens in the constructor. Use isValid() to check success.
    explicit PluginArchive(const std::filesystem::path& plugin_path);

    /// @brief Cleanup extracted files on destruction
    ///
    /// Removes the temporary directory and all extracted files.
    /// Errors during cleanup are logged but don't throw exceptions.
    ~PluginArchive();

    // Prevent copying (move is allowed)
    PluginArchive(const PluginArchive&) = delete;
    PluginArchive& operator=(const PluginArchive&) = delete;

    // Allow moving
    /// @brief Takes over the files @p other unpacked; @p other is left with none
    PluginArchive(PluginArchive&& other) noexcept;
    /// @brief Removes its own unpacked files, then takes over those of @p other
    PluginArchive& operator=(PluginArchive&& other) noexcept;

    /// @brief Check if extraction was successful
    /// @return true if archive was extracted successfully
    [[nodiscard]] bool isValid() const;

    /// @brief Why the archive was not unpacked, for the writer: translated, in UTF-8; empty
    /// when it was unpacked
    [[nodiscard]] const std::string& errorMessage() const;

    /// @brief Get path to extracted directory
    /// @return Path to temporary directory containing extracted files
    ///
    /// Returns empty path if extraction failed. Check isValid() first.
    [[nodiscard]] const std::filesystem::path& getExtractedPath() const;

    /// @brief Check if manifest.json exists in extracted files
    /// @return true if manifest.json is present
    [[nodiscard]] bool hasManifest() const;

    /// @brief Get the original .kplugin file path
    /// @return Path to source .kplugin file
    [[nodiscard]] const std::filesystem::path& getArchivePath() const;

private:
    /// @brief Get platform-specific temporary plugin directory
    /// @return Path to ~/.local/share/Kalahari/plugins/temp/ (or platform equivalent); in test
    ///         mode a folder in the temporary directory
    static std::filesystem::path getTempPluginDir();

    /// @brief Extract ZIP archive to target directory
    /// @param archive_path Path to .kplugin file
    /// @param target_dir Directory to extract to, made with the directories above it
    /// @return true if extraction succeeded; otherwise m_error says why
    bool extractArchive(const std::filesystem::path& archive_path,
                       const std::filesystem::path& target_dir);

    std::filesystem::path m_archive_path;    ///< Original .kplugin file path
    std::filesystem::path m_extracted_dir;   ///< Temporary directory with extracted files
    bool m_is_valid = false;                 ///< Extraction success flag
    std::string m_error;                     ///< Why extraction failed, for the writer
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_PLUGIN_ARCHIVE_H
