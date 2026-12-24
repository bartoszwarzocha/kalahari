// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file settings_manager.cpp
/// @brief Implementation of SettingsManager

#include <kalahari/core/settings_manager.h>

#include <kalahari/core/logger.h>
#include <kalahari/core/unicode_paths.h>

#include <QByteArray>
#include <QCoreApplication>
#include <QSaveFile>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <cstdlib>  // free() of _wdupenv_s()

#include <windows.h>
// After windows.h: the Windows headers below need its types
#include <shlobj.h>  // SHGetFolderPath
#endif

namespace kalahari::core {

namespace {
/// Version of the settings format written by createDefaults() (old files are not converted)
constexpr const char* CURRENT_SETTINGS_VERSION = "1.4";

/// Changes made within this time after the first one are saved together
constexpr int SAVE_DELAY_MS = 500;

/// The colors of the log that the settings of a theme change: themes.<theme>.log.<color>
constexpr std::array<std::string_view, 7> LOG_COLORS{
    "trace", "debug", "info", "warning", "error", "critical", "background"};

/// The colors of the interface besides the palette (tool tips, placeholder and bright texts)
/// that the settings of a theme change: themes.<theme>.ui.<color>
constexpr std::array<std::string_view, 4> UI_COLORS{
    "toolTipBase", "toolTipText", "placeholderText", "brightText"};

/// The colors of the palette that the settings of a theme change: themes.<theme>.palette.<color>
constexpr std::array<std::string_view, 16> PALETTE_COLORS{
    "window", "windowText", "base", "alternateBase", "text",
    "button", "buttonText", "highlight", "highlightedText",
    "light", "midlight", "mid", "dark", "shadow",
    "link", "linkVisited"};

/// The key of color @p color of group @p group ("log", "ui", "palette") of theme @p theme
std::string themeColorKey(const std::string& theme, std::string_view group,
                          std::string_view color) {
    std::string key = "themes.";
    key.append(theme).append(1, '.').append(group).append(1, '.').append(color);
    return key;
}

/// Whether the settings change any of @p colors of group @p group of theme @p theme
bool changesAnyColor(const SettingsManager& settings, const std::string& theme,
                     std::string_view group, std::span<const std::string_view> colors) {
    return std::ranges::any_of(colors, [&](std::string_view color) {
        return settings.hasKey(themeColorKey(theme, group, color));
    });
}

/// The colors of the icons a theme has of its own: icons.themes.<theme>.<color>
constexpr std::string_view ICON_PRIMARY = "colorPrimary";
constexpr std::string_view ICON_SECONDARY = "colorSecondary";
constexpr std::array<std::string_view, 2> ICON_COLORS{ICON_PRIMARY, ICON_SECONDARY};

/// The key of icon color @p color of theme @p theme
std::string iconColorKey(const std::string& theme, std::string_view color) {
    std::string key = "icons.themes.";
    key.append(theme).append(1, '.').append(color);
    return key;
}

/// Remove the changes of @p colors of group @p group of theme @p theme from the settings
void removeColorChanges(SettingsManager& settings, const std::string& theme,
                        std::string_view group, std::span<const std::string_view> colors) {
    for (const std::string_view color : colors) {
        const std::string key = themeColorKey(theme, group, color);
        if (settings.hasKey(key)) {
            settings.removeKey(key);
        }
    }
}
} // namespace

// =============================================================================
// Singleton instance
// =============================================================================

SettingsManager& SettingsManager::getInstance() {
    static SettingsManager instance;
    return instance;
}

// =============================================================================
// Constructor / Destructor
// =============================================================================

SettingsManager::SettingsManager() {
    m_filePath = getSettingsDirectoryPath() / "settings.json";
    createDefaults();

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(SAVE_DELAY_MS);
    QObject::connect(&m_saveTimer, &QTimer::timeout, [this] {
        if (m_savePending) {
            save();
        }
    });
    Logger::getInstance().info("SettingsManager initialized (file: {})", pathText(m_filePath));
}

SettingsManager::~SettingsManager() {
    // Auto-save on destruction
    save();
    Logger::getInstance().info("SettingsManager destroyed (settings auto-saved)");
}

// =============================================================================
// Load / Save
// =============================================================================

bool SettingsManager::load() {
    const std::lock_guard<std::mutex> lock(m_mutex);

    if (!std::filesystem::exists(m_filePath)) {
        Logger::getInstance().info("Settings file not found, using defaults: {}", pathText(m_filePath));
        createDefaults();  // Reset to defaults when file doesn't exist
        return true;  // Not an error, just first run
    }

    try {
        {
            // Closed right after reading: on Windows a file still open for reading
            // cannot be replaced by a later save
            std::ifstream file(m_filePath);
            if (!file.is_open()) {
                Logger::getInstance().error("Failed to open settings file: {}", pathText(m_filePath));
                return false;
            }
            m_settings = nlohmann::json::parse(file);
        }
        Logger::getInstance().info("Settings loaded successfully from: {}", pathText(m_filePath));

        return true;

    } catch (const nlohmann::json::exception& e) {
        Logger::getInstance().warn("Settings file corrupted ({}), using defaults: {}",
                     e.what(), pathText(m_filePath));

        // Backup corrupted file
        try {
            std::filesystem::path backupPath = m_filePath;
            backupPath += ".bak";
            std::filesystem::copy_file(m_filePath, backupPath,
                                      std::filesystem::copy_options::overwrite_existing);
            Logger::getInstance().info("Corrupted settings backed up to: {}", pathText(backupPath));
        } catch (...) {
            Logger::getInstance().warn("SettingsManager: Failed to backup corrupted settings file");
        }

        createDefaults();
        return false;
    }
}

bool SettingsManager::save() {
    const std::lock_guard<std::mutex> lock(m_mutex);

    try {
        // Create directory if it doesn't exist
        const std::filesystem::path dir = m_filePath.parent_path();
        if (!std::filesystem::exists(dir)) {
            std::filesystem::create_directories(dir);
            Logger::getInstance().info("Created settings directory: {}", pathText(dir));
        }

        // QSaveFile writes a temporary file and renames it over settings.json,
        // so an interrupted save never leaves a truncated settings file behind
        m_savePending = false;
        QSaveFile file(QString::fromStdU16String(m_filePath.u16string()));
        if (!file.open(QIODevice::WriteOnly)) {
            Logger::getInstance().error("Failed to open settings file for writing: {}",
                                        file.errorString().toStdString());
            return false;
        }
        const std::string content = m_settings.dump(4);  // Pretty-print with indent
        if (file.write(content.data(), static_cast<qint64>(content.size()))
                != static_cast<qint64>(content.size())
            || !file.commit()) {
            Logger::getInstance().error("Failed to write settings file: {}",
                                        file.errorString().toStdString());
            return false;
        }
        Logger::getInstance().info("Settings saved successfully to: {}", pathText(m_filePath));
        return true;

    } catch (const std::exception& e) {
        Logger::getInstance().error("Failed to save settings: {}", e.what());
        return false;
    }
}

void SettingsManager::resetToDefaults() {
    const std::lock_guard<std::mutex> lock(m_mutex);

    // Delete settings file if exists
    if (std::filesystem::exists(m_filePath)) {
        try {
            std::filesystem::remove(m_filePath);
            Logger::getInstance().info("Deleted settings file: {}", pathText(m_filePath));
        } catch (const std::exception& e) {
            Logger::getInstance().warn("Failed to delete settings file: {}", e.what());
        }
    }

    // Reset to defaults in memory; a scheduled save would bring the file back
    m_savePending = false;
    createDefaults();
    Logger::getInstance().info("Settings reset to defaults");
}

// =============================================================================
// Convenience methods
// =============================================================================

QSize SettingsManager::getWindowSize() const {
    const int width = get<int>("window.width");
    const int height = get<int>("window.height");
    return {width, height};
}

void SettingsManager::setWindowSize(const QSize& size) {
    set("window.width", size.width());
    set("window.height", size.height());
}

QPoint SettingsManager::getWindowPosition() const {
    const int x = get<int>("window.x");
    const int y = get<int>("window.y");
    return {x, y};
}

void SettingsManager::setWindowPosition(const QPoint& pos) {
    set("window.x", pos.x());
    set("window.y", pos.y());
}

bool SettingsManager::isWindowMaximized() const {
    return get<bool>("window.maximized");
}

void SettingsManager::setWindowMaximized(bool maximized) {
    set("window.maximized", maximized);
}

QByteArray SettingsManager::getBinary(const std::string& key) const {
    return QByteArray::fromBase64(QByteArray::fromStdString(get<std::string>(key, std::string())));
}

void SettingsManager::setBinary(const std::string& key, const QByteArray& value) {
    set(key, value.toBase64().toStdString());
}

std::string SettingsManager::getLanguage() const {
    return get<std::string>("ui.language");
}

void SettingsManager::setLanguage(const std::string& lang) {
    set("ui.language", lang);
}

std::string SettingsManager::getTheme() const {
    return get<std::string>("appearance.theme");
}

void SettingsManager::setTheme(const std::string& theme) {
    set("appearance.theme", theme);
}

// =============================================================================
// Per-theme icon colors (Task #00025)
// =============================================================================

std::string SettingsManager::getIconColorPrimaryForTheme(const std::string& themeName,
                                                          const std::string& defaultColor) const {
    return get<std::string>(iconColorKey(themeName, ICON_PRIMARY), defaultColor);
}

void SettingsManager::setIconColorPrimaryForTheme(const std::string& themeName,
                                                   const std::string& color) {
    set(iconColorKey(themeName, ICON_PRIMARY), color);
}

std::string SettingsManager::getIconColorSecondaryForTheme(const std::string& themeName,
                                                            const std::string& defaultColor) const {
    return get<std::string>(iconColorKey(themeName, ICON_SECONDARY), defaultColor);
}

void SettingsManager::setIconColorSecondaryForTheme(const std::string& themeName,
                                                     const std::string& color) {
    set(iconColorKey(themeName, ICON_SECONDARY), color);
}

bool SettingsManager::hasCustomIconColorsForTheme(const std::string& themeName) const {
    return std::ranges::any_of(ICON_COLORS, [this, &themeName](std::string_view color) {
        return hasKey(iconColorKey(themeName, color));
    });
}

void SettingsManager::clearCustomIconColorsForTheme(const std::string& themeName) {
    for (const std::string_view color : ICON_COLORS) {
        const std::string key = iconColorKey(themeName, color);
        if (hasKey(key)) {
            removeKey(key);
        }
    }

    Logger::getInstance().info("Cleared custom icon colors for theme: {}", themeName);
}

// =============================================================================
// Per-theme log colors (Task #00027)
// =============================================================================

std::string SettingsManager::getLogColorForTheme(const std::string& themeName,
                                                  const std::string& colorKey,
                                                  const std::string& defaultColor) const {
    return get<std::string>(themeColorKey(themeName, "log", colorKey), defaultColor);
}

void SettingsManager::setLogColorForTheme(const std::string& themeName,
                                           const std::string& colorKey,
                                           const std::string& color) {
    set(themeColorKey(themeName, "log", colorKey), color);
}

bool SettingsManager::hasCustomLogColorsForTheme(const std::string& themeName) const {
    return changesAnyColor(*this, themeName, "log", LOG_COLORS);
}

void SettingsManager::clearCustomLogColorsForTheme(const std::string& themeName) {
    removeColorChanges(*this, themeName, "log", LOG_COLORS);

    Logger::getInstance().info("Cleared custom log colors for theme: {}", themeName);
}

// =============================================================================
// Per-theme UI colors (Task #00028)
// =============================================================================

std::string SettingsManager::getUiColorForTheme(const std::string& themeName,
                                                 const std::string& colorKey,
                                                 const std::string& defaultColor) const {
    return get<std::string>(themeColorKey(themeName, "ui", colorKey), defaultColor);
}

void SettingsManager::setUiColorForTheme(const std::string& themeName,
                                          const std::string& colorKey,
                                          const std::string& color) {
    set(themeColorKey(themeName, "ui", colorKey), color);
}

bool SettingsManager::hasCustomUiColorsForTheme(const std::string& themeName) const {
    return changesAnyColor(*this, themeName, "ui", UI_COLORS);
}

void SettingsManager::clearCustomUiColorsForTheme(const std::string& themeName) {
    removeColorChanges(*this, themeName, "ui", UI_COLORS);

    Logger::getInstance().info("Cleared custom UI colors for theme: {}", themeName);
}

// =============================================================================
// Per-theme palette colors (Task #00028 - Full QPalette support)
// =============================================================================

std::string SettingsManager::getPaletteColorForTheme(const std::string& themeName,
                                                      const std::string& colorKey,
                                                      const std::string& defaultColor) const {
    return get<std::string>(themeColorKey(themeName, "palette", colorKey), defaultColor);
}

void SettingsManager::setPaletteColorForTheme(const std::string& themeName,
                                               const std::string& colorKey,
                                               const std::string& color) {
    set(themeColorKey(themeName, "palette", colorKey), color);
}

bool SettingsManager::hasCustomPaletteColorsForTheme(const std::string& themeName) const {
    return changesAnyColor(*this, themeName, "palette", PALETTE_COLORS);
}

void SettingsManager::clearCustomPaletteColorsForTheme(const std::string& themeName) {
    removeColorChanges(*this, themeName, "palette", PALETTE_COLORS);

    Logger::getInstance().info("Cleared custom palette colors for theme: {}", themeName);
}

std::filesystem::path SettingsManager::getSettingsFilePath() const {
    return m_filePath;
}

std::filesystem::path SettingsManager::setSettingsFilePathForTests(
    const std::filesystem::path& path) {
    const std::lock_guard<std::mutex> lock(m_mutex);
    std::filesystem::path previous = m_filePath;
    m_filePath = path;
    return previous;
}

// =============================================================================
// Private helpers
// =============================================================================

bool SettingsManager::isTestMode() {
    return qEnvironmentVariableIsSet("KALAHARI_TEST_MODE");
}

std::filesystem::path SettingsManager::getSettingsDirectoryPath() {
    // TEST MODE: Use temp directory instead of user directory
    // This prevents tests from polluting real user settings
    if (isTestMode()) {
        return std::filesystem::temp_directory_path() / "kalahari_test";
    }

#ifdef _WIN32
    // Windows: %APPDATA%\Kalahari
    // Example: C:\Users\Username\AppData\Roaming\Kalahari

    // Use _wdupenv_s (thread-safe, MSVC-recommended); the narrow _dupenv_s would give the
    // folder in the code page of the system, without the characters it has no place for
    wchar_t* appdata = nullptr;
    size_t len = 0;
    if (_wdupenv_s(&appdata, &len, L"APPDATA") == 0 && appdata != nullptr) {
        std::filesystem::path result = std::filesystem::path(appdata) / "Kalahari";
        free(appdata);  // _wdupenv_s allocates memory, must free
        return result;
    }

    // Fallback: use SHGetFolderPath
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, path))) {
        return std::filesystem::path(path) / "Kalahari";
    }

    // Last resort fallback
    return std::filesystem::path(".") / "kalahari_settings";

#elif defined(__APPLE__)
    // macOS: ~/Library/Application Support/Kalahari

    // Used when set, even if empty
    if (const QByteArray home = qgetenv("HOME"); !home.isNull()) {
        return std::filesystem::path(home.toStdString()) / "Library" / "Application Support" /
               "Kalahari";
    }

    // Fallback
    return std::filesystem::path(".") / "kalahari_settings";

#else
    // Linux: ~/.config/kalahari
    // Follows XDG Base Directory Specification

    // Each used when set, even if empty
    if (const QByteArray xdgConfig = qgetenv("XDG_CONFIG_HOME"); !xdgConfig.isNull()) {
        return std::filesystem::path(xdgConfig.toStdString()) / "kalahari";
    }
    if (const QByteArray home = qgetenv("HOME"); !home.isNull()) {
        return std::filesystem::path(home.toStdString()) / ".config" / "kalahari";
    }

    // Fallback
    return std::filesystem::path(".") / "kalahari_settings";
#endif
}

void SettingsManager::createDefaults() {
    // Default values live in settings_schema; the file stores only what differs
    // or was set explicitly
    m_settings = nlohmann::json{
        {"version", CURRENT_SETTINGS_VERSION},
        {"recent_files", nlohmann::json::array()}
    };

    Logger::getInstance().info("Default settings created");
}

std::string SettingsManager::keyToJsonPointer(const std::string& key) {
    // Convert "window.width" to "/window/width"
    std::string pointer = "/" + key;
    for (char& c : pointer) {
        if (c == '.') {
            c = '/';
        }
    }
    return pointer;
}

// =============================================================================
// Migration Support (Task #00020 - Settings Migration)
// =============================================================================

bool SettingsManager::hasKey(const std::string& key) const {
    const std::lock_guard<std::mutex> lock(m_mutex);

    try {
        const std::string pointer = keyToJsonPointer(key);
        m_settings.at(nlohmann::json::json_pointer(pointer));
        return true;
    } catch (const nlohmann::json::exception&) {
        return false;
    }
}

void SettingsManager::removeKey(const std::string& key) {
    bool removed = false;
    {
        const std::lock_guard<std::mutex> lock(m_mutex);

        // Find the parent object and erase the child ("ui.theme" -> erase "theme" in "ui")
        const std::string pointer = keyToJsonPointer(key);
        const size_t lastSlash = pointer.rfind('/');
        const std::string childKey = pointer.substr(lastSlash + 1);
        const nlohmann::json::json_pointer parentPtr(pointer.substr(0, lastSlash));

        if (m_settings.contains(parentPtr)) {
            nlohmann::json& parent = m_settings.at(parentPtr);
            if (parent.is_object() && parent.erase(childKey) > 0) {
                removed = true;
                Logger::getInstance().debug("Removed setting key: {}", key);
            }
        }
    }

    if (removed) {
        notifyChanged(key);
    }
}

// =============================================================================
// Change notification
// =============================================================================

int SettingsManager::subscribe(ChangeListener listener) {
    const std::lock_guard<std::mutex> lock(m_listenersMutex);
    int id = m_nextListenerId++;
    m_listeners.emplace(id, std::move(listener));
    return id;
}

void SettingsManager::unsubscribe(int id) {
    const std::lock_guard<std::mutex> lock(m_listenersMutex);
    m_listeners.erase(id);
}

void SettingsManager::notifyChanged(const std::string& key) {
    std::string normalized = key;
    std::ranges::replace(normalized, '/', '.');

    // Copy, so a listener may subscribe or unsubscribe while being called
    std::vector<ChangeListener> listeners;
    {
        const std::lock_guard<std::mutex> lock(m_listenersMutex);
        listeners.reserve(m_listeners.size());
        for (const auto& entry : m_listeners) {
            listeners.push_back(entry.second);
        }
    }
    for (const auto& listener : listeners) {
        listener(normalized);
    }

    requestSave();
}

void SettingsManager::requestSave() {
    if (QCoreApplication::instance() == nullptr || m_savePending.exchange(true)) {
        return;  // No event loop to run the save, or one is already scheduled
    }
    // Queued: set() may be called from any thread, the timer lives on the application thread
    QMetaObject::invokeMethod(&m_saveTimer, "start", Qt::QueuedConnection);
}

void SettingsManager::warnMissingDefault(const std::string& key) {
    Logger::getInstance().warn("SettingsManager: '{}' has no default in settings_schema", key);
}

} // namespace kalahari::core
