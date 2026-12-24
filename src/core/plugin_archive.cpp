// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file plugin_archive.cpp
/// @brief Plugin archive implementation

#include <kalahari/core/plugin_archive.h>

#include <kalahari/core/logger.h>
#include <kalahari/core/settings_manager.h>
#include <kalahari/core/unicode_paths.h>
#include <kalahari/core/zip_handles.h>

#include <zip.h>

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QtGlobal>

#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
// After windows.h: the Windows headers below need its types
#include <shlobj.h>
#endif

namespace kalahari::core {

namespace {

/// @brief A message for the writer, translated (lupdate finds it in gui/utils/core_texts.cpp)
QString message(const char* source) {
    return QCoreApplication::translate("kalahari::core::PluginArchive", source);
}

/// @brief Path @p path as text, for a message
QString textOf(const std::filesystem::path& path) {
    return QString::fromStdString(pathText(path));
}

/// @brief Give the writer @p text in @p error, and log it
/// @return false: the archive was not unpacked
bool failed(std::string& error, const QString& text) {
    error = text.toStdString();
    Logger::getInstance().error("PluginArchive: {}", error);
    return false;
}

/// @brief Whether file @p name of an archive (not empty) is written in the folder the archive
/// is unpacked to: it has no root ("/x", "\\x"), no drive ("C:x") and no ".."
///
/// "\\" separates the folders of a path on Windows, so it counts as a separator on every
/// system: an archive unpacks the same everywhere.
bool staysInFolder(std::string_view name) {
    if (name.front() == '/' || name.front() == '\\') {
        return false;
    }
    if (name.size() >= 2 && name[1] == ':' &&
        std::isalpha(static_cast<unsigned char>(name.front())) != 0) {
        return false;
    }
    std::size_t start = 0;
    while (true) {
        const std::size_t end = name.find_first_of("/\\", start);
        if (name.substr(start, end == std::string_view::npos ? end : end - start) == "..") {
            return false;
        }
        if (end == std::string_view::npos) {
            return true;
        }
        start = end + 1;
    }
}

/// @brief Why the archive of plugin @p plugin cannot be opened
QString cannotOpen(const QString& plugin) {
    return message("The plugin \"%1\" cannot be opened: its file is not a ZIP archive, it is "
                   "damaged or it cannot be read.")
        .arg(plugin);
}

/// @brief The entries of the open archive of a plugin, unpacked into a folder
///
/// The names come first: nothing of an archive with a file that has no name, or that would be
/// written outside the plugin's folder, is written anywhere.
class ArchiveEntries {
public:
    /// @brief The entries of @p archive, the archive of plugin @p plugin
    ArchiveEntries(zip_t* archive, QString plugin)
        : m_archive(archive), m_plugin(std::move(plugin)) {}

    /// @brief Read the names of the entries
    /// @return false when one cannot be read, has no name or leaves the folder (problem())
    bool readNames() {
        const zip_int64_t count = zip_get_num_entries(m_archive, 0);
        if (count < 0) {
            return fail(cannotOpen(m_plugin));
        }
        m_names.reserve(static_cast<std::size_t>(count));
        for (zip_int64_t i = 0; i < count; ++i) {
            // libzip gives the names of the entries in UTF-8
            const char* entryName = zip_get_name(m_archive, static_cast<zip_uint64_t>(i), 0);
            if (entryName == nullptr) {
                return fail(cannotOpen(m_plugin));
            }
            const std::string_view name(entryName);
            if (name.empty()) {
                return fail(message("The plugin \"%1\" was not unpacked: one of its files has "
                                    "no name.")
                                .arg(m_plugin));
            }
            if (!staysInFolder(name)) {
                return fail(message("The plugin \"%1\" was not unpacked: its file \"%2\" would "
                                    "be written outside the plugin's folder.")
                                .arg(m_plugin, QString::fromUtf8(name.data(),
                                                                 static_cast<qsizetype>(
                                                                     name.size()))));
            }
            m_names.emplace_back(name);
        }
        return true;
    }

    /// @brief Write the entries whose names were read into folder @p target
    /// @return false when a folder or a file cannot be made (problem())
    bool writeInto(const std::filesystem::path& target) {
        if (!makeFolder(target)) {
            return false;
        }
        for (std::size_t i = 0; i < m_names.size(); ++i) {
            if (!writeEntry(i, target)) {
                return false;
            }
        }
        return true;
    }

    /// @brief The number of entries whose names were read
    [[nodiscard]] std::size_t count() const { return m_names.size(); }

    /// @brief Why the archive was not unpacked, for the writer
    [[nodiscard]] const QString& problem() const { return m_problem; }

private:
    /// Entry @p index in its folder in @p target; a folder of the archive ends with "/", so it
    /// is its own folder
    bool writeEntry(std::size_t index, const std::filesystem::path& target) {
        const std::string& name = m_names[index];
        const std::filesystem::path path = (target / pathOfText(name)).make_preferred();
        if (!makeFolder(path.parent_path())) {
            return false;
        }
        if (name.back() == '/') {
            return true;
        }
        const ZipFile file(zip_fopen_index(m_archive, static_cast<zip_uint64_t>(index), 0));
        if (!file) {
            return cannotRead(name);
        }
        std::ofstream output(path, std::ios::binary);
        if (!output) {
            return cannotWrite(path);
        }
        std::array<char, ZIP_READ_CHUNK> buffer{};
        zip_int64_t bytesRead = 0;
        while ((bytesRead = zip_fread(file.get(), buffer.data(), buffer.size())) > 0) {
            output.write(buffer.data(), bytesRead);
        }
        if (bytesRead < 0) {
            return cannotRead(name);
        }
        output.close();
        return output ? true : cannotWrite(path);
    }

    /// Folder @p folder with the folders above it
    bool makeFolder(const std::filesystem::path& folder) {
        std::error_code ec;
        std::filesystem::create_directories(folder, ec);
        if (ec || !std::filesystem::is_directory(folder)) {
            return fail(message("The plugin \"%1\" cannot be unpacked: the folder \"%2\" "
                                "cannot be created.")
                            .arg(m_plugin, textOf(folder)));
        }
        return true;
    }

    bool cannotRead(const std::string& name) {
        return fail(message("The plugin \"%1\" cannot be unpacked: its file \"%2\" cannot be "
                            "read from the archive, which may be damaged.")
                        .arg(m_plugin, QString::fromStdString(name)));
    }

    bool cannotWrite(const std::filesystem::path& file) {
        return fail(message("The plugin \"%1\" cannot be unpacked: the file \"%2\" cannot be "
                            "written.")
                        .arg(m_plugin, textOf(file)));
    }

    bool fail(const QString& text) {
        m_problem = text;
        return false;
    }

    zip_t* m_archive;                  ///< The open archive
    QString m_plugin;                  ///< The name of the plugin, for the problems
    std::vector<std::string> m_names;  ///< The names of the entries, read by readNames()
    QString m_problem;                 ///< Why the entries cannot be unpacked
};
}  // namespace

PluginArchive::PluginArchive(const std::filesystem::path& plugin_path)
    : m_archive_path(plugin_path) {
    try {
        // Generate unique subdirectory: <timestamp>_<random>_<plugin_filename>
        // The random part keeps directories distinct when the same plugin is extracted
        // twice within one second (reload, several app instances, parallel tests);
        // otherwise one archive's destructor would delete the other's files.
        auto now = std::chrono::system_clock::now();
        auto timestamp = std::chrono::system_clock::to_time_t(now);
        std::random_device randomDevice;
        const auto randomPart = (static_cast<std::uint64_t>(randomDevice()) << 32U) |
                                randomDevice();

        std::ostringstream oss;
        oss << timestamp << "_" << std::hex << randomPart << std::dec << "_";
        std::filesystem::path name = oss.str();
        name += plugin_path.stem();

        m_extracted_dir = getTempPluginDir() / name;

        // Extract archive (its folder is made with the folders above it)
        m_is_valid = extractArchive(m_archive_path, m_extracted_dir);
    } catch (const std::exception& e) {
        // The writer gets the reason as a message, as of every other archive not unpacked
        m_is_valid = failed(m_error, message("The plugin \"%1\" cannot be unpacked: %2")
                                         .arg(textOf(plugin_path.filename()),
                                              QString::fromLocal8Bit(e.what())));
    }

    if (m_is_valid) {
        Logger::getInstance().debug("PluginArchive: Extracted {} to {}",
                                   pathText(plugin_path.filename()),
                                   pathText(m_extracted_dir));
    } else if (!m_extracted_dir.empty()) {
        // Nothing of an archive that was not unpacked stays
        std::error_code ignored;
        std::filesystem::remove_all(m_extracted_dir, ignored);
    }
}

PluginArchive::~PluginArchive() {
    if (!m_extracted_dir.empty() && std::filesystem::exists(m_extracted_dir)) {
        try {
            std::filesystem::remove_all(m_extracted_dir);
            Logger::getInstance().debug("PluginArchive: Cleaned up temp directory: {}",
                                       pathText(m_extracted_dir));
        } catch (const std::filesystem::filesystem_error& e) {
            Logger::getInstance().warn("PluginArchive: Failed to cleanup temp directory {}: {}",
                                      pathText(m_extracted_dir), e.what());
        }
    }
}

PluginArchive::PluginArchive(PluginArchive&& other) noexcept
    : m_archive_path(std::move(other.m_archive_path)),
      m_extracted_dir(std::move(other.m_extracted_dir)),
      m_is_valid(other.m_is_valid),
      m_error(std::move(other.m_error)) {
    other.m_is_valid = false;
    other.m_extracted_dir.clear();
}

PluginArchive& PluginArchive::operator=(PluginArchive&& other) noexcept {
    if (this != &other) {
        // Cleanup current resources
        if (!m_extracted_dir.empty() && std::filesystem::exists(m_extracted_dir)) {
            try {
                std::filesystem::remove_all(m_extracted_dir);
            } catch (...) {
                Logger::getInstance().warn("PluginArchive: Unknown exception during move cleanup (ignored)");
            }
        }

        // Move from other
        m_archive_path = std::move(other.m_archive_path);
        m_extracted_dir = std::move(other.m_extracted_dir);
        m_is_valid = other.m_is_valid;
        m_error = std::move(other.m_error);

        // Invalidate other
        other.m_is_valid = false;
        other.m_extracted_dir.clear();
    }
    return *this;
}

bool PluginArchive::isValid() const {
    return m_is_valid;
}

const std::string& PluginArchive::errorMessage() const {
    return m_error;
}

const std::filesystem::path& PluginArchive::getExtractedPath() const {
    return m_extracted_dir;
}

bool PluginArchive::hasManifest() const {
    if (!m_is_valid) {
        return false;
    }

    const std::filesystem::path manifest_path = m_extracted_dir / "manifest.json";
    return std::filesystem::exists(manifest_path) && std::filesystem::is_regular_file(manifest_path);
}

const std::filesystem::path& PluginArchive::getArchivePath() const {
    return m_archive_path;
}

std::filesystem::path PluginArchive::getTempPluginDir() {
    // Tests unpack into their own temporary folder, never into the user's profile
    if (SettingsManager::isTestMode()) {
        return std::filesystem::temp_directory_path() / "Kalahari" / "plugins";
    }

#ifdef __linux__
    // XDG Base Directory specification
    if (const QByteArray xdgDataHome = qgetenv("XDG_DATA_HOME"); !xdgDataHome.isEmpty()) {
        return std::filesystem::path(xdgDataHome.toStdString()) / "Kalahari" / "plugins" / "temp";
    }

    // Used when set, even if empty
    if (const QByteArray home = qgetenv("HOME"); !home.isNull()) {
        return std::filesystem::path(home.toStdString()) / ".local" / "share" / "Kalahari" /
               "plugins" / "temp";
    }

    // Fallback
    return std::filesystem::temp_directory_path() / "Kalahari" / "plugins";

#elif __APPLE__
    // Used when set, even if empty
    if (const QByteArray home = qgetenv("HOME"); !home.isNull()) {
        return std::filesystem::path(home.toStdString()) / "Library" / "Application Support" /
               "Kalahari" / "plugins" / "temp";
    }

    // Fallback
    return std::filesystem::temp_directory_path() / "Kalahari" / "plugins";

#elif _WIN32
    // Use LOCALAPPDATA
    wchar_t* local_app_data = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data))) {
        std::filesystem::path result = local_app_data;
        CoTaskMemFree(local_app_data);
        return result / "Kalahari" / "plugins" / "temp";
    }

    // Fallback
    return std::filesystem::temp_directory_path() / "Kalahari" / "plugins";

#else
    // Generic fallback
    return std::filesystem::temp_directory_path() / "Kalahari" / "plugins";
#endif
}

bool PluginArchive::extractArchive(const std::filesystem::path& archive_path,
                                   const std::filesystem::path& target_dir) {
    const QString plugin = textOf(archive_path.filename());
    int zip_error = 0;
    const ZipArchive archive(openZipFile(archive_path, ZIP_RDONLY, &zip_error));
    if (!archive) {
        zip_error_t error;
        zip_error_init_with_code(&error, zip_error);
        Logger::getInstance().error("PluginArchive: Failed to open archive {}: {}",
                                   pathText(archive_path.filename()),
                                   zip_error_strerror(&error));
        zip_error_fini(&error);
        return failed(m_error, cannotOpen(plugin));
    }

    ArchiveEntries entries(archive.get(), plugin);
    if (!entries.readNames() || !entries.writeInto(target_dir)) {
        return failed(m_error, entries.problem());
    }
    Logger::getInstance().info("PluginArchive: Extracted {} entries from {} to {}",
                              entries.count(),
                              pathText(archive_path.filename()),
                              pathText(target_dir));
    return true;
}

} // namespace kalahari::core
