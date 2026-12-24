// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file log_panel.cpp
/// @brief Enhanced Log Panel implementation

#include "kalahari/gui/panels/log_panel.h"

#include "kalahari/core/art_provider.h"
#include "kalahari/core/log_panel_sink.h"
#include "kalahari/core/logger.h"
#include "kalahari/core/settings_manager.h"
#include "kalahari/core/theme_manager.h"
#include "kalahari/gui/dialogs/message_dialog.h"
#include "kalahari/gui/widgets/tool_button_columns.h"

#include <spdlog/common.h>

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QShowEvent>
#include <QTextEdit>
#include <QTime>
#include <QUrl>

#include <algorithm>
#include <cstddef>
#include <memory>

namespace kalahari::gui {

namespace {

/// How long the panel gathers new lines before it shows them, in milliseconds: rapid
/// messages do not freeze it
constexpr int UPDATE_BATCH_MS = 100;

/// The font of the log, in points
constexpr int LOG_FONT_POINTS = 10;

/// The icons of the buttons beside the log, in pixels
constexpr int TOOL_ICON_SIZE = 20;

/// The characters of the HTML of a line, about, reserved before the log is built
constexpr qsizetype HTML_PER_LINE = 100;

}  // namespace

// ============================================================================
// Constructor / Destructor
// ============================================================================

LogPanel::LogPanel(QWidget* parent, bool diagnosticMode)
    : QWidget(parent)
    , m_sink(std::make_shared<core::LogPanelSink>())
    , m_diagnosticMode(diagnosticMode)
{
    auto& logger = core::Logger::getInstance();
    logger.debug("LogPanel: Creating enhanced log panel (diagnosticMode={})", diagnosticMode);

    // Detect current theme
    const auto& theme = core::ThemeManager::getInstance().getCurrentTheme();
    m_isDarkTheme = (theme.name == "Dark");

    // Initialize color cache and buffer size from SettingsManager
    refreshColorCache();
    setMaxBufferSize(static_cast<size_t>(
        std::max(1, core::SettingsManager::getInstance().get<int>("log.bufferSize"))));

    // Setup UI
    setupLayout();

    // Connect sink signal to appendLog slot (queued for thread safety)
    connect(m_sink.get(), &core::LogPanelSink::logMessage,
            this, &LogPanel::appendLog, Qt::QueuedConnection);

    // Connect to theme changes
    connect(&core::ThemeManager::getInstance(), &core::ThemeManager::themeChanged,
            this, [this](const core::Theme& newTheme) {
                m_isDarkTheme = (newTheme.name == "Dark");
                applyThemeColors();
            });

    // Setup update timer for batched UI updates (prevents freeze on rapid log messages)
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(UPDATE_BATCH_MS);
    connect(&m_updateTimer, &QTimer::timeout, this, &LogPanel::onDeferredUpdate);

    // Initial welcome message
    appendLog(2, tr("[%1] Log panel initialized").arg(QTime::currentTime().toString("HH:mm:ss.zzz")));
    if (diagnosticMode) {
        appendLog(1, tr("[%1] Diagnostic mode: showing all log levels").arg(QTime::currentTime().toString("HH:mm:ss.zzz")));
    } else {
        appendLog(2, tr("[%1] Normal mode: showing INFO and above").arg(QTime::currentTime().toString("HH:mm:ss.zzz")));
    }

    logger.debug("LogPanel: Initialized");
}

// ============================================================================
// Public Methods
// ============================================================================

void LogPanel::clear() {
    m_logBuffer.clear();
    if (m_logEdit != nullptr) {
        m_logEdit->clear();
    }
    core::Logger::getInstance().debug("LogPanel: Cleared");
}

void LogPanel::setDiagnosticMode(bool enabled) {
    if (m_diagnosticMode != enabled) {
        m_diagnosticMode = enabled;
        rebuildDisplay();  // Refilter existing logs
        core::Logger::getInstance().info("LogPanel: Diagnostic mode {}", enabled ? "enabled" : "disabled");
    }
}

void LogPanel::setMaxBufferSize(size_t size) {
    m_maxBufferSize = std::clamp(size, size_t(1), MAX_BUFFER_SIZE);

    // Trim buffer if needed
    while (m_logBuffer.size() > m_maxBufferSize) {
        m_logBuffer.pop_front();
    }

    rebuildDisplay();
}

void LogPanel::applyThemeColors() {
    // Refresh color cache from SettingsManager (Task #00027)
    refreshColorCache();

    // Apply background color from cache
    if (m_logEdit != nullptr) {
        m_logEdit->setStyleSheet(QString("QTextEdit { background-color: %1; }").arg(m_colorBackground.name()));
    }
    rebuildDisplay();
}

// ============================================================================
// Public Slots
// ============================================================================

void LogPanel::appendLog(int level, const QString& message) {
    // Store in buffer (always, regardless of filter or visibility)
    const LogEntry entry{.level = level, .message = message};
    m_logBuffer.push_back(entry);

    // Trim buffer if exceeds max size
    while (m_logBuffer.size() > m_maxBufferSize) {
        m_logBuffer.pop_front();
    }

    // OPTIMIZATION: Skip UI update if panel is hidden
    if (!isVisible()) {
        m_needsRebuild = true;
        return;
    }

    // BATCHING: Instead of updating UI for each message, schedule deferred update
    // This prevents freeze when many log messages arrive rapidly (startup, color change)
    if (!m_updateTimer.isActive()) {
        m_updateTimer.start();  // Will call onDeferredUpdate() after 100ms
    }
    m_needsRebuild = true;
}

// ============================================================================
// Private Slots
// ============================================================================

void LogPanel::onOptions() {
    core::Logger::getInstance().info("LogPanel: Options clicked - opening Settings Dialog");
    emit openSettingsRequested();
}

void LogPanel::onOpenLogFolder() {
    core::Logger::getInstance().info("LogPanel: Open Log Folder clicked");

    // Log file actually opened by the Logger (it may have fallen back to the temp directory)
    const QString logFile = QString::fromStdString(core::Logger::getInstance().getLogFilePath());
    const QString logDir = QFileInfo(logFile).absolutePath();

    // Check if log file exists
    if (logFile.isEmpty() || !QFile::exists(logFile)) {
        core::Logger::getInstance().warn("LogPanel: Log file does not exist: {}", logFile.toStdString());
        dialogs::MessageDialog::warning(this, tr("Open Log Folder"),
                                        tr("Log file not found:\n%1").arg(logFile));
        return;
    }

    // Open folder containing log file in file explorer
    QDesktopServices::openUrl(QUrl::fromLocalFile(logDir));
    core::Logger::getInstance().info("LogPanel: Opened log folder: {}", logDir.toStdString());
}

void LogPanel::onCopyToClipboard() {
    // Build text from buffer - only visible lines
    QString logText;
    int visibleCount = 0;

    for (const auto& entry : m_logBuffer) {
        if (shouldDisplayLevel(entry.level)) {
            logText += entry.message + "\n";
            ++visibleCount;
        }
    }

    // Copy to clipboard
    QApplication::clipboard()->setText(logText);

    core::Logger::getInstance().info("LogPanel: Copied {} visible lines to clipboard", visibleCount);
    dialogs::MessageDialog::information(this, tr("Copy to Clipboard"),
                                        tr("Copied %1 log lines to clipboard.").arg(visibleCount));
}

void LogPanel::onClearLog() {
    clear();
    appendLog(2, tr("[%1] Log cleared by user").arg(QTime::currentTime().toString("HH:mm:ss.zzz")));
}

void LogPanel::onDeferredUpdate() {
    // Called by timer after batching window (100ms)
    // Rebuilds display once for all accumulated log messages
    if (m_needsRebuild && isVisible()) {
        m_needsRebuild = false;
        rebuildDisplay();
    }
}

// ============================================================================
// Private Methods
// ============================================================================

void LogPanel::setupLayout() {
    // Main horizontal layout: [TextEdit (flex) | ToolBar (fixed)]
    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Log display (QTextEdit for rich text colors)
    m_logEdit = new QTextEdit(this);
    m_logEdit->setReadOnly(true);
    m_logEdit->setAcceptRichText(true);
    m_logEdit->setLineWrapMode(QTextEdit::WidgetWidth);

    // Set monospace font
    QFont monoFont("Consolas", LOG_FONT_POINTS);
    monoFont.setStyleHint(QFont::Monospace);
    m_logEdit->setFont(monoFont);

    // Apply initial theme colors (using cached m_colorBackground from refreshColorCache())
    m_logEdit->setStyleSheet(QString("QTextEdit { background-color: %1; }").arg(m_colorBackground.name()));

    mainLayout->addWidget(m_logEdit, 1);  // Stretch factor 1

    // Create toolbar
    createToolbar();
    mainLayout->addWidget(m_toolBar, 0);  // Fixed width

    setLayout(mainLayout);
}

void LogPanel::createToolbar() {
    m_toolBar = new ToolButtonColumns(TOOL_ICON_SIZE, this);

    auto& artProvider = core::ArtProvider::getInstance();

    // NOTE: These actions are panel-local toolbar buttons, not registered in CommandRegistry.
    // They are specific to LogPanel's internal functionality and not exposed in menus/shortcuts.
    // Using ArtProvider::createAction() directly for icon auto-refresh on theme change.

    // Options button (uses log.options icon registered in MainWindow)
    QAction* optionsAction = artProvider.createAction("log.options", tr("Options"), m_toolBar);
    optionsAction->setToolTip(tr("Open Log Settings"));
    connect(optionsAction, &QAction::triggered, this, &LogPanel::onOptions);
    m_toolBar->addAction(optionsAction);

    // Open Folder button
    QAction* folderAction = artProvider.createAction("log.openFolder", tr("Open Folder"), m_toolBar);
    folderAction->setToolTip(tr("Open log directory"));
    connect(folderAction, &QAction::triggered, this, &LogPanel::onOpenLogFolder);
    m_toolBar->addAction(folderAction);

    // Copy button
    QAction* copyAction = artProvider.createAction("log.copy", tr("Copy"), m_toolBar);
    copyAction->setToolTip(tr("Copy log to clipboard"));
    connect(copyAction, &QAction::triggered, this, &LogPanel::onCopyToClipboard);
    m_toolBar->addAction(copyAction);

    // Clear button
    QAction* clearAction = artProvider.createAction("log.clear", tr("Clear"), m_toolBar);
    clearAction->setToolTip(tr("Clear log"));
    connect(clearAction, &QAction::triggered, this, &LogPanel::onClearLog);
    m_toolBar->addAction(clearAction);
}

void LogPanel::rebuildDisplay() {
    if (m_logEdit == nullptr) {
        return;
    }

    // Block signals during rebuild
    m_logEdit->blockSignals(true);

    // Build ALL HTML at once for performance (single DOM update)
    // This is CRITICAL - multiple insertHtml() calls are extremely slow
    QString fullHtml;
    fullHtml.reserve(static_cast<qsizetype>(m_logBuffer.size()) * HTML_PER_LINE);

    for (const auto& entry : m_logBuffer) {
        if (shouldDisplayLevel(entry.level)) {
            const QColor color = getColorForLevel(entry.level);
            fullHtml += QString("<span style=\"color: %1;\">%2</span><br>")
                            .arg(color.name())
                            .arg(entry.message.toHtmlEscaped());
        }
    }

    // Single setHtml() is MUCH faster than multiple insertHtml()
    m_logEdit->setHtml(fullHtml);

    m_logEdit->blockSignals(false);

    // Scroll to bottom
    m_logEdit->verticalScrollBar()->setValue(m_logEdit->verticalScrollBar()->maximum());
}

QColor LogPanel::getColorForLevel(int level) const {
    // Uses cached colors for performance (Task #00027)
    switch (static_cast<spdlog::level::level_enum>(level)) {
        case spdlog::level::trace: return m_colorTrace;
        case spdlog::level::debug: return m_colorDebug;
        case spdlog::level::info: return m_colorInfo;
        case spdlog::level::warn: return m_colorWarning;
        case spdlog::level::err: return m_colorError;
        case spdlog::level::critical: return m_colorCritical;
        default: return m_colorInfo;
    }
}

void LogPanel::refreshColorCache() {
    // Load colors from SettingsManager (Task #00027)
    auto& settings = core::SettingsManager::getInstance();
    const std::string themeName = m_isDarkTheme ? "Dark" : "Light";

    // Theme defaults
    const std::string defTrace = m_isDarkTheme ? "#FF66FF" : "#CC00CC";
    const std::string defDebug = m_isDarkTheme ? "#FF66FF" : "#CC00CC";
    const std::string defInfo = m_isDarkTheme ? "#FFFFFF" : "#000000";
    const std::string defWarning = m_isDarkTheme ? "#FFA500" : "#FF8C00";
    const std::string defError = m_isDarkTheme ? "#FF4444" : "#CC0000";
    const std::string defCritical = m_isDarkTheme ? "#FF4444" : "#CC0000";
    const std::string defBackground = m_isDarkTheme ? "#252525" : "#F5F5F5";

    m_colorTrace = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "trace", defTrace)));
    m_colorDebug = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "debug", defDebug)));
    m_colorInfo = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "info", defInfo)));
    m_colorWarning = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "warning", defWarning)));
    m_colorError = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "error", defError)));
    m_colorCritical = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "critical", defCritical)));
    m_colorBackground = QColor(QString::fromStdString(
        settings.getLogColorForTheme(themeName, "background", defBackground)));
}

bool LogPanel::shouldDisplayLevel(int level) const {
    // spdlog levels: 0=trace, 1=debug, 2=info, 3=warn, 4=error, 5=critical

    if (m_diagnosticMode) {
        // Diagnostic mode: show ALL levels (trace, debug, info, warn, error, critical)
        return true;
    } else {
        // Normal mode: info, warnings, errors; trace and debug hidden
        return level >= spdlog::level::info;
    }
}

// ============================================================================
// Protected Events
// ============================================================================

void LogPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);

    // Sync UI with buffer when becoming visible (if needed)
    if (m_needsRebuild) {
        m_updateTimer.stop();  // Cancel pending timer, we're rebuilding now
        m_needsRebuild = false;
        rebuildDisplay();
        core::Logger::getInstance().debug("LogPanel: Rebuilt display on show ({} entries)", m_logBuffer.size());
    }
}

} // namespace kalahari::gui
