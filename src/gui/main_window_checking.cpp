// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2025 Bartosz W. Warzocha
// Additional terms under section 7 of the GNU GPL apply: see NOTICE.md

/// @file main_window_checking.cpp
/// @brief The checking of the book's texts in the book window: spelling and grammar as you
///        type, their panel, the book's dictionary, the names of the cards and the repetitions

#include "kalahari/gui/main_window.h"

#include "kalahari/core/project_manager.h"
#include "kalahari/editor/search_forms.h"
#include "kalahari/gui/book_dictionary_coordinator.h"
#include "kalahari/gui/book_search_coordinator.h"
#include "kalahari/gui/card_names_coordinator.h"
#include "kalahari/gui/dock_coordinator.h"
#include "kalahari/gui/grammar_coordinator.h"
#include "kalahari/gui/navigator_coordinator.h"
#include "kalahari/gui/panels/navigator_panel.h"
#include "kalahari/gui/panels/properties_panel.h"
#include "kalahari/gui/repetitions_coordinator.h"
#include "kalahari/gui/settings_coordinator.h"
#include "kalahari/gui/settings_dialog.h"
#include "kalahari/gui/spelling_coordinator.h"
#include "kalahari/gui/spelling_panel_coordinator.h"

#include <functional>
#include <memory>

namespace kalahari::gui {

void MainWindow::createChecking() {
    // Spelling as you type: the dictionary of the editors follows the settings and the
    // language of the book, also as it is changed in the Properties panel
    m_spellingCoordinator = new SpellingCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(), statusBar(), this);
    m_spellingCoordinator->connectCommands();
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::bookLanguageChanged,
            m_spellingCoordinator, &SpellingCoordinator::updateDictionary);
    m_settingsCoordinator->setSpellCheckService(m_spellingCoordinator->service());
    // The option of all forms of Find in Book: the forms of the names of the book's dictionary
    // and of the words of the spelling dictionary of its chapters
    m_bookSearchCoordinator->setFormsOf([this](const QString& text) {
        return editor::formsToFind(
            text, &m_book->bookDictionary(),
            m_spellingCoordinator != nullptr ? m_spellingCoordinator->service() : nullptr);
    });

    // Grammar as you type, in the spelling's language: on LanguageTool the program prepares
    // on this computer, or on a server in the internet the writer chose
    m_grammarCoordinator = new GrammarCoordinator(
        *m_book, *m_commands, m_dockCoordinator->centralTabs(), statusBar(), this);
    m_grammarCoordinator->connectCommands();
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::bookLanguageChanged,
            m_grammarCoordinator, &GrammarCoordinator::updateChecking);
    m_settingsCoordinator->setGrammarCoordinator(m_grammarCoordinator);

    // The Spelling and Grammar panel: the issues of the text in front, where Next Spelling or
    // Grammar Issue shows the one it finds
    m_spellingPanelCoordinator = new SpellingPanelCoordinator(
        *m_book, *m_commands,
        {.panel = m_dockCoordinator->spellingPanel(), .dock = m_dockCoordinator->spellingDock(),
         .centralTabs = m_dockCoordinator->centralTabs()},
        m_spellingCoordinator, m_grammarCoordinator, this);
    createBookDictionary();
    createCardNames();

    // The Repetitions panel, the marks of the repeated words and Next Repetition; a chapter
    // is opened as from the Navigator
    m_repetitionsCoordinator = new RepetitionsCoordinator(
        *m_book, *m_commands,
        {.panel = m_dockCoordinator->repetitionsPanel(),
         .dock = m_dockCoordinator->repetitionsDock(),
         .centralTabs = m_dockCoordinator->centralTabs(), .statusBar = statusBar()},
        m_spellingCoordinator, std::bind_front(&MainWindow::openElement, this), this);
    m_repetitionsCoordinator->connectCommands();
}

void MainWindow::createBookDictionary() {
    m_bookDictionaryCoordinator =
        new BookDictionaryCoordinator(*m_book, *m_commands, m_dockCoordinator->centralTabs(),
                                      m_spellingCoordinator, statusBar(), this);
    m_bookDictionaryCoordinator->connectCommands();
    connect(m_dockCoordinator->navigatorPanel(), &NavigatorPanel::requestOpenBookDictionary,
            m_bookDictionaryCoordinator, &BookDictionaryCoordinator::openDictionary);
    // Add Name... and Edit Rule... of the text's menu and of the cards of the panel
    connect(m_spellingCoordinator, &SpellingCoordinator::addNameAsked,
            m_bookDictionaryCoordinator, &BookDictionaryCoordinator::addName);
    connect(m_spellingCoordinator, &SpellingCoordinator::editRuleAsked,
            m_bookDictionaryCoordinator, &BookDictionaryCoordinator::editRule);
    connect(m_spellingPanelCoordinator, &SpellingPanelCoordinator::addNameAsked,
            m_bookDictionaryCoordinator, &BookDictionaryCoordinator::addName);
    connect(m_spellingPanelCoordinator, &SpellingPanelCoordinator::editRuleAsked,
            m_bookDictionaryCoordinator, &BookDictionaryCoordinator::editRule);
    // Open Book Dictionary of Settings > Editor > Spelling
    connect(m_settingsCoordinator, &SettingsCoordinator::bookDictionaryRequested,
            m_bookDictionaryCoordinator,
            [this]() { m_bookDictionaryCoordinator->openDictionary(); });
    // The gear of its page: Settings > Editor > Spelling
    connect(m_bookDictionaryCoordinator, &BookDictionaryCoordinator::settingsRequested, this,
            settingsPageOpener(SettingsDialog::SPELLING_PAGE));
}

void MainWindow::createCardNames() {
    m_cardNamesCoordinator = new CardNamesCoordinator(*m_book, *m_bookDictionaryCoordinator,
                                                      m_dockCoordinator->centralTabs(), this);
    // Create Card of the texts: Add Element with the kind chosen and the name
    connect(m_cardNamesCoordinator, &CardNamesCoordinator::addCardRequested,
            m_navigatorCoordinator, &NavigatorCoordinator::onRequestAddCard);
    // The declension of the cards: the window "Name", another name of the full card
    connect(m_dockCoordinator->propertiesPanel(), &PropertiesPanel::requestCardNameWindow,
            m_cardNamesCoordinator, &CardNamesCoordinator::editName);
    connect(m_navigatorCoordinator, &NavigatorCoordinator::nameWindowRequested,
            m_cardNamesCoordinator, &CardNamesCoordinator::editName);
    connect(m_navigatorCoordinator, &NavigatorCoordinator::otherNameRequested,
            m_cardNamesCoordinator, &CardNamesCoordinator::addOtherName);
}

} // namespace kalahari::gui
