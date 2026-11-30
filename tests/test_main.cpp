// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file test_main.cpp
/// @brief Kalahari test suite - Main test runner
///
/// Phase 0 Week 1 Day 3 - Catch2 integration enabled

#include <kalahari/version.h>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_test_spec.hpp>
#include <catch2/interfaces/catch_interfaces_reporter.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <filesystem>
#include <stdlib.h>  // _putenv_s, _set_abort_behavior (MSVC), setenv (POSIX)
#include <string>

#ifdef _WIN32
#include <crtdbg.h>   // _CrtSetReportMode
#include <process.h>  // _getpid
#else
#include <unistd.h>   // getpid
#endif

#include "kalahari_tests/test_support/reset_singletons.h"

#include <QApplication>

// =============================================================================
// Test Environment Setup
// =============================================================================

/// @brief Sets up test environment before any tests run
/// This struct's constructor runs before main() due to global initialization
///
/// Each test process gets its own temporary directory: TMPDIR (POSIX) and
/// TMP/TEMP (Windows) are redirected to it, so every temp_directory_path()
/// based file (test settings, archives, databases) is private to the process.
/// This keeps tests independent when ctest runs them in parallel.
struct TestEnvironmentSetup {
    std::filesystem::path m_testTempDir;

    TestEnvironmentSetup() {
        m_testTempDir = std::filesystem::temp_directory_path() /
                        ("kalahari_tests_" + std::to_string(currentProcessId()));
        std::filesystem::create_directories(m_testTempDir);
        const std::string dir = m_testTempDir.string();

        // Set test mode - SettingsManager will use temp directory
#ifdef _WIN32
        _putenv_s("TMP", dir.c_str());
        _putenv_s("TEMP", dir.c_str());
        _putenv("KALAHARI_TEST_MODE=1");
#else
        setenv("TMPDIR", dir.c_str(), 1);
        setenv("XDG_DATA_HOME", dir.c_str(), 1);  // Linux: keep plugin extraction out of $HOME
        setenv("KALAHARI_TEST_MODE", "1", 1);
#endif
    }

    ~TestEnvironmentSetup() {
        // Cleanup: delete this process' temporary directory
        try {
            std::filesystem::remove_all(m_testTempDir);
        } catch (...) {
            // Ignore cleanup errors
        }
    }

    static long currentProcessId() {
#ifdef _WIN32
        return static_cast<long>(_getpid());
#else
        return static_cast<long>(getpid());
#endif
    }
};

// Global instance - constructor runs before main()
static TestEnvironmentSetup g_testSetup;

/// @brief Test event listener to reset ALL process-global singletons before each test
///
/// Sub-Project C WS4.1: previously this only reset SettingsManager. It now calls
/// kalahari::test::resetSingletons() so no singleton state leaks across test
/// ordering (SettingsManager, TrustedKeys, CommandRegistry, IconRegistry,
/// ThemeManager, ArtProvider).
class GlobalResetListener : public Catch::EventListenerBase {
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testCaseStarting(Catch::TestCaseInfo const& /* testInfo */) override {
        // Reset all singletons to a deterministic baseline before EACH test case
        kalahari::test::resetSingletons();
    }
};

CATCH_REGISTER_LISTENER(GlobalResetListener);

/// @brief Custom main for test initialization
int main(int argc, char* argv[]) {
#if defined(_MSC_VER) && defined(_DEBUG)
    // Report MSVC debug assertions and abort() on stderr instead of a modal
    // "Debug Assertion Failed" dialog that would hang unattended runs (CI, ctest)
    for (int reportType : {_CRT_ASSERT, _CRT_ERROR}) {
        _CrtSetReportMode(reportType, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
        _CrtSetReportFile(reportType, _CRTDBG_FILE_STDERR);
    }
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    // Initialize Qt (required for QSqlDatabase, QTextLayout, QWidget, and other Qt components)
    // Note: QApplication is needed for QWidget-based tests (BookEditor, etc.)
#ifdef __linux__
    // Tests never need a real display; default to the offscreen platform so the
    // binary also runs headless (CI, ctest discovery) unless the caller overrides it.
    // Windows and macOS always have their native platform plugin (vcpkg's Qt
    // ships no offscreen plugin there).
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QApplication app(argc, argv);
    app.setApplicationName("kalahari-tests");

    // Dialogs that tests answer are the program's own widgets, also where the platform has
    // native ones (file dialogs on Windows and macOS, message boxes on macOS)
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);

    // Initialize Catch2
    Catch::Session session;

    // Parse command line
    int returnCode = session.applyCommandLine(argc, argv);
    if (returnCode != 0) {
        return returnCode;
    }

    // Run tests (listener will reset before each test)
    return session.run();
}

// =============================================================================
// Test Cases
// =============================================================================

TEST_CASE("Version information is valid", "[version]") {
    SECTION("Version string is not empty") {
        REQUIRE_FALSE(std::string(kalahari::VERSION).empty());
    }

    // The number itself is checked against vcpkg.json, README.md, ROADMAP.md and the
    // CHANGELOG by scripts/release.py (CTest scripts.release_check), so it changes with
    // each release without this test; here version.h agrees with itself.
    SECTION("Version components make the version, and the shown version starts with it") {
        const std::string number = std::to_string(kalahari::VERSION_MAJOR) + "." +
                                   std::to_string(kalahari::VERSION_MINOR) + "." +
                                   std::to_string(kalahari::VERSION_PATCH);
        REQUIRE(std::string(kalahari::VERSION) == number);
        const std::string shown(kalahari::VERSION_STRING);
        const bool finalRelease = shown == number;
        const bool withStage =
            shown.size() > number.size() + 1 && shown.rfind(number + "-", 0) == 0;
        REQUIRE((finalRelease || withStage));
    }

    SECTION("Platform is recognized") {
        REQUIRE(std::string(kalahari::PLATFORM) != "Unknown");
    }
}

TEST_CASE("Build configuration is valid", "[build]") {
    SECTION("Build type is set") {
        REQUIRE_FALSE(std::string(kalahari::BUILD_TYPE).empty());
    }

    SECTION("Compiler information is available") {
        REQUIRE_FALSE(std::string(kalahari::COMPILER).empty());
    }
}
