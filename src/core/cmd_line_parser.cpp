// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file cmd_line_parser.cpp
/// @brief Implementation of CmdLineParser

#include <kalahari/core/cmd_line_parser.h>

#include <kalahari/core/logger.h>
#include <kalahari/version.h>

#include <QCommandLineOption>
#include <QCoreApplication>

#include <algorithm>
#include <cstddef>
#include <span>

namespace kalahari::core {

// =============================================================================
// Constructors
// =============================================================================

CmdLineParser::CmdLineParser(int argc, char** argv)
    : m_args(argsToStringList(argc, argv)), m_argc(argc) {
    init();
}

#ifdef _WIN32
CmdLineParser::CmdLineParser(int argc, wchar_t** argv)
    : m_args(argsToStringList(argc, argv)), m_argc(argc) {
    init();
}
#endif

// =============================================================================
// Public API
// =============================================================================

void CmdLineParser::setApplicationDescription(const QString& appName, const QString& appDescription) {
    QCoreApplication::setApplicationName(appName);
    QCoreApplication::setApplicationVersion(QString::fromLatin1(VERSION_STRING));
    m_parser.setApplicationDescription(appDescription);
    Logger::getInstance().debug("Set application description: {}", appName.toStdString());
}

void CmdLineParser::addSwitch(const QString& shortName,
                               const QString& longName,
                               const QString& description) {
    // Create QCommandLineOption for boolean switch
    // Handle empty shortName (long-name-only switches)
    QStringList names;
    if (!shortName.isEmpty()) {
        names << shortName;
    }
    names << longName;

    const QCommandLineOption option(names, description);
    m_parser.addOption(option);

    // Track switch names for validation (only non-empty ones)
    if (!shortName.isEmpty()) {
        m_switches.push_back(shortName);
    }
    m_switches.push_back(longName);

    Logger::getInstance().debug("Added command line switch: {} / --{}",
                                shortName.isEmpty() ? "" : ("-" + shortName).toStdString(),
                                longName.toStdString());
}

void CmdLineParser::addOption(const QString& shortName,
                               const QString& longName,
                               const QString& description,
                               const QString& valueName) {
    // Create QCommandLineOption with value
    // Handle empty shortName (long-name-only options)
    QStringList names;
    if (!shortName.isEmpty()) {
        names << shortName;
    }
    names << longName;

    const QCommandLineOption option(names, description, valueName);
    m_parser.addOption(option);

    // Track option names for validation (only non-empty ones)
    if (!shortName.isEmpty()) {
        m_options.push_back(shortName);
    }
    m_options.push_back(longName);

    Logger::getInstance().debug("Added command line option: {} / --{} <{}>",
                                shortName.isEmpty() ? "" : ("-" + shortName).toStdString(),
                                longName.toStdString(),
                                valueName.toStdString());
}

bool CmdLineParser::parse() {
    // Check if user only provided executable name (no arguments)
    if (m_argc == 1) {
        // No arguments - this is normal, just proceed without any switches
        Logger::getInstance().debug("No command line arguments provided");
        m_parsed = true;
        return true;
    }

    // Parse command line
    if (!m_parser.parse(m_args)) {
        // Error occurred during parsing
        Logger::getInstance().error("Command line parsing error: {}",
                                    m_parser.errorText().toStdString());
        return false;
    }

    // Help: the caller shows helpText() in the program's own window (QCommandLineParser's
    // showHelp() would use a system message box on Windows and exit at once)
    if (m_parser.isSet("help")) {
        Logger::getInstance().info("Help requested via command line");
        m_helpRequested = true;
        return false;
    }

    // Parsing succeeded
    m_parsed = true;
    Logger::getInstance().info("Command line parsed successfully");
    return true;
}

void CmdLineParser::addPositionalArgument(const QString& name, const QString& description,
                                          const QString& syntax) {
    m_parser.addPositionalArgument(name, description, syntax);
}

QStringList CmdLineParser::positionalArguments() const {
    // Without arguments parse() does not ask the parser
    return m_parsed && m_argc > 1 ? m_parser.positionalArguments() : QStringList();
}

QString CmdLineParser::helpText() const {
    return m_parser.helpText();
}

QString CmdLineParser::errorText() const {
    return m_parser.errorText();
}

bool CmdLineParser::hasSwitch(const QString& name) const {
    if (!m_parsed) {
        Logger::getInstance().warn("hasSwitch() called before parse()");
        return false;
    }

    // Check if switch name is valid (was added via addSwitch)
    auto it = std::ranges::find(m_switches, name);
    if (it == m_switches.end()) {
        Logger::getInstance().warn("Unknown switch: {}", name.toStdString());
        return false;
    }

    // Check if switch was present on command line
    return m_parser.isSet(name);
}

bool CmdLineParser::isDiagnosticMode() const {
    return hasSwitch("diag");
}

bool CmdLineParser::hasOption(const QString& name) const {
    if (!m_parsed) {
        Logger::getInstance().warn("hasOption() called before parse()");
        return false;
    }

    // Check if option name is valid (was added via addOption)
    auto it = std::ranges::find(m_options, name);
    if (it == m_options.end()) {
        Logger::getInstance().warn("Unknown option: {}", name.toStdString());
        return false;
    }

    // Check if option was present on command line
    return m_parser.isSet(name);
}

QString CmdLineParser::getOptionValue(const QString& name) const {
    if (!m_parsed) {
        Logger::getInstance().warn("getOptionValue() called before parse()");
        return {};
    }

    // Check if option name is valid
    auto it = std::ranges::find(m_options, name);
    if (it == m_options.end()) {
        Logger::getInstance().warn("Unknown option: {}", name.toStdString());
        return {};
    }

    // Return option value (empty string if not set)
    return m_parser.value(name);
}

// =============================================================================
// Private helpers
// =============================================================================

void CmdLineParser::init() {
    // Add help option manually (only -h and --help, not --help-all);
    // lupdate finds its text in gui/utils/core_texts.cpp
    const QCommandLineOption helpOption(QStringList() << "h" << "help",
        QCoreApplication::translate("kalahari::core::CmdLineParser",
                                    "Displays help on commandline options."));
    m_parser.addOption(helpOption);

    // Track help switch
    m_switches.emplace_back("h");
    m_switches.emplace_back("help");

    Logger::getInstance().debug("Command line parser initialized");
}

QStringList CmdLineParser::argsToStringList(int argc, char** argv) {
    QStringList args;
    for (const char* arg : std::span(argv, static_cast<size_t>(argc))) {
        args << QString::fromUtf8(arg);
    }
    return args;
}

#ifdef _WIN32
QStringList CmdLineParser::argsToStringList(int argc, wchar_t** argv) {
    QStringList args;
    for (const wchar_t* arg : std::span(argv, static_cast<size_t>(argc))) {
        args << QString::fromWCharArray(arg);
    }
    return args;
}
#endif

} // namespace kalahari::core
