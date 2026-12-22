// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main.cpp
/// @brief Kalahari Writer's IDE - Main entry point (Qt6)
///
/// Task #00002: QMainWindow Structure with Menus and Toolbars
/// Task #00018: Diagnostic Mode with --diag parameter
/// Task #00020: Icon Downloader Tool (CLI mode)

#include "kalahari/core/art_provider.h"
#include "kalahari/core/book_project.h"
#include "kalahari/core/book_type_package.h"
#include "kalahari/core/cmd_line_parser.h"
#include "kalahari/core/icon_registry.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/project_manager.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/utils/icon_downloader.h"
#include "kalahari/core/utils/svg_converter.h"
#include "kalahari/editor/book_editor.h"
#include "kalahari/editor/book_editor_accessible.h"
#include "kalahari/editor/editor_benchmark.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/icon_registrar.h"
#include "kalahari/gui/installation.h"
#include "kalahari/gui/kalahari_style.h"
#include "kalahari/gui/kind_names.h"
#include "kalahari/gui/main_window.h"
#include "kalahari/gui/panels/editor_panel.h"
#include "kalahari/gui/plugin_coordinator.h"
#include "kalahari/gui/program_instance.h"
#include "kalahari/gui/widget_keys.h"
#include "kalahari/gui/widget_wheel.h"
#include "kalahari/mindmap/mind_map_module.h"
#include "kalahari/timeline/timeline_module.h"
#include "kalahari/version.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLatin1String>
#include <QProcess>
#include <QStringConverter>
#include <QTextStream>
#include <QTimer>
#include <QTranslator>

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

/// The log file of the program (gui::logFilePath)
std::string programLogFile(const kalahari::core::SettingsManager& settings) {
    return kalahari::gui::logFilePath(QCoreApplication::applicationDirPath(),
                                      settings.getSettingsFilePath().parent_path());
}

/// A line for the console: @p text on the output (@p stream stdout) or the error output (stderr)
void printLine(std::FILE* stream, const QString& text) {
    QTextStream(stream) << text << Qt::endl;
}

} // anonymous namespace

// ============================================================================
// DownloadHelper - Qt Signal/Slot helper for CLI icon downloads
// ============================================================================
class DownloadHelper : public QObject {
    Q_OBJECT

public:
    DownloadHelper(QObject* parent = nullptr)
        : QObject(parent) {}

    bool downloadSuccess = false;
    QString downloadedSvg;
    QString expectedTheme;

public slots:
    void onComplete(const QString& theme, const QString& svgData) {
        if (theme == expectedTheme) {
            downloadedSvg = svgData;
            downloadSuccess = true;
        }
    }

    void onError(const QString& /*url*/, const QString& error) {
        auto& logger = kalahari::core::Logger::getInstance();
        logger.error("CLI: Download failed: {}", error.toStdString());
        printLine(stderr, QStringLiteral("Error: ") + error);
        downloadSuccess = false;
    }
};

namespace {

using kalahari::core::CmdLineParser;
using kalahari::core::Logger;

/// How the icon download of the command line is written
constexpr QLatin1String ICON_USAGE(
    "Usage: kalahari --cli --get-icon URL --icon-name NAME [--theme THEME]");

/// How long the icon download of the command line may take
constexpr std::chrono::milliseconds ICON_DOWNLOAD_TIME{15000};

/// The pause after the benchmark's book opens, for it to load fully
constexpr std::chrono::milliseconds BOOK_LOADING_TIME{200};

/// The pause after the benchmark's chapter opens, for it to be laid out
constexpr std::chrono::milliseconds CHAPTER_LOADING_TIME{500};

/// How long after the start of the event loop the benchmark runs
constexpr std::chrono::milliseconds BENCHMARK_DELAY{500};

/// The measured runs of each benchmark of the editor
constexpr int BENCHMARK_ITERATIONS = 500;

/// The warm-up runs of each benchmark of the editor, before the measured ones
constexpr int BENCHMARK_WARMUP_ITERATIONS = 50;

/// The language of the program's texts from the settings (@p language): English is the source
/// language, other languages come from the .qm files embedded under :/i18n. A change takes
/// effect after restart.
void installTranslation(QTranslator& translator, const QString& language)
{
    if (language == "en") {
        return;
    }
    auto& logger = Logger::getInstance();
    if (translator.load("kalahari_" + language, ":/i18n")) {
        QCoreApplication::installTranslator(&translator);
        kalahari::gui::setProgramLanguage(language);
        logger.info("UI language: {}", language.toStdString());
    } else {
        logger.warn("No translation for UI language '{}', using English", language.toStdString());
    }
}

/// The switches, options and file of the command line
void addCommandLineOptions(CmdLineParser& cmdLine)
{
    cmdLine.setApplicationDescription("Kalahari",
        QCoreApplication::translate("main", "Writer's IDE for book authors"));
    cmdLine.addSwitch("", "cli", QCoreApplication::translate("main", "Run in CLI mode (no GUI)"));
    cmdLine.addSwitch("d", "diag",
        QCoreApplication::translate("main", "Enable diagnostic mode (show Diagnostics menu)"));
    cmdLine.addSwitch("", "dev",
        QCoreApplication::translate("main", "Enable developer tools (Dev Tools menu + CLI features)"));
    cmdLine.addSwitch("", "benchmark",
        QCoreApplication::translate("main", "Run performance benchmark and exit"));
    cmdLine.addSwitch("", "self-test",
        //: In Polish: Sprawdź instalację programu (zasoby, wtyczki Qt, Python) i zakończ
        QCoreApplication::translate("main",
            "Check the installation of the program (resources, Qt plugins, Python) and exit"));
    cmdLine.addOption("", "project",
        QCoreApplication::translate("main", "Open project from path (for --benchmark)"), "path");
    cmdLine.addOption("", "chapter",
        QCoreApplication::translate("main", "Open specific chapter by title (for --benchmark)"), "title");
    cmdLine.addOption("", "get-icon",
        QCoreApplication::translate("main", "Download icon from URL (requires --cli)"), "url");
    cmdLine.addOption("", "icon-name",
        QCoreApplication::translate("main", "Output icon name (required with --get-icon)"), "name");
    cmdLine.addOption("", "theme",
        QCoreApplication::translate("main", "Target theme: twotone, rounded, outlined (default: twotone)"),
        "theme");
    cmdLine.addPositionalArgument("file",
        //: The argument of the command line without a name. In Polish: Książka (plik .klh) albo
        //: inny plik do otwarcia; gdy program już działa, otwiera go jego okno
        QCoreApplication::translate("main", "A book (.klh file) or another file to open; when the "
                                            "program runs already, its window opens it"),
        "[file]");
}

/// The help asked for, or what is wrong with a command line that could not be read; the exit
/// code. In the console the text goes to the output; the program's own window shows it too, as
/// a GUI program on Windows has no console.
int answerCommandLine(const CmdLineParser& cmdLine)
{
    // The windows show their icons: the main window registers them only later
    kalahari::gui::registerAllIcons();
    if (cmdLine.helpRequested()) {
        QTextStream out(stdout);
        out.setEncoding(QStringConverter::System);
        out << cmdLine.helpText() << Qt::flush;
        kalahari::gui::dialogs::MessageDialog help(
            kalahari::gui::dialogs::MessageDialog::Kind::Information,
            QCoreApplication::translate("main", "Command Line"), cmdLine.helpText());
        help.setMonospaced(true);
        help.exec();
        return 0;
    }
    Logger::getInstance().info("Command line parsing failed");
    QTextStream error(stderr);
    error.setEncoding(QStringConverter::System);
    error << cmdLine.errorText() << Qt::endl;
    kalahari::gui::dialogs::MessageDialog::error(nullptr,
        QCoreApplication::translate("main", "Command Line"),
        QCoreApplication::translate("main", "The command line could not be read."),
        cmdLine.errorText());
    return 1;
}

/// The check of an installation, which the packages run before they are published; the exit
/// code
int checkInstallation(const kalahari::core::SettingsManager& settings)
{
    Logger::getInstance().openFile(programLogFile(settings));
    const kalahari::gui::InstallationCheck check = kalahari::gui::checkInstallation();
    QTextStream out(stdout);
    out << "Kalahari " << QApplication::applicationVersion() << '\n'
        << check.lines.join(QLatin1Char('\n')) << '\n'
        << (check.passed ? "The installation works." : "The installation is incomplete.")
        << Qt::endl;
    return check.passed ? 0 : 1;
}

/// Whether the icon download of @p url as @p iconName can start; told when it cannot
bool iconRequestValid(const QString& url, const QString& iconName)
{
    auto& logger = Logger::getInstance();
    if (url.isEmpty()) {
        logger.warn("CLI: --get-icon requires a URL");
        printLine(stderr, QStringLiteral("Error: --get-icon requires a URL"));
        return false;
    }
    if (iconName.isEmpty()) {
        logger.warn("CLI: --icon-name is required");
        printLine(stderr, QStringLiteral("Error: --icon-name is required\n") + ICON_USAGE);
        return false;
    }
    if (!url.startsWith("http://") && !url.startsWith("https://")) {
        logger.warn("CLI: URL must start with http:// or https://");
        printLine(stderr, QStringLiteral("Error: URL must start with http:// or https://"));
        return false;
    }
    return true;
}

/// The SVG of @p theme downloaded from @p url; none after an error or 15 seconds
std::optional<QString> downloadSvg(const QString& url, const QString& theme)
{
    kalahari::core::IconDownloader downloader;
    DownloadHelper helper;
    helper.expectedTheme = theme;

    // Waits in an event loop of its own for the end of the download
    QEventLoop loop;
    QObject::connect(&downloader, &kalahari::core::IconDownloader::downloadComplete,
                     &helper, &DownloadHelper::onComplete);
    QObject::connect(&downloader, &kalahari::core::IconDownloader::downloadError,
                     &helper, &DownloadHelper::onError);
    QObject::connect(&downloader, &kalahari::core::IconDownloader::downloadComplete,
                     &loop, &QEventLoop::quit);
    QObject::connect(&downloader, &kalahari::core::IconDownloader::downloadError,
                     &loop, &QEventLoop::quit);
    downloader.downloadFromUrl(url, theme);
    QTimer::singleShot(ICON_DOWNLOAD_TIME, &loop, &QEventLoop::quit);
    loop.exec();

    if (!helper.downloadSuccess) {
        return std::nullopt;
    }
    return helper.downloadedSvg;
}

/// Saves @p svg as icon @p iconName of @p theme, under resources/icons; false, told, when it
/// cannot
bool saveIcon(const QString& theme, const QString& iconName, const QString& svg)
{
    auto& logger = Logger::getInstance();
    const QString dirPath = QString("resources/icons/%1").arg(theme);
    if (QDir const dir; !dir.exists(dirPath) && !dir.mkpath(dirPath)) {
        logger.error("CLI: Failed to create directory: {}", dirPath.toStdString());
        printLine(stderr, QStringLiteral("Error: Cannot create directory: ") + dirPath);
        return false;
    }

    const QString filePath = QString("resources/icons/%1/%2.svg").arg(theme, iconName);
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        logger.error("CLI: Failed to open file for writing: {}", filePath.toStdString());
        printLine(stderr, QStringLiteral("Error: Cannot write to file: ") + filePath);
        return false;
    }
    file.write(svg.toUtf8());
    file.close();

    logger.info("CLI: ✓ Saved {} ({} bytes)", filePath.toStdString(), svg.length());
    printLine(stdout, QStringLiteral("✓ Saved: ") + filePath);
    return true;
}

/// The icon download of the command line (--cli --get-icon): downloads the icon, makes a
/// template of it and saves it; the exit code
int downloadIcon(const CmdLineParser& cmdLine)
{
    auto& logger = Logger::getInstance();
    logger.info("CLI Mode: Icon download");
    const QString url = cmdLine.getOptionValue("get-icon");
    const QString iconName = cmdLine.getOptionValue("icon-name");
    const QString theme = cmdLine.hasOption("theme") ? cmdLine.getOptionValue("theme") : "twotone";
    if (!iconRequestValid(url, iconName)) {
        return 1;
    }

    logger.info("CLI: Downloading from {} -> {}/{}.svg", url.toStdString(), theme.toStdString(), iconName.toStdString());
    printLine(stdout, QStringLiteral("Downloading: ") + url);
    const std::optional<QString> svg = downloadSvg(url, theme);
    if (!svg) {
        logger.error("CLI: Download failed (timeout or network error)");
        printLine(stderr, QStringLiteral("Download failed"));
        return 1;
    }

    kalahari::core::SvgConverter converter;
    const kalahari::core::SvgConversionResult conversion = converter.convertToTemplate(*svg);
    if (!conversion.success) {
        logger.error("CLI: Conversion failed: {}", conversion.errorMessage.toStdString());
        printLine(stderr, QStringLiteral("Error: Conversion failed: ") + conversion.errorMessage);
        return 1;
    }
    return saveIcon(theme, iconName, conversion.svg) ? 0 : 1;
}

/// The command line mode without a command it knows: how to write one; the exit code
int showCliUsage()
{
    Logger::getInstance().warn("CLI mode invoked without --get-icon");
    printLine(stderr, QStringLiteral("CLI mode requires --get-icon URL\n") + ICON_USAGE +
                          QStringLiteral("\n\nExample:\n  kalahari --cli --get-icon "
                                         "https://raw.githubusercontent.com/google/"
                                         "material-design-icons/master/src/content/save/"
                                         "materialiconstwotone/24px.svg --icon-name save "
                                         "--theme twotone"));
    return 1;
}

/// The starts that end without a book window: the help or a command line that could not be
/// read, the check of the installation and the command line mode (--cli); their exit code,
/// none for a start with windows
std::optional<int> runWithoutWindows(CmdLineParser& cmdLine,
                                     const kalahari::core::SettingsManager& settings)
{
    if (!cmdLine.parse()) {
        return answerCommandLine(cmdLine);
    }
    if (cmdLine.hasSwitch("self-test")) {
        return checkInstallation(settings);
    }
    if (!cmdLine.hasSwitch("cli")) {
        return std::nullopt;
    }
    Logger::getInstance().openFile(programLogFile(settings));
    return cmdLine.hasOption("get-icon") ? downloadIcon(cmdLine) : showCliUsage();
}

/// The manifest of the benchmark's book at @p path: the path itself, or the first .klh file
/// in it when it is a folder; empty, told, when the folder has none
QString benchmarkManifest(const QString& path)
{
    QString absPath = QDir::current().absoluteFilePath(path);
    if (!QFileInfo(absPath).isDir()) {
        return absPath;
    }
    auto& logger = Logger::getInstance();
    const QDir projectDir(absPath);
    const QStringList klhFiles = projectDir.entryList(QStringList() << "*.klh", QDir::Files);
    if (klhFiles.isEmpty()) {
        logger.error("Benchmark: No .klh file found in: {}", absPath.toStdString());
        printLine(stderr, QStringLiteral("Error: No .klh manifest in: ") + absPath);
        return {};
    }
    const QString manifest = projectDir.absoluteFilePath(klhFiles.first());
    logger.info("Benchmark: Found manifest: {}", manifest.toStdString());
    return manifest;
}

/// Opens the benchmark's book at @p path (a manifest or its folder); false, told, when it
/// cannot
bool openBenchmarkBook(kalahari::core::ProjectManager& book, const QString& path)
{
    auto& logger = Logger::getInstance();
    const QString manifest = benchmarkManifest(path);
    if (manifest.isEmpty()) {
        return false;
    }
    logger.info("Benchmark: Opening project: {}", manifest.toStdString());
    if (!book.openProject(manifest)) {
        logger.error("Benchmark: Failed to open project: {}", manifest.toStdString());
        printLine(stderr, QStringLiteral("Error: Failed to open project: ") + manifest);
        return false;
    }
    // Wait for project to fully load
    QApplication::processEvents();
    std::this_thread::sleep_for(BOOK_LOADING_TIME);
    QApplication::processEvents();
    return true;
}

/// Opens in @p window the first text element of its book, in reading order, whose title is
/// @p chapterTitle or begins with it
void openBenchmarkChapter(kalahari::gui::MainWindow& window, const QString& chapterTitle)
{
    const kalahari::core::BookProject* project = window.book().project();
    if (project == nullptr) {
        return;
    }
    auto& logger = Logger::getInstance();
    for (const kalahari::core::ProjectElement* element : project->readingOrder()) {
        if (kalahari::core::ProjectManager::formOf(*element) == kalahari::core::ElementForm::Text &&
            element->title.startsWith(chapterTitle)) {
            logger.info("Benchmark: Opening chapter: {} (matched: {})", chapterTitle.toStdString(),
                        element->title.toStdString());
            window.openChapter(element->id, element->title);
            QApplication::processEvents();
            std::this_thread::sleep_for(CHAPTER_LOADING_TIME);
            QApplication::processEvents();
            return;
        }
    }
    logger.warn("Benchmark: Chapter not found: {}", chapterTitle.toStdString());
}

/// The results of the benchmark, as JSON on the output for parsing
void printBenchmarkResults(const std::vector<kalahari::editor::BenchmarkResult>& results)
{
    const auto number = [](double value, int decimals) {
        return QString::number(value, 'f', decimals);
    };
    QTextStream out(stdout);
    out << "\n========================================\n"
        << "BENCHMARK RESULTS (JSON)\n"
        << "========================================\n"
        << "{\n"
        << "  \"results\": [\n";
    for (std::size_t i = 0; i < results.size(); ++i) {
        const auto& r = results[i];
        out << "    {\n"
            << R"(      "name": ")" << r.name << "\",\n"
            << "      \"iterations\": " << r.iterations << ",\n"
            << "      \"totalMs\": " << number(r.totalMs, 2) << ",\n"
            << "      \"avgMs\": " << number(r.avgMs, 4) << ",\n"
            << "      \"opsPerSecond\": " << number(r.opsPerSecond, 0) << ",\n"
            << "      \"minMs\": " << number(r.minMs, 4) << ",\n"
            << "      \"maxMs\": " << number(r.maxMs, 4) << "\n"
            << "    }" << (i + 1 < results.size() ? "," : "") << "\n";
    }
    out << "  ]\n"
        << "}\n"
        << "========================================" << Qt::endl;
}

/// The benchmark mode (--benchmark): opens book @p projectPath and its chapter @p chapterTitle,
/// when given, runs the benchmark of the editor and ends the program with its exit code
void runBenchmark(kalahari::gui::MainWindow& window, const QString& projectPath,
                  const QString& chapterTitle)
{
    auto& logger = Logger::getInstance();
    kalahari::core::ProjectManager& book = window.book();
    if (!projectPath.isEmpty() && !book.isProjectOpen() && !openBenchmarkBook(book, projectPath)) {
        QCoreApplication::exit(1);
        return;
    }
    if (!chapterTitle.isEmpty() && book.isProjectOpen()) {
        openBenchmarkChapter(window, chapterTitle);
    }

    kalahari::gui::EditorPanel* editorPanel = window.getCurrentEditor();
    if (editorPanel == nullptr || editorPanel->getBookEditor() == nullptr) {
        logger.error("Benchmark: No active editor found");
        printLine(stderr, QStringLiteral("Error: No active editor. Open a chapter first.\n"
                                         "Usage: kalahari --benchmark --project "
                                         "./examples/ExampleNovel --chapter \"Chapter One\""));
        QCoreApplication::exit(1);
        return;
    }

    logger.info("========================================");
    logger.info("AUTOMATED BENCHMARK MODE");
    logger.info("========================================");
    kalahari::editor::EditorBenchmark benchmark(editorPanel->getBookEditor());
    benchmark.setIterations(BENCHMARK_ITERATIONS);
    benchmark.setWarmupIterations(BENCHMARK_WARMUP_ITERATIONS);
    printBenchmarkResults(benchmark.runAll());

    logger.info("Benchmark completed - exiting");
    QCoreApplication::exit(0);
}

/// The first book window of the program, deleted when it closes: it opens @p startupFile, or
/// the books of the last work. A later start (@p instance) goes to the window in front last.
kalahari::gui::MainWindow& openFirstWindow(const QString& startupFile,
                                           const kalahari::gui::ProgramInstance& instance)
{
    auto* window = new kalahari::gui::MainWindow;
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setFirstWindow(true);
    window->setStartupFile(startupFile);
    QObject::connect(&instance, &kalahari::gui::ProgramInstance::requested, qApp,
                     [](const QString& path) {
                         if (auto* front = kalahari::gui::MainWindow::frontWindow()) {
                             front->onLaterStart(path);
                         }
                     });
    return *window;
}

/// The diagnostic mode (--diag, also for the benchmark) and the developer tools (--dev) of
/// @p window
void enableToolModes(kalahari::gui::MainWindow& window, const CmdLineParser& cmdLine,
                     bool benchmarkMode)
{
    auto& logger = Logger::getInstance();
    if (cmdLine.isDiagnosticMode() || benchmarkMode) {
        logger.info("Diagnostic mode enabled via --diag flag");
        window.enableDiagnosticMode();
    }
    if (cmdLine.hasSwitch("dev")) {
        logger.info("Dev mode enabled via --dev flag");
        window.enableDevMode();
    }
}

/// Closes the books of all windows
void closeAllBooks()
{
    for (kalahari::gui::MainWindow* each : kalahari::gui::MainWindow::windows()) {
        each->book().closeProject();
    }
}

} // anonymous namespace

int main(int argc, char *argv[]) {
    // Initialize Qt application
    QApplication app(argc, argv);
    QApplication::setApplicationName("Kalahari");
    QApplication::setOrganizationName("Bartosz W. Warzocha & Kalahari Team");
    QApplication::setApplicationVersion(QString::fromLatin1(kalahari::VERSION_STRING));

    // The mouse wheel changes only the field with the focus, as on Windows
    kalahari::gui::installWidgetWheel(app);

    // Screen readers see the book editor as editable text
    kalahari::editor::installBookEditorAccessibility();

    // Qt's fields, lists and buttons have the keys of Windows, also on Linux
    kalahari::gui::installWidgetKeys(app);

    // Initialize core systems. The log file starts once this start runs on its own: a start
    // that hands its request to the program that runs leaves the file of that program as it is
    auto& logger = kalahari::core::Logger::getInstance();
    logger.initWithoutFile();

    auto& settings = kalahari::core::SettingsManager::getInstance();
    settings.load();
    logger.info("Kalahari {} starting", QApplication::applicationVersion().toStdString());

    // Set KalahariStyle (wraps Fusion) for dynamic icon sizing
    // Must be set BEFORE ThemeManager applies QPalette
    // OpenSpec #00026: KalahariStyle reads icon sizes from ArtProvider
    // The application takes the style and deletes it
    auto style = std::make_unique<kalahari::gui::KalahariStyle>();
    QApplication::setStyle(style.release());

    // Initialize IconRegistry (triggers ThemeManager initialization)
    auto& iconRegistry = kalahari::core::IconRegistry::getInstance();
    iconRegistry.initialize();

    // Initialize ArtProvider (central visual resource manager)
    // OpenSpec #00026: Must be after IconRegistry
    auto& artProvider = kalahari::core::ArtProvider::getInstance();
    artProvider.initialize();

    // The logo on every window, the taskbar and the Dock; on Linux the menu entry of the
    // program (kalahari.desktop) gives the icon of its windows under Wayland
    QApplication::setWindowIcon(kalahari::core::ArtProvider::getApplicationIcon());
    QGuiApplication::setDesktopFileName(QStringLiteral("kalahari"));

    QTranslator translator;
    installTranslation(translator, QString::fromStdString(settings.getLanguage()));

    kalahari::core::CmdLineParser cmdLine(argc, argv);
    addCommandLineOptions(cmdLine);
    if (const std::optional<int> exitCode = runWithoutWindows(cmdLine, settings)) {
        return *exitCode;
    }

    // ========================================================================
    // GUI Mode
    // ========================================================================
    const bool benchmarkMode = cmdLine.hasSwitch("benchmark");
    const QStringList files = cmdLine.positionalArguments();
    const QString startupFile =
        files.isEmpty() ? QString() : QFileInfo(files.first()).absoluteFilePath();

    // One program for the writer: a later start hands its file to the program that runs,
    // which shows its window, and ends. So the book opened at the start is never open twice.
    kalahari::gui::ProgramInstance instance;
    if (!benchmarkMode && instance.handOver(startupFile)) {
        logger.info("Kalahari runs already: its window took this start's request");
        return 0;
    }
    if (!benchmarkMode) {
        instance.listen();
    }
    logger.openFile(programLogFile(settings));

    // The modules that edit window kinds of the Workshop: the program knows them only by what
    // they register (core::IWindowEditorProvider), so that each can leave as an add-on
    kalahari::mindmap::registerMindMapModule();
    kalahari::timeline::registerTimelineModule();

    // The plugins: Kalahari's own add-ons, signed with its key. Python starts only when one is
    // turned on; every book window takes their commands and panels
    kalahari::gui::installPluginHost();
    if (!benchmarkMode) {
        kalahari::gui::loadPlugins();
    }

    kalahari::gui::MainWindow& window = openFirstWindow(startupFile, instance);
    enableToolModes(window, cmdLine, benchmarkMode);
    window.show();

    // The benchmark runs once the event loop has started
    if (benchmarkMode) {
        logger.info("Benchmark mode enabled");
        QTimer::singleShot(BENCHMARK_DELAY, &window,
                           [&window, projectPath = cmdLine.getOptionValue("project"),
                            chapterTitle = cmdLine.getOptionValue("chapter")]() {
                               runBenchmark(window, projectPath, chapterTitle);
                           });
    }

    // Close the books while the event loop still runs, before the windows are destroyed
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, closeAllBooks);

    logger.info("Main window shown - entering event loop");

    int result = QApplication::exec();

    logger.info("Application exited with code: {}", result);

    // The windows still there (closed ones wait for the event loop to delete them) go while
    // the application is
    qDeleteAll(kalahari::gui::MainWindow::windows());
    // The plugins go after the windows that show their commands and panels
    kalahari::gui::unloadPlugins();

    // Settings that apply only after a restart (UI language) can ask for one:
    // SettingsCoordinator sets this property and closes the main window
    if (app.property("kalahari.restartRequested").toBool()) {
        logger.info("Restarting Kalahari");
        QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                QCoreApplication::arguments().mid(1));
    }
    return result;
}

// Include MOC-generated code for DownloadHelper class
#include "main.moc"
