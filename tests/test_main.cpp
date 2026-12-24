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

#include <cstdio>
#include <filesystem>
#include <string>

#ifdef _WIN32
#include <windows.h>  // SystemParametersInfoForDpi, GetSystemWindowsDirectoryW
#include <crtdbg.h>   // _CrtSetReportMode
#include <process.h>  // _getpid

#include <cstdlib>    // std::abs
#else
#include <cstdlib>    // setenv
#include <unistd.h>   // getpid
#endif

#include "kalahari_tests/program/own_process.h"
#include "kalahari_tests/test_support/reset_singletons.h"

#include <QApplication>
#include <QByteArray>
#include <QGuiApplication>
#include <QString>

#ifdef _WIN32
#include <QFont>
#endif

// =============================================================================
// Test Environment Setup
// =============================================================================

/// @brief Sets up test environment before any tests run: main() makes it first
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

    TestEnvironmentSetup(const TestEnvironmentSetup&) = delete;
    TestEnvironmentSetup& operator=(const TestEnvironmentSetup&) = delete;
    TestEnvironmentSetup(TestEnvironmentSetup&&) = delete;
    TestEnvironmentSetup& operator=(TestEnvironmentSetup&&) = delete;

    static long currentProcessId() {
#ifdef _WIN32
        return static_cast<long>(_getpid());
#else
        return static_cast<long>(getpid());
#endif
    }
};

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

namespace {

/// The platform of Qt on the system itself, where Qt has no offscreen platform
#ifdef _WIN32
constexpr const char* SYSTEM_PLATFORM = "windows";
#elif defined(__APPLE__)
constexpr const char* SYSTEM_PLATFORM = "cocoa";
#else
constexpr const char* SYSTEM_PLATFORM = "xcb";
#endif

/// @brief The offscreen platform of Qt for the tests on every system, unless the caller chose a
/// platform (QT_QPA_PLATFORM=windows, to watch a test on the screen): the windows the tests
/// show never come on the screen, nor take the keys and the mouse from the user, and the
/// tests also run without a screen (CI, ctest discovery). Where Qt has no offscreen plugin,
/// the platform of the system takes its place (Qt tries the platforms in the order given).
/// The offscreen platform has the screens of kalahari::test::SCREENS_VARIABLE when the
/// environment gives them (a test of the whole program on a screen of its size).
/// @return Whether the tests chose the platform
bool chooseOffscreenPlatform() {
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        return false;
    }
    QByteArray offscreen("offscreen");
    if (const QByteArray screens = qgetenv(kalahari::test::SCREENS_VARIABLE); !screens.isEmpty()) {
        offscreen += ":configfile=" + screens;
    }
    qputenv("QT_QPA_PLATFORM", offscreen + ';' + SYSTEM_PLATFORM);
#ifdef _WIN32
    // On Windows the offscreen platform draws the letters with FreeType, from the fonts of the
    // folder of Qt unless it is given the folder of the fonts of Windows
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
        std::wstring windows(MAX_PATH, L'\0');
        windows.resize(GetSystemWindowsDirectoryW(windows.data(), MAX_PATH));
        qputenv("QT_QPA_FONTDIR", QString::fromStdWString(windows + L"\\Fonts").toLocal8Bit());
    }
#endif
    return true;
}

#ifdef _WIN32
/// @brief The font of the windows on Windows as Qt's platform of Windows takes it: the font of
/// the messages of the system (Segoe UI, 9 points), its height in pixels of 96 per inch
/// (QWindowsFontDatabaseBase::systemDefaultFont())
void useWindowsFont() {
    constexpr UINT PIXELS_PER_INCH = 96;
    constexpr double POINTS_PER_INCH = 72.0;
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, metrics.cbSize, &metrics, 0,
                                   PIXELS_PER_INCH) != FALSE) {
        QFont font(QString::fromWCharArray(metrics.lfMessageFont.lfFaceName));
        font.setPointSizeF(std::abs(metrics.lfMessageFont.lfHeight) * POINTS_PER_INCH /
                           PIXELS_PER_INCH);
        QApplication::setFont(font);
    }
}
#endif

/// @brief The tests on the platform they chose: on Windows the offscreen platform has the font
/// of the system's own platform (on macOS and Linux it finds the fonts of the system as that
/// platform does); without an offscreen plugin the start says that the windows of the tests
/// show on the screen
void startOnChosenPlatform() {
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        static_cast<void>(std::fputs("kalahari-tests: Qt has no offscreen platform here (built "
                                     "without FreeType): the windows of the tests show on the "
                                     "screen\n",
                                     stderr));
        return;
    }
#ifdef _WIN32
    useWindowsFont();
#endif
}

}  // namespace

/// @brief Custom main for test initialization
int main(int argc, char* argv[]) {
    // Static, so that it is removed after the singletons that the tests create: they keep
    // their files in its folder
    static const TestEnvironmentSetup environment;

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
    const bool platformChosen = chooseOffscreenPlatform();
    const QApplication app(argc, argv);
    app.setApplicationName("kalahari-tests");
    if (platformChosen) {
        startOnChosenPlatform();
    }

    // Dialogs that tests answer are the program's own widgets, also where the platform has
    // native ones (file dialogs on Windows and macOS, message boxes on macOS)
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);

    // Initialize Catch2
    Catch::Session session;

    // Parse command line
    const int returnCode = session.applyCommandLine(argc, argv);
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
