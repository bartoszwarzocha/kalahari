// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file logger.h
/// @brief Thread-safe logging singleton wrapper for spdlog
///
/// This file provides a global logger singleton that wraps spdlog functionality.
/// The logger is thread-safe and provides convenient methods for different log levels.
///
/// Example usage:
/// @code
/// Logger::getInstance().init("/path/to/logs/kalahari.log");
/// Logger::getInstance().info("Application started");
/// Logger::getInstance().warn("Low memory: {} MB", availableMemory);
/// Logger::getInstance().error("Failed to load file: {}", filename);
/// @endcode

#ifndef KALAHARI_CORE_LOGGER_H
#define KALAHARI_CORE_LOGGER_H

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <memory>
#include <string>
#include <utility>

namespace kalahari::core {

/// @brief Thread-safe logging singleton
///
/// Provides a global access point for logging throughout the application.
/// Uses spdlog internally for high-performance, thread-safe logging.
/// Supports both console and file output.
class Logger {
public:
    /// @brief Get the singleton instance
    /// @return Reference to the global Logger instance
    static Logger& getInstance();

    /// @brief Destructor: public, as the Python class of the logger (plugin_api.cpp) needs it
    ~Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

    /// @brief Initialize the logger with file output
    /// @param logFilePath Path to the log file
    ///
    /// This method should be called once during application startup.
    /// It creates both console and file sinks for output. When the file cannot
    /// be written (e.g. a read-only working directory), the log goes to
    /// kalahari.log in the system temp directory, and failing that to the
    /// console only; startup never fails because of the log file.
    void init(const std::string& logFilePath);

    /// @brief Initialize the logger without its file: the messages go to the console and wait
    /// for openFile()
    ///
    /// So a start of the program that hands its request to the program that runs, and ends,
    /// leaves the log file of that program as it is.
    void initWithoutFile();

    /// @brief Start the log file with the messages logged since initWithoutFile(); the later
    /// messages go to it too
    /// @param logFilePath Path to the log file; when it cannot be written, as in init()
    ///
    /// Does nothing when the file is open already.
    void openFile(const std::string& logFilePath);

    /// @brief Path of the log file actually in use
    /// @return Path passed to init(), its temp-directory fallback, or empty when logging to the console only
    [[nodiscard]] const std::string& getLogFilePath() const { return m_logFilePath; }

    /// @brief Open a log file sink, falling back to the system temp directory
    /// @param logFilePath Preferred log file path
    /// @param[out] openedPath Path of the opened file, empty when none could be opened
    /// @return File sink, or nullptr when neither path is writable
    static spdlog::sink_ptr openFileSink(const std::string& logFilePath, std::string& openedPath);

    /// @brief Check if logger has been initialized
    /// @return true if init() has been called, false otherwise
    [[nodiscard]] bool isInitialized() const;

    /// @brief Log a debug message (only in Debug builds)
    /// @tparam Args Variadic template arguments for format string
    /// @param fmt Format string (fmt library syntax)
    /// @param args Arguments to format
    template<typename... Args>
    void debug(fmt::format_string<Args...> fmt, Args&&... args) {
        if (m_logger) {
            m_logger->debug(fmt, std::forward<Args>(args)...);
        }
    }

    /// @brief Log an informational message
    /// @tparam Args Variadic template arguments for format string
    /// @param fmt Format string (fmt library syntax)
    /// @param args Arguments to format
    template<typename... Args>
    void info(fmt::format_string<Args...> fmt, Args&&... args) {
        if (m_logger) {
            m_logger->info(fmt, std::forward<Args>(args)...);
        }
    }

    /// @brief Log a warning message
    /// @tparam Args Variadic template arguments for format string
    /// @param fmt Format string (fmt library syntax)
    /// @param args Arguments to format
    template<typename... Args>
    void warn(fmt::format_string<Args...> fmt, Args&&... args) {
        if (m_logger) {
            m_logger->warn(fmt, std::forward<Args>(args)...);
        }
    }

    /// @brief Log an error message
    /// @tparam Args Variadic template arguments for format string
    /// @param fmt Format string (fmt library syntax)
    /// @param args Arguments to format
    template<typename... Args>
    void error(fmt::format_string<Args...> fmt, Args&&... args) {
        if (m_logger) {
            m_logger->error(fmt, std::forward<Args>(args)...);
        }
    }

    /// @brief Log a critical error message
    /// @tparam Args Variadic template arguments for format string
    /// @param fmt Format string (fmt library syntax)
    /// @param args Arguments to format
    template<typename... Args>
    void critical(fmt::format_string<Args...> fmt, Args&&... args) {
        if (m_logger) {
            m_logger->critical(fmt, std::forward<Args>(args)...);
        }
    }

    /// @brief Flush all pending log messages
    ///
    /// Forces all buffered log messages to be written immediately.
    /// Automatically called on program exit, but can be called manually
    /// for critical logging points.
    void flush();

    /// @brief Stop logging; later calls to the log methods do nothing
    ///
    /// Called automatically at process exit, before the spdlog statics
    /// created by init() are destroyed.
    void shutdown();

    /// @brief Get the underlying spdlog logger
    ///
    /// Provides direct access to spdlog logger for advanced use cases.
    /// Used by GUI to register custom sinks.
    ///
    /// @return Shared pointer to spdlog logger (may be nullptr if not initialized)
    std::shared_ptr<spdlog::logger> getLogger() { return m_logger; }

    /// @brief Add a custom sink to the logger (OpenSpec #00024)
    ///
    /// Adds a sink to receive log messages. Used for LogPanel integration.
    /// The sink will receive all log messages at the current level.
    ///
    /// @param sink Shared pointer to spdlog sink
    template<typename Sink>
    void addSink(std::shared_ptr<Sink> sink) {
        if (m_logger && sink) {
            m_logger->sinks().push_back(std::move(sink));
        }
    }

    /// @brief Set the logging level at runtime (OpenSpec #00024)
    ///
    /// Allows changing log level dynamically, e.g., when diagnostic mode is enabled.
    /// This affects ALL sinks - messages below this level won't reach any sink.
    ///
    /// @param level spdlog level (trace, debug, info, warn, error, critical)
    void setLevel(spdlog::level::level_enum level);

    /// @brief Get the current logging level
    /// @return Current spdlog level
    [[nodiscard]] spdlog::level::level_enum getLevel() const;

private:
    /// @brief Private constructor (singleton pattern)
    Logger() = default;

    /// @brief The underlying spdlog logger instance
    std::shared_ptr<spdlog::logger> m_logger;

    /// @brief The messages that wait for the log file (none once it is open)
    std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> m_waitingSink;

    /// @brief Log file in use (empty when logging to the console only)
    std::string m_logFilePath;
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_LOGGER_H
