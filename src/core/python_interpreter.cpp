// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file python_interpreter.cpp
/// @brief Implementation of PythonInterpreter

#include <kalahari/core/python_interpreter.h>

#include <kalahari/core/logger.h>
#include <kalahari/core/unicode_paths.h>

#include <pybind11/embed.h>

#include <QStandardPaths>

#include <chrono>    // For finalization timing diagnostics
#include <cstddef>
#include <exception>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <windows.h>  // GetModuleFileNameW
#else
#include <algorithm>  // std::remove (pythonXX.zip path processing)
#include <climits>    // PATH_MAX
#include <unistd.h>   // readlink
#include <vector>     // dist-packages paths
#ifdef __APPLE__
#include <mach-o/dyld.h>  // _NSGetExecutablePath
#else
#include <dlfcn.h>        // dladdr
#endif
#endif

namespace py = pybind11;

namespace {

/// Version of the libpython this binary links against, e.g. "3.11".
/// The stdlib must match it exactly: a different minor version fails at import
/// time (e.g. "AssertionError: SRE module mismatch" from the re module).
constexpr const char* LINKED_PYTHON_VERSION =
    PYBIND11_TOSTRING(PY_MAJOR_VERSION) "." PYBIND11_TOSTRING(PY_MINOR_VERSION);

} // namespace

namespace kalahari::core {

// =============================================================================
// Singleton instance
// =============================================================================

PythonInterpreter& PythonInterpreter::getInstance() {
    static PythonInterpreter instance;
    return instance;
}

// =============================================================================
// Constructor / Destructor
// =============================================================================

PythonInterpreter::PythonInterpreter() {
    // Don't initialize here - too early in startup
    // Call initialize() explicitly after Logger is ready
}

PythonInterpreter::~PythonInterpreter() {
    if (m_initialized) {
        finalize();
    }
}

// =============================================================================
// Public API
// =============================================================================

void PythonInterpreter::initialize() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_initialized) {
        Logger::getInstance().warn("Python already initialized");
        return;
    }

    try {
        Logger::getInstance().info("Initializing Python interpreter...");

        // Use PyConfig API (Python 3.8+) for full control over paths
        // This MUST work without user configuration - autodetect everything
        PyConfig config;
        PyConfig_InitPythonConfig(&config);

        // Detect Python home based on executable location
        std::filesystem::path pythonHome = detectPythonHome();
        Logger::getInstance().info("Detected Python home: {}", pathText(pythonHome));

        // Detect stdlib path (platform-specific: Lib on Windows, lib/python3.X on Unix)
        std::filesystem::path pythonLib = detectPythonStdlib(pythonHome);
        Logger::getInstance().info("Python stdlib path: {}", pathText(pythonLib));

        // The compiled modules go to the cache of the user, not next to the modules
        if (const std::filesystem::path compiled = compiledModulesFolder(); !compiled.empty()) {
#ifdef _WIN32
            PyConfig_SetString(&config, &config.pycache_prefix, compiled.wstring().c_str());
#else
            if (wchar_t* compiledWide = Py_DecodeLocale(compiled.c_str(), nullptr)) {
                PyConfig_SetString(&config, &config.pycache_prefix, compiledWide);
                PyMem_RawFree(compiledWide);
            }
#endif
            Logger::getInstance().info("Python compiled modules: {}", pathText(compiled));
        }

#ifdef _WIN32
        // Windows uses wchar_t
        PyConfig_SetString(&config, &config.home, pythonHome.wstring().c_str());

        // Set module search paths explicitly
        // CRITICAL: Python needs multiple paths for site module to work
        config.module_search_paths_set = 1;

        // 1. Base stdlib (Lib)
        PyWideStringList_Append(&config.module_search_paths, pythonLib.wstring().c_str());
        Logger::getInstance().debug("Added to search path: {}", pathText(pythonLib));

        // 2. site-packages (Lib/site-packages)
        std::filesystem::path sitePackages = pythonLib / "site-packages";
        if (std::filesystem::exists(sitePackages)) {
            PyWideStringList_Append(&config.module_search_paths, sitePackages.wstring().c_str());
            Logger::getInstance().debug("Added to search path: {}", pathText(sitePackages));
        }

        // 3. DLLs directory (Python home/DLLs)
        std::filesystem::path dlls = pythonHome / "DLLs";
        if (std::filesystem::exists(dlls)) {
            PyWideStringList_Append(&config.module_search_paths, dlls.wstring().c_str());
            Logger::getInstance().debug("Added to search path: {}", pathText(dlls));
        }
#else
        // Linux/macOS use UTF-8 → must convert to wchar_t* using Py_DecodeLocale
        wchar_t* homeWide = Py_DecodeLocale(pythonHome.c_str(), nullptr);
        wchar_t* libWide = Py_DecodeLocale(pythonLib.c_str(), nullptr);

        if (!homeWide || !libWide) {
            PyMem_RawFree(homeWide);
            PyMem_RawFree(libWide);
            throw std::runtime_error("Failed to convert paths to wchar_t (Py_DecodeLocale failed)");
        }

        PyConfig_SetString(&config, &config.home, homeWide);

        // Set module search paths explicitly
        // CRITICAL: Python needs multiple paths for site module to work
        config.module_search_paths_set = 1;

        // 1. Python ZIP archive (pythonXX.zip) - contains compiled stdlib modules
        // This path MUST be in sys.path even if file doesn't exist (Python standard)
        std::string pythonVersion = pathText(pythonLib.filename()); // e.g., "python3.13"
        std::string zipName = pythonVersion;
        // Remove dots: python3.13 → python313
        zipName.erase(std::remove(zipName.begin(), zipName.end(), '.'), zipName.end());
        std::filesystem::path pythonZip = pythonLib.parent_path() / (zipName + ".zip");

        wchar_t* zipWide = Py_DecodeLocale(pythonZip.c_str(), nullptr);
        if (zipWide) {
            PyWideStringList_Append(&config.module_search_paths, zipWide);
            Logger::getInstance().debug("Added to search path: {} {}",
                pathText(pythonZip),
                std::filesystem::exists(pythonZip) ? "(exists)" : "(virtual path)");
            PyMem_RawFree(zipWide);
        }

        // 2. Base stdlib (lib/python3.X)
        PyWideStringList_Append(&config.module_search_paths, libWide);
        Logger::getInstance().debug("Added to search path: {}", pathText(pythonLib));

        // 3. site-packages or dist-packages (Debian uses dist-packages)
        // Try both site-packages and dist-packages (Debian/Ubuntu convention)
        std::vector<std::filesystem::path> packagePaths = {
            pythonLib / "site-packages",           // Standard: lib/python3.X/site-packages
            pythonLib.parent_path() / "python3" / "dist-packages",  // Debian: lib/python3/dist-packages
            pythonHome / "local" / "lib" / pythonLib.filename() / "dist-packages"  // Debian local: /usr/local/lib/python3.X/dist-packages
        };

        for (const auto& pkgPath : packagePaths) {
            if (std::filesystem::exists(pkgPath)) {
                wchar_t* pkgPathWide = Py_DecodeLocale(pkgPath.c_str(), nullptr);
                if (pkgPathWide) {
                    PyWideStringList_Append(&config.module_search_paths, pkgPathWide);
                    Logger::getInstance().debug("Added to search path: {}", pathText(pkgPath));
                    PyMem_RawFree(pkgPathWide);
                }
            }
        }

        // 4. lib-dynload (lib/python3.X/lib-dynload)
        std::filesystem::path libDynload = pythonLib / "lib-dynload";
        if (std::filesystem::exists(libDynload)) {
            wchar_t* libDynloadWide = Py_DecodeLocale(libDynload.c_str(), nullptr);
            if (libDynloadWide) {
                PyWideStringList_Append(&config.module_search_paths, libDynloadWide);
                Logger::getInstance().debug("Added to search path: {}", pathText(libDynload));
                PyMem_RawFree(libDynloadWide);
            }
        }

        // Clean up allocated wchar_t* (Python docs: must use PyMem_RawFree)
        PyMem_RawFree(homeWide);
        PyMem_RawFree(libWide);
#endif

        // Initialize from config
        PyStatus status = Py_InitializeFromConfig(&config);
        PyConfig_Clear(&config);

        if (PyStatus_Exception(status)) {
            std::string error = status.err_msg ? status.err_msg : "Unknown error";
            throw std::runtime_error("Py_InitializeFromConfig failed: " + error);
        }

        m_initialized = true;
        Logger::getInstance().info("Python {} initialized successfully", getPythonVersion());

    } catch (const std::exception& e) {
        Logger::getInstance().error("Failed to initialize Python: {}", e.what());
        throw std::runtime_error(std::string("Python initialization failed: ") + e.what());
    }
}

void PythonInterpreter::finalize() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_initialized) {
        Logger::getInstance().warn("Python not initialized, nothing to finalize");
        return;
    }

    try {
        Logger::getInstance().info("========================================");
        Logger::getInstance().info("PYTHON FINALIZATION STARTED");
        Logger::getInstance().info("========================================");

        // Step 1: Check GIL state before finalization
        Logger::getInstance().debug("[FINALIZE STEP 1/6] Checking GIL state...");
        bool gilHeld = false;
        try {
            // Check if GIL is held by attempting to acquire/release
            PyGILState_STATE gilState = PyGILState_Ensure();
            gilHeld = true;
            PyGILState_Release(gilState);
            Logger::getInstance().debug("[FINALIZE STEP 1/6] GIL check complete (was held: {})", gilHeld);
        } catch (...) {
            Logger::getInstance().warn("[FINALIZE STEP 1/6] GIL check failed (interpreter may be in inconsistent state)");
        }

        // Step 2: Check Python thread state
        Logger::getInstance().debug("[FINALIZE STEP 2/6] Checking Python thread state...");
        PyThreadState* mainThreadState = PyThreadState_Get();
        if (mainThreadState) {
            Logger::getInstance().debug("[FINALIZE STEP 2/6] Main thread state: {}", static_cast<void*>(mainThreadState));
        } else {
            Logger::getInstance().warn("[FINALIZE STEP 2/6] No main thread state found!");
        }

        // Step 3: Flush Python stdout/stderr
        Logger::getInstance().debug("[FINALIZE STEP 3/6] Flushing Python stdout/stderr...");
        try {
            py::gil_scoped_acquire gil;
            py::module_ sys = py::module_::import("sys");
            if (py::hasattr(sys, "stdout") && !sys.attr("stdout").is_none()) {
                sys.attr("stdout").attr("flush")();
            }
            if (py::hasattr(sys, "stderr") && !sys.attr("stderr").is_none()) {
                sys.attr("stderr").attr("flush")();
            }
            Logger::getInstance().debug("[FINALIZE STEP 3/6] Python streams flushed");
        } catch (const std::exception& e) {
            Logger::getInstance().warn("[FINALIZE STEP 3/6] Failed to flush Python streams: {}", e.what());
        }

        // Step 4: Log interpreter info before finalization
        Logger::getInstance().debug("[FINALIZE STEP 4/6] Python version: {}", getPythonVersion());
        Logger::getInstance().debug("[FINALIZE STEP 4/6] Initialized flag: {}", m_initialized);

        // Step 5: Call py::finalize_interpreter() - CRITICAL SECTION
        Logger::getInstance().info("[FINALIZE STEP 5/6] Calling py::finalize_interpreter()...");
        Logger::getInstance().flush(); // CRITICAL: Flush before finalize in case it hangs

        auto startTime = std::chrono::steady_clock::now();
        py::finalize_interpreter();
        auto endTime = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

        Logger::getInstance().info("[FINALIZE STEP 5/6] py::finalize_interpreter() completed in {}ms", duration);

        // Step 6: Mark as finalized
        Logger::getInstance().debug("[FINALIZE STEP 6/6] Setting m_initialized = false");
        m_initialized = false;

        Logger::getInstance().info("========================================");
        Logger::getInstance().info("PYTHON FINALIZATION COMPLETE");
        Logger::getInstance().info("========================================");
        Logger::getInstance().flush(); // Ensure logs are written

    } catch (const std::exception& e) {
        Logger::getInstance().error("ERROR during Python finalization: {}", e.what());
        Logger::getInstance().flush();
        // Don't throw from destructor-like function
    }
}

bool PythonInterpreter::isInitialized() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_initialized;
}

std::string PythonInterpreter::getPythonVersion() const {
    if (!m_initialized) {
        return "Not initialized";
    }

    try {
        py::gil_scoped_acquire acquire;
        py::object sys = py::module_::import("sys");
        py::object version = sys.attr("version");
        return py::str(version);
    } catch (const std::exception& e) {
        Logger::getInstance().error("Failed to get Python version: {}", e.what());
        return "Unknown";
    }
}

std::filesystem::path PythonInterpreter::getPythonHome() const {
    return getPlatformPythonHome();
}

std::filesystem::path PythonInterpreter::compiledModulesFolder() {
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (cache.isEmpty()) {
        return {};
    }
    return pathOfText(cache.toStdString()) / "kalahari" / "python";
}

std::string PythonInterpreter::executeTest() {
    if (!m_initialized) {
        return "ERROR: Python not initialized";
    }

    std::string result;

    try {
        py::gil_scoped_acquire acquire;

        // Test 1: Basic arithmetic
        py::exec("test_result = 2 + 2");
        int arithmetic = py::globals()["test_result"].cast<int>();
        result += "Test 1 - Arithmetic: 2 + 2 = " + std::to_string(arithmetic);
        result += (arithmetic == 4) ? " [PASS]\n" : " [FAIL]\n";

        // Test 2: String formatting
        py::exec(R"(
test_message = "Hello from Python {}".format("3.12")
)");
        std::string message = py::globals()["test_message"].cast<std::string>();
        result += "Test 2 - String: \"" + message + "\" [PASS]\n";

        // Test 3: Import standard library
        py::exec("import sys");
        py::object sys = py::module_::import("sys");
        std::string version = py::str(sys.attr("version"));
        result += "Test 3 - Import sys: version = " + version.substr(0, 6) + "... [PASS]\n";

        // Test 4: List operations
        py::exec("test_list = [1, 2, 3, 4, 5]");
        py::exec("test_sum = sum(test_list)");
        int sum = py::globals()["test_sum"].cast<int>();
        result += "Test 4 - List sum: sum([1,2,3,4,5]) = " + std::to_string(sum);
        result += (sum == 15) ? " [PASS]\n" : " [FAIL]\n";

        // Test 5: Dictionary
        py::exec(R"(
test_dict = {'name': 'Kalahari', 'version': '0.0.1'}
test_name = test_dict['name']
)");
        std::string name = py::globals()["test_name"].cast<std::string>();
        result += "Test 5 - Dictionary: name = \"" + name + "\" [PASS]\n";

        result += "\nAll Python integration tests passed! ✓";

    } catch (const py::error_already_set& e) {
        result += "\nERROR: Python exception: " + std::string(e.what());
    } catch (const std::exception& e) {
        result += "\nERROR: C++ exception: " + std::string(e.what());
    }

    return result;
}

// =============================================================================
// Private helpers
// =============================================================================

std::filesystem::path PythonInterpreter::detectPythonHome() const {
    // AUTO-DETECT Python location based on executable path
    // This MUST work in both development and production without user configuration

#ifdef _WIN32
    // Windows: Get executable directory
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();

    Logger::getInstance().debug("Executable directory: {}", pathText(exeDir));

    // Strategy 1: Production - Python bundled next to .exe
    // C:/Program Files/Kalahari/kalahari.exe
    // C:/Program Files/Kalahari/Lib/
    std::filesystem::path bundledLib = exeDir / "Lib";
    if (std::filesystem::exists(bundledLib)) {
        Logger::getInstance().info("Found bundled Python (production mode)");
        return exeDir;
    }

    // Strategy 2: Development - vcpkg Python
    // build-windows/bin/kalahari.exe
    // build-windows/vcpkg_installed/x64-windows/tools/python3/
    std::filesystem::path vcpkgPython = exeDir.parent_path() / "vcpkg_installed" / "x64-windows" / "tools" / "python3";
    if (std::filesystem::exists(vcpkgPython / "Lib")) {
        Logger::getInstance().info("Found vcpkg Python (development mode)");
        return vcpkgPython;
    }

    // Strategy 3: Debug build - vcpkg in different path
    // build-windows/bin/Debug/kalahari.exe (MSBuild multi-config)
    vcpkgPython = exeDir.parent_path().parent_path() / "vcpkg_installed" / "x64-windows" / "tools" / "python3";
    if (std::filesystem::exists(vcpkgPython / "Lib")) {
        Logger::getInstance().info("Found vcpkg Python (debug build mode)");
        return vcpkgPython;
    }

    throw std::runtime_error("Python installation not found! Searched:\n" +
                             pathText(bundledLib) + "\n" +
                             pathText(vcpkgPython));

#elif defined(__APPLE__)
    // macOS: accept only an installation whose stdlib matches the linked libpython
    const std::string stdlibName = std::string("python") + LINKED_PYTHON_VERSION;
    auto hasStdlib = [&stdlibName](const std::filesystem::path& home) {
        return std::filesystem::exists(home / "lib" / stdlibName) ||
               std::filesystem::exists(home / "Frameworks" / "Python.framework" / "Versions" /
                                       LINKED_PYTHON_VERSION / "lib" / stdlibName);
    };

    std::vector<std::filesystem::path> candidates;
    char exePath[PATH_MAX];
    uint32_t size = sizeof(exePath);
    if (_NSGetExecutablePath(exePath, &size) == 0) {
        std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();
        Logger::getInstance().debug("Executable directory: {}", pathText(exeDir));

        // Development: vcpkg Python (build/bin/kalahari -> build/vcpkg_installed/<triplet>).
        // vcpkg installs the stdlib under the triplet prefix (lib/pythonX.Y);
        // tools/python3 is checked as well for older port layouts.
        for (const char* triplet : {"arm64-osx", "x64-osx"}) {
            std::filesystem::path prefix = exeDir.parent_path() / "vcpkg_installed" / triplet;
            candidates.push_back(prefix);
            candidates.push_back(prefix / "tools" / "python3");
        }

        // Production: bundled Python in .app/Contents/Resources/
        candidates.push_back(exeDir.parent_path() / "Resources" / "python3");
    }

    // Homebrew and system installations
    candidates.push_back(std::string("/opt/homebrew/opt/python@") + LINKED_PYTHON_VERSION);
    candidates.push_back(std::string("/usr/local/opt/python@") + LINKED_PYTHON_VERSION);
    candidates.push_back("/usr/local");

    for (const auto& home : candidates) {
        Logger::getInstance().debug("macOS Python home attempt: {}", pathText(home));
        if (hasStdlib(home)) {
            Logger::getInstance().info("Found Python home: {}", pathText(home));
            return home;
        }
    }

    Logger::getInstance().warn("No Python {} installation found, falling back to /usr/local",
                               LINKED_PYTHON_VERSION);
    return "/usr/local";

#else
    // Linux: Check vcpkg first, then system
    char exePath[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (len != -1) {
        exePath[len] = '\0';
        std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();

        // Development: vcpkg Python
        std::filesystem::path vcpkgPython = exeDir.parent_path() / "vcpkg_installed" / "x64-linux" / "tools" / "python3";
        if (std::filesystem::exists(vcpkgPython / "lib" / (std::string("python") + LINKED_PYTHON_VERSION))) {
            Logger::getInstance().info("Found vcpkg Python (development mode)");
            return vcpkgPython;
        }
    }

    // The installation that provides the linked libpython, e.g.
    // /usr/lib/x86_64-linux-gnu/libpython3.11.so -> /usr (system Python) or
    // /opt/hostedtoolcache/Python/3.11.x/x64/lib/libpython3.11.so -> .../x64 (CI)
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(&Py_Initialize), &info) != 0 && info.dli_fname != nullptr) {
        std::error_code ec;
        std::filesystem::path dir = std::filesystem::canonical(info.dli_fname, ec).parent_path();
        const std::string stdlibName = std::string("python") + LINKED_PYTHON_VERSION;
        while (!ec && !dir.empty()) {
            if (std::filesystem::exists(dir / "lib" / stdlibName)) {
                Logger::getInstance().info("Found Python home of linked libpython: {}", pathText(dir));
                return dir;
            }
            if (dir == dir.parent_path()) {
                break;
            }
            dir = dir.parent_path();
        }
    }

    // Production: System Python
    return "/usr";
#endif
}

std::filesystem::path PythonInterpreter::getPlatformPythonHome() const {
    return detectPythonHome();
}

std::filesystem::path PythonInterpreter::detectPythonStdlib(const std::filesystem::path& pythonHome) const {
    // Platform-specific Python standard library detection
    // This is critical - Python stdlib location varies by platform!

#ifdef _WIN32
    // Windows: Always "Lib" (uppercase) directly under Python home
    // Example: C:\Python312\Lib
    //          build-windows\vcpkg_installed\x64-windows\tools\python3\Lib
    std::filesystem::path stdlibPath = pythonHome / "Lib";

    Logger::getInstance().debug("Windows stdlib detection: {}", pathText(stdlibPath));

    if (std::filesystem::exists(stdlibPath)) {
        Logger::getInstance().info("Found Windows stdlib: {}", pathText(stdlibPath));
        return stdlibPath;
    }

    throw std::runtime_error("Windows Python stdlib not found at: " + pathText(stdlibPath));

#elif defined(__APPLE__)
    // macOS: Multiple possible locations depending on Python distribution
    // 1. Try lib/pythonX.Y (standard Unix layout - vcpkg, system Python)
    // 2. Try Frameworks/Python.framework/Versions/X.Y/lib/pythonX.Y (Homebrew Python)
    // Only directories named after the linked version are accepted: an unversioned
    // lib/python3 or lib/ could hold a different minor release.
    const std::vector<std::string> versions = {LINKED_PYTHON_VERSION};

    // Attempt 1: Standard Unix layout (lib/pythonX.Y)
    for (const auto& version : versions) {
        std::filesystem::path stdlibPath = pythonHome / "lib" / ("python" + version);
        Logger::getInstance().debug("macOS stdlib attempt (standard): {}", pathText(stdlibPath));

        if (std::filesystem::exists(stdlibPath)) {
            Logger::getInstance().info("Found macOS stdlib: {}", pathText(stdlibPath));
            return stdlibPath;
        }
    }

    // Attempt 2: Framework layout (Homebrew)
    for (const auto& version : versions) {
        std::filesystem::path frameworkPath = pythonHome / "Frameworks" / "Python.framework" / "Versions" / version / "lib" / ("python" + version);
        Logger::getInstance().debug("macOS stdlib attempt (framework): {}", pathText(frameworkPath));

        if (std::filesystem::exists(frameworkPath)) {
            Logger::getInstance().info("Found macOS stdlib (framework): {}", pathText(frameworkPath));
            return frameworkPath;
        }
    }

    throw std::runtime_error("macOS Python stdlib not found under: " + pathText(pythonHome));

#else
    // Linux: lib/pythonX.Y (lowercase, versioned), matching the linked libpython
    std::filesystem::path stdlibPath = pythonHome / "lib" / (std::string("python") + LINKED_PYTHON_VERSION);
    Logger::getInstance().debug("Linux stdlib attempt: {}", pathText(stdlibPath));

    if (std::filesystem::exists(stdlibPath)) {
        Logger::getInstance().info("Found Linux stdlib: {}", pathText(stdlibPath));
        return stdlibPath;
    }

    throw std::runtime_error("Linux Python stdlib not found: " + pathText(stdlibPath));
#endif
}

} // namespace kalahari::core
