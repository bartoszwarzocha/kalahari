// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file grammar_page.h
/// @brief Settings > Editor > Grammar: grammar as you type, where the text is checked, the
///        preparation of LanguageTool and the rules ignored
///
/// The coordinator of the grammar (GrammarCoordinator) follows the settings by itself.

#ifndef KALAHARI_GUI_SETTINGS_GRAMMAR_PAGE_H
#define KALAHARI_GUI_SETTINGS_GRAMMAR_PAGE_H

#include "kalahari/gui/grammar_components.h"
#include "kalahari/gui/settings/settings_page.h"

#include <QHash>
#include <QString>

class QCheckBox;
class QComboBox;
class QFrame;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QToolButton;
class QWidget;

namespace kalahari::core {
class ProjectManager;
}  // namespace kalahari::core

namespace kalahari {
namespace editor {
class GrammarCheckService;
} // namespace editor
namespace gui {

class GrammarCoordinator;
class GrammarSetup;

/// @brief Settings > Editor > Grammar
///
/// A card at the top says what grammar as you type can do now, from what the page shows:
/// nothing is prepared yet (with the button that prepares it), the components the program
/// downloaded are gone, the preparation goes on, ready, or checked on a server in the
/// internet. The text goes to a server in the internet only after the writer agreed to it.
///
/// The advanced settings, for LanguageTool installed by the writer, give the java program,
/// the folder of LanguageTool, the port and a server started outside the program; they also
/// tell the state of the server and remove the components the program downloaded.
class EditorGrammarPage : public SettingsPage {
    Q_OBJECT

public:
    /// @brief What the card at the top says
    enum class Card {
        NotPrepared,  ///< Nothing prepared yet
        Missing,      ///< The components set are not there any more
        Preparing,    ///< The preparation goes on
        Ready,        ///< Ready, on this computer
        Remote        ///< On a server in the internet
    };

    /// @param book The book of its window
    /// @param grammar The grammar of the editors: its preparation and its server (none: the
    ///        page cannot prepare it or tell the state of the server)
    /// @param parent Parent widget
    explicit EditorGrammarPage(const core::ProjectManager& book,
                               GrammarCoordinator* grammar = nullptr, QWidget* parent = nullptr);

    /// @brief Write the changed values; the server can be checked with them then
    std::vector<std::string> apply() override;

    /// @brief What the card says now
    [[nodiscard]] Card card() const { return m_card; }

    // The controls, for the tests

    /// @brief Check grammar as you type
    [[nodiscard]] QCheckBox* enabledBox() const { return m_enabled; }
    /// @brief Where to check: on this computer or on a server in the internet
    [[nodiscard]] QComboBox* whereBox() const { return m_where; }
    /// @brief The button Prepare Grammar Checking...
    [[nodiscard]] QPushButton* prepareButton() const { return m_prepare; }
    /// @brief The title of the card of what grammar checking can do now
    [[nodiscard]] QLabel* cardTitle() const { return m_cardTitle; }
    /// @brief The text of the card
    [[nodiscard]] QLabel* cardText() const { return m_cardText; }
    /// @brief The group of the server in the internet
    [[nodiscard]] QGroupBox* remoteGroup() const { return m_remoteGroup; }
    /// @brief The list of the servers in the internet
    [[nodiscard]] QComboBox* serverBox() const { return m_server; }
    /// @brief The user name (only with a Premium account)
    [[nodiscard]] QLineEdit* usernameField() const { return m_username; }
    /// @brief The API key (only with a Premium account)
    [[nodiscard]] QLineEdit* apiKeyField() const { return m_apiKey; }
    /// @brief The button Check of the server in the internet
    [[nodiscard]] QPushButton* checkRemoteButton() const { return m_checkRemote; }
    /// @brief What the check of the server in the internet said
    [[nodiscard]] QLabel* remoteState() const { return m_remoteState; }
    /// @brief The list of the ignored rules
    [[nodiscard]] QListWidget* ignoredRulesList() const { return m_rules; }
    /// @brief The button Restore of the rules chosen
    [[nodiscard]] QPushButton* restoreButton() const { return m_restore; }
    /// @brief The button Restore All
    [[nodiscard]] QPushButton* restoreAllButton() const { return m_restoreAll; }
    /// @brief The button Advanced Settings, which shows or hides them
    [[nodiscard]] QToolButton* advancedToggle() const { return m_advancedToggle; }
    /// @brief The advanced settings
    [[nodiscard]] QWidget* advancedSettings() const { return m_advanced; }
    /// @brief The field Java
    [[nodiscard]] QLineEdit* javaField() const { return m_java; }
    /// @brief Whether Java is chosen and right
    [[nodiscard]] QLabel* javaStatus() const { return m_javaStatus; }
    /// @brief The field LanguageTool folder
    [[nodiscard]] QLineEdit* folderField() const { return m_folder; }
    /// @brief Whether the folder is chosen and right
    [[nodiscard]] QLabel* folderStatus() const { return m_folderStatus; }
    /// @brief The field Port
    [[nodiscard]] QSpinBox* portBox() const { return m_port; }
    /// @brief Connect to a server started outside the program
    [[nodiscard]] QCheckBox* externalBox() const { return m_external; }
    /// @brief The server state
    [[nodiscard]] QLabel* serverState() const { return m_serverState; }
    /// @brief The button Check of the server on this computer
    [[nodiscard]] QPushButton* checkServerButton() const { return m_checkServer; }
    /// @brief The button Remove Downloaded Components...
    [[nodiscard]] QPushButton* removeButton() const { return m_remove; }

    /// @brief Whether the text is checked on a server in the internet (the list's choice)
    [[nodiscard]] bool remoteChosen() const;

    /// @brief Choose where to check without the question of the consent (the tests); in the
    ///        program the writer agrees to the internet in a question
    void setRemoteWithoutAsking(bool remote);

private slots:
    /// @brief The writer chose the server in the internet: ask whether to send the text
    ///        (called by name, queued after the click)
    void askForRemote();

private:
    /// @brief The group of the checking: the switch, the card and where to check
    void createChecking();

    /// @brief The group of the colors: the waves under the issues, the frames of their cards
    void createColors();

    /// @brief The group of the server in the internet
    void createRemote();

    /// @brief The group of the rules ignored
    void createIgnoredRules();

    /// @brief The advanced settings, under their button
    void createAdvanced();

    struct CardContent;

    /// @brief The card, the switch and the groups for what the page shows
    void updateCard();

    /// @brief The card of the components chosen when no preparation goes on: not prepared,
    ///        missing, ready, or the server in the internet (@p remote)
    /// @param external The LanguageTool server is started outside the program
    [[nodiscard]] Card readinessCard(bool remote, bool external) const;

    /// @brief What the card m_card says, of @p setup while it prepares; @p external: the
    ///        LanguageTool server is started outside the program
    [[nodiscard]] CardContent cardContent(const GrammarSetup* setup, bool external);

    /// @brief What the card says when nothing is prepared: what is left to download
    [[nodiscard]] static CardContent notPreparedContent();

    /// @brief What the card says while @p setup prepares: the step and how far it is
    [[nodiscard]] static CardContent preparingContent(const GrammarSetup& setup);

    /// @brief What the card says when it is ready: where it works, the components' versions
    [[nodiscard]] CardContent readyContent(bool external);

    /// @brief What the card says when the server is in the internet: where the text goes
    [[nodiscard]] CardContent remoteContent() const;

    /// @brief What the java program in the field is
    void updateJavaStatus();

    /// @brief What the folder in the field is
    void updateFolderStatus();

    /// @brief The state of the server on this computer
    void updateServerState();

    /// @brief The buttons of the rules ignored
    void updateRuleButtons();

    /// @brief The removal of the components downloaded: shown when there are any, with
    ///        how much they take
    void updateRemoveRow();

    /// @brief Ask the server in the internet to check a text, and say how it went
    void checkRemote();

    /// @brief Start the server on this computer again, with the settings applied
    void checkServer();

    /// @brief Show the preparation (its window)
    void prepare();

    /// @brief Remove the components the program downloaded, after a question
    void removeDownloaded();

    /// @brief Show again the settings the preparation or the removal changed
    void reloadPrepared();

    /// @brief What a java program is, found once per path
    GrammarComponents::JavaInfo javaInfo(const QString& java);

    /// @brief What a folder of LanguageTool is, found once per path
    GrammarComponents::LanguageToolInfo languageToolInfo(const QString& folder);

    /// @brief Whether the settings of the server on this computer differ from those applied
    [[nodiscard]] bool serverSettingsChanged() const;

    GrammarCoordinator* m_grammar;
    Card m_card{Card::NotPrepared};
    bool m_asking{false};  ///< The radio buttons are set by the page, not by the writer

    // The checking
    QCheckBox* m_enabled{nullptr};
    QFrame* m_cardFrame{nullptr};
    QLabel* m_cardIcon{nullptr};
    QLabel* m_cardTitle{nullptr};
    QLabel* m_cardText{nullptr};
    QLabel* m_cardNote{nullptr};
    QProgressBar* m_cardProgress{nullptr};
    QPushButton* m_prepare{nullptr};
    QPushButton* m_showProgress{nullptr};
    QComboBox* m_where{nullptr};  ///< This computer, or a server in the internet

    // The server in the internet
    QGroupBox* m_remoteGroup{nullptr};
    QComboBox* m_server{nullptr};
    QLineEdit* m_username{nullptr};
    QLineEdit* m_apiKey{nullptr};
    QPushButton* m_checkRemote{nullptr};
    QLabel* m_remoteState{nullptr};
    editor::GrammarCheckService* m_tester{nullptr};  ///< Checks the text of the test

    // The rules ignored
    QListWidget* m_rules{nullptr};
    QLabel* m_noRules{nullptr};
    QPushButton* m_restore{nullptr};
    QPushButton* m_restoreAll{nullptr};

    // The advanced settings
    QToolButton* m_advancedToggle{nullptr};
    QWidget* m_advancedRow{nullptr};
    QWidget* m_advanced{nullptr};
    QLineEdit* m_java{nullptr};
    QLabel* m_javaStatus{nullptr};
    QLineEdit* m_folder{nullptr};
    QLabel* m_folderStatus{nullptr};
    QSpinBox* m_port{nullptr};
    QCheckBox* m_external{nullptr};
    QLabel* m_serverState{nullptr};
    QPushButton* m_checkServer{nullptr};
    QPushButton* m_serverDetails{nullptr};
    QWidget* m_removeRow{nullptr};
    QPushButton* m_remove{nullptr};
    QLabel* m_removeNote{nullptr};

    // The bindings shown again after the preparation (references into a deque stay valid)
    Binding* m_enabledBinding{nullptr};
    Binding* m_modeBinding{nullptr};
    Binding* m_javaBinding{nullptr};
    Binding* m_folderBinding{nullptr};
    Binding* m_portBinding{nullptr};
    Binding* m_externalBinding{nullptr};

    QHash<QString, GrammarComponents::JavaInfo> m_javaInfos;  ///< By path
    QHash<QString, GrammarComponents::LanguageToolInfo> m_languageToolInfos;  ///< By path
    const core::ProjectManager& m_book;  ///< The book of its window
};

}  // namespace gui
}  // namespace kalahari

#endif  // KALAHARI_GUI_SETTINGS_GRAMMAR_PAGE_H
