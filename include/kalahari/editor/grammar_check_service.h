// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file grammar_check_service.h
/// @brief Grammar as you type: texts checked by the LanguageTool server the writer runs

#ifndef KALAHARI_EDITOR_GRAMMAR_CHECK_SERVICE_H
#define KALAHARI_EDITOR_GRAMMAR_CHECK_SERVICE_H

#include <kalahari/editor/grammar_error.h>

#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

#include <deque>
#include <map>
#include <utility>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace kalahari::editor {

/// @brief Checks texts on a LanguageTool server
///
/// One service serves the editors of all documents: each sends the paragraphs it has to
/// check and takes the answers to its own requests. The text of the book goes only to the
/// server given: LanguageTool on this computer, or a server in the internet the writer
/// chose. A few texts are checked at a time, the others wait their turn.
///
/// When the server does not answer, the service stops sending, says so once
/// (serverError()) and tries again after a while (available()). Spelling issues are left
/// to the dictionary (SpellCheckService).
class GrammarCheckService : public QObject {
    Q_OBJECT

public:
    /// @brief Why the server did not check the last text
    enum class Failure {
        None,        ///< It checked it
        Connection,  ///< No connection to it, or no answer in time
        Refused,     ///< It answered with an error (serverError() tells its explanation)
        Limit        ///< It refused the text: too many texts (a free server's limit)
    };

    /// @brief How long the server is not asked after it did not answer (ms), at first
    static constexpr int RETRY_MS = 30'000;

    /// @brief Constructor: no server, nothing is checked until one is given
    explicit GrammarCheckService(QObject* parent = nullptr);

    /// @brief Destructor: the requests sent are dropped
    ~GrammarCheckService() override;

    GrammarCheckService(const GrammarCheckService&) = delete;
    GrammarCheckService& operator=(const GrammarCheckService&) = delete;
    GrammarCheckService(GrammarCheckService&&) = delete;
    GrammarCheckService& operator=(GrammarCheckService&&) = delete;

    /// @brief The address the texts go to for a server the writer gives
    ///
    /// A server alone ("http://localhost:8081", also without http://) gets the check
    /// endpoint of LanguageTool (/v2/check).
    /// @return The address, or empty for an empty one
    static QString endpointFor(const QString& server);

    /// @brief The language LanguageTool checks a text in (pl for pl_PL or pl-PL)
    ///
    /// The regional variants LanguageTool knows (en-GB, de-CH, pt-BR...) are kept; for
    /// the other languages it is given the language alone.
    static QString languageFor(const QString& language);

    // =========================================================================
    // Setup
    // =========================================================================

    /// @brief Set the server the texts are checked on (see endpointFor()); empty: none
    void setServer(const QString& server);

    /// @brief The address the texts go to, or empty
    [[nodiscard]] QString endpoint() const;

    /// @brief Whether a server is set: an http or https address
    [[nodiscard]] bool isConfigured() const;

    /// @brief Turn the checking on or off
    void setEnabled(bool enabled);

    /// @brief Whether the checking is on (whether or not a server is set)
    [[nodiscard]] bool isEnabled() const;

    /// @brief Whether texts are sent now: on, with a server, not waiting after a failure
    [[nodiscard]] bool isActive() const;

    /// @brief Set the language the texts are in (see languageFor())
    void setLanguage(const QString& language);

    /// @brief The language the texts are checked in
    [[nodiscard]] QString language() const;

    /// @brief The account of a server with accounts (LanguageTool Premium): its e-mail
    ///        address and API key; empty: none
    void setCredentials(const QString& username, const QString& apiKey);

    /// @brief How long the server is not asked after it did not answer (RETRY_MS at first)
    void setRetryDelay(int ms);

    /// @brief Why the server did not check the last text (Failure::None: it checked it)
    [[nodiscard]] Failure lastFailure() const;

    // =========================================================================
    // Checking
    // =========================================================================

    /// @brief Ask for a text to be checked
    /// @return The request, answered with textChecked() or textNotChecked(); 0 when nothing
    ///         is sent (the checking is not active)
    quint64 check(const QString& text);

    /// @brief Drop a request: it is not answered
    void cancel(quint64 request);

    /// @brief How many requests wait or are being checked
    [[nodiscard]] int pendingChecks() const;

    /// @brief Do not report the issues of a rule any more
    /// @param ruleId The rule
    /// @param description What it looks for, as the writer sees it in the list of the rules
    ///        ignored
    void ignoreRule(const QString& ruleId, const QString& description = QString());

    /// @brief The rules whose issues are not reported (those kept in the settings): what
    ///        they look for, by rule; a rule added gets ruleIgnored(), one taken away has the
    ///        texts checked again (checkingChanged())
    void setIgnoredRules(const QMap<QString, QString>& rules);

    /// @brief The rules whose issues are not reported: what they look for, by rule
    [[nodiscard]] QMap<QString, QString> ignoredRules() const;

    /// @brief Whether the issues of a rule are not reported
    [[nodiscard]] bool isRuleIgnored(const QString& ruleId) const;

signals:
    /// @brief A text was checked
    /// @param request The request (check())
    /// @param errors Its issues, without spelling and ignored rules
    void textChecked(quint64 request, const QList<GrammarError>& errors);

    /// @brief A text was not checked: the server did not answer (it is asked again later)
    void textNotChecked(quint64 request);

    /// @brief The issues found so far do not apply: another server or language, or the
    ///        checking was turned on or off. The requests sent are dropped.
    void checkingChanged();

    /// @brief The server is asked again after it did not answer
    void available();

    /// @brief The issues of a rule are not reported any more
    /// @param ruleId The rule
    /// @param description What it looks for (may be empty)
    void ruleIgnored(const QString& ruleId, const QString& description);

    /// @brief The server did not answer (told once until it answers again)
    /// @param message What went wrong
    void serverError(const QString& message);

private slots:
    /// @brief An answer of the server (or a request dropped)
    void onReply(QNetworkReply* reply);

private:
    /// @brief Send the requests that wait, while fewer than the limit are being checked
    void sendWaiting();

    /// @brief The server did not answer: stop sending until it is asked again
    void fail(Failure failure, const QString& message);

    /// @brief Drop every request, the checking starts anew
    void restart();

    /// @brief The issues in an answer of the server, for the text checked
    [[nodiscard]] QList<GrammarError> parse(const QByteArray& json, const QString& text) const;

    QNetworkAccessManager* m_network;  ///< Sends the texts
    QTimer* m_retryTimer;              ///< Asks the server again after a failure
    QString m_endpoint;                ///< Empty: no server, nothing is sent
    QString m_language{QStringLiteral("en")};
    QString m_username;                ///< The account on the server (with m_apiKey)
    QString m_apiKey;
    Failure m_lastFailure{Failure::None};
    int m_retryDelayMs{RETRY_MS};      ///< How long the server is not asked after a failure
    bool m_enabled{true};
    bool m_failing{false};     ///< The server did not answer: waiting to ask it again
    bool m_errorTold{false};   ///< serverError() was emitted since the last answer
    quint64 m_lastRequest{0};  ///< The number of the last request

    /// @brief Requests waiting to be sent: number and text
    std::deque<std::pair<quint64, QString>> m_waiting;

    /// @brief Requests being checked: number and text, by their reply
    std::map<QNetworkReply*, std::pair<quint64, QString>> m_sent;

    QMap<QString, QString> m_ignoredRules;  ///< Rules whose issues are not reported
};

}  // namespace kalahari::editor

#endif  // KALAHARI_EDITOR_GRAMMAR_CHECK_SERVICE_H
