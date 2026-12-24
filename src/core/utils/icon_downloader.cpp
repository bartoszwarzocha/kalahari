// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file icon_downloader.cpp
/// @brief Implementation of IconDownloader

#include "kalahari/core/utils/icon_downloader.h"

#include "kalahari/core/logger.h"

#include <QCoreApplication>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <array>
#include <cstdint>

namespace kalahari::core {

namespace {
    /// @brief How long a download may wait for the server
    constexpr int DOWNLOAD_TIMEOUT_SECONDS = 10;
    constexpr int DOWNLOAD_TIMEOUT_MS = DOWNLOAD_TIMEOUT_SECONDS * 1000;

    /// @brief A message for the writer, translated (lupdate finds it in gui/utils/core_texts.cpp)
    QString message(const char* source) {
        return QCoreApplication::translate("kalahari::core::IconDownloader", source);
    }

    /// @brief What went wrong with a download, as the writer is told
    enum class Failure : std::uint8_t {
        NotFound,
        AccessDenied,
        NoAnswer,
        NoConnection,
        Proxy,
        Secure,
        Other  ///< An error without words of its own: Qt's description tells it
    };

    /// @brief An error of the network that the writer is told about in words of its own
    struct KnownFailure {
        QNetworkReply::NetworkError error;
        Failure failure;
    };

    /// @brief The errors of the network with words of their own
    constexpr auto KNOWN_FAILURES = std::to_array<KnownFailure>({
        {.error = QNetworkReply::ContentNotFoundError, .failure = Failure::NotFound},
        {.error = QNetworkReply::ContentAccessDenied, .failure = Failure::AccessDenied},
        {.error = QNetworkReply::TimeoutError, .failure = Failure::NoAnswer},
        {.error = QNetworkReply::OperationCanceledError, .failure = Failure::NoAnswer},
        {.error = QNetworkReply::HostNotFoundError, .failure = Failure::NoConnection},
        {.error = QNetworkReply::ConnectionRefusedError, .failure = Failure::NoConnection},
        {.error = QNetworkReply::RemoteHostClosedError, .failure = Failure::NoConnection},
        {.error = QNetworkReply::ProxyConnectionRefusedError, .failure = Failure::Proxy},
        {.error = QNetworkReply::ProxyConnectionClosedError, .failure = Failure::Proxy},
        {.error = QNetworkReply::ProxyNotFoundError, .failure = Failure::Proxy},
        {.error = QNetworkReply::ProxyTimeoutError, .failure = Failure::Proxy},
        {.error = QNetworkReply::ProxyAuthenticationRequiredError, .failure = Failure::Proxy},
        {.error = QNetworkReply::SslHandshakeFailedError, .failure = Failure::Secure},
    });

    /// @brief The failure of @p error
    Failure failureOf(QNetworkReply::NetworkError error) {
        for (const KnownFailure& known : KNOWN_FAILURES) {
            if (known.error == error) {
                return known.failure;
            }
        }
        return Failure::Other;
    }

    /// @brief Why the download of @p url by @p reply failed, for the writer
    QString failureMessage(const QNetworkReply& reply, const QString& url) {
        switch (failureOf(reply.error())) {
            case Failure::NotFound:
                return message("Not found (404): %1").arg(url);
            case Failure::AccessDenied:
                return message("Access denied (403): %1").arg(url);
            case Failure::NoAnswer:
                return message("The server did not answer within %1 seconds")
                    .arg(DOWNLOAD_TIMEOUT_SECONDS);
            case Failure::NoConnection:
                return message("Cannot connect to the server");
            case Failure::Proxy:
                return message("The proxy server did not let the connection through");
            case Failure::Secure:
                return message("A secure connection to the server failed");
            case Failure::Other:
                break;
        }
        // Qt's own description of the problem stays as the detail
        return message("Download failed: %1").arg(reply.errorString());
    }
} // namespace

// ============================================================================
// IconDownloader Implementation
// ============================================================================

IconDownloader::IconDownloader(QObject* parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
    // Set transfer timeout on the network manager (Qt6 API)
    m_networkManager->setTransferTimeout(DOWNLOAD_TIMEOUT_MS);
    Logger::getInstance().debug("IconDownloader: Initialized");
}

void IconDownloader::downloadFromUrl(const QString& url, const QString& theme) {
    Logger::getInstance().info("IconDownloader: Downloading from URL: {}", url.toStdString());

    // Validate URL
    const QUrl qurl(url);
    if (!qurl.isValid()) {
        const QString error = message("Invalid URL: %1").arg(url);
        emit downloadError(url, error);
        Logger::getInstance().error("IconDownloader: {}", error.toStdString());
        return;
    }

    // Create HTTP GET request
    QNetworkRequest request(qurl);
    request.setHeader(QNetworkRequest::KnownHeaders::UserAgentHeader, "Kalahari/1.0");

    // Send request
    QNetworkReply* reply = m_networkManager->get(request);

    // Track request
    m_pendingRequests.insert(reply, qMakePair(url, theme));

    // Connect finished signal
    connect(reply, &QNetworkReply::finished, this, &IconDownloader::onReplyFinished);
}

void IconDownloader::downloadFromUrls(const QStringList& urls, const QStringList& themes) {
    if (urls.isEmpty()) {
        Logger::getInstance().warn("IconDownloader: Batch download called with empty URL list");
        return;
    }

    if (urls.size() != themes.size()) {
        Logger::getInstance().error("IconDownloader: URLs and themes lists must have same size");
        return;
    }

    Logger::getInstance().info("IconDownloader: Starting batch download of {} icons", urls.size());

    // Initialize batch state
    m_batchUrls = urls;
    m_batchThemes = themes;
    m_batchTotal = urls.size();
    m_batchCurrent = 0;

    // Download first icon (rest will be triggered by progress signal)
    downloadFromUrl(m_batchUrls.first(), m_batchThemes.first());
}

void IconDownloader::onReplyFinished() {
    auto* reply = qobject_cast<QNetworkReply*>(sender());
    if (reply == nullptr) {
        Logger::getInstance().error("IconDownloader: onReplyFinished() called with invalid sender");
        return;
    }

    // Get request metadata
    if (!m_pendingRequests.contains(reply)) {
        Logger::getInstance().warn("IconDownloader: Received reply for unknown request");
        reply->deleteLater();
        return;
    }

    auto metadata = m_pendingRequests.take(reply);
    const QString url = metadata.first;
    const QString theme = metadata.second;

    // Check for errors
    if (reply->error() != QNetworkReply::NoError) {
        const QString errorMsg = failureMessage(*reply, url);
        Logger::getInstance().error("IconDownloader: Download failed (network error {}): {}",
                                    static_cast<int>(reply->error()), errorMsg.toStdString());
        emit downloadError(url, errorMsg);
        reply->deleteLater();
        return;
    }

    // Read SVG data
    const QByteArray svgData = reply->readAll();
    const QString svgString = QString::fromUtf8(svgData);

    if (svgString.isEmpty()) {
        const QString error = message("The downloaded file is empty");
        Logger::getInstance().error("IconDownloader: {}", error.toStdString());
        emit downloadError(url, error);
        reply->deleteLater();
        return;
    }

    Logger::getInstance().info("IconDownloader: ✓ Downloaded ({}) - {} bytes",
                               theme.toStdString(), svgData.size());

    // Emit success signal
    emit downloadComplete(theme, svgString);

    // Handle batch download progress
    if (m_batchTotal > 0) {
        m_batchCurrent++;
        emit progress(m_batchCurrent, m_batchTotal, url);

        // Download next icon in batch
        if (m_batchCurrent < m_batchTotal) {
            downloadFromUrl(m_batchUrls[m_batchCurrent], m_batchThemes[m_batchCurrent]);
        } else {
            // Batch complete
            Logger::getInstance().info("IconDownloader: Batch download complete ({} icons)",
                                       m_batchTotal);
            m_batchTotal = 0;
            m_batchCurrent = 0;
            m_batchUrls.clear();
            m_batchThemes.clear();
        }
    }

    reply->deleteLater();
}

}  // namespace kalahari::core
