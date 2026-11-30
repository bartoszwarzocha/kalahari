// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cmd_line_parser.h
/// @brief Command line argument parser for Kalahari
///
/// Provides a simplified wrapper over QCommandLineParser for parsing
/// command line arguments. Inspired by bwx_sdk's bwxCmdLineParser architecture.
///
/// Key features:
/// - Easy-to-use API for adding switches (flags)
/// - Automatic help generation
/// - Cross-platform (Windows, Linux, macOS)
/// - Extensible for future options (string, number, etc.)

#ifndef KALAHARI_CORE_CMD_LINE_PARSER_H
#define KALAHARI_CORE_CMD_LINE_PARSER_H

#include <QCommandLineParser>
#include <QString>
#include <QStringList>

#include <string>
#include <vector>

namespace kalahari::core {

/// @brief Command line parser for Kalahari application
///
/// Wrapper over QCommandLineParser providing simplified API for parsing
/// command line arguments. Currently supports switches (boolean flags).
///
/// Usage:
/// @code
/// CmdLineParser parser(argc, argv);
/// parser.addSwitch("d", "diag", "Enable diagnostic mode");
/// parser.addSwitch("v", "version", "Show version information");
///
/// if (!parser.parse()) {
///     return false;  // Help shown or error occurred
/// }
///
/// if (parser.hasSwitch("diag")) {
///     // Enable diagnostic mode
/// }
/// @endcode
class CmdLineParser {
public:
    /// @brief Constructor for ANSI command line arguments
    /// @param argc Number of arguments
    /// @param argv Array of argument strings (char**)
    CmdLineParser(int argc, char** argv);

#ifdef _WIN32
    /// @brief Constructor for wide-character command line arguments (Windows)
    /// @param argc Number of arguments
    /// @param argv Array of argument strings (wchar_t**)
    CmdLineParser(int argc, wchar_t** argv);
#endif

    /// @brief Set application name and description for help text
    /// @param appName Application name
    /// @param appDescription Application description
    void setApplicationDescription(const QString& appName, const QString& appDescription);

    /// @brief Destructor
    ~CmdLineParser() = default;

    // Prevent copying and moving
    CmdLineParser(const CmdLineParser&) = delete;
    CmdLineParser& operator=(const CmdLineParser&) = delete;
    CmdLineParser(CmdLineParser&&) = delete;
    CmdLineParser& operator=(CmdLineParser&&) = delete;

    /// @brief Add a command line switch (boolean flag)
    ///
    /// Adds a switch that can be specified on command line with either
    /// short name (-d) or long name (--diag).
    ///
    /// @param shortName Short name (single character, e.g., "d")
    /// @param longName Long name (full word, e.g., "diag")
    /// @param description Description shown in help text
    void addSwitch(const QString& shortName,
                   const QString& longName,
                   const QString& description);

    /// @brief Add a command line option with value
    ///
    /// Adds an option that requires a value, specified on command line as:
    /// --option value or --option=value
    ///
    /// @param shortName Short name (single character, e.g., "i")
    /// @param longName Long name (full word, e.g., "icon")
    /// @param description Description shown in help text
    /// @param valueName Name of value shown in help (e.g., "name")
    void addOption(const QString& shortName,
                   const QString& longName,
                   const QString& description,
                   const QString& valueName);

    /// @brief Parse command line arguments
    ///
    /// Parses the command line arguments according to the options
    /// added with addSwitch(). If --help is specified, returns false and
    /// helpRequested() is true: the caller shows helpText(). After an error
    /// errorText() says what is wrong.
    ///
    /// @return true if parsing succeeded, false if error or help requested
    bool parse();

    /// @brief --help was given: parse() returned false so that the caller shows the help
    [[nodiscard]] bool helpRequested() const { return m_helpRequested; }

    /// @brief The help of all switches and options, as --help shows it
    [[nodiscard]] QString helpText() const;

    /// @brief What is wrong with the command line after parse() failed
    [[nodiscard]] QString errorText() const;

    /// @brief Check if a switch was specified
    ///
    /// Checks if the given switch (flag) was present on the command line.
    /// Works with either short or long name.
    ///
    /// @param name Switch name (short or long)
    /// @return true if switch was present, false otherwise
    [[nodiscard]] bool hasSwitch(const QString& name) const;

    /// @brief Check if diagnostic mode was enabled via --diag flag
    ///
    /// Convenience method that checks if the --diag switch was specified
    /// on the command line. Equivalent to hasSwitch("diag").
    ///
    /// @return true if --diag flag present, false otherwise
    [[nodiscard]] bool isDiagnosticMode() const;

    /// @brief Check if an option was specified
    ///
    /// Checks if the given option (with value) was present on the command line.
    /// Works with either short or long name.
    ///
    /// @param name Option name (short or long)
    /// @return true if option was present, false otherwise
    [[nodiscard]] bool hasOption(const QString& name) const;

    /// @brief Get value of an option
    ///
    /// Returns the value specified for the given option on command line.
    /// Returns empty string if option was not specified.
    ///
    /// @param name Option name (short or long)
    /// @return Option value or empty string
    [[nodiscard]] QString getOptionValue(const QString& name) const;

    /// @brief Add an argument without a name, e.g. the book to open
    ///
    /// @param name Its name in the help ("book")
    /// @param description Description shown in the help
    /// @param syntax How the help writes it ("[book.klh]"); empty: its name
    void addPositionalArgument(const QString& name, const QString& description,
                               const QString& syntax = QString());

    /// @brief The arguments without a name, in their order; empty before parse()
    [[nodiscard]] QStringList positionalArguments() const;

private:
    /// @brief Initialize parser with default settings
    void init();

    /// @brief Convert argc/argv to QStringList
    /// @param argc Number of arguments
    /// @param argv Array of argument strings
    /// @return QStringList with arguments
    static QStringList argsToStringList(int argc, char** argv);

#ifdef _WIN32
    /// @brief Convert argc/argv to QStringList (wide char version)
    static QStringList argsToStringList(int argc, wchar_t** argv);
#endif

    /// @brief Underlying QCommandLineParser
    QCommandLineParser m_parser;

    /// @brief Arguments as QStringList
    QStringList m_args;

    /// @brief Number of command line arguments
    int m_argc;

    /// @brief Tracks if parse() has been called
    bool m_parsed = false;

    /// @brief --help was given
    bool m_helpRequested = false;

    /// @brief List of added switch names (for validation)
    std::vector<QString> m_switches;

    /// @brief List of added option names (for validation)
    std::vector<QString> m_options;
};

} // namespace kalahari::core

#endif  // KALAHARI_CORE_CMD_LINE_PARSER_H
