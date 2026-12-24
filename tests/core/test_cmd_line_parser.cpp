// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_cmd_line_parser.cpp
/// @brief Unit tests for CmdLineParser

#include <kalahari/core/cmd_line_parser.h>
#include <kalahari/version.h>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace kalahari::core {

namespace {

/// @brief The arguments of a run of the program, as main() gets them
class Arguments {
public:
    /// @brief The arguments @p texts, the first the program's name
    Arguments(std::initializer_list<std::string_view> texts) : m_texts(texts.begin(), texts.end()) {
        for (std::string& text : m_texts) {
            m_values.push_back(text.data());
        }
        m_values.push_back(nullptr);  // argv[argc], as in main()
    }
    ~Arguments() = default;
    // The values point into the texts of this object
    Arguments(const Arguments&) = delete;
    Arguments& operator=(const Arguments&) = delete;
    Arguments(Arguments&&) = delete;
    Arguments& operator=(Arguments&&) = delete;

    /// @brief How many there are: argc
    [[nodiscard]] int count() const { return static_cast<int>(m_texts.size()); }
    /// @brief The texts, a null after the last: argv
    [[nodiscard]] char** values() { return m_values.data(); }

private:
    std::vector<std::string> m_texts;
    std::vector<char*> m_values;
};

}  // namespace

TEST_CASE("CmdLineParser basic functionality", "[cmdline]") {
    SECTION("Parse with no arguments") {
        Arguments arguments{"kalahari"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("diag") == false);
        REQUIRE(parser.hasSwitch("d") == false);
    }

    SECTION("Parse with short switch") {
        Arguments arguments{"kalahari", "-d"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("d") == true);
        REQUIRE(parser.hasSwitch("diag") == true);  // Both names should work
    }

    SECTION("Parse with long switch") {
        Arguments arguments{"kalahari", "--diag"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("diag") == true);
        REQUIRE(parser.hasSwitch("d") == true);  // Both names should work
    }

    SECTION("Parse with multiple switches") {
        Arguments arguments{"kalahari", "-d", "--verbose"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");
        parser.addSwitch("v", "verbose", "Enable verbose logging");

        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("d") == true);
        REQUIRE(parser.hasSwitch("verbose") == true);
    }

    SECTION("Check unknown switch") {
        Arguments arguments{"kalahari"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == true);

        // hasSwitch() should return false for unknown switches
        REQUIRE(parser.hasSwitch("unknown") == false);
    }

    SECTION("hasSwitch before parse") {
        Arguments arguments{"kalahari", "-d"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        // hasSwitch() should return false if parse() not called yet
        REQUIRE(parser.hasSwitch("d") == false);

        // After parse, should work correctly
        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("d") == true);
    }
}

TEST_CASE("CmdLineParser edge cases", "[cmdline]") {
    SECTION("Add switch after parse (still works)") {
        Arguments arguments{"kalahari", "-d"};

        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == true);

        // Add another switch after parsing (shouldn't affect already parsed args)
        parser.addSwitch("v", "verbose", "Verbose mode");

        // Original switch should still work
        REQUIRE(parser.hasSwitch("d") == true);
        // New switch won't be found (wasn't on command line)
        REQUIRE(parser.hasSwitch("v") == false);
    }

    SECTION("--help leaves the help to the caller instead of exiting") {
        Arguments arguments{"kalahari", "--help"};
        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == false);
        REQUIRE(parser.helpRequested());
        REQUIRE(parser.helpText().contains(QStringLiteral("--diag")));
        REQUIRE(parser.helpText().contains(QStringLiteral("Enable diagnostic mode")));
    }

    SECTION("An unknown switch is an error the caller can show") {
        Arguments arguments{"kalahari", "--unknown"};
        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");

        REQUIRE(parser.parse() == false);
        REQUIRE_FALSE(parser.helpRequested());
        REQUIRE(parser.errorText().contains(QStringLiteral("unknown")));
    }
}

TEST_CASE("CmdLineParser: the book or the file to open, without a name", "[cmdline]") {
    SECTION("A book after a switch") {
        Arguments arguments{"kalahari", "-d", "Burza.klh"};
        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addSwitch("d", "diag", "Enable diagnostic mode");
        parser.addPositionalArgument("file", "A book or another file to open", "[file]");

        REQUIRE(parser.positionalArguments().isEmpty());  // before parse()
        REQUIRE(parser.parse() == true);
        REQUIRE(parser.hasSwitch("diag"));
        REQUIRE(parser.positionalArguments() == QStringList{QStringLiteral("Burza.klh")});
        REQUIRE(parser.helpText().contains(QStringLiteral("[file]")));
    }

    SECTION("Nothing to open") {
        Arguments arguments{"kalahari"};
        CmdLineParser parser(arguments.count(), arguments.values());
        parser.addPositionalArgument("file", "A book or another file to open", "[file]");

        REQUIRE(parser.parse() == true);
        REQUIRE(parser.positionalArguments().isEmpty());
    }
}

TEST_CASE("The program version comes from the project version", "[cmdline][version]") {
    // One source: project(VERSION) in CMakeLists.txt, plus the release stage
    const QString shown = QString::fromLatin1(kalahari::VERSION_STRING);
    REQUIRE(shown.startsWith(QString::fromLatin1(kalahari::VERSION)));

    Arguments arguments{"kalahari"};
    CmdLineParser parser(arguments.count(), arguments.values());
    // The test program keeps its own name: under the program's name, files that later tests
    // write through QStandardPaths would land in the user's Kalahari folder
    const QString testProgramName = QCoreApplication::applicationName();
    parser.setApplicationDescription(testProgramName, "Writer's IDE");
    REQUIRE(QCoreApplication::applicationVersion() == shown);
    REQUIRE(QCoreApplication::applicationName() == testProgramName);
}

}  // namespace kalahari::core
